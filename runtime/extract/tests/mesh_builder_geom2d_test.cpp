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
  CHECK(m.positions.size() == 17); // ceil((pi/2)/step) = 16 chords.
  CHECK(m.indices.size() == 2 * 16);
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
  CHECK(m.positions.size() == 65); // full circle -> 64 chords, end to end.
  CHECK(m.indices.size() == 2 * 64);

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
  CHECK(m.positions.size() == 3);
  CHECK(m.indices == std::vector<std::uint32_t>{0, 1, 1, 2}); // the segments share a vertex.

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
  CHECK(cm.positions.size() == 65);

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
    CHECK(buildLocalMesh(arc.get(), geo::builtinProjection()).indices.size() == 64 * 2);
  }
}

TEST_CASE("geom2d: ArcClose2D textures span the square round the whole circle") {
  // A wedge shows the part of the image that a Disk2D of its radius shows there:
  // the centre is (0.5, 0.5), whatever the angles, closure and chord count.
  const float r = 2.0f;
  for (const auto &angles : {std::pair{0.0f, 1.5707963f}, std::pair{3.1415927f, 4.0f},
                             std::pair{-0.78539816f, -4.3196899f}, std::pair{0.5f, 0.5f}})
    for (const auto closure : {ClosureTypeChoices::PIE, ClosureTypeChoices::CHORD}) {
      const float a0 = angles.first, a1 = angles.second;
      CAPTURE(a0);
      CAPTURE(a1);
      auto c = createX3DNode("ArcClose2D");
      setF(c, "radius", std::any(r));
      setF(c, "startAngle", std::any(a0));
      setF(c, "endAngle", std::any(a1));
      setF(c, "closureType", std::any(closure));
      const MeshData m = buildLocalMesh(c.get(), geo::builtinProjection());
      REQUIRE(!m.positions.empty());
      REQUIRE(m.texcoords.size() == m.positions.size());
      for (std::size_t i = 0; i < m.positions.size(); ++i) {
        CHECK(std::fabs(m.texcoords[i].x - (m.positions[i].x / (2 * r) + 0.5f)) < 1e-5f);
        CHECK(std::fabs(m.texcoords[i].y - (m.positions[i].y / (2 * r) + 0.5f)) < 1e-5f);
      }
    }
}

TEST_CASE("geom2d: TriangleSet2D textures stretch each axis over the vertices' box") {
  // Vertices in a 4 x 1 box away from the origin: the image fills the box.
  auto t = createX3DNode("TriangleSet2D");
  setF(t, "vertices", std::any(v2({{1, 2}, {5, 2}, {3, 3}})));
  const MeshData m = buildLocalMesh(t.get(), geo::builtinProjection());
  REQUIRE(m.texcoords.size() == 3);
  const std::vector<SFVec2f> want = {{0, 0}, {1, 0}, {0.5f, 1}};
  for (std::size_t i = 0; i < 3; ++i)
    CHECK((feq(m.texcoords[i].x, want[i].x) && feq(m.texcoords[i].y, want[i].y)));
}

TEST_CASE("geom2d: an ArcClose2D face points +Z whatever its closureType") {
  // §14.2.1: each 2D face's front is the positive side of z = 0, and §14.3.2
  // maps textures on the front (+Z) face; so every ArcClose2D face normal is +Z,
  // for both closureTypes and for either way round the angles run.
  const std::vector<std::pair<float, float>> angles = {
      {0.0f, 1.5707963f}, {1.5707963f, 0.0f}}; // start < end and start > end
  for (const auto closure : {ClosureTypeChoices::PIE, ClosureTypeChoices::CHORD}) {
    for (const auto &a : angles) {
      auto c = createX3DNode("ArcClose2D");
      setF(c, "radius", std::any(2.0f));
      setF(c, "startAngle", std::any(a.first));
      setF(c, "endAngle", std::any(a.second));
      setF(c, "closureType", std::any(closure));
      MeshData m = buildLocalMesh(c.get(), geo::builtinProjection());
      REQUIRE(!m.positions.empty());
      CHECK(m.topology == Topology::Triangles);
      CHECK(m.hasNormals);
      REQUIRE(m.normals.size() == m.positions.size());
      for (const auto &n : m.normals)
        CHECK((feq(n.x, 0) && feq(n.y, 0) && feq(n.z, 1)));
      // Every vertex lies in the z = 0 plane: the face is coplanar with it.
      for (const auto &p : m.positions)
        CHECK(feq(p.z, 0));
    }
  }
}

TEST_CASE("geom2d: ArcClose2D PIE joins each arc endpoint to the centre, CHORD does not") {
  // §14.3.2/prose/5: PIE closes with two straight segments end->centre->start.
  // §14.3.2/prose/7: CHORD closes with one segment endpoint->endpoint, so no
  // vertex may sit at the centre (0,0). Only shared triangle edges are checked.
  const auto corner = [](const SFVec3f &v, float x, float y) {
    return feq(v.x, x) && feq(v.y, y) && feq(v.z, 0);
  };
  // True when one triangle has corners at both (ax, ay) and (bx, by).
  const auto edge = [&](const MeshData &m, float ax, float ay, float bx, float by) {
    for (std::size_t t = 0; t + 2 < m.positions.size(); t += 3) {
      bool hasA = false;
      bool hasB = false;
      for (std::size_t k = t; k < t + 3; ++k) {
        hasA = hasA || corner(m.positions[k], ax, ay);
        hasB = hasB || corner(m.positions[k], bx, by);
      }
      if (hasA && hasB) return true;
    }
    return false;
  };

  auto p = createX3DNode("ArcClose2D"); // radius 1, startAngle 0, endAngle pi/2.
  const MeshData pm = buildLocalMesh(p.get(), geo::builtinProjection());
  REQUIRE(!pm.positions.empty());
  CHECK(edge(pm, 0, 0, 1, 0)); // centre -> start point
  CHECK(edge(pm, 0, 0, 0, 1)); // centre -> end point

  auto c = createX3DNode("ArcClose2D");
  setF(c, "closureType", std::any(ClosureTypeChoices::CHORD));
  const MeshData cm = buildLocalMesh(c.get(), geo::builtinProjection());
  REQUIRE(!cm.positions.empty());
  CHECK_FALSE(edge(cm, 0, 0, 1, 0));
  CHECK_FALSE(edge(cm, 0, 0, 0, 1));
}

TEST_CASE("geom2d: Arc2D sweep starts at the authored startAngle") {
  // §14.3.1/prose/3: the arc extends from the startAngle counterclockwise to
  // the endAngle. An authored, non-zero startAngle must be the first vertex.
  const float r = 2.0f;
  const float a0 = 1.5707963267948966f; // pi/2
  const float a1 = 3.141592653589793f;  // pi
  auto a = createX3DNode("Arc2D");
  setF(a, "radius", std::any(r));
  setF(a, "startAngle", std::any(a0));
  setF(a, "endAngle", std::any(a1));
  MeshData m = buildLocalMesh(a.get(), geo::builtinProjection());
  CHECK(m.topology == Topology::Lines);
  REQUIRE(m.positions.size() >= 4);

  // First vertex sits at the authored startAngle on the radius-r circle.
  CHECK(feq(m.positions.front().x, r * std::cos(a0)));
  CHECK(feq(m.positions.front().y, r * std::sin(a0)));
  CHECK(feq(m.positions.front().z, 0.0f));
  // Last vertex sits at endAngle.
  CHECK(feq(m.positions.back().x, r * std::cos(a1)));
  CHECK(feq(m.positions.back().y, r * std::sin(a1)));
  CHECK(feq(m.positions.back().z, 0.0f));

  // Every vertex stays on the circle of the given radius.
  for (const auto &p : m.positions) {
    CHECK(feq(std::sqrt(p.x * p.x + p.y * p.y), r));
  }

  // Counterclockwise from startAngle: each chord turns left (positive z of
  // the cross product p x q). The line strip repeats each interior vertex, so
  // only the even-indexed chords are real steps; the duplicated ones are
  // collinear (cross == 0).
  for (size_t i = 0; i + 1 < m.positions.size(); ++i) {
    const auto &p = m.positions[i];
    const auto &q = m.positions[i + 1];
    CHECK_MESSAGE(p.x * q.y - p.y * q.x >= 0.0f, "chord " << i << " turns CCW or is a duplicate");
    if (i % 2 == 0) CHECK_MESSAGE(p.x * q.y - p.y * q.x > 0.0f, "chord " << i << " turns strictly CCW");
  }
  Aabb b = localGeometryBounds(a.get(), geo::builtinProjection());
  CHECK(!b.empty);
  CHECK((feq(b.min.x, -r) && feq(b.min.y, 0) && feq(b.max.x, 0) && feq(b.max.y, r)));
}

TEST_CASE("geom2d: TriangleSet2D ignores vertices beyond the last whole triangle") {
  // §14.3.8/prose/2: "The number of vertices provided shall be evenly
  // divisible by three. Excess vertices shall be ignored."
  // 7 vertices -> floor(7/3) = 2 complete triangles; the 7th vertex is excess.
  auto t = createX3DNode("TriangleSet2D");
  setF(t, "vertices", std::any(v2({{0, 0}, {1, 0}, {0, 1}, {5, 5}, {6, 5}, {5, 6}, {9, 9}})));
  MeshData m = buildLocalMesh(t.get(), geo::builtinProjection());
  CHECK(m.topology == Topology::Triangles);
  CHECK(m.positions.size() == 6); // 2 triangles, not 3: the 7th vertex is ignored.
  CHECK(m.indices.size() == 6);
  CHECK(m.texcoords.size() == 6); // default texcoords from the bbox, one per emitted vertex.
  for (const auto &n : m.normals)
    CHECK((feq(n.z, 1)));

  // 8 vertices -> floor(8/3) = 2 complete triangles; the last two are excess.
  auto e = createX3DNode("TriangleSet2D");
  setF(e, "vertices", std::any(v2({{0, 0}, {1, 0}, {0, 1}, {5, 5}, {6, 5}, {5, 6}, {9, 9}, {8, 8}})));
  MeshData m2 = buildLocalMesh(e.get(), geo::builtinProjection());
  CHECK(m2.topology == Topology::Triangles);
  CHECK(m2.positions.size() == 6);
  CHECK(m2.indices.size() == 6);
}

static double rescueTriAreaSum(const MeshData &m) {
  double s = 0;
  for (std::size_t i = 0; i + 2 < m.positions.size(); i += 3) {
    const auto &a = m.positions[i], &b = m.positions[i + 1], &c = m.positions[i + 2];
    s += 0.5 * std::fabs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y));
  }
  return s;
}

TEST_CASE("ArcClose2D CHORD with a full sweep covers the whole disc like PIE") {
  // Radius 1, 64 segments on a full circle: area = 32 * sin(2pi/64), for any closureType.
  const double full = 32.0 * std::sin(2.0 * 3.14159265358979 / 64.0);
  for (auto ct : {ClosureTypeChoices::PIE, ClosureTypeChoices::CHORD}) {
    auto n = createX3DNode("ArcClose2D");
    setF(n, "startAngle", std::any(0.0f));
    setF(n, "endAngle", std::any(-6.2831853f));
    setF(n, "closureType", std::any(ct));
    MeshData m = buildLocalMesh(n.get(), geo::builtinProjection());
    REQUIRE(!m.positions.empty());
    CHECK(rescueTriAreaSum(m) == doctest::Approx(full).epsilon(1e-4));
  }
}
