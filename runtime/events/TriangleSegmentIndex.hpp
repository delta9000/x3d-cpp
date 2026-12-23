// The triangles of a mesh, indexed for short segment queries.
#ifndef X3D_RUNTIME_TRIANGLE_SEGMENT_INDEX_HPP
#define X3D_RUNTIME_TRIANGLE_SEGMENT_INDEX_HPP

#include "RenderItemMesh.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace x3d::runtime {

/**
 * @brief A bounding-volume tree over a triangle mesh that finds the first
 *        triangle a segment crosses.
 * @details A query visits only triangles whose bounds meet the segment's, so
 *          its cost follows the segment's length and not the mesh's size.
 *          Triangles with non-finite corners are never hit.
 */
class TriangleSegmentIndex {
public:
  struct Hit {
    float t;        ///< Fraction of the segment, in (the query's `after`, 1].
    SFVec3f normal; ///< Unit normal by the triangle's winding.
  };

  explicit TriangleSegmentIndex(const extract::MeshData &mesh);

  /** @brief Whether the box from `min` to `max` meets the box of the whole mesh. */
  bool reaches(const SFVec3f &min, const SFVec3f &max) const {
    if (nodes_.empty()) return false;
    const Box &all = nodes_[0].box;
    return min.x <= all.max.x && max.x >= all.min.x && min.y <= all.max.y && max.y >= all.min.y &&
           min.z <= all.max.z && max.z >= all.min.z;
  }

  /**
   * @brief The nearest hit past the fraction `after` of the segment; the
   *        earlier triangle wins a tie. The default ignores the surface a
   *        segment starts on.
   */
  std::optional<Hit> firstHit(const SFVec3f &p0, const SFVec3f &p1, float after = 1e-5f) const;

private:
  struct Triangle {
    SFVec3f origin, edge1, edge2;
    std::uint32_t order; // position in the mesh
  };
  struct Box {
    SFVec3f min, max;
  };
  // Children follow in preorder: the left at this index + 1, the right at
  // `next`. A leaf (count > 0) holds triangles_[next, next + count).
  struct Node {
    Box box;
    std::uint32_t next = 0;
    std::uint32_t count = 0;
  };

  void build(std::vector<Box> &boxes, std::vector<std::uint32_t> &ids, std::size_t first,
             std::size_t last, const std::vector<Triangle> &source);

  std::vector<Triangle> triangles_;
  std::vector<Node> nodes_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TRIANGLE_SEGMENT_INDEX_HPP
