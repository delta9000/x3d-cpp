// The live placements in scene order, kept across incremental deltas.
#ifndef X3D_RUNTIME_EXTRACT_PLACEMENT_ORDER_HPP
#define X3D_RUNTIME_EXTRACT_PLACEMENT_ORDER_HPP

#include "RenderPlacement.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <span>
#include <unordered_map>
#include <vector>

namespace x3d::runtime::extract {

/// A snapshot hands out ids in the order of its walk. Later deltas reuse and
/// append slots, so an id then says nothing about where its placement stands.
/// This inserts each arrival where a new walk would meet it.
class PlacementOrder {
public:
  /// Children of `parent` in walk order: the roots for a null parent.
  using Children = std::function<void(const X3DNode *parent, std::vector<const X3DNode *> &out)>;
  using Path = std::function<const PathKey &(RenderItemId)>;

  /// Start from the ids a walk emitted, in its order.
  void reset(std::span<const RenderItemId> walked);

  /// Apply one delta, removals first. `topology` changes with every edit that
  /// can change a child list. Reads only the paths of live placements.
  void update(const RenderDelta &delta, std::uint64_t topology, const Path &path,
              const Children &children);

  const std::vector<RenderItemId> &ids() const { return ids_; }
  /// Position of a live id in ids().
  std::size_t rank(RenderItemId id) const { return ranks_[id]; }

private:
  static constexpr std::uint32_t kAbsent = std::numeric_limits<std::uint32_t>::max();
  void index();
  std::uint32_t childIndex(const X3DNode *parent, const X3DNode *child, const Children &children);

  std::vector<RenderItemId> ids_;
  std::vector<std::uint32_t> ranks_; // by id
  // One arrival compares a few siblings, for which a scan of the list will do.
  struct Siblings {
    std::vector<const X3DNode *> list;
    std::size_t scans = 0;
    std::unordered_map<const X3DNode *, std::uint32_t> places;
  };
  std::unordered_map<const X3DNode *, Siblings> siblings_;
  std::uint64_t topology_ = 0;
};

} // namespace x3d::runtime::extract

#endif
