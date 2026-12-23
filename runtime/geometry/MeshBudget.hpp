// MeshBudget.hpp — the positions a cache of tessellated geometry holds, counted
// against MeshBuildOptions::maxSceneVertices. One small geometry node can ask
// for millions of positions, so a per-geometry cap alone does not bound a scene.
// namespace x3d::runtime::extract.
#ifndef X3D_RUNTIME_EXTRACT_MESH_BUDGET_HPP
#define X3D_RUNTIME_EXTRACT_MESH_BUDGET_HPP

#include "MeshBuilder.hpp"

#include <cstddef>
#include <memory>

namespace x3d::runtime::extract {

/// The first geometry that does not fit closes the budget: everything built
/// after it is refused unread until startPass(), so a scene far over the limit
/// costs no more time than one at the limit. The budget outlives its charges.
class MeshBudget {
public:
  /// Gives its positions back when the last copy goes. Null: nothing charged.
  using Charge = std::shared_ptr<const void>;

  void startPass() { closed_ = false; }
  std::size_t used() const { return used_; }

  /// Whether to skip building `geom`: the budget is closed, or a size known
  /// before tessellation does not fit. A geometry over `maxMeshVertices` is
  /// left to buildMesh(), which drops it alone.
  bool refuses(const X3DNode *geom, const MeshBuildOptions &options);

  /// Charge a built mesh of `positions`. False when it does not fit: drop it.
  bool charge(std::size_t positions, std::size_t limit, Charge &charge);

private:
  std::size_t used_ = 0;
  bool closed_ = false;
};

/// The empty mesh that stands for a geometry left out for its size.
MeshData droppedMesh();

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_MESH_BUDGET_HPP
