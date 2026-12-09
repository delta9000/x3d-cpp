// The eight Geometry2D (§14) nodes: extraction into the XY plane (z=0) and
// exact local bounds. Per node: topology, vertex-count sanity, bounds, and a
// degenerate case.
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
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;
using x3d::test::feq;

static std::vector<SFVec2f> v2(std::initializer_list<SFVec2f> l) {
  return std::vector<SFVec2f>(l);
}

// local-bounds + mesh checks are separate so failures point at one node
TEST_CASE("geom2d_recognized") {
  for (const char *t :
       {"Arc2D", "ArcClose2D", "Circle2D", "Disk2D", "Polyline2D",
        "Polypoint2D", "Rectangle2D", "TriangleSet2D"})
    CHECK(recognizedGeometryType(t));
}

TEST_CASE("geom2d_arc2d") {
  auto a = createX3DNode("Arc2D");
  setF(a, "radius", std::any(2.0f)); // startAngle 0, endAngle pi/2
  bool rec = false;
  MeshData m = buildLocalMesh(a.get(), geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK(rec);
  CHECK(m.topology == Topology::Lines);
  CHECK(m.solid == false);
  CHECK(m.positions.size() == 2 * 16); // ceil((pi/2)/step) = 16 chords.
  CHECK(m.positions.size() % 2 == 0);
  for (const auto &p : m.positions) {
    CHECK(feq(p.z, 0.0f));
    CHECK(feq(std::sqrt(p.x * p.x + p.y * p.y), 2.0f)); // on the radius.
  }
  CHECK(m.texcoords.empty()); // lines carry no texcoords.

  Aabb b = localGeometryBounds(a.get(), geo::builtinProjection());
  CHECK(!b.empty);
  CHECK((feq(b.min.x, 0) && feq(b.min.y, 0) && feq(b.max.x, 2) && feq(b.max.y, 2)));

  // §14.3.1: equal startAngle and endAngle specify a circle.
  auto d = createX3DNode("Arc2D");
  setF(d, "startAngle", std::any(1.0f));
  setF(d, "endAngle", std::any(1.0f));
  MeshData dm = buildLocalMesh(d.get(), geo::builtinProjection());
  auto full = createX3DNode("Circle2D");
  CHECK(dm.positions.size() == buildLocalMesh(full.get(), geo::builtinProjection()).positions.size());
  Aabb db = localGeometryBounds(d.get(), geo::builtinProjection());
  CHECK(!db.empty);
  CHECK((feq(db.min.x, -1) && feq(db.min.y, -1) && feq(db.max.x, 1) && feq(db.max.y, 1)));

  // Untrusted angles far outside [-2π, 2π]: adding 2π to -6e38 (or -inf) never
  // made progress, so building the sweep hung. It now ends with a sweep in [0, 2π].
  for (const auto &[a0, a1] : {std::pair{3e38f, -3e38f}, std::pair{1e20f, 0.0f},
                               std::pair{0.0f, -1e30f}}) {
    const float sweep = geombounds::geom2DArcSweep(a0, a1);
    CHECK((sweep >= 0.0f && sweep <= 2.0f * geombounds::kGeom2DPi));
    auto h = createX3DNode("ArcClose2D");
    setF(h, "startAngle", std::any(a0));
    setF(h, "endAngle", std::any(a1));
    CHECK(!buildLocalMesh(h.get(), geo::builtinProjection()).positions.empty());
  }
}

TEST_CASE("geom2d_circle2d") {
  auto c = createX3DNode("Circle2D");
  setF(c, "radius", std::any(3.0f));
  MeshData m = buildLocalMesh(c.get(), geo::builtinProjection());
  CHECK(m.topology == Topology::Lines);
  CHECK(m.solid == false);
  CHECK(m.positions.size() == 2 * 64); // full circle -> 64 chords.

  Aabb b = localGeometryBounds(c.get(), geo::builtinProjection());
  CHECK((feq(b.min.x, -3) && feq(b.max.x, 3) && feq(b.min.y, -3) && feq(b.max.y, 3)));

  auto z = createX3DNode("Circle2D"); // radius 0 -> empty.
  setF(z, "radius", std::any(0.0f));
  CHECK(buildLocalMesh(z.get(), geo::builtinProjection()).positions.empty());
  CHECK(localGeometryBounds(z.get(), geo::builtinProjection()).empty);
}

TEST_CASE("geom2d_polyline2d") {
  auto p = createX3DNode("Polyline2D");
  setF(p, "lineSegments", std::any(v2({{0, 0}, {1, 0}, {1, 1}})));
  MeshData m = buildLocalMesh(p.get(), geo::builtinProjection());
  CHECK(m.topology == Topology::Lines);
  CHECK(m.solid == false);
  CHECK(m.positions.size() == 4); // 2 segments as endpoint pairs.
  CHECK(m.indices.size() == 4);

  Aabb b = localGeometryBounds(p.get(), geo::builtinProjection());
  CHECK((feq(b.min.x, 0) && feq(b.max.x, 1) && feq(b.max.y, 1)));

  auto one = createX3DNode("Polyline2D"); // single point -> no segment.
  setF(one, "lineSegments", std::any(v2({{2, 2}})));
  CHECK(buildLocalMesh(one.get(), geo::builtinProjection()).positions.empty());
  CHECK(localGeometryBounds(one.get(), geo::builtinProjection()).empty == false); // a point is a valid bound.
}

TEST_CASE("geom2d_polypoint2d") {
  auto p = createX3DNode("Polypoint2D");
  setF(p, "point", std::any(v2({{0, 0}, {2, 1}})));
  MeshData m = buildLocalMesh(p.get(), geo::builtinProjection());
  CHECK(m.topology == Topology::Points);
  CHECK(m.solid == false);
  CHECK(m.positions.size() == 2);
  CHECK(m.indices.size() == 2);

  Aabb b = localGeometryBounds(p.get(), geo::builtinProjection());
  CHECK((feq(b.min.x, 0) && feq(b.max.x, 2) && feq(b.max.y, 1)));

  auto e = createX3DNode("Polypoint2D"); // empty point array -> empty.
  CHECK(buildLocalMesh(e.get(), geo::builtinProjection()).positions.empty());
  CHECK(localGeometryBounds(e.get(), geo::builtinProjection()).empty);
}

TEST_CASE("geom2d_rectangle2d") {
  auto r = createX3DNode("Rectangle2D");
  setF(r, "size", std::any(SFVec2f{2.0f, 4.0f}));
  setF(r, "solid", std::any(true));
  MeshData m = buildLocalMesh(r.get(), geo::builtinProjection());
  CHECK(m.topology == Topology::Triangles);
  CHECK(m.solid == true); // carried from the field.
  CHECK(m.positions.size() == 6); // 2 triangles.
  CHECK(m.indices.size() == 6);
  CHECK(m.hasNormals);
  for (const auto &n : m.normals)
    CHECK((feq(n.x, 0) && feq(n.y, 0) && feq(n.z, 1)));
  CHECK(m.hasNormals);
  CHECK(m.texcoords.size() == 6); // bounding square -> [0,1].

  Aabb b = localGeometryBounds(r.get(), geo::builtinProjection());
  CHECK((feq(b.min.x, -1) && feq(b.max.x, 1) && feq(b.min.y, -2) && feq(b.max.y, 2)));

  // Degenerate: zero-size rectangle still yields 2 coplanar (zero-area) tris.
  auto z = createX3DNode("Rectangle2D");
  setF(z, "size", std::any(SFVec2f{0.0f, 0.0f}));
  MeshData zm = buildLocalMesh(z.get(), geo::builtinProjection());
  CHECK(zm.positions.size() == 6);
}

TEST_CASE("geom2d_triangleset2d") {
  auto t = createX3DNode("TriangleSet2D");
  setF(t, "vertices", std::any(v2({{0, 0}, {1, 0}, {0, 1}, {5, 5}, {6, 5}, {5, 6}})));
  MeshData m = buildLocalMesh(t.get(), geo::builtinProjection());
  CHECK(m.topology == Topology::Triangles);
  CHECK(m.positions.size() == 6); // 2 triangles.
  CHECK(m.hasNormals);
  CHECK(m.texcoords.size() == 6); // default from the bbox.
  for (const auto &n : m.normals)
    CHECK((feq(n.z, 1)));

  Aabb b = localGeometryBounds(t.get(), geo::builtinProjection());
  CHECK((feq(b.min.x, 0) && feq(b.max.x, 6) && feq(b.min.y, 0) && feq(b.max.y, 6)));

  // Degenerate: fewer than 3 vertices -> no triangle.
  auto d = createX3DNode("TriangleSet2D");
  setF(d, "vertices", std::any(v2({{0, 0}, {1, 1}})));
  CHECK(buildLocalMesh(d.get(), geo::builtinProjection()).positions.empty());
}

TEST_CASE("geom2d_disk2d") {
  // Solid fan (innerRadius 0).
  auto d = createX3DNode("Disk2D");
  setF(d, "outerRadius", std::any(2.0f));
  MeshData m = buildLocalMesh(d.get(), geo::builtinProjection());
  CHECK(m.topology == Topology::Triangles);
  CHECK(m.solid == false); // X3DGeometry2D solid default.
  CHECK(m.positions.size() == 64 * 3); // 64 fan triangles.
  CHECK(m.texcoords.size() == m.positions.size());
  for (const auto &n : m.normals)
    CHECK((feq(n.z, 1)));

  Aabb b = localGeometryBounds(d.get(), geo::builtinProjection());
  CHECK((feq(b.min.x, -2) && feq(b.max.x, 2) && feq(b.min.y, -2) && feq(b.max.y, 2)));

  // Annulus (innerRadius > 0).
  auto a = createX3DNode("Disk2D");
  setF(a, "outerRadius", std::any(2.0f));
  setF(a, "innerRadius", std::any(1.0f));
  MeshData am = buildLocalMesh(a.get(), geo::builtinProjection());
  CHECK(am.positions.size() == 64 * 2 * 3); // 128 quad triangles.
  Aabb ab = localGeometryBounds(a.get(), geo::builtinProjection());
  CHECK((feq(ab.min.x, -2) && feq(ab.max.x, 2)));

  // innerRadius == outerRadius -> a circle LINE.
  auto c = createX3DNode("Disk2D");
  setF(c, "outerRadius", std::any(2.0f));
  setF(c, "innerRadius", std::any(2.0f));
  MeshData cm = buildLocalMesh(c.get(), geo::builtinProjection());
  CHECK(cm.topology == Topology::Lines);
  CHECK(cm.positions.size() == 2 * 64);

  // Even the thinnest representable annulus remains surface geometry.
  setF(c, "innerRadius", std::any(std::nextafter(2.0f, 0.0f)));
  const MeshData thin = buildLocalMesh(c.get(), geo::builtinProjection());
  CHECK(thin.topology == Topology::Triangles);
  CHECK(thin.positions.size() == 64 * 2 * 3);

  // Degenerate: outerRadius 0 -> empty.
  auto z = createX3DNode("Disk2D");
  setF(z, "outerRadius", std::any(0.0f));
  CHECK(buildLocalMesh(z.get(), geo::builtinProjection()).positions.empty());
  CHECK(localGeometryBounds(z.get(), geo::builtinProjection()).empty);
}

TEST_CASE("geom2d_arcclose2d") {
  // PIE (default): fan from the centre over the arc.
  auto p = createX3DNode("ArcClose2D"); // radius 1, 0..pi/2.
  MeshData pm = buildLocalMesh(p.get(), geo::builtinProjection());
  CHECK(pm.topology == Topology::Triangles);
  CHECK(pm.positions.size() == 16 * 3); // 16 pie triangles.
  CHECK(pm.hasNormals);
  Aabb pb = localGeometryBounds(p.get(), geo::builtinProjection());
  CHECK((feq(pb.min.x, 0) && feq(pb.min.y, 0) && feq(pb.max.x, 1) && feq(pb.max.y, 1)));

  // chord: fan from the first arc endpoint (one fewer triangle).
  auto c = createX3DNode("ArcClose2D");
  setF(c, "closureType", std::any(ClosureTypeChoices::CHORD));
  MeshData cm = buildLocalMesh(c.get(), geo::builtinProjection());
  CHECK(cm.topology == Topology::Triangles);
  CHECK(cm.positions.size() == 15 * 3);
  Aabb cb = localGeometryBounds(c.get(), geo::builtinProjection());
  CHECK((feq(cb.min.x, 0) && feq(cb.max.x, 1) && feq(cb.max.y, 1)));

  // §14.3.2: equal startAngle and endAngle specify a circle.
  auto d = createX3DNode("ArcClose2D");
  setF(d, "startAngle", std::any(0.5f));
  setF(d, "endAngle", std::any(0.5f));
  CHECK(buildLocalMesh(d.get(), geo::builtinProjection()).positions.size() == 64 * 3);
  Aabb db = localGeometryBounds(d.get(), geo::builtinProjection());
  CHECK((feq(db.min.x, -1) && feq(db.min.y, -1) && feq(db.max.x, 1) && feq(db.max.y, 1)));
}

TEST_CASE("geom2d: a clockwise TriangleSet2D triangle faces +Z") {
  // §14.2.1: a 2D face's front is its +Z side, whatever order its vertices take.
  auto t = createX3DNode("TriangleSet2D");
  setF(t, "vertices", std::any(v2({{0, 0}, {0, 1}, {1, 0}})));
  MeshData m = buildLocalMesh(t.get(), geo::builtinProjection());
  REQUIRE(m.positions.size() == 3);
  const SFVec3f &a = m.positions[0], &b = m.positions[1], &c = m.positions[2];
  CHECK((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 0.0f);
  // The bounding-box texture coordinates follow the vertices they belong to.
  for (std::size_t i = 0; i < 3; ++i)
    CHECK((feq(m.texcoords[i].x, m.positions[i].x) && feq(m.texcoords[i].y, m.positions[i].y)));
}

TEST_CASE("geom2d: angles 2pi or more apart draw the whole circle") {
  // §14.3.2. In float, 5pi/8 and -11pi/8 land a few ulps short of 2pi apart.
  for (const auto &[a0, a1] : {std::pair{1.9634954f, -4.3196899f},
                               std::pair{5.8904862f, -6.2831853f}}) {
    auto pie = createX3DNode("ArcClose2D");
    setF(pie, "startAngle", std::any(a0));
    setF(pie, "endAngle", std::any(a1));
    CHECK(buildLocalMesh(pie.get(), geo::builtinProjection()).positions.size() == 64 * 3);
    auto arc = createX3DNode("Arc2D");
    setF(arc, "startAngle", std::any(a0));
    setF(arc, "endAngle", std::any(a1));
    CHECK(buildLocalMesh(arc.get(), geo::builtinProjection()).positions.size() == 64 * 2);
  }
}

TEST_CASE("geom2d: ArcClose2D textures span the exact shape's box") {
  // A chord from -pi/4 round to 5pi/8 reaches x = radius at angle 0; the
  // texture spans to there whether or not a chord vertex lands on it.
  auto c = createX3DNode("ArcClose2D");
  setF(c, "radius", std::any(2.0f));
  setF(c, "startAngle", std::any(-0.78539816f));
  setF(c, "endAngle", std::any(-4.3196899f));
  setF(c, "closureType", std::any(ClosureTypeChoices::CHORD));
  MeshData m = buildLocalMesh(c.get(), geo::builtinProjection());
  REQUIRE(!m.positions.empty());
  const float xmin = 2.0f * std::cos(5.0f * 3.14159265f / 8.0f);
  for (std::size_t i = 0; i < m.positions.size(); ++i)
    CHECK(std::fabs(m.texcoords[i].x - (m.positions[i].x - xmin) / (2.0f - xmin)) < 1e-5f);
}
