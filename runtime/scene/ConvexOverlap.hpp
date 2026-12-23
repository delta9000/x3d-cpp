// ConvexOverlap.hpp — exact overlap tests between convex volumes, for the
// §38 pick sensors. A volume is a support function in its own frame (sphere,
// box, Y-axis cylinder and cone as X3D defines them, or the convex hull of a
// point set) placed by an affine local→world matrix, so a non-uniform scale is
// exact (a scaled sphere is an ellipsoid). intersects() runs GJK on the two
// support functions; contains() tests a point against a primitive or a hull.
// namespace x3d::runtime::convex.
#ifndef X3D_RUNTIME_CONVEX_OVERLAP_HPP
#define X3D_RUNTIME_CONVEX_OVERLAP_HPP

#include "Aabb.hpp"
#include "Mat4.hpp"
#include "Vec3.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime::convex {


/// One convex volume. Primitive sizes follow §13.3: Box `half` extents, Sphere
/// `radius`, Cylinder `radius`/`height` and Cone `radius` (bottomRadius) /
/// `height` along Y, centred on the origin, the cone's apex at +height/2.
struct Volume {
  enum class Kind { Hull, Sphere, Box, Cylinder, Cone };
  Kind kind = Kind::Hull;
  std::vector<SFVec3f> points; ///< Hull vertices (local frame)
  SFVec3f half{0, 0, 0};
  float radius = 0.0f;
  float height = 0.0f;
  Mat4 world = Mat4::identity();

  static Volume hull(std::vector<SFVec3f> pts, const Mat4 &m) {
    Volume v;
    v.points = std::move(pts);
    v.world = m;
    return v;
  }
  static Volume box(const SFVec3f &halfExtents, const Mat4 &m) {
    Volume v;
    v.kind = Kind::Box;
    v.half = halfExtents;
    v.world = m;
    return v;
  }
  /// The box `b` (in the frame `m` maps to world) as a volume.
  static Volume aabb(const Aabb &b, const Mat4 &m) {
    const SFVec3f c{(b.min.x + b.max.x) * 0.5f, (b.min.y + b.max.y) * 0.5f,
                    (b.min.z + b.max.z) * 0.5f};
    return box({(b.max.x - b.min.x) * 0.5f, (b.max.y - b.min.y) * 0.5f,
                (b.max.z - b.min.z) * 0.5f},
               m * Mat4::translation(c));
  }
  static Volume primitive(Kind k, float r, float h, const SFVec3f &halfExtents,
                          const Mat4 &m) {
    Volume v;
    v.kind = k;
    v.radius = r;
    v.height = h;
    v.half = halfExtents;
    v.world = m;
    return v;
  }

  bool empty() const { return kind == Kind::Hull && points.empty(); }

  /// The farthest local point along local direction `d`.
  SFVec3f supportLocal(const SFVec3f &d) const {
    switch (kind) {
    case Kind::Sphere: {
      const float l = vec3::length(d);
      if (l < 1e-20f) return {radius, 0, 0};
      return vec3::scale(d, radius / l);
    }
    case Kind::Box:
      return {d.x >= 0 ? half.x : -half.x, d.y >= 0 ? half.y : -half.y,
              d.z >= 0 ? half.z : -half.z};
    case Kind::Cylinder: {
      const float hh = height * 0.5f;
      const float rl = std::sqrt(d.x * d.x + d.z * d.z);
      const float k = rl > 1e-20f ? radius / rl : 0.0f;
      return {d.x * k, d.y >= 0 ? hh : -hh, d.z * k};
    }
    case Kind::Cone: {
      // The cone is the hull of its apex and its base disc.
      const float hh = height * 0.5f;
      const SFVec3f apex{0, hh, 0};
      const float rl = std::sqrt(d.x * d.x + d.z * d.z);
      const float k = rl > 1e-20f ? radius / rl : 0.0f;
      const SFVec3f rim{d.x * k, -hh, d.z * k};
      return vec3::dot(apex, d) >= vec3::dot(rim, d) ? apex : rim;
    }
    case Kind::Hull:
    default: {
      SFVec3f best{0, 0, 0};
      float bestDot = -1e38f;
      for (const SFVec3f &p : points) {
        const float s = vec3::dot(p, d);
        if (s > bestDot) { bestDot = s; best = p; }
      }
      return best;
    }
    }
  }

  /// The farthest world point along world direction `d`. For an affine map
  /// x' = Mx + t, max over the volume of d·x' is reached where (Mᵀd)·x is.
  SFVec3f support(const SFVec3f &d) const {
    const auto &m = world.m;
    const SFVec3f ld{m[0] * d.x + m[1] * d.y + m[2] * d.z,
                     m[4] * d.x + m[5] * d.y + m[6] * d.z,
                     m[8] * d.x + m[9] * d.y + m[10] * d.z};
    return world.transformPoint(supportLocal(ld));
  }

  /// A world point inside the volume.
  SFVec3f center() const {
    if (kind != Kind::Hull) return world.transformPoint({0, 0, 0});
    if (points.empty()) return world.transformPoint({0, 0, 0});
    SFVec3f c{0, 0, 0};
    for (const SFVec3f &p : points) c = vec3::add(c, p);
    return world.transformPoint(vec3::scale(c, 1.0f / static_cast<float>(points.size())));
  }

  /// World-space bounds of the volume (exact for primitives and hulls).
  Aabb bounds() const {
    Aabb b;
    for (int axis = 0; axis < 3; ++axis) {
      SFVec3f d{0, 0, 0};
      (axis == 0 ? d.x : axis == 1 ? d.y : d.z) = 1.0f;
      b.expand(support(d));
      b.expand(support(vec3::scale(d, -1.0f)));
    }
    return b;
  }
};

namespace detail {

inline SFVec3f neg(const SFVec3f &a) { return {-a.x, -a.y, -a.z}; }
inline SFVec3f tripleCross(const SFVec3f &a, const SFVec3f &b, const SFVec3f &c) {
  return vec3::cross(vec3::cross(a, b), c);
}

// The GJK simplex step. `s[0]` is the newest point. Reduces the simplex to the
// feature closest to the origin and sets the next search direction `d`.
// Returns true when the origin is enclosed (or lies on the simplex).
inline bool line(std::array<SFVec3f, 4> &s, int &n, SFVec3f &d) {
  const SFVec3f a = s[0], b = s[1];
  const SFVec3f ab = vec3::sub(b, a), ao = neg(a);
  if (vec3::dot(ab, ao) > 0) {
    d = tripleCross(ab, ao, ab);
    if (vec3::dot(d, d) < 1e-20f) return true; // origin on the segment
    n = 2;
  } else {
    n = 1;
    d = ao;
  }
  return false;
}

inline bool triangle(std::array<SFVec3f, 4> &s, int &n, SFVec3f &d) {
  const SFVec3f a = s[0], b = s[1], c = s[2];
  const SFVec3f ab = vec3::sub(b, a), ac = vec3::sub(c, a), ao = neg(a);
  const SFVec3f abc = vec3::cross(ab, ac);
  if (vec3::dot(vec3::cross(abc, ac), ao) > 0) {
    if (vec3::dot(ac, ao) > 0) {
      s = {a, c, {}, {}};
      n = 2;
      d = tripleCross(ac, ao, ac);
      if (vec3::dot(d, d) < 1e-20f) return true;
      return false;
    }
    s = {a, b, {}, {}};
    n = 2;
    return line(s, n, d);
  }
  if (vec3::dot(vec3::cross(ab, abc), ao) > 0) {
    s = {a, b, {}, {}};
    n = 2;
    return line(s, n, d);
  }
  const float side = vec3::dot(abc, ao);
  const float scale = vec3::length(abc) * std::max(1e-6f, vec3::length(a));
  if (std::fabs(side) <= 1e-7f * scale) return true; // origin in the triangle
  if (side > 0) {
    s = {a, b, c, {}};
    d = abc;
  } else {
    s = {a, c, b, {}};
    d = neg(abc);
  }
  n = 3;
  return false;
}

inline bool tetrahedron(std::array<SFVec3f, 4> &s, int &n, SFVec3f &d) {
  const SFVec3f a = s[0], b = s[1], c = s[2], dd = s[3];
  const SFVec3f ao = neg(a);
  // Each face's normal oriented away from the fourth vertex.
  auto outward = [&](const SFVec3f &p, const SFVec3f &q, const SFVec3f &r,
                     const SFVec3f &opp) {
    SFVec3f nrm = vec3::cross(vec3::sub(q, p), vec3::sub(r, p));
    if (vec3::dot(nrm, vec3::sub(opp, p)) > 0) nrm = neg(nrm);
    return nrm;
  };
  if (vec3::dot(outward(a, b, c, dd), ao) > 0) {
    s = {a, b, c, {}};
    n = 3;
    return triangle(s, n, d);
  }
  if (vec3::dot(outward(a, c, dd, b), ao) > 0) {
    s = {a, c, dd, {}};
    n = 3;
    return triangle(s, n, d);
  }
  if (vec3::dot(outward(a, dd, b, c), ao) > 0) {
    s = {a, dd, b, {}};
    n = 3;
    return triangle(s, n, d);
  }
  return true;
}

} // namespace detail

/// True when the two volumes overlap or touch (GJK on A − B).
inline bool intersects(const Volume &a, const Volume &b) {
  if (a.empty() || b.empty()) return false;
  // Non-finite input has no meaningful overlap; on NaN every test below is
  // false, and the loop would run out of iterations.
  const auto finite = [](const Volume &v) {
    for (const float x : v.world.m)
      if (!std::isfinite(x)) return false;
    for (const SFVec3f &p : v.points)
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    return std::isfinite(v.radius) && std::isfinite(v.height) && std::isfinite(v.half.x) &&
           std::isfinite(v.half.y) && std::isfinite(v.half.z);
  };
  if (!finite(a) || !finite(b)) return false;
  // Work at the size of the Minkowski difference: the simplex steps compare
  // products of three edges with a fixed threshold.
  const Aabb ab = a.bounds(), bb = b.bounds();
  const float extent =
      std::max({ab.max.x - ab.min.x, ab.max.y - ab.min.y, ab.max.z - ab.min.z,
                bb.max.x - bb.min.x, bb.max.y - bb.min.y, bb.max.z - bb.min.z, 1e-6f});
  auto support = [&](const SFVec3f &dir) {
    const SFVec3f p = vec3::sub(a.support(dir), b.support(detail::neg(dir)));
    return SFVec3f{p.x / extent, p.y / extent, p.z / extent};
  };
  SFVec3f d = vec3::sub(b.center(), a.center());
  if (vec3::dot(d, d) == 0.0f) d = {1, 0, 0};
  std::array<SFVec3f, 4> s{};
  s[0] = support(d);
  int n = 1;
  d = detail::neg(s[0]);
  constexpr float tol = 1e-6f;
  for (int iter = 0; iter < 96; ++iter) {
    const float dl = vec3::length(d);
    if (dl < 1e-12f) return true; // origin on the simplex
    const SFVec3f p = support(d);
    // No point of A − B beyond the origin along d: a separating plane.
    if (vec3::dot(p, d) < -tol * dl) return false;
    // No progress: the simplex already holds the farthest point along d, so
    // the origin lies within tolerance of A − B's boundary.
    for (int i = 0; i < n; ++i)
      if (vec3::length(vec3::sub(p, s[i])) <= tol) return vec3::dot(p, d) >= -tol * dl;
    for (int i = n; i > 0; --i) s[i] = s[i - 1];
    s[0] = p;
    ++n;
    bool enclosed = false;
    switch (n) {
    case 2: enclosed = detail::line(s, n, d); break;
    case 3: enclosed = detail::triangle(s, n, d); break;
    default: enclosed = detail::tetrahedron(s, n, d); break;
    }
    if (enclosed) return true;
  }
  // Out of iterations (the simplex is cycling at the boundary): report a touch
  // unless the last search direction separates.
  const float dl = vec3::length(d);
  return dl < 1e-12f || vec3::dot(support(d), d) >= -tol * dl;
}

/// True when world point `p` lies in the volume (boundary included).
inline bool contains(const Volume &v, const SFVec3f &p) {
  if (v.kind == Volume::Kind::Hull)
    return intersects(v, Volume::hull({p}, Mat4::identity()));
  const auto inv = v.world.tryInverse();
  if (!inv) return false;
  const SFVec3f q = inv->transformPoint(p);
  // The boundary's tolerance follows the volume's own size.
  const float eps = 1e-5f * std::max({v.radius, v.height, v.half.x, v.half.y, v.half.z});
  switch (v.kind) {
  case Volume::Kind::Sphere:
    return vec3::length(q) <= v.radius + eps;
  case Volume::Kind::Box:
    return std::fabs(q.x) <= v.half.x + eps && std::fabs(q.y) <= v.half.y + eps &&
           std::fabs(q.z) <= v.half.z + eps;
  case Volume::Kind::Cylinder:
    return std::fabs(q.y) <= v.height * 0.5f + eps &&
           std::hypot(q.x, q.z) <= v.radius + eps;
  case Volume::Kind::Cone: {
    const float hh = v.height * 0.5f;
    if (std::fabs(q.y) > hh + eps || v.height <= 0) return false;
    const float rAt = v.radius * (hh - q.y) / v.height;
    return std::hypot(q.x, q.z) <= rAt + eps;
  }
  default:
    return false;
  }
}

} // namespace x3d::runtime::convex

#endif // X3D_RUNTIME_CONVEX_OVERLAP_HPP
