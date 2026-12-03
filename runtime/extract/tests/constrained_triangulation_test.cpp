#include "ConstrainedTriangulation.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <utility>

using namespace x3d::runtime::extract::triangulation;

namespace {

template <typename Inside>
void checkDomain(const Triangulation &mesh, double area, int euler,
                 Inside inside) {
  REQUIRE(mesh.indices.size() % 3 == 0);
  double actualArea = 0;
  std::map<std::pair<std::uint32_t, std::uint32_t>, int> edges;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
    const auto a = mesh.indices[i], b = mesh.indices[i + 1],
               c = mesh.indices[i + 2];
    REQUIRE(std::max({a, b, c}) < mesh.vertices.size());
    for (auto [from, to] : {std::pair{a, b}, std::pair{b, c}, std::pair{c, a}})
      ++edges[std::minmax(from, to)];
    const auto p = mesh.vertices[a], q = mesh.vertices[b], r = mesh.vertices[c];
    const double cross = (q.x - p.x) * (r.y - p.y) - (q.y - p.y) * (r.x - p.x);
    CHECK(cross > 0);
    actualArea += cross * 0.5;

    // Check the corners, edges, and interior of every triangle.
    for (int j = 0; j <= 4; ++j)
      for (int k = 0; k + j <= 4; ++k) {
        const double s = j / 4.0, t = k / 4.0;
        CHECK(inside(Point{p.x + s * (q.x - p.x) + t * (r.x - p.x),
                           p.y + s * (q.y - p.y) + t * (r.y - p.y)}));
      }
  }
  for (const auto &[edge, count] : edges)
    CHECK(count <= 2);
  CHECK(actualArea == doctest::Approx(area).epsilon(1e-12));
  CHECK(int(mesh.vertices.size()) - int(edges.size()) +
            int(mesh.indices.size() / 3) ==
        euler);
}

} // namespace

TEST_CASE("constrained_triangulation_concave_boundary_with_two_holes") {
  const Loop outer{{0, 0}, {6, 0}, {6, 2}, {4, 2}, {4, 5},
                   {0, 5}, {0, 2}, {0, 2}, {0, 0}};
  const Loop holes[] = {{{1, 1}, {1, 2}, {2, 2}, {2, 1}},
                        {{2.5, 3}, {2, 3.5}, {2.5, 4}, {3, 3.5}}};
  const auto mesh = triangulate(outer, holes, true, 6, 5);
  checkDomain(mesh, 22.5, -1, [](Point p) {
    return p.x >= 0 && p.x <= 6 && p.y >= 0 && p.y <= 5 &&
           (p.y <= 2 || p.x <= 4) &&
           !(1 < p.x && p.x < 2 && 1 < p.y && p.y < 2) &&
           std::abs(p.x - 2.5) + std::abs(p.y - 3.5) >= 0.5;
  });
  CHECK(std::ranges::find(mesh.vertices, Point{3, 2}) != mesh.vertices.end());
}

TEST_CASE("constrained_triangulation_hole_touching_the_boundary") {
  const Loop outer{{0, 0}, {4, 0}, {4, 4}, {0, 4}};
  SUBCASE("shared edge") {
    const Loop holes[] = {{{0, 1}, {0, 3}, {2, 3}, {2, 1}, {0, 1}}};
    checkDomain(triangulate(outer, holes, true, 3, 3), 12, 1, [](Point p) {
      constexpr double tolerance = 1e-12;
      return p.x >= -tolerance && p.x <= 4 + tolerance &&
             p.y >= -tolerance && p.y <= 4 + tolerance &&
             (p.y <= 1 + tolerance || p.y >= 3 - tolerance ||
              p.x >= 2 - tolerance);
    });
  }
  SUBCASE("shared vertex") {
    const Loop holes[] = {{{0, 2}, {1, 3}, {1, 1}}};
    checkDomain(triangulate(outer, holes, true, 4, 4), 15, 0, [](Point p) {
      return p.x >= 0 && p.x <= 4 && p.y >= 0 && p.y <= 4 &&
             (p.x >= 1 || std::abs(p.y - 2) >= p.x);
    });
  }
}

TEST_CASE("constrained_triangulation_clips_crossing_edges") {
  const Loop clip{{0, 0}, {0, 1}, {1, 1}, {1, 0}};
  const Loop contours[] = {
      {{-0.25, 0.5}, {0.5, -0.25}, {1.25, 0.5}, {0.5, 1.25}}};
  const auto mesh = triangulate(clip, contours, false, 3, 4);
  checkDomain(mesh, 0.875, 1, [](Point p) {
    return p.x >= -1e-12 && p.x <= 1 + 1e-12 && p.y >= -1e-12 &&
           p.y <= 1 + 1e-12 &&
           std::abs(p.x - 0.5) + std::abs(p.y - 0.5) <= 0.75 + 1e-12;
  });
}

TEST_CASE("constrained_triangulation_welds_a_steep_edge_to_a_grid_row") {
  const Loop outer{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  const Point a{0.14661624362817746, 0.54331235529346522};
  const Point b{0.14656660775395985, 0.59873037951451646};
  const Point c{0.3, 0.48};
  const Loop hole[] = {{a, b, c}};
  const auto side = [](Point start, Point end, Point p) {
    return (end.x - start.x) * (p.y - start.y) -
           (end.y - start.y) * (p.x - start.x);
  };
  checkDomain(triangulate(outer, hole, true, 19, 11), 1 + side(a, b, c) / 2, 0,
              [&](Point p) {
                return p.x >= -1e-12 && p.x <= 1 + 1e-12 && p.y >= -1e-12 &&
                       p.y <= 1 + 1e-12 &&
                       std::max({side(a, b, p), side(b, c, p),
                                 side(c, a, p)}) >= -1e-12;
              });
}

TEST_CASE("constrained_triangulation_preserves_a_narrow_retained_region") {
  const Loop boundary{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  const double h = std::ldexp(1.0, -50);
  const Loop contours[] = {{{0, 0}, {1, 0}, {1, h}}};
  const auto mesh = triangulate(boundary, contours, false);
  REQUIRE(mesh.indices.size() == 3);
  REQUIRE(mesh.vertices.size() == 3);
  const auto a = mesh.vertices.at(mesh.indices[0]);
  const auto b = mesh.vertices.at(mesh.indices[1]);
  const auto c = mesh.vertices.at(mesh.indices[2]);
  CHECK((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y) == h);
}

TEST_CASE("constrained_triangulation_rejects_an_unusable_boundary_or_grid") {
  const Loop square{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
  CHECK(triangulate({}, {}).indices.empty());
  CHECK(triangulate({{0, 0}, {0, 1}, {0, 2}}, {}).indices.empty());
  CHECK(triangulate(square, {}, true, 0, 1).indices.empty());
  CHECK(triangulate(square, {}, true, 1, -1).indices.empty());
}

TEST_CASE("constrained_triangulation_accepts_finite_endpoints_across_the_"
          "double_range") {
  const double x = std::numeric_limits<double>::max();
  const Loop boundary{{-x, 0}, {x, 0}, {x, 1}, {-x, 1}};
  const auto mesh = triangulate(boundary, {}, true, 2, 1);
  REQUIRE(mesh.indices.size() == 12);
  CHECK(std::ranges::find(mesh.vertices, Point{0, 0}) != mesh.vertices.end());
  CHECK(std::ranges::find(mesh.vertices, Point{0, 1}) != mesh.vertices.end());
}
