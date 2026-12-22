#ifndef X3D_RUNTIME_EXTRACT_CONSTRAINED_TRIANGULATION_HPP
#define X3D_RUNTIME_EXTRACT_CONSTRAINED_TRIANGULATION_HPP

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

namespace x3d::runtime::extract::triangulation {

struct Point {
  double x, y;
  bool operator==(const Point &) const = default;
};
using Loop = std::vector<Point>;

struct Triangulation {
  std::vector<Point> vertices;
  std::vector<std::uint32_t> indices; // counterclockwise triples
};

// Intersect a simple, implicitly closed boundary (either orientation) with a
// positive-winding region. Counterclockwise contours add to the winding and
// clockwise contours subtract. With includeBoundary=true the winding starts at
// one, so clockwise contours cut holes in the boundary, including at its edge.
// columns and rows subdivide the boundary AABB uniformly. Grid intersections
// in the kept region become mesh vertices, and contour edges may be split.
// The input is untrusted and the sweep is quadratic, so more than
// kMaxTriangulationEdges boundary and contour edges, a grid axis above
// kMaxTriangulationGrid, or more than kMaxTriangulationCrossings edge
// crossings yields an empty triangulation.
inline constexpr std::size_t kMaxTriangulationEdges = 1 << 13;
inline constexpr int kMaxTriangulationGrid = 1024;
inline constexpr std::size_t kMaxTriangulationCrossings = 1 << 16;
Triangulation triangulate(const Loop &boundary, std::span<const Loop> contours,
                          bool includeBoundary = true, int columns = 1,
                          int rows = 1);

} // namespace x3d::runtime::extract::triangulation

#endif
