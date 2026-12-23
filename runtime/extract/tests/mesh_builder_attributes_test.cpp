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

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;

static bool feq(float a, float b) { return std::fabs(a - b) < 1e-5f; }

static std::shared_ptr<X3DNode> makeCoord(std::vector<SFVec3f> pts) {
  auto c = createX3DNode("Coordinate");
  setF(c, "point", std::any(std::move(pts)));
  return c;
}
static void attachCoord(const std::shared_ptr<X3DNode> &g, std::vector<SFVec3f> pts) {
  setF(g, "coord", std::any(std::static_pointer_cast<X3DNode>(makeCoord(std::move(pts)))));
}
static void attachNormal(const std::shared_ptr<X3DNode> &g, std::vector<SFVec3f> v) {
  auto n = createX3DNode("Normal");
  setF(n, "vector", std::any(std::move(v)));
  setF(g, "normal", std::any(std::static_pointer_cast<X3DNode>(n)));
}
static void attachColor(const std::shared_ptr<X3DNode> &g, std::vector<SFColor> c) {
  auto n = createX3DNode("Color");
  setF(n, "color", std::any(std::move(c)));
  setF(g, "color", std::any(std::static_pointer_cast<X3DNode>(n)));
}
static void attachColorRGBA(const std::shared_ptr<X3DNode> &g, std::vector<SFColorRGBA> c) {
  auto n = createX3DNode("ColorRGBA");
  setF(n, "color", std::any(std::move(c)));
  setF(g, "color", std::any(std::static_pointer_cast<X3DNode>(n)));
}
static void attachTexCoord(const std::shared_ptr<X3DNode> &g, std::vector<SFVec2f> p) {
  auto n = createX3DNode("TextureCoordinate");
  setF(n, "point", std::any(std::move(p)));
  setF(g, "texCoord", std::any(std::static_pointer_cast<X3DNode>(n)));
}

static bool vecEq(const SFVec3f &a, const SFVec3f &b) {
  return feq(a.x, b.x) && feq(a.y, b.y) && feq(a.z, b.z);
}
static bool rgbaEq(const SFColorRGBA &a, float r, float g, float b, float al) {
  return feq(a.r, r) && feq(a.g, g) && feq(a.b, b) && feq(a.a, al);
}

TEST_CASE("mesh builder attributes: normals, colors and texcoords") {
  const SFVec3f P0{0, 0, 0}, P1{1, 0, 0}, P2{1, 1, 0}, P3{0, 1, 0};

  // 1. Flat-normal correctness: no Normal node -> +Z geometric normal
  SUBCASE("Flat-normal correctness: no Normal node -> +Z geometric normal") {
    auto g = createX3DNode("TriangleSet");
    attachCoord(g, {P0, P1, P2}); // CCW in z=0 plane.
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.indices.size() == 3));
    CHECK((m.hasNormals && !m.hasColors));
    CHECK((m.normals.size() == 3)); // one per corner.
    for (const auto &n : m.normals) CHECK((vecEq(n, SFVec3f{0, 0, 1})));
  }

  // 1b. Flat normal of a clockwise triangle points -Z
  SUBCASE("Flat normal of a clockwise triangle points -Z") {
    auto g = createX3DNode("TriangleSet");
    attachCoord(g, {P0, P2, P1}); // reversed winding.
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    for (const auto &n : m.normals) CHECK((vecEq(n, SFVec3f{0, 0, -1})));
  }

  // 2. normalIndex honoring (per-vertex)
  // 3 distinct normals; normalIndex remaps which Normal.vector entry each corner
  // receives, independently of coordIndex. Uses IndexedFaceSet because only the
  // *Indexed*FaceSet family carries the separate normalIndex/colorIndex/
  // texCoordIndex fields (the IndexedTriangle*/Quad* family share the single
  // `index` for coords and attributes — proven in test 2b/3b below).
  SUBCASE("normalIndex remaps per-vertex normals") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1}));
    const SFVec3f NA{1, 0, 0}, NB{0, 1, 0}, NC{0, 0, 1};
    attachNormal(g, {NA, NB, NC});
    setF(g, "normalPerVertex", std::any(true));
    setF(g, "normalIndex", std::any(std::vector<int>{2, 0, 1, -1})); // corner0->NC.
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.normals.size() == 3));
    CHECK((vecEq(m.normals[0], NC)));
    CHECK((vecEq(m.normals[1], NA)));
    CHECK((vecEq(m.normals[2], NB)));
  }

  // 2b. IndexedTriangleSet: no separate normalIndex -> `index` indexes
  // the Normal array per corner (the value from `index` doubles as the normal
  // index). The triangle's coords are P0,P1,P2; normals NA,NB,NC pick by coord.
  SUBCASE("IndexedTriangleSet index also indexes the Normal array") {
    auto g = createX3DNode("IndexedTriangleSet");
    attachCoord(g, {P0, P1, P2});
    setF(g, "index", std::any(std::vector<int>{2, 0, 1})); // coord order remapped.
    const SFVec3f NA{1, 0, 0}, NB{0, 1, 0}, NC{0, 0, 1};
    attachNormal(g, {NA, NB, NC});
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.normals.size() == 3));
    CHECK((vecEq(m.normals[0], NC))); // coord 2 -> NC
    CHECK((vecEq(m.normals[1], NA))); // coord 0 -> NA
    CHECK((vecEq(m.normals[2], NB))); // coord 1 -> NB
  }

  // 3. colorIndex honoring (per-vertex, IndexedFaceSet)
  SUBCASE("colorIndex honoring (per-vertex, IndexedFaceSet)") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1}));
    attachColor(g, {SFColor{1, 0, 0}, SFColor{0, 1, 0}, SFColor{0, 0, 1}});
    setF(g, "colorPerVertex", std::any(true));
    setF(g, "colorIndex", std::any(std::vector<int>{1, 2, 0, -1}));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.hasColors));
    CHECK((m.colors.size() == 3));
    CHECK((rgbaEq(m.colors[0], 0, 1, 0, 1)));
    CHECK((rgbaEq(m.colors[1], 0, 0, 1, 1)));
    CHECK((rgbaEq(m.colors[2], 1, 0, 0, 1)));
  }

  // 3b. colorIndex empty -> coordIndex doubles as the color index
  SUBCASE("colorIndex empty -> coordIndex doubles as the color index") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2});
    setF(g, "coordIndex", std::any(std::vector<int>{2, 0, 1, -1})); // remapped.
    attachColor(g, {SFColor{1, 0, 0}, SFColor{0, 1, 0}, SFColor{0, 0, 1}});
    // no colorIndex -> color[coordIndex] : corner0 uses coord 2 -> blue, etc.
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((rgbaEq(m.colors[0], 0, 0, 1, 1))); // coord 2
    CHECK((rgbaEq(m.colors[1], 1, 0, 0, 1))); // coord 0
    CHECK((rgbaEq(m.colors[2], 0, 1, 0, 1))); // coord 1
  }

  // 4. Per-face expansion: colorPerVertex=false
  // An IndexedFaceSet quad-face -> 2 triangles (6 corners); with
  // colorPerVertex=false the WHOLE face takes a single color (face 0). Both
  // triangles' six corners must carry that one color.
  SUBCASE("colorPerVertex false expands a quad face color") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2, P3});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, 3, -1}));
    attachColor(g, {SFColor{0.2f, 0.4f, 0.6f}, SFColor{1, 1, 1}});
    setF(g, "colorPerVertex", std::any(false)); // per-FACE.
    // no colorIndex -> face 0 uses color[0].
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.colors.size() == 6)); // quad fan -> 2 tris -> 6 corners.
    for (const auto &c : m.colors) CHECK((rgbaEq(c, 0.2f, 0.4f, 0.6f, 1)));
  }

  // 4b. Per-face with colorIndex selecting a face color
  SUBCASE("Per-face with colorIndex selecting a face color") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2, P3});
    // two triangular faces.
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1, 0, 2, 3, -1}));
    attachColor(g, {SFColor{1, 0, 0}, SFColor{0, 1, 0}, SFColor{0, 0, 1}});
    setF(g, "colorPerVertex", std::any(false));
    setF(g, "colorIndex", std::any(std::vector<int>{2, 0})); // face0->blue, face1->red
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.colors.size() == 6)); // 2 faces, 1 tri each -> 6 corners.
    // face 0 (corners 0..2) -> blue
    CHECK((rgbaEq(m.colors[0], 0, 0, 1, 1) && rgbaEq(m.colors[2], 0, 0, 1, 1)));
    // face 1 (corners 3..5) -> red
    CHECK((rgbaEq(m.colors[3], 1, 0, 0, 1) && rgbaEq(m.colors[5], 1, 0, 0, 1)));
  }

  // 5. ColorRGBA carried vs Color promoted
  SUBCASE("ColorRGBA carried vs Color promoted") {
    auto g = createX3DNode("TriangleSet");
    attachCoord(g, {P0, P1, P2});
    attachColorRGBA(g, {SFColorRGBA{1, 0, 0, 0.25f}, SFColorRGBA{0, 1, 0, 0.5f},
                        SFColorRGBA{0, 0, 1, 0.75f}});
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.hasColors));
    CHECK(m.colorsHaveAlpha); // 17.2.2.3: a ColorRGBA replaces the alpha too.
    CHECK((rgbaEq(m.colors[0], 1, 0, 0, 0.25f))); // authored alpha PRESERVED.
    CHECK((rgbaEq(m.colors[1], 0, 1, 0, 0.5f)));
    CHECK((rgbaEq(m.colors[2], 0, 0, 1, 0.75f)));
  }
  SUBCASE("Color without alpha is promoted to alpha 1") {
    // Same geometry, Color (no alpha) -> alpha promoted to 1.
    auto g = createX3DNode("TriangleSet");
    attachCoord(g, {P0, P1, P2});
    attachColor(g, {SFColor{1, 0, 0}, SFColor{0, 1, 0}, SFColor{0, 0, 1}});
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    // 17.2.2.3: a Color replaces the colour and keeps the material's alpha; the
    // 1 in `colors` is a filler the consumer must not read as opacity.
    CHECK(m.hasColors);
    CHECK(!m.colorsHaveAlpha);
    CHECK((rgbaEq(m.colors[0], 1, 0, 0, 1)));
    CHECK((rgbaEq(m.colors[1], 0, 1, 0, 1)));
    CHECK((rgbaEq(m.colors[2], 0, 0, 1, 1)));
  }

  // 6. TextureCoordinate resolution + authored Normal honored
  SUBCASE("TextureCoordinate resolution + authored Normal honored") {
    auto g = createX3DNode("TriangleSet");
    attachCoord(g, {P0, P1, P2});
    attachTexCoord(g, {SFVec2f{0, 0}, SFVec2f{1, 0}, SFVec2f{1, 1}});
    // authored normals all +Y (not the geometric +Z) so we prove they're honored.
    attachNormal(g, {SFVec3f{0, 1, 0}, SFVec3f{0, 1, 0}, SFVec3f{0, 1, 0}});
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.texcoords.size() == 3));
    CHECK((feq(m.texcoords[0].x, 0) && feq(m.texcoords[0].y, 0)));
    CHECK((feq(m.texcoords[2].x, 1) && feq(m.texcoords[2].y, 1)));
    // authored normal +Y honored, not flat +Z.
    for (const auto &n : m.normals) CHECK((vecEq(n, SFVec3f{0, 1, 0})));
  }

  // 7. ccw / solid carried from reflection
  SUBCASE("ccw / solid carried from reflection") {
    auto g = createX3DNode("TriangleSet");
    attachCoord(g, {P0, P1, P2});
    setF(g, "ccw", std::any(false));
    setF(g, "solid", std::any(false));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.ccw == false && m.solid == false));
  }
  SUBCASE("ccw and solid default to true") {
    auto g = createX3DNode("TriangleSet"); // defaults true.
    attachCoord(g, {P0, P1, P2});
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((m.ccw == true && m.solid == true));
  }
}

TEST_CASE("custom vertex attributes follow expanded coordinate vertices") {
  auto makeAttributes = [](const std::shared_ptr<X3DNode> &g) {
    auto f = createX3DNode("FloatVertexAttribute");
    setF(f, "name", std::any(std::string("weights")));
    setF(f, "numComponents", std::any(SFInt32{3}));
    setF(f, "value", std::any(std::vector<float>{1,2,3, 4,5,6, 7,8,9, 10,11,12}));
    auto m = createX3DNode("Matrix3VertexAttribute");
    setF(m, "name", std::any(std::string("basis")));
    MFMatrix3f matrices(4);
    for (int v = 0; v < 4; ++v)
      for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) matrices[v].matrix[r][c] = float(v * 9 + r * 3 + c);
    setF(m, "value", std::any(std::move(matrices)));
    setF(g, "attrib", std::any(MFNode{f, m}));
  };
  for (const char *type : {"IndexedFaceSet", "TriangleSet"}) {
    auto g = createX3DNode(type);
    attachCoord(g, {{0,0,0},{1,0,0},{1,1,0},{0,1,0}});
    if (std::string(type) == "IndexedFaceSet") setF(g, "coordIndex", std::any(std::vector<int>{2,0,3,1,-1}));
    makeAttributes(g);
    const MeshData mesh = buildLocalMesh(g.get(), geo::builtinProjection());
    REQUIRE(mesh.vertexAttributes.size() == 2);
    CHECK(mesh.vertexAttributes[0].name == "weights");
    CHECK(mesh.vertexAttributes[0].components == 3);
    CHECK(mesh.vertexAttributes[1].name == "basis");
    CHECK(mesh.vertexAttributes[1].components == 9);
    REQUIRE(mesh.vertexAttributes[0].values.size() == mesh.positions.size() * 3);
    REQUIRE(mesh.vertexAttributes[1].values.size() == mesh.positions.size() * 9);
    for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
      const int source = mesh.positions[i].y == 0.0f ? int(mesh.positions[i].x)
                                                     : 3 - int(mesh.positions[i].x);
      for (int c = 0; c < 3; ++c) CHECK(mesh.vertexAttributes[0].values[i * 3 + c] == float(source * 3 + c + 1));
      for (int c = 0; c < 9; ++c) CHECK(mesh.vertexAttributes[1].values[i * 9 + c] == float(source * 9 + c));
    }
  }
}

TEST_CASE("custom vertex attributes reach grids, lines and points") {
  const auto weights = [](const std::shared_ptr<X3DNode> &g) {
    auto f = createX3DNode("FloatVertexAttribute");
    setF(f, "name", std::any(std::string("weights")));
    setF(f, "numComponents", std::any(SFInt32{2}));
    setF(f, "value", std::any(std::vector<float>{0, 1, 2, 3, 4, 5, 6, 7}));
    setF(g, "attrib", std::any(MFNode{f}));
  };
  const auto check = [](const X3DNode &g, const std::vector<int> &vertices) {
    const MeshData mesh = buildLocalMesh(&g, geo::builtinProjection());
    REQUIRE(mesh.positions.size() == vertices.size());
    REQUIRE(mesh.vertexAttributes.size() == 1);
    CHECK(mesh.vertexAttributes[0].name == "weights");
    CHECK(mesh.vertexAttributes[0].components == 2);
    std::vector<float> want;
    for (int v : vertices) {
      want.push_back(float(2 * v));
      want.push_back(float(2 * v + 1));
    }
    CHECK(mesh.vertexAttributes[0].values == want);
  };
  const std::vector<SFVec3f> points{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}};

  auto indexed = createX3DNode("IndexedLineSet");
  attachCoord(indexed, points);
  setF(indexed, "coordIndex", std::any(std::vector<int>{3, 1, 0, -1}));
  weights(indexed);
  check(*indexed, {3, 1, 1, 0});

  auto lines = createX3DNode("LineSet");
  attachCoord(lines, points);
  setF(lines, "vertexCount", std::any(std::vector<int>{2, 2}));
  weights(lines);
  check(*lines, {0, 1, 2, 3});

  auto set = createX3DNode("PointSet");
  attachCoord(set, points);
  weights(set);
  check(*set, {0, 1, 2, 3});

  auto grid = createX3DNode("ElevationGrid");
  setF(grid, "xDimension", std::any(SFInt32{2}));
  setF(grid, "zDimension", std::any(SFInt32{2}));
  setF(grid, "height", std::any(std::vector<float>{0, 0, 0, 0}));
  weights(grid);
  const MeshData mesh = buildLocalMesh(grid.get(), geo::builtinProjection());
  REQUIRE(mesh.positions.size() == 6);
  REQUIRE(mesh.vertexAttributes.size() == 1);
  REQUIRE(mesh.vertexAttributes[0].values.size() == 12);
  for (std::size_t i = 0; i < 6; ++i) {
    const int vertex = int(mesh.positions[i].x) + 2 * int(mesh.positions[i].z);
    CHECK(mesh.vertexAttributes[0].values[2 * i] == float(2 * vertex));
    CHECK(mesh.vertexAttributes[0].values[2 * i + 1] == float(2 * vertex + 1));
  }
}

static void attachTangent(const std::shared_ptr<X3DNode> &g, std::vector<SFVec4f> v) {
  auto n = createX3DNode("Tangent");
  setF(n, "vector", std::any(std::move(v)));
  setF(g, "tangent", std::any(std::static_pointer_cast<X3DNode>(n)));
}

static bool tanEq(const SFVec4f &a, float x, float y, float z, float w) {
  return feq(a.x, x) && feq(a.y, y) && feq(a.z, z) && feq(a.w, w);
}

TEST_CASE("X3D 4.1 Tangent rides the mesh, indexed like normals") {
  const SFVec3f P0{0, 0, 0}, P1{1, 0, 0}, P2{1, 1, 0}, P3{0, 1, 0};
  const std::vector<SFVec4f> four = {
      {1, 0, 0, 1}, {0, 1, 0, -1}, {0, 0, 1, 1}, {1, 1, 0, -1}};

  SUBCASE("no Tangent node: no tangents") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2, P3});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1}));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK(!m.hasTangents);
    CHECK(m.tangents.empty());
  }

  SUBCASE("per vertex with no normalIndex: coordIndex selects") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2, P3});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1, 0, 2, 3, -1}));
    attachTangent(g, four);
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    REQUIRE(m.hasTangents);
    REQUIRE(m.tangents.size() == m.positions.size());
    CHECK(tanEq(m.tangents[0], 1, 0, 0, 1));
    CHECK(tanEq(m.tangents[1], 0, 1, 0, -1));
    CHECK(tanEq(m.tangents[2], 0, 0, 1, 1));
    CHECK(tanEq(m.tangents[5], 1, 1, 0, -1)); // authored, not normalized
  }

  SUBCASE("per vertex follows normalIndex") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1}));
    setF(g, "normalIndex", std::any(std::vector<int>{3, 3, 0, -1}));
    attachTangent(g, four);
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    REQUIRE(m.tangents.size() == 3);
    CHECK(tanEq(m.tangents[0], 1, 1, 0, -1));
    CHECK(tanEq(m.tangents[1], 1, 1, 0, -1));
    CHECK(tanEq(m.tangents[2], 1, 0, 0, 1));
  }

  SUBCASE("normalPerVertex FALSE: one tangent per face") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2, P3});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1, 0, 2, 3, -1}));
    setF(g, "normalPerVertex", std::any(false));
    attachTangent(g, four);
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    REQUIRE(m.tangents.size() == 6);
    for (int i = 0; i < 3; ++i) CHECK(tanEq(m.tangents[i], 1, 0, 0, 1));
    for (int i = 3; i < 6; ++i) CHECK(tanEq(m.tangents[i], 0, 1, 0, -1));
  }

  SUBCASE("a corner without a tangent drops the stream") {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2, P3});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1, 0, 2, 3, -1}));
    attachTangent(g, {four[0], four[1], four[2]}); // coord 3 has none
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK(!m.hasTangents);
    CHECK(m.tangents.empty());
    CHECK(m.hasNormals); // the rest of the mesh is unaffected
  }

  SUBCASE("non-indexed sets: TriangleSet takes one tangent per vertex") {
    auto g = createX3DNode("TriangleSet");
    attachCoord(g, {P0, P1, P2});
    attachTangent(g, {four[0], four[1], four[2]});
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    REQUIRE(m.tangents.size() == 3);
    CHECK(tanEq(m.tangents[1], 0, 1, 0, -1));
  }
}

TEST_CASE("IndexedFaceSet expands independent ColorRGBA indices at shared corners") {
  auto geometry = createX3DNode("IndexedFaceSet");
  attachCoord(geometry, {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}});
  setF(geometry, "coordIndex", std::vector<int>{0, 1, 2, -1, 0, 2, 3, -1});
  const SFColorRGBA red{1, 0, 0, 0.25f}, blue{0, 0, 1, 0.75f};
  attachColorRGBA(geometry, {red, blue});

  setF(geometry, "colorPerVertex", false);
  setF(geometry, "colorIndex", std::vector<int>{1, 0});
  const auto byFace = buildLocalMesh(geometry.get(), geo::builtinProjection());
  CHECK(byFace.colorsHaveAlpha);
  CHECK(byFace.colors == std::vector<SFColorRGBA>{blue, blue, blue, red, red, red});

  setF(geometry, "colorPerVertex", true);
  setF(geometry, "colorIndex", std::vector<int>{1, 0, 1, -1, 0, 0, 1, -1});
  const auto byCorner = buildLocalMesh(geometry.get(), geo::builtinProjection());
  CHECK(byCorner.colorsHaveAlpha);
  CHECK(byCorner.colors == std::vector<SFColorRGBA>{blue, red, blue, red, red, blue});
}

TEST_CASE("mesh builder attributes: per-face normals via normalIndex and face order") {
  // 13.3.6/prose/17: with normalPerVertex FALSE the Normal node's vectors are
  // applied per face exactly as colors are with colorPerVertex FALSE:
  // normalIndex non-empty -> one normal per face (prose/11, no negative
  // entries); empty -> face order (prose/12). Two faces: a quad (0 1 2 3 ->
  // 2 tris) and a tri (0 2 4).
  const SFVec3f P0{0, 0, 0}, P1{1, 0, 0}, P2{1, 1, 0}, P3{0, 1, 0}, P4{2, 0, 0};
  const SFVec3f NA{1, 0, 0}, NB{0, 1, 0}, NC{0, 0, 1};

  auto build = [&](const std::vector<int> &normalIndex) {
    auto g = createX3DNode("IndexedFaceSet");
    attachCoord(g, {P0, P1, P2, P3, P4});
    setF(g, "coordIndex", std::any(std::vector<int>{0, 1, 2, 3, -1, 0, 2, 4, -1}));
    attachNormal(g, {NA, NB, NC});
    setF(g, "normalPerVertex", std::any(false));
    if (!normalIndex.empty())
      setF(g, "normalIndex", std::any(normalIndex));
    return buildLocalMesh(g.get(), geo::builtinProjection());
  };

  SUBCASE("normalIndex selects one normal per face") {
    // face0 -> vector[1] (NB), face1 -> vector[2] (NC).
    MeshData m = build({1, 2});
    REQUIRE(m.normals.size() == 9); // quad expands to 2 tris (6) + tri (3).
    for (std::size_t c = 0; c < 6; ++c) CHECK((vecEq(m.normals[c], NB)));
    for (std::size_t c = 6; c < 9; ++c) CHECK((vecEq(m.normals[c], NC)));
  }

  SUBCASE("empty normalIndex applies normals in face order") {
    // face0 -> vector[0] (NA), face1 -> vector[1] (NB).
    MeshData m = build({});
    REQUIRE(m.normals.size() == 9);
    for (std::size_t c = 0; c < 6; ++c) CHECK((vecEq(m.normals[c], NA)));
    for (std::size_t c = 6; c < 9; ++c) CHECK((vecEq(m.normals[c], NB)));
  }
}

TEST_CASE("IndexedFaceSet empty normalIndex reuses coordIndex for per-vertex normals") {
  const SFVec3f P0{0, 0, 0}, P1{1, 0, 0}, P2{1, 1, 0};
  auto g = createX3DNode("IndexedFaceSet");
  attachCoord(g, {P0, P1, P2});
  setF(g, "coordIndex", std::any(std::vector<int>{2, 0, 1, -1}));
  const SFVec3f NA{1, 0, 0}, NB{0, 1, 0}, NC{0, 0, 1};
  attachNormal(g, {NA, NB, NC});
  setF(g, "normalPerVertex", std::any(true));
  // no normalIndex: corner k takes Normal[coordIndex[k]]
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  REQUIRE(m.normals.size() == 3);
  CHECK(vecEq(m.normals[0], NC)); // coordIndex 2
  CHECK(vecEq(m.normals[1], NA)); // coordIndex 0
  CHECK(vecEq(m.normals[2], NB)); // coordIndex 1
}
