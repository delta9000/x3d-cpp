// DirtyTracker.hpp — per-node dirty category bits + changed-node list.
// The HdChangeTracker analog: the cascade feeds it during a tick; the consumer
// pulls changedNodes() after the tick. Keyed by const X3DNode*. Side table —
// nothing is stored on the node. namespace x3d::runtime.
#ifndef X3D_RUNTIME_DIRTY_TRACKER_HPP
#define X3D_RUNTIME_DIRTY_TRACKER_HPP

#include <algorithm>
#include <cstddef>
#include <functional>
#include <unordered_set>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {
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
    if (slots_.empty()) slots_.resize(16);
    auto i = slotFor(slots_, n);
    if (!slots_[i].node && changed_.size() >= slots_.size() / 2) {
      std::vector<Entry> grown(slots_.size() * 2);
      for (const auto &e : slots_)
        if (e.node) grown[slotFor(grown, e.node)] = e;
      slots_.swap(grown);
      i = slotFor(slots_, n);
    }
    auto &e = slots_[i];
    if (e.flags == DirtyNone) changed_.push_back(n);
    e.node = n;
    e.flags |= flags;
  }

  unsigned flags(const X3DNode *n) const {
    return slots_.empty() ? DirtyNone : slots_[slotFor(slots_, n)].flags;
  }

  const std::vector<const X3DNode *> &changedNodes() const { return changed_; }

  void removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
    if (slots_.empty()) return;
    for (const auto *node : nodes) {
      if (!node) continue;
      auto i = slotFor(slots_, node);
      if (!slots_[i].node) continue;
      slots_[i] = {};
      // Reinsert the rest of this probe cluster so every lookup can still
      // stop at the first empty slot.
      const auto mask = slots_.size() - 1;
      for (i = (i + 1) & mask; slots_[i].node; i = (i + 1) & mask) {
        const auto entry = slots_[i];
        slots_[i] = {};
        slots_[slotFor(slots_, entry.node)] = entry;
      }
    }
    std::erase_if(changed_, [&](const X3DNode *node) { return nodes.contains(node); });
  }

  void clear() {
    if (changed_.empty()) return;
    // Avoid clearing a formerly large table on every subsequent sparse tick.
    if (changed_.size() < slots_.size() / 8) slots_.clear();
    else std::fill(slots_.begin(), slots_.end(), Entry{});
    changed_.clear();
  }

private:
  struct Entry {
    const X3DNode *node = nullptr;
    unsigned flags = DirtyNone;
  };

  // The keys are aligned pointers. Mix their upper bits into the low bits
  // before probing the power-of-two table, which is at most half full.
  static std::size_t slotFor(const std::vector<Entry> &slots, const X3DNode *node) {
    auto hash = std::hash<const X3DNode *>{}(node);
    hash = (hash ^ (hash >> 16)) * 0x9e3779b9u;
    const auto mask = slots.size() - 1;
    auto i = (hash ^ (hash >> 16)) & mask;
    while (slots[i].node && slots[i].node != node) i = (i + 1) & mask;
    return i;
  }

  std::vector<Entry> slots_;
  std::vector<const X3DNode *> changed_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DIRTY_TRACKER_HPP
