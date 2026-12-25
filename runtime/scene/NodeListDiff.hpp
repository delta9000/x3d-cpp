// NodeListDiff.hpp — what one edit changed in a list of nodes, without building
// a table of the nodes that stayed.
#ifndef X3D_RUNTIME_NODE_LIST_DIFF_HPP
#define X3D_RUNTIME_NODE_LIST_DIFF_HPP

#include "CoreTypes.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

inline const X3DNode *rawNode(const X3DNode *node) { return node; }
inline const X3DNode *rawNode(const std::shared_ptr<X3DNode> &node) { return node.get(); }

template <class List> std::vector<const X3DNode *> rawNodes(const List &list) {
  std::vector<const X3DNode *> nodes;
  nodes.reserve(list.size());
  for (const auto &node : list) nodes.push_back(rawNode(node));
  return nodes;
}

/// Whether a node is in a list. The first few questions scan the list, and only
/// more of them pay for a table. Borrows the list.
template <class List> class NodeLookup {
public:
  explicit NodeLookup(const List &list) : list_(list) {}

  bool contains(const X3DNode *node) {
    constexpr std::size_t kScans = 8;
    if (scans_ < kScans) {
      ++scans_;
      return std::any_of(list_.begin(), list_.end(), [&](const auto &other) { return rawNode(other) == node; });
    }
    if (nodes_.empty())
      for (const auto &other : list_) nodes_.insert(rawNode(other));
    return nodes_.contains(node);
  }

private:
  const List &list_;
  std::size_t scans_ = 0;
  std::unordered_set<const X3DNode *> nodes_;
};

struct NodeListDiff {
  std::vector<const X3DNode *> left; ///< Only in the old list, each once, in its order.
  std::vector<std::size_t> joined;   ///< Where each node that is only in the new list first stands there.
  bool ordered = true;               ///< The first places of the others kept their order.
};

/// Compare two lists, of raw or shared pointers, that may repeat a node or hold
/// null. Nodes that keep their neighbours cost one comparison each.
template <class Before, class After>
NodeListDiff diffNodeLists(const Before &before, const After &after) {
  const auto same = [&](std::size_t i, std::size_t j) { return rawNode(before[i]) == rawNode(after[j]); };
  std::vector<std::size_t> out, in; // positions without a counterpart
  std::size_t i = 0, j = 0, lastBefore = before.size(), lastAfter = after.size();
  while (i < lastBefore && j < lastAfter) {
    if (same(i, j)) ++i, ++j;
    else if (j + 1 < lastAfter && same(i, j + 1)) in.push_back(j++);
    else if (i + 1 < lastBefore && same(i + 1, j)) out.push_back(i++);
    else break;
  }
  while (lastBefore > i && lastAfter > j && same(lastBefore - 1, lastAfter - 1)) --lastBefore, --lastAfter;
  for (; i < lastBefore; ++i) out.push_back(i);
  for (; j < lastAfter; ++j) in.push_back(j);

  NodeListDiff diff;
  if (out.empty() && in.empty()) return diff;
  // A node that moved, or that a list repeats, has a place in the other list too.
  bool elsewhere = false;
  std::unordered_set<const X3DNode *> changed;
  const auto collect = [&](const auto &places, const auto &list, const auto &other, auto &&add) {
    NodeLookup lookup(other);
    for (const std::size_t at : places) {
      const X3DNode *node = rawNode(list[at]);
      if (!node || changed.contains(node)) continue;
      if (lookup.contains(node)) {
        elsewhere = true;
      } else {
        changed.insert(node);
        add(node, at);
      }
    }
  };
  collect(out, before, after, [&](const X3DNode *node, std::size_t) { diff.left.push_back(node); });
  collect(in, after, before, [&](const X3DNode *, std::size_t at) { diff.joined.push_back(at); });
  if (elsewhere) {
    const auto stayed = [&](const auto &list) {
      auto seen = changed;
      std::vector<const X3DNode *> nodes;
      for (const auto &entry : list)
        if (const X3DNode *node = rawNode(entry); node && seen.insert(node).second) nodes.push_back(node);
      return nodes;
    };
    diff.ordered = stayed(before) == stayed(after);
  }
  return diff;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NODE_LIST_DIFF_HPP
