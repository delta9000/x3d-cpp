// Per-node state in first-attachment order. Hashing is only for lookup, so
// rehashing and erasing a neighbour never change the order of live entries.
#ifndef X3D_RUNTIME_ORDERED_NODE_MAP_HPP
#define X3D_RUNTIME_ORDERED_NODE_MAP_HPP

#include <cstddef>
#include <list>
#include <tuple>
#include <unordered_map>
#include <utility>

namespace x3d::runtime {

template<class Node, class State>
class OrderedNodeMap {
  using Entries = std::list<std::pair<Node *const, State>>;
  using Iterator = typename Entries::iterator;

public:
  OrderedNodeMap() = default;
  OrderedNodeMap(const OrderedNodeMap &) = delete;
  OrderedNodeMap &operator=(const OrderedNodeMap &) = delete;

  auto begin() { return entries_.begin(); }
  auto end() { return entries_.end(); }
  auto begin() const { return entries_.begin(); }
  auto end() const { return entries_.end(); }
  void reserve(std::size_t count) { index_.reserve(count); }
  bool empty() const { return entries_.empty(); }
  std::size_t size() const { return entries_.size(); }
  bool contains(Node *node) const { return index_.contains(node); }

  Iterator find(Node *node) {
    auto it = index_.find(node);
    return it == index_.end() ? end() : it->second;
  }
  typename Entries::const_iterator find(Node *node) const {
    auto it = index_.find(node);
    return it == index_.end() ? end() : typename Entries::const_iterator(it->second);
  }

  template<class... Args>
  std::pair<Iterator, bool> try_emplace(Node *node, Args &&...args) {
    auto [it, inserted] = index_.try_emplace(node);
    if (inserted) {
      try {
        it->second = entries_.emplace(end(), std::piecewise_construct,
                                      std::forward_as_tuple(node),
                                      std::forward_as_tuple(std::forward<Args>(args)...));
      } catch (...) {
        index_.erase(it);
        throw;
      }
    }
    return {it->second, inserted};
  }

  State &operator[](Node *node) { return try_emplace(node).first->second; }

  bool erase(Node *node) {
    auto it = index_.find(node);
    if (it == index_.end()) return false;
    entries_.erase(it->second);
    index_.erase(it);
    return true;
  }

private:
  Entries entries_;
  std::unordered_map<Node *, Iterator> index_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_ORDERED_NODE_MAP_HPP
