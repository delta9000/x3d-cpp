// The node writers (VRML, XML, canonical XML, JSON) recurse into node fields.
// A node graph built through the API can contain a cycle, and USE only ends
// one at a DEF'd node already written. WriteNodeGuard is held while a node's
// body is written: re-entering an open node that has no USE to fall back on
// throws, and so does nesting past kMaxNestingDepth.
#ifndef X3D_CODEC_WRITE_NODE_GUARD_HPP
#define X3D_CODEC_WRITE_NODE_GUARD_HPP

#include "RecursionLimits.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>
#include <unordered_set>

namespace x3d::codec {

struct WriteNodeState {
  std::unordered_set<const x3d::nodes::X3DNode *> open;
  std::size_t depth = 0;
};

class WriteNodeGuard {
public:
  /// `written` is the writer's DEF/USE set: an open node in it is written as a
  /// USE by the caller, so only an open node not in it is a cycle.
  WriteNodeGuard(WriteNodeState &state, const x3d::nodes::X3DNode &node,
                 const std::unordered_set<const x3d::nodes::X3DNode *> &written)
      : state_(state), depth_(state.depth, "node writer") {
    if (state.open.count(&node) && !written.count(&node))
      throw std::runtime_error("cyclic node graph at " + node.nodeTypeName() +
                               ": the node contains itself and has no DEF to USE");
    node_ = state.open.insert(&node).second ? &node : nullptr;
  }
  ~WriteNodeGuard() {
    if (node_)
      state_.open.erase(node_);
  }
  WriteNodeGuard(const WriteNodeGuard &) = delete;
  WriteNodeGuard &operator=(const WriteNodeGuard &) = delete;

private:
  WriteNodeState &state_;
  NestingGuard depth_;
  const x3d::nodes::X3DNode *node_ = nullptr;
};

} // namespace x3d::codec

#endif // X3D_CODEC_WRITE_NODE_GUARD_HPP
