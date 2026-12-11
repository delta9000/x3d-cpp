#include "GeoFrame.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::feq;

static bool vecEq(const SFVec3f &a, const SFVec3f &b) {
  return feq(a.x, b.x) && feq(a.y, b.y) && feq(a.z, b.z);
}

static std::shared_ptr<X3DNode> makeCoord(std::vector<SFVec3f> pts) {
  auto c = createX3DNode("Coordinate");
  setF(c, "point", std::any(std::move(pts)));
  return c;
}

static SFVec3f sub(const SFVec3f &a, const SFVec3f &b) {
  return SFVec3f{a.x - b.x, a.y - b.y, a.z - b.z};
}
static SFVec3f cross(const SFVec3f &a, const SFVec3f &b) {
  return SFVec3f{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
                 a.x * b.y - a.y * b.x};
}
static SFVec3f normz(const SFVec3f &v) {
  float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 0 ? SFVec3f{v.x / l, v.y / l, v.z / l} : v;
}
// Geometric (CCW) face normal of the triangle whose corners start at run `t`.
static SFVec3f triGeoNormal(const MeshData &m, std::size_t t) {
  const SFVec3f &a = m.positions[m.indices[t]];
  const SFVec3f &b = m.positions[m.indices[t + 1]];
  const SFVec3f &c = m.positions[m.indices[t + 2]];
  return normz(cross(sub(b, a), sub(c, a)));
}

static const float PI = 3.14159265358979323846f;

TEST_CASE("triangular IndexedFaceSets match polygon emission at creases and index gaps") {
  auto g = createX3DNode("IndexedFaceSet");
  setF(g, "coord", std::any(makeCoord({{0, 0, 0}, {1, 0, 0}, {0, 1, .1f},
                                       {-1, 0, .3f}, {0, -1, -.5f}, {1, 0, 0}})));
  auto color = createX3DNode("Color");
  setF(color, "color", std::any(MFColor{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}));
  setF(g, "color", std::any(color));
  setF(g, "colorIndex", std::any(MFInt32{2, 0, 1, -1, 0, 1, 2, -1, 4, 1, 0}));
  setF(g, "ccw", std::any(false));
  for (int repeats : {1, 3}) {
    // The centre has either four or twelve incident faces. Include a
    // degenerate triangle and leave the last face unterminated.
    MFInt32 indices;
    for (int i = 0; i < repeats; ++i)
      indices.insert(indices.end(), {0, 1, 2, -1, 0, 2, 3, -1, 0, 3, 4, -1, 0, 4, 5, -1});
    indices.insert(indices.end(), {1, 1, 2});
    for (float crease : {0.5f, PI}) {
      setF(g, "creaseAngle", std::any(crease));
      setF(g, "coordIndex", std::any(indices));
      const auto actual = buildLocalMesh(g.get(), geo::builtinProjection());
      // A trailing empty face forces the general polygon path.
      auto padded = indices;
      padded.insert(padded.end(), {-1, -1});
      setF(g, "coordIndex", std::any(padded));
      const auto expected = buildLocalMesh(g.get(), geo::builtinProjection());
      REQUIRE(actual.positions.size() == static_cast<std::size_t>(12 * repeats + 3));
      CHECK(actual.positions == expected.positions);
      CHECK(actual.indices == expected.indices);
      CHECK(actual.sourceCoordIndex == expected.sourceCoordIndex);
      CHECK(actual.colors == expected.colors);
      CHECK(actual.texcoords == expected.texcoords);
      REQUIRE(actual.normals.size() == expected.normals.size());
      using Bits = std::array<std::uint32_t, 3>;
      for (std::size_t i = 0; i < actual.normals.size(); ++i)
        CHECK(std::bit_cast<Bits>(actual.normals[i]) == std::bit_cast<Bits>(expected.normals[i]));
    }
  }

  MeshBuildOptions limit;
  limit.maxMeshVertices = 3;
  setF(g, "coordIndex", std::any(MFInt32{0, 1, 2, -1, 0, 2, 3, -1}));
  CHECK(buildLocalMesh(g.get(), geo::builtinProjection(), limit).droppedForSize);
  setF(g, "coordIndex", std::any(MFInt32{0, 1, 2, -1, 0, 2, 99, -1}));
  CHECK(buildLocalMesh(g.get(), geo::builtinProjection(), limit).positions.size() == 3);
}

TEST_CASE("height grid preserves incident triangle order at creases and borders") {
  const float heights[3][4] = {{1, 0.3f, 0.1f, 2}, {1, 0.2f, 0, 2}, {0, 0.1f, 0, 2}};
  const auto pos = [&](int i, int j) { return SFVec3f{float(i), heights[j][i], float(j)}; };
  for (bool reverseWinding : {false, true}) {
    MeshData expected, actual;
    mesh_detail::emitHeightGrid(expected, 4, 3, pos, 0, false, nullptr, reverseWinding);
    mesh_detail::creaseSmoothNormals(expected, expected.latticeIndex, 0.5f);
    mesh_detail::emitHeightGrid(actual, 4, 3, pos, 0.5f, false, nullptr, reverseWinding);
    REQUIRE(actual.normals.size() == 36);
    REQUIRE(actual.normals.size() == expected.normals.size());
    for (std::size_t i = 0; i < actual.normals.size(); ++i) {
      CAPTURE(reverseWinding);
      CAPTURE(i);
      using Bits = std::array<std::uint32_t, 3>;
      CHECK(std::bit_cast<Bits>(actual.normals[i]) == std::bit_cast<Bits>(expected.normals[i]));
    }
  }
}

TEST_CASE("mesh builder crease normals: creaseAngle smooths shared corners") {
  // 8 unit-cube corners (centred at origin), CCW-outward faces.
  const std::vector<SFVec3f> cube = {
      {-1, -1, -1}, {1, -1, -1}, {1, 1, -1}, {-1, 1, -1}, // back  (z=-1)
      {-1, -1, 1},  {1, -1, 1},  {1, 1, 1},  {-1, 1, 1},  // front (z=+1)
  };
  // 6 quad faces, CCW as seen from outside.
  const std::vector<int> cubeIdx = {
      4, 5, 6, 7, -1, // +Z
      1, 0, 3, 2, -1, // -Z
      0, 4, 7, 3, -1, // -X
      5, 1, 2, 6, -1, // +X
      3, 7, 6, 2, -1, // +Y
      0, 1, 5, 4, -1, // -Y
  };

  // 1. non-regressive: creaseAngle absent (default 0) => flat
  SUBCASE("no creaseAngle gives flat normals") {
    auto g = createX3DNode("IndexedFaceSet");
    setF(g, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(cube))));
    setF(g, "coordIndex", std::any(cubeIdx));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.hasNormals && m.normals.size() == m.positions.size()));
    // Every triangle's three corner normals == its own geometric face normal
    // (faceted). Each face's two tris point along the same axis.
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
      const SFVec3f fn = triGeoNormal(m, t);
      CHECK((vecEq(m.normals[m.indices[t]], fn)));
      CHECK((vecEq(m.normals[m.indices[t + 1]], fn)));
      CHECK((vecEq(m.normals[m.indices[t + 2]], fn)));
    }
  }

  // 1b. creaseAngle=0 explicit is identical to the default
  SUBCASE("creaseAngle=0 explicit is identical to the default") {
    auto g0 = createX3DNode("IndexedFaceSet");
    setF(g0, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(cube))));
    setF(g0, "coordIndex", std::any(cubeIdx));
    MeshData a = buildLocalMesh(g0.get(), geo::builtinProjection());

    auto g1 = createX3DNode("IndexedFaceSet");
    setF(g1, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(cube))));
    setF(g1, "coordIndex", std::any(cubeIdx));
    setF(g1, "creaseAngle", std::any(0.0f));
    MeshData b = buildLocalMesh(g1.get(), geo::builtinProjection());

    CHECK((a.normals.size() == b.normals.size()));
    for (std::size_t i = 0; i < a.normals.size(); ++i)
      CHECK((vecEq(a.normals[i], b.normals[i]))); // byte-identical flat fill.
  }

  // creaseAngle=PI fuses each shared cube corner. Each quad counts once
  // however it was split into triangles, so the corner normal is the mean of
  // the three face normals: the cube's diagonal.
  SUBCASE("creaseAngle=PI fuses each shared cube corner") {
    auto g = createX3DNode("IndexedFaceSet");
    setF(g, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(cube))));
    setF(g, "coordIndex", std::any(cubeIdx));
    setF(g, "creaseAngle", std::any(PI));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    const float d = 1.0f / std::sqrt(3.0f);
    int corners = 0;
    for (std::size_t i = 0; i < m.positions.size(); ++i) {
      const SFVec3f &p = m.positions[i];
      CHECK((vecEq(m.normals[i], SFVec3f{p.x * d, p.y * d, p.z * d})));
      ++corners;
    }
    CHECK((corners == 36));
  }

  SUBCASE("normalPerVertex FALSE keeps generated normals flat") {
    auto g = createX3DNode("IndexedFaceSet");
    setF(g, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(cube))));
    setF(g, "coordIndex", std::any(cubeIdx));
    setF(g, "creaseAngle", std::any(PI));
    setF(g, "normalPerVertex", std::any(SFBool{false}));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
      const SFVec3f fn = triGeoNormal(m, t);
      for (std::size_t k = 0; k < 3; ++k)
        CHECK((vecEq(m.normals[m.indices[t + k]], fn)));
    }
  }

  // 2. creaseAngle=PI octahedron => per-vertex radial (sphere-of-quads)
  // Octahedron: 6 verts on the axes, 8 triangular faces. At PI every face at a
  // shared coord vertex fuses; the averaged normal == the outward radial dir.
  SUBCASE("creaseAngle=PI on an octahedron gives radial normals") {
    const std::vector<SFVec3f> oct = {
        {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
    // 8 CCW-outward triangular faces (each pairs +/-X/Y/Z apex with an equator
    // pair); coordIndex with -1 separators so each is its own face.
    const std::vector<int> octIdx = {
        4, 0, 2, -1, 4, 2, 1, -1, 4, 1, 3, -1, 4, 3, 0, -1,
        5, 2, 0, -1, 5, 1, 2, -1, 5, 3, 1, -1, 5, 0, 3, -1};
    auto g = createX3DNode("IndexedFaceSet");
    setF(g, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(oct))));
    setF(g, "coordIndex", std::any(octIdx));
    setF(g, "creaseAngle", std::any(PI));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    // Each expanded corner at coord vertex V must carry the normalized V
    // (outward radial) — the smooth sphere-of-quads result.
    for (std::size_t i = 0; i < m.positions.size(); ++i) {
      const SFVec3f rad = normz(m.positions[i]);
      CHECK((vecEq(m.normals[i], rad)));
    }
    // And it is not the flat per-face normal anymore on at least one corner.
    bool differs = false;
    for (std::size_t t = 0; t + 2 < m.indices.size(); t += 3) {
      const SFVec3f fn = triGeoNormal(m, t);
      if (!vecEq(m.normals[m.indices[t]], fn)) { differs = true; break; }
    }
    CHECK((differs));
  }

  // 3. source-index adjacency: a hard seam (distinct coord entries) does
  // not fuse even at PI. Two coplanar-adjacent triangles whose shared edge is
  // authored with duplicate coordinate points keep their own face normals.
  SUBCASE("a seam of distinct coordinates does not fuse even at PI") {
    // Two triangles forming a bent "tent": faces tilt opposite ways about the
    // shared edge along X. The shared edge is authored as distinct coord ids
    // (2,3 for face A; 4,5 for face B) — a deliberate hard seam.
    const std::vector<SFVec3f> tent = {
        {0, 0, 0}, {0, 0, 0},   // apex-ish, two distinct entries
        {1, 1, 0}, {-1, 1, 0},  // face A edge (left tilt)
        {1, 1, 0}, {-1, 1, 0},  // face B edge DUPLICATE coords (seam)
    };
    // Face A: 0,2,3 ; Face B: 1,5,4  (winding chosen so normals differ).
    const std::vector<int> tIdx = {0, 2, 3, -1, 1, 5, 4, -1};
    auto g = createX3DNode("IndexedFaceSet");
    setF(g, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(tent))));
    setF(g, "coordIndex", std::any(tIdx));
    setF(g, "creaseAngle", std::any(PI));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    // Faces A and B share no coord id (2,3 vs 4,5 are distinct entries), so each
    // corner keeps its own face normal — no cross-seam fusing.
    const SFVec3f fnA = triGeoNormal(m, 0);
    const SFVec3f fnB = triGeoNormal(m, 3);
    for (std::size_t k = 0; k < 3; ++k) CHECK((vecEq(m.normals[k], fnA)));
    for (std::size_t k = 3; k < 6; ++k) CHECK((vecEq(m.normals[k], fnB)));
  }

  // 4. ElevationGrid: creaseAngle=0 flat is byte-identical; PI smooths
  SUBCASE("ElevationGrid creaseAngle 0 is flat and PI smooths") {
    auto flat = createX3DNode("ElevationGrid");
    setF(flat, "xDimension", std::any(3));
    setF(flat, "zDimension", std::any(3));
    setF(flat, "xSpacing", std::any(1.0f));
    setF(flat, "zSpacing", std::any(1.0f));
    // A non-planar bump so face normals differ cell-to-cell.
    setF(flat, "height",
         std::any(std::vector<float>{0, 0, 0, 0, 2, 0, 0, 0, 0}));
    MeshData a = buildLocalMesh(flat.get(), geo::builtinProjection());
    CHECK((!a.positions.empty()));
    CHECK((a.latticeIndex.size() == a.positions.size()));
    // creaseAngle 0 => every corner == its triangle's geometric face normal.
    for (std::size_t t = 0; t + 2 < a.indices.size(); t += 3) {
      const SFVec3f fn = triGeoNormal(a, t);
      CHECK((vecEq(a.normals[a.indices[t]], fn)));
    }

    auto smooth = createX3DNode("ElevationGrid");
    setF(smooth, "xDimension", std::any(3));
    setF(smooth, "zDimension", std::any(3));
    setF(smooth, "xSpacing", std::any(1.0f));
    setF(smooth, "zSpacing", std::any(1.0f));
    setF(smooth, "height",
         std::any(std::vector<float>{0, 0, 0, 0, 2, 0, 0, 0, 0}));
    setF(smooth, "creaseAngle", std::any(PI));
    MeshData b = buildLocalMesh(smooth.get(), geo::builtinProjection());
    // The raised centre vertex (lattice id 4) is shared by many cells; with PI
    // its corners are smoothed to the average of incident faces — not the flat
    // per-face normal. Find a corner at the centre and confirm it changed.
    bool centreSmoothed = false;
    for (std::size_t i = 0; i < b.positions.size(); ++i)
      if (b.latticeIndex[i] == 4u) {
        // Its triangle's flat normal:
        const std::size_t t = (i / 3) * 3;
        const SFVec3f fn = triGeoNormal(b, t);
        if (!vecEq(b.normals[i], fn)) centreSmoothed = true;
      }
    CHECK((centreSmoothed));
    // Same vertex/triangle count as the flat grid (expand layout preserved).
    CHECK((b.positions.size() == a.positions.size()));

    // normalPerVertex FALSE applies one normal to each face: no smoothing.
    setF(smooth, "normalPerVertex", std::any(SFBool{false}));
    MeshData c = buildLocalMesh(smooth.get(), geo::builtinProjection());
    for (std::size_t t = 0; t + 2 < c.indices.size(); t += 3) {
      const SFVec3f fn = triGeoNormal(c, t);
      for (std::size_t k = 0; k < 3; ++k)
        CHECK((vecEq(c.normals[c.indices[t + k]], fn)));
    }
  }

  // 5. Authored Normal wins over creaseAngle
  SUBCASE("an authored Normal wins over creaseAngle") {
    auto g = createX3DNode("IndexedFaceSet");
    setF(g, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(cube))));
    setF(g, "coordIndex", std::any(cubeIdx));
    setF(g, "creaseAngle", std::any(PI));
    // Author an explicit Normal: a single +Z normal indexed by every corner.
    auto nrm = createX3DNode("Normal");
    setF(nrm, "vector", std::any(std::vector<SFVec3f>{{0, 0, 1}}));
    setF(g, "normal", std::any(std::static_pointer_cast<X3DNode>(nrm)));
    setF(g, "normalPerVertex", std::any(true));
    setF(g, "normalIndex", std::any(std::vector<int>{})); // coordIndex doubles.
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    // Every corner uses the authored normal (coord-indexed into a 1-entry list:
    // pickIndex returns coord which is >0 -> out of range -> flat fallback for
    // most corners; the point is creaseAngle did not run, so corners are not the
    // smooth radial). Assert at least one corner is the authored {0,0,1}.
    bool sawAuthored = false;
    for (const auto &n : m.normals)
      if (vecEq(n, SFVec3f{0, 0, 1})) sawAuthored = true;
    CHECK((sawAuthored));
    // And no corner is the smooth diagonal radial (creaseAngle was skipped).
    const SFVec3f diag = normz(SFVec3f{1, 1, 1});
    for (const auto &n : m.normals) CHECK((!vecEq(n, diag)));
  }
}
