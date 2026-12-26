// Language-independent script interface (ISO/IEC 19775-1 §29.1).
// Values cross as std::any containing an X3D field type, tagged by X3DFieldType.
// Language-specific types and marshalling remain private to each backend.
#ifndef X3D_RUNTIME_SCRIPT_ENGINE_HPP
#define X3D_RUNTIME_SCRIPT_ENGINE_HPP

#include "x3d/core/X3DReflection.hpp"  // X3DFieldType (type tag carried alongside values)

#include <any>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include "CoreTypes.hpp"

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {

class SaiContext;

/**
 * @brief Opaque handle a backend returns from load() to identify a loaded
 *        script instance. Zero is the canonical "no/invalid handle" value.
 * @details The runtime never interprets the bits; it only passes a handle back
 *          to the same backend that minted it. A backend is free to encode an
 *          index, a pointer, or any token it likes.
 */
using ScriptHandle = std::uint64_t;

inline constexpr ScriptHandle kInvalidScriptHandle = 0;

/// True for a url entry that carries its program inline:
/// `ecmascript:`, `javascript:` or `vrmlscript:` (ISO/IEC 19777-1 §4.2).
inline bool isInlineScriptUrl(std::string_view entry) {
  for (std::string_view scheme : {"ecmascript:", "javascript:", "vrmlscript:"})
    if (entry.substr(0, scheme.size()) == scheme) return true;
  return false;
}

/// True for a url entry that names Java code: `java:` + class name, or a path
/// whose name (query and fragment aside) ends in `.class` or `.jar`
/// (ISO/IEC 19777-2).
inline bool isJavaScriptUrl(std::string_view entry) {
  if (entry.substr(0, 5) == "java:") return true;
  if (isInlineScriptUrl(entry)) return false;
  entry = entry.substr(0, entry.find_first_of("?#"));
  auto endsWith = [&](std::string_view tail) {
    return entry.size() >= tail.size() && entry.substr(entry.size() - tail.size()) == tail;
  };
  return endsWith(".class") || endsWith(".jar");
}

/// True when `source` starts with the Java class-file magic 0xCAFEBABE.
inline bool isJavaClassFile(std::string_view source) {
  return source.size() >= 4 && static_cast<unsigned char>(source[0]) == 0xCA &&
         static_cast<unsigned char>(source[1]) == 0xFE && static_cast<unsigned char>(source[2]) == 0xBA &&
         static_cast<unsigned char>(source[3]) == 0xBE;
}

/**
 * @brief Abstract Script backend: compiles a script and dispatches events to it.
 * @details One ScriptEngine instance backs a whole *language* (e.g. "ecmascript")
 *          and may hold many loaded scripts, each addressed by a ScriptHandle.
 *          The lifecycle mirrors ISO 19775-1 §29.2:
 *            - load(): compile/parse the source for a Script node.
 *            - initialize(): run the script's initialize() before its first event.
 *            - prepareEvents(): once per timestamp, before any ROUTE processing.
 *            - invoke(): deliver one inputOnly event to its handler.
 *            - eventsProcessed(): after a batch of received events.
 *            - shutdown(): on node removal or url change.
 *
 *          A backend reaches back into the scene (read/write fields, routes,
 *          browser info) through the SaiContext supplied at load time. The SAI
 *          surface is the *only* sanctioned channel from backend to runtime, and
 *          it enforces the directOutput gate.
 *
 *          Threading: an engine is not thread-safe. All calls on one instance,
 *          for any of its scripts, must come from one thread at a time (the
 *          runtime drives scripts from the thread that runs the event cascade).
 *          Hosts that want scripts on several threads use one engine per thread.
 */
class ScriptEngine {
public:
  virtual ~ScriptEngine() = default;

  /// Default wall-clock budget for one call into script code.
  static constexpr std::chrono::milliseconds kDefaultCallBudget{2000};

  /**
   * @brief Bound how long one call into script code may run.
   * @details Script source comes from the document, so a handler (or the
   *          script's top level) that never returns would otherwise hang the
   *          host. Each entry into script code (load, initialize, one invoke,
   *          prepareEvents, eventsProcessed, shutdown) gets this much wall-clock
   *          time, including reading its outputs back. What the engine itself
   *          sets up before the source runs does not count. A call that exceeds it
   *          is interrupted and treated as a script error; the script stays
   *          loaded and later calls get a fresh budget. Zero disables the limit.
   *          A backend without an interrupt mechanism may ignore it.
   *          ScriptSystem gives the event functions of one Script the same time
   *          together in one tick; the events left over wait for the next tick.
   */
  void setCallBudget(std::chrono::milliseconds budget) { callBudget_ = budget; }
  std::chrono::milliseconds callBudget() const { return callBudget_; }

  /// Most elements a script value converts to one MF field value (or pixels to
  /// one SFImage). A script controls an array's `length` without allocating
  /// (`a.length = 4e9`, or a plain `{length: 4e9}`), and the converted field
  /// lives on the native heap, outside the script's memory cap. A longer value
  /// raises a RangeError in the script instead of converting.
  static constexpr std::uint32_t kMaxMFLength = std::uint32_t{1} << 22;

  /// Most text, in UTF-8 bytes, one MFString value converts to. Its elements
  /// can all be the same script string, which the script's heap holds once and
  /// the field once per element.
  static constexpr std::size_t kMaxMFStringBytes = std::size_t{1} << 26;

  /// Default cap on a script's heap, in bytes.
  static constexpr std::size_t kDefaultMemoryLimit = std::size_t{256} << 20;

  /**
   * @brief Cap how much memory script code may allocate, in bytes.
   * @details Within its call budget a script could still allocate gigabytes
   *          and get the host killed. Past the cap an allocation fails; the
   *          engine collects garbage and retries, then raises an out-of-memory
   *          error, which is contained like any other script error. Applies to
   *          scripts loaded after the call. Zero disables the cap. The cap is
   *          per script: each loaded script has its own heap, so one script
   *          cannot use up another's budget. setTotalMemoryLimit bounds the
   *          sum over all of the engine's scripts.
   */
  void setMemoryLimit(std::size_t bytes) { memoryLimit_ = bytes; }
  std::size_t memoryLimit() const { return memoryLimit_; }

  /// Default cap on the heaps of all of one engine's scripts together.
  static constexpr std::size_t kDefaultTotalMemoryLimit = std::size_t{1} << 30;

  /// The bytes the scripts of one engine have allocated, against its total
  /// cap. Backends charge every script heap's allocations here as well as to
  /// the per-script cap.
  struct MemoryTotal {
    std::size_t used = 0;
    std::size_t limit = kDefaultTotalMemoryLimit; ///< 0 = unlimited
    /// Whether `growth` more bytes stay within the cap.
    bool fits(std::size_t growth) const {
      return limit == 0 || (used <= limit && growth <= limit - used);
    }
  };

  /**
   * @brief Cap the heaps of all this engine's scripts together, in bytes.
   * @details The per-script cap (setMemoryLimit) keeps one script from using
   *          up another's budget, but a document can hold any number of
   *          scripts. This cap bounds their sum: past it an allocation in any
   *          script fails the same way as at the per-script cap. It takes
   *          effect at once, for scripts already loaded too. Zero disables it.
   */
  void setTotalMemoryLimit(std::size_t bytes) { total_->limit = bytes; }
  /// Bytes currently allocated by this engine's script heaps.
  std::size_t totalMemoryUsed() const { return total_->used; }

  /// How a backend takes one entry of a Script's url list.
  enum class UrlUse {
    Skip,   ///< Not this backend's language: the next engine, then the next entry, is tried
    Fetch,  ///< Fetch it through the AssetResolver, then ask acceptsSource()
    Direct, ///< The entry is the program: inline schemes are decoded, other entries passed as written
  };

  /**
   * @brief Whether this backend runs a url entry, and how it gets the program.
   * @details ScriptSystem walks the url list in order (§29.2.8) and offers each
   *          entry to its engines in registration order. The default runs
   *          inline entries directly and fetches everything else, which suits a
   *          host with one engine. A backend that shares a ScriptSystem with
   *          others skips the entries of other languages.
   */
  virtual UrlUse urlUse(std::string_view entry) const {
    return isInlineScriptUrl(entry) ? UrlUse::Direct : UrlUse::Fetch;
  }

  /**
   * @brief Whether this backend can run `source` (fetched bytes or
   *        `Script.sourceCode`).
   * @details Asked before load(). The default accepts anything.
   */
  virtual bool acceptsSource(std::string_view /*source*/) const { return true; }

  /**
   * @brief Compile `source` without running any of it.
   * @details Returns the engine's message for the first syntax error, or an
   *          empty string when the program compiles or the backend cannot
   *          check it without running it (the default). `x3d validate` reports
   *          the message. Throws std::bad_alloc when the checker itself cannot
   *          start.
   */
  virtual std::string syntaxError(std::string_view /*source*/) { return {}; }

  /**
   * @brief load() for a program taken from url entry `urlEntry`.
   * @details ScriptSystem calls this; `urlEntry` is empty for
   *          `Script.sourceCode`. A backend that resolves further files
   *          relative to the entry (Java helper classes) overrides it; the
   *          default calls load().
   */
  virtual ScriptHandle loadFromUrl(X3DNode &scriptNode, const std::string &source, SaiContext &sai,
                                   const std::string & /*urlEntry*/) {
    return load(scriptNode, source, sai);
  }

  /**
   * @brief Compile `source` for `scriptNode`; return a handle (or invalid).
   * @param scriptNode The owning Script node (its author fields define the
   *        interface the script may read/write; directOutput gates the SAI).
   * @param source The decoded script body (inline ecmascript: text, or fetched
   *        external source) — already language-appropriate for this backend.
   * @param sai The in-process SAI surface the script calls back into. The engine
   *        must not outlive `sai`; the runtime owns lifetime ordering.
   * @return A non-zero handle on success, kInvalidScriptHandle on failure.
   */
  virtual ScriptHandle load(X3DNode &scriptNode, const std::string &source,
                            SaiContext &sai) = 0;

  /** @brief Run the script's initialize() (§29.2.3); before its first event. */
  virtual void initialize(ScriptHandle handle) = 0;

  /** @brief Run the script's shutdown() (§29.2.4); on removal / url change. */
  virtual void shutdown(ScriptHandle handle) = 0;

  /**
   * @brief Run shutdown() for a url change while the scene stays live.
   * @details §29.2.3: outputs shutdown() writes are events of the current
   *          timestamp. Backends that read author outputs back override this;
   *          the default only shuts down.
   */
  virtual void retire(ScriptHandle handle) { shutdown(handle); }

  /**
   * @brief Collect spontaneous/async data once per timestamp, before ROUTEs.
   * @details Maps to the script's prepareEvents() (§29.2.5). Called once per
   *          timestamp by ScriptSystem before any route processing, so a script
   *          may emit sensor-like outputs at the frame's leading edge.
   */
  virtual void prepareEvents(ScriptHandle handle, double now) = 0;

  /**
   * @brief Deliver one inputOnly event to the script (§29.2.2).
   * @param handle The loaded script.
   * @param eventName The author field name receiving the event (the handler the
   *        backend dispatches to; e.g. ECMAScript calls a function of this name).
   * @param value The event value, boxed in std::any (concrete C++ type per the
   *        field's X3DFieldType). never a scripting-language object.
   * @param type The field's type tag, so the backend can marshal `value`.
   * @param timestamp The event's timestamp; values the script emits in response
   *        carry this same timestamp (conceptually zero elapsed time).
   */
  virtual void invoke(ScriptHandle handle, const std::string &eventName,
                      const std::any &value, X3DFieldType type,
                      double timestamp) = 0;

  /**
   * @brief Signal the end of a batch of received events (§29.2.2).
   * @details Lets order-independent scripts emit fewer events. Called at most
   *          once per script per cascade batch, after all inputOnly events for
   *          this timestamp were invoked.
   */
  virtual void eventsProcessed(ScriptHandle handle, double timestamp) = 0;

  /**
   * @brief An inputOutput author field received a value from outside the
   *        script (a ROUTE or another script's SAI write).
   * @details Update the script's own view of the field (e.g. a JS global) so
   *          the script reads the new value, and so the backend's readback
   *          does not treat the script's stale copy as a fresh write. Invokes
   *          no handler. The default does nothing, for backends with no
   *          script-side copy of field values.
   */
  virtual void updateField(ScriptHandle /*handle*/, const std::string & /*name*/,
                           const std::any & /*value*/, X3DFieldType /*type*/) {}

protected:
  /// The engine-wide account a backend charges script allocations to. Its
  /// address is stable for the engine's lifetime, and script heaps freed in
  /// a derived destructor still find it.
  MemoryTotal &memoryTotal() { return *total_; }

private:
  std::chrono::milliseconds callBudget_{kDefaultCallBudget};
  std::size_t memoryLimit_ = kDefaultMemoryLimit;
  std::unique_ptr<MemoryTotal> total_ = std::make_unique<MemoryTotal>();
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCRIPT_ENGINE_HPP
