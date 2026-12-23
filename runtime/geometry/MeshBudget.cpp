#include "MeshBudget.hpp"

namespace x3d::runtime::extract {

bool MeshBudget::refuses(const X3DNode *geom, const MeshBuildOptions &options) {
  if (closed_ || !geom) return closed_;
  const std::size_t estimate = mesh_detail::estimatedPositions(*geom);
  if (estimate > options.maxMeshVertices) return false;
  closed_ = used_ > options.maxSceneVertices || estimate > options.maxSceneVertices - used_;
  return closed_;
}

bool MeshBudget::charge(std::size_t positions, std::size_t limit, Charge &charge) {
  if (positions == 0) return true;
  if (used_ > limit || positions > limit - used_) {
    closed_ = true;
    return false;
  }
  used_ += positions;
  charge = Charge(this, [positions](MeshBudget *budget) { budget->used_ -= positions; });
  return true;
}

MeshData droppedMesh() {
  MeshData mesh;
  mesh.droppedForSize = true;
  return mesh;
}

} // namespace x3d::runtime::extract
