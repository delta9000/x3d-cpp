// Prototype external Script host link: see x3drc/script_host.hpp.
#include "x3drc/script_host.hpp"

#include "address.hpp"
#include "codec.hpp"
#include "json.hpp"

#include "FieldValue.hpp"
#include "NodePath.hpp"
#include "SaiContext.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"

#include "x3d/nodes/Script.hpp"

#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <map>
#include <optional>
#include <stdexcept>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <unistd.h>

namespace x3d::x3drc {

using runtime::SaiContext;
using runtime::ScriptHandle;
using runtime::kInvalidScriptHandle;
using Clock = std::chrono::steady_clock;

namespace {

const char *accessName(core::AccessType a) {
  switch (a) {
  case core::AccessType::InitializeOnly: return "initializeOnly";
  case core::AccessType::InputOnly: return "inputOnly";
  case core::AccessType::OutputOnly: return "outputOnly";
  case core::AccessType::InputOutput: return "inputOutput";
  }
  return "initializeOnly";
}

std::string idOf(ScriptHandle h) { return "s-" + std::to_string(h); }

std::optional<ScriptHandle> handleOf(const JsonValue *v) {
  if (!v || !v->isString() || v->str.rfind("s-", 0) != 0) return std::nullopt;
  try {
    return static_cast<ScriptHandle>(std::stoull(v->str.substr(2)));
  } catch (...) {
    return std::nullopt;
  }
}

/// A JSON value written back out (for echoing a request id).
std::string jsonText(const JsonValue &v) {
  switch (v.type) {
  case JsonType::Null: return "null";
  case JsonType::Bool: return boolean(v.boolean);
  case JsonType::Number: return v.numberLexeme.empty() ? number(v.number) : v.numberLexeme;
  case JsonType::String: return quote(v.str);
  case JsonType::Array: {
    Arr a;
    for (const auto &e : v.array) a.raw(jsonText(*e));
    return a.done();
  }
  case JsonType::Object: {
    Obj o;
    for (const auto &[k, e] : v.object) o.raw(k, jsonText(*e));
    return o.done();
  }
  }
  return "null";
}

struct RpcError {
  int code;
  std::string kind;
  std::string message;
};

std::string errorJson(const RpcError &e) {
  Obj o;
  o.num("code", e.code).str("message", e.message);
  if (!e.kind.empty()) o.raw("data", Obj().str("kind", e.kind).done());
  return o.done();
}

} // namespace

struct ProxyScriptEngine::Impl {
  ScriptHostOptions options;
  ProxyScriptEngine &engine;
  int fd = -1;
  pid_t pid = -1;
  bool started = false, dead = false;
  std::string inbuf, lastError;
  std::int64_t nextId = 1;
  ScriptHostStats stats;

  struct Slot {
    nodes::Script *node = nullptr;
    SaiContext *sai = nullptr;
    /// Lifecycle hooks the program implements (script.load's `hooks`); the
    /// others are skipped. Absent `hooks` means all four.
    bool initialize = true, prepareEvents = true, eventsProcessed = true, shutdown = true;
  };
  std::map<ScriptHandle, Slot> scripts;
  ScriptHandle nextHandle = 1;
  /// Scripts with a request outstanding, innermost last: nested sai.* calls
  /// must name one of them.
  std::vector<ScriptHandle> active;

  Impl(ScriptHostOptions o, ProxyScriptEngine &e) : options(std::move(o)), engine(e) {}
  ~Impl() { stop(false); }

  void note(const std::string &line) {
    lastError = line;
    if (options.log) options.log(line);
  }

  // ---- process and framing -------------------------------------------------

  bool start() {
    if (started) return !dead;
    started = true;
    if (options.command.empty()) return fail("script host: no command");
    int sv[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0, sv) != 0)
      return fail(std::string("script host: socketpair: ") + std::strerror(errno));
    pid = ::fork();
    if (pid < 0) {
      ::close(sv[0]);
      ::close(sv[1]);
      return fail(std::string("script host: fork: ") + std::strerror(errno));
    }
    if (pid == 0) {
      ::dup2(sv[1], 0);
      ::dup2(sv[1], 1);
      std::vector<char *> argv;
      for (auto &a : options.command) argv.push_back(const_cast<char *>(a.c_str()));
      argv.push_back(nullptr);
      ::execvp(argv[0], argv.data());
      ::_exit(127);
    }
    ::close(sv[1]);
    fd = sv[0];
    // The host speaks first: session.hello, as any X3DRC client.
    const auto deadline = Clock::now() + options.startBudget;
    std::string line;
    while (true) {
      if (!readLine(line, deadline)) return fail("script host: no session.hello (" + lastError + ")");
      std::unique_ptr<JsonValue> msg;
      try {
        msg = json::parseComplete(line);
      } catch (const std::exception &) {
        continue;
      }
      const JsonValue *method = msg->member("method");
      const JsonValue *id = msg->member("id");
      if (!method || !method->isString() || method->str != "session.hello" || !id) continue;
      Arr granted;
      granted.str("script.host");
      send(Obj()
               .str("jsonrpc", "2.0")
               .raw("id", jsonText(*id))
               .raw("result", Obj()
                                  .str("protocol", "0.1")
                                  .raw("server", Obj().str("name", "x3d-cpp").done())
                                  .str("role", "scriptHost")
                                  .raw("granted", granted.done())
                                  .done())
               .done());
      return !dead;
    }
  }

  bool fail(const std::string &why) {
    note(why);
    stop(true);
    return false;
  }

  /// Close the link and reap the host; kill it first when `kill`.
  void stop(bool kill) {
    if (fd >= 0) {
      ::close(fd);
      fd = -1;
    }
    if (pid > 0) {
      if (kill) ::kill(pid, SIGKILL);
      int status = 0;
      // Closing the socket ends the host's input; give it a moment, then kill.
      for (int i = 0; i < 50 && ::waitpid(pid, &status, WNOHANG) == 0; ++i) ::usleep(10000);
      if (::waitpid(pid, &status, WNOHANG) == 0) {
        ::kill(pid, SIGKILL);
        ::waitpid(pid, &status, 0);
      }
      pid = -1;
    }
    dead = true;
  }

  void send(const std::string &message) {
    if (fd < 0) return;
    std::string out = message;
    out += '\n';
    std::size_t off = 0;
    while (off < out.size()) {
      const ssize_t n = ::send(fd, out.data() + off, out.size() - off, MSG_NOSIGNAL);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) {
        hostGone("write failed");
        return;
      }
      off += static_cast<std::size_t>(n);
    }
  }

  void hostGone(const std::string &why) {
    if (dead) return;
    int status = 0;
    std::string how = why;
    // The host's socket closes as it exits; give the exit a moment to land.
    pid_t reaped = 0;
    for (int i = 0; pid > 0 && i < 20 && (reaped = ::waitpid(pid, &status, WNOHANG)) == 0; ++i) ::usleep(5000);
    if (pid > 0 && reaped == pid) {
      pid = -1;
      how = WIFEXITED(status)   ? "exited with status " + std::to_string(WEXITSTATUS(status))
            : WIFSIGNALED(status) ? "killed by signal " + std::to_string(WTERMSIG(status))
                                  : why;
    }
    note("script host " + how + "; its scripts are inert");
    stop(false);
  }

  /// One line from the host, or false on timeout, end of input or overflow.
  bool readLine(std::string &line, Clock::time_point deadline) {
    while (true) {
      const auto nl = inbuf.find('\n');
      if (nl != std::string::npos) {
        line = inbuf.substr(0, nl);
        inbuf.erase(0, nl + 1);
        return true;
      }
      if (inbuf.size() > options.maxMessageBytes) {
        hostGone("sent a message over maxMessageBytes");
        return false;
      }
      if (fd < 0) return false;
      const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now());
      if (left.count() <= 0) {
        lastError = "timeout";
        return false;
      }
      pollfd p{fd, POLLIN, 0};
      const int r = ::poll(&p, 1, static_cast<int>(left.count()));
      if (r < 0 && errno == EINTR) continue;
      if (r == 0) {
        lastError = "timeout";
        return false;
      }
      char buf[65536];
      const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
      if (n < 0 && errno == EINTR) continue;
      if (n <= 0) {
        hostGone("closed the connection");
        return false;
      }
      inbuf.append(buf, static_cast<std::size_t>(n));
    }
  }

  // ---- requests ------------------------------------------------------------

  struct Reply {
    bool ok = false;
    std::unique_ptr<JsonValue> msg; ///< the whole response, owns `result`
    const JsonValue *result = nullptr;
    std::string error;
  };

  /// Send `method` for `script` and serve the host's nested requests until
  /// its response arrives. A timeout kills the host: a reply that arrives
  /// later would answer a cascade that has moved on.
  Reply call(ScriptHandle script, const std::string &method, Obj params,
             std::chrono::milliseconds budget) {
    Reply reply;
    if (dead || fd < 0) {
      reply.error = "script host is not running";
      return reply;
    }
    const std::int64_t id = nextId++;
    params.str("script", idOf(script));
    const auto t0 = Clock::now();
    send(Obj().str("jsonrpc", "2.0").num("id", id).str("method", method).raw("params", params.done()).done());
    active.push_back(script);
    struct Pop {
      std::vector<ScriptHandle> &v;
      ~Pop() { v.pop_back(); }
    } pop{active};
    const auto deadline = budget.count() > 0 ? t0 + budget : Clock::time_point::max();
    std::string line;
    while (!dead) {
      if (!readLine(line, deadline)) {
        if (!dead) {
          note("script host: " + method + " for " + idOf(script) + " got no reply within " +
               std::to_string(budget.count()) + " ms; host killed, its scripts are inert");
          stop(true);
        }
        reply.error = lastError;
        return reply;
      }
      std::unique_ptr<JsonValue> msg;
      try {
        msg = json::parseComplete(line);
      } catch (const std::exception &e) {
        send(Obj().str("jsonrpc", "2.0").raw("id", "null")
                 .raw("error", errorJson({-32700, "", e.what()})).done());
        continue;
      }
      if (!msg->isObject()) continue;
      const JsonValue *mid = msg->member("id");
      if (const JsonValue *m = msg->member("method"); m && m->isString()) {
        serveNested(m->str, msg->member("params"), mid);
        continue;
      }
      if (!mid || !mid->isNumber() || static_cast<std::int64_t>(mid->number) != id) continue;
      ++stats.calls;
      const double took = std::chrono::duration<double>(Clock::now() - t0).count();
      stats.callSeconds.push_back(took);
      if (method == "script.invoke") stats.invokeSeconds.push_back(took);
      if (const JsonValue *err = msg->member("error")) {
        const JsonValue *text = err->member("message");
        reply.error = text && text->isString() ? text->str : "script error";
        note("script " + idOf(script) + " " + method + ": " + reply.error);
        return reply;
      }
      reply.result = msg->member("result");
      reply.ok = true;
      reply.msg = std::move(msg);
      return reply;
    }
    reply.error = lastError;
    return reply;
  }

  /// Post the reply's `outputs` ([{field, value}], in order) as the
  /// Script's own writes: events at the current timestamp.
  void applyOutputs(ScriptHandle script, const Reply &reply) {
    if (!reply.ok || !reply.result) return;
    const JsonValue *outputs = reply.result->member("outputs");
    if (!outputs || !outputs->isArray()) return;
    auto slot = scripts.find(script);
    if (slot == scripts.end()) return;
    for (const auto &o : outputs->array) {
      const JsonValue *field = o->member("field");
      const JsonValue *value = o->member("value");
      if (!field || !field->isString() || !value) continue;
      RpcError err{0, "", ""};
      if (!write(*slot->second.sai, slot->second.node, field->str, *value, err))
        note("script " + idOf(script) + " output " + field->str + ": " + err.message);
    }
  }

  // ---- nested sai.* requests from the host ----------------------------------

  void serveNested(const std::string &method, const JsonValue *params, const JsonValue *id) {
    ++stats.nested;
    std::string result;
    RpcError err{0, "", ""};
    try {
      result = dispatch(method, params, err);
    } catch (const std::logic_error &e) {
      // SaiContext: directOutput FALSE forbids other-node writes and routes.
      err = {-32012, "denied", e.what()};
    } catch (const std::exception &e) {
      err = {-32013, "not_found", e.what()};
    }
    if (!id) return; // a notification (sai.print)
    if (err.code)
      send(Obj().str("jsonrpc", "2.0").raw("id", jsonText(*id)).raw("error", errorJson(err)).done());
    else
      send(Obj().str("jsonrpc", "2.0").raw("id", jsonText(*id)).raw("result", result).done());
  }

  Slot *callerOf(const JsonValue *params, RpcError &err) {
    const auto h = params ? handleOf(params->member("script")) : std::nullopt;
    if (!h) {
      err = {-32602, "", "params.script must name a script"};
      return nullptr;
    }
    if (std::find(active.begin(), active.end(), *h) == active.end()) {
      err = {-32025, "not_in_callback", "sai.* calls are valid only while the runtime waits on that script"};
      return nullptr;
    }
    auto it = scripts.find(*h);
    if (it == scripts.end()) {
      err = {-32013, "not_found", "no such script"};
      return nullptr;
    }
    return &it->second;
  }

  /// "$self", or an X3DRC node address resolved in options.scene.
  nodes::X3DNode *resolve(const Slot &caller, const JsonValue *at, RpcError &err) {
    if (!at || !at->isString()) {
      err = {-32602, "", "missing node address"};
      return nullptr;
    }
    if (at->str == "$self") return caller.node;
    std::string why;
    auto addr = parseAddress(at->str, why);
    if (!addr || !addr->handle.empty() || addr->hasField) {
      err = {-32602, "", addr ? "handles and fields are not node addresses here" : why};
      return nullptr;
    }
    nodes::X3DNode *n = options.scene ? runtime::findByPath(*options.scene, addr->path) : nullptr;
    if (!n) err = {-32013, "not_found", "no node " + at->str};
    return n;
  }

  const std::string *str(const JsonValue *params, const char *key, RpcError &err) {
    const JsonValue *v = params ? params->member(key) : nullptr;
    if (v && v->isString()) return &v->str;
    err = {-32602, "", std::string("params.") + key + " must be a string"};
    return nullptr;
  }

  bool write(SaiContext &sai, nodes::X3DNode *node, const std::string &field, const JsonValue &value,
             RpcError &err) {
    auto info = sai.fieldInfo(*node, field);
    if (!info) {
      err = {-32013, "not_found", "no field " + field};
      return false;
    }
    if (!isValueType(info->type)) {
      err = {-32017, "access", "node-valued fields are not writable over the wire"};
      return false;
    }
    Decoded d = decodeValue(info->type, value);
    if (!d.value) {
      err = {-32015, "invalid_value", d.error.message};
      return false;
    }
    sai.setField(node, info->x3dName, d.value->toAny());
    return true;
  }

  std::string dispatch(const std::string &method, const JsonValue *params, RpcError &err) {
    Slot *caller = callerOf(params, err);
    if (!caller) return {};
    SaiContext &sai = *caller->sai;
    if (method == "sai.print") {
      if (const std::string *m = str(params, "message", err)) sai.print(*m);
      return "{}";
    }
    if (method == "sai.getField" || method == "sai.setField") {
      nodes::X3DNode *node = resolve(*caller, params->member("at"), err);
      const std::string *field = node ? str(params, "field", err) : nullptr;
      if (!field) return {};
      if (method == "sai.setField") {
        const JsonValue *value = params->member("value");
        if (!value) {
          err = {-32602, "", "params.value is required"};
          return {};
        }
        write(sai, node, *field, *value, err);
        return "{}";
      }
      auto info = sai.fieldInfo(*node, *field);
      if (!info || !info->get) {
        err = {info ? -32017 : -32013, info ? "access" : "not_found", "cannot read " + *field};
        return {};
      }
      if (!isValueType(info->type)) {
        err = {-32017, "access", "node-valued reads need handles (not in this prototype)"};
        return {};
      }
      auto v = runtime::readFieldValue(*node, *info);
      if (!v) {
        err = {-32603, "", "unreadable value"};
        return {};
      }
      return Obj().str("type", wireTypeName(info->type)).raw("value", encodeValue(*v)).done();
    }
    if (method == "sai.addRoute" || method == "sai.deleteRoute") {
      const JsonValue *from = params->member("from");
      const JsonValue *to = params->member("to");
      nodes::X3DNode *a = resolve(*caller, from ? from->member("at") : nullptr, err);
      const std::string *af = a ? str(from, "field", err) : nullptr;
      nodes::X3DNode *b = af ? resolve(*caller, to ? to->member("at") : nullptr, err) : nullptr;
      const std::string *bf = b ? str(to, "field", err) : nullptr;
      if (!bf) return {};
      if (method == "sai.addRoute") sai.addRoute(a, *af, b, *bf);
      else sai.deleteRoute(a, *af, b, *bf);
      return "{}";
    }
    err = {-32601, "", "unknown method " + method};
    return {};
  }

  // ---- lifecycle -----------------------------------------------------------

  void lifecycle(ScriptHandle h, const char *method, Obj params) {
    if (!scripts.count(h)) return;
    Reply r = call(h, method, std::move(params), engine.callBudget());
    applyOutputs(h, r);
  }
};

ProxyScriptEngine::ProxyScriptEngine(ScriptHostOptions options)
    : impl_(std::make_unique<Impl>(std::move(options), *this)) {}

ProxyScriptEngine::~ProxyScriptEngine() = default;

ScriptHandle ProxyScriptEngine::load(nodes::X3DNode &scriptNode, const std::string &source,
                                     SaiContext &sai) {
  auto *node = dynamic_cast<nodes::Script *>(&scriptNode);
  if (!node || !impl_->start()) return kInvalidScriptHandle;
  const ScriptHandle h = impl_->nextHandle++;
  impl_->scripts[h] = Impl::Slot{node, &sai};
  Arr fields;
  for (const core::FieldInfo &f : sai.context().authorFields().authorFields(*node)) {
    Obj o;
    o.str("name", f.x3dName).str("type", wireTypeName(f.type)).str("access", accessName(f.access));
    if (f.access != core::AccessType::InputOnly && isValueType(f.type))
      if (auto v = runtime::readFieldValue(*node, f)) o.raw("value", encodeValue(*v));
    fields.raw(o.done());
  }
  Arr url;
  for (const std::string &u : node->getUrl()) url.str(u);
  Obj params;
  params.str("language", impl_->options.language)
      .str("source", source)
      .raw("url", url.done())
      .flag("directOutput", node->getDirectOutput())
      .flag("mustEvaluate", node->getMustEvaluate())
      .raw("fields", fields.done());
  Impl::Reply r = impl_->call(h, "script.load", std::move(params), impl_->options.startBudget);
  if (!r.ok) {
    impl_->scripts.erase(h);
    return kInvalidScriptHandle;
  }
  if (const JsonValue *hooks = r.result ? r.result->member("hooks") : nullptr; hooks && hooks->isArray()) {
    Impl::Slot &slot = impl_->scripts[h];
    auto has = [&](const char *name) {
      return std::any_of(hooks->array.begin(), hooks->array.end(),
                         [&](const auto &v) { return v->isString() && v->str == name; });
    };
    slot.initialize = has("initialize");
    slot.prepareEvents = has("prepareEvents");
    slot.eventsProcessed = has("eventsProcessed");
    slot.shutdown = has("shutdown");
  }
  return h;
}

void ProxyScriptEngine::initialize(ScriptHandle h) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.initialize) return;
  impl_->lifecycle(h, "script.initialize", Obj().num("time", it->second.sai->currentTime()));
}

void ProxyScriptEngine::shutdown(ScriptHandle h) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end()) return;
  // The context may already be retiring: no outputs, no time.
  if (!impl_->dead && it->second.shutdown) impl_->call(h, "script.shutdown", Obj(), callBudget());
  impl_->scripts.erase(h);
}

void ProxyScriptEngine::prepareEvents(ScriptHandle h, double now) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.prepareEvents) return;
  impl_->lifecycle(h, "script.prepareEvents", Obj().num("time", now));
}

void ProxyScriptEngine::invoke(ScriptHandle h, const std::string &eventName, const std::any &value,
                               core::X3DFieldType type, double timestamp) {
  if (!impl_->scripts.count(h)) return;
  Obj params;
  params.str("field", eventName).num("time", timestamp);
  if (isValueType(type)) {
    if (auto v = runtime::FieldValue::fromAny(type, value)) params.raw("value", encodeValue(*v));
  } else {
    params.raw("value", "null"); // node values need handles (not in this prototype)
  }
  impl_->lifecycle(h, "script.invoke", std::move(params));
}

void ProxyScriptEngine::eventsProcessed(ScriptHandle h, double timestamp) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.eventsProcessed) return;
  impl_->lifecycle(h, "script.eventsProcessed", Obj().num("time", timestamp));
}

void ProxyScriptEngine::updateField(ScriptHandle h, const std::string &name, const std::any &value,
                                    core::X3DFieldType type) {
  if (impl_->dead || !impl_->scripts.count(h) || !isValueType(type)) return;
  auto v = runtime::FieldValue::fromAny(type, value);
  if (!v) return;
  // A notification: ordered on the stream before the invoke that follows it.
  impl_->send(Obj()
                  .str("jsonrpc", "2.0")
                  .str("method", "script.fieldChanged")
                  .raw("params", Obj().str("script", idOf(h)).str("field", name).raw("value", encodeValue(*v)).done())
                  .done());
}

bool ProxyScriptEngine::hostAlive() const { return impl_->started && !impl_->dead; }
const std::string &ProxyScriptEngine::lastError() const { return impl_->lastError; }
const ScriptHostStats &ProxyScriptEngine::stats() const { return impl_->stats; }

} // namespace x3d::x3drc
