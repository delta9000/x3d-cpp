// Duktape implementation of the ISO/IEC 19777-1 ECMAScript language binding.
// Registered under "ecmascript" in ScriptSystem. See ADR-0022.
#ifndef X3D_RUNTIME_ECMASCRIPT_BACKEND_HPP
#define X3D_RUNTIME_ECMASCRIPT_BACKEND_HPP

#include "ScriptEngine.hpp"
#include "SaiContext.hpp"

#include <any>
#include <memory>
#include <string>
#include <string_view>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {

/**
 * @brief ECMAScript (Duktape) backend implementing the ScriptEngine seam.
 * @details One EcmaScriptBackend instance is shared across all ECMAScript
 *          Script nodes registered with the same ScriptSystem.  Each loaded
 *          script gets its own Duktape heap, keyed by the handle returned from
 *          load().  The handle is a simple 1-based index into the live-contexts
 *          table so the runtime never interprets the bits.
 *
 *          Browser native callbacks recover their SaiContext from a hidden own
 *          property stamped on each Browser method/getter at install time, so
 *          no engine-global state is needed to route a call back to its script.
 */
class EcmaScriptBackend : public ScriptEngine {
public:
  EcmaScriptBackend();
  ~EcmaScriptBackend() override;

  // Disallow copy/move — the context table holds raw pointers.
  EcmaScriptBackend(const EcmaScriptBackend &) = delete;
  EcmaScriptBackend &operator=(const EcmaScriptBackend &) = delete;

  // ScriptEngine interface.

  /// Java url entries (`java:`, `.class`, `.jar`) belong to another engine.
  UrlUse urlUse(std::string_view entry) const override {
    return isJavaScriptUrl(entry) ? UrlUse::Skip : ScriptEngine::urlUse(entry);
  }
  /// A fetched Java class file is not ECMAScript.
  bool acceptsSource(std::string_view source) const override { return !isJavaClassFile(source); }
  std::string syntaxError(std::string_view source) override;

  /**
   * @brief Compile and eval the source in a fresh Duktape heap.
   * @details The source is the decoded inline script body (the prefix has been
   *          stripped by ScriptSystem::decodeInlineSource before we see it).
   *          A fresh context is created, the Browser global installed, then the
   *          source evaluated to define globals.  On Duktape error the context
   *          is destroyed and kInvalidScriptHandle is returned.
   */
  ScriptHandle load(X3DNode &scriptNode, const std::string &source,
                    SaiContext &sai) override;

  /**
   * @brief Call the script's initialize() function (§29.2.3) if it exists.
   * @details A missing initialize() is not an error (spec: it's optional).
   */
  void initialize(ScriptHandle handle) override;

  /**
   * @brief Call the script's shutdown() function (§29.2.4) and destroy the
   *        Duktape heap.
   */
  void shutdown(ScriptHandle handle) override;
  void retire(ScriptHandle handle) override;

  /**
   * @brief Call prepareEvents(now) if the function exists in the script.
   */
  void prepareEvents(ScriptHandle handle, double now) override;

  /**
   * @brief Deliver one inputOnly event: call the handler with (value,timestamp).
   * @details The handler is the global function whose name == eventName. `value`
   *          (a std::any tagged by `type`) is marshalled to a JS value and
   *          passed as the first argument; `timestamp` as the second (§29.2.8
   *          two-argument convention).  A missing handler is a no-op.
   */
  void invoke(ScriptHandle handle, const std::string &eventName,
              const std::any &value, X3DFieldType type,
              double timestamp) override;

  /**
   * @brief Call eventsProcessed() if it exists in the script.
   */
  void eventsProcessed(ScriptHandle handle, double timestamp) override;
  void updateField(ScriptHandle handle, const std::string &name,
                   const std::any &value, X3DFieldType type) override;

private:
  /// The Duktape heaps and per-script state; Duktape stays out of this header.
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_ECMASCRIPT_BACKEND_HPP
