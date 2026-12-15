#include "DirtyTracker.hpp"

#include <algorithm>
#include <functional>

namespace x3d::runtime {

void DirtyTracker::markDirty(const X3DNode *n, unsigned flags) {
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
  if (slots_.empty()) slots_.assign(16, vacant);
  auto i = slotFor(n);
  if (slots_[i] < next) {
    entries_[slots_[i]].flags |= flags;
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

unsigned DirtyTracker::flags(const X3DNode *n) const {
  if (changed_.empty()) return DirtyNone;
  const auto i = slots_[slotFor(n)];
  return i < changed_.size() ? entries_[i].flags : DirtyNone;
}

void DirtyTracker::removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
  if (entries_.empty() || nodes.empty()) return;
  entries_.resize(changed_.size());
  std::erase_if(entries_, [&](const Entry &entry) { return nodes.contains(entry.node); });
  std::erase_if(changed_, [&](const X3DNode *node) { return nodes.contains(node); });
  reindex();
}

void DirtyTracker::clear() {
  if (changed_.empty()) return;
  // Avoid keeping a formerly large index active on subsequent sparse ticks.
  if (changed_.size() < slots_.size() / 8) {
    slots_.clear();
    entries_.clear();
  }
  changed_.clear();
}

void DirtyTracker::reindex() {
  std::fill(slots_.begin(), slots_.end(), vacant);
  for (std::size_t i = 0; i < entries_.size(); ++i)
    slots_[slotFor(entries_[i].node)] = i;
}

// The keys are aligned pointers. Mix their upper bits into the low bits
// before probing the power-of-two table, which is at most half full.
std::size_t DirtyTracker::slotFor(const X3DNode *node) const {
  auto hash = std::hash<const X3DNode *>{}(node);
  hash = (hash ^ (hash >> 16)) * 0x9e3779b9u;
  const auto mask = slots_.size() - 1;
  auto i = (hash ^ (hash >> 16)) & mask;
  while (slots_[i] != vacant && entries_[slots_[i]].node != node) i = (i + 1) & mask;
  return i;
}

} // namespace x3d::runtime
