#include "extract/scene_extractor/MeshBoxes.hpp"
#include "PackedMeshView.hpp"
#include "Visibility.hpp"

#include <algorithm>

namespace x3d::runtime::extract {

template <class Mesh, class Compute>
const Aabb &MeshBoxes::find(const std::shared_ptr<const Mesh> &mesh, Compute compute) {
  if (entries_.size() >= sweepAt_) {
    std::erase_if(entries_, [](const auto &entry) { return entry.second.owner.expired(); });
    sweepAt_ = std::max<std::size_t>(256, 2 * entries_.size());
  }
  auto [entry, inserted] = entries_.try_emplace(mesh.get());
  auto &[owner, box] = entry->second;
  if (inserted || owner.expired()) {
    box = compute(*mesh);
    owner = mesh;
  }
  return box;
}

const Aabb &MeshBoxes::of(const MeshRef &mesh) {
  return find(mesh, [](const MeshData &data) { return MeshBounds::compute(data); });
}

const Aabb &MeshBoxes::of(const PackedMeshRef &mesh) {
  return find(mesh, [](const PackedMesh &data) { return PackedMeshView(data).computeBounds(); });
}

} // namespace x3d::runtime::extract
