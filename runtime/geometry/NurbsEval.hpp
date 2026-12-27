#ifndef X3D_RUNTIME_EXTRACT_NURBSEVAL_HPP
#define X3D_RUNTIME_EXTRACT_NURBSEVAL_HPP

// Node-free NURBS evaluation: Cox-de Boor basis, rational (weighted) curves and
// surfaces with analytic normals. Operates on plain arrays — no X3D-node or
// MeshBuilder dependency.
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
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
std::vector<double> clampedKnots(int n, int order);

// A periodic net repeats its first point at the seam. Complete it with the
// remaining order-2 points and continue the authored knot spacing.
bool periodicDomain(const std::vector<double> &knots, int n, int order);

void prepareKnots(std::vector<double> &knots, int n, int order,
                  bool periodic);

int findSpan(int numCP, int order, double u, const std::vector<double>& knot);

double intervalRatio(double a, double b, double lo, double hi);

void basisFuns(int span, double u, int order,
               const std::vector<double> &knot, double *basis,
               double *derivatives = nullptr);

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

// The largest order evaluated. A basis costs order^2 per sample, and an order
// comes from the scene; authored curves stay below 10 or so.
inline constexpr int kMaxOrder = 128;

// An order of 2 to kMaxOrder with at least that many control points.
bool validOrder(int order, std::size_t controls);

bool validKnotDomain(const std::vector<double>& knot, int n, int order);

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
Point curvePoint(const BasicCurveDef<Point>& c, int span, double u, double* basis) {
  basisFuns(span, u, c.order, c.knot, basis);
  double x = 0, y = 0, z = 0, w = 0;
  for (int a = 0; a < c.order; ++a) {
    int idx = span - c.order + 1 + a;
    const double b = basis[a], weighted = b * c.w[idx];
    const double num =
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

template <typename Point>
Point curvePoint(const BasicCurveDef<Point>& c, double u, double* basis) {
  return curvePoint(c, findSpan((int)c.cp.size(), c.order, u, c.knot), u, basis);
}

SurfaceSample evalSurface(const std::vector<SFVec3f>& cp,
                          const std::vector<double>& w,
                          const std::vector<double>& uKnot,
                          const std::vector<double>& vKnot,
                          int uDim, int vDim, int uOrder, int vOrder,
                          double u, double v,
                          NurbsWeightMode mode = NurbsWeightMode::Premultiplied);

bool hasSurfaceNet(const SurfaceDef &s);

// Row-major index in the original net, including the repeated boundary point.
std::size_t sourceIndex(int i, int j, int uDim, int vDim);

SurfaceDef prepareSurface(SurfaceDef s);

bool validSurfaceDomain(const SurfaceDef& s);

SurfaceSample sampleSurface(const SurfaceDef& s, double u, double v);

struct HomogeneousPoint {
  double x = 0, y = 0, z = 0, w = 0;
};

// Samples a prepared surface at many points of one grid. At a fixed parameter
// on one axis the control net reduces to the control points of a curve, so
// samples that share that parameter blend `order` points instead of
// uOrder * vOrder. Samples may come in any order; following the grid is fast.
class SurfaceSampler {
public:
  enum class Fixed { U, V };

  // `s` must outlive the sampler. `cells` is the grid's segment count along
  // the axis that is not fixed, whose bases are kept.
  SurfaceSampler(const SurfaceDef &s, Fixed axis, int cells);

  // The surface at fractions [0, 1] of the domain, as sampleSurface gives it.
  SurfaceSample operator()(double u, double v);

private:
  struct Axis {
    int dim, order;
    std::size_t stride;
    const std::vector<double> *knot;
    double lo, hi;
  };
  struct Basis {
    double t = std::numeric_limits<double>::quiet_NaN();
    int first = 0; // the first control point it blends
  };
  // A surface curve at a fixed parameter, with its cross derivative.
  // Its control points are computed when a sample first needs them.
  struct Isocurve {
    Basis basis;
    std::vector<double> values;
    std::vector<int> tags;
    std::vector<HomogeneousPoint> points, derivatives;
  };

  static void evaluate(const Axis &axis, double t, Basis &basis, double *values);
  Isocurve &isocurve(double t);
  std::size_t control(Isocurve &curve, int index) const;

  const SurfaceDef &surface_;
  bool uFixed_;
  Axis fixed_, running_;
  int cells_;
  std::vector<Basis> bases_;
  std::vector<double> baseValues_;
  // Triangulated trims alternate between the two sides of a strip.
  Isocurve curves_[2];
  int recent_ = 0;
};

// `at` maps the prepared curve's domain [knot[order-1], knot[n]] to the
// parameter to evaluate.
template <typename At>
bool evalCurveWith(const CurveDef& in, double t, SFVec3f& point, At at) {
  if (!validOrder(in.order, in.cp.size()) || !std::isfinite(t))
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

// segments+1 samples across the valid domain [knot[order-1], knot[numCP]].
std::vector<SFVec3f> tessellateCurve(const CurveDef& in, int segments);

// The curve at knot parameter `u`, clamped to the valid domain. §27.4.7: an
// interpolator's set_fraction is this parameter; the knot vector plays the
// role of a conventional interpolator's key.
bool evalCurveAt(const CurveDef& in, double u, SFVec3f& point);

// The unit tangent dC/du at knot parameter `u`, clamped to the valid domain,
// pointing towards the last knot (§27.4.5). Analytic: the homogeneous quotient
// rule, as evalSurface takes the surface tangents. At an interior knot the
// derivative is taken from above, at the domain's end from below. False for
// an unusable definition or a vanishing derivative.
bool evalCurveTangentAt(const CurveDef &in, double u, SFVec3f &tangent);

std::vector<SurfaceSample> tessellateSurface(const SurfaceDef& in,
                                             int uSeg, int vSeg);

// Swept / swung surfaces (§27.4.10/.11). Both drive a 2D cross-section/profile
// control curve (X3DNurbsControlCurveNode) with a trajectory curve:
//   swept — MeshBuilder places the tessellated cross-section in the Extrusion
//     SCP of every trajectory sample (a circle swept along a straight line is a
//     cylinder).
//   swung — the profile gives (radius, height) in the YZ plane. The
//     trajectory gives (x, z), so the swing is around the Y axis.
struct Curve2DDef {
  std::vector<SFVec2f> cp;
  std::vector<double>  w;
  std::vector<double>  knot;
  int  order = 3;
  bool closed = false;
  NurbsWeightMode weightMode = NurbsWeightMode::Premultiplied;
};

// 2D control curve -> sample points, via the 3D evaluator lifted to z=0.
std::vector<SFVec2f> tessellateCurve2D(const Curve2DDef &in, int segments);

// The unit tangent at each point tessellateCurve2D returns, towards the last
// knot. A corner takes the mean of its two directions, as do the ends of a
// curve that closes on itself. Zero where no direction exists.
std::vector<SFVec2f> curveTangents2D(const Curve2DDef &in,
                                    const std::vector<SFVec2f> &samples);

// Row-major (profN rows x trajN cols) position grid of a swung surface.
std::vector<SFVec3f> swungSurfaceGrid(const std::vector<SFVec2f> &profile,
                                      const std::vector<SFVec2f> &traj);

// X3D tessellation field -> segment count. >0: that many; <0: |t|*numCP; 0: 2*numCP.
int tessellationToSegments(int tess, int numCP);

// Basis products one surface may cost, and the reduction of a surface grid's
// segment counts, which are hints, to stay within it. `perSample` is the number
// of control points one sample blends, over the surface and its texture nets.
inline constexpr double kMaxSurfaceWork = 1 << 28;
void fitSurfaceWork(int &uSeg, int &vSeg, double perSample);

} // namespace x3d::runtime::extract::nurbs
#endif
