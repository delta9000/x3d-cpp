// The nodes on a path to a viewpoint. A browser lists the viewpoints several
// times a second, and in a large world nearly every branch holds none.
#ifndef X3D_RUNTIME_VIEWPOINT_PATHS_HPP
#define X3D_RUNTIME_VIEWPOINT_PATHS_HPP

#include "CoreTypes.hpp"
#include "X3DScene.hpp"

#include <cstdint>
#include <memory>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

class ViewpointPaths {
public:
  using NodeSet = std::unordered_set<const X3DNode *>;

  /// Null when a walk has to visit every node: the graph holds a cycle, or
  /// nests deeper than a walk goes.
  const NodeSet *nodes(std::uint64_t topology, const std::vector<std::weak_ptr<X3DNode>> &roots,
                       const ProtoPeersByPrimary &peers, const Scene::InlineScenes &inlines);
  void invalidate() { valid_ = false; }

private:
  bool valid_ = false;
  bool whole_ = false;
  std::uint64_t topology_ = 0;
  NodeSet nodes_;
};

} // namespace x3d::runtime

#endif
