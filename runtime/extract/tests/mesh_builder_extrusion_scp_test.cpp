// Extrusion spine-aligned cross-section planes (§13.3.5.3, §13.3.5.4).
//
// A wholly collinear spine uses, at every point, the rotation taking +Y to the
// first segment (§13.3.5.4.3); fewer than 2 distinct spine points render
// nothing (§13.3.5.4.5); coincident points share one SCP (§13.3.5.4.4); an
// orientation value rotates the cross-section within its SCP.
#include "GeoFrame.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::feq;

static const MFVec2f kUnitSquare = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}, {1, 1}};

// Find the emitted corner whose lattice id equals `lid` (returns false if none).
static bool cornerPos(const MeshData &m, std::uint32_t lid, SFVec3f &out) {
  for (std::size_t c = 0; c < m.latticeIndex.size(); ++c)
    if (m.latticeIndex[c] == lid) {
      out = m.positions[c];
      return true;
    }
  return false;
}

TEST_CASE("extrusion_scp_coincident_spine_culls") {
  // 2 elements but only one distinct point -> no SCP -> empty (§13.3.5.4.5).
  auto g = createX3DNode("Extrusion");
  setF(g, "crossSection", std::any(kUnitSquare));
  setF(g, "spine", std::any(MFVec3f{{0, 0, 0}, {0, 0, 0}}));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  CHECK((m.positions.empty()));
  CHECK((m.indices.empty()));

  // Repeated coincident points, still one distinct point.
  auto g2 = createX3DNode("Extrusion");
  setF(g2, "crossSection", std::any(kUnitSquare));
  setF(g2, "spine", std::any(MFVec3f{{2, 2, 2}, {2, 2, 2}, {2, 2, 2}}));
  CHECK((buildLocalMesh(g2.get(), geo::builtinProjection()).positions.empty()));
}

TEST_CASE("extrusion_scp_collinear_spine_rotates_plus_y_onto_the_spine") {
  // Spine along +X: the rotation taking +Y to +X is 90 degrees about -Z, so
  // X -> (0,-1,0) and Z stays (0,0,1). Section 0, vertex 0 (cv=(1,1)) lands at
  // axX + axZ = (0,-1,1).
  auto g = createX3DNode("Extrusion");
  setF(g, "crossSection", std::any(kUnitSquare));
  setF(g, "spine", std::any(MFVec3f{{0, 0, 0}, {4, 0, 0}}));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  REQUIRE((!m.positions.empty()));
  SFVec3f p{};
  REQUIRE(cornerPos(m, 0, p));
  CHECK(feq(p.x, 0.0f));
  CHECK(feq(p.y, -1.0f));
  CHECK(feq(p.z, 1.0f));

  // Spine along +Z: 90 degrees about +X takes Z to (0,-1,0) and keeps X, so
  // vertex 0 lands at (1,0,0) + (0,-1,0) = (1,-1,0). Projecting the model axes
  // instead put it at (1,1,0).
  auto g2 = createX3DNode("Extrusion");
  setF(g2, "crossSection", std::any(kUnitSquare));
  setF(g2, "spine", std::any(MFVec3f{{0, 0, 0}, {0, 0, 4}}));
  MeshData m2 = buildLocalMesh(g2.get(), geo::builtinProjection());
  REQUIRE(cornerPos(m2, 0, p));
  CHECK(feq(p.x, 1.0f));
  CHECK(feq(p.y, -1.0f));
  CHECK(feq(p.z, 0.0f));

  // Spine along -Y: 180 degrees about Z, so vertex 0 lands at (-1,0,1).
  auto g3 = createX3DNode("Extrusion");
  setF(g3, "crossSection", std::any(kUnitSquare));
  setF(g3, "spine", std::any(MFVec3f{{0, 0, 0}, {0, -4, 0}}));
  MeshData m3 = buildLocalMesh(g3.get(), geo::builtinProjection());
  REQUIRE(cornerPos(m3, 0, p));
  CHECK(feq(p.x, -1.0f));
  CHECK(feq(p.y, 0.0f));
  CHECK(feq(p.z, 1.0f));
}

TEST_CASE("extrusion_orientation_rotates_within_the_scp") {
  // Spine (0,0,0)->(0,2,0)->(2,2,0) bends at its middle point, whose SCP has
  // Y = (1,1,0)/sqrt2 and Z = (2,0,0)x(0,-2,0) -> (0,0,-1), so
  // X = Y x Z = (-1,1,0)/sqrt2. A 90 degree turn about the SCP's own Y axis
  // takes cv (1,0) from X to -Z: (0,2,0) + (0,0,1) = (0,2,1). Rotating about
  // the world Y axis instead moved it off that axis.
  auto g = createX3DNode("Extrusion");
  setF(g, "crossSection", std::any(MFVec2f{{1, 0}, {0, 1}, {-1, 0}}));
  setF(g, "spine", std::any(MFVec3f{{0, 0, 0}, {0, 2, 0}, {2, 2, 0}}));
  setF(g, "orientation", std::any(MFRotation{{0, 1, 0, 1.57079633f}}));
  setF(g, "beginCap", std::any(false));
  setF(g, "endCap", std::any(false));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  SFVec3f p{};
  REQUIRE(cornerPos(m, 3, p)); // section 1, crossSection vertex 0
  CHECK(feq(p.x, 0.0f));
  CHECK(feq(p.y, 2.0f));
  CHECK(feq(p.z, 1.0f));
}

TEST_CASE("extrusion_coincident_spine_points_share_one_scp") {
  // (0,0,0),(0,2,0),(0,2,0),(2,2,0): both copies of the doubled point take the
  // SCP of the bend at (0,2,0), X = (-1,1,0)/sqrt2, and place cv (1,0) at
  // (0,2,0) + X.
  auto g = createX3DNode("Extrusion");
  setF(g, "crossSection", std::any(MFVec2f{{1, 0}, {0, 1}, {-1, 0}}));
  setF(g, "spine", std::any(MFVec3f{{0, 0, 0}, {0, 2, 0}, {0, 2, 0}, {2, 2, 0}}));
  setF(g, "beginCap", std::any(false));
  setF(g, "endCap", std::any(false));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  const float h = 0.70710678f;
  for (std::uint32_t lid : {3u, 6u}) {
    SFVec3f p{};
    REQUIRE(cornerPos(m, lid, p));
    CHECK(feq(p.x, -h));
    CHECK(feq(p.y, 2.0f + h));
    CHECK(feq(p.z, 0.0f));
  }
}

TEST_CASE("extrusion_creased_caps_keep_their_normal_and_seams_smooth") {
  // A square tube with creaseAngle 3.2 (every side edge smooth): the caps
  // still face -Y and +Y (§13.3.5.6), and every side corner, the closing seam
  // included, averages the two faces of its vertical edge.
  auto g = createX3DNode("Extrusion");
  setF(g, "crossSection", std::any(kUnitSquare));
  setF(g, "spine", std::any(MFVec3f{{0, 0, 0}, {0, 2, 0}}));
  setF(g, "creaseAngle", std::any(3.2f));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  REQUIRE((m.normals.size() == m.positions.size()));
  const std::size_t sideCorners = 4 * 6;
  const float h = 0.70710678f;
  for (std::size_t c = 0; c < m.positions.size(); ++c) {
    const SFVec3f &p = m.positions[c], &n = m.normals[c];
    if (c >= sideCorners) {
      CHECK(feq(n.x, 0.0f));
      CHECK(feq(n.y, p.y > 1.0f ? 1.0f : -1.0f));
      CHECK(feq(n.z, 0.0f));
      continue;
    }
    CHECK(feq(n.x, p.x * h));
    CHECK(feq(n.y, 0.0f));
    CHECK(feq(n.z, p.z * h));
  }
}

TEST_CASE("extrusion_concave_quad_splits_inside") {
  // Two coincident spine points with orientations 0 and 2 rad about Y join
  // the triangle cross-section's edges by quads lying in the SCP plane; the
  // first and third are simple and concave. Both triangles of each face the
  // same way: the split runs along the diagonal inside the quad.
  auto g = createX3DNode("Extrusion");
  setF(g, "crossSection", std::any(MFVec2f{{0, 2}, {2, -1}, {-2, -1}, {0, 2}}));
  setF(g, "spine", std::any(MFVec3f{{0, 0, 0}, {0, 0, 0}, {0, 2, 0}}));
  setF(g, "orientation",
       std::any(MFRotation{{0, 1, 0, 0}, {0, 1, 0, 2.0f}, {0, 1, 0, 2.0f}}));
  setF(g, "convex", std::any(false));
  setF(g, "beginCap", std::any(false));
  setF(g, "endCap", std::any(false));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  REQUIRE((m.normals.size() >= 18));
  for (std::size_t quad : {0u, 2u}) {
    const SFVec3f &first = m.normals[quad * 6], &second = m.normals[quad * 6 + 3];
    CHECK((std::fabs(first.y) > 0.99f));
    CHECK((first.y * second.y > 0.0f));
  }
}

TEST_CASE("extrusion_scp_well_defined_spine_untouched") {
  // A bent 3-point spine has a well-defined plane normal at the interior point;
  // the fix must not alter it. Smoke: the mesh is non-empty and has normals+UVs.
  auto g = createX3DNode("Extrusion");
  setF(g, "crossSection", std::any(kUnitSquare));
  setF(g, "spine", std::any(MFVec3f{{0, 0, 0}, {0, 2, 0}, {2, 2, 0}}));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  CHECK((!m.positions.empty()));
  CHECK((m.hasNormals));
}
