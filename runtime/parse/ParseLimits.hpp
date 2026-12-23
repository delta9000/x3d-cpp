// The work one document parse may do, and the limits of documents loaded while
// a session runs (ADR-0099).
#ifndef X3D_PARSE_LIMITS_HPP
#define X3D_PARSE_LIMITS_HPP

#include "../ResourceBudget.hpp"

#include <cstddef>

namespace x3d::codec {

/// Shared by all synchronous nested parseFile/parseDocument calls, including
/// custom resolvers. Counts the top-level document in depth. Input bytes include
/// every attempted file read and memory document; gzip additionally charges its
/// decoded bytes. Limits bound input work, not the resulting scene's heap size.
/// Only the outermost call chooses limits; each independent call resets them.
/// Exhaustion throws ParseResourceLimitError naming the limit, never a
/// recoverable URL warning. A set cancel flag or a passed deadline in `budget`
/// throws OperationCancelled (a ParseResourceLimitError) at the next charge.
/// Work counts (`maxNodes`, `maxProtoInstances`, `maxInlineLoads`) cover every
/// nested Inline and EXTERNPROTO document and PROTO expansion. ADR-0099.
struct ParseLimits {
  std::size_t maxDocumentDepth = 64;
  std::size_t maxInputBytes = 256u * 1024u * 1024u;
  /// Built-in nodes created: read, cloned by PROTO expansion, or Inline groups.
  std::size_t maxNodes = 10'000'000;
  /// PROTO instances expanded, nested body instances counted per expansion.
  std::size_t maxProtoInstances = 1'000'000;
  /// Inline and InlineGeometry loads attempted.
  std::size_t maxInlineLoads = 10'000;
  /// Largest field value: MF value tokens, or SF/MFString characters.
  std::size_t maxFieldElements = 64u * 1024u * 1024u;
  /// MF element and string bytes copied by PROTO expansion, summed over every
  /// instance: body fields, author fields and values forwarded through IS.
  std::size_t maxClonedFieldBytes = 512u * 1024u * 1024u;
  Budget budget;
};

/// The meter that charges work against `limits`.
inline parse_meter::Meter meterFor(const ParseLimits &limits) {
  return {{limits.maxNodes, limits.maxProtoInstances, limits.maxInlineLoads,
           limits.maxFieldElements, limits.maxClonedFieldBytes, limits.budget}, {}};
}

/// While alive, the SDK's document loaders use `limits` for a document loaded
/// on this thread outside any parse, where they otherwise use the defaults.
/// RuntimeSession opens one per tick (SessionOptions::parseLimits).
class LoadLimitsScope {
public:
  explicit LoadLimitsScope(const ParseLimits &limits) : previous_(active()) { active() = &limits; }
  ~LoadLimitsScope() { active() = previous_; }
  LoadLimitsScope(const LoadLimitsScope &) = delete;
  LoadLimitsScope &operator=(const LoadLimitsScope &) = delete;

  /// The limits in force, or the defaults.
  static ParseLimits current() { return active() ? *active() : ParseLimits{}; }

private:
  static const ParseLimits *&active() {
    static thread_local const ParseLimits *limits = nullptr;
    return limits;
  }
  const ParseLimits *previous_;
};

} // namespace x3d::codec

#endif // X3D_PARSE_LIMITS_HPP
