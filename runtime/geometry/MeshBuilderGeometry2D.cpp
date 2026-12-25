#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "GeometryBounds.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime::extract::mesh_detail {

// Geometry2D (§14): the eight 2D nodes live in the XY plane (z = 0) and carry
// no `coord` child, so they are dispatched before the generic coord guard.
// Arc2D/Circle2D/Polyline2D emit Topology::Lines and Polypoint2D emits
// Topology::Points (both unlit, solid=false).
// ArcClose2D/Disk2D/Rectangle2D/TriangleSet2D emit Topology::Triangles with +Z
// normals and `solid` carried verbatim from the node field. Texture coordinates
// follow the §14 2D convention: the geometry's XY bounding box mapped to [0,1]^2
// (for Rectangle2D and Disk2D, the whole face), each axis on its own scale.
// ArcClose2D instead maps the square round its whole circle, so a wedge shows the
// part of the image that a Disk2D of the same radius shows there.
// TriangleSet2D's authored texCoord, when present, wins.
//
// tessellation count: the circular primitives use one chord per
// kGeometry2DAngleStep radians. A full circle therefore gets 64 chords
// (5.625° each); a partial sweep rounds up to at least one chord. This is
// finer than the analytic primitives' default radialSlices=24 because a 2D
// circle is usually the whole silhouette, where a coarse chord count reads as
// a polygon.
constexpr float kGeometry2DAngleStep = 6.28318530717958647692f / 64.0f;
constexpr float kGeometry2DTwoPi = 6.28318530717958647692f;

// Number of chords spanning `sweep` radians at kGeometry2DAngleStep; 0 for a
// non-positive sweep (a degenerate arc emits nothing).
int sweepChordCount(float sweep) {
  if (!(sweep > 0.0f))
    return 0;
  // A sweep a whole number of steps long, give or take float noise, takes
  // exactly that many chords, so its vertices land on the cardinal angles.
  const int n = static_cast<int>(std::ceil(sweep / kGeometry2DAngleStep - 1e-3f));
  return std::max(1, n);
}

// The arc sweep is shared with the bounds pass so meshes and bounds agree.
using geombounds::geom2DArcSweep;

void push2DLineVertex(MeshData &m, float x, float y) {
  m.positions.push_back(SFVec3f{x, y, 0.0f});
  m.indices.push_back(static_cast<std::uint32_t>(m.indices.size()));
}

// Arc2D / Circle2D: a linear circular arc (a full circle when sweep == 2π) as
// Topology::Lines — consecutive endpoint pairs so a GL_LINES draw covers it.
void emitCircleArcLines(MeshData &m, float radius, float startAngle,
                        float sweep) {
  const int segs = sweepChordCount(sweep);
  if (!(radius > 0.0f) || segs == 0)
    return;
  m.topology = Topology::Lines;
  m.solid = false;
  const float inv = 1.0f / static_cast<float>(segs);
  for (int k = 0; k < segs; ++k) {
    const float a0 = startAngle + sweep * static_cast<float>(k) * inv;
    const float a1 = startAngle + sweep * static_cast<float>(k + 1) * inv;
    push2DLineVertex(m, radius * std::cos(a0), radius * std::sin(a0));
    push2DLineVertex(m, radius * std::cos(a1), radius * std::sin(a1));
  }
}

// Push one CCW triangle in the z=0 plane with a +Z normal per corner.
void push2DTriangle(MeshData &m, const SFVec3f &a, const SFVec3f &b,
                    const SFVec3f &c) {
  const std::uint32_t base = static_cast<std::uint32_t>(m.positions.size());
  m.positions.push_back(a);
  m.positions.push_back(b);
  m.positions.push_back(c);
  m.indices.push_back(base);
  m.indices.push_back(base + 1);
  m.indices.push_back(base + 2);
  m.normals.push_back(SFVec3f{0, 0, 1});
  m.normals.push_back(SFVec3f{0, 0, 1});
  m.normals.push_back(SFVec3f{0, 0, 1});
}

// Map the mesh's XY bounding box to [0,1]^2 (the §14 2D texture convention).
void map2DBoxToUnitSquare(MeshData &m, const SFVec3f &lo, const SFVec3f &hi) {
  const float invX = (hi.x - lo.x > 0.0f) ? 1.0f / (hi.x - lo.x) : 0.0f;
  const float invY = (hi.y - lo.y > 0.0f) ? 1.0f / (hi.y - lo.y) : 0.0f;
  m.texcoords.clear();
  m.texcoords.reserve(m.positions.size());
  for (const SFVec3f &p : m.positions)
    m.texcoords.push_back(SFVec2f{(p.x - lo.x) * invX, (p.y - lo.y) * invY});
}

void map2DBoundsToUnitSquare(MeshData &m) {
  if (m.positions.empty())
    return;
  SFVec3f lo = m.positions[0], hi = m.positions[0];
  for (const SFVec3f &p : m.positions) {
    lo.x = std::min(lo.x, p.x);
    hi.x = std::max(hi.x, p.x);
    lo.y = std::min(lo.y, p.y);
    hi.y = std::max(hi.y, p.y);
  }
  map2DBoxToUnitSquare(m, lo, hi);
}

// Tessellate one Geometry2D node into `m`. Returns true iff `t` is a
// Geometry2D type (whether or not it produced geometry — a recognized-but-
// degenerate node yields an empty mesh). mesh.ccw/solid were already carried
// from the node fields by buildLocalMesh.
bool buildGeometry2D(MeshData &m, const X3DNode &geom, const std::string &t) {
  using namespace ::x3d::runtime::geombounds;

  if (t == "Arc2D") {
    const float r = getField<float>(geom, "radius", 1.0f);
    const float a0 = getField<float>(geom, "startAngle", 0.0f);
    const float a1 = getField<float>(geom, "endAngle", 1.570796f);
    emitCircleArcLines(m, r, a0, geom2DArcSweep(a0, a1));
    return true;
  }
  if (t == "Circle2D") {
    const float r = getField<float>(geom, "radius", 1.0f);
    emitCircleArcLines(m, r, 0.0f, kGeometry2DTwoPi);
    return true;
  }
  if (t == "Polyline2D") {
    // lineSegments is one open polyline: consecutive points are connected.
    const auto pts = getField<std::vector<SFVec2f>>(geom, "lineSegments", {});
    m.topology = Topology::Lines;
    m.solid = false;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
      push2DLineVertex(m, pts[i].x, pts[i].y);
      push2DLineVertex(m, pts[i + 1].x, pts[i + 1].y);
    }
    return true;
  }
  if (t == "Polypoint2D") {
    const auto pts = getField<std::vector<SFVec2f>>(geom, "point", {});
    m.topology = Topology::Points;
    m.solid = false;
    for (const SFVec2f &p : pts)
      push2DLineVertex(m, p.x, p.y);
    return true;
  }
  if (t == "Rectangle2D") {
    const SFVec2f sz = getField<SFVec2f>(geom, "size", SFVec2f{2.0f, 2.0f});
    // A negative size, outside the field's range, reads as its magnitude.
    const float hx = std::fabs(sz.x) * 0.5f, hy = std::fabs(sz.y) * 0.5f;
    const SFVec3f v0{-hx, -hy, 0}, v1{hx, -hy, 0}, v2{hx, hy, 0},
        v3{-hx, hy, 0};
    push2DTriangle(m, v0, v1, v2);
    push2DTriangle(m, v0, v2, v3);
    map2DBoundsToUnitSquare(m);
    return true;
  }
  if (t == "TriangleSet2D") {
    const auto v = getField<std::vector<SFVec2f>>(geom, "vertices", {});
    // §14.2.1: every 2D face's front is its +Z side, so a triangle listed
    // clockwise is wound counter-clockwise to face +Z like its normal.
    std::vector<bool> flipped;
    for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
      const SFVec2f &a = v[i];
      SFVec2f b = v[i + 1], c = v[i + 2];
      flipped.push_back((double(b.x) - a.x) * (double(c.y) - a.y) -
                            (double(b.y) - a.y) * (double(c.x) - a.x) <
                        0.0);
      if (flipped.back())
        std::swap(b, c);
      push2DTriangle(m, SFVec3f{a.x, a.y, 0.0f}, SFVec3f{b.x, b.y, 0.0f},
                     SFVec3f{c.x, c.y, 0.0f});
    }
    // Authored texCoord wins; else the §14 bounding-box default. (The 4.0
    // binding carries no texCoord field for TriangleSet2D, so in practice the
    // default path runs; the authored branch covers a future
    // binding that adds it.)
    const auto uvs = [&] {
      if (auto tc = getNode(geom, "texCoord"))
        return getField<std::vector<SFVec2f>>(*tc, "point", {});
      return std::vector<SFVec2f>{};
    }();
    if (uvs.size() >= v.size())
      for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
        const bool f = flipped[i / 3];
        m.texcoords.push_back(uvs[i]);
        m.texcoords.push_back(uvs[f ? i + 2 : i + 1]);
        m.texcoords.push_back(uvs[f ? i + 1 : i + 2]);
      }
    else
      map2DBoundsToUnitSquare(m);
    return true;
  }
  if (t == "Disk2D") {
    const float ro = getField<float>(geom, "outerRadius", 1.0f);
    const float ri = getField<float>(geom, "innerRadius", 0.0f);
    if (!(ro > 0.0f))
      return true; // recognized, empty (degenerate radius)
    // innerRadius == outerRadius (a zero-width annulus) -> a circle LINE.
    if (ri == ro) {
      emitCircleArcLines(m, ro, 0.0f, kGeometry2DTwoPi);
      return true;
    }
    const int segs = sweepChordCount(kGeometry2DTwoPi);
    const float inv = 1.0f / static_cast<float>(segs);
    if (ri <= 0.0f) {
      const SFVec3f c{0, 0, 0};
      for (int k = 0; k < segs; ++k) {
        const float a0 = kGeometry2DTwoPi * static_cast<float>(k) * inv;
        const float a1 = kGeometry2DTwoPi * static_cast<float>(k + 1) * inv;
        push2DTriangle(m, c, SFVec3f{ro * std::cos(a0), ro * std::sin(a0), 0},
                       SFVec3f{ro * std::cos(a1), ro * std::sin(a1), 0});
      }
    } else {
      const float rin = std::min(ri, ro);
      for (int k = 0; k < segs; ++k) {
        const float a0 = kGeometry2DTwoPi * static_cast<float>(k) * inv;
        const float a1 = kGeometry2DTwoPi * static_cast<float>(k + 1) * inv;
        const SFVec3f i0{rin * std::cos(a0), rin * std::sin(a0), 0};
        const SFVec3f o0{ro * std::cos(a0), ro * std::sin(a0), 0};
        const SFVec3f o1{ro * std::cos(a1), ro * std::sin(a1), 0};
        const SFVec3f i1{rin * std::cos(a1), rin * std::sin(a1), 0};
        push2DTriangle(m, i0, o0, o1);
        push2DTriangle(m, i0, o1, i1);
      }
    }
    map2DBoundsToUnitSquare(m);
    return true;
  }
  if (t == "ArcClose2D") {
    const float r = getField<float>(geom, "radius", 1.0f);
    const float a0 = getField<float>(geom, "startAngle", 0.0f);
    const float a1 = getField<float>(geom, "endAngle", 1.570796f);
    const float sweep = geom2DArcSweep(a0, a1);
    const int segs = sweepChordCount(sweep);
    if (!(r > 0.0f) || segs == 0)
      return true; // recognized, empty
    const bool pie = ::x3d::runtime::enumToken(geom, "closureType", "PIE") !=
                     "CHORD";
    const float inv = 1.0f / static_cast<float>(segs);
    std::vector<SFVec3f> p(segs + 1);
    for (int k = 0; k <= segs; ++k) {
      const float a = a0 + sweep * static_cast<float>(k) * inv;
      p[k] = SFVec3f{r * std::cos(a), r * std::sin(a), 0};
    }
    if (pie) {
      const SFVec3f c{0, 0, 0};
      for (int k = 0; k < segs; ++k)
        push2DTriangle(m, c, p[k], p[k + 1]);
    } else {
      // chord: fan from the first arc endpoint; the closing edge p_segs -> p_0
      // is the straight chord between the arc ends.
      for (int k = 1; k < segs; ++k)
        push2DTriangle(m, p[0], p[k], p[k + 1]);
    }
    // Texture over the square round the whole circle, not the wedge's own box.
    map2DBoxToUnitSquare(m, SFVec3f{-r, -r, 0}, SFVec3f{r, r, 0});
    return true;
  }
  return false;
}

} // namespace x3d::runtime::extract::mesh_detail
