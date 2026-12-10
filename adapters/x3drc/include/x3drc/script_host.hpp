// Script nodes whose program runs outside the runtime (a Java VM, a Node
// process, a browser Worker), driven over the X3DRC wire. ProxyScriptEngine is an ordinary
// runtime::ScriptEngine: each lifecycle call becomes a server-to-client
// request that blocks inside the event cascade until the host replies, so the
// outputs in the reply carry the triggering event's timestamp. While a request
// is outstanding the host may send nested `sai.*` requests back (field reads,
// writes, route edits, class bytes), which run against the Script's
// SaiContext at once. Framing (one JSON-RPC 2.0 message per line), values (the
// X3DRC codec) and addresses are X3DRC 0.1's. The wire is described in
// docs/wiki/explanation/external-script-hosts.md. A ScriptHostLink carries
// the bytes: a child process on POSIX, or whatever the embedder supplies (the
// C ABI's x3d_script_host, which the browser build backs with Workers).
#ifndef X3DRC_SCRIPT_HOST_HPP
#define X3DRC_SCRIPT_HOST_HPP

#include "AssetResolver.hpp"
#include "ScriptEngine.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace x3d::runtime {
class Scene;
class X3DDocument;
}

namespace x3d::x3drc {

/// The byte stream to one host. ProxyScriptEngine frames one JSON-RPC message
/// per line over it and owns every protocol rule; a link only moves bytes and
/// starts and stops the host.
class ScriptHostLink {
public:
  using Clock = std::chrono::steady_clock;
  enum class Io {
    Ok,      ///< the whole write was taken; a read appended at least one byte
    Timeout, ///< nothing happened before the deadline (a write sent nothing)
    Broken,  ///< part of a write was sent: the stream is unusable
    Closed,  ///< the host is gone
  };
  virtual ~ScriptHostLink() = default;
  /// Start the host. False, with `error` set, when it cannot start.
  virtual bool open(std::string &error) = 0;
  /// Send all of `bytes` before `deadline`.
  virtual Io write(std::string_view bytes, Clock::time_point deadline) = 0;
  /// Append the bytes that arrive before `deadline` to `into`.
  virtual Io read(std::string &into, Clock::time_point deadline) = 0;
  /// End the host, forcibly when `kill`. Returns how it ended ("exited with
  /// status 3"), or empty when the link cannot tell.
  virtual std::string close(bool kill) = 0;
};

/// A link to a child process started from `argv`, over a socket pair bound to
/// its stdin and stdout; it inherits stderr and no other descriptor. POSIX
/// only (X3DRC_HAVE_PROCESS_LINK).
std::unique_ptr<ScriptHostLink> makeProcessLink(std::vector<std::string> argv);

struct ScriptHostOptions {
  /// argv of the host process. The engine starts it on the first load and
  /// talks to it over a socket pair bound to the child's stdin and stdout.
  /// The child inherits stderr and no other descriptor. Ignored when `link`
  /// is set.
  std::vector<std::string> command;
  /// Makes the link to a new host, in place of `command`.
  std::function<std::unique_ptr<ScriptHostLink>()> link;
  /// The language reported in script.load: "java" (class files and `java:`
  /// names) or "ecmascript" (inline and fetched ECMAScript, with the binding's
  /// preludes, Browser services, clock and field defaults on the wire).
  std::string language = "java";
  /// One host per Script instead of one for all: Scripts cannot reach each
  /// other's state, and a host that is killed or crashes takes only its own
  /// Script with it.
  bool hostPerScript = false;
  /// The scene that DEF names in nested `sai.*` addresses resolve in. Without
  /// one only "$self" and node handles resolve.
  const runtime::Scene *scene = nullptr;
  /// The document the scene came from: version, profile, components and
  /// <meta> statements for the Java X3DExecutionContext and X3DScene. Without
  /// one those read as empty. X3DScene.addMetaData edits its <meta> list.
  runtime::X3DDocument *document = nullptr;
  /// Java only: fetches the class files a Script's program needs beyond the one its url
  /// named (`sai.loadClass`). Use the ScriptSystem's resolver, so script code
  /// reaches the host only through the runtime's asset policy.
  runtime::extract::AssetResolver resolver;
  std::size_t maxMessageBytes = 1u << 20;
  /// How long the host has to start and send session.hello, and to answer
  /// script.load (class loading); later calls get callBudget().
  std::chrono::milliseconds startBudget{15000};
  /// After a call overruns its budget the host is "busy": calls fail at once
  /// (the event is dropped and logged) until the late reply arrives. A host
  /// busy for longer than this is killed and restarted. Zero kills the host as
  /// soon as a call overruns; it restarts at the next timestamp.
  std::chrono::milliseconds hangLimit{10000};
  /// Restarts allowed within restartWindow before the host stays down. A
  /// restart reloads and re-initializes the host's Scripts; their state is lost.
  int maxRestarts = 3;
  std::chrono::milliseconds restartWindow{60000};
  /// Nested `sai.*` requests served within one call before the rest fail
  /// with resource_limit.
  std::size_t maxNestedPerCall = 100000;
  /// Engine calls nested inside each other (a nested write that changes a
  /// Script's url, which loads it) before the next one is refused.
  std::size_t maxCallDepth = 16;
  /// Fields of other nodes one Script may listen to at once (sai.watch).
  std::size_t maxWatchesPerScript = 1024;
  /// Record the wall time of every call in stats(); off by default.
  bool recordTimings = false;
  /// Diagnostics: this gets the engine's own lines (script errors, timeouts,
  /// the host exiting or restarting).
  std::function<void(const std::string &)> log;
};

/// argv that starts the bundled Java host (adapters/x3drc/java): `java` from
/// $JAVA_HOME/bin when that exists, else from PATH, with `-cp classpath` and
/// the host's main class. `classpath` is the host jar, then any directories or
/// jars that `java:` url entries name classes in.
std::vector<std::string> javaHostCommand(const std::string &classpath);

/// Round-trip counters, for the latency smoke test.
struct ScriptHostStats {
  std::uint64_t calls = 0;    ///< server-to-host requests answered
  std::uint64_t nested = 0;   ///< host-to-server sai.* requests served
  std::uint64_t dropped = 0;  ///< calls failed at once while the host was busy or down
  std::uint64_t restarts = 0; ///< host processes started after the first
  std::vector<double> callSeconds;   ///< with recordTimings: each answered request
  std::vector<double> invokeSeconds; ///< the same, script.invoke only
};

class ProxyScriptEngine : public runtime::ScriptEngine {
public:
  explicit ProxyScriptEngine(ScriptHostOptions options);
  ~ProxyScriptEngine() override;
  ProxyScriptEngine(const ProxyScriptEngine &) = delete;
  ProxyScriptEngine &operator=(const ProxyScriptEngine &) = delete;

  /// Java entries only: `java:` names are passed as written, `.class` files
  /// are fetched. Jar files, inline ECMAScript and other files are skipped,
  /// so a ScriptSystem offers them to its other engines.
  UrlUse urlUse(std::string_view entry) const override;
  /// A class file (0xCAFEBABE) or a `java:` class name.
  bool acceptsSource(std::string_view source) const override;
  /// As load(); helper classes the host asks for (sai.loadClass) resolve
  /// relative to `urlEntry`.
  runtime::ScriptHandle loadFromUrl(nodes::X3DNode &scriptNode, const std::string &source,
                                    runtime::SaiContext &sai, const std::string &urlEntry) override;
  runtime::ScriptHandle load(nodes::X3DNode &scriptNode, const std::string &source,
                             runtime::SaiContext &sai) override;
  void initialize(runtime::ScriptHandle handle) override;
  void shutdown(runtime::ScriptHandle handle) override;
  void retire(runtime::ScriptHandle handle) override;
  void prepareEvents(runtime::ScriptHandle handle, double now) override;
  void invoke(runtime::ScriptHandle handle, const std::string &eventName, const std::any &value,
              core::X3DFieldType type, double timestamp) override;
  void eventsProcessed(runtime::ScriptHandle handle, double timestamp) override;
  void updateField(runtime::ScriptHandle handle, const std::string &name, const std::any &value,
                   core::X3DFieldType type) override;

  /// True while a host process is running and not known to be hung.
  bool hostAlive() const;
  /// True after a call overran its budget and before the late reply arrived.
  bool hostBusy() const;
  /// The last error line given to the log.
  const std::string &lastError() const;
  const ScriptHostStats &stats() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::x3drc

#endif // X3DRC_SCRIPT_HOST_HPP
