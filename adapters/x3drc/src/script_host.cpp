// Prototype external Script host link: see x3drc/script_host.hpp.
#include "x3drc/script_host.hpp"

#include "address.hpp"
#include "codec.hpp"
#include "json.hpp"

#include "FieldValue.hpp"
#include "NodePath.hpp"
#include "SaiContext.hpp"
#include "X3DExecutionContext.hpp"
#include "BrowserServices.hpp"
#include "X3DDocument.hpp"
#include "X3DScene.hpp"
#include "InlineExpand.hpp"
#include "Layering.hpp"
#include "X3DProto.hpp"
#include "ProfileFit.hpp"

#include "x3d/nodes/Script.hpp"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cerrno>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <unordered_set>
#include <vector>

#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

namespace x3d::x3drc {

using runtime::SaiContext;
using runtime::ScriptHandle;
using runtime::kInvalidScriptHandle;
using Clock = std::chrono::steady_clock;
using NodePtr = std::shared_ptr<nodes::X3DNode>;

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

/// Digits only, no sign, no trailing text.
std::optional<std::uint64_t> decimal(std::string_view s) {
  if (s.empty() || s.size() > 19) return std::nullopt;
  std::uint64_t v = 0;
  for (char c : s) {
    if (c < '0' || c > '9') return std::nullopt;
    v = v * 10 + static_cast<std::uint64_t>(c - '0');
  }
  return v;
}

/// A JSON number that is a whole number within [lo, hi], or nothing. Ids and
/// counts come from the host, and converting an out-of-range double to an
/// integer type is undefined.
std::optional<std::int64_t> wholeNumber(const JsonValue *v, double lo = -9007199254740991.0,
                                        double hi = 9007199254740991.0) {
  if (!v || !v->isNumber() || !(v->number >= lo && v->number <= hi) || v->number != std::trunc(v->number))
    return std::nullopt;
  return static_cast<std::int64_t>(v->number);
}

std::optional<ScriptHandle> scriptHandleOf(const JsonValue *v) {
  if (!v || !v->isString() || v->str().rfind("s-", 0) != 0) return std::nullopt;
  return decimal(std::string_view(v->str()).substr(2));
}

/// Node handles on this wire: "n-<slot>-<generation>" of the runtime's NodeId.
std::string nodeHandle(runtime::NodeId id) {
  return "n-" + std::to_string(id.slot) + "-" + std::to_string(id.generation);
}

std::optional<runtime::NodeId> nodeIdOf(std::string_view h) {
  if (h.rfind("n-", 0) != 0) return std::nullopt;
  h.remove_prefix(2);
  const auto dash = h.find('-');
  if (dash == std::string_view::npos) return std::nullopt;
  auto slot = decimal(h.substr(0, dash));
  auto gen = decimal(h.substr(dash + 1));
  if (!slot || !gen || *slot > UINT32_MAX || *gen > UINT32_MAX || *gen == 0) return std::nullopt;
  return runtime::NodeId{static_cast<std::uint32_t>(*slot), static_cast<std::uint32_t>(*gen)};
}

/// A JSON value written back out (for echoing a request id).
std::string jsonText(const JsonValue &v) {
  switch (v.type) {
  case JsonType::Null: return "null";
  case JsonType::Bool: return boolean(v.boolean);
  case JsonType::Number: return std::string(v.numberLexeme()).empty() ? number(v.number) : std::string(v.numberLexeme());
  case JsonType::String: return quote(v.str());
  case JsonType::Array: {
    Arr a;
    for (const auto &e : v.array()) a.raw(jsonText(e));
    return a.done();
  }
  case JsonType::Object: {
    Obj o;
    for (const auto &[k, e] : v.object()) o.raw(k, jsonText(e));
    return o.done();
  }
  }
  return "null";
}

const char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string base64(std::string_view in) {
  std::string out;
  out.reserve((in.size() + 2) / 3 * 4);
  std::size_t i = 0;
  for (; i + 2 < in.size(); i += 3) {
    const unsigned v = (static_cast<unsigned>(static_cast<unsigned char>(in[i])) << 16) |
                       (static_cast<unsigned>(static_cast<unsigned char>(in[i + 1])) << 8) |
                       static_cast<unsigned char>(in[i + 2]);
    out += kB64[v >> 18];
    out += kB64[(v >> 12) & 63];
    out += kB64[(v >> 6) & 63];
    out += kB64[v & 63];
  }
  if (i < in.size()) {
    unsigned v = static_cast<unsigned>(static_cast<unsigned char>(in[i])) << 16;
    if (i + 1 < in.size()) v |= static_cast<unsigned>(static_cast<unsigned char>(in[i + 1])) << 8;
    out += kB64[v >> 18];
    out += kB64[(v >> 12) & 63];
    out += i + 1 < in.size() ? kB64[(v >> 6) & 63] : '=';
    out += '=';
  }
  return out;
}

bool isClassFile(const std::string &s) {
  return s.size() >= 4 && static_cast<unsigned char>(s[0]) == 0xCA && static_cast<unsigned char>(s[1]) == 0xFE &&
         static_cast<unsigned char>(s[2]) == 0xBA && static_cast<unsigned char>(s[3]) == 0xBE;
}

struct RpcError {
  int code = 0;
  std::string kind;
  std::string message;
};

std::string errorJson(const RpcError &e) {
  Obj o;
  o.num("code", e.code).str("message", e.message);
  if (!e.kind.empty()) o.raw("data", Obj().str("kind", e.kind).done());
  return o.done();
}

std::string response(const JsonValue &id, const std::string &result) {
  return Obj().str("jsonrpc", "2.0").raw("id", jsonText(id)).raw("result", result).done();
}

std::string errorResponse(const std::string &idText, const RpcError &e) {
  return Obj().str("jsonrpc", "2.0").raw("id", idText).raw("error", errorJson(e)).done();
}

} // namespace

struct ProxyScriptEngine::Impl {
  ScriptHostOptions options;
  ProxyScriptEngine &engine;
  int fd = -1;
  pid_t pid = -1;
  bool everStarted = false;
  bool busy = false; ///< a call overran its budget; its reply has not arrived
  std::int64_t busyId = 0;
  Clock::time_point busySince;
  bool restarting = false;
  /// The host died during a cascade; it is restarted no sooner than the next
  /// timestamp, so one cascade never pays for a JVM start after a crash.
  bool deathPending = false;
  double diedAt = 0;
  std::deque<Clock::time_point> restartTimes;
  std::string inbuf, lastError;
  std::int64_t nextId = 1;
  ScriptHostStats stats;

  struct Slot {
    nodes::Script *node = nullptr;
    SaiContext *sai = nullptr;
    std::string source;   ///< as load() received it, for a reload after a restart
    std::string classUrl; ///< the url entry the class file came from, for sai.loadClass
    std::string urlEntry; ///< the url entry ScriptSystem loaded, empty when not known
    /// Lifecycle hooks the program implements (script.load's `hooks`); the
    /// runtime skips calls to the others. Absent `hooks` means all of them.
    bool initialize = true, prepareEvents = true, eventsProcessed = true;
    /// Node handles this Script was given (field values, events, getNode).
    /// It may name only these: a handle is a guessable slot number, so an
    /// unissued one would otherwise reach any node in the context.
    mutable std::unordered_set<std::uint64_t> issued;
    bool wasIssued(runtime::NodeId id) const { return issued.count(issueKey(id)) != 0; }
    void issue(runtime::NodeId id) const { issued.insert(issueKey(id)); }
    static std::uint64_t issueKey(runtime::NodeId id) {
      return (std::uint64_t(id.slot) << 32) | id.generation;
    }
    /// Fields of other nodes the program listens to: watch id -> listener.
    std::map<std::uint64_t, runtime::X3DExecutionContext::ListenerId> watches;
  };
  std::uint64_t nextWatch = 1;
  /// Expires with the engine, so a context listener that outlives it does nothing.
  std::shared_ptr<int> alive = std::make_shared<int>(0);

  /// Stop every listener of the Script, as its program instance goes away.
  void dropWatches(Slot &slot) {
    for (const auto &[watch, listener] : slot.watches) slot.sai->context().removeListener(listener);
    slot.watches.clear();
  }

  /// A watched field was delivered to: tell the program (script.notify), whose
  /// writes join the cascade at that timestamp like those of any other call.
  void notifyWatch(ScriptHandle h, std::uint64_t watch, double time) {
    auto it = scripts.find(h);
    if (it == scripts.end() || !running() || busy) return;
    Reply r = call(h, "script.notify", Obj().num("watch", static_cast<double>(watch)).num("time", time),
                   engine.callBudget());
    applyOutputs(h, r);
  }
  std::map<ScriptHandle, Slot> scripts;
  ScriptHandle nextHandle = 1;

  /// Requests outstanding, innermost last. A nested sai.* call names the
  /// request it belongs to (`call`) and its script.
  struct Frame {
    ScriptHandle script;
    std::int64_t id;
    Clock::time_point deadline;
    std::size_t nested = 0;
  };
  std::vector<Frame> active;

  Impl(ScriptHostOptions o, ProxyScriptEngine &e) : options(std::move(o)), engine(e) {}
  ~Impl() { stop(false); }

  void note(const std::string &line) {
    lastError = line;
    if (options.log) options.log(line);
  }

  bool running() const { return fd >= 0; }

  // ---- process -------------------------------------------------------------

  bool spawn() {
    everStarted = true;
    inbuf.clear();
    busy = false;
    if (options.command.empty()) return fail("script host: no command");
    // argv is built before fork: the child may only make async-signal-safe calls.
    std::vector<char *> argv;
    for (auto &a : options.command) argv.push_back(const_cast<char *>(a.c_str()));
    argv.push_back(nullptr);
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
      // Nothing of the embedder's leaks into the host but stderr.
      bool closed = false;
#ifdef SYS_close_range
      closed = ::syscall(SYS_close_range, 3u, ~0u, 0u) == 0;
#endif
      if (!closed) {
        const long max = ::sysconf(_SC_OPEN_MAX);
        for (long f = 3; f < (max > 0 && max < 65536 ? max : 65536); ++f) ::close(static_cast<int>(f));
      }
      ::execvp(argv[0], argv.data());
      ::_exit(127);
    }
    ::close(sv[1]);
    fd = sv[0];
    ::fcntl(fd, F_SETFL, ::fcntl(fd, F_GETFL) | O_NONBLOCK);
    // The host speaks first: session.hello, as any X3DRC client.
    const auto deadline = Clock::now() + options.startBudget;
    std::string line;
    if (!readLine(line, deadline)) return fail("script host: no session.hello (" + lastError + ")");
    x3d::json::Document msg;
    try {
      msg = json::parseComplete(line);
    } catch (const std::exception &) {
      return fail("script host: malformed session.hello");
    }
    const JsonValue *method = msg->member("method");
    const JsonValue *id = msg->member("id");
    if (!method || !method->isString() || method->str() != "session.hello" || !id)
      return fail("script host: the first message must be session.hello");
    const JsonValue *params = msg->member("params");
    const JsonValue *want = params ? params->member("want") : nullptr;
    const bool wantsHost = want && want->isArray() &&
                           std::any_of(want->array().begin(), want->array().end(),
                                       [](const auto &w) { return w.isString() && w.str() == "script.host"; });
    if (!wantsHost) {
      sendLine(errorResponse(jsonText(*id), {-32012, "denied", "this connection only serves script.host"}), deadline);
      return fail("script host: hello did not ask for script.host");
    }
    Arr granted;
    granted.str("script.host");
    if (!sendLine(response(*id, Obj()
                                    .str("protocol", "0.1")
                                    .raw("server", Obj().str("name", "x3d-cpp").done())
                                    .str("role", "scriptHost")
                                    .raw("granted", granted.done())
                                    .done()),
                  deadline))
      return fail("script host: hello reply not taken");
    return true;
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
      deathPending = true;
    }
    busy = false;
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
  }

  void hostGone(const std::string &why) {
    if (!running()) return;
    int status = 0;
    std::string how = why;
    // The host's socket closes as it exits; give the exit a moment to land.
    pid_t reaped = 0;
    for (int i = 0; pid > 0 && i < 40 && (reaped = ::waitpid(pid, &status, WNOHANG)) == 0; ++i) ::usleep(5000);
    if (pid > 0 && reaped == pid) {
      pid = -1;
      how = WIFEXITED(status)     ? "exited with status " + std::to_string(WEXITSTATUS(status))
            : WIFSIGNALED(status) ? "was killed by signal " + std::to_string(WTERMSIG(status))
                                  : why;
    }
    note("script host " + how);
    stop(false);
  }

  /// Make sure a host is up and answering. A busy host gets its late reply
  /// drained; one busy past hangLimit, or gone, is (re)started within the
  /// restart allowance, and its Scripts are reloaded and re-initialized.
  bool ensureHost(bool allowRestart, double sceneTime) {
    if (running() && busy) {
      drainBusy();
      if (running() && busy) {
        if (Clock::now() - busySince < options.hangLimit) return false;
        note("script host: no reply for " + std::to_string(options.hangLimit.count()) + " ms; killed");
        stop(true);
        deathPending = false; // it already cost hangLimit: restart now
        diedAt = sceneTime - 1;
      }
    }
    if (running()) return true;
    if (!everStarted) return allowRestart && spawn();
    if (deathPending) {
      deathPending = false;
      diedAt = sceneTime;
    }
    if (!allowRestart || restarting || scripts.empty() || !(sceneTime > diedAt)) return false;
    const auto now = Clock::now();
    while (!restartTimes.empty() && now - restartTimes.front() > options.restartWindow) restartTimes.pop_front();
    if (static_cast<int>(restartTimes.size()) >= options.maxRestarts) return false;
    restartTimes.push_back(now);
    ++stats.restarts;
    if (!spawn()) return false;
    note("script host restarted; reloading " + std::to_string(scripts.size()) + " scripts (their state is lost)");
    restarting = true;
    std::vector<ScriptHandle> handles;
    for (auto &entry : scripts) {
      dropWatches(entry.second); // the new process has no listeners
      handles.push_back(entry.first);
    }
    for (ScriptHandle h : handles) {
      if (!running()) break;
      if (!sendLoad(h)) {
        dropWatches(scripts.at(h));
        scripts.erase(h);
        continue;
      }
      // Nested calls during the load may have retired this Script.
      auto it = scripts.find(h);
      if (it != scripts.end() && it->second.initialize)
        lifecycle(h, "script.initialize", Obj().num("time", it->second.sai->currentTime()));
    }
    restarting = false;
    return running();
  }

  /// Read what the busy host has sent, without waiting, up to a bound: a
  /// host that never stops sending cannot hold the runtime here either.
  void drainBusy() {
    std::string line;
    for (int i = 0; i < 1024 && running() && busy && readLine(line, Clock::now()); ++i) handleStray(line);
  }

  /// A message that arrived while no request of ours waits for it.
  void handleStray(const std::string &line) {
    x3d::json::Document msg;
    try {
      msg = json::parseComplete(line);
    } catch (const std::exception &) {
      return;
    }
    const JsonValue *mid = msg->member("id");
    if (msg->member("method")) {
      if (mid)
        sendLine(errorResponse(jsonText(*mid), {-32025, "not_in_callback", "no call of the runtime is waiting"}),
                 Clock::now());
      return;
    }
    if (busy && wholeNumber(mid) == busyId) {
      busy = false;
      note("script host: late reply to request " + std::to_string(busyId) + " discarded; host answering again");
    }
  }

  // ---- framing -------------------------------------------------------------

  static int waitMs(Clock::time_point deadline) {
    if (deadline == Clock::time_point::max()) return -1;
    const auto left = std::chrono::duration_cast<std::chrono::milliseconds>(deadline - Clock::now()).count();
    return left <= 0 ? 0 : static_cast<int>(std::min<long long>(left, 1 << 30));
  }

  /// Write one message, giving up at `deadline`: a host that stopped reading
  /// cannot hold the runtime past its budget.
  bool sendLine(const std::string &message, Clock::time_point deadline) {
    if (fd < 0) return false;
    std::string out = message;
    out += '\n';
    std::size_t off = 0;
    while (off < out.size()) {
      const ssize_t n = ::send(fd, out.data() + off, out.size() - off, MSG_NOSIGNAL);
      if (n > 0) {
        off += static_cast<std::size_t>(n);
        continue;
      }
      if (n < 0 && errno == EINTR) continue;
      if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
        const int wait = waitMs(deadline);
        if (wait == 0) {
          lastError = "write timeout";
          // Half a message on the wire cannot be taken back.
          if (off > 0) {
            note("script host stopped reading mid-message; killed");
            stop(true);
          }
          return false;
        }
        pollfd p{fd, POLLOUT, 0};
        ::poll(&p, 1, wait);
        continue;
      }
      hostGone("stopped reading");
      return false;
    }
    return true;
  }

  /// One line from the host, or false on timeout, end of input or overflow.
  bool readLine(std::string &line, Clock::time_point deadline) {
    while (true) {
      const auto nl = inbuf.find('\n');
      if (nl != std::string::npos) {
        if (nl > options.maxMessageBytes) {
          hostGone("sent a message over maxMessageBytes");
          return false;
        }
        line = inbuf.substr(0, nl);
        inbuf.erase(0, nl + 1);
        return true;
      }
      if (inbuf.size() > options.maxMessageBytes) {
        hostGone("sent a message over maxMessageBytes");
        return false;
      }
      if (fd < 0) return false;
      char buf[65536];
      const ssize_t n = ::recv(fd, buf, sizeof buf, 0);
      if (n > 0) {
        inbuf.append(buf, static_cast<std::size_t>(n));
        continue;
      }
      if (n == 0) {
        hostGone("closed the connection");
        return false;
      }
      if (errno == EINTR) continue;
      if (errno != EAGAIN && errno != EWOULDBLOCK) {
        hostGone(std::string("read failed: ") + std::strerror(errno));
        return false;
      }
      const int wait = waitMs(deadline);
      if (wait == 0) {
        lastError = "timeout";
        return false;
      }
      pollfd p{fd, POLLIN, 0};
      ::poll(&p, 1, wait);
    }
  }

  // ---- requests ------------------------------------------------------------

  struct Reply {
    bool ok = false;
    x3d::json::Document msg; ///< the whole response, owns `result`
    const JsonValue *result = nullptr;
    std::string error;
  };

  /// Send `method` for `script` and serve the host's nested requests until
  /// its response arrives. Overrunning the budget marks the host busy (the
  /// Script gets an error, the cascade goes on); see ensureHost.
  Reply call(ScriptHandle script, const std::string &method, Obj params, std::chrono::milliseconds budget,
             bool allowRestart = true) {
    Reply reply;
    if (active.size() >= options.maxCallDepth) {
      reply.error = "calls nested too deep";
      note("script " + idOf(script) + " " + method + ": " + reply.error);
      return reply;
    }
    double sceneTime = 0;
    try {
      auto slot = scripts.find(script);
      if (slot != scripts.end()) sceneTime = slot->second.sai->currentTime();
    } catch (const std::exception &) {
      allowRestart = false; // the context is retiring
    }
    if (!ensureHost(allowRestart, sceneTime)) {
      ++stats.dropped;
      reply.error = busy ? "script host busy" : "script host not running";
      return reply;
    }
    const std::int64_t id = nextId++;
    params.str("script", idOf(script));
    const auto t0 = Clock::now();
    const auto deadline = budget.count() > 0 ? t0 + budget : Clock::time_point::max();
    if (!sendLine(Obj().str("jsonrpc", "2.0").num("id", id).str("method", method).raw("params", params.done()).done(),
                  deadline)) {
      if (running()) {
        note("script host: " + method + " for " + idOf(script) + " not taken within budget; host killed");
        stop(true);
      }
      reply.error = lastError;
      return reply;
    }
    active.push_back(Frame{script, id, deadline});
    struct Pop {
      std::vector<Frame> &v;
      ~Pop() { v.pop_back(); }
    } pop{active};
    std::string line;
    while (running()) {
      // A host that keeps talking still runs out of time.
      if (!readLine(line, deadline) || Clock::now() > deadline) {
        if (running()) {
          busy = true;
          busyId = id;
          busySince = Clock::now();
          note("script " + idOf(script) + " " + method + ": no reply within " + std::to_string(budget.count()) +
               " ms; host busy, events dropped until it answers");
        }
        reply.error = lastError;
        return reply;
      }
      x3d::json::Document msg;
      try {
        msg = json::parseComplete(line);
      } catch (const std::exception &e) {
        sendLine(errorResponse("null", {-32700, "", e.what()}), deadline);
        // We cannot tell what it answered: end this call as a script error.
        // A reply that still comes for `id` no longer matches anything.
        reply.error = std::string("malformed message from host: ") + e.what();
        note("script " + idOf(script) + " " + method + ": " + reply.error);
        return reply;
      }
      if (!msg->isObject()) continue;
      const JsonValue *mid = msg->member("id");
      if (const JsonValue *m = msg->member("method"); m && m->isString()) {
        serveNested(std::string(m->str()), msg->member("params"), mid);
        continue;
      }
      const auto replyId = wholeNumber(mid);
      if (!replyId) continue;
      const std::int64_t rid = *replyId;
      if (busy && rid == busyId) {
        busy = false;
        continue;
      }
      if (rid != id) continue;
      ++stats.calls;
      if (options.recordTimings) {
        const double took = std::chrono::duration<double>(Clock::now() - t0).count();
        stats.callSeconds.push_back(took);
        if (method == "script.invoke") stats.invokeSeconds.push_back(took);
      }
      if (const JsonValue *err = msg->member("error")) {
        const JsonValue *text = err->member("message");
        reply.error = text && text->isString() ? text->str() : "script error";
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

  /// Post the reply's `outputs` ([{field, value}], one per field, in first-
  /// write order) as the Script's own writes: events at the current timestamp.
  void applyOutputs(ScriptHandle script, const Reply &reply) {
    if (!reply.ok || !reply.result) return;
    const JsonValue *outputs = reply.result->member("outputs");
    if (!outputs || !outputs->isArray()) return;
    for (const auto &o : outputs->array()) {
      auto slot = scripts.find(script);
      if (slot == scripts.end()) return; // an output unloaded it
      const JsonValue *field = o.member("field");
      const JsonValue *value = o.member("value");
      if (!field || !field->isString() || !value) continue;
      RpcError err;
      try {
        write(*slot->second.sai, slot->second, slot->second.node, std::string(field->str()), *value, err);
      } catch (const std::exception &e) {
        err = {-32603, "", e.what()};
      }
      if (err.code) note("script " + idOf(script) + " output " + std::string(field->str()) + ": " + err.message);
    }
  }

  // ---- values ----------------------------------------------------------------

  std::string encodeNode(const Slot &slot, const NodePtr &n) {
    if (!n) return "null";
    const runtime::NodeId nid = slot.sai->context().idOf(n);
    if (!nid) return "null";
    slot.issue(nid);
    return Obj().str("$ref", nodeHandle(nid)).done();
  }

  /// The wire form of a boxed field value; node values as {"$ref": handle}.
  std::optional<std::string> encodeAny(const Slot &slot, core::X3DFieldType type, const std::any &v) {
    if (type == core::X3DFieldType::SFNode) {
      const NodePtr *n = std::any_cast<NodePtr>(&v);
      return n ? encodeNode(slot, *n) : std::string("null");
    }
    if (type == core::X3DFieldType::MFNode) {
      Arr a;
      if (const auto *ns = std::any_cast<std::vector<NodePtr>>(&v))
        for (const NodePtr &n : *ns) a.raw(encodeNode(slot, n));
      return a.done();
    }
    auto fv = runtime::FieldValue::fromAny(type, v);
    if (!fv) return std::nullopt;
    return encodeValue(*fv);
  }

  /// `null` or {"$ref": handle} to a live node, as a shared pointer.
  std::optional<NodePtr> decodeNode(const Slot &slot, const JsonValue &j, RpcError &err) {
    if (j.isNull()) return NodePtr{};
    const JsonValue *ref = j.member("$ref");
    auto nid = ref && ref->isString() ? nodeIdOf(ref->str()) : std::nullopt;
    NodePtr n = nid && slot.wasIssued(*nid) ? slot.sai->context().lockById(*nid) : NodePtr{};
    if (!n) {
      err = {-32014, "stale_handle", "not a live node reference"};
      return std::nullopt;
    }
    return n;
  }

  std::optional<std::any> decodeAny(const Slot &slot, core::X3DFieldType type, const JsonValue &value,
                                    RpcError &err) {
    if (type == core::X3DFieldType::SFNode) {
      auto n = decodeNode(slot, value, err);
      if (!n) return std::nullopt;
      return std::any(*n);
    }
    if (type == core::X3DFieldType::MFNode) {
      if (!value.isArray()) {
        err = {-32015, "invalid_value", "MFNode is an array of references"};
        return std::nullopt;
      }
      std::vector<NodePtr> out;
      for (const auto &e : value.array()) {
        auto n = decodeNode(slot, e, err);
        if (!n) return std::nullopt;
        out.push_back(*n);
      }
      return std::any(std::move(out));
    }
    Decoded d = decodeValue(type, value);
    if (!d.value) {
      err = {-32015, "invalid_value", d.error.message};
      return std::nullopt;
    }
    return d.value->toAny();
  }

  /// A write by the Script. To itself: only its own outputOnly and
  /// inputOutput author fields, as in-process script code can (never
  /// directOutput, url, load, mustEvaluate). To another node: SaiContext's
  /// directOutput gate.
  bool write(SaiContext &sai, const Slot &self, nodes::X3DNode *node, const std::string &field,
             const JsonValue &value, RpcError &err) {
    auto info = sai.fieldInfo(*node, field);
    if (!info) {
      err = {-32013, "not_found", "no field " + field};
      return false;
    }
    if (node == self.node) {
      bool output = false;
      for (const core::FieldInfo &f : sai.context().authorFields().authorFields(*self.node))
        if (f.x3dName == info->x3dName)
          output = f.access == core::AccessType::OutputOnly || f.access == core::AccessType::InputOutput;
      if (!output) {
        err = {-32017, "access", "a Script writes only its own outputOnly and inputOutput author fields"};
        return false;
      }
    }
    auto v = decodeAny(self, info->type, value, err);
    if (!v) return false;
    // Record a self-write before posting it, as the in-process engines do: an
    // outputOnly author field has no setter, so the store holds its value.
    if (node == self.node) sai.context().authorFields().setValue(*node, info->x3dName, *v);
    sai.setField(node, info->x3dName, std::move(*v));
    return true;
  }

  // ---- nested sai.* requests from the host ----------------------------------

  void serveNested(const std::string &method, const JsonValue *params, const JsonValue *id) {
    ++stats.nested;
    std::string result;
    RpcError err;
    try {
      result = dispatch(method, params, err);
    } catch (const std::invalid_argument &e) {
      // SaiContext::addRoute: INVALID_NODE / INVALID_FIELD, direction or type.
      const std::string what = e.what();
      err = what.find("type") != std::string::npos ? RpcError{-32016, "type_mismatch", what}
                                                   : RpcError{-32013, "not_found", what};
    } catch (const std::logic_error &e) {
      const std::string what = e.what();
      err = what.find("directOutput") != std::string::npos ? RpcError{-32012, "denied", what}
                                                           : RpcError{-32603, "", what};
    } catch (const std::exception &e) {
      err = {-32603, "", e.what()};
    }
    if (!id) return; // a notification
    const auto deadline = active.empty() ? Clock::now() + std::chrono::milliseconds(100) : active.back().deadline;
    sendLine(err.code ? errorResponse(jsonText(*id), err) : response(*id, result), deadline);
  }

  /// The Script a nested request acts for: it must name a request of ours
  /// that is still waiting, and that request's script.
  Slot *callerOf(const JsonValue *params, RpcError &err) {
    const auto h = params ? scriptHandleOf(params->member("script")) : std::nullopt;
    const auto callId = params ? wholeNumber(params->member("call")) : std::nullopt;
    if (!h || !callId) {
      err = {-32602, "", "params.script and params.call are required"};
      return nullptr;
    }
    const std::int64_t cid = *callId;
    auto frame = std::find_if(active.begin(), active.end(), [&](const Frame &f) { return f.id == cid; });
    if (frame == active.end() || frame->script != *h) {
      err = {-32025, "not_in_callback", "sai.* calls are valid only while the runtime waits on that call"};
      return nullptr;
    }
    auto it = scripts.find(*h);
    if (it == scripts.end()) {
      err = {-32013, "not_found", "no such script"};
      return nullptr;
    }
    if (++frame->nested > options.maxNestedPerCall) {
      err = {-32022, "resource_limit", "maxNestedPerCall"};
      return nullptr;
    }
    return &it->second;
  }

  /// "$self", a node handle "$n-…", or a DEF name in options.scene.
  nodes::X3DNode *resolve(const Slot &caller, const JsonValue *at, RpcError &err) {
    if (!at || !at->isString()) {
      err = {-32602, "", "missing node address"};
      return nullptr;
    }
    if (at->str() == "$self") return caller.node;
    std::string why;
    auto addr = parseAddress(at->str(), why);
    if (!addr || addr->hasField) {
      err = {-32602, "", addr ? "a node address has no field part here" : why};
      return nullptr;
    }
    nodes::X3DNode *n = nullptr;
    if (!addr->handle.empty()) {
      auto nid = nodeIdOf(addr->handle);
      n = nid && caller.wasIssued(*nid) ? caller.sai->context().nodeById(*nid) : nullptr;
      if (!n) err = {-32014, "stale_handle", "no live node " + std::string(at->str())};
      return n;
    }
    if (!addr->path.contexts.empty()) {
      // Names inside Inlines belong to those scenes' Scripts.
      err = {-32012, "denied", "Inline-qualified names are not resolved for Scripts"};
      return nullptr;
    }
    n = options.scene ? runtime::findByPath(*options.scene, addr->path) : nullptr;
    if (!n) err = {-32013, "not_found", "no node " + std::string(at->str())};
    return n;
  }

  std::optional<std::string> str(const JsonValue *params, const char *key, RpcError &err) {
    const JsonValue *v = params ? params->member(key) : nullptr;
    if (v && v->isString()) return std::string(v->str());
    err = {-32602, "", std::string("params.") + key + " must be a string"};
    return std::nullopt;
  }

  std::string dispatch(const std::string &method, const JsonValue *params, RpcError &err) {
    Slot *caller = callerOf(params, err);
    if (!caller) return {};
    SaiContext &sai = *caller->sai;
    if (method == "sai.print") {
      if (const std::optional<std::string> m = str(params, "message", err)) sai.print(*m);
      return "{}";
    }
    if (method == "sai.loadClass") return loadClass(*caller, params, err);
    if (method == "sai.browser") return browserCall(*caller, params, err);
    if (method == "sai.watch") {
      nodes::X3DNode *node = resolve(*caller, params->member("at"), err);
      const std::optional<std::string> field = node ? str(params, "field", err) : std::nullopt;
      if (!field) return {};
      if (caller->watches.size() >= options.maxWatchesPerScript) {
        err = {-32022, "resource_limit", "maxWatchesPerScript"};
        return {};
      }
      ScriptHandle h = kInvalidScriptHandle;
      for (const auto &[handle, slot] : scripts)
        if (&slot == caller) h = handle;
      const std::uint64_t watch = nextWatch++;
      caller->watches[watch] = sai.context().observe(
          node, *field, [this, h, watch, token = std::weak_ptr<int>(alive)](const auto &ev) {
            if (!token.expired()) notifyWatch(h, watch, ev.time);
          });
      return Obj().num("watch", static_cast<double>(watch)).done();
    }
    if (method == "sai.unwatch") {
      const JsonValue *w = params->member("watch");
      const auto id = wholeNumber(w, 0);
      auto it = id ? caller->watches.find(static_cast<std::uint64_t>(*id)) : caller->watches.end();
      if (it == caller->watches.end()) {
        err = {-32013, "not_found", "no such watch"};
        return {};
      }
      sai.context().removeListener(it->second);
      caller->watches.erase(it);
      return "{}";
    }
    if (method == "sai.addRoute" || method == "sai.deleteRoute") {
      const JsonValue *from = params->member("from");
      const JsonValue *to = params->member("to");
      nodes::X3DNode *a = resolve(*caller, from ? from->member("at") : nullptr, err);
      const std::optional<std::string> af = a ? str(from, "field", err) : std::nullopt;
      nodes::X3DNode *b = af ? resolve(*caller, to ? to->member("at") : nullptr, err) : nullptr;
      const std::optional<std::string> bf = b ? str(to, "field", err) : std::nullopt;
      if (!bf) return {};
      if (method == "sai.addRoute") sai.addRoute(a, *af, b, *bf);
      else sai.deleteRoute(a, *af, b, *bf);
      return "{}";
    }
    if (method != "sai.getNode" && method != "sai.getField" && method != "sai.setField" &&
        method != "sai.fieldInfo") {
      err = {-32601, "", "unknown method " + method};
      return {};
    }
    nodes::X3DNode *node = resolve(*caller, params->member("at"), err);
    if (!node) return {};
    if (method == "sai.getNode") {
      // A DEF'd node is issued from its owner, so the handle can also be
      // passed back as a node value (decodeNode needs the owning pointer).
      runtime::NodeId nid{};
      if (options.scene)
        for (const auto &[name, ptr] : options.scene->defs)
          if (ptr.get() == node) nid = sai.context().idOf(ptr);
      if (!nid) nid = sai.context().idOf(node);
      if (!nid) {
        // A node the Script created and has not inserted: the handle it came by.
        const JsonValue *at = params->member("at");
        std::string why;
        auto addr = parseAddress(at->str(), why);
        if (addr && !addr->handle.empty())
          if (auto h = nodeIdOf(addr->handle); h && caller->wasIssued(*h)) nid = *h;
      }
      if (!nid) {
        err = {-32013, "not_found", "node has no identity"};
        return {};
      }
      caller->issue(nid);
      return Obj().str("node", nodeHandle(nid)).str("type", node->nodeTypeName()).done();
    }
    const std::optional<std::string> field = str(params, "field", err);
    if (!field) return {};
    if (method == "sai.setField") {
      const JsonValue *value = params->member("value");
      if (!value) {
        err = {-32602, "", "params.value is required"};
        return {};
      }
      write(sai, *caller, node, *field, *value, err);
      return "{}";
    }
    auto info = sai.fieldInfo(*node, *field);
    if (!info) {
      err = {-32013, "not_found", "no field " + *field};
      return {};
    }
    if (method == "sai.fieldInfo")
      return Obj()
          .str("name", info->x3dName)
          .str("type", wireTypeName(info->type))
          .str("access", accessName(info->access))
          .done();
    if (!info->get) {
      err = {-32017, "access", "cannot read " + *field};
      return {};
    }
    std::optional<std::string> v;
    if (isValueType(info->type)) {
      if (auto fv = runtime::readFieldValue(*node, *info)) v = encodeValue(*fv);
    } else {
      v = encodeAny(*caller, info->type, info->get(*node));
    }
    if (!v) {
      err = {-32603, "", "unreadable value"};
      return {};
    }
    return Obj().str("type", wireTypeName(info->type)).raw("value", *v).done();
  }

  /// The running scene, as ScriptSystem gives it to the Script.
  runtime::Scene *sceneOf(SaiContext &sai, RpcError &err) {
    runtime::Scene *scene = sai.browserHooks().scene ? sai.browserHooks().scene() : nullptr;
    if (!scene) err = {-32013, "not_found", "this host provides no scene"};
    return scene;
  }

  /// Edits of the DEF table and the document head change the scene, as
  /// addRootNode does, so they take the same directOutput grant.
  static bool mayChangeScene(SaiContext &sai, const std::string &op, RpcError &err) {
    if (sai.script().getDirectOutput()) return true;
    err = {-32012, "denied", op + ": Script directOutput=FALSE forbids changing the scene"};
    return false;
  }

  std::string nodeValue(const Slot &slot, const NodePtr &n) {
    return Obj().raw("value", encodeNode(slot, n)).done();
  }

  static std::string componentList(const std::vector<runtime::Component> &components) {
    Arr a;
    for (const auto &c : components) a.raw(Obj().str("name", c.name).num("level", c.level).done());
    return a.done();
  }

  /// `sai.browser`: the Browser and execution-context services. `op` names
  /// a runtime::browser service (the table the ECMAScript Browser uses, args
  /// in its field types) or one of the host services below.
  std::string browserCall(Slot &caller, const JsonValue *params, RpcError &err) {
    const std::optional<std::string> op = str(params, "op", err);
    if (!op) return {};
    SaiContext &sai = *caller.sai;
    std::vector<const JsonValue *> in;
    if (const JsonValue *args = params->member("args"); args && args->isArray())
      for (const auto &e : args->array()) in.push_back(&e);
    const auto text = [&](std::size_t i) -> std::optional<std::string> {
      if (i < in.size() && in[i]->isString()) return std::string(in[i]->str());
      err = {-32602, "", "args[" + std::to_string(i) + "] must be a string"};
      return std::nullopt;
    };
    if (const auto *service = runtime::browser::findOp(*op)) {
      if (in.size() != service->args.size()) {
        err = {-32602, "", *op + " takes " + std::to_string(service->args.size()) + " arguments"};
        return {};
      }
      std::vector<std::any> args;
      for (std::size_t i = 0; i < in.size(); ++i) {
        auto v = decodeAny(caller, service->args[i], *in[i], err);
        if (!v) return {};
        args.push_back(std::move(*v));
      }
      std::any result = service->call(sai, args);
      if (!service->result) return Obj().raw("value", "null").done();
      auto v = encodeAny(caller, *service->result, result);
      if (!v) {
        err = {-32603, "", "unencodable result"};
        return {};
      }
      return Obj().raw("value", *v).done();
    }
    if (*op == "currentFrameRate")
      return Obj().num("value", sai.currentFrameRate()).done();
    if (*op == "createX3DFromString") {
      const std::optional<std::string> t = text(0);
      if (!t) return {};
      auto v = encodeAny(caller, core::X3DFieldType::MFNode, std::any(sai.createX3DFromString(*t)));
      return Obj().raw("value", *v).done();
    }
    if (*op == "routes") {
      Arr a;
      sai.context().graph().forEachRoute([&](const runtime::FieldAddress &from,
                                             const runtime::FieldAddress &to) {
        const auto end = [&](const runtime::FieldAddress &e) {
          const runtime::NodeId nid = sai.context().idOf(e.node);
          if (nid) caller.issue(nid);
          return Obj().str("node", nid ? nodeHandle(nid) : std::string()).str("field", e.field).done();
        };
        if (sai.context().idOf(from.node) && sai.context().idOf(to.node))
          a.raw(Obj().raw("from", end(from)).raw("to", end(to)).done());
      });
      return Obj().raw("value", a.done()).done();
    }
    if (*op == "fieldDefinitions") {
      // [address]: "$self" or a node handle, as sai.getField takes.
      nodes::X3DNode *node = resolve(caller, in.empty() ? nullptr : in[0], err);
      if (!node) return {};
      Arr a;
      const auto add = [&](const core::FieldInfo &f) {
        a.raw(Obj().str("name", f.x3dName).str("type", wireTypeName(f.type)).str("access", accessName(f.access)).done());
      };
      for (const auto &f : node->fields()) add(f);
      for (const auto &f : sai.context().authorFields().authorFields(*node)) add(f);
      return Obj().raw("value", a.done()).done();
    }
    if (*op == "namedNodes" || *op == "exportedNodes") {
      runtime::Scene *scene = sceneOf(sai, err);
      if (!scene) return {};
      std::vector<std::string> names;
      if (*op == "namedNodes") {
        for (const auto &[name, node] : scene->defs)
          if (node) names.push_back(name);
      } else {
        for (const auto &e : scene->exports) names.push_back(e.as.empty() ? e.localDEF : e.as);
      }
      std::sort(names.begin(), names.end());
      Arr a;
      for (const auto &n : names) a.str(n);
      return Obj().raw("value", a.done()).done();
    }
    if (*op == "exportedNode" || *op == "importedNode") {
      const std::optional<std::string> name = text(0);
      runtime::Scene *scene = name ? sceneOf(sai, err) : nullptr;
      if (!scene) return {};
      std::string def;
      if (*op == "exportedNode") {
        for (const auto &e : scene->exports)
          if ((e.as.empty() ? e.localDEF : e.as) == *name) def = e.localDEF;
      } else {
        // wireInlineImports puts each imported node in defs under its alias.
        for (const auto &i : scene->imports)
          if ((i.as.empty() ? i.importedDEF : i.as) == *name) def = *name;
      }
      const auto it = def.empty() ? scene->defs.end() : scene->defs.find(def);
      if (it == scene->defs.end() || !it->second) {
        err = {-32013, "not_found", "no " + std::string(*op == "exportedNode" ? "exported" : "imported") +
                                        " node " + *name};
        return {};
      }
      return nodeValue(caller, it->second);
    }
    if (*op == "updateNamedNode" || *op == "removeNamedNode") {
      const std::optional<std::string> name = text(0);
      runtime::Scene *scene = name && mayChangeScene(sai, *op, err) ? sceneOf(sai, err) : nullptr;
      if (!scene) return {};
      if (*op == "removeNamedNode") {
        if (!scene->defs.erase(*name)) {
          err = {-32013, "not_found", "no node named " + *name};
          return {};
        }
        return Obj().raw("value", "null").done();
      }
      auto node = in.size() > 1 ? decodeNode(caller, *in[1], err) : std::nullopt;
      if (!node || !*node) {
        if (!err.code) err = {-32602, "", "updateNamedNode takes a name and a node"};
        return {};
      }
      scene->defs[*name] = *node;
      return Obj().raw("value", "null").done();
    }
    if (*op == "document") {
      Obj o;
      const runtime::X3DDocument *doc = options.document;
      o.str("version", doc ? doc->version : std::string());
      o.str("profile", doc ? doc->profileName() : std::string());
      o.raw("components", componentList(doc ? doc->head.components : std::vector<runtime::Component>{}));
      Arr meta;
      if (doc)
        for (const auto &m : doc->head.meta) meta.raw(Arr().str(m.name).str(m.content).done());
      o.raw("meta", meta.done());
      return Obj().raw("value", o.done()).done();
    }
    if (*op == "addMetaData" || *op == "removeMetaData") {
      const std::optional<std::string> name = text(0);
      const std::optional<std::string> content = name && *op == "addMetaData" ? text(1) : std::nullopt;
      if (!name || (*op == "addMetaData" && !content) || !mayChangeScene(sai, *op, err)) return {};
      if (!options.document) {
        err = {-32013, "not_found", "this host provides no document"};
        return {};
      }
      auto &meta = options.document->head.meta;
      std::erase_if(meta, [&](const runtime::Meta &m) { return m.name == *name; });
      if (content) {
        runtime::Meta m;
        m.name = *name;
        m.content = *content;
        meta.push_back(std::move(m));
      }
      return Obj().raw("value", "null").done();
    }
    if (*op == "profiles") {
      Arr a;
      for (auto p : {runtime::Profile::Core, runtime::Profile::Interchange, runtime::Profile::CADInterchange,
                     runtime::Profile::Interactive, runtime::Profile::Immersive,
                     runtime::Profile::MedicalInterchange, runtime::Profile::Full})
        a.raw(Obj().str("name", runtime::toString(p)).raw("components", componentList(runtime::profileComponents(p))).done());
      return Obj().raw("value", a.done()).done();
    }
    if (*op == "viewpoint") {
      // [layer, which]: layer -1 is the navigation layer; which is first,
      // last, next or previous among the viewpoints a user may select.
      const std::optional<std::string> which = in.size() > 1 ? text(1) : std::nullopt;
      const auto layerOrdinal = which ? wholeNumber(in[0], INT_MIN, INT_MAX) : std::nullopt;
      if (!layerOrdinal) {
        if (!err.code) err = {-32602, "", "viewpoint takes a layer and first|last|next|previous"};
        return {};
      }
      auto &ctx = sai.context();
      const int ordinal = static_cast<int>(*layerOrdinal);
      const nodes::X3DNode *layer =
          ordinal < 0 ? ctx.activeLayer() : runtime::layering::layerAt(ctx.layerIndex().layerSet(), ordinal);
      std::vector<runtime::ViewpointDesc> usable;
      std::ptrdiff_t bound = -1;
      for (auto &vp : ctx.viewpoints(layer)) {
        if (!vp.usable) continue;
        if (vp.bound) bound = static_cast<std::ptrdiff_t>(usable.size());
        usable.push_back(std::move(vp));
      }
      if (usable.empty()) return Obj().raw("value", "null").done();
      const auto n = static_cast<std::ptrdiff_t>(usable.size());
      std::ptrdiff_t target;
      if (*which == "first") target = 0;
      else if (*which == "last") target = n - 1;
      else if (*which == "next") target = bound < 0 ? 0 : (bound + 1) % n;
      else if (*which == "previous") target = bound < 0 ? n - 1 : (bound + n - 1) % n;
      else {
        err = {-32602, "", "viewpoint: unknown step " + *which};
        return {};
      }
      if (nodes::X3DNode *vp = ctx.nodeById(usable[static_cast<std::size_t>(target)].id))
        (void)ctx.postEvent(vp, "set_bind", std::any(core::SFBool{true}));
      return Obj().raw("value", "null").done();
    }
    if (*op == "protoDeclarations") {
      // Read-only: PROTOs expand when the scene loads.
      runtime::Scene *scene = sceneOf(sai, err);
      if (!scene) return {};
      const auto fieldsOf = [](const std::vector<runtime::ProtoField> &fields) {
        Arr a;
        for (const auto &f : fields)
          a.raw(Obj().str("name", f.name).str("type", wireTypeName(f.type)).str("access", accessName(f.access)).done());
        return a.done();
      };
      Arr a;
      for (const auto &d : scene->protoDeclarations)
        if (d) a.raw(Obj().str("name", d->name).raw("fields", fieldsOf(d->interface)).done());
      for (const auto &d : scene->externProtoDeclarations) {
        if (!d) continue;
        Arr urls;
        bool pending = false;
        for (const auto &u : d->url) {
          urls.str(u);
          pending = pending || std::find(scene->pendingExternProtos.begin(), scene->pendingExternProtos.end(), u) !=
                                   scene->pendingExternProtos.end();
        }
        // Fetched when first instanced: "used" once an instance names it.
        const bool used = std::any_of(scene->protoInstances.begin(), scene->protoInstances.end(),
                                      [&](const runtime::ProtoInstance &i) { return i.name == d->name; });
        bool failed = false;
        if (options.document)
          for (const auto &w : options.document->protoWarnings)
            failed = failed || (w.kind == runtime::ProtoWarning::Kind::UnresolvedExtern && w.instanceName == d->name);
        a.raw(Obj()
                  .str("name", d->name)
                  .raw("fields", fieldsOf(d->interface))
                  .raw("urls", urls.done())
                  .str("state", failed ? "failed" : pending ? "loading" : used ? "loaded" : "unused")
                  .done());
      }
      return Obj().raw("value", a.done()).done();
    }
    if (*op == "updateExportedNode" || *op == "removeExportedNode") {
      const std::optional<std::string> name = text(0);
      const std::optional<std::string> as = name && *op == "updateExportedNode" ? text(1) : std::nullopt;
      if (!name || (*op == "updateExportedNode" && !as) || !mayChangeScene(sai, *op, err)) return {};
      runtime::Scene *scene = sceneOf(sai, err);
      if (!scene) return {};
      const std::string exported = as ? *as : *name;
      const auto erased = std::erase_if(scene->exports, [&](const runtime::Export &e) {
        return (e.as.empty() ? e.localDEF : e.as) == exported;
      });
      if (!as) {
        if (!erased) err = {-32013, "not_found", "no exported node " + *name};
        return err.code ? std::string() : Obj().raw("value", "null").done();
      }
      if (!scene->defs.contains(*name)) {
        err = {-32013, "not_found", "no node named " + *name};
        return {};
      }
      scene->exports.push_back({*name, *as == *name ? std::string() : *as});
      return Obj().raw("value", "null").done();
    }
    if (*op == "updateImportedNode" || *op == "removeImportedNode") {
      // update: [exportedName, importedName, inline]; remove: [importedName].
      const bool update = *op == "updateImportedNode";
      const std::optional<std::string> first = text(0);
      const std::optional<std::string> alias = first && update ? text(1) : first;
      if (!alias || !mayChangeScene(sai, *op, err)) return {};
      runtime::Scene *scene = sceneOf(sai, err);
      if (!scene) return {};
      const auto aliasOf = [](const runtime::Import &i) { return i.as.empty() ? i.importedDEF : i.as; };
      if (!update) {
        if (!std::erase_if(scene->imports, [&](const runtime::Import &i) { return aliasOf(i) == *alias; })) {
          err = {-32013, "not_found", "no imported node " + *alias};
          return {};
        }
        scene->defs.erase(*alias);
        return Obj().raw("value", "null").done();
      }
      auto inl = in.size() > 2 ? decodeNode(caller, *in[2], err) : std::nullopt;
      if (!inl || !*inl) {
        if (!err.code) err = {-32602, "", "updateImportedNode takes an exported name, a local name and an Inline"};
        return {};
      }
      std::string inlineDEF;
      for (const auto &[def, node] : scene->defs)
        if (node == *inl && scene->expandedInlineScenes.contains(node.get())) inlineDEF = def;
      const runtime::Scene *child = nullptr;
      if (auto it = scene->expandedInlineScenes.find(inl->get()); it != scene->expandedInlineScenes.end())
        child = it->second.get();
      if (!child || inlineDEF.empty()) {
        err = {-32013, "not_found", "the node is not a loaded Inline with a DEF name"};
        return {};
      }
      const bool exported = std::any_of(child->exports.begin(), child->exports.end(), [&](const runtime::Export &e) {
        return (e.as.empty() ? e.localDEF : e.as) == *first;
      });
      if (!exported) {
        err = {-32013, "not_found", "the Inline exports no node " + *first};
        return {};
      }
      std::erase_if(scene->imports, [&](const runtime::Import &i) { return aliasOf(i) == *alias; });
      scene->imports.push_back({inlineDEF, *first, *alias == *first ? std::string() : *alias});
      runtime::wireInlineImports(*scene);
      return Obj().raw("value", "null").done();
    }
    err = {-32601, "", "unknown Browser service " + *op};
    return {};
  }

  /// A class file next to the Script's own, fetched through the runtime's
  /// resolver as a Script asset. `path` is relative to the directory of the
  /// Script's url, as a package path ("Helper.class", "../util/Vec.class"):
  /// leading ".." segments may climb only the directories of that url, so a
  /// class never comes from outside the tree the Script itself came from.
  std::string loadClass(const Slot &caller, const JsonValue *params, RpcError &err) {
    const std::optional<std::string> path = str(params, "path", err);
    if (!path) return {};
    const bool clean = path->size() > 6 && path->size() < 512 && path->ends_with(".class") &&
                       std::all_of(path->begin(), path->end(), [](char c) {
                         return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '$' || c == '.' ||
                                c == '/';
                       });
    std::optional<std::string> url;
    if (clean && !caller.classUrl.empty() && options.resolver) url = classUrlFor(caller.classUrl, *path);
    if (!url) {
      err = {-32013, "not_found", "no class " + *path};
      return {};
    }
    const auto r = options.resolver(*url, runtime::extract::AssetKind::Script);
    if (!r.ready()) {
      err = {-32013, "not_found", "no class at " + *url};
      return {};
    }
    return Obj().str("bytes", base64(std::string(r.bytes.begin(), r.bytes.end()))).done();
  }

  /// `path` joined to the directory of `base`, or nothing when a segment is
  /// empty or ".", a ".." follows a name, or the ".." segments climb above
  /// the directories `base` names (never past its scheme and authority).
  static std::optional<std::string> classUrlFor(const std::string &base, std::string_view path) {
    std::string prefix;
    std::string_view rest = base;
    if (const auto scheme = rest.find("://"); scheme != std::string_view::npos) {
      const auto root = rest.find('/', scheme + 3);
      if (root == std::string_view::npos) return std::nullopt;
      prefix = std::string(rest.substr(0, root + 1));
      rest.remove_prefix(root + 1);
    } else if (rest.starts_with('/')) {
      prefix = "/";
      rest.remove_prefix(1);
    }
    std::vector<std::string_view> dirs;
    for (std::size_t slash; (slash = rest.find('/')) != std::string_view::npos; rest.remove_prefix(slash + 1))
      dirs.push_back(rest.substr(0, slash));
    bool named = false;
    while (!path.empty()) {
      const auto slash = path.find('/');
      const std::string_view seg = path.substr(0, slash);
      path = slash == std::string_view::npos ? std::string_view() : path.substr(slash + 1);
      if (seg.empty() || seg == "." || (slash != std::string_view::npos && path.empty())) return std::nullopt;
      if (seg == "..") {
        if (named || dirs.empty()) return std::nullopt;
        dirs.pop_back();
      } else {
        named = true;
        dirs.push_back(seg);
      }
    }
    std::string url = prefix;
    for (std::size_t i = 0; i < dirs.size(); ++i) {
      if (i) url += '/';
      url += dirs[i];
    }
    return url;
  }

  // ---- lifecycle -----------------------------------------------------------

  bool sendLoad(ScriptHandle h) {
    auto found = scripts.find(h);
    if (found == scripts.end()) return false;
    Slot &slot = found->second;
    nodes::Script &node = *slot.node;
    SaiContext &sai = *slot.sai;
    Arr fields;
    for (const core::FieldInfo &f : sai.context().authorFields().authorFields(node)) {
      Obj o;
      o.str("name", f.x3dName).str("type", wireTypeName(f.type)).str("access", accessName(f.access));
      if (f.access != core::AccessType::InputOnly && f.get)
        if (auto v = encodeAny(slot, f.type, f.get(node))) o.raw("value", *v);
      fields.raw(o.done());
    }
    Arr url;
    for (const std::string &u : node.getUrl()) url.str(u);
    Obj params;
    params.str("language", options.language)
        .raw("url", url.done())
        .flag("directOutput", node.getDirectOutput())
        .flag("mustEvaluate", node.getMustEvaluate())
        .raw("browser", Obj().str("name", sai.getName()).str("version", sai.getVersion()).done())
        .raw("fields", fields.done());
    if (isClassFile(slot.source)) {
      // The runtime fetched the class through its resolver: remember which url
      // entry it was, so the host can ask for neighbours (sai.loadClass).
      // Without one (a direct load() call), the first .class entry.
      slot.classUrl = slot.urlEntry.substr(0, slot.urlEntry.find_first_of("?#"));
      if (slot.classUrl.empty())
        for (const std::string &u : node.getUrl())
          if (u.ends_with(".class")) {
            slot.classUrl = u;
            break;
          }
      params.str("classBytes", base64(slot.source));
    } else if (slot.source.rfind("java:", 0) == 0) {
      params.str("className", slot.source.substr(5));
    } else {
      params.str("source", slot.source);
    }
    Reply r = call(h, "script.load", std::move(params), options.startBudget);
    // A nested call during the load may have retired this Script.
    auto it = scripts.find(h);
    if (!r.ok || it == scripts.end()) return false;
    if (const JsonValue *hooks = r.result ? r.result->member("hooks") : nullptr; hooks && hooks->isArray()) {
      auto has = [&](const char *name) {
        return std::any_of(hooks->array().begin(), hooks->array().end(),
                           [&](const auto &v) { return v.isString() && v.str() == name; });
      };
      Slot &s = it->second;
      s.initialize = has("initialize");
      s.prepareEvents = has("prepareEvents");
      s.eventsProcessed = has("eventsProcessed");
    }
    return true;
  }

  void lifecycle(ScriptHandle h, const char *method, Obj params) {
    if (!scripts.count(h)) return;
    Reply r = call(h, method, std::move(params), engine.callBudget());
    applyOutputs(h, r);
  }

  /// script.shutdown: the host drops the instance whether or not the program
  /// has a shutdown(). With `outputs`, they are events of the current time.
  void unload(ScriptHandle h, bool outputs) {
    auto it = scripts.find(h);
    if (it == scripts.end()) return;
    if (running() && !busy) {
      Obj params;
      if (outputs) params.num("time", it->second.sai->currentTime());
      Reply r = call(h, "script.shutdown", std::move(params), engine.callBudget(), false);
      if (outputs) applyOutputs(h, r);
    }
    if (auto again = scripts.find(h); again != scripts.end()) {
      dropWatches(again->second);
      scripts.erase(again);
    }
  }
};

ProxyScriptEngine::ProxyScriptEngine(ScriptHostOptions options)
    : impl_(std::make_unique<Impl>(std::move(options), *this)) {}

ProxyScriptEngine::~ProxyScriptEngine() = default;

std::vector<std::string> javaHostCommand(const std::string &classpath) {
  std::string java = "java";
  if (const char *home = std::getenv("JAVA_HOME"); home && *home) {
    const std::string candidate = std::string(home) + "/bin/java";
    if (::access(candidate.c_str(), X_OK) == 0) java = candidate;
  }
  return {java, "-cp", classpath, "x3drc.script.ScriptHost"};
}

runtime::ScriptEngine::UrlUse ProxyScriptEngine::urlUse(std::string_view entry) const {
  if (!runtime::isJavaScriptUrl(entry)) return UrlUse::Skip;
  if (entry.substr(0, 5) == "java:") return UrlUse::Direct;
  // Jar files are not loaded: the next entry is tried.
  const std::string_view path = entry.substr(0, entry.find_first_of("?#"));
  return path.ends_with(".class") ? UrlUse::Fetch : UrlUse::Skip;
}

bool ProxyScriptEngine::acceptsSource(std::string_view source) const {
  return runtime::isJavaClassFile(source) || source.substr(0, 5) == "java:";
}

ScriptHandle ProxyScriptEngine::load(nodes::X3DNode &scriptNode, const std::string &source, SaiContext &sai) {
  return loadFromUrl(scriptNode, source, sai, {});
}

ScriptHandle ProxyScriptEngine::loadFromUrl(nodes::X3DNode &scriptNode, const std::string &source, SaiContext &sai,
                                            const std::string &urlEntry) {
  auto *node = dynamic_cast<nodes::Script *>(&scriptNode);
  if (!node) return kInvalidScriptHandle;
  const ScriptHandle h = impl_->nextHandle++;
  Impl::Slot slot;
  slot.node = node;
  slot.sai = &sai;
  slot.source = source;
  slot.urlEntry = urlEntry;
  impl_->scripts[h] = std::move(slot);
  if (!impl_->sendLoad(h)) {
    if (auto it = impl_->scripts.find(h); it != impl_->scripts.end()) impl_->dropWatches(it->second);
    impl_->scripts.erase(h);
    return kInvalidScriptHandle;
  }
  return h;
}

void ProxyScriptEngine::initialize(ScriptHandle h) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.initialize) return;
  impl_->lifecycle(h, "script.initialize", Obj().num("time", it->second.sai->currentTime()));
}

void ProxyScriptEngine::shutdown(ScriptHandle h) { impl_->unload(h, false); }

void ProxyScriptEngine::retire(ScriptHandle h) { impl_->unload(h, true); }

void ProxyScriptEngine::prepareEvents(ScriptHandle h, double now) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.prepareEvents) return;
  impl_->lifecycle(h, "script.prepareEvents", Obj().num("time", now));
}

void ProxyScriptEngine::invoke(ScriptHandle h, const std::string &eventName, const std::any &value,
                               core::X3DFieldType type, double timestamp) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end()) return;
  auto v = impl_->encodeAny(it->second, type, value);
  Obj params;
  params.str("field", eventName).num("time", timestamp).raw("value", v ? *v : "null");
  impl_->lifecycle(h, "script.invoke", std::move(params));
}

void ProxyScriptEngine::eventsProcessed(ScriptHandle h, double timestamp) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.eventsProcessed) return;
  impl_->lifecycle(h, "script.eventsProcessed", Obj().num("time", timestamp));
}

void ProxyScriptEngine::updateField(ScriptHandle h, const std::string &name, const std::any &value,
                                    core::X3DFieldType type) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !impl_->running() || impl_->busy) return;
  auto v = impl_->encodeAny(it->second, type, value);
  if (!v) return;
  // A notification: ordered on the stream before the invoke that follows it.
  impl_->sendLine(Obj()
                      .str("jsonrpc", "2.0")
                      .str("method", "script.fieldChanged")
                      .raw("params", Obj().str("script", idOf(h)).str("field", name).raw("value", *v).done())
                      .done(),
                  Clock::now() + callBudget());
}

bool ProxyScriptEngine::hostAlive() const { return impl_->running() && !impl_->busy; }
bool ProxyScriptEngine::hostBusy() const { return impl_->running() && impl_->busy; }
const std::string &ProxyScriptEngine::lastError() const { return impl_->lastError; }
const ScriptHostStats &ProxyScriptEngine::stats() const { return impl_->stats; }

} // namespace x3d::x3drc
