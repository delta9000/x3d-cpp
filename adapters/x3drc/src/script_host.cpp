// Prototype external Script host link: see x3drc/script_host.hpp.
#include "x3drc/script_host.hpp"

#include "address.hpp"
#include "codec.hpp"
#include "fail.hpp"
#include "json.hpp"
#include "version.hpp"

#include "FieldValue.hpp"
#include "NodePath.hpp"
#include "SaiContext.hpp"
#include "X3DExecutionContext.hpp"
#include "BrowserServices.hpp"
#include "NodeTypes.hpp"
#include "DeterministicDate.hpp"
#include "DynamicField.hpp"
#include "FieldTypesPrelude.hpp"
#include "X3DDocument.hpp"
#include "X3DScene.hpp"
#include "SceneInfo.hpp"
#include "SceneNames.hpp"
#include "X3DProto.hpp"
#include "ProfileFit.hpp"

#include "x3d/nodes/Script.hpp"

#include <algorithm>
#include <cctype>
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
#include <unordered_map>
#include <unordered_set>
#include <vector>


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

/// The versions of the Script host wire spoken, oldest first. What raises the
/// number: docs/wiki/reference/script-host-wire.md, section Version.
constexpr Version kWireVersions[] = {{0, 1}};

/// The oldest and newest version that a hello offers: `protocol` is {min, max},
/// or the one version the host speaks.
std::optional<std::pair<Version, Version>> offeredVersions(const JsonValue *params) {
  const JsonValue *protocol = params ? params->member("protocol") : nullptr;
  if (!protocol) return std::nullopt;
  const auto version = [](const JsonValue *v) {
    return v && v->isString() ? parseVersion(v->str()) : std::nullopt;
  };
  const auto lo = version(protocol->isString() ? protocol : protocol->member("min"));
  const auto hi = version(protocol->isString() ? protocol : protocol->member("max"));
  if (!lo || !hi) return std::nullopt;
  return std::pair{*lo, *hi};
}

} // namespace

struct ProxyScriptEngine::Impl {
  ScriptHostOptions options;
  ProxyScriptEngine &engine;
  std::string lastError;
  std::int64_t nextId = 1;
  ScriptHostStats stats;
  const bool ecmascript; ///< language "ecmascript": the ECMAScript binding's extras on the wire

  /// One host: a process or worker behind a ScriptHostLink. Key 0 is the
  /// shared host; with hostPerScript each Script has its own, keyed by its
  /// handle.
  struct Host {
    std::uint64_t key = 0;
    std::unique_ptr<ScriptHostLink> link; ///< null while not running
    bool everStarted = false;
    bool busy = false; ///< a call overran its budget; its reply has not arrived
    std::int64_t busyId = 0;
    Clock::time_point busySince;
    bool restarting = false;
    /// The host died during a cascade; it is restarted no sooner than the next
    /// timestamp, so one cascade never pays for a host start after a crash.
    bool deathPending = false;
    double diedAt = 0;
    std::deque<Clock::time_point> restartTimes;
    bool gaveUp = false; ///< the restart allowance is spent and the Scripts were told
    std::string startFailure; ///< why the last start failed
    std::string inbuf;
    bool running() const { return link != nullptr; }
  };
  std::map<std::uint64_t, Host> hosts;

  struct Slot {
    nodes::Script *node = nullptr;
    SaiContext *sai = nullptr;
    std::string source;   ///< as load() received it, for a reload after a restart
    std::string classUrl; ///< the url entry the class file came from, for sai.loadClass
    std::string urlEntry; ///< the url entry ScriptSystem loaded, empty when not known
    std::string def;      ///< the Script's DEF name at load, for diagnostics; may be empty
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

  std::uint64_t hostKey(ScriptHandle h) const { return options.hostPerScript ? h : 0; }
  Host &hostOf(ScriptHandle h) {
    Host &host = hosts[hostKey(h)];
    host.key = hostKey(h);
    return host;
  }
  bool scriptRunning(ScriptHandle h) {
    auto it = hosts.find(hostKey(h));
    return it != hosts.end() && it->second.running() && !it->second.busy;
  }

  /// Stop every listener of the Script, as its program instance goes away.
  void dropWatches(Slot &slot) {
    for (const auto &[watch, listener] : slot.watches) slot.sai->context().removeListener(listener);
    slot.watches.clear();
  }

  /// A watched field was delivered to: tell the program (script.notify), whose
  /// writes join the cascade at that timestamp like those of any other call.
  void notifyWatch(ScriptHandle h, std::uint64_t watch, double time) {
    auto it = scripts.find(h);
    if (it == scripts.end() || !scriptRunning(h)) return;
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

  Impl(ScriptHostOptions o, ProxyScriptEngine &e)
      : options(std::move(o)), engine(e), ecmascript(options.language == "ecmascript") {}
  ~Impl() {
    for (auto &[key, host] : hosts) stop(host, false);
  }

  void note(const std::string &line) {
    lastError = line;
    if (options.log) options.log(line);
  }

  /// DEF names of the scene's Scripts, gathered at load: a diagnostic can come
  /// after the scene is gone.
  std::unordered_map<const nodes::X3DNode *, std::string> scriptDefs;
  std::size_t defsSeen = 0; ///< the size of the scene's DEF table scriptDefs is from

  std::string defOf(const nodes::X3DNode &script) {
    if (!options.scene) return {};
    if (const auto &defs = options.scene->defs; defs.size() != defsSeen) {
      defsSeen = defs.size();
      scriptDefs.clear();
      for (const auto &[name, node] : defs)
        if (dynamic_cast<const nodes::Script *>(node.get())) scriptDefs.emplace(node.get(), name);
    }
    auto it = scriptDefs.find(&script);
    return it == scriptDefs.end() ? std::string() : it->second;
  }

  /// How diagnostics name a Script: its DEF name, else its wire id.
  std::string label(ScriptHandle h) const {
    auto it = scripts.find(h);
    return "script " + (it != scripts.end() && !it->second.def.empty() ? it->second.def : idOf(h));
  }

  /// A failure of the host that the Script's author should see: a line in the
  /// Script's own log, in the form the in-process engines use. Errors its code
  /// threw are there already.
  void tell(ScriptHandle script, const std::string &where, const std::string &what) {
    if (auto it = scripts.find(script); it != scripts.end())
      it->second.sai->printError(where + " error: " + what + "\n");
  }

  // ---- host lifetime ---------------------------------------------------------

  std::unique_ptr<ScriptHostLink> makeLink() {
    if (options.link) return options.link();
#if X3DRC_HAVE_PROCESS_LINK
    if (!options.command.empty()) return makeProcessLink(options.command);
#endif
    return nullptr;
  }

  bool spawn(Host &host) {
    host.everStarted = true;
    host.inbuf.clear();
    host.busy = false;
    host.link = makeLink();
    if (!host.link) return fail(host, "script host: no command");
    std::string why;
    if (!host.link->open(why)) {
      host.link.reset();
      return fail(host, "script host: " + why);
    }
    // The host speaks first: session.hello, as any X3DRC client.
    const auto deadline = Clock::now() + options.startBudget;
    std::string line;
    if (!readLine(host, line, deadline)) return fail(host, "script host: no session.hello (" + lastError + ")");
    x3d::json::Document msg;
    try {
      msg = json::parseComplete(line);
    } catch (const std::exception &) {
      return fail(host, "script host: malformed session.hello");
    }
    const JsonValue *method = msg->member("method");
    const JsonValue *id = msg->member("id");
    if (!method || !method->isString() || method->str() != "session.hello" || !id)
      return fail(host, "script host: the first message must be session.hello");
    const JsonValue *params = msg->member("params");
    const JsonValue *want = params ? params->member("want") : nullptr;
    const bool wantsHost = want && want->isArray() &&
                           std::any_of(want->array().begin(), want->array().end(),
                                       [](const auto &w) { return w.isString() && w.str() == "script.host"; });
    if (!wantsHost) {
      sendLine(host, errorResponse(jsonText(*id), {-32012, "denied", "this connection only serves script.host"}),
               deadline);
      return fail(host, "script host: hello did not ask for script.host");
    }
    const auto offered = offeredVersions(params);
    if (!offered) {
      sendLine(host, errorResponse(jsonText(*id), {code::InvalidParams, "", "protocol {min, max} is required"}), deadline);
      return fail(host, "script host: hello names no version of the Script host wire");
    }
    const auto version = newestCommon(kWireVersions, offered->first, offered->second);
    if (!version) {
      const std::string ours = versionRange(std::begin(kWireVersions)[0], std::end(kWireVersions)[-1]);
      const Fail mismatch = err(code::VersionMismatch, "version_mismatch", "this runtime speaks Script host wire " + ours)
                                .with("supported", versionList(kWireVersions));
      sendLine(host, Obj().str("jsonrpc", "2.0").raw("id", jsonText(*id)).raw("error", mismatch.json()).done(), deadline);
      return fail(host, "script host: the host speaks Script host wire " + versionRange(offered->first, offered->second) +
                            " and this runtime speaks " + ours);
    }
    Arr granted;
    granted.str("script.host");
    if (!sendLine(host,
                  response(*id, Obj()
                                    .str("protocol", versionText(*version))
                                    .raw("server", Obj().str("name", "x3d-cpp").done())
                                    .str("role", "scriptHost")
                                    .raw("granted", granted.done())
                                    .done()),
                  deadline))
      return fail(host, "script host: hello reply not taken");
    return true;
  }

  bool fail(Host &host, const std::string &why) {
    note(why);
    host.startFailure = why;
    stop(host, true);
    return false;
  }

  /// Close the link and end the host; kill it first when `kill`. Returns how
  /// the host ended, when the link can tell.
  std::string stop(Host &host, bool kill) {
    std::string how;
    if (host.link) {
      how = host.link->close(kill);
      host.link.reset();
      host.deathPending = true;
    }
    host.busy = false;
    return how;
  }

  void hostGone(Host &host, const std::string &why) {
    if (!host.running()) return;
    const std::string how = stop(host, false);
    note("script host " + (how.empty() ? why : how));
  }

  /// Make sure a host is up and answering. A busy host gets its late reply
  /// drained; one busy past hangLimit, or gone, is (re)started within the
  /// restart allowance, and its Scripts are reloaded and re-initialized.
  bool ensureHost(Host &host, bool allowRestart, double sceneTime) {
    if (host.running() && host.busy) {
      drainBusy(host);
      if (host.running() && host.busy) {
        if (Clock::now() - host.busySince < options.hangLimit) return false;
        note("script host: no reply for " + std::to_string(options.hangLimit.count()) + " ms; killed");
        stop(host, true);
        host.deathPending = false; // it already cost hangLimit: restart now
        host.diedAt = sceneTime - 1;
      }
    }
    if (host.running()) return true;
    if (!host.everStarted) return allowRestart && spawn(host);
    if (host.deathPending) {
      host.deathPending = false;
      host.diedAt = sceneTime;
    }
    std::vector<ScriptHandle> handles;
    for (auto &entry : scripts)
      if (hostKey(entry.first) == host.key) handles.push_back(entry.first);
    if (!allowRestart || host.restarting || handles.empty() || !(sceneTime > host.diedAt)) return false;
    const auto now = Clock::now();
    while (!host.restartTimes.empty() && now - host.restartTimes.front() > options.restartWindow)
      host.restartTimes.pop_front();
    if (static_cast<int>(host.restartTimes.size()) >= options.maxRestarts) {
      if (!std::exchange(host.gaveUp, true))
        for (ScriptHandle h : handles)
          tell(h, "Script", "stopped: restarted " + std::to_string(options.maxRestarts) + " times in " +
                                std::to_string(options.restartWindow.count() / 1000) + " s");
      return false;
    }
    host.gaveUp = false;
    host.restartTimes.push_back(now);
    ++stats.restarts;
    if (!spawn(host)) return false;
    note("script host restarted; reloading " + std::to_string(handles.size()) + " scripts (their state is lost)");
    host.restarting = true;
    for (ScriptHandle h : handles) dropWatches(scripts.at(h)); // the new host has no listeners
    for (ScriptHandle h : handles) {
      if (!host.running()) break;
      if (!scripts.count(h)) continue;
      if (!sendLoad(h)) {
        if (auto gone = scripts.find(h); gone != scripts.end()) {
          dropWatches(gone->second);
          scripts.erase(gone);
        }
        continue;
      }
      // Nested calls during the load may have retired this Script.
      auto it = scripts.find(h);
      if (it != scripts.end() && it->second.initialize)
        lifecycle(h, "script.initialize", clockParams(it->second).num("time", it->second.sai->currentTime()));
    }
    host.restarting = false;
    return host.running();
  }

  /// Read what the busy host has sent, without waiting, up to a bound: a
  /// host that never stops sending cannot hold the runtime here either.
  void drainBusy(Host &host) {
    std::string line;
    for (int i = 0; i < 1024 && host.running() && host.busy && readLine(host, line, Clock::now()); ++i)
      handleStray(host, line);
  }

  /// A message that arrived while no request of ours waits for it.
  void handleStray(Host &host, const std::string &line) {
    x3d::json::Document msg;
    try {
      msg = json::parseComplete(line);
    } catch (const std::exception &) {
      return;
    }
    const JsonValue *mid = msg->member("id");
    if (msg->member("method")) {
      if (mid)
        sendLine(host,
                 errorResponse(jsonText(*mid), {-32025, "not_in_callback", "no call of the runtime is waiting"}),
                 Clock::now());
      return;
    }
    if (host.busy && wholeNumber(mid) == host.busyId) {
      host.busy = false;
      note("script host: late reply to request " + std::to_string(host.busyId) + " discarded; host answering again");
    }
  }

  // ---- framing -------------------------------------------------------------

  /// Write one message, giving up at `deadline`: a host that stopped reading
  /// cannot hold the runtime past its budget.
  bool sendLine(Host &host, const std::string &message, Clock::time_point deadline) {
    if (!host.running()) return false;
    std::string out = message;
    out += '\n';
    switch (host.link->write(out, deadline)) {
    case ScriptHostLink::Io::Ok: return true;
    case ScriptHostLink::Io::Timeout: lastError = "write timeout"; return false;
    case ScriptHostLink::Io::Broken:
      // Half a message on the wire cannot be taken back.
      lastError = "write timeout";
      note("script host stopped reading mid-message; killed");
      stop(host, true);
      return false;
    case ScriptHostLink::Io::Closed: break;
    }
    hostGone(host, "stopped reading");
    return false;
  }

  /// One line from the host, or false on timeout, end of input or overflow.
  bool readLine(Host &host, std::string &line, Clock::time_point deadline) {
    while (true) {
      const auto nl = host.inbuf.find('\n');
      if (nl != std::string::npos) {
        if (nl > options.maxMessageBytes) {
          hostGone(host, "sent a message over maxMessageBytes");
          return false;
        }
        line = host.inbuf.substr(0, nl);
        host.inbuf.erase(0, nl + 1);
        return true;
      }
      if (host.inbuf.size() > options.maxMessageBytes) {
        hostGone(host, "sent a message over maxMessageBytes");
        return false;
      }
      if (!host.running()) return false;
      switch (host.link->read(host.inbuf, deadline)) {
      case ScriptHostLink::Io::Ok: continue;
      case ScriptHostLink::Io::Timeout: lastError = "timeout"; return false;
      case ScriptHostLink::Io::Broken:
      case ScriptHostLink::Io::Closed: hostGone(host, "closed the connection"); return false;
      }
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
             bool allowRestart = true, std::string where = {}) {
    Reply reply;
    if (where.empty()) where = method.substr(method.find('.') + 1);
    if (active.size() >= options.maxCallDepth) {
      reply.error = "calls nested too deep";
      note(label(script) + " " + method + ": " + reply.error);
      return reply;
    }
    double sceneTime = 0;
    try {
      auto slot = scripts.find(script);
      if (slot != scripts.end()) sceneTime = slot->second.sai->currentTime();
    } catch (const std::exception &) {
      allowRestart = false; // the context is retiring
    }
    Host &host = hostOf(script);
    if (!ensureHost(host, allowRestart, sceneTime)) {
      ++stats.dropped;
      reply.error = host.busy ? "script host busy" : "script host not running";
      // A Script whose host never starts has no program to report anything.
      if (method == "script.load" && !host.running() && !host.startFailure.empty())
        tell(script, "Script", host.startFailure);
      return reply;
    }
    const std::int64_t id = nextId++;
    params.str("script", idOf(script));
    const auto t0 = Clock::now();
    const auto deadline = budget.count() > 0 ? t0 + budget : Clock::time_point::max();
    if (!sendLine(host,
                  Obj().str("jsonrpc", "2.0").num("id", id).str("method", method).raw("params", params.done()).done(),
                  deadline)) {
      if (host.running()) {
        note("script host: " + method + " for " + label(script) + " not taken within budget; host killed");
        tell(script, where, "the Script host stopped reading; it restarts and its state is lost");
        stop(host, true);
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
    while (host.running()) {
      // A host that keeps talking still runs out of time.
      if (!readLine(host, line, deadline) || Clock::now() > deadline) {
        if (host.running()) {
          if (options.hangLimit.count() == 0) {
            note(label(script) + " " + method + ": no reply within " + std::to_string(budget.count()) +
                 " ms; host killed");
            tell(script, where, "interrupted after " + std::to_string(budget.count()) +
                                    " ms; the Script restarts and its state is lost");
            stop(host, true);
            host.deathPending = false; // restart at the next timestamp
            host.diedAt = sceneTime;
          } else {
            host.busy = true;
            host.busyId = id;
            host.busySince = Clock::now();
            note(label(script) + " " + method + ": no reply within " + std::to_string(budget.count()) +
                 " ms; host busy, events dropped until it answers");
            tell(script, where, "no reply within " + std::to_string(budget.count()) +
                                    " ms; events are dropped until it returns");
          }
        }
        reply.error = lastError;
        return reply;
      }
      x3d::json::Document msg;
      try {
        msg = json::parseComplete(line);
      } catch (const std::exception &e) {
        sendLine(host, errorResponse("null", {-32700, "", e.what()}), deadline);
        // We cannot tell what it answered: end this call as a script error.
        // A reply that still comes for `id` no longer matches anything.
        reply.error = std::string("malformed message from host: ") + e.what();
        note(label(script) + " " + method + ": " + reply.error);
        return reply;
      }
      if (!msg->isObject()) continue;
      const JsonValue *mid = msg->member("id");
      if (const JsonValue *m = msg->member("method"); m && m->isString()) {
        serveNested(host, std::string(m->str()), msg->member("params"), mid);
        continue;
      }
      const auto replyId = wholeNumber(mid);
      if (!replyId) continue;
      const std::int64_t rid = *replyId;
      if (host.busy && rid == host.busyId) {
        host.busy = false;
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
        note(label(script) + " " + method + ": " + reply.error);
        return reply;
      }
      reply.result = msg->member("result");
      reply.ok = true;
      reply.msg = std::move(msg);
      return reply;
    }
    reply.error = lastError;
    tell(script, where, "the Script host ended; it restarts and its state is lost");
    return reply;
  }

  /// Post the reply's `outputs` ([{field, value}], one per field, in first-
  /// write order) as the Script's own writes: events at the current timestamp.
  void applyOutputs(ScriptHandle script, const Reply &reply) {
    if (!reply.ok || !reply.result) return;
    // A host may report its hooks again after any call (an ECMAScript program
    // can define eventsProcessed at run time).
    if (auto it = scripts.find(script); it != scripts.end()) readHooks(it->second, *reply.result);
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
      if (err.code) {
        std::string text = jsonText(*value);
        if (text.size() > 80) text = text.substr(0, 77) + "...";
        note(label(script) + " output " + std::string(field->str()) + ": " + err.message + " (" + text + ")");
      }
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
      err = {-32013, "not_found", node->nodeTypeName() + " has no field '" + field + "'"};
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
    if (node == self.node) sai.chargeOwnField(info->x3dName, *v);
    if (node == self.node && info->access == core::AccessType::InputOutput)
      sai.context().authorFields().setValue(*node, info->x3dName, *v);
    sai.setField(node, info->x3dName, std::move(*v));
    return true;
  }

  // ---- nested sai.* requests from the host ----------------------------------

  void serveNested(Host &host, const std::string &method, const JsonValue *params, const JsonValue *id) {
    ++stats.nested;
    std::string result;
    RpcError err;
    try {
      result = dispatch(method, params, err);
    } catch (const std::invalid_argument &e) {
      // From addRoute: INVALID_NODE / INVALID_FIELD, direction or type.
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
    sendLine(host, err.code ? errorResponse(jsonText(*id), err) : response(*id, result), deadline);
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
      err = {-32012, "denied", std::string(at->str()) + ": a Script cannot name nodes inside an Inline; IMPORT the node"};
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
    if (method == "sai.loadClass") {
      if (ecmascript) {
        err = {-32601, "", "sai.loadClass serves Java hosts only"};
        return {};
      }
      return loadClass(*caller, params, err);
    }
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
      const auto *canonical = params->member("canonical");
      if (!canonical || !canonical->isBool() || !canonical->boolean) return "{}";

      // Java's detached scene needs the same endpoint identity as the graph
      // for its own route listing. Detached nodes already carry their handle
      // in the request, while a live Script can also be addressed as $self.
      const auto endpoint = [&](const JsonValue &request, const nodes::X3DNode *node,
                                const std::string &field) {
        const auto id = sai.context().idOf(node);
        const std::string at = id ? "$" + nodeHandle(id) : std::string(request.member("at")->str());
        if (id) caller->issue(id);
        return Obj().str("at", at)
            .str("field", runtime::resolveFieldAlias(node, sai.context().authorFields(), field)).done();
      };
      return Obj().raw("from", endpoint(*from, a, *af)).raw("to", endpoint(*to, b, *bf)).done();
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
      return Obj().str("node", nodeHandle(nid)).str("type", runtime::node_types::typeName(options.scene, *node)).done();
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
      err = {-32013, "not_found", node->nodeTypeName() + " has no field '" + *field + "'"};
      return {};
    }
    if (method == "sai.fieldInfo")
      return Obj()
          .str("name", info->x3dName)
          .str("type", wireTypeName(info->type))
          .str("access", accessName(info->access))
          .done();
    if (!info->get) {
      err = {-32017, "access", node->nodeTypeName() + "." + *field + " is " + accessName(info->access) + " and has no value to read"};
      return {};
    }
    std::optional<std::string> v;
    // `pending`: the value this call's direct writes have staged, if any, for
    // merging a partial write (an element of a node's field).
    std::any staged;
    if (const JsonValue *p = params->member("pending"); p && p->isBool() && p->boolean)
      staged = sai.pendingDirectWrite(*node, info->x3dName);
    if (staged.has_value()) {
      v = encodeAny(*caller, info->type, staged);
    } else if (isValueType(info->type)) {
      if (auto fv = runtime::readFieldValue(*node, *info)) v = encodeValue(*fv);
    } else {
      v = encodeAny(*caller, info->type, info->get(*node));
    }
    if (!v) {
      err = {-32603, "", "unreadable value"};
      return {};
    }
    return Obj()
        .str("type", wireTypeName(info->type))
        .raw("value", *v)
        .str("name", info->x3dName)
        .str("access", accessName(info->access))
        .flag("self", node == caller->node)
        .done();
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
      for (const auto &[from, to] : runtime::scene_info::routes(sai.context())) {
        const auto end = [&](const runtime::FieldAddress &e) {
          const runtime::NodeId nid = sai.context().idOf(e.node);
          caller.issue(nid);
          return Obj().str("node", nodeHandle(nid)).str("field", e.field).done();
        };
        a.raw(Obj().raw("from", end(from)).raw("to", end(to)).done());
      }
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
      const auto *scene = sai.browserHooks().scene ? sai.browserHooks().scene() : nullptr;
      for (const auto &f : runtime::scene_info::fields(sai.context(), scene, *node)) add(f);
      return Obj().raw("value", a.done()).done();
    }
    if (*op == "namedNodes" || *op == "exportedNodes") {
      runtime::Scene *scene = sceneOf(sai, err);
      if (!scene) return {};
      const auto names = *op == "namedNodes" ? runtime::scene_names::named(*scene)
                                             : runtime::scene_names::exported(*scene);
      Arr a;
      for (const auto &n : names) a.str(n);
      return Obj().raw("value", a.done()).done();
    }
    if (*op == "exportedNode" || *op == "importedNode") {
      const std::optional<std::string> name = text(0);
      runtime::Scene *scene = name ? sceneOf(sai, err) : nullptr;
      if (!scene) return {};
      const NodePtr node = *op == "exportedNode" ? runtime::scene_names::exportedNode(*scene, *name)
                                                 : runtime::scene_names::importedNode(*scene, *name);
      if (!node) {
        err = {-32013, "not_found", "no " + std::string(*op == "exportedNode" ? "exported" : "imported") +
                                        " node " + *name};
        return {};
      }
      return nodeValue(caller, node);
    }
    if (*op == "updateNamedNode" || *op == "removeNamedNode") {
      const std::optional<std::string> name = text(0);
      runtime::Scene *scene = name && mayChangeScene(sai, *op, err) ? sceneOf(sai, err) : nullptr;
      if (!scene) return {};
      if (*op == "removeNamedNode") {
        if (runtime::scene_names::removeNamed(*scene, *name) != runtime::scene_names::Status::Ok) {
          err = {-32013, "not_found", "no node named " + *name};
          return {};
        }
        sai.nativeMemory().releaseEntry("DEF " + *name);
        return Obj().raw("value", "null").done();
      }
      auto node = in.size() > 1 ? decodeNode(caller, *in[1], err) : std::nullopt;
      if (!node || !*node) {
        if (!err.code) err = {-32602, "", "updateNamedNode takes a name and a node"};
        return {};
      }
      sai.nativeMemory().chargeEntry("DEF " + *name, runtime::NativeMemory::nameBytes(*name));
      if (runtime::scene_names::updateNamed(*scene, *name, *node) !=
          runtime::scene_names::Status::Ok) {
        err = {-32602, "invalid_name", "node name conflicts with an alias: " + *name};
        return {};
      }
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
      if (content) {
        sai.nativeMemory().chargeEntry("META " + *name, runtime::NativeMemory::nameBytes(*name) + content->size());
        runtime::scene_info::setMeta(*options.document, *name, *content);
      } else {
        runtime::scene_info::removeMeta(*options.document, *name);
        sai.nativeMemory().releaseEntry("META " + *name);
      }
      return Obj().raw("value", "null").done();
    }
    if (*op == "profiles") {
      Arr a;
      for (auto p : runtime::scene_info::supportedProfiles())
        a.raw(Obj().str("name", runtime::toString(p)).raw("components", componentList(runtime::profileComponents(p))).done());
      return Obj().raw("value", a.done()).done();
    }
    if (*op == "updateExportedNode" || *op == "removeExportedNode") {
      const std::optional<std::string> name = text(0);
      const std::optional<std::string> as = name && *op == "updateExportedNode" ? text(1) : std::nullopt;
      if (!name || (*op == "updateExportedNode" && !as) || !mayChangeScene(sai, *op, err)) return {};
      runtime::Scene *scene = sceneOf(sai, err);
      if (!scene) return {};
      using runtime::scene_names::Status;
      if (!as) {
        if (runtime::scene_names::removeExported(*scene, *name) != Status::Ok)
          err = {-32013, "not_found", "no exported node " + *name};
        else
          sai.nativeMemory().releaseEntry("EXPORT " + *name);
        return err.code ? std::string() : Obj().raw("value", "null").done();
      }
      sai.nativeMemory().chargeEntry("EXPORT " + *as, runtime::NativeMemory::nameBytes(*as));
      const auto status = runtime::scene_names::updateExported(*scene, *name, *as);
      if (status == Status::NameConflict) {
        err = {-32602, "invalid_name", "export alias is already in use: " + *as};
        return {};
      }
      if (status != Status::Ok) {
        err = {-32013, "not_found", "no node named " + *name};
        return {};
      }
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
      using runtime::scene_names::Status;
      if (!update) {
        if (runtime::scene_names::removeImported(*scene, *alias) != Status::Ok) {
          err = {-32013, "not_found", "no imported node " + *alias};
          return {};
        }
        sai.nativeMemory().releaseEntry("IMPORT " + *alias);
        return Obj().raw("value", "null").done();
      }
      auto inl = in.size() > 2 ? decodeNode(caller, *in[2], err) : std::nullopt;
      if (!inl || !*inl) {
        if (!err.code) err = {-32602, "", "updateImportedNode takes an exported name, a local name and an Inline"};
        return {};
      }
      sai.nativeMemory().chargeEntry("IMPORT " + *alias, runtime::NativeMemory::nameBytes(*alias));
      switch (runtime::scene_names::updateImported(*scene, inl->get(), *first, *alias)) {
      case Status::Ok: return Obj().raw("value", "null").done();
      case Status::NotExported: err = {-32013, "not_found", "the Inline exports no node " + *first}; return {};
      case Status::NameConflict: err = {-32602, "invalid_name", "import alias is already in use: " + *alias}; return {};
      default: err = {-32013, "not_found", "the node is not a loaded Inline with a DEF name"}; return {};
      }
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

  /// The clock an ECMAScript program reads without a round trip
  /// (Browser.currentTime, currentFrameRate, Date). Other languages ask.
  Obj clockParams(const Slot &slot) {
    Obj o;
    if (!ecmascript) return o;
    double now = 0;
    try {
      if (slot.sai->active()) now = slot.sai->currentTime();
    } catch (const std::exception &) {
    }
    o.num("now", now).num("frameRate", slot.sai->currentFrameRate());
    return o;
  }

  /// The ECMAScript binding's shared parts, so every engine evaluates the
  /// runtime's own text: field-type objects, Browser services, Date.
  static std::string ecmascriptExtras() {
    Arr ops;
    for (const runtime::browser::Op &op : runtime::browser::allOps()) {
      Arr args;
      for (core::X3DFieldType t : op.args) args.str(wireTypeName(t));
      Obj o;
      o.str("name", op.name).raw("args", args.done());
      if (op.result) o.str("result", wireTypeName(*op.result));
      else o.raw("result", "null");
      ops.raw(o.done());
    }
    // Each SF type's default, for the elements an MF write past the end adds.
    Obj defaults;
    for (int t = 0; t <= static_cast<int>(core::X3DFieldType::MFEnum); ++t) {
      const auto type = static_cast<core::X3DFieldType>(t);
      const std::string name = wireTypeName(type);
      if (type == core::X3DFieldType::SFEnum || name.empty() || name[0] != 'S') continue;
      if (type == core::X3DFieldType::SFNode) {
        defaults.raw(name, "null");
        continue;
      }
      if (auto fv = runtime::FieldValue::fromAny(type, runtime::fieldTypeDefault(type)))
        defaults.raw(name, encodeValue(*fv));
    }
    return Obj()
        .raw("defaults", defaults.done())
        .str("fieldTypes", runtime::kFieldTypesPrelude)
        .str("browserPrelude", runtime::browser::kBrowserPrelude)
        .str("nodeMethodsName", runtime::browser::kNodeMethodsName)
        .str("dateShim", runtime::detail::kDeterministicDateShim)
        .str("clockName", runtime::detail::kClockMsGlobal)
        .raw("ops", ops.done())
        .done();
  }

  static void readHooks(Slot &s, const JsonValue &result) {
    const JsonValue *hooks = result.member("hooks");
    if (!hooks || !hooks->isArray()) return;
    auto has = [&](const char *name) {
      return std::any_of(hooks->array().begin(), hooks->array().end(),
                         [&](const auto &v) { return v.isString() && v.str() == name; });
    };
    s.initialize = has("initialize");
    s.prepareEvents = has("prepareEvents");
    s.eventsProcessed = has("eventsProcessed");
  }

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
      // A field declared without a value holds its type's default (§5).
      if (auto d = encodeAny(slot, f.type, runtime::fieldTypeDefault(f.type))) o.raw("default", *d);
      fields.raw(o.done());
    }
    Arr url;
    for (const std::string &u : node.getUrl()) url.str(u);
    Obj params = clockParams(slot);
    params.str("language", options.language)
        .raw("url", url.done())
        .flag("directOutput", node.getDirectOutput())
        .flag("mustEvaluate", node.getMustEvaluate())
        .raw("browser", Obj().str("name", sai.getName()).str("version", sai.getVersion()).done())
        .raw("fields", fields.done());
    if (ecmascript) {
      params.raw("ecmascript", ecmascriptExtras()).str("source", slot.source);
    } else if (isClassFile(slot.source)) {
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
    if (r.result) readHooks(it->second, *r.result);
    return true;
  }

  void lifecycle(ScriptHandle h, const char *method, Obj params, std::string where = {}) {
    if (!scripts.count(h)) return;
    Reply r = call(h, method, std::move(params), engine.callBudget(), true, std::move(where));
    applyOutputs(h, r);
  }

  /// script.shutdown: the host drops the instance whether or not the program
  /// has a shutdown(). With `outputs`, they are events of the current time.
  void unload(ScriptHandle h, bool outputs) {
    auto it = scripts.find(h);
    if (it == scripts.end()) return;
    if (scriptRunning(h)) {
      Obj params = clockParams(it->second);
      if (outputs) params.num("time", it->second.sai->currentTime());
      Reply r = call(h, "script.shutdown", std::move(params), engine.callBudget(), false);
      if (outputs) applyOutputs(h, r);
    }
    if (auto again = scripts.find(h); again != scripts.end()) {
      dropWatches(again->second);
      scripts.erase(again);
    }
    // A Script's own host ends with it, unless a call of it is still waiting
    // further up the stack (the program changed its own url).
    if (options.hostPerScript &&
        std::none_of(active.begin(), active.end(), [&](const Frame &f) { return f.script == h; }))
      if (auto host = hosts.find(h); host != hosts.end()) {
        stop(host->second, false);
        hosts.erase(host);
      }
  }
};

ProxyScriptEngine::ProxyScriptEngine(ScriptHostOptions options)
    : impl_(std::make_unique<Impl>(std::move(options), *this)) {}

ProxyScriptEngine::~ProxyScriptEngine() = default;

runtime::ScriptEngine::UrlUse ProxyScriptEngine::urlUse(std::string_view entry) const {
  if (impl_->ecmascript)
    return runtime::isJavaScriptUrl(entry) ? UrlUse::Skip : runtime::ScriptEngine::urlUse(entry);
  if (!runtime::isJavaScriptUrl(entry)) return UrlUse::Skip;
  if (entry.substr(0, 5) == "java:") return UrlUse::Direct;
  // Jar files are not loaded: the next entry is tried.
  const std::string_view path = entry.substr(0, entry.find_first_of("?#"));
  return path.ends_with(".class") ? UrlUse::Fetch : UrlUse::Skip;
}

bool ProxyScriptEngine::acceptsSource(std::string_view source) const {
  if (impl_->ecmascript) return !runtime::isJavaClassFile(source);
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
  slot.def = impl_->defOf(scriptNode);
  impl_->scripts[h] = std::move(slot);
  if (!impl_->sendLoad(h)) {
    impl_->unload(h, false);
    return kInvalidScriptHandle;
  }
  return h;
}

void ProxyScriptEngine::initialize(ScriptHandle h) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.initialize) return;
  impl_->lifecycle(h, "script.initialize", impl_->clockParams(it->second).num("time", it->second.sai->currentTime()));
}

void ProxyScriptEngine::shutdown(ScriptHandle h) { impl_->unload(h, false); }

void ProxyScriptEngine::retire(ScriptHandle h) { impl_->unload(h, true); }

void ProxyScriptEngine::prepareEvents(ScriptHandle h, double now) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.prepareEvents) return;
  impl_->lifecycle(h, "script.prepareEvents", impl_->clockParams(it->second).num("time", now));
}

void ProxyScriptEngine::invoke(ScriptHandle h, const std::string &eventName, const std::any &value,
                               core::X3DFieldType type, double timestamp) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end()) return;
  Obj params = impl_->clockParams(it->second);
  std::optional<std::string> v;
  if (impl_->ecmascript) {
    // An event without a value reads as its type's default, as in-process
    // engines push it; the type travels too, for events the program did not
    // declare as fields.
    v = impl_->encodeAny(it->second, type, value.has_value() ? value : runtime::fieldTypeDefault(type));
    params.str("type", wireTypeName(type));
  } else {
    v = impl_->encodeAny(it->second, type, value);
  }
  params.str("field", eventName).num("time", timestamp).raw("value", v ? *v : "null");
  impl_->lifecycle(h, "script.invoke", std::move(params), "handler '" + eventName + "'");
}

void ProxyScriptEngine::eventsProcessed(ScriptHandle h, double timestamp) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !it->second.eventsProcessed) return;
  impl_->lifecycle(h, "script.eventsProcessed", impl_->clockParams(it->second).num("time", timestamp));
}

void ProxyScriptEngine::updateField(ScriptHandle h, const std::string &name, const std::any &value,
                                    core::X3DFieldType type) {
  auto it = impl_->scripts.find(h);
  if (it == impl_->scripts.end() || !impl_->scriptRunning(h)) return;
  auto v = impl_->encodeAny(it->second, type, value);
  if (!v) return;
  // A notification: ordered on the stream before the invoke that follows it.
  impl_->sendLine(impl_->hostOf(h),
                  Obj()
                      .str("jsonrpc", "2.0")
                      .str("method", "script.fieldChanged")
                      .raw("params", Obj().str("script", idOf(h)).str("field", name).raw("value", *v).done())
                      .done(),
                  Clock::now() + callBudget());
}

bool ProxyScriptEngine::hostAlive() const {
  if (impl_->hosts.empty()) return false;
  for (const auto &[key, host] : impl_->hosts)
    if (!host.running() || host.busy) return false;
  return true;
}
bool ProxyScriptEngine::hostBusy() const {
  for (const auto &[key, host] : impl_->hosts)
    if (host.running() && host.busy) return true;
  return false;
}
const std::string &ProxyScriptEngine::lastError() const { return impl_->lastError; }
const ScriptHostStats &ProxyScriptEngine::stats() const { return impl_->stats; }

} // namespace x3d::x3drc
