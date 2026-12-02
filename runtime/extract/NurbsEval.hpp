#ifndef X3D_RUNTIME_EXTRACT_NURBSEVAL_HPP
#define X3D_RUNTIME_EXTRACT_NURBSEVAL_HPP

// Node-free NURBS evaluation: Cox-de Boor basis, rational (weighted) curves and
// surfaces with analytic normals. Operates on plain arrays — no X3D-node or
// MeshBuilder dependency.
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <vector>
#include <cmath>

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

// Uniform unclamped (periodic) knots: 0,1,...,M+order-1 (length M+order).
inline std::vector<double> periodicKnots(int M, int order) {
  std::vector<double> k(M + order);
  for (int i = 0; i < M + order; ++i) k[i] = double(i);
  return k;
}

// Knot span containing u, for `numCP` control points. Clamps to [knot[p], knot[numCP]].
inline int findSpan(int numCP, int order, double u, const std::vector<double>& knot) {
  int p = order - 1, nHigh = numCP - 1;
  if (u >= knot[nHigh + 1]) return nHigh;
  if (u <= knot[p]) return p;
  int lo = p, hi = nHigh + 1, mid = (lo + hi) / 2;
  while (u < knot[mid] || u >= knot[mid + 1]) {
    if (u < knot[mid]) hi = mid; else lo = mid;
    mid = (lo + hi) / 2;
  }
  return mid;
}

// Nonzero basis functions N[0..p] at span i (Cox-de Boor, PT A2.2). The
// `denom != 0` guard implements the 0/0 -> 0 convention at repeated knots.
inline void basisFuns(int i, double u, int order, const std::vector<double>& knot,
                      double* N) {
  int p = order - 1;
  std::vector<double> left(order, 0.0), right(order, 0.0);
  N[0] = 1.0;
  for (int j = 1; j <= p; ++j) {
    left[j]  = u - knot[i + 1 - j];
    right[j] = knot[i + j] - u;
    double saved = 0.0;
    for (int r = 0; r < j; ++r) {
      double denom = right[r + 1] + left[j - r];
      double temp = denom != 0.0 ? N[r] / denom : 0.0;
      N[r] = saved + right[r + 1] * temp;
      saved = left[j - r] * temp;
    }
    N[j] = saved;
  }
}

// Resolve weights + knots; apply closed/periodic wrap (X3D: wrap only when the
// first and last control points differ, else it is already a closed clamped loop).
template <typename Point>
BasicCurveDef<Point> prepareCurve(const BasicCurveDef<Point>& in) {
  auto c = in;
  int n = (int)c.cp.size();
  if ((int)c.w.size() != n) c.w.assign(n, 1.0);
  const bool endsDiffer = n >= 2 &&
      (c.cp.front().x != c.cp.back().x || c.cp.front().y != c.cp.back().y ||
       c.cp.front().z != c.cp.back().z);
  if (c.closed && endsDiffer) {
    int p = c.order - 1;
    for (int i = 0; i < p; ++i) { c.cp.push_back(c.cp[i]); c.w.push_back(c.w[i]); }
    c.knot = periodicKnots((int)c.cp.size(), c.order);
  } else if ((int)c.knot.size() != n + c.order) {
    c.knot = clampedKnots(n, c.order);
  }
  return c;
}

inline bool validKnotDomain(const std::vector<double>& knot, int n, int order) {
  return std::all_of(knot.begin(), knot.end(), [](double k) { return std::isfinite(k); }) &&
         std::is_sorted(knot.begin(), knot.end()) &&
         knot[order - 1] < knot[n] && std::isfinite(knot[n] - knot[order - 1]);
}

template <typename Point>
Point curvePoint(const BasicCurveDef<Point>& c, double u, double* basis) {
  int span = findSpan((int)c.cp.size(), c.order, u, c.knot);
  basisFuns(span, u, c.order, c.knot, basis);
  double x = 0, y = 0, z = 0, w = 0;
  for (int a = 0; a < c.order; ++a) {
    int idx = span - c.order + 1 + a;
    const double b = basis[a], weighted = b * c.w[idx];
    const double num = c.weightMode == NurbsWeightMode::Euclidean ? weighted : b;
    x += num * c.cp[idx].x;
    y += num * c.cp[idx].y;
    z += num * c.cp[idx].z;
    w += weighted;
  }
  const double inv = std::abs(w) > 1e-20 ? 1.0 / w : 0.0;
  using Scalar = decltype(Point::x);
  return Point{(Scalar)(x * inv), (Scalar)(y * inv), (Scalar)(z * inv)};
}

// Basis funcs N[0..p] and first derivatives dN[0..p] at span i (PT A2.3, d=1).
// Verified against symbolic D[BSplineBasis] to machine epsilon.
inline void dersBasisFuns1(int i, double u, int order,
                           const std::vector<double>& knot, double* N, double* dN) {
  int p = order - 1;
  std::vector<std::vector<double>> ndu(order, std::vector<double>(order, 0.0));
  std::vector<double> left(order, 0.0), right(order, 0.0);
  ndu[0][0] = 1.0;
  for (int j = 1; j <= p; ++j) {
    left[j]  = u - knot[i + 1 - j];
    right[j] = knot[i + j] - u;
    double saved = 0.0;
    for (int r = 0; r < j; ++r) {
      double denom = right[r + 1] + left[j - r];
      ndu[j][r] = denom;
      double temp = denom != 0.0 ? ndu[r][j - 1] / denom : 0.0;
      ndu[r][j] = saved + right[r + 1] * temp;
      saved = left[j - r] * temp;
    }
    ndu[j][j] = saved;
  }
  for (int j = 0; j <= p; ++j) N[j] = ndu[j][p];
  for (int r = 0; r <= p; ++r) {
    double der = 0.0; int rk = r - 1, pk = p - 1;
    if (r >= 1 && ndu[pk + 1][rk] != 0.0) der += (1.0 / ndu[pk + 1][rk]) * ndu[rk][pk];
    if (r <= pk && ndu[pk + 1][r]  != 0.0) der += (-1.0 / ndu[pk + 1][r]) * ndu[r][pk];
    dN[r] = der * double(p);
  }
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
  dersBasisFuns1(su, u, uOrder, uKnot, Nu.data(), dNu.data());
  dersBasisFuns1(sv, v, vOrder, vKnot, Nv.data(), dNv.data());
  double Sx=0,Sy=0,Sz=0,Sw=0, Ux=0,Uy=0,Uz=0,Uw=0, Vx=0,Vy=0,Vz=0,Vw=0;
  for (int b = 0; b <= pv; ++b) {
    int jv = sv - pv + b;
    for (int a = 0; a <= pu; ++a) {
      int iu = su - pu + a, idx = iu + jv * uDim;
      double wi = w.empty() ? 1.0 : w[idx];
      const SFVec3f& P = cp[idx];
      // Premultiplied: cp already holds w*P, use verbatim. Euclidean: scale by w.
      double sc = mode == NurbsWeightMode::Euclidean ? wi : 1.0;
      double hx=sc*P.x, hy=sc*P.y, hz=sc*P.z, hw=wi;
      double nN=Nu[a]*Nv[b], nU=dNu[a]*Nv[b], nV=Nu[a]*dNv[b];
      Sx+=nN*hx; Sy+=nN*hy; Sz+=nN*hz; Sw+=nN*hw;
      Ux+=nU*hx; Uy+=nU*hy; Uz+=nU*hz; Uw+=nU*hw;
      Vx+=nV*hx; Vy+=nV*hy; Vz+=nV*hz; Vw+=nV*hw;
    }
  }
  // Guard the rational denominator: author weights should be > 0, but a
  // degenerate/zero weight set must not emit NaN/inf (which would poison the AABB).
  double inv = std::abs(Sw) > 1e-20 ? 1.0 / Sw : 0.0;
  SFVec3f Pt{ (float)(Sx*inv), (float)(Sy*inv), (float)(Sz*inv) };
  double dUx=(Ux-Uw*Sx*inv)*inv, dUy=(Uy-Uw*Sy*inv)*inv, dUz=(Uz-Uw*Sz*inv)*inv;
  double dVx=(Vx-Vw*Sx*inv)*inv, dVy=(Vy-Vw*Sy*inv)*inv, dVz=(Vz-Vw*Sz*inv)*inv;
  SFVec3f nrm{ (float)(dUy*dVz-dUz*dVy),
               (float)(dUz*dVx-dUx*dVz),
               (float)(dUx*dVy-dUy*dVx) };
  double len = std::sqrt((double)nrm.x*nrm.x + (double)nrm.y*nrm.y + (double)nrm.z*nrm.z);
  if (len > 1e-20) { nrm.x/=(float)len; nrm.y/=(float)len; nrm.z/=(float)len; }
  return SurfaceSample{ Pt, nrm, SFVec2f{0,0} };
}

inline SurfaceDef prepareSurface(const SurfaceDef& in) {
  SurfaceDef s = in;
  if ((int)s.w.size() != s.uDim * s.vDim) s.w.assign(s.uDim * s.vDim, 1.0);

  // Periodic wrap only when the boundary control points differ (mirrors the
  // curve's `endsDiffer` guard). An author-supplied already-closed net (column 0
  // == last column, or row 0 == last row) is left as a clamped loop — wrapping it
  // would duplicate the coincident boundary into zero-area sliver triangles.
  auto uEndsDiffer = [&]() {
    for (int j = 0; j < s.vDim; ++j) {
      const SFVec3f& a = s.cp[0 + j * s.uDim];
      const SFVec3f& b = s.cp[(s.uDim - 1) + j * s.uDim];
      if (a.x != b.x || a.y != b.y || a.z != b.z) return true;
    }
    return false;
  };

  // u-direction periodic wrap: append first (uOrder-1) columns of every row.
  if (s.uClosed && s.uDim >= 2 && uEndsDiffer()) {
    int pu = s.uOrder - 1, nu = s.uDim + pu;
    std::vector<SFVec3f> cp2(nu * s.vDim);
    std::vector<double>  w2(nu * s.vDim);
    for (int j = 0; j < s.vDim; ++j)
      for (int i = 0; i < nu; ++i) {
        int src = (i < s.uDim ? i : i - s.uDim) + j * s.uDim;
        cp2[i + j * nu] = s.cp[src];
        w2[i + j * nu]  = s.w[src];
      }
    s.cp = std::move(cp2); s.w = std::move(w2); s.uDim = nu;
    s.uKnot = periodicKnots(s.uDim, s.uOrder);
  } else if ((int)s.uKnot.size() != s.uDim + s.uOrder) {
    s.uKnot = clampedKnots(s.uDim, s.uOrder);
  }

  // v-direction periodic wrap: append first (vOrder-1) rows (uDim may have grown).
  auto vEndsDiffer = [&]() {
    for (int i = 0; i < s.uDim; ++i) {
      const SFVec3f& a = s.cp[i + 0 * s.uDim];
      const SFVec3f& b = s.cp[i + (s.vDim - 1) * s.uDim];
      if (a.x != b.x || a.y != b.y || a.z != b.z) return true;
    }
    return false;
  };
  if (s.vClosed && s.vDim >= 2 && vEndsDiffer()) {
    int pv = s.vOrder - 1, nv = s.vDim + pv;
    std::vector<SFVec3f> cp2(s.uDim * nv);
    std::vector<double>  w2(s.uDim * nv);
    for (int j = 0; j < nv; ++j) {
      int srcj = (j < s.vDim ? j : j - s.vDim);
      for (int i = 0; i < s.uDim; ++i) {
        cp2[i + j * s.uDim] = s.cp[i + srcj * s.uDim];
        w2[i + j * s.uDim]  = s.w[i + srcj * s.uDim];
      }
    }
    s.cp = std::move(cp2); s.w = std::move(w2); s.vDim = nv;
    s.vKnot = periodicKnots(s.vDim, s.vOrder);
  } else if ((int)s.vKnot.size() != s.vDim + s.vOrder) {
    s.vKnot = clampedKnots(s.vDim, s.vOrder);
  }
  return s;
}

inline bool hasSurfaceNet(const SurfaceDef& s) {
  return s.uOrder >= 2 && s.vOrder >= 2 && s.uDim >= s.uOrder &&
         s.vDim >= s.vOrder && s.cp.size() / s.uDim >= (std::size_t)s.vDim;
}

inline bool validSurfaceDomain(const SurfaceDef& s) {
  return validKnotDomain(s.uKnot, s.uDim, s.uOrder) &&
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

inline std::vector<SurfaceSample> sampleSurfaceGrid(const SurfaceDef& s,
                                                     int uSeg, int vSeg) {
  std::vector<SurfaceSample> out;
  out.reserve((std::size_t(uSeg) + 1) * (std::size_t(vSeg) + 1));
  for (int b = 0; b <= vSeg; ++b)
    for (int a = 0; a <= uSeg; ++a)
      out.push_back(sampleSurface(s, double(a) / uSeg, double(b) / vSeg));
  return out;
}

} // namespace detail

// segments+1 samples across the valid domain [knot[order-1], knot[numCP]].
inline std::vector<SFVec3f> tessellateCurve(const CurveDef& in, int segments) {
  if (in.order < 2 || (int)in.cp.size() < in.order || segments < 1) return {};
  const auto c = detail::prepareCurve(in);
  const int n = (int)c.cp.size();
  if (!detail::validKnotDomain(c.knot, n, c.order)) return {};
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
inline bool evalCurve(const CurveDef& in, double fraction, SFVec3f& point) {
  CurveDef c = detail::prepareCurve(in);
  const int n = (int)c.cp.size();
  if (c.order < 2 || n < c.order || !std::isfinite(fraction) ||
      (int)c.knot.size() != n + c.order) return false;
  for (int i = 0; i < n; ++i)
    if (!std::isfinite(c.knot[i]) || (i && c.knot[i] < c.knot[i-1])) return false;
  if (!std::isfinite(c.knot[n]) || c.knot[n] < c.knot[c.order-1]) return false;
  const double u0 = c.knot[c.order-1], u1 = c.knot[n];
  if (!(u1 > u0)) return false;
  const double u = u0 + std::clamp(fraction, 0.0, 1.0) * (u1-u0);
  int span = detail::findSpan(n, c.order, u, c.knot);
  std::vector<double> basis(c.order);
  detail::basisFuns(span, u, c.order, c.knot, basis.data());
  double x=0, y=0, z=0, w=0;
  for (int a=0; a<c.order; ++a) {
    int idx=span-c.order+1+a;
    double wi=c.w[idx], b=basis[a];
    if (!std::isfinite(wi) || !std::isfinite(c.cp[idx].x) ||
        !std::isfinite(c.cp[idx].y) || !std::isfinite(c.cp[idx].z)) return false;
    double num = c.weightMode == NurbsWeightMode::Euclidean ? b*wi : b;
    x += num*c.cp[idx].x; y += num*c.cp[idx].y; z += num*c.cp[idx].z; w += b*wi;
  }
  if (!std::isfinite(w) || std::abs(w) <= 1e-20) return false;
  point = SFVec3f{(float)(x/w), (float)(y/w), (float)(z/w)};
  return std::isfinite(point.x) && std::isfinite(point.y) && std::isfinite(point.z);
}

inline std::vector<SurfaceSample> tessellateSurface(const SurfaceDef& in,
                                                    int uSeg, int vSeg) {
  if (!detail::hasSurfaceNet(in) || uSeg < 1 || vSeg < 1) return {};
  SurfaceDef s = detail::prepareSurface(in);
  if (!detail::validSurfaceDomain(s)) return {};
  return detail::sampleSurfaceGrid(s, uSeg, vSeg);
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
  int segs = tess > 0 ? tess : (tess < 0 ? (-tess) * numCP : 2 * numCP);
  return segs < 1 ? 1 : segs;
}

} // namespace x3d::runtime::extract::nurbs
#endif
