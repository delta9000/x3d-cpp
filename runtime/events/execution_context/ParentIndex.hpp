// Which scene nodes name each node, possibly repeated. Built by the first edit
// that drops a node, kept by child edits, and discarded by any other change.
#ifndef X3D_RUNTIME_PARENT_INDEX_HPP
#define X3D_RUNTIME_PARENT_INDEX_HPP

#include "CoreTypes.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

class ParentIndex {
public:
  using NodeSet = std::unordered_set<const X3DNode *>;

  bool valid() const { return valid_; }
  void discard() {
    if (std::exchange(valid_, false)) parents_.clear();
  }

  /// `eachChild(node, visit)` calls visit(child) for every node that `node` names.
  template <class EachChild> void build(const NodeSet &nodes, EachChild &&eachChild) {
    parents_.reserve(nodes.size());
    for (const auto *node : nodes)
      eachChild(*node, [&](const auto &child) { add(child.get(), node); });
    valid_ = true;
  }
  /// Drop these nodes, as children and as the parents of what they name.
  template <class EachChild> void forget(const NodeSet &removed, EachChild &&eachChild) {
    NodeSet kept;
    for (const auto *node : removed) {
      parents_.erase(node);
      eachChild(*node, [&](const auto &child) {
        if (!removed.contains(child.get())) kept.insert(child.get());
      });
    }
    for (const auto *child : kept)
      if (const auto known = parents_.find(child); known != parents_.end())
        std::erase_if(known->second, [&](const auto *parent) { return removed.contains(parent); });
  }

  void add(const X3DNode *child, const X3DNode *parent) {
    auto &parents = parents_[child];
    if (parents.empty() || parents.back() != parent) parents.push_back(parent);
  }
  void remove(const X3DNode *child, const X3DNode *parent) {
    if (const auto known = parents_.find(child); known != parents_.end()) std::erase(known->second, parent);
  }

  bool contains(const X3DNode *child) const { return parents_.contains(child); }
  template <class Visit> void eachParent(const X3DNode *child, Visit &&visit) const {
    if (const auto known = parents_.find(child); known != parents_.end())
      for (const auto *parent : known->second) visit(parent);
  }
  bool namedOutside(const X3DNode *child, const NodeSet &nodes) const {
    const auto known = parents_.find(child);
    return known != parents_.end() &&
           std::any_of(known->second.begin(), known->second.end(),
                       [&](const auto *parent) { return !nodes.contains(parent); });
  }

private:
  std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> parents_;
  bool valid_ = false;
};

} // namespace x3d::runtime

#endif
