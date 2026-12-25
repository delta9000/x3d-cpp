#include "extract/scene_extractor/PlacementOrder.hpp"

#include <algorithm>
#include <bit>
#include <iterator>

namespace x3d::runtime::extract {

void PlacementOrder::reset(std::span<const RenderItemId> walked) {
  ids_.assign(walked.begin(), walked.end());
  ranks_.clear();
  siblings_.clear();
  index();
}

void PlacementOrder::index() {
  for (std::size_t i = 0; i < ids_.size(); ++i) {
    if (ids_[i] >= ranks_.size()) ranks_.resize(ids_[i] + std::size_t{1}, kAbsent);
    ranks_[ids_[i]] = static_cast<std::uint32_t>(i);
  }
}

std::uint32_t PlacementOrder::childIndex(const X3DNode *parent, const X3DNode *child,
                                         const Children &children) {
  const auto [entry, first] = siblings_.try_emplace(parent);
  auto &[list, scans, places] = entry->second;
  if (first) children(parent, list);
  constexpr std::size_t kScans = 64;
  if (scans < kScans) {
    ++scans;
    const auto found = std::ranges::find(list, child);
    return found == list.end() ? kAbsent : static_cast<std::uint32_t>(found - list.begin());
  }
  if (places.empty()) {
    places.reserve(list.size());
    for (std::size_t i = 0; i < list.size(); ++i) places.emplace(list[i], static_cast<std::uint32_t>(i));
  }
  const auto found = places.find(child);
  return found == places.end() ? kAbsent : found->second;
}

void PlacementOrder::update(const RenderDelta &delta, std::uint64_t topology, const Path &path,
                            const Children &children) {
  if (delta.added.empty() && delta.removed.empty()) return;
  if (topology != topology_) siblings_.clear();
  topology_ = topology;
  // An id can leave and return in one delta, for another placement.
  for (const auto *left : {&delta.removed, &delta.added})
    for (RenderItemId id : *left)
      if (id < ranks_.size()) ranks_[id] = kAbsent;
  std::erase_if(ids_, [&](RenderItemId id) { return ranks_[id] == kAbsent; });

  if (!delta.added.empty()) {
    const auto before = [&](RenderItemId a, RenderItemId b) {
      const PathKey &p = path(a), &q = path(b);
      const auto [x, y] = std::mismatch(p.begin(), p.end(), q.begin(), q.end());
      if (x == p.end() || y == q.end()) return p.size() != q.size() ? p.size() < q.size() : a < b;
      const X3DNode *parent = x == p.begin() ? nullptr : *std::prev(x);
      const auto i = childIndex(parent, *x, children), j = childIndex(parent, *y, children);
      return i != j ? i < j : a < b;
    };
    std::vector<RenderItemId> added = delta.added;
    if (!std::is_sorted(added.begin(), added.end(), before))
      std::sort(added.begin(), added.end(), before);
    added.erase(std::unique(added.begin(), added.end()), added.end());
    std::vector<RenderItemId> merged;
    merged.reserve(ids_.size() + added.size());
    if (added.size() * std::bit_width(ids_.size()) < ids_.size()) {
      auto rest = ids_.begin();
      for (RenderItemId id : added) {
        const auto at = std::lower_bound(rest, ids_.end(), id, before);
        merged.insert(merged.end(), rest, at);
        merged.push_back(id);
        rest = at;
      }
      merged.insert(merged.end(), rest, ids_.end());
    } else {
      std::merge(ids_.begin(), ids_.end(), added.begin(), added.end(), std::back_inserter(merged),
                 before);
    }
    ids_ = std::move(merged);
  }
  index();
}

} // namespace x3d::runtime::extract
