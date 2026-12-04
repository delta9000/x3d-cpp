// Prototype: Script nodes whose program runs in another process (a Java VM,
// say), driven over the X3DRC wire. ProxyScriptEngine is an ordinary
// runtime::ScriptEngine: each lifecycle call becomes a server-to-client
// request that blocks inside the event cascade until the host replies, so the
// outputs in the reply carry the triggering event's timestamp. While a request
// is outstanding the host may send nested `sai.*` requests back (field reads,
// writes, route edits), which run against the Script's SaiContext at once.
// Framing (one JSON-RPC 2.0 message per line), values (the X3DRC codec) and
// addresses are X3DRC 0.1's. The wire is described in
// docs/wiki/explanation/external-script-hosts.md. POSIX only.
#ifndef X3DRC_SCRIPT_HOST_HPP
#define X3DRC_SCRIPT_HOST_HPP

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
}

namespace x3d::x3drc {

struct ScriptHostOptions {
  /// argv of the host process. The engine starts it on the first load and
  /// talks to it over a socket pair bound to the child's stdin and stdout.
  std::vector<std::string> command;
  /// The language reported in script.load, e.g. "java".
  std::string language = "java";
  /// The scene that DEF names in nested `sai.*` addresses resolve in. Without
  /// one only "$self" resolves.
  const runtime::Scene *scene = nullptr;
  std::size_t maxMessageBytes = 1u << 20;
  /// How long the host has to start and send session.hello, and to answer
  /// script.load (class loading); later calls get callBudget().
  std::chrono::milliseconds startBudget{15000};
  /// Diagnostics: host stderr is not captured, this gets the engine's own
  /// lines (script errors, timeouts, the host exiting).
  std::function<void(const std::string &)> log;
};

/// Round-trip counters, for the latency smoke test.
struct ScriptHostStats {
  std::uint64_t calls = 0;  ///< server-to-host requests answered
  std::uint64_t nested = 0; ///< host-to-server sai.* requests served
  std::vector<double> callSeconds;   ///< wall time of each answered request
  std::vector<double> invokeSeconds; ///< the same, script.invoke only
};

class ProxyScriptEngine : public runtime::ScriptEngine {
public:
  explicit ProxyScriptEngine(ScriptHostOptions options);
  ~ProxyScriptEngine() override;
  ProxyScriptEngine(const ProxyScriptEngine &) = delete;
  ProxyScriptEngine &operator=(const ProxyScriptEngine &) = delete;

  runtime::ScriptHandle load(nodes::X3DNode &scriptNode, const std::string &source,
                             runtime::SaiContext &sai) override;
  void initialize(runtime::ScriptHandle handle) override;
  void shutdown(runtime::ScriptHandle handle) override;
  void prepareEvents(runtime::ScriptHandle handle, double now) override;
  void invoke(runtime::ScriptHandle handle, const std::string &eventName, const std::any &value,
              core::X3DFieldType type, double timestamp) override;
  void eventsProcessed(runtime::ScriptHandle handle, double timestamp) override;
  void updateField(runtime::ScriptHandle handle, const std::string &name, const std::any &value,
                   core::X3DFieldType type) override;

  /// False once the host exited, was killed after a timeout, or never started.
  bool hostAlive() const;
  /// The last error line given to the log.
  const std::string &lastError() const;
  const ScriptHostStats &stats() const;

private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::x3drc

#endif // X3DRC_SCRIPT_HOST_HPP
