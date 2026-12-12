#include "NurbsEval.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <utility>

namespace x3d::runtime::extract::nurbs {

namespace detail {

std::vector<double> clampedKnots(int n, int order) {
  std::vector<double> k(n + order, 0.0);
  int interior = n - order;               // = n - order interior knots
  for (int i = 0; i < order; ++i) k[i] = 0.0;
  for (int i = 0; i < order; ++i) k[n + i] = 1.0;
  for (int i = 1; i <= interior; ++i) k[order - 1 + i] = double(i) / double(interior + 1);
  return k;
}

bool periodicDomain(const std::vector<double> &knots, int n, int order) {
  if (knots.size() != std::size_t(n) + order)
    return true;
  return knots.front() < knots[order - 1] && knots[n] < knots.back();
}

void prepareKnots(std::vector<double> &knots, int n, int order,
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
int findSpan(int numCP, int order, double u, const std::vector<double>& knot) {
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
double intervalRatio(double a, double b, double lo, double hi) {
  const double delta = b - a, width = hi - lo;
  if (std::isfinite(delta) && std::isfinite(width))
    return delta / width;
  return (b / 2 - a / 2) / (hi / 2 - lo / 2);
}

// Cox-de Boor recurrence. At the last degree the lower-degree basis also
// gives the first derivatives with respect to the local span fraction.
void basisFuns(int span, double u, int order,
               const std::vector<double> &knot, double *basis,
               double *derivatives) {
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

bool validKnotDomain(const std::vector<double>& knot, int n, int order) {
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

// Rational surface point + analytic normal at (u,v). Homogeneous accumulation
// then quotient rule: dP = (dS.xyz - dS.w * P) / S.w ; normal = dP/du x dP/dv.
SurfaceSample evalSurface(const std::vector<SFVec3f>& cp,
                          const std::vector<double>& w,
                          const std::vector<double>& uKnot,
                          const std::vector<double>& vKnot,
                          int uDim, int vDim, int uOrder, int vOrder,
                          double u, double v,
                          NurbsWeightMode mode) {
  int pu = uOrder - 1, pv = vOrder - 1;
  int su = findSpan(uDim, uOrder, u, uKnot);
  int sv = findSpan(vDim, vOrder, v, vKnot);
  std::vector<double> Nu(uOrder), dNu(uOrder), Nv(vOrder), dNv(vOrder);
  basisFuns(su, u, uOrder, uKnot, Nu.data(), dNu.data());
  basisFuns(sv, v, vOrder, vKnot, Nv.data(), dNv.data());
  struct HomogeneousPoint {
    long double x = 0, y = 0, z = 0, w = 0;
  };
  // Accumulate each of S, dS/du and dS/dv in its own pass to keep fewer
  // long-double values live. Each sum visits the control points in the same order.
  const auto sum = [&]<bool euclidean>(const double *uBasis, const double *vBasis) {
    HomogeneousPoint result;
    for (int b = 0; b <= pv; ++b) {
      const auto row = std::size_t(sv - pv + b) * uDim + (su - pu);
      for (int a = 0; a <= pu; ++a) {
        const auto idx = row + a;
        const long double wi = w.empty() ? 1.0 : w[idx];
        const SFVec3f &point = cp[idx];
        const long double n = uBasis[a] * vBasis[b];
        if constexpr (euclidean) {
          result.x += n * (wi * point.x);
          result.y += n * (wi * point.y);
          result.z += n * (wi * point.z);
        } else {
          result.x += n * point.x;
          result.y += n * point.y;
          result.z += n * point.z;
        }
        result.w += n * wi;
      }
    }
    return result;
  };
  const auto evaluate = [&]<bool euclidean>() {
    return std::array{sum.template operator()<euclidean>(Nu.data(), Nv.data()),
                      sum.template operator()<euclidean>(dNu.data(), Nv.data()),
                      sum.template operator()<euclidean>(Nu.data(), dNv.data())};
  };
  const auto [s, du, dv] = mode == NurbsWeightMode::Euclidean
                              ? evaluate.template operator()<true>()
                              : evaluate.template operator()<false>();
  if (s.w == 0)
    return {};
  const long double x = s.x / s.w, y = s.y / s.w, z = s.z / s.w;
  SFVec3f Pt{float(x), float(y), float(z)};
  // The common denominator does not affect the normal direction. Scale both
  // tangents before the cross product to keep small and large patches alike.
  const long double ux = du.x - du.w * x, uy = du.y - du.w * y, uz = du.z - du.w * z;
  const long double vx = dv.x - dv.w * x, vy = dv.y - dv.w * y, vz = dv.z - dv.w * z;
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

bool hasSurfaceNet(const SurfaceDef &s) {
  return s.uOrder >= 2 && s.vOrder >= 2 && s.uDim >= s.uOrder &&
         s.vDim >= s.vOrder &&
         std::int64_t(s.uDim) * s.vDim == std::int64_t(s.cp.size());
}

std::size_t sourceIndex(int i, int j, int uDim, int vDim) {
  if (i >= uDim)
    i -= uDim - 1;
  if (j >= vDim)
    j -= vDim - 1;
  return std::size_t(j) * uDim + i;
}

SurfaceDef prepareSurface(SurfaceDef s) {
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

bool validSurfaceDomain(const SurfaceDef& s) {
  return validControls(s.cp, s.w, s.weightMode) &&
         validKnotDomain(s.uKnot, s.uDim, s.uOrder) &&
         validKnotDomain(s.vKnot, s.vDim, s.vOrder);
}

SurfaceSample sampleSurface(const SurfaceDef& s, double u, double v) {
  auto sample = evalSurface(s.cp, s.w, s.uKnot, s.vKnot,
                            s.uDim, s.vDim, s.uOrder, s.vOrder,
                            std::lerp(s.uKnot[s.uOrder - 1], s.uKnot[s.uDim], u),
                            std::lerp(s.vKnot[s.vOrder - 1], s.vKnot[s.vDim], v),
                            s.weightMode);
  sample.uv = SFVec2f{(float)u, (float)v};
  return sample;
}

} // namespace detail

std::vector<SFVec3f> tessellateCurve(const CurveDef& in, int segments) {
  if (in.order < 2 || (int)in.cp.size() < in.order || segments < 1) return {};
  const auto c = detail::prepareCurve(in);
  const int n = (int)c.cp.size();
  if (!detail::validKnotDomain(c.knot, n, c.order) ||
      !detail::validControls(c.cp, c.w, c.weightMode))
    return {};
  std::vector<double> basis(c.order);
  std::vector<SFVec3f> out;
  out.reserve(std::size_t(segments) + 1);
  const double lo = c.knot[c.order - 1], hi = c.knot[n];
  const double *knots = c.knot.data();
  int span = c.order - 1, lastSpan = n - 1;
  // Stay inside the last nonempty span even if lerp rounds a sample to hi.
  while (knots[lastSpan] == hi)
    --lastSpan;
  // Samples are monotone. Reuse the current or next span, and use binary
  // search when a sample skips spans, including repeated interior knots.
  for (int s = 0; s < segments; ++s) {
    const double u = std::lerp(lo, hi, double(s) / segments);
    if (span < lastSpan && u >= knots[span + 1]) {
      ++span;
      if (span < lastSpan && u >= knots[span + 1]) {
        const auto next = std::upper_bound(knots + span + 1, knots + lastSpan + 1, u);
        span = static_cast<int>(next - knots) - 1;
      }
    }
    out.push_back(detail::curvePoint(c, span, u, basis.data()));
  }
  out.push_back(detail::curvePoint(c, lastSpan, hi, basis.data()));
  return out;
}

bool evalCurve(const CurveDef& in, double fraction, SFVec3f& point) {
  return detail::evalCurveWith(in, fraction, point, [](double lo, double hi, double f) {
    return std::lerp(lo, hi, std::clamp(f, 0.0, 1.0));
  });
}

bool evalCurveAt(const CurveDef& in, double u, SFVec3f& point) {
  return detail::evalCurveWith(in, u, point, [](double lo, double hi, double t) {
    return std::clamp(t, lo, hi);
  });
}

bool evalCurveTangentAt(const CurveDef &in, double u, SFVec3f &tangent) {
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

bool curveDomain(const CurveDef& in, double& lo, double& hi) {
  if (in.order < 2 || in.cp.size() < std::size_t(in.order)) return false;
  const auto c = detail::prepareCurve(in);
  const int n = static_cast<int>(c.cp.size());
  if (!detail::validKnotDomain(c.knot, n, c.order)) return false;
  lo = c.knot[c.order - 1];
  hi = c.knot[n];
  return true;
}

std::vector<SurfaceSample> tessellateSurface(const SurfaceDef& in,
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

std::vector<SFVec2f> tessellateCurve2D(const Curve2DDef &in, int segments) {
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

std::vector<SFVec3f> swungSurfaceGrid(const std::vector<SFVec2f> &profile,
                                      const std::vector<SFVec2f> &traj) {
  std::vector<SFVec3f> grid;
  const int pN = (int)profile.size(), tN = (int)traj.size();
  if (pN < 1 || tN < 1) return grid;
  grid.reserve((std::size_t)pN * tN);
  for (int u = 0; u < pN; ++u)
    for (int v = 0; v < tN; ++v)
      grid.push_back(SFVec3f{profile[u].x * traj[v].x,
                             profile[u].y,
                             profile[u].x * traj[v].y});
  return grid;
}

int tessellationToSegments(int tess, int numCP) {
  const std::int64_t count =
      tess > 0 ? tess : (tess < 0 ? -std::int64_t(tess) : 2) * numCP;
  // The X3D fields are hints. Bound each axis before allocating a surface grid.
  return static_cast<int>(std::clamp<std::int64_t>(count, 1, 1024));
}

} // namespace x3d::runtime::extract::nurbs
