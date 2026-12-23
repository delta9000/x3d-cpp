// Mesh building at the edges of its input: tiny and distant coordinates, straight
// spines, repeated corners, NURBS poles, crowded vertices and hostile sizes.
#include "GeoFrame.hpp"
#include "GeometryBounds.hpp"
#include "MeshBuilder.hpp"
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <memory>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;
using NodePtr = std::shared_ptr<X3DNode>;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kHalf = 0.70710678118654752; // weight of a quarter circle's middle point

MeshData meshOf(const NodePtr &node) { return buildLocalMesh(node.get(), geo::builtinProjection()); }

NodePtr coordinate(MFVec3f points) {
  auto node = createX3DNode("Coordinate");
  setF(node, "point", std::any(std::move(points)));
  return node;
}

double dot(const SFVec3f &a, const SFVec3f &b) {
  return double(a.x) * b.x + double(a.y) * b.y + double(a.z) * b.z;
}

// Signed area of the ear-clipped triangles in the polygon's XY plane, and the
// smallest of them.
std::pair<double, double> clippedArea(const std::vector<SFVec3f> &ring) {
  double total = 0, least = 0;
  for (const auto &t : mesh_detail::earClipPolygon(ring)) {
    const auto &a = ring[t[0]], &b = ring[t[1]], &c = ring[t[2]];
    const double area = ((double(b.x) - a.x) * (double(c.y) - a.y) -
                         (double(b.y) - a.y) * (double(c.x) - a.x)) / 2;
    total += area;
    least = std::min(least, area);
  }
  return {total, least};
}

const MFDouble kCircleWeights{1, kHalf, 1, kHalf, 1, kHalf, 1, kHalf, 1};
const MFDouble kCircleKnots{0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 4};

// Premultiplied control points of the unit circle.
std::vector<SFVec2d> circlePoints() {
  const double k = kHalf;
  return {{1, 0}, {k, k}, {0, 1}, {-k, k}, {-1, 0}, {-k, -k}, {0, -1}, {k, -k}, {1, 0}};
}

} // namespace

TEST_CASE("a straight Extrusion spine at a slant keeps one section frame") {
  // The points lie on a line only to within float rounding.
  for (const double step : {0.1, 0.7, 3.0, 50.0}) {
    CAPTURE(step);
    MFVec3f spine;
    for (int i = 0; i <= 20; ++i)
      spine.push_back({float(step * 0.7 * i), float(step * 0.3 * i), float(step * 1.1 * i)});
    auto node = createX3DNode("Extrusion");
    setF(node, "spine", std::any(spine));
    const auto mesh = meshOf(node);
    REQUIRE(mesh.latticeIndex.size() == mesh.positions.size());
    const auto first = SFVec3f{mesh.positions[0].x - spine[0].x, mesh.positions[0].y - spine[0].y,
                               mesh.positions[0].z - spine[0].z};
    double worst = 0;
    for (std::size_t c = 0; c < mesh.positions.size(); ++c) {
      if (mesh.latticeIndex[c] % 5 != 0) continue; // the section's first corner
      const auto &p = mesh.positions[c], &s = spine[mesh.latticeIndex[c] / 5];
      worst = std::max({worst, std::fabs(double(p.x) - s.x - first.x),
                        std::fabs(double(p.y) - s.y - first.y),
                        std::fabs(double(p.z) - s.z - first.z)});
    }
    CHECK(worst < 1e-6 * std::max(1.0, step * 20));
  }
}

TEST_CASE("a bent Extrusion has the same shape at every scale") {
  const auto build = [](double scale) {
    MFVec3f spine;
    for (int i = 0; i <= 16; ++i)
      spine.push_back({float(scale * std::cos(i * kPi / 32)), float(scale * std::sin(i * kPi / 32)), 0});
    MFVec2f section;
    for (const auto &[x, z] : {std::pair{.1, .05}, {.1, -.05}, {-.1, -.05}, {-.1, .05}, {.1, .05}})
      section.push_back({float(scale * x), float(scale * z)});
    auto node = createX3DNode("Extrusion");
    setF(node, "spine", std::any(spine));
    setF(node, "crossSection", std::any(section));
    // By lattice vertex: rounding picks the diagonal of a planar side quad.
    const auto mesh = meshOf(node);
    std::vector<SFVec3d> lattice(spine.size() * section.size());
    for (std::size_t c = 0; c < mesh.positions.size(); ++c) {
      const auto &p = mesh.positions[c];
      lattice[mesh.latticeIndex[c]] = {p.x / scale, p.y / scale, p.z / scale};
    }
    return lattice;
  };
  const auto metre = build(1);
  for (const double scale : {1e-6, 1e-3, 1e3}) {
    CAPTURE(scale);
    const auto scaled = build(scale);
    double worst = 0;
    for (std::size_t i = 0; i < scaled.size(); ++i)
      worst = std::max({worst, std::fabs(scaled[i].x - metre[i].x),
                        std::fabs(scaled[i].y - metre[i].y), std::fabs(scaled[i].z - metre[i].z)});
    CHECK(worst < 1e-5);
  }
}

TEST_CASE("an Extrusion with an authored empty spine or crossSection draws nothing") {
  auto noSpine = createX3DNode("Extrusion");
  setF(noSpine, "spine", std::any(MFVec3f{}));
  CHECK(meshOf(noSpine).positions.empty());
  auto noSection = createX3DNode("Extrusion");
  setF(noSection, "crossSection", std::any(MFVec2f{}));
  CHECK(meshOf(noSection).positions.empty());
  CHECK_FALSE(meshOf(createX3DNode("Extrusion")).positions.empty()); // the field defaults
}

TEST_CASE("a concave face with a bridged hole or repeated corners is covered") {
  // A 4 x 4 square whose ring walks a bridge to a 2 x 2 hole and back.
  const auto bridged = clippedArea({{0, 0, 0}, {4, 0, 0}, {4, 4, 0}, {0, 4, 0}, {0, 0, 0},
                                    {1, 1, 0}, {1, 3, 0}, {3, 3, 0}, {3, 1, 0}, {1, 1, 0}});
  CHECK(bridged.first == doctest::Approx(12));
  CHECK(bridged.second >= 0);
  // A U with corners authored twice.
  const auto repeated = clippedArea({{0, 0, 0}, {2, 0, 0}, {2, 0, 0}, {4, 0, 0}, {4, 4, 0},
                                     {3, 4, 0}, {3, 1, 0}, {3, 1, 0}, {1, 1, 0}, {1, 4, 0},
                                     {0, 4, 0}, {0, 0, 0}});
  CHECK(repeated.first == doctest::Approx(10));
  CHECK(repeated.second >= 0);
}

TEST_CASE("a concave face far from the origin or very small is covered") {
  const std::vector<SFVec2d> u{{0, 0}, {4, 0}, {4, 4}, {3, 4}, {3, 1}, {1, 1}, {1, 4}, {0, 4}};
  for (const auto &place : {std::pair{500000.0, 1.0}, {0.0, 1e-12}}) {
    const double offset = place.first, scale = place.second; // not a structured binding: clang 14 cannot capture them
    CAPTURE(scale);
    std::vector<SFVec3f> ring;
    for (const auto &p : u)
      ring.push_back({float(offset + p.x * scale), float(offset + p.y * scale), float(offset)});
    CHECK(clippedArea(ring).first / (scale * scale) == doctest::Approx(10));
  }
}

TEST_CASE("a NurbsPatchSurface sphere has outward normals at its poles") {
  const double ringX[] = {0, 1, 1, 1, 0}, ringZ[] = {-1, -1, 0, 1, 1};
  const double ringWeight[] = {1, kHalf, 1, kHalf, 1};
  MFVec3f points;
  MFDouble weights;
  const auto circle = circlePoints();
  for (int j = 0; j < 5; ++j)
    for (int i = 0; i < 9; ++i) {
      const double w = ringWeight[j] * kCircleWeights[i];
      weights.push_back(w);
      points.push_back({float(circle[i].x * ringX[j] * ringWeight[j]),
                        float(circle[i].y * ringX[j] * ringWeight[j]), float(ringZ[j] * w)});
    }
  auto node = createX3DNode("NurbsPatchSurface");
  setF(node, "controlPoint", std::any(coordinate(points)));
  setF(node, "weight", std::any(weights));
  setF(node, "uDimension", std::any(SFInt32{9}));
  setF(node, "vDimension", std::any(SFInt32{5}));
  setF(node, "uKnot", std::any(kCircleKnots));
  setF(node, "vKnot", std::any(MFDouble{0, 0, 0, 1, 1, 2, 2, 2}));
  const auto mesh = meshOf(node);
  REQUIRE_FALSE(mesh.positions.empty());
  double worst = 1;
  for (std::size_t i = 0; i < mesh.positions.size(); ++i)
    worst = std::min(worst, dot(mesh.positions[i], mesh.normals[i]));
  CHECK(worst > 0.9999);
}

TEST_CASE("a NurbsSwungSurface sphere has exact normals at its poles and seam") {
  auto profile = createX3DNode("NurbsCurve2D");
  setF(profile, "controlPoint",
       std::any(std::vector<SFVec2d>{{0, -1}, {kHalf, -kHalf}, {1, 0}, {kHalf, kHalf}, {0, 1}}));
  setF(profile, "weight", std::any(MFDouble{1, kHalf, 1, kHalf, 1}));
  setF(profile, "knot", std::any(MFDouble{0, 0, 0, 1, 1, 2, 2, 2}));
  setF(profile, "tessellation", std::any(SFInt32{8}));
  auto circle = createX3DNode("NurbsCurve2D");
  setF(circle, "controlPoint", std::any(circlePoints()));
  setF(circle, "weight", std::any(kCircleWeights));
  setF(circle, "knot", std::any(kCircleKnots));
  setF(circle, "tessellation", std::any(SFInt32{8}));
  auto node = createX3DNode("NurbsSwungSurface");
  setF(node, "profileCurve", std::any(profile));
  setF(node, "trajectoryCurve", std::any(circle));
  const auto mesh = meshOf(node);
  REQUIRE_FALSE(mesh.positions.empty());
  const double side = dot(mesh.positions[0], mesh.normals[0]) > 0 ? 1 : -1;
  double worst = 1;
  for (std::size_t i = 0; i < mesh.positions.size(); ++i)
    worst = std::min(worst, side * dot(mesh.positions[i], mesh.normals[i]));
  CHECK(worst > 0.9999);
}

TEST_CASE("a NURBS order past the limit draws nothing and work stays bounded") {
  const auto curveOf = [](int order) {
    MFVec3f points;
    for (int i = 0; i < order; ++i) points.push_back({float(i), float(i % 2), 0});
    auto node = createX3DNode("NurbsCurve");
    setF(node, "controlPoint", std::any(coordinate(points)));
    setF(node, "order", std::any(SFInt32{order}));
    return meshOf(node);
  };
  CHECK_FALSE(curveOf(nurbs::detail::kMaxOrder).positions.empty());
  CHECK(curveOf(nurbs::detail::kMaxOrder + 1).positions.empty());

  int u = 1024, v = 1024;
  nurbs::fitSurfaceWork(u, v, 16); // a bicubic patch keeps the finest grid
  CHECK(u == 1024);
  CHECK(v == 1024);
  nurbs::fitSurfaceWork(u, v, 128.0 * 128.0);
  CHECK(u == v);
  CHECK(u < 256);
  CHECK((u + 1.0) * (v + 1.0) * 128 * 128 <= 1.1 * nurbs::kMaxSurfaceWork);
}

TEST_CASE("a vertex shared by thousands of triangles smooths by direction") {
  constexpr int kSides = 6000;
  MFVec3f points{{0, 1, 0}};
  for (int i = 0; i < kSides; ++i)
    points.push_back({float(std::sin(2 * kPi * i / kSides)), 0, float(std::cos(2 * kPi * i / kSides))});
  MFInt32 triangles, faces;
  for (int i = 0; i < kSides; ++i) {
    const int next = (i + 1) % kSides + 1;
    triangles.insert(triangles.end(), {0, i + 1, next});
    faces.insert(faces.end(), {0, i + 1, next, -1});
  }
  auto set = createX3DNode("IndexedTriangleSet");
  setF(set, "coord", std::any(coordinate(points)));
  setF(set, "index", std::any(triangles));
  const auto averaged = meshOf(set);
  REQUIRE(averaged.normals.size() == triangles.size());
  CHECK(averaged.normals[0].y > 0.9999f); // the tip averages every side

  for (const bool convex : {true, false}) {
    CAPTURE(convex);
    auto cone = createX3DNode("IndexedFaceSet");
    setF(cone, "coord", std::any(coordinate(points)));
    setF(cone, "coordIndex", std::any(faces));
    setF(cone, "creaseAngle", std::any(0.5f));
    setF(cone, "convex", std::any(convex));
    const auto creased = meshOf(cone);
    REQUIRE(creased.normals.size() == triangles.size());
    double worst = 1;
    for (std::size_t c = 0; c < creased.normals.size(); c += 3) {
      const auto flat = mesh_detail::faceNormal(creased.positions[c], creased.positions[c + 1],
                                                creased.positions[c + 2]);
      worst = std::min(worst, dot(creased.normals[c], flat));
    }
    // The sides within the crease lie evenly about each one, to a group's width.
    CHECK(worst > std::cos(0.15));
    CHECK(creased.normals[0].y < 0.8f);
  }
}

TEST_CASE("texture coordinate sets and vertex attributes past the limit are ignored") {
  auto uv = createX3DNode("TextureCoordinate");
  setF(uv, "point", std::any(MFVec2f{{0, 0}, {1, 0}, {0, 1}}));
  auto multi = createX3DNode("MultiTextureCoordinate");
  setF(multi, "texCoord", std::any(std::vector<NodePtr>(500, uv)));
  auto attribute = createX3DNode("FloatVertexAttribute");
  setF(attribute, "value", std::any(MFFloat(12, 1.0f)));
  auto node = createX3DNode("TriangleSet");
  setF(node, "coord", std::any(coordinate({{0, 0, 0}, {1, 0, 0}, {0, 1, 0}})));
  setF(node, "texCoord", std::any(multi));
  setF(node, "attrib", std::any(std::vector<NodePtr>(500, attribute)));
  const auto mesh = meshOf(node);
  CHECK(mesh.positions.size() == 3);
  CHECK(mesh.texcoordSets.size() == 32);
  CHECK(mesh.vertexAttributes.size() == 32);
}

TEST_CASE("a negative primitive size reads as its magnitude") {
  const auto check = [](const char *type, const char *field, const std::any &negative) {
    CAPTURE(type);
    auto node = createX3DNode(type);
    setF(node, field, negative);
    const auto mesh = meshOf(node);
    const auto box = localGeometryBounds(node.get(), geo::builtinProjection());
    CHECK(box.min.x < box.max.x);
    CHECK(box.min.y < box.max.y);
    REQUIRE_FALSE(mesh.positions.empty());
    bool inside = true, outward = true;
    for (std::size_t i = 0; i < mesh.positions.size(); i += 3) {
      const auto &p = mesh.positions[i];
      inside = inside && p.x >= box.min.x - 1e-5f && p.x <= box.max.x + 1e-5f &&
               p.y >= box.min.y - 1e-5f && p.y <= box.max.y + 1e-5f;
      outward = outward && dot(mesh.normals[i], mesh_detail::faceNormal(p, mesh.positions[i + 1],
                                                                       mesh.positions[i + 2])) > 0;
    }
    CHECK(inside);
    CHECK(outward);
  };
  check("Box", "size", std::any(SFVec3f{-1, 2, 3}));
  check("Sphere", "radius", std::any(-2.0f));
  check("Cone", "height", std::any(-2.0f));
  check("Cylinder", "radius", std::any(-2.0f));
  check("Rectangle2D", "size", std::any(SFVec2f{-1, 2}));
}
