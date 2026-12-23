// Splats.hpp — X3D 4.1 GaussianSplats in the render feed (ISO/IEC 19775-1 v4.1
// GaussianSplats component). namespace x3d::runtime::extract.
//
// The node stores the KHR_gaussian_splatting ellipse kernel: per splat a centre,
// a linear scale along its principal axes, a unit quaternion orienting those
// axes, a linear opacity and real spherical-harmonic colour coefficients of
// degree 0 to 3. A placement is a RenderItem whose MeshData has point topology:
// `positions` are the centres and `colors` the view-independent colour
// (degree 0) with the opacity as alpha, so a consumer that does not render
// splats draws a coloured point cloud. MeshData::splats carries the rest.
#ifndef X3D_RUNTIME_EXTRACT_SPLATS_HPP
#define X3D_RUNTIME_EXTRACT_SPLATS_HPP

#include "x3d/core/X3Dtypes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>
#include <vector>

namespace x3d::runtime::extract {

struct SplatData {
  // One entry per splat, parallel to MeshData::positions.
  std::vector<x3d::core::SFVec3f> scales;    // linear, non-negative
  std::vector<x3d::core::SFVec4f> rotations; // unit quaternions (x, y, z, w)
  std::vector<float> opacities;              // [0, 1]
  // Highest spherical-harmonic degree every splat has in full (0 to 3).
  int shDegree = 0;
  // (shDegree + 1)^2 RGB coefficients per splat, splat-major; coefficient
  // l*l + n of a splat is the node's sphericalHarmonicsDegree<l>Coef<n>.
  std::vector<x3d::core::SFVec3f> sh;
  // colorSpace LIN_REC709_DISPLAY: the reconstructed colours are linear
  // rather than sRGB-encoded. Blending happens in this space either way.
  bool linearColor = false;

  std::size_t count() const { return opacities.size(); }
  std::size_t coefficientsPerSplat() const {
    return static_cast<std::size_t>((shDegree + 1) * (shDegree + 1));
  }
};

// The colour of splat `i` seen along the unit direction `dir` (from the viewer
// to the splat centre, in the splats' local frame), from its coefficients up to
// `maxDegree` (KHR_gaussian_splatting "Lighting"). Negative channels clamp to
// zero; the caller clamps or tone-maps the composited result.
inline x3d::core::SFVec3f splatColor(const SplatData &s, std::size_t i,
                                     const x3d::core::SFVec3f &dir, int maxDegree = 3) {
  const int degree = std::min(s.shDegree, maxDegree);
  const std::size_t per = s.coefficientsPerSplat();
  const x3d::core::SFVec3f *c = s.sh.data() + i * per;
  const float x = dir.x, y = dir.y, z = dir.z;
  std::array<float, 16> basis{};
  basis[0] = 0.2820947917738781f;
  if (degree >= 1) {
    basis[1] = -0.4886025119029199f * y;
    basis[2] = 0.4886025119029199f * z;
    basis[3] = -0.4886025119029199f * x;
  }
  if (degree >= 2) {
    basis[4] = 1.092548430592079f * x * y;
    basis[5] = -1.092548430592079f * y * z;
    basis[6] = 0.3153915652525200f * (2 * z * z - x * x - y * y);
    basis[7] = -1.092548430592079f * x * z;
    basis[8] = 0.5462742152960395f * (x * x - y * y);
  }
  if (degree >= 3) {
    basis[9] = -0.5900435899266435f * y * (3 * x * x - y * y);
    basis[10] = 2.890611442640554f * x * y * z;
    basis[11] = -0.4570457994644657f * y * (4 * z * z - x * x - y * y);
    basis[12] = 0.3731763325901154f * z * (2 * z * z - 3 * x * x - 3 * y * y);
    basis[13] = -0.4570457994644657f * x * (4 * z * z - x * x - y * y);
    basis[14] = 1.445305721320277f * z * (x * x - y * y);
    basis[15] = -0.5900435899266435f * x * (x * x - 3 * y * y);
  }
  const std::size_t n = static_cast<std::size_t>((degree + 1) * (degree + 1));
  x3d::core::SFVec3f out{0.5f, 0.5f, 0.5f};
  for (std::size_t k = 0; k < n; ++k) {
    out.x += basis[k] * c[k].x;
    out.y += basis[k] * c[k].y;
    out.z += basis[k] * c[k].z;
  }
  return {std::max(0.0f, out.x), std::max(0.0f, out.y), std::max(0.0f, out.z)}; // NaN gives 0
}

// The local covariance of splat `i`, Σ = R S Sᵀ Rᵀ, as the symmetric 3x3
// matrix's upper triangle (xx, xy, xz, yy, yz, zz). A world covariance is
// M Σ Mᵀ with M the placement's upper-left 3x3.
inline std::array<float, 6> splatCovariance(const x3d::core::SFVec3f &sc,
                                            const x3d::core::SFVec4f &q) {
  const float x = q.x, y = q.y, z = q.z, w = q.w;
  // Columns of C = R S (KHR_gaussian_splatting "Splat Reconstruction").
  const float c[3][3] = {
      {sc.x * (1 - 2 * (y * y + z * z)), sc.y * 2 * (x * y - w * z), sc.z * 2 * (x * z + w * y)},
      {sc.x * 2 * (x * y + w * z), sc.y * (1 - 2 * (x * x + z * z)), sc.z * 2 * (y * z - w * x)},
      {sc.x * 2 * (x * z - w * y), sc.y * 2 * (y * z + w * x), sc.z * (1 - 2 * (x * x + y * y))}};
  auto dot = [&](int r0, int r1) {
    return c[r0][0] * c[r1][0] + c[r0][1] * c[r1][1] + c[r0][2] * c[r1][2];
  };
  return {dot(0, 0), dot(0, 1), dot(0, 2), dot(1, 1), dot(1, 2), dot(2, 2)};
}
inline std::array<float, 6> splatCovariance(const SplatData &s, std::size_t i) {
  return splatCovariance(s.scales[i], s.rotations[i]);
}

// `v` rotated by the conjugate of unit quaternion `q` (into the splat's axes).
inline x3d::core::SFVec3f splatAxes(const x3d::core::SFVec4f &q, const x3d::core::SFVec3f &v) {
  // v' = v + 2 w (u x v) + 2 u x (u x v) with u = -q.xyz.
  const float ux = -q.x, uy = -q.y, uz = -q.z;
  const float cx = uy * v.z - uz * v.y, cy = uz * v.x - ux * v.z, cz = ux * v.y - uy * v.x;
  return {v.x + 2 * (q.w * cx + uy * cz - uz * cy), v.y + 2 * (q.w * cy + uz * cx - ux * cz),
          v.z + 2 * (q.w * cz + ux * cy - uy * cx)};
}

// Pointer picking (GaussianSplats.pointerEvents): the entry parameter of the
// ray `origin + t * dir` into splat `i`'s one-sigma ellipsoid (Mahalanobis
// distance 1 around `centre`), all in the splats' local frame, and the
// outward normal there. A splat with a zero scale or zero opacity is never hit.
inline std::optional<std::pair<float, x3d::core::SFVec3f>>
raySplat(const SplatData &s, std::size_t i, const x3d::core::SFVec3f &centre,
         const x3d::core::SFVec3f &origin, const x3d::core::SFVec3f &dir) {
  const x3d::core::SFVec3f sc = s.scales[i];
  if (!(sc.x > 0 && sc.y > 0 && sc.z > 0) || !(s.opacities[i] > 0)) return std::nullopt;
  const x3d::core::SFVec4f q = s.rotations[i];
  // In double, with b² - a c as a - |o x d|²: far from a small splat the first
  // form is a difference of two large squares, which no longer tells a hit.
  const auto scaled = [&](double vx, double vy, double vz) {
    const double ux = -q.x, uy = -q.y, uz = -q.z; // splatAxes()
    const double cx = uy * vz - uz * vy, cy = uz * vx - ux * vz, cz = ux * vy - uy * vx;
    return std::array<double, 3>{(vx + 2 * (q.w * cx + uy * cz - uz * cy)) / sc.x,
                                 (vy + 2 * (q.w * cy + uz * cx - ux * cz)) / sc.y,
                                 (vz + 2 * (q.w * cz + ux * cy - uy * cx)) / sc.z};
  };
  const auto o = scaled(double{origin.x} - centre.x, double{origin.y} - centre.y, double{origin.z} - centre.z);
  const auto d = scaled(dir.x, dir.y, dir.z);
  const double a = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
  const double b = o[0] * d[0] + o[1] * d[1] + o[2] * d[2];
  const double ex = o[1] * d[2] - o[2] * d[1], ey = o[2] * d[0] - o[0] * d[2], ez = o[0] * d[1] - o[1] * d[0];
  const double disc = a - (ex * ex + ey * ey + ez * ez);
  if (!(a > 0) || !(disc >= 0)) return std::nullopt;
  const double root = std::sqrt(disc);
  double t = (-b - root) / a;
  if (t < 0) t = (-b + root) / a; // the ray starts inside
  if (!(t >= 0 && t <= std::numeric_limits<float>::max())) return std::nullopt;
  // Normal: the unit-sphere normal mapped back through S^-1, rotated by q.
  const x3d::core::SFVec3f p{static_cast<float>(o[0] + t * d[0]), static_cast<float>(o[1] + t * d[1]),
                             static_cast<float>(o[2] + t * d[2])};
  const x3d::core::SFVec3f n = splatAxes({-q.x, -q.y, -q.z, q.w},
                                         {p.x / sc.x, p.y / sc.y, p.z / sc.z});
  const float len = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
  return std::make_pair(static_cast<float>(t), len > 0 ? x3d::core::SFVec3f{n.x / len, n.y / len, n.z / len} : n);
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SPLATS_HPP
