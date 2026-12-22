// Local boxes of immutable shared meshes.
#ifndef X3D_RUNTIME_EXTRACT_MESH_BOXES_HPP
#define X3D_RUNTIME_EXTRACT_MESH_BOXES_HPP

#include "Aabb.hpp"
#include "RenderPlacement.hpp"

#include <cstddef>
#include <memory>
#include <unordered_map>

namespace x3d::runtime::extract {

class MeshBoxes {
public:
  /// The mesh's box, computed once. The reference is valid until the next call.
  const Aabb &of(const MeshRef &mesh);
  const Aabb &of(const PackedMeshRef &mesh);

private:
  // A weak owner tells a reused address from the mesh the box was computed for.
  struct Entry {
    std::weak_ptr<const void> owner;
    Aabb box;
  };
  template <class Mesh, class Compute>
  const Aabb &find(const std::shared_ptr<const Mesh> &mesh, Compute compute);

  std::unordered_map<const void *, Entry> entries_;
  std::size_t sweepAt_ = 256; // drop expired entries at this size
};

} // namespace x3d::runtime::extract

#endif
