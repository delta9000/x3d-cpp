// Posting records and dispatch state shared by the execution context and cascade.
#ifndef X3D_RUNTIME_EVENT_CASCADE_DETAIL_HPP
#define X3D_RUNTIME_EVENT_CASCADE_DETAIL_HPP

#include "X3DEventCascadeDecl.hpp"
#include "X3DEventGraph.hpp"

#include <array>
#include <span>

namespace x3d::runtime {

struct EventCascade::Endpoint {
  FieldAddress address;
  std::size_t hash = 0;
  std::size_t nextPosted = noIndex;
  std::size_t binding = noIndex;
  bool matches(X3DNode *node, std::string_view field) const;
};

struct EventCascade::GeneratedField {
  const std::type_info *builtin;
  const FieldInfo *field;
  FieldWriteEffects effects;
};

struct EventCascade::OriginGuard {
  Origin &slot;
  Origin previous;
  ~OriginGuard() { slot = previous; }
};

struct EventCascade::BoundRoute {
  std::size_t target;
  std::uint64_t stamp = 0;
};

// Snapshots name stable indexes in the edge table. The two common
// fan-outs need no heap allocation, even on the reflected path.
struct EventCascade::BoundRoutes {
  using Short = std::array<std::size_t, 2>;
  using Long = std::shared_ptr<const std::vector<std::size_t>>;
  std::variant<Short, Long> list = Short{noIndex, noIndex};

  std::span<const std::size_t> edges() const;
};

// A typed arrival needs both the node at the front of this record and
// the short fan-out at the back. Keep them on one cache line on x86-64.
struct alignas(64) EventCascade::Dispatch {
  X3DNode *node = nullptr;
  std::uint64_t produced = 0;
  std::size_t binding = noIndex;
  EventGraph::SourceBinding<BoundRoutes> routes{};
};

// Each page is allocated at its final size. Enqueuing from a callback
// can grow the page directory while its current field address stays live.
struct EventCascade::EndpointTable::Page {
  Page();
  std::vector<Dispatch> dispatch;
  std::vector<Endpoint> entries;
  std::uint64_t listenerGeneration = 0;
  std::uint64_t unobserved = 0;
};

template<class Listeners>
inline bool EventCascade::EndpointTable::listens(std::size_t index, std::uint64_t generation,
                                                const Listeners &listeners, const X3DNode *node) {
  static_assert(pageSize <= 64);
  auto &page = pages_[index / pageSize];
  if (page.listenerGeneration != generation) {
    page.listenerGeneration = generation;
    page.unobserved = 0;
  }
  const auto bit = std::uint64_t{1} << (index % pageSize);
  if (page.unobserved & bit) return false;
  if (listeners.contains(node)) return true;
  page.unobserved |= bit;
  return false;
}

// Both arrays stay live across callbacks. A typed drain only walks
// dispatch records, without bringing field names into the working set.
inline EventCascade::Dispatch &EventCascade::EndpointTable::dispatch(std::size_t i) {
  return pages_[i / pageSize].dispatch[i % pageSize];
}

inline EventCascade::Delivery::Delivery(std::size_t to, Origin from, const AnimationValue &value)
    : target(to), origin(from), payload(value) {}

inline void EventCascade::markProduced(Dispatch &target) {
  target.produced = timestamp_;
  ++activeEndpoints_;
}

inline bool EventCascade::fire(BoundRoute &edge) {
  if (edge.stamp == timestamp_) return false;
  edge.stamp = timestamp_;
  ++activeEdges_;
  return true;
}

inline bool EventCascade::destroyed(const X3DNode *node) const {
  if (loose_.empty()) return false;
  const auto it = loose_.find(node);
  return it != loose_.end() && it->second.expired();
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EVENT_CASCADE_DETAIL_HPP
