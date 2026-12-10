// NodeIdentity.hpp — stable, generation-checked identities for live nodes.
// An identity is a slot index plus the slot's generation. Detaching a node
// (X3DExecutionContext::detachNodes) frees its slot and bumps the generation,
// so an identity issued before the detach never resolves to whatever node
// later reuses the slot or the address.
#ifndef X3D_RUNTIME_NODE_IDENTITY_HPP
#define X3D_RUNTIME_NODE_IDENTITY_HPP

#include "x3d/nodes/X3DNode.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>
#include <vector>

namespace x3d::runtime {

/// A live node's identity: a slot and that slot's generation when issued.
struct NodeId {
  std::uint32_t slot = 0;
  std::uint32_t generation = 0; ///< 0 never names a node.

  explicit operator bool() const { return generation != 0; }
  bool operator==(const NodeId &) const = default;
};

/**
 * @brief Slot table from nodes to NodeIds.
 * @details Identities are issued lazily on the first idOf() call and live
 *          until the node is released. Generations start at 1 and only grow,
 *          per slot, so a released identity stays dead. An identity issued
 *          from a shared_ptr also dies when the node is destroyed; one issued
 *          from a raw pointer relies on release(). Not thread-safe: the
 *          owning context's thread uses it.
 */
class NodeIdentity {
public:
  /// The node's identity, issuing one if it has none. Null gives {}. The
  /// caller must release() the node before it is destroyed.
  NodeId idOf(const x3d::nodes::X3DNode *node) { return issue(node, {}); }
  /// As above, tracking the node's lifetime: the identity stops resolving
  /// when the node is destroyed even if it was never released.
  NodeId idOf(const std::shared_ptr<x3d::nodes::X3DNode> &node) {
    return issue(node.get(), node);
  }

  /// The identity the node already has, without issuing one ({} if none).
  NodeId find(const x3d::nodes::X3DNode *node) const {
    auto it = node ? slotOf_.find(node) : slotOf_.end();
    if (it == slotOf_.end() || expired(slots_[it->second])) return {};
    return {it->second, slots_[it->second].generation};
  }

  /// The live node an identity names, or null when it was released or destroyed.
  x3d::nodes::X3DNode *resolve(NodeId id) const {
    if (!id || id.slot >= slots_.size()) return nullptr;
    const auto &s = slots_[id.slot];
    return s.generation == id.generation && !expired(s) ? s.node : nullptr;
  }

  /// The owning pointer of an identity issued from a shared_ptr, or null
  /// (released, destroyed, or issued from a raw pointer).
  std::shared_ptr<x3d::nodes::X3DNode> lock(NodeId id) const {
    if (!id || id.slot >= slots_.size()) return nullptr;
    const auto &s = slots_[id.slot];
    return s.generation == id.generation && s.tracked ? s.owner.lock() : nullptr;
  }

  /// Forget the node: its identity stops resolving and the slot is reused
  /// with a new generation.
  void release(const x3d::nodes::X3DNode *node) {
    auto it = slotOf_.find(node);
    if (it == slotOf_.end()) return;
    auto &s = slots_[it->second];
    s.node = nullptr;
    s.owner.reset();
    s.tracked = false;
    if (++s.generation == 0) s.generation = 1;
    free_.push_back(it->second);
    slotOf_.erase(it);
  }

  /// Resolve the same logical instance to its newly materialized node.
  void replace(const x3d::nodes::X3DNode *placeholder,
               const std::shared_ptr<x3d::nodes::X3DNode> &node) {
    if (!node || slotOf_.contains(node.get())) return;
    auto mapping = slotOf_.extract(placeholder);
    if (mapping.empty()) return;
    auto &slot = slots_[mapping.mapped()];
    slot.node = node.get();
    slot.owner = node;
    slot.tracked = true;
    mapping.key() = node.get();
    slotOf_.insert(std::move(mapping));
  }

  std::size_t size() const { return slotOf_.size(); }

private:
  struct Slot {
    x3d::nodes::X3DNode *node;
    std::uint32_t generation;
    std::weak_ptr<x3d::nodes::X3DNode> owner;
    bool tracked = false;
  };
  static bool expired(const Slot &s) { return s.tracked && s.owner.expired(); }

  NodeId issue(const x3d::nodes::X3DNode *node, const std::shared_ptr<x3d::nodes::X3DNode> &owner) {
    if (!node) return {};
    if (auto it = slotOf_.find(node); it != slotOf_.end()) {
      auto &s = slots_[it->second];
      // A destroyed node's address may come back as a new node.
      if (expired(s)) {
        release(node);
      } else {
        if (owner && !s.tracked) { s.owner = owner; s.tracked = true; }
        return {it->second, s.generation};
      }
    }
    std::uint32_t slot;
    if (!free_.empty()) {
      slot = free_.back();
      free_.pop_back();
    } else {
      slot = static_cast<std::uint32_t>(slots_.size());
      slots_.push_back({nullptr, 1, {}, false});
    }
    auto &s = slots_[slot];
    s.node = const_cast<x3d::nodes::X3DNode *>(node); // release() already moved the generation on
    if (owner) { s.owner = owner; s.tracked = true; }
    slotOf_.emplace(node, slot);
    return {slot, s.generation};
  }

  std::vector<Slot> slots_;
  std::vector<std::uint32_t> free_;
  std::unordered_map<const x3d::nodes::X3DNode *, std::uint32_t> slotOf_;
};

} // namespace x3d::runtime

template <> struct std::hash<x3d::runtime::NodeId> {
  std::size_t operator()(const x3d::runtime::NodeId &id) const noexcept {
    return std::hash<std::uint64_t>{}(std::uint64_t(id.generation) << 32 | id.slot);
  }
};

#endif // X3D_RUNTIME_NODE_IDENTITY_HPP
