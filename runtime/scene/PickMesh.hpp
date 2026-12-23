// PickMesh.hpp — a tessellated geometry node as picking and avatar collision
// search it. namespace x3d::runtime.
#ifndef X3D_RUNTIME_PICK_MESH_HPP
#define X3D_RUNTIME_PICK_MESH_HPP

#include "Aabb.hpp"
#include "CoreTypes.hpp"
#include "Ray.hpp"
#include "RenderItemMesh.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace x3d::runtime {

// Narrow-phase result: entry parameter t plus the local-frame surface normal
// and the surface texture coordinate at the hit. The caller transforms the
// normal to world (inverse-transpose of the node's world matrix); texCoord is a
// surface attribute and is not spatially transformed.
struct NarrowHit {
  float t = 0.0f;
  SFVec3f normal{0,0,0}; // local frame
  SFVec2f texCoord{0,0};
  std::uint32_t triangleIndex = UINT32_MAX;
  SFVec3f barycentric{0,0,0};
};

/// Can the ray meet something in `box` at a parameter up to `limit`? Never
/// rejects a box around a triangle that rayTriangle() hits there.
bool mayHitBox(const Ray &ray, const Aabb &box, double limit);

/// Fill in the normal and texture coordinates of a hit on triangle a, b, c whose
/// mesh has no TextureCoordinate: the default projection over `bounds`, the box
/// of every corner in the mesh.
NarrowHit onUnmappedTriangle(NarrowHit hit, const Aabb &bounds, const SFVec3f &a,
                             const SFVec3f &b, const SFVec3f &c);

/// The nearest triangle of a mesh, by testing every one.
std::optional<NarrowHit> closestTriangle(const extract::MeshData &mesh, const Ray &local);

/**
 * @brief The positions, indices and texture coordinates of a mesh, with boxes
 *        around runs of consecutive triangles.
 * @details Tessellators emit neighbouring triangles together, so the runs are
 *          compact and the boxes take one pass to build. Triangles in random
 *          order make every box large, and a query then tests them all.
 */
class PickMesh {
public:
  explicit PickMesh(extract::MeshData mesh);
  /// Triangles that share points and have no TextureCoordinate. A hit gets the
  /// default texture coordinates of its own triangle, so none are stored.
  PickMesh(std::vector<SFVec3f> points, std::vector<std::uint32_t> indices);

  const extract::MeshData &data() const { return mesh_; }

  /// What closestTriangle() finds.
  std::optional<NarrowHit> closest(const Ray &local) const;

  /// The first index of each run of triangles whose box touches `region`, and
  /// the index after the run, in index order.
  template <class Visit>
  void visitTouching(const Aabb &region, Visit &&visit) const {
    descend([&](const Aabb &box) {
      return region.min.x <= box.max.x && region.max.x >= box.min.x &&
             region.min.y <= box.max.y && region.max.y >= box.min.y &&
             region.min.z <= box.max.z && region.max.z >= box.min.z;
    }, visit);
  }

private:
  void buildBoxes();

  static constexpr std::size_t kRun = 8 * 3; // indices under one box of the lowest level
  static constexpr std::size_t kFan = 4;     // boxes under one box of the next level

  // Visit the runs under boxes that `enter` accepts, in index order.
  template <class Enter, class Visit>
  void descend(const Enter &enter, Visit &visit) const {
    if (!levels_.empty())
      for (std::size_t i = 0; i < levels_.back().size(); ++i) descend(levels_.size() - 1, i, enter, visit);
  }
  template <class Enter, class Visit>
  void descend(std::size_t level, std::size_t i, const Enter &enter, Visit &visit) const {
    if (levels_[level][i].empty || !enter(levels_[level][i])) return;
    const std::size_t width = level ? kFan : kRun;
    const std::size_t end = level ? levels_[level - 1].size() : triangleIndices_;
    const std::size_t first = i * width, last = end - first < width ? end : first + width;
    if (!level) return visit(first, last);
    for (std::size_t child = first; child < last; ++child) descend(level - 1, child, enter, visit);
  }

  extract::MeshData mesh_;
  bool unmapped_ = false;           // texture coordinates are made per hit
  std::size_t triangleIndices_ = 0; // whole triangles only
  std::vector<std::vector<Aabb>> levels_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PICK_MESH_HPP
