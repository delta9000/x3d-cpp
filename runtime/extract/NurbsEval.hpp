#ifndef X3D_RUNTIME_EXTRACT_NURBSEVAL_HPP
#define X3D_RUNTIME_EXTRACT_NURBSEVAL_HPP

// Node-free NURBS evaluation: Cox-de Boor basis, rational (weighted) curves and
// surfaces with analytic normals. Operates on plain arrays — no X3D-node or
// MeshBuilder dependency.
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <vector>

namespace x3d::runtime::extract::nurbs {

using x3d::core::SFVec3f;
using x3d::core::SFVec2f;

// §27 control-point conventions differ for non-unit weights. Premultiplied mode
// uses homogeneous xyz verbatim; Euclidean mode multiplies xyz by weight.
// Unit-weight content is identical in both modes.
enum class NurbsWeightMode { Premultiplied, Euclidean };

template <typename Point> struct BasicCurveDef {
  std::vector<Point> cp;       // control points
  std::vector<double>  w;      // weights; empty => all 1.0
  std::vector<double>  knot;   // len cp.size()+order; empty/wrong => generated
  int  order = 3;              // = degree + 1 (min 2)
  bool closed = false;
  NurbsWeightMode weightMode = NurbsWeightMode::Premultiplied;
};
using CurveDef = BasicCurveDef<SFVec3f>;

struct SurfaceDef {
  std::vector<SFVec3f> cp;     // uDim*vDim, u-index fastest: cp[i + j*uDim]
  std::vector<double>  w;
  std::vector<double>  uKnot, vKnot;
  int  uDim = 0, vDim = 0, uOrder = 3, vOrder = 3;
  bool uClosed = false, vClosed = false;
  NurbsWeightMode weightMode = NurbsWeightMode::Premultiplied;
};
struct SurfaceSample { SFVec3f p; SFVec3f n; SFVec2f uv; };

namespace detail {

// Clamped uniform knots: len n+order, first `order`=0, last `order`=1, interior uniform.
inline std::vector<double> clampedKnots(int n, int order) {
  std::vector<double> k(n + order, 0.0);
  int interior = n - order;               // = n - order interior knots
  for (int i = 0; i < order; ++i) k[i] = 0.0;
  for (int i = 0; i < order; ++i) k[n + i] = 1.0;
  for (int i = 1; i <= interior; ++i) k[order - 1 + i] = double(i) / double(interior + 1);
  return k;
}

// A periodic net repeats its first point at the seam. Complete it with the
// remaining order-2 points and continue the authored knot spacing.
inline bool periodicDomain(const std::vector<double> &knots, int n, int order) {
  if (knots.size() != std::size_t(n) + order)
    return true;
  return knots.front() < knots[order - 1] && knots[n] < knots.back();
}

inline void prepareKnots(std::vector<double> &knots, int n, int order,
                         bool periodic) {
  if (knots.size() != std::size_t(n) + order) {
    if (!periodic) {
      knots = clampedKnots(n, order);
      return;
    }
    knots.resize(std::size_t(n) + order + order - 2);
    for (std::size_t i = 0; i < knots.size(); ++i)
      knots[i] = (double(i) - (order - 1)) / (n - 1);
  } else if (periodic) {
    for (int i = 0; i < order - 2; ++i)
      knots.push_back(knots.back() + (knots[order + i + 1] - knots[order + i]));
  }
}

// Knot span containing u, for `numCP` control points. Clamps to [knot[p], knot[numCP]].
inline int findSpan(int numCP, int order, double u, const std::vector<double>& knot) {
  const auto first = knot.begin() + order - 1, end = knot.begin() + numCP;
  // Choose the nonempty span on the inside of either endpoint. An unclamped
  // vector may repeat the active endpoint across the nominal first/last span.
  const auto next = u >= *end
                        ? std::lower_bound(first, end, *end)
                        : std::upper_bound(first, end, std::max(u, *first));
  return static_cast<int>(next - knot.begin()) - 1;
}

// Ratio of two interval lengths. Halving finite endpoints before subtraction
// keeps intervals spanning opposite extremes of the double range usable.
inline double intervalRatio(double a, double b, double lo, double hi) {
  const double delta = b - a, width = hi - lo;
  if (std::isfinite(delta) && std::isfinite(width))
    return delta / width;
  return (b / 2 - a / 2) / (hi / 2 - lo / 2);
}

// Cox-de Boor recurrence. At the last degree the lower-degree basis also
// gives the first derivatives with respect to the local span fraction.
inline void basisFuns(int span, double u, int order,
                      const std::vector<double> &knot, double *basis,
                      double *derivatives = nullptr) {
  basis[0] = 1;
  if (derivatives)
    std::fill_n(derivatives, order, 0.0);
  for (int degree = 1; degree < order; ++degree) {
    double saved = 0;
    for (int r = 0; r < degree; ++r) {
      const double lo = knot[span + r + 1 - degree], hi = knot[span + r + 1];
      const double previous = basis[r];
      basis[r] = saved;
      saved = 0;
      if (hi == lo)
        continue;
      basis[r] += previous * intervalRatio(u, hi, lo, hi);
      saved = previous * intervalRatio(lo, u, lo, hi);
      if (derivatives && degree == order - 1) {
        const double d = degree * previous *
                         intervalRatio(knot[span], knot[span + 1], lo, hi);
        derivatives[r] -= d;
        derivatives[r + 1] += d;
      }
    }
    basis[degree] = saved;
  }
}

// X3D §27.2.3 requires coincident endpoints and unit weights near the seam.
template <typename Point>
BasicCurveDef<Point> prepareCurve(BasicCurveDef<Point> c) {
  const int n = static_cast<int>(c.cp.size());
  if (c.w.size() != c.cp.size())
    c.w.assign(n, 1.0);
  bool periodic = c.closed && c.cp.front() == c.cp.back() &&
                  periodicDomain(c.knot, n, c.order);
  for (int i = 0; periodic && i < c.order - 1; ++i)
    periodic = c.w[i] == 1 && c.w[n - 1 - i] == 1;
  prepareKnots(c.knot, n, c.order, periodic);
  if (periodic)
    for (int i = 1; i < c.order - 1; ++i) {
      c.cp.push_back(c.cp[i]);
      c.w.push_back(c.w[i]);
    }
  return c;
}

inline bool validKnotDomain(const std::vector<double>& knot, int n, int order) {
  const double start = knot[order - 1], end = knot[n];
  int multiplicity = 0;
  for (std::size_t i = 0; i < knot.size(); ++i) {
    if (!std::isfinite(knot[i]) || (i && knot[i] < knot[i - 1]))
      return false;
    multiplicity = i && knot[i] == knot[i - 1] ? multiplicity + 1 : 1;
    // A clamped endpoint can occur order times. An interior knot of that
    // multiplicity would split the curve or surface into disconnected pieces.
    if (multiplicity > order ||
        (multiplicity == order && start < knot[i] && knot[i] < end))
      return false;
  }
  return start < end;
}

template <typename Point>
bool validControls(const std::vector<Point> &cp,
                   const std::vector<double> &weights, NurbsWeightMode mode) {
  const double largest = std::numeric_limits<decltype(Point::x)>::max();
  for (std::size_t i = 0; i < cp.size(); ++i) {
    const auto &p = cp[i];
    const double w = weights[i];
    if (!(std::isfinite(w) && w > 0 && std::isfinite(p.x) &&
          std::isfinite(p.y) && std::isfinite(p.z)))
      return false;
    // The rational convex hull must fit the output coordinate type.
    if (mode == NurbsWeightMode::Premultiplied &&
        std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) / largest > w)
      return false;
  }
  return true;
}

template <typename Point>
Point curvePoint(const BasicCurveDef<Point>& c, double u, double* basis) {
  int span = findSpan((int)c.cp.size(), c.order, u, c.knot);
  basisFuns(span, u, c.order, c.knot, basis);
  long double x = 0, y = 0, z = 0, w = 0;
  for (int a = 0; a < c.order; ++a) {
    int idx = span - c.order + 1 + a;
    const long double b = basis[a], weighted = b * c.w[idx];
    const long double num =
        c.weightMode == NurbsWeightMode::Euclidean ? weighted : b;
    x += num * c.cp[idx].x;
    y += num * c.cp[idx].y;
    z += num * c.cp[idx].z;
    w += weighted;
  }
  if (w == 0)
    return {};
  using Scalar = decltype(Point::x);
  return Point{Scalar(x / w), Scalar(y / w), Scalar(z / w)};
}

// Rational surface point + analytic normal at (u,v). Homogeneous accumulation
// then quotient rule: dP = (dS.xyz - dS.w * P) / S.w ; normal = dP/du x dP/dv.
inline SurfaceSample evalSurface(const std::vector<SFVec3f>& cp,
                                 const std::vector<double>& w,
                                 const std::vector<double>& uKnot,
                                 const std::vector<double>& vKnot,
                                 int uDim, int vDim, int uOrder, int vOrder,
                                 double u, double v,
                                 NurbsWeightMode mode = NurbsWeightMode::Premultiplied) {
  int pu = uOrder - 1, pv = vOrder - 1;
  int su = findSpan(uDim, uOrder, u, uKnot);
  int sv = findSpan(vDim, vOrder, v, vKnot);
  std::vector<double> Nu(uOrder), dNu(uOrder), Nv(vOrder), dNv(vOrder);
  basisFuns(su, u, uOrder, uKnot, Nu.data(), dNu.data());
  basisFuns(sv, v, vOrder, vKnot, Nv.data(), dNv.data());
  long double Sx = 0, Sy = 0, Sz = 0, Sw = 0, Ux = 0, Uy = 0, Uz = 0, Uw = 0,
              Vx = 0, Vy = 0, Vz = 0, Vw = 0;
  for (int b = 0; b <= pv; ++b) {
    int jv = sv - pv + b;
    for (int a = 0; a <= pu; ++a) {
      int iu = su - pu + a;
      const auto idx = std::size_t(jv) * uDim + iu;
      double wi = w.empty() ? 1.0 : w[idx];
      const SFVec3f& P = cp[idx];
      // Premultiplied: cp already holds w*P, use verbatim. Euclidean: scale by w.
      long double sc = mode == NurbsWeightMode::Euclidean ? wi : 1.0;
      long double hx = sc * P.x, hy = sc * P.y, hz = sc * P.z, hw = wi;
      long double nN = Nu[a] * Nv[b], nU = dNu[a] * Nv[b], nV = Nu[a] * dNv[b];
      Sx+=nN*hx; Sy+=nN*hy; Sz+=nN*hz; Sw+=nN*hw;
      Ux+=nU*hx; Uy+=nU*hy; Uz+=nU*hz; Uw+=nU*hw;
      Vx+=nV*hx; Vy+=nV*hy; Vz+=nV*hz; Vw+=nV*hw;
    }
  }
  if (Sw == 0)
    return {};
  const long double x = Sx / Sw, y = Sy / Sw, z = Sz / Sw;
  SFVec3f Pt{float(x), float(y), float(z)};
  // The common denominator does not affect the normal direction. Scale both
  // tangents before the cross product to keep small and large patches alike.
  const long double ux = Ux - Uw * x, uy = Uy - Uw * y, uz = Uz - Uw * z;
  const long double vx = Vx - Vw * x, vy = Vy - Vw * y, vz = Vz - Vw * z;
  const long double us = std::max({std::abs(ux), std::abs(uy), std::abs(uz)});
  const long double vs = std::max({std::abs(vx), std::abs(vy), std::abs(vz)});
  SFVec3f nrm{};
  if (us > 0 && vs > 0) {
    const long double nx = (uy / us) * (vz / vs) - (uz / us) * (vy / vs);
    const long double ny = (uz / us) * (vx / vs) - (ux / us) * (vz / vs);
    const long double nz = (ux / us) * (vy / vs) - (uy / us) * (vx / vs);
    const long double length = std::hypot(nx, ny, nz);
    if (length > 0)
      nrm = {float(nx / length), float(ny / length), float(nz / length)};
  }
  return SurfaceSample{ Pt, nrm, SFVec2f{0,0} };
}

inline bool hasSurfaceNet(const SurfaceDef &s) {
  return s.uOrder >= 2 && s.vOrder >= 2 && s.uDim >= s.uOrder &&
         s.vDim >= s.vOrder &&
         std::int64_t(s.uDim) * s.vDim == std::int64_t(s.cp.size());
}

// Row-major index in the original net, including the repeated boundary point.
inline std::size_t sourceIndex(int i, int j, int uDim, int vDim) {
  if (i >= uDim)
    i -= uDim - 1;
  if (j >= vDim)
    j -= vDim - 1;
  return std::size_t(j) * uDim + i;
}

inline SurfaceDef prepareSurface(SurfaceDef s) {
  const int uDim = s.uDim, vDim = s.vDim;
  if (s.w.size() != s.cp.size())
    s.w.assign(s.cp.size(), 1.0);
  bool uPeriodic = s.uClosed && periodicDomain(s.uKnot, uDim, s.uOrder);
  for (int j = 0; uPeriodic && j < vDim; ++j) {
    const auto start = std::size_t(j) * uDim;
    uPeriodic = s.cp[start] == s.cp[start + uDim - 1] &&
                s.w[start] == s.w[start + uDim - 1];
  }
  bool vPeriodic = s.vClosed && periodicDomain(s.vKnot, vDim, s.vOrder);
  for (int i = 0; vPeriodic && i < uDim; ++i) {
    const auto end = std::size_t(vDim - 1) * uDim + i;
    vPeriodic = s.cp[i] == s.cp[end] && s.w[i] == s.w[end];
  }
  prepareKnots(s.uKnot, uDim, s.uOrder, uPeriodic);
  prepareKnots(s.vKnot, vDim, s.vOrder, vPeriodic);
  if (uPeriodic)
    s.uDim += s.uOrder - 2;
  if (vPeriodic)
    s.vDim += s.vOrder - 2;
  if (uDim != s.uDim || vDim != s.vDim) {
    auto points = std::move(s.cp);
    auto weights = std::move(s.w);
    s.cp.reserve(std::size_t(s.uDim) * s.vDim);
    s.w.reserve(std::size_t(s.uDim) * s.vDim);
    for (int j = 0; j < s.vDim; ++j)
      for (int i = 0; i < s.uDim; ++i) {
        const auto index = sourceIndex(i, j, uDim, vDim);
        s.cp.push_back(points[index]);
        s.w.push_back(weights[index]);
      }
  }
  return s;
}

inline bool validSurfaceDomain(const SurfaceDef& s) {
  return validControls(s.cp, s.w, s.weightMode) &&
         validKnotDomain(s.uKnot, s.uDim, s.uOrder) &&
         validKnotDomain(s.vKnot, s.vDim, s.vOrder);
}

inline SurfaceSample sampleSurface(const SurfaceDef& s, double u, double v) {
  auto sample = evalSurface(s.cp, s.w, s.uKnot, s.vKnot,
                            s.uDim, s.vDim, s.uOrder, s.vOrder,
                            std::lerp(s.uKnot[s.uOrder - 1], s.uKnot[s.uDim], u),
                            std::lerp(s.vKnot[s.vOrder - 1], s.vKnot[s.vDim], v),
                            s.weightMode);
  sample.uv = SFVec2f{(float)u, (float)v};
  return sample;
}

} // namespace detail

// segments+1 samples across the valid domain [knot[order-1], knot[numCP]].
inline std::vector<SFVec3f> tessellateCurve(const CurveDef& in, int segments) {
  if (in.order < 2 || (int)in.cp.size() < in.order || segments < 1) return {};
  const auto c = detail::prepareCurve(in);
  const int n = (int)c.cp.size();
  if (!detail::validKnotDomain(c.knot, n, c.order) ||
      !detail::validControls(c.cp, c.w, c.weightMode))
    return {};
  std::vector<double> basis(c.order);
  std::vector<SFVec3f> out;
  out.reserve(std::size_t(segments) + 1);
  for (int s = 0; s < segments; ++s) {
    const double u = std::lerp(c.knot[c.order - 1], c.knot[n], double(s) / segments);
    out.push_back(detail::curvePoint(c, u, basis.data()));
  }
  out.push_back(detail::curvePoint(c, c.knot[n], basis.data()));
  return out;
}

// Evaluate a curve at its normalized parameter (0..1). Returns false for an
// unusable definition; callers can then suppress the corresponding event.
namespace detail {
// `at` maps the prepared curve's domain [knot[order-1], knot[n]] to the
// parameter to evaluate.
template <typename At>
bool evalCurveWith(const CurveDef& in, double t, SFVec3f& point, At at) {
  if (in.order < 2 || in.cp.size() < std::size_t(in.order) || !std::isfinite(t))
    return false;
  const auto c = prepareCurve(in);
  const int n = static_cast<int>(c.cp.size());
  if (!validKnotDomain(c.knot, n, c.order) || !validControls(c.cp, c.w, c.weightMode))
    return false;
  const double u = at(c.knot[c.order - 1], c.knot[n], t);
  std::vector<double> basis(c.order);
  point = curvePoint(c, u, basis.data());
  return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}
} // namespace detail

// The curve at `fraction` of its valid domain (tessellation sampling).
inline bool evalCurve(const CurveDef& in, double fraction, SFVec3f& point) {
  return detail::evalCurveWith(in, fraction, point, [](double lo, double hi, double f) {
    return std::lerp(lo, hi, std::clamp(f, 0.0, 1.0));
  });
}

// The curve at knot parameter `u`, clamped to the valid domain. §27.4.7: an
// interpolator's set_fraction is this parameter; the knot vector plays the
// role of a conventional interpolator's key.
inline bool evalCurveAt(const CurveDef& in, double u, SFVec3f& point) {
  return detail::evalCurveWith(in, u, point, [](double lo, double hi, double t) {
    return std::clamp(t, lo, hi);
  });
}

// The unit tangent dC/du at knot parameter `u`, clamped to the valid domain,
// pointing towards the last knot (§27.4.5). Analytic: the homogeneous quotient
// rule, as evalSurface takes the surface tangents. At an interior knot the
// derivative is taken from above, at the domain's end from below. False for
// an unusable definition or a vanishing derivative.
inline bool evalCurveTangentAt(const CurveDef &in, double u, SFVec3f &tangent) {
  if (in.order < 2 || in.cp.size() < std::size_t(in.order) || !std::isfinite(u))
    return false;
  const auto c = detail::prepareCurve(in);
  const int n = static_cast<int>(c.cp.size());
  if (!detail::validKnotDomain(c.knot, n, c.order) ||
      !detail::validControls(c.cp, c.w, c.weightMode))
    return false;
  u = std::clamp(u, c.knot[c.order - 1], c.knot[n]);
  const int span = detail::findSpan(n, c.order, u, c.knot);
  std::vector<double> basis(c.order), derivatives(c.order);
  detail::basisFuns(span, u, c.order, c.knot, basis.data(), derivatives.data());
  long double h[4] = {}, d[4] = {};
  for (int a = 0; a < c.order; ++a) {
    const int idx = span - c.order + 1 + a;
    const long double w = c.w[idx];
    const long double scale = c.weightMode == NurbsWeightMode::Euclidean ? w : 1.0L;
    const long double p[4] = {scale * c.cp[idx].x, scale * c.cp[idx].y,
                              scale * c.cp[idx].z, w};
    for (int k = 0; k < 4; ++k) {
      h[k] += basis[a] * p[k];
      d[k] += derivatives[a] * p[k];
    }
  }
  if (!(h[3] > 0))
    return false;
  // d(H.xyz / H.w) = (dH.xyz - dH.w * C) / H.w; the positive H.w drops out
  // of the direction.
  long double t[3], terms = 0;
  for (int k = 0; k < 3; ++k) {
    t[k] = d[k] - d[3] * (h[k] / h[3]);
    terms = std::max(terms, std::abs(d[k]) + std::abs(d[3] * (h[k] / h[3])));
  }
  const long double largest = std::max({std::abs(t[0]), std::abs(t[1]), std::abs(t[2])});
  // A derivative that cancels to rounding noise is a cusp, not a tangent.
  if (!(largest > 1e-12L * terms) || !std::isfinite(double(largest)))
    return false;
  for (auto &value : t)
    value /= largest;
  const long double length = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
  tangent = {float(t[0] / length), float(t[1] / length), float(t[2] / length)};
  return true;
}

// The valid parameter domain [knot[order-1], knot[n]] after knot defaulting,
// or false when the curve cannot be evaluated.
inline bool curveDomain(const CurveDef& in, double& lo, double& hi) {
  if (in.order < 2 || in.cp.size() < std::size_t(in.order)) return false;
  const auto c = detail::prepareCurve(in);
  const int n = static_cast<int>(c.cp.size());
  if (!detail::validKnotDomain(c.knot, n, c.order)) return false;
  lo = c.knot[c.order - 1];
  hi = c.knot[n];
  return true;
}

inline std::vector<SurfaceSample> tessellateSurface(const SurfaceDef& in,
                                                    int uSeg, int vSeg) {
  if (!detail::hasSurfaceNet(in) || uSeg < 1 || vSeg < 1) return {};
  SurfaceDef s = detail::prepareSurface(in);
  if (!detail::validSurfaceDomain(s)) return {};
  std::vector<SurfaceSample> samples;
  const auto cols = std::size_t(uSeg) + 1, rows = std::size_t(vSeg) + 1;
  if (rows > samples.max_size() / cols)
    return {};
  samples.reserve(rows * cols);
  for (std::size_t j = 0; j < rows; ++j)
    for (std::size_t i = 0; i < cols; ++i)
      samples.push_back(
          detail::sampleSurface(s, double(i) / uSeg, double(j) / vSeg));
  return samples;
}

// Swept / swung surfaces (§27.4.4/.5). Both drive a 2D cross-section/profile
// control curve (X3DNurbsControlCurveNode) with a trajectory curve:
//   swept — place the 2D cross-section in the frame perpendicular to the local
//     trajectory tangent, at every trajectory sample (a circle swept along a
//     straight line is a cylinder).
//   swung — the classic swung surface S(u,v) = (px(u)*tx(v), px(u)*ty(v), py(u)):
//     the profile (px,py) is revolved about the Z axis, the trajectory's 2D
//     point supplying the radial direction (a line profile swung around a
//     circle is a surface of revolution).
struct Curve2DDef {
  std::vector<SFVec2f> cp;
  std::vector<double>  w;
  std::vector<double>  knot;
  int  order = 3;
  bool closed = false;
  NurbsWeightMode weightMode = NurbsWeightMode::Premultiplied;
};

// 2D control curve -> sample points, via the 3D evaluator lifted to z=0.
inline std::vector<SFVec2f> tessellateCurve2D(const Curve2DDef &in, int segments) {
  CurveDef c;
  c.cp.reserve(in.cp.size());
  for (const auto &p : in.cp) c.cp.push_back(SFVec3f{p.x, p.y, 0.0f});
  c.w = in.w; c.knot = in.knot; c.order = in.order; c.closed = in.closed;
  c.weightMode = in.weightMode;
  std::vector<SFVec2f> out;
  for (const auto &p : tessellateCurve(c, segments))
    out.push_back(SFVec2f{p.x, p.y});
  return out;
}

// Row-major (trajN rows x crossN cols) position grid of a swept surface.
inline std::vector<SFVec3f> sweptSurfaceGrid(const std::vector<SFVec2f> &cross,
                                             const std::vector<SFVec3f> &traj) {
  std::vector<SFVec3f> grid;
  const int cN = (int)cross.size(), tN = (int)traj.size();
  if (cN < 1 || tN < 2) return grid;
  grid.reserve((std::size_t)tN * cN);
  for (int j = 0; j < tN; ++j) {
    const SFVec3f &p0 = traj[j > 0 ? j - 1 : j];
    const SFVec3f &p1 = traj[j + 1 < tN ? j + 1 : j];
    float tx = p1.x - p0.x, ty = p1.y - p0.y, tz = p1.z - p0.z;
    float tl = std::sqrt(tx*tx + ty*ty + tz*tz);
    if (tl <= 1e-20f) { tx = 0; ty = 1; tz = 0; tl = 1; }
    tx /= tl; ty /= tl; tz /= tl;
    // Frame N = normalize(up x T), B = T x N. `up` switches away from Y when
    // the tangent is near-parallel to it so the cross product never degenerates.
    float ux = 0, uy = 1, uz = 0;
    if (std::fabs(ty) > 0.9f) { ux = 1; uy = 0; uz = 0; }
    float nx = uy*tz - uz*ty, ny = uz*tx - ux*tz, nz = ux*ty - uy*tx;
    float nl = std::sqrt(nx*nx + ny*ny + nz*nz);
    if (nl <= 1e-20f) { nx = 1; ny = 0; nz = 0; nl = 1; }
    nx /= nl; ny /= nl; nz /= nl;
    const float bx = ty*nz - tz*ny, by = tz*nx - tx*nz, bz = tx*ny - ty*nx;
    const SFVec3f &P = traj[j];
    for (int i = 0; i < cN; ++i) {
      const SFVec2f &c = cross[i];
      grid.push_back(SFVec3f{P.x + c.x*nx + c.y*bx,
                             P.y + c.x*ny + c.y*by,
                             P.z + c.x*nz + c.y*bz});
    }
  }
  return grid;
}

// Row-major (profN rows x trajN cols) position grid of a swung surface.
inline std::vector<SFVec3f> swungSurfaceGrid(const std::vector<SFVec2f> &profile,
                                             const std::vector<SFVec2f> &traj) {
  std::vector<SFVec3f> grid;
  const int pN = (int)profile.size(), tN = (int)traj.size();
  if (pN < 1 || tN < 1) return grid;
  grid.reserve((std::size_t)pN * tN);
  for (int u = 0; u < pN; ++u)
    for (int v = 0; v < tN; ++v)
      grid.push_back(SFVec3f{profile[u].x * traj[v].x,
                             profile[u].x * traj[v].y,
                             profile[u].y});
  return grid;
}

// X3D tessellation field -> segment count. >0: that many; <0: |t|*numCP; 0: 2*numCP.
inline int tessellationToSegments(int tess, int numCP) {
  const std::int64_t count =
      tess > 0 ? tess : (tess < 0 ? -std::int64_t(tess) : 2) * numCP;
  // The X3D fields are hints. Bound each axis before allocating a surface grid.
  return static_cast<int>(std::clamp<std::int64_t>(count, 1, 1024));
}

} // namespace x3d::runtime::extract::nurbs
#endif
