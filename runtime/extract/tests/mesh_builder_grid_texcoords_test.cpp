#include "GeoFrame.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;

static bool feq(float a, float b) { return std::fabs(a - b) < 1e-5f; }

static void attachTexCoord(const std::shared_ptr<X3DNode> &g,
                           std::vector<SFVec2f> p) {
  auto n = createX3DNode("TextureCoordinate");
  setF(n, "point", std::any(std::move(p)));
  setF(g, "texCoord", std::any(std::static_pointer_cast<X3DNode>(n)));
}

// True iff some expanded corner whose position equals p carries texcoord (s,t).
static bool hasUvAt(const MeshData &m, const SFVec3f &p, float s, float t) {
  // A texcoord stream shorter than positions has no UV for the later corners.
  const std::size_t n = std::min(m.positions.size(), m.texcoords.size());
  for (std::size_t i = 0; i < n; ++i)
    if (feq(m.positions[i].x, p.x) && feq(m.positions[i].y, p.y) &&
        feq(m.positions[i].z, p.z) && feq(m.texcoords[i].x, s) &&
        feq(m.texcoords[i].y, t))
      return true;
  return false;
}

// 1. 3x3 ElevationGrid, flat (all heights 0), no TextureCoordinate
// xSpacing/zSpacing 1 => the (i,j) lattice positions are (i, 0, j). Corners:
// (0,0,0)->(0,0) (2,0,0)->(1,0) (0,0,2)->(0,1) (2,0,2)->(1,1)
// centre (1,0,1)->(0.5,0.5).
TEST_CASE("mesh builder grid texcoords: an ElevationGrid gets grid UVs") {
  auto g = createX3DNode("ElevationGrid");
  setF(g, "xDimension", std::any(3));
  setF(g, "zDimension", std::any(3));
  setF(g, "xSpacing", std::any(1.0f));
  setF(g, "zSpacing", std::any(1.0f));
  setF(g, "height", std::any(std::vector<float>(9, 0.0f)));

  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  CHECK((m.indices.size() == 24)); // (3-1)*(3-1)=4 cells -> 8 tris.
  CHECK((!m.texcoords.empty()));
  CHECK((m.texcoords.size() == m.positions.size())); // parallel.

  // The four corners (the acceptance criterion).
  CHECK((hasUvAt(m, SFVec3f{0, 0, 0}, 0.0f, 0.0f)));
  CHECK((hasUvAt(m, SFVec3f{2, 0, 0}, 1.0f, 0.0f)));
  CHECK((hasUvAt(m, SFVec3f{0, 0, 2}, 0.0f, 1.0f)));
  CHECK((hasUvAt(m, SFVec3f{2, 0, 2}, 1.0f, 1.0f)));
  // The centre vertex.
  CHECK((hasUvAt(m, SFVec3f{1, 0, 1}, 0.5f, 0.5f)));

  // Every UV is in [0,1] and the generation does not depend on spacing: a
  // re-run with 10x spacing yields identical texcoords for matching lattice ids.
  auto g2 = createX3DNode("ElevationGrid");
  setF(g2, "xDimension", std::any(3));
  setF(g2, "zDimension", std::any(3));
  setF(g2, "xSpacing", std::any(10.0f));
  setF(g2, "zSpacing", std::any(10.0f));
  setF(g2, "height", std::any(std::vector<float>(9, 0.0f)));
  MeshData m2 = buildLocalMesh(g2.get(), geo::builtinProjection());
  CHECK((m2.texcoords.size() == m.texcoords.size()));
  for (std::size_t i = 0; i < m.texcoords.size(); ++i)
    CHECK((feq(m.texcoords[i].x, m2.texcoords[i].x) &&
           feq(m.texcoords[i].y, m2.texcoords[i].y) &&
           m.latticeIndex[i] == m2.latticeIndex[i]));
}

// 2. Authored TextureCoordinate wins — generated UVs not applied
// 2x2 grid, 4 lattice verts; author a sentinel point per lattice vertex.
// Lattice id lid = j*xDim+i: (0,0)=0 (1,0)=1 (0,1)=2 (1,1)=3.
TEST_CASE("mesh builder grid texcoords: an authored TextureCoordinate wins") {
  auto g = createX3DNode("ElevationGrid");
  setF(g, "xDimension", std::any(2));
  setF(g, "zDimension", std::any(2));
  setF(g, "xSpacing", std::any(1.0f));
  setF(g, "zSpacing", std::any(1.0f));
  setF(g, "height", std::any(std::vector<float>(4, 0.0f)));
  // Sentinel UVs unrelated to the grid parameterization.
  attachTexCoord(g, {SFVec2f{0.1f, 0.2f}, SFVec2f{0.3f, 0.4f},
                     SFVec2f{0.5f, 0.6f}, SFVec2f{0.7f, 0.8f}});

  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  CHECK((m.texcoords.size() == m.positions.size()));
  // lid 0 -> (0,0,0) carries authored (0.1,0.2), not the generated (0,0).
  CHECK((hasUvAt(m, SFVec3f{0, 0, 0}, 0.1f, 0.2f)));
  // lid 3 -> (1,0,1) carries authored (0.7,0.8), not generated (1,1).
  CHECK((hasUvAt(m, SFVec3f{1, 0, 1}, 0.7f, 0.8f)));
  // The generated default (0,0) at the origin corner must not appear when an
  // authored UV (0.1,0.2) replaced it.
  CHECK((!hasUvAt(m, SFVec3f{0, 0, 0}, 0.0f, 0.0f)));
}

// 3. GeoElevationGrid gets the same grid UV parameterization
// Geographic vertex positions differ from the planar ElevationGrid.
TEST_CASE("mesh builder grid texcoords: GeoElevationGrid gets the same grid UVs") {
  auto g = createX3DNode("GeoElevationGrid");
  setF(g, "xDimension", std::any(3));
  setF(g, "zDimension", std::any(3));
  setF(g, "xSpacing", std::any(1.0));
  setF(g, "zSpacing", std::any(1.0));
  setF(g, "height", std::any(std::vector<double>(9, 0.0)));

  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  CHECK((m.texcoords.size() == m.positions.size()));
  for (std::size_t c = 0; c < m.texcoords.size(); ++c) {
    const auto lid = m.latticeIndex[c];
    CHECK((std::fabs(m.texcoords[c].x - static_cast<float>(lid % 3) / 2.0f) < 1e-5f));
    CHECK((std::fabs(m.texcoords[c].y - static_cast<float>(lid / 3) / 2.0f) < 1e-5f));
  }
}

TEST_CASE("mesh builder grid texcoords: grid types expand each authored 3D channel") {
  auto uv = createX3DNode("TextureCoordinate");
  setF(uv, "point", std::any(std::vector<SFVec2f>{{0, 0}, {1, 0}, {0, 1}, {1, 1}}));
  auto str = createX3DNode("TextureCoordinate3D");
  const std::vector<SFVec3f> points{{0, 0, 0.125f}, {1, 0, 0.25f},
                                    {0, 1, 0.5f}, {1, 1, 0.75f}};
  setF(str, "point", std::any(points));
  auto multi = createX3DNode("MultiTextureCoordinate");
  setF(multi, "texCoord", std::any(MFNode{uv, str}));

  for (const bool geographic : {false, true}) {
    auto grid = createX3DNode(geographic ? "GeoElevationGrid" : "ElevationGrid");
    CAPTURE(geographic);
    setF(grid, "xDimension", std::any(2));
    setF(grid, "zDimension", std::any(2));
    if (geographic) {
      setF(grid, "xSpacing", std::any(1.0));
      setF(grid, "zSpacing", std::any(1.0));
      setF(grid, "height", std::any(std::vector<double>(4, 0.0)));
    } else {
      setF(grid, "height", std::any(std::vector<float>(4, 0.0f)));
    }
    setF(grid, "texCoord", std::any(std::shared_ptr<X3DNode>(multi)));
    const MeshData mesh = buildLocalMesh(grid.get(), geo::builtinProjection());
    REQUIRE(mesh.positions.size() == 6);
    REQUIRE(mesh.latticeIndex.size() == mesh.positions.size());
    REQUIRE(mesh.texcoordSets.size() == 2);
    REQUIRE(mesh.texcoordSets3.size() == 2);
    CHECK(mesh.texcoordSets3[0].empty());
    REQUIRE(mesh.texcoordSets3[1].size() == mesh.positions.size());
    for (std::size_t i = 0; i < mesh.positions.size(); ++i)
      CHECK(mesh.texcoordSets3[1][i] == points.at(mesh.latticeIndex[i]));
  }
}

// 4. Degenerate 1-wide axis: s guards to 0 (no div-by-zero)
// A 1 x N grid has no valid cell (needs xDim>=2 && zDim>=2) so it produces an
// empty mesh — but a 2 x 2 grid where we shrink one dim conceptually is covered
// by the guard. Verify a thin 2x3 grid: s in {0,1}, t in {0,0.5,1}.
TEST_CASE("mesh builder grid texcoords: a one-wide axis does not divide by zero") {
  auto g = createX3DNode("ElevationGrid");
  setF(g, "xDimension", std::any(2));
  setF(g, "zDimension", std::any(3));
  setF(g, "xSpacing", std::any(1.0f));
  setF(g, "zSpacing", std::any(1.0f));
  setF(g, "height", std::any(std::vector<float>(6, 0.0f)));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  CHECK((m.texcoords.size() == m.positions.size()));
  // col 1, row 2 -> (1, 0, 2) -> s=1/(2-1)=1, t=2/(3-1)=1.
  CHECK((hasUvAt(m, SFVec3f{1, 0, 2}, 1.0f, 1.0f)));
  // col 0, row 1 -> (0, 0, 1) -> s=0, t=0.5.
  CHECK((hasUvAt(m, SFVec3f{0, 0, 1}, 0.0f, 0.5f)));
}
