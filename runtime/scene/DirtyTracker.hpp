// DirtyTracker.hpp — per-node dirty category bits + changed-node list.
// The HdChangeTracker analog: the cascade feeds it during a tick; the consumer
// pulls changedNodes() after the tick. Keyed by const X3DNode*. Side table —
// nothing is stored on the node. namespace x3d::runtime.
#ifndef X3D_RUNTIME_DIRTY_TRACKER_HPP
#define X3D_RUNTIME_DIRTY_TRACKER_HPP

#include <algorithm>
#include <cstddef>
#include <functional>
#include <span>
#include <unordered_set>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {
namespace extract { class SceneExtractor; }
using x3d::nodes::X3DNode;

enum DirtyFlags : unsigned {
  DirtyNone           = 0,
  DirtyLocalTransform = 1u << 0, // a Transform's TRS field changed
  DirtyWorldTransform = 1u << 1, // world matrix recomputed this tick
  DirtyChildren       = 1u << 2, // node-reference or visibility changed
  DirtyField          = 1u << 3, // any other field changed
  DirtyBounds         = 1u << 4, // a node's local/world AABB needs recompute
  DirtyActiveChild    = 1u << 5, // selection changed; node references stay valid
  DirtyHint           = 1u << 6, // application hint changed; scene state was unaffected
};

class DirtyTracker {
public:
  void markDirty(const X3DNode *n, unsigned flags) {
    if (!n) return;
    const auto next = changed_.size();
    // Recurring animations often mark the same nodes in the same order.
    // Only the prefix in changed_ is live. Reuse the next index on an exact
    // match, overwriting (never merging) the previous tick's flags.
    if (next < entries_.size() && entries_[next].node == n) {
      changed_.push_back(n);
      entries_[next].flags = flags;
      return;
    }
    // Interpolator outputs and propagated world transforms often revisit
    // a run of first writes in order. Only merge into the live prefix.
    if (repeat_ < next && entries_[repeat_].node == n) {
      entries_[repeat_++].flags |= flags;
      return;
    }
    if (slots_.empty()) slots_.assign(16, vacant);
    auto i = slotFor(n);
    if (slots_[i] < next) {
      entries_[slots_[i]].flags |= flags;
      repeat_ = slots_[i] + 1;
      return;
    }
    // A different first-write order retires the unused suffix once. Repeated
    // writes to the live prefix above don't disrupt the remaining matches.
    if (next < entries_.size() || next >= slots_.size() / 2) {
      if (next >= slots_.size() / 2) slots_.resize(slots_.size() * 2);
      entries_.resize(next);
      reindex();
      i = slotFor(n);
    }
    entries_.push_back({n, flags});
    slots_[i] = next;
    changed_.push_back(n);
  }

  unsigned flags(const X3DNode *n) const {
    if (changed_.empty()) return DirtyNone;
    const auto i = slots_[slotFor(n)];
    return i < changed_.size() ? entries_[i].flags : DirtyNone;
  }

  const std::vector<const X3DNode *> &changedNodes() const { return changed_; }

  void removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
    if (entries_.empty() || nodes.empty()) return;
    entries_.resize(changed_.size());
    std::erase_if(entries_, [&](const Entry &entry) { return nodes.contains(entry.node); });
    std::erase_if(changed_, [&](const X3DNode *node) { return nodes.contains(node); });
    reindex();
  }

  void clear() {
    if (changed_.empty()) return;
    // Avoid keeping a formerly large index active on subsequent sparse ticks.
    if (changed_.size() < slots_.size() / 8) {
      slots_.clear();
      entries_.clear();
    }
    changed_.clear();
  }

private:
  friend class TransformSystem;
  friend class BoundsSystem;
  friend class extract::SceneExtractor;

  struct Entry {
    const X3DNode *node;
    unsigned flags;
  };
  static constexpr std::size_t vacant = static_cast<std::size_t>(-1);

  std::span<const Entry> changes() const { return {entries_.data(), changed_.size()}; }

  void reindex() {
    std::fill(slots_.begin(), slots_.end(), vacant);
    for (std::size_t i = 0; i < entries_.size(); ++i)
      slots_[slotFor(entries_[i].node)] = i;
  }

  // The keys are aligned pointers. Mix their upper bits into the low bits
  // before probing the power-of-two table, which is at most half full.
  std::size_t slotFor(const X3DNode *node) const {
    auto hash = std::hash<const X3DNode *>{}(node);
    hash = (hash ^ (hash >> 16)) * 0x9e3779b9u;
    const auto mask = slots_.size() - 1;
    auto i = (hash ^ (hash >> 16)) & mask;
    while (slots_[i] != vacant && entries_[slots_[i]].node != node) i = (i + 1) & mask;
    return i;
  }

  std::vector<std::size_t> slots_;
  std::vector<Entry> entries_;
  std::vector<const X3DNode *> changed_;
  std::size_t repeat_ = 0;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DIRTY_TRACKER_HPP
