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

std::shared_ptr<X3DNode> colors(int n) {
  auto col = createX3DNode("Color");
  std::vector<SFColor> c;
  for (int i = 0; i < n; ++i)
    c.push_back(SFColor{float(i) / float(n), 0.5f, 1.0f - float(i) / float(n)});
  setF(col, "color", std::any(c));
  return col;
}

std::shared_ptr<X3DNode> coord(const std::vector<SFVec3f> &p) {
  auto c = createX3DNode("Coordinate");
  setF(c, "point", std::any(p));
  return c;
}

std::vector<SFVec3f> zigzag(int n) {
  std::vector<SFVec3f> p;
  for (int i = 0; i < n; ++i) p.push_back(SFVec3f{float(i), float(i % 2), 0});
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
