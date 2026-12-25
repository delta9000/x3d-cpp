// mesh_builder_triangle_sets_test.cpp — the triangle and quad sets ignore
// colorPerVertex (§11.4.7-§11.4.15, §32.4.5, §32.4.6), and a TriangleFanSet or
// TriangleStripSet averages generated normals within each fan or strip
// (§11.4.13, §11.4.15).
#include "GeoFrame.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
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

namespace {

std::shared_ptr<X3DNode> colors(std::size_t n) {
  auto col = createX3DNode("Color");
  std::vector<SFColor> c;
  c.reserve(n);
  for (std::size_t i = 0; i < n; ++i)
    c.push_back(SFColor{float(i) / float(n), 0.5f, 1.0f - float(i) / float(n)});
  setF(col, "color", std::any(c));
  return col;
}

std::shared_ptr<X3DNode> coord(const std::vector<SFVec3f> &p) {
  auto c = createX3DNode("Coordinate");
  setF(c, "point", std::any(p));
  return c;
}

std::vector<SFVec3f> zigzag(std::size_t n) {
  std::vector<SFVec3f> p;
  p.reserve(n);
  for (std::size_t i = 0; i < n; ++i) p.push_back(SFVec3f{float(i), float(i % 2), 0});
  return p;
}

// The colour each corner carries is the colour of the coordinate it came from.
void checkPerVertex(const MeshData &m, int n) {
  REQUIRE((m.colors.size() == m.sourceCoordIndex.size()));
  for (std::size_t c = 0; c < m.colors.size(); ++c) {
    const auto i = static_cast<float>(m.sourceCoordIndex[c]);
    CHECK((std::fabs(m.colors[c].r - i / float(n)) < 1e-6f));
    CHECK((std::fabs(m.colors[c].b - (1.0f - i / float(n))) < 1e-6f));
  }
}

} // namespace

TEST_CASE("triangle sets: colorPerVertex FALSE still colours each vertex") {
  struct Case {
    const char *node;
    const char *topologyField;
    std::vector<int> topology;
  };
  const Case cases[] = {
      {"TriangleSet", nullptr, {}},
      {"IndexedTriangleSet", "index", {0, 1, 2, 2, 1, 3}},
      {"TriangleFanSet", "fanCount", {3, 4}},
      {"IndexedTriangleFanSet", "index", {0, 1, 2, 3, -1, 4, 5, 6}},
      {"TriangleStripSet", "stripCount", {4, 3}},
      {"IndexedTriangleStripSet", "index", {0, 1, 2, 3, -1, 4, 5, 6}},
      {"QuadSet", nullptr, {}},
      {"IndexedQuadSet", "index", {0, 1, 3, 2}},
  };
  for (const Case &k : cases) {
    CAPTURE(k.node);
    const std::string node = k.node;
    const int n = node == "QuadSet" ? 4 : (node == "TriangleSet" ? 6 : 7);
    auto g = createX3DNode(k.node);
    setF(g, "coord", std::any(coord(zigzag(n))));
    setF(g, "color", std::any(colors(n)));
    setF(g, "colorPerVertex", std::any(SFBool{false}));
    if (k.topologyField)
      setF(g, k.topologyField, std::any(k.topology));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    CHECK((!m.colors.empty()));
    checkPerVertex(m, n);
  }
}

namespace {

// The normal at each corner of the folded pair below: the two corners on the
// fold carry the mean of +Z and -Y, the others their own face's normal.
void checkFold(const MeshData &m, std::size_t from, std::size_t to) {
  const float h = std::sqrt(0.5f);
  for (std::size_t c = from; c < to; ++c) {
    const SFVec3f &p = m.positions[c];
    const SFVec3f &n = m.normals[c];
    CAPTURE(c);
    SFVec3f want{0, 0, 1};
    if (p.y == 0 && p.z == 0)
      want = SFVec3f{0, -h, h};          // on the fold: both faces
    else if (p.z < 0)
      want = SFVec3f{0, -1, 0};          // only the face in the XZ plane
    CHECK((std::fabs(n.x - want.x) < 1e-6f));
    CHECK((std::fabs(n.y - want.y) < 1e-6f));
    CHECK((std::fabs(n.z - want.z) < 1e-6f));
  }
}

} // namespace

TEST_CASE("triangle sets: a fan or strip averages generated normals within it") {
  // Two triangles folded along the edge from (0,0,0) to (1,0,0): one in the
  // XY plane facing +Z, one in the XZ plane facing -Y.
  SUBCASE("TriangleFanSet") {
    // Fan triangles (v0,v1,v2) facing -Y and (v0,v2,v3) facing +Z.
    auto g = createX3DNode("TriangleFanSet");
    setF(g, "coord", std::any(coord({{0, 0, 0}, {0, 0, -1}, {1, 0, 0}, {0, 1, 0}})));
    setF(g, "fanCount", std::any(std::vector<int>{4}));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    REQUIRE((m.normals.size() == 6));
    checkFold(m, 0, 6);
  }

  SUBCASE("TriangleStripSet averages within a strip, not across strips") {
    // Strip triangles (v0,v1,v2) facing +Z and (v2,v1,v3) facing -Y. The
    // second strip repeats the first triangle's points: it is one triangle, so
    // its normal stays +Z even where the first strip's is averaged.
    auto g = createX3DNode("TriangleStripSet");
    setF(g, "coord", std::any(coord({{0, 1, 0}, {0, 0, 0}, {1, 0, 0}, {0, 0, -1},
                                     {0, 1, 0}, {0, 0, 0}, {1, 0, 0}})));
    setF(g, "stripCount", std::any(std::vector<int>{4, 3}));
    MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    REQUIRE((m.normals.size() == 9));
    checkFold(m, 0, 6);
    for (std::size_t c = 6; c < 9; ++c)
      CHECK((std::fabs(m.normals[c].z - 1.0f) < 1e-6f));
  }
}

namespace {

SFVec3f triNormal(const MeshData &m, std::size_t t) {
  const SFVec3f &a = m.positions[3 * t], &b = m.positions[3 * t + 1],
                &c = m.positions[3 * t + 2];
  const SFVec3f u{b.x - a.x, b.y - a.y, b.z - a.z}, v{c.x - a.x, c.y - a.y, c.z - a.z};
  return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}

} // namespace

TEST_CASE("quad sets: a concave quad splits along the diagonal inside it") {
  // §32.4.6: corners (0,0) (1,1) (0,3) (3,0) wind clockwise seen from +Z with a
  // reflex corner at (1,1); splitting from the first corner put one triangle
  // outside, facing away.
  auto g = createX3DNode("QuadSet");
  setF(g, "coord", std::any(coord({{0, 0, 0}, {1, 1, 0}, {0, 3, 0}, {3, 0, 0}})));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  REQUIRE((m.positions.size() == 6));
  float area = 0;
  for (std::size_t t = 0; t < 2; ++t) {
    const SFVec3f n = triNormal(m, t);
    CHECK((n.z < 0.0f));                      // both face the quad's front, -Z
    area += -n.z / 2;
  }
  CHECK((std::fabs(area - 3.0f) < 1e-5f));    // and cover it once
}

TEST_CASE("quad sets: an IndexedQuadSet quad weighs once in a vertex's average") {
  // §32.4.5: vertex 0 is the first corner of the +Z quad (in both its
  // triangles) and the second corner of the -Y quad (in one of them).
  auto g = createX3DNode("IndexedQuadSet");
  setF(g, "coord", std::any(coord({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                                   {0, 0, 1}, {1, 0, 1}})));
  setF(g, "index", std::any(std::vector<int>{0, 1, 2, 3, 4, 0, 1, 5}));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  REQUIRE((m.normals.size() == 12));
  const float h = std::sqrt(0.5f);
  for (std::size_t c = 0; c < m.normals.size(); ++c) {
    if (m.sourceCoordIndex[c] != 0)
      continue;
    CHECK((std::fabs(m.normals[c].x) < 1e-5f));
    CHECK((std::fabs(m.normals[c].y + h) < 1e-5f));
    CHECK((std::fabs(m.normals[c].z - h) < 1e-5f));
  }
}

TEST_CASE("triangle sets: authored normals go to the triangles with normalPerVertex FALSE") {
  struct Case {
    const char *node;
    const char *topologyField;
    std::vector<int> topology;
    std::vector<int> normal; // of each triangle drawn
  };
  const Case cases[] = {
      {"TriangleSet", nullptr, {}, {0, 1}},
      {"IndexedTriangleSet", "index", {0, 1, 2, 2, 1, 3}, {0, 1}},
      {"TriangleFanSet", "fanCount", {4, 3}, {0, 1, 2}},
      {"IndexedTriangleFanSet", "index", {0, 1, 2, 3, -1, 4, 5, 6}, {0, 1, 2}},
      {"TriangleStripSet", "stripCount", {4, 3}, {0, 1, 2}},
      {"IndexedTriangleStripSet", "index", {0, 1, 2, 3, -1, 4, 5, 6}, {0, 1, 2}},
      // A triangle that names a missing coordinate is not drawn and keeps its normal.
      {"IndexedTriangleStripSet", "index", {99, 1, 2, 3, -1, 4, 5, 6}, {1, 2}},
      {"IndexedTriangleFanSet", "index", {0, 1, 2, 99, -1, 4, 5, 6}, {0, 2}},
  };
  std::vector<SFVec3f> normals;
  std::vector<SFVec4f> tangents; // chosen as the normals are
  for (int i = 0; i < 7; ++i) { // told apart by x
    normals.push_back({float(i), 0, 1});
    tangents.push_back({float(i), 1, 0, 1});
  }
  for (const Case &k : cases) {
    CAPTURE(k.node);
    CAPTURE(k.topology);
    auto g = createX3DNode(k.node);
    auto normal = createX3DNode("Normal");
    setF(normal, "vector", std::any(normals));
    setF(g, "coord", std::any(coord(zigzag(std::string(k.node) == "TriangleSet" ? 6 : 7))));
    setF(g, "normal", std::any(normal));
    auto tangent = createX3DNode("Tangent");
    setF(tangent, "vector", std::any(tangents));
    setF(g, "tangent", std::any(tangent));
    setF(g, "normalPerVertex", std::any(SFBool{false}));
    if (k.topologyField) setF(g, k.topologyField, std::any(k.topology));
    const MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
    REQUIRE((m.normals.size() == k.normal.size() * 3));
    REQUIRE((m.tangents.size() == m.normals.size()));
    for (std::size_t c = 0; c < m.normals.size(); ++c) {
      CHECK((m.normals[c] == normals[k.normal[c / 3]]));
      CHECK((m.tangents[c] == tangents[k.normal[c / 3]]));
    }
  }
}

TEST_CASE("quad sets: a Normal node supplies one vector for each vertex or each quad") {
  // §11.3.2; §32.4.5 and §32.4.6 set only colorPerVertex aside.
  const std::vector<SFVec3f> vectors{{0, 0, 1}, {0, 1, 0}, {1, 0, 0}, {0, -1, 0},
                                     {0, 0, -1}, {-1, 0, 0}, {1, 1, 0}, {0, 1, 1}};
  std::vector<SFVec4f> tangents; // chosen as the normals are
  for (int i = 0; i < 8; ++i) tangents.push_back({float(i), 1, 0, 1});
  for (const std::string type : {"QuadSet", "IndexedQuadSet"}) {
    for (const bool perVertex : {true, false}) {
      CAPTURE(type);
      CAPTURE(perVertex);
      auto g = createX3DNode(type);
      setF(g, "coord", std::any(coord({{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                                       {2, 0, 0}, {3, 0, 0}, {3, 1, 0}, {2, 1, 0}})));
      if (type == "IndexedQuadSet")
        setF(g, "index", std::any(std::vector<int>{6, 7, 4, 5, 2, 3, 0, 1}));
      auto normal = createX3DNode("Normal");
      setF(normal, "vector", std::any(vectors));
      setF(g, "normal", std::any(normal));
      auto tangent = createX3DNode("Tangent");
      setF(tangent, "vector", std::any(tangents));
      setF(g, "tangent", std::any(tangent));
      setF(g, "normalPerVertex", std::any(perVertex));

      const MeshData mesh = buildLocalMesh(g.get(), geo::builtinProjection());
      REQUIRE(mesh.normals.size() == 12);
      REQUIRE(mesh.tangents.size() == 12);
      for (std::size_t corner = 0; corner < mesh.normals.size(); ++corner) {
        const std::size_t source = perVertex ? mesh.sourceCoordIndex.at(corner) : corner / 6;
        CHECK(mesh.sourceNormalIndex.at(corner) == source);
        CHECK(mesh.normals[corner] == vectors.at(source));
        CHECK(mesh.tangents[corner] == tangents.at(source));
      }
    }
  }
}

TEST_CASE("quad sets: QuadSet normals stay per face with normalPerVertex TRUE") {
  // §32.4.6: a non-planar QuadSet quad keeps one normal per triangle face.
  auto g = createX3DNode("QuadSet");
  setF(g, "coord", std::any(coord({{0, 0, 0}, {1, 0, 0}, {1, 1, 1}, {0, 1, 0}})));
  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  REQUIRE((m.normals.size() == 6));
  for (std::size_t t = 0; t < 2; ++t) {
    const SFVec3f n = triNormal(m, t);
    const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
    for (std::size_t c = 3 * t; c < 3 * t + 3; ++c)
      CHECK((std::fabs(m.normals[c].x - n.x / len) + std::fabs(m.normals[c].y - n.y / len) +
                 std::fabs(m.normals[c].z - n.z / len) < 1e-5f));
  }
}
