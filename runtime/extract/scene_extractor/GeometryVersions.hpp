// Content versions that keep GeomIds unique for an extractor's lifetime.
#ifndef X3D_RUNTIME_EXTRACT_GEOMETRY_VERSIONS_HPP
#define X3D_RUNTIME_EXTRACT_GEOMETRY_VERSIONS_HPP

#include "RenderItemRefs.hpp"

#include <cstdint>
#include <unordered_map>
#include <unordered_set>

namespace x3d::runtime::extract {

/// GeomId::contentVersion is an opaque content identity, not a count of field
/// writes. Same-node baked and deformed variants each get their own, so they
/// do not alias in a host cache keyed by GeomId.
class GeometryVersions {
public:
  /// The node's version. A new node starts at the floor.
  std::uint32_t current(const X3DNode *geom);
  /// Throws std::overflow_error at the type's limit.
  std::uint32_t advance(const X3DNode *geom);
  /// The version of one mesh built from `geom`. The caller keeps the mesh
  /// alive until dropMeshes(geom), since its address is the key.
  std::uint32_t of(const X3DNode *geom, const MeshData *mesh);
  /// Forget which meshes `geom` had. Their versions are not reused.
  void dropMeshes(const X3DNode *geom) { meshes_.erase(geom); }

  /// A full walk rebuilds every mesh: move each live geometry to a version no
  /// host has seen, and drop dead nodes and all meshes.
  void startSnapshot(const std::unordered_set<const X3DNode *> &live);
  /// Drop a node that left the scene. Its address can be reused, so new
  /// entries start above its last version.
  void forget(const X3DNode *geom);

private:
  std::unordered_map<const X3DNode *, std::uint32_t> versions_;
  std::uint32_t floor_ = 0;
  std::unordered_map<const X3DNode *,
                     std::unordered_map<const MeshData *, std::uint32_t>> meshes_;
};

} // namespace x3d::runtime::extract

#endif
