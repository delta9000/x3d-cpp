#include "NurbsEval.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <limits>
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

bool validOrder(int order, std::size_t controls) {
  return order >= 2 && order <= kMaxOrder && controls >= std::size_t(order);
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

// The point and unit normal of a homogeneous sum and its two derivatives, by
// the quotient rule: dP = (dS.xyz - dS.w * P) / S.w ; normal = dP/du x dP/dv.
static SurfaceSample projectSurface(const HomogeneousPoint &s, const HomogeneousPoint &du,
                                    const HomogeneousPoint &dv) {
  if (s.w == 0)
    return {};
  const double x = s.x / s.w, y = s.y / s.w, z = s.z / s.w;
  SFVec3f Pt{float(x), float(y), float(z)};
  // A tangent that cancels to the rounding of the float control points (at a
  // collapsed row, such as a pole) has no direction, only noise.
  const auto noise = [&](const HomogeneousPoint &d) {
    constexpr double kUlp = std::numeric_limits<float>::epsilon();
    return 2 * kUlp *
           (std::max({std::abs(d.x), std::abs(d.y), std::abs(d.z)}) +
            std::abs(d.w) * std::max({std::abs(x), std::abs(y), std::abs(z)}));
  };
  // The common denominator does not affect the normal direction. Scale both
  // tangents before the cross product to keep small and large patches alike.
  const double ux = du.x - du.w * x, uy = du.y - du.w * y, uz = du.z - du.w * z;
  const double vx = dv.x - dv.w * x, vy = dv.y - dv.w * y, vz = dv.z - dv.w * z;
  const double us = std::max({std::abs(ux), std::abs(uy), std::abs(uz)});
  const double vs = std::max({std::abs(vx), std::abs(vy), std::abs(vz)});
  SFVec3f nrm{};
  if (us > noise(du) && vs > noise(dv)) {
    const double nx = (uy / us) * (vz / vs) - (uz / us) * (vy / vs);
    const double ny = (uz / us) * (vx / vs) - (ux / us) * (vz / vs);
    const double nz = (ux / us) * (vy / vs) - (uy / us) * (vx / vs);
    const double length = std::hypot(nx, ny, nz);
    if (length > 1e-9)
      nrm = {float(nx / length), float(ny / length), float(nz / length)};
  }
  return SurfaceSample{ Pt, nrm, SFVec2f{0,0} };
}

// Rational surface point + analytic normal at (u,v).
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
  // Accumulate each of S, dS/du and dS/dv in its own pass to keep fewer
  // long-double values live. Each sum visits the control points in the same order.
  const auto sum = [&]<bool euclidean>(const double *uBasis, const double *vBasis) {
    HomogeneousPoint result;
    for (int b = 0; b <= pv; ++b) {
      const auto row = std::size_t(sv - pv + b) * uDim + (su - pu);
      for (int a = 0; a <= pu; ++a) {
        const auto idx = row + a;
        const double wi = w.empty() ? 1.0 : w[idx];
        const SFVec3f &point = cp[idx];
        const double n = uBasis[a] * vBasis[b];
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
  return projectSurface(s, du, dv);
}

bool hasSurfaceNet(const SurfaceDef &s) {
  return s.uDim > 0 && s.vDim > 0 && validOrder(s.uOrder, s.uDim) &&
         validOrder(s.vOrder, s.vDim) &&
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

// The most control points of an isocurve kept at once. A sample blends at most
// kMaxOrder consecutive ones, which land in different slots.
static constexpr int kIsocurveSlots = 1024;
static_assert(kIsocurveSlots >= kMaxOrder);

SurfaceSampler::SurfaceSampler(const SurfaceDef &s, Fixed axis, int cells)
    : surface_(s), uFixed_(axis == Fixed::U), cells_(std::max(cells, 1)) {
  const Axis u{s.uDim, s.uOrder, 1, &s.uKnot, s.uKnot[s.uOrder - 1], s.uKnot[s.uDim]};
  const Axis v{s.vDim, s.vOrder, std::size_t(s.uDim), &s.vKnot, s.vKnot[s.vOrder - 1],
               s.vKnot[s.vDim]};
  fixed_ = uFixed_ ? u : v;
  running_ = uFixed_ ? v : u;
  bases_.resize(std::size_t(cells_) + 1);
  baseValues_.resize(bases_.size() * 2 * running_.order);
  const auto slots = std::bit_ceil(unsigned(std::min(running_.dim, kIsocurveSlots)));
  for (auto &curve : curves_) {
    curve.values.resize(2 * std::size_t(fixed_.order));
    curve.tags.resize(slots);
    curve.points.resize(slots);
    curve.derivatives.resize(slots);
  }
}

// `values` receives the basis, then its derivative.
void SurfaceSampler::evaluate(const Axis &axis, double t, Basis &basis, double *values) {
  if (basis.t == t)
    return;
  const double parameter = std::lerp(axis.lo, axis.hi, t);
  const int span = findSpan(axis.dim, axis.order, parameter, *axis.knot);
  basisFuns(span, parameter, axis.order, *axis.knot, values, values + axis.order);
  basis = {t, span - axis.order + 1};
}

SurfaceSampler::Isocurve &SurfaceSampler::isocurve(double t) {
  if (curves_[recent_].basis.t != t) {
    recent_ ^= 1;
    auto &curve = curves_[recent_];
    if (curve.basis.t != t) {
      evaluate(fixed_, t, curve.basis, curve.values.data());
      std::fill(curve.tags.begin(), curve.tags.end(), -1);
    }
  }
  return curves_[recent_];
}

std::size_t SurfaceSampler::control(Isocurve &curve, int index) const {
  const auto slot = std::size_t(index) & (curve.tags.size() - 1);
  if (curve.tags[slot] == index)
    return slot;
  curve.tags[slot] = index;
  HomogeneousPoint point, derivative;
  const bool euclidean = surface_.weightMode == NurbsWeightMode::Euclidean;
  for (int k = 0; k < fixed_.order; ++k) {
    const auto source = std::size_t(curve.basis.first + k) * fixed_.stride +
                        std::size_t(index) * running_.stride;
    const SFVec3f &cp = surface_.cp[source];
    const double w = surface_.w[source], scale = euclidean ? w : 1.0;
    const HomogeneousPoint h{scale * cp.x, scale * cp.y, scale * cp.z, w};
    const double n = curve.values[k], d = curve.values[fixed_.order + k];
    point.x += n * h.x;
    point.y += n * h.y;
    point.z += n * h.z;
    point.w += n * h.w;
    derivative.x += d * h.x;
    derivative.y += d * h.y;
    derivative.z += d * h.z;
    derivative.w += d * h.w;
  }
  curve.points[slot] = point;
  curve.derivatives[slot] = derivative;
  return slot;
}

SurfaceSample SurfaceSampler::operator()(double u, double v) {
  const double along = uFixed_ ? v : u;
  auto &curve = isocurve(uFixed_ ? u : v);
  const auto cell = static_cast<std::size_t>(std::clamp(along, 0.0, 1.0) * cells_ + 0.5);
  double *values = baseValues_.data() + cell * 2 * running_.order;
  evaluate(running_, along, bases_[cell], values);
  HomogeneousPoint s, across, alongside;
  for (int k = 0; k < running_.order; ++k) {
    const auto slot = control(curve, bases_[cell].first + k);
    const HomogeneousPoint &p = curve.points[slot], &q = curve.derivatives[slot];
    const double n = values[k], d = values[running_.order + k];
    s.x += n * p.x;
    s.y += n * p.y;
    s.z += n * p.z;
    s.w += n * p.w;
    across.x += n * q.x;
    across.y += n * q.y;
    across.z += n * q.z;
    across.w += n * q.w;
    alongside.x += d * p.x;
    alongside.y += d * p.y;
    alongside.z += d * p.z;
    alongside.w += d * p.w;
  }
  auto sample = uFixed_ ? projectSurface(s, across, alongside)
                        : projectSurface(s, alongside, across);
  sample.uv = SFVec2f{(float)u, (float)v};
  return sample;
}

// The unit tangent of a prepared curve at `u`, inside its valid domain.
static bool curveTangent(const CurveDef &c, double u, SFVec3f &tangent) {
  const int span = findSpan(static_cast<int>(c.cp.size()), c.order, u, c.knot);
  std::vector<double> basis(c.order), derivatives(c.order);
  basisFuns(span, u, c.order, c.knot, basis.data(), derivatives.data());
  double h[4] = {}, d[4] = {};
  for (int a = 0; a < c.order; ++a) {
    const int idx = span - c.order + 1 + a;
    const double w = c.w[idx];
    const double scale = c.weightMode == NurbsWeightMode::Euclidean ? w : 1.0;
    const double p[4] = {scale * c.cp[idx].x, scale * c.cp[idx].y,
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
  double t[3], terms = 0;
  for (int k = 0; k < 3; ++k) {
    t[k] = d[k] - d[3] * (h[k] / h[3]);
    terms = std::max(terms, std::abs(d[k]) + std::abs(d[3] * (h[k] / h[3])));
  }
  const double largest = std::max({std::abs(t[0]), std::abs(t[1]), std::abs(t[2])});
  // A derivative that cancels to rounding noise is a cusp, not a tangent.
  if (!(largest > 1e-12 * terms) || !std::isfinite(double(largest)))
    return false;
  for (auto &value : t)
    value /= largest;
  const double length = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
  tangent = {float(t[0] / length), float(t[1] / length), float(t[2] / length)};
  return true;
}

} // namespace detail

std::vector<SFVec3f> tessellateCurve(const CurveDef& in, int segments) {
  if (!detail::validOrder(in.order, in.cp.size()) || segments < 1) return {};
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

bool evalCurveAt(const CurveDef& in, double u, SFVec3f& point) {
  return detail::evalCurveWith(in, u, point, [](double lo, double hi, double t) {
    return std::clamp(t, lo, hi);
  });
}

bool evalCurveTangentAt(const CurveDef &in, double u, SFVec3f &tangent) {
  if (!detail::validOrder(in.order, in.cp.size()) || !std::isfinite(u))
    return false;
  const auto c = detail::prepareCurve(in);
  const int n = static_cast<int>(c.cp.size());
  if (!detail::validKnotDomain(c.knot, n, c.order) ||
      !detail::validControls(c.cp, c.w, c.weightMode))
    return false;
  u = std::clamp(u, c.knot[c.order - 1], c.knot[n]);
  return detail::curveTangent(c, u, tangent);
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
  detail::SurfaceSampler sample(s, detail::SurfaceSampler::Fixed::V, uSeg);
  for (std::size_t j = 0; j < rows; ++j)
    for (std::size_t i = 0; i < cols; ++i)
      samples.push_back(sample(double(i) / uSeg, double(j) / vSeg));
  return samples;
}

static CurveDef liftCurve(const Curve2DDef &in) {
  CurveDef c;
  c.cp.reserve(in.cp.size());
  for (const auto &p : in.cp) c.cp.push_back(SFVec3f{p.x, p.y, 0.0f});
  c.w = in.w; c.knot = in.knot; c.order = in.order; c.closed = in.closed;
  c.weightMode = in.weightMode;
  return c;
}

std::vector<SFVec2f> tessellateCurve2D(const Curve2DDef &in, int segments) {
  std::vector<SFVec2f> out;
  for (const auto &p : tessellateCurve(liftCurve(in), segments))
    out.push_back(SFVec2f{p.x, p.y});
  return out;
}

std::vector<SFVec2f> curveTangents2D(const Curve2DDef &in,
                                    const std::vector<SFVec2f> &samples) {
  const int segments = static_cast<int>(samples.size()) - 1;
  const CurveDef lifted = liftCurve(in);
  if (!detail::validOrder(lifted.order, lifted.cp.size()) || segments < 1)
    return {};
  const auto c = detail::prepareCurve(lifted);
  const int n = static_cast<int>(c.cp.size());
  if (!detail::validKnotDomain(c.knot, n, c.order) ||
      !detail::validControls(c.cp, c.w, c.weightMode))
    return {};
  const double lo = c.knot[c.order - 1], hi = c.knot[n];
  const double step = (hi - lo) * 1e-6;
  // The directions just before and just after a sample: they differ at a
  // corner, and exist beside a cusp that has none itself.
  const auto beside = [&](double u, SFVec3f &sum) {
    SFVec3f t{};
    if (!detail::curveTangent(c, std::clamp(u, lo, hi), t)) return;
    sum = {sum.x + t.x, sum.y + t.y, 0};
  };
  std::vector<SFVec2f> out;
  out.reserve(std::size_t(segments) + 1);
  const auto push = [&](SFVec3f sum) {
    const float length = std::hypot(sum.x, sum.y);
    out.push_back(length > 1e-6f ? SFVec2f{sum.x / length, sum.y / length} : SFVec2f{});
  };
  // A curve that ends where it starts is one loop, smoothed like any other
  // point of it.
  SFVec3f first{}, last{};
  // Measure the gap relative to the sampled curve. A translation away
  // from the origin must not join the ends of an open profile.
  const auto &begin = samples.front(), &end = samples.back();
  double reach = 0;
  for (const auto &p : samples)
    reach = std::max({reach, std::abs(double(p.x) - begin.x), std::abs(double(p.y) - begin.y)});
  const bool loop = std::hypot(double(begin.x) - end.x, double(begin.y) - end.y) <= 1e-6 * reach;
  beside(lo + step, first);
  beside(hi - step, last);
  const SFVec3f both{first.x + last.x, first.y + last.y, 0};
  for (int s = 0; s <= segments; ++s) {
    if (s == 0 || s == segments) {
      push(loop ? both : s == 0 ? first : last);
      continue;
    }
    const double u = std::lerp(lo, hi, double(s) / segments);
    SFVec3f sum{};
    beside(u - step, sum);
    beside(u + step, sum);
    push(sum);
  }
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

void fitSurfaceWork(int &uSeg, int &vSeg, double perSample) {
  const double work = (uSeg + 1.0) * (vSeg + 1.0) * perSample;
  if (!(work > kMaxSurfaceWork)) return;
  const double scale = std::sqrt(kMaxSurfaceWork / work);
  uSeg = std::max(1, static_cast<int>(uSeg * scale));
  vSeg = std::max(1, static_cast<int>(vSeg * scale));
}

int tessellationToSegments(int tess, int numCP) {
  const std::int64_t count =
      tess > 0 ? tess : (tess < 0 ? -std::int64_t(tess) : 2) * numCP;
  // The X3D fields are hints. Bound each axis before allocating a surface grid.
  return static_cast<int>(std::clamp<std::int64_t>(count, 1, 1024));
}

} // namespace x3d::runtime::extract::nurbs
