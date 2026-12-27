// mesh_builder_nurbs_swept_test.cpp — NurbsSweptSurface / NurbsSwungSurface.
#include "GeoFrame.hpp"
#include "MeshBuilder.hpp"
#include "GeometryBounds.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;

// A degree-1 (order 2) closed polyline through `n` points on a radius-r circle,
// with tessellation=n so the tessellator samples exactly on the vertices.
static std::shared_ptr<X3DNode> circleCurve2D(float r, int n) {
  const double twoPi = 6.283185307179586;
  std::vector<SFVec2d> pts;
  for (int k = 0; k <= n; ++k) {
    const double a = twoPi * k / n;
    pts.push_back(SFVec2d{r * std::cos(a), r * std::sin(a)});
  }
  auto c = createX3DNode("NurbsCurve2D");
  setF(c, "controlPoint", std::any(pts));
  setF(c, "order", std::any(SFInt32{2}));
  setF(c, "tessellation", std::any(SFInt32{n}));
  return c;
}

TEST_CASE("nurbs_swept_circle_along_line_is_cylinder") {
  // Cross-section: a radius-2 circle; trajectory: a straight segment along +Z.
  auto cross = circleCurve2D(2.0f, 16);
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{0, 0, 0}, {0, 0, 2.5f}, {0, 0, 5}}));
  auto traj = createX3DNode("NurbsCurve");
  setF(traj, "controlPoint", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(traj, "order", std::any(SFInt32{3}));
  setF(traj, "tessellation", std::any(SFInt32{4}));
  auto swept = createX3DNode("NurbsSweptSurface");
  setF(swept, "crossSectionCurve", std::any(std::shared_ptr<X3DNode>(cross)));
  setF(swept, "trajectoryCurve", std::any(std::shared_ptr<X3DNode>(traj)));

  bool rec = false;
  auto mesh = buildLocalMesh(swept.get(), geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK(rec);
  CHECK(mesh.topology == Topology::Triangles);
  CHECK(mesh.hasNormals);
  CHECK(mesh.solid == true);
  CHECK(!mesh.positions.empty());
  const Aabb bounds = localGeometryBounds(swept.get(), geo::builtinProjection());
  REQUIRE_FALSE(bounds.empty);
  for (const auto& p : mesh.positions) {
    CHECK(p.x >= bounds.min.x - 1e-4f);
    CHECK(p.x <= bounds.max.x + 1e-4f);
    CHECK(p.z <= bounds.max.z + 1e-4f);
  }
  for (const auto& p : mesh.positions) {
    CHECK(std::fabs(std::sqrt(p.x * p.x + p.y * p.y) - 2.0f) < 1e-3f); // radius 2
    CHECK(p.z >= -1e-4f);
    CHECK(p.z <= 5.0f + 1e-4f);
  }
}

TEST_CASE("nurbs_swept_frame_stays_continuous_through_a_bend") {
  // §27.4.10 / §13.3.5: a 0.2-radius section swept along a polyline that turns
  // from +Y to +X. Every section lies in the Extrusion SCP, so each section
  // vertex stays within the section radius of its trajectory point and moves
  // by about one trajectory step between neighbouring sections: the frame does
  // not jump where the tangent leaves the vertical.
  auto cross = circleCurve2D(0.2f, 8);
  std::vector<SFVec3f> path;
  for (int k = 0; k <= 16; ++k) {
    const double a = 1.5707963267948966 * k / 16;
    path.push_back(SFVec3f{float(-2.0 * std::cos(a)) + 2.0f, float(2.0 * std::sin(a)), 0.0f});
  }
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(path));
  auto traj = createX3DNode("NurbsCurve");
  setF(traj, "controlPoint", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(traj, "order", std::any(SFInt32{2}));
  setF(traj, "tessellation", std::any(SFInt32{16}));
  auto swept = createX3DNode("NurbsSweptSurface");
  setF(swept, "crossSectionCurve", std::any(std::shared_ptr<X3DNode>(cross)));
  setF(swept, "trajectoryCurve", std::any(std::shared_ptr<X3DNode>(traj)));
  bool rec = false;
  auto mesh = buildLocalMesh(swept.get(), geo::builtinProjection(), MeshBuildOptions{}, &rec);
  REQUIRE(rec);
  REQUIRE(mesh.latticeIndex.size() == mesh.positions.size());
  const int csCount = 9;
  std::vector<SFVec3f> lattice((std::size_t)path.size() * csCount);
  std::vector<bool> seen(lattice.size(), false);
  for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
    const auto lid = (std::size_t)mesh.latticeIndex[i];
    REQUIRE(lid < lattice.size());
    lattice[lid] = mesh.positions[i];
    seen[lid] = true;
  }
  const double step = 2.0 * 1.5707963267948966 / 16; // chord of one trajectory step
  for (std::size_t s = 0; s < path.size(); ++s)
    for (int c = 0; c < csCount; ++c) {
      const std::size_t lid = s * csCount + c;
      REQUIRE(seen[lid]);
      const SFVec3f &p = lattice[lid];
      const double dx = p.x - path[s].x, dy = p.y - path[s].y, dz = p.z - path[s].z;
      CHECK(std::sqrt(dx * dx + dy * dy + dz * dz) == doctest::Approx(0.2).epsilon(1e-3));
      if (s > 0) {
        const SFVec3f &q = lattice[lid - csCount];
        const double mx = p.x - q.x, my = p.y - q.y, mz = p.z - q.z;
        CHECK(std::sqrt(mx * mx + my * my + mz * mz) < 1.2 * step);
      }
    }
}

TEST_CASE("nurbs_swung_line_profile_around_circle_revolves") {
  // Profile: a straight line radius 1 -> 2 over height 0 -> 3 (a frustum).
  auto profile = createX3DNode("NurbsCurve2D");
  setF(profile, "controlPoint", std::any(std::vector<SFVec2d>{{1, 0}, {2, 3}}));
  setF(profile, "order", std::any(SFInt32{2}));
  setF(profile, "tessellation", std::any(SFInt32{1}));
  // Trajectory: a unit circle supplying the radial direction.
  auto traj = circleCurve2D(1.0f, 16);
  auto swung = createX3DNode("NurbsSwungSurface");
  setF(swung, "profileCurve", std::any(std::shared_ptr<X3DNode>(profile)));
  setF(swung, "trajectoryCurve", std::any(std::shared_ptr<X3DNode>(traj)));

  bool rec = false;
  auto mesh = buildLocalMesh(swung.get(), geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK(rec);
  CHECK(mesh.topology == Topology::Triangles);
  CHECK(mesh.hasNormals);
  CHECK(!mesh.positions.empty());
  for (const auto& p : mesh.positions) {
    // Radius of the revolved frustum is linear in Y: r(y) = 1 + y/3.
    CHECK(std::fabs(std::hypot(p.x, p.z) - (1.0f + p.y / 3.0f)) < 1e-3f);
    CHECK(p.y >= -1e-4f);
    CHECK(p.y <= 3.0f + 1e-4f);
  }

  setF(swung, "ccw", std::any(false));
  const auto reversed = buildLocalMesh(swung.get(), geo::builtinProjection());
  REQUIRE(reversed.normals.size() == mesh.normals.size());
  CHECK_FALSE(reversed.ccw);
  for (std::size_t i = 0; i < mesh.normals.size(); ++i) {
    CHECK(reversed.normals[i].x == -mesh.normals[i].x);
    CHECK(reversed.normals[i].y == -mesh.normals[i].y);
    CHECK(reversed.normals[i].z == -mesh.normals[i].z);
  }
}

TEST_CASE("nurbs_swept_swung_recognized_oracle") {
  CHECK(recognizedGeometryType("NurbsSweptSurface"));
  CHECK(recognizedGeometryType("NurbsSwungSurface"));
  CHECK(recognizedGeometryType("NurbsCurve"));       // regression: still true.
  CHECK(recognizedGeometryType("NurbsPatchSurface")); // regression: still true.
}

TEST_CASE("nurbs_swept_swung_missing_curves_recognized_but_empty") {
  auto swept = createX3DNode("NurbsSweptSurface");
  bool rec = false;
  auto m1 = buildLocalMesh(swept.get(), geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK(rec);
  CHECK(m1.positions.empty());
  auto swung = createX3DNode("NurbsSwungSurface");
  auto m2 = buildLocalMesh(swung.get(), geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK(rec);
  CHECK(m2.positions.empty());
}

TEST_CASE("nurbs_swept_swung_bounds") {
  // Swept: cylinder radius 2 along +Z 0..5. The bound inflates the trajectory
  // hull by the cross-section radius on every axis (Extrusion's conservative
  // rule), so z over-bounds by +-2.
  auto cross = circleCurve2D(2.0f, 16);
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{0, 0, 0}, {0, 0, 2.5f}, {0, 0, 5}}));
  auto traj = createX3DNode("NurbsCurve");
  setF(traj, "controlPoint", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(traj, "order", std::any(SFInt32{3}));
  auto swept = createX3DNode("NurbsSweptSurface");
  setF(swept, "crossSectionCurve", std::any(std::shared_ptr<X3DNode>(cross)));
  setF(swept, "trajectoryCurve", std::any(std::shared_ptr<X3DNode>(traj)));
  const Aabb sb = localGeometryBounds(swept.get(), geo::builtinProjection());
  CHECK(!sb.empty);
  CHECK(std::fabs(sb.min.x + 2.0f) < 1e-4f);
  CHECK(std::fabs(sb.max.x - 2.0f) < 1e-4f);
  CHECK(std::fabs(sb.min.z + 2.0f) < 1e-4f);
  CHECK(std::fabs(sb.max.z - 7.0f) < 1e-4f);

  // Swung: the frustum r(y)=1+y/3, y 0..3 -> x/z in [-2,2], y in [0,3].
  auto profile = createX3DNode("NurbsCurve2D");
  setF(profile, "controlPoint", std::any(std::vector<SFVec2d>{{1, 0}, {2, 3}}));
  setF(profile, "order", std::any(SFInt32{2}));
  auto traj2 = circleCurve2D(1.0f, 16);
  auto swung = createX3DNode("NurbsSwungSurface");
  setF(swung, "profileCurve", std::any(std::shared_ptr<X3DNode>(profile)));
  setF(swung, "trajectoryCurve", std::any(std::shared_ptr<X3DNode>(traj2)));
  const Aabb wb = localGeometryBounds(swung.get(), geo::builtinProjection());
  CHECK(!wb.empty);
  CHECK(std::fabs(wb.min.x + 2.0f) < 1e-4f);
  CHECK(std::fabs(wb.max.x - 2.0f) < 1e-4f);
  CHECK(std::fabs(wb.min.y) < 1e-4f);
  CHECK(std::fabs(wb.max.y - 3.0f) < 1e-4f);
  CHECK(std::fabs(wb.min.z + 2.0f) < 1e-4f);
  CHECK(std::fabs(wb.max.z - 2.0f) < 1e-4f);
}

TEST_CASE("translating an open NurbsSwungSurface profile preserves its end normals") {
  for (const double y : {0.0, 2097152.0}) {
    CAPTURE(y);
    auto profile = createX3DNode("NurbsCurve2D");
    setF(profile, "controlPoint", std::any(MFVec2d{{1, y}, {2, y}, {2, y + 1}}));
    setF(profile, "tessellation", std::any(SFInt32{2}));
    auto trajectory = createX3DNode("NurbsCurve2D");
    setF(trajectory, "controlPoint", std::any(MFVec2d{{1, 0}, {1, 1}, {0, 1}}));
    setF(trajectory, "tessellation", std::any(SFInt32{2}));
    auto surface = createX3DNode("NurbsSwungSurface");
    setF(surface, "profileCurve", std::any(profile));
    setF(surface, "trajectoryCurve", std::any(trajectory));
    const auto mesh = buildLocalMesh(surface.get(), geo::builtinProjection());
    REQUIRE(mesh.normals.size() == mesh.texcoords.size());
    bool sawStart = false, sawEnd = false;
    for (std::size_t i = 0; i < mesh.texcoords.size(); ++i) {
      // The profile starts radially and ends vertically. At the trajectory's
      // first point the corresponding normals are +Y and -X.
      if (mesh.texcoords[i].x != 0) continue;
      if (mesh.texcoords[i].y == 0) {
        CHECK(mesh.normals[i].y > 0.9999f);
        sawStart = true;
      } else if (mesh.texcoords[i].y == 1) {
        CHECK(mesh.normals[i].x < -0.9999f);
        sawEnd = true;
      }
    }
    CHECK(sawStart);
    CHECK(sawEnd);
  }
}
