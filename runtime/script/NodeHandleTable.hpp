// NodeHandleTable.hpp
// Per-script table mapping the opaque SFNode handles a JS engine sees to the
// nodes they name.
//
// A script never holds a C++ pointer. pushNode interns the node here and gives
// the engine a small integer id, stored where script code cannot forge or
// rewrite it (a QuickJS class opaque / a Duktape hidden symbol). extractNode
// resolves the id back through the table:
//
//   - an unknown id (forged, or from another script) resolves to null, so
//     hostile content can never aim the runtime at an arbitrary address;
//   - the table holds a weak_ptr, so a node the scene has since dropped
//     resolves to null instead of dangling;
//   - a live node resolves to its real owning shared_ptr. An SFNode a script
//     writes into a field (e.g. `children`) therefore shares ownership exactly
//     like a DEF/USE reference — the ECMAScript binding's SFNode is a node
//     reference (ISO/IEC 19777-1), not a borrowed pointer.
#ifndef X3D_RUNTIME_NODE_HANDLE_TABLE_HPP
#define X3D_RUNTIME_NODE_HANDLE_TABLE_HPP

#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>

namespace x3d::runtime {

class NodeHandleTable {
public:
  using Id = std::uint32_t;
  static constexpr Id kNull = 0;

  /// Intern `node`, returning its id (kNull for a null node). The same live
  /// node keeps the same id for the life of the table.
  Id intern(const std::shared_ptr<x3d::nodes::X3DNode> &node) {
    if (!node) return kNull;
    auto it = ids_.find(node.get());
    if (it != ids_.end()) {
      // Same live object: reuse. A dead slot at a recycled address is stale;
      // mint a fresh id so the old handle can never alias the new node.
      if (alive(it->second)) return it->second;
      slots_.erase(it->second);
      ids_.erase(it);
    }
    if (slots_.size() >= sweepAt_) sweep();
    const Id id = ++last_;
    slots_.emplace(id, node);
    ids_.emplace(node.get(), id);
    return id;
  }

  /// The owning reference for `id`, or null if the id is unknown or the node
  /// has been destroyed.
  std::shared_ptr<x3d::nodes::X3DNode> resolve(Id id) const {
    const auto slot = slots_.find(id);
    return slot == slots_.end() ? nullptr : slot->second.lock();
  }

  /// The owning reference of a node with an id, by address. Null if it has no
  /// id, or if the node that had this address has been destroyed.
  std::shared_ptr<x3d::nodes::X3DNode> find(const x3d::nodes::X3DNode *node) const {
    const auto id = ids_.find(node);
    return id == ids_.end() ? nullptr : resolve(id->second);
  }

  bool alive(Id id) const {
    const auto slot = slots_.find(id);
    return slot != slots_.end() && !slot->second.expired();
  }

  /// Ids held, those of nodes destroyed since the last sweep included.
  std::size_t size() const { return slots_.size(); }

private:
  static constexpr std::size_t kMinSweep = 64;

  // A weak_ptr keeps its node's allocation, so the ids of destroyed nodes go
  // once the table has doubled. An id is never issued twice.
  void sweep() {
    std::erase_if(ids_, [&](const auto &entry) { return !alive(entry.second); });
    std::erase_if(slots_, [](const auto &slot) { return slot.second.expired(); });
    sweepAt_ = std::max(kMinSweep, 2 * slots_.size());
  }

  std::unordered_map<Id, std::weak_ptr<x3d::nodes::X3DNode>> slots_;
  std::unordered_map<const x3d::nodes::X3DNode *, Id> ids_;
  Id last_ = kNull;
  std::size_t sweepAt_ = kMinSweep;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NODE_HANDLE_TABLE_HPP
