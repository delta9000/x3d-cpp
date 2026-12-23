// ResourceBudget.hpp — the thread-local meter that charges node,
// PROTO-instance and Inline work against ParseLimits during one top-level
// parse (ADR-0099). Budget and OperationCancelled are in RecursionLimits.hpp.
// namespace x3d::parse_meter.
#ifndef X3D_RESOURCE_BUDGET_HPP
#define X3D_RESOURCE_BUDGET_HPP

#include "RecursionLimits.hpp"

#include <cstddef>
#include <string>
#include <utility>

namespace x3d {

namespace parse_meter {

/// Work limits for one top-level parse (copied from codec::ParseLimits).
struct Limits {
  std::size_t maxNodes = 0;
  std::size_t maxProtoInstances = 0;
  std::size_t maxInlineLoads = 0;
  std::size_t maxFieldElements = 0;
  std::size_t maxClonedFieldBytes = 0;
  Budget budget;
};

/// Counters of one top-level parse, including nested Inline and EXTERNPROTO
/// documents and PROTO expansion.
struct Counts {
  std::size_t nodes = 0;          ///< built-in nodes created, clones included
  std::size_t protoInstances = 0; ///< PROTO instances expanded
  std::size_t inlineLoads = 0;    ///< Inline/InlineGeometry loads attempted
  std::size_t fileReads = 0;      ///< distinct files read from disk
  std::size_t clonedFieldBytes = 0; ///< field data copied by PROTO expansion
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

/// Charges this thread's work to a meter of its own while alive.
class MeterScope {
public:
  explicit MeterScope(Meter meter) : meter_(std::move(meter)), previous_(std::exchange(active(), &meter_)) {}
  ~MeterScope() { active() = previous_; }
  MeterScope(const MeterScope &) = delete;
  MeterScope &operator=(const MeterScope &) = delete;

private:
  Meter meter_;
  Meter *previous_;
};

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
/// PROTO expansion is about to copy `bytes` of MF element or string data.
inline void chargeClonedFieldBytes(std::size_t bytes) {
  auto *m = active();
  if (!m || bytes == 0) return;
  m->limits.budget.check("parse");
  if (bytes > m->limits.maxClonedFieldBytes - m->counts.clonedFieldBytes)
    throw ParseResourceLimitError("parse: maxClonedFieldBytes limit exceeded (" +
                                  std::to_string(m->limits.maxClonedFieldBytes) + ")");
  m->counts.clonedFieldBytes += bytes;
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
