// ResourceBudget.hpp — caller-owned deadline and cancel flag for parsing,
// runtime ticks, render extraction and glTF export (ADR-0099), and the
// thread-local meter that charges node, PROTO-instance and Inline work against
// ParseLimits during one top-level parse.
// namespace x3d (Budget, OperationCancelled) and x3d::parse_meter.
#ifndef X3D_RESOURCE_BUDGET_HPP
#define X3D_RESOURCE_BUDGET_HPP

#include "RecursionLimits.hpp"

#include <atomic>
#include <chrono>
#include <cstddef>
#include <optional>
#include <string>

namespace x3d {

/// A cancel flag or an expired deadline stopped the operation. It derives from
/// ParseResourceLimitError so every lenient path that already re-throws
/// resource exhaustion (Inline and EXTERNPROTO resolution) re-throws it too;
/// catch OperationCancelled first to tell the two apart.
class OperationCancelled : public ParseResourceLimitError {
public:
  using ParseResourceLimitError::ParseResourceLimitError;
};

/// Caller-owned stop conditions. Both are optional; an empty Budget never
/// stops anything. The flag is read with relaxed loads and may be set from any
/// thread; the deadline is read on the steady clock.
struct Budget {
  std::optional<std::chrono::steady_clock::time_point> deadline;
  const std::atomic<bool> *cancel = nullptr;

  bool active() const { return deadline.has_value() || cancel != nullptr; }
  bool stopped() const {
    return (cancel && cancel->load(std::memory_order_relaxed)) ||
           (deadline && std::chrono::steady_clock::now() >= *deadline);
  }
  /// Throw OperationCancelled naming `where` when the budget is stopped.
  void check(const char *where) const {
    if (!active()) return;
    if (cancel && cancel->load(std::memory_order_relaxed))
      throw OperationCancelled(std::string(where) + ": cancelled");
    if (deadline && std::chrono::steady_clock::now() >= *deadline)
      throw OperationCancelled(std::string(where) + ": deadline passed");
  }
};

namespace parse_meter {

/// Work limits for one top-level parse (copied from codec::ParseLimits).
struct Limits {
  std::size_t maxNodes = 0;
  std::size_t maxProtoInstances = 0;
  std::size_t maxInlineLoads = 0;
  std::size_t maxFieldElements = 0;
  Budget budget;
};

/// Counters of one top-level parse, including nested Inline and EXTERNPROTO
/// documents and PROTO expansion.
struct Counts {
  std::size_t nodes = 0;          ///< built-in nodes created, clones included
  std::size_t protoInstances = 0; ///< PROTO instances expanded
  std::size_t inlineLoads = 0;    ///< Inline/InlineGeometry loads attempted
  std::size_t fileReads = 0;      ///< distinct files read from disk
};

struct Meter {
  Limits limits;
  Counts counts;
};

/// The meter of the parse running on this thread, or null outside a parse.
inline Meter *&active() {
  static thread_local Meter *meter = nullptr;
  return meter;
}

inline void charge(std::size_t &count, std::size_t limit, const char *name) {
  auto *meter = active();
  if (!meter) return;
  meter->limits.budget.check("parse");
  if (++count > limit)
    throw ParseResourceLimitError(std::string("parse: ") + name + " limit exceeded (" +
                                  std::to_string(limit) + ")");
}

/// One built-in node created (reader, PROTO clone, Inline group).
inline void chargeNode() {
  if (auto *m = active()) charge(m->counts.nodes, m->limits.maxNodes, "maxNodes");
}
/// One PROTO instance expanded.
inline void chargeProtoInstance() {
  if (auto *m = active())
    charge(m->counts.protoInstances, m->limits.maxProtoInstances, "maxProtoInstances");
}
/// One Inline or InlineGeometry load attempted.
inline void chargeInlineLoad() {
  if (auto *m = active()) charge(m->counts.inlineLoads, m->limits.maxInlineLoads, "maxInlineLoads");
}
/// A field value of `elements` MF elements or string characters.
inline void checkFieldElements(std::size_t elements) {
  auto *m = active();
  if (!m || elements <= m->limits.maxFieldElements) return;
  throw ParseResourceLimitError("parse: maxFieldElements limit exceeded (" +
                                std::to_string(m->limits.maxFieldElements) + ")");
}

} // namespace parse_meter
} // namespace x3d

#endif // X3D_RESOURCE_BUDGET_HPP
