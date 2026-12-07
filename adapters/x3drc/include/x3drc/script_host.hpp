// Script nodes whose program runs in another process (a Java VM,
// say), driven over the X3DRC wire. ProxyScriptEngine is an ordinary
// runtime::ScriptEngine: each lifecycle call becomes a server-to-client
// request that blocks inside the event cascade until the host replies, so the
// outputs in the reply carry the triggering event's timestamp. While a request
// is outstanding the host may send nested `sai.*` requests back (field reads,
// writes, route edits, class bytes), which run against the Script's
// SaiContext at once. Framing (one JSON-RPC 2.0 message per line), values (the
// X3DRC codec) and addresses are X3DRC 0.1's. The wire is described in
// docs/wiki/explanation/external-script-hosts.md. POSIX only.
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

struct ScriptHostOptions {
  /// argv of the host process. The engine starts it on the first load and
  /// talks to it over a socket pair bound to the child's stdin and stdout.
  /// The child inherits stderr and no other descriptor.
  std::vector<std::string> command;
  /// The language reported in script.load, e.g. "java".
  std::string language = "java";
  /// The scene that DEF names in nested `sai.*` addresses resolve in. Without
  /// one only "$self" and node handles resolve.
  const runtime::Scene *scene = nullptr;
  /// The document the scene came from: version, profile, components and
  /// <meta> statements for the Java X3DExecutionContext and X3DScene. Without
  /// one those read as empty. X3DScene.addMetaData edits its <meta> list.
  runtime::X3DDocument *document = nullptr;
  /// Fetches the class files a Script's program needs beyond the one its url
  /// named (`sai.loadClass`). Use the ScriptSystem's resolver, so script code
  /// reaches the host only through the runtime's asset policy.
  runtime::extract::AssetResolver resolver;
  std::size_t maxMessageBytes = 1u << 20;
  /// How long the host has to start and send session.hello, and to answer
  /// script.load (class loading); later calls get callBudget().
  std::chrono::milliseconds startBudget{15000};
  /// After a call overruns its budget the host is "busy": calls fail at once
  /// (the event is dropped and logged) until the late reply arrives. A host
  /// busy for longer than this is killed and restarted.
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
