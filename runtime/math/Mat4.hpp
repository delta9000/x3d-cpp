// Mat4.hpp — minimal column-major 4x4 float matrix for world-transform math.
// Storage: std::array<float,16>, column-major. Element (row r, col c) is m[c*4+r].
// A column vector p (w=1) transforms as out = M * p. Builders + X3D Transform
// composition. No external dependency. namespace x3d::runtime.
#ifndef X3D_RUNTIME_MAT4_HPP
#define X3D_RUNTIME_MAT4_HPP

#include "Interpolation.hpp" // Quat, quatFromRotation
#include "x3d/core/X3Dtypes.hpp"      // SFVec3f, SFRotation

#include <algorithm>
#include <array>
#include <cfenv>
#include <cmath>
#include <optional>
#include "CoreTypes.hpp"

namespace x3d::runtime {


enum class ClipDepth { MinusOneToOne, ZeroToOne };

struct Mat4 {
  std::array<float, 16> m{}; // column-major; default zero

  bool operator==(const Mat4 &) const = default;

  static Mat4 identity() {
    Mat4 r;
    r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
    return r;
  }

  // C = (*this) * rhs, column-major: C[c*4+r] = sum_k A[k*4+r]*B[c*4+k].
  Mat4 operator*(const Mat4 &b) const {
    Mat4 c; // zero
    for (int col = 0; col < 4; ++col)
      for (int row = 0; row < 4; ++row) {
        float s = 0.0f;
        for (int k = 0; k < 4; ++k)
          s += m[k * 4 + row] * b.m[col * 4 + k];
        c.m[col * 4 + row] = s;
      }
    return c;
  }

  // Transform a point (w=1).
  SFVec3f transformPoint(const SFVec3f &p) const {
    return SFVec3f{
        m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
        m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
        m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]};
  }

  // Transform a direction (w=0): rotation/scale only, no translation.
  SFVec3f transformDirection(const SFVec3f &d) const {
    return SFVec3f{
        m[0]*d.x + m[4]*d.y + m[8]*d.z,
        m[1]*d.x + m[5]*d.y + m[9]*d.z,
        m[2]*d.x + m[6]*d.y + m[10]*d.z};
  }

  // General 4x4 inverse (column-major == OpenGL layout, standard adjugate form).
  // Scale-relative singularity test: for an affine matrix det == the upper-3x3
  // determinant. By Hadamard's inequality |det| <= n0*n1*n2, the product of the
  // three upper-3x3 column norms, so |det|/(n0*n1*n2) is bounded by 1 and equals
  // 1 for any rotation*diagonal-scale — scale-invariant per axis, unlike a test
  // on the max element magnitude which misfires on anisotropic scales.
  std::optional<Mat4> tryInverse() const {
    std::array<float,16> inv;
    inv[0]  =  m[5]*m[10]*m[15] - m[5]*m[11]*m[14] - m[9]*m[6]*m[15] + m[9]*m[7]*m[14] + m[13]*m[6]*m[11] - m[13]*m[7]*m[10];
    inv[4]  = -m[4]*m[10]*m[15] + m[4]*m[11]*m[14] + m[8]*m[6]*m[15] - m[8]*m[7]*m[14] - m[12]*m[6]*m[11] + m[12]*m[7]*m[10];
    inv[8]  =  m[4]*m[9]*m[15]  - m[4]*m[11]*m[13] - m[8]*m[5]*m[15] + m[8]*m[7]*m[13] + m[12]*m[5]*m[11] - m[12]*m[7]*m[9];
    inv[12] = -m[4]*m[9]*m[14]  + m[4]*m[10]*m[13] + m[8]*m[5]*m[14] - m[8]*m[6]*m[13] - m[12]*m[5]*m[10] + m[12]*m[6]*m[9];
    inv[1]  = -m[1]*m[10]*m[15] + m[1]*m[11]*m[14] + m[9]*m[2]*m[15] - m[9]*m[3]*m[14] - m[13]*m[2]*m[11] + m[13]*m[3]*m[10];
    inv[5]  =  m[0]*m[10]*m[15] - m[0]*m[11]*m[14] - m[8]*m[2]*m[15] + m[8]*m[3]*m[14] + m[12]*m[2]*m[11] - m[12]*m[3]*m[10];
    inv[9]  = -m[0]*m[9]*m[15]  + m[0]*m[11]*m[13] + m[8]*m[1]*m[15] - m[8]*m[3]*m[13] - m[12]*m[1]*m[11] + m[12]*m[3]*m[9];
    inv[13] =  m[0]*m[9]*m[14]  - m[0]*m[10]*m[13] - m[8]*m[1]*m[14] + m[8]*m[2]*m[13] + m[12]*m[1]*m[10] - m[12]*m[2]*m[9];
    inv[2]  =  m[1]*m[6]*m[15]  - m[1]*m[7]*m[14]  - m[5]*m[2]*m[15] + m[5]*m[3]*m[14] + m[13]*m[2]*m[7]  - m[13]*m[3]*m[6];
    inv[6]  = -m[0]*m[6]*m[15]  + m[0]*m[7]*m[14]  + m[4]*m[2]*m[15] - m[4]*m[3]*m[14] - m[12]*m[2]*m[7]  + m[12]*m[3]*m[6];
    inv[10] =  m[0]*m[5]*m[15]  - m[0]*m[7]*m[13]  - m[4]*m[1]*m[15] + m[4]*m[3]*m[13] + m[12]*m[1]*m[7]  - m[12]*m[3]*m[5];
    inv[14] = -m[0]*m[5]*m[14]  + m[0]*m[6]*m[13]  + m[4]*m[1]*m[14] - m[4]*m[2]*m[13] - m[12]*m[1]*m[6]  + m[12]*m[2]*m[5];
    inv[3]  = -m[1]*m[6]*m[11]  + m[1]*m[7]*m[10]  + m[5]*m[2]*m[11] - m[5]*m[3]*m[10] - m[9]*m[2]*m[7]   + m[9]*m[3]*m[6];
    inv[7]  =  m[0]*m[6]*m[11]  - m[0]*m[7]*m[10]  - m[4]*m[2]*m[11] + m[4]*m[3]*m[10] + m[8]*m[2]*m[7]   - m[8]*m[3]*m[6];
    inv[11] = -m[0]*m[5]*m[11]  + m[0]*m[7]*m[9]   + m[4]*m[1]*m[11] - m[4]*m[3]*m[9]  - m[8]*m[1]*m[7]   + m[8]*m[3]*m[5];
    inv[15] =  m[0]*m[5]*m[10]  - m[0]*m[6]*m[9]   - m[4]*m[1]*m[10] + m[4]*m[2]*m[9]  + m[8]*m[1]*m[6]   - m[8]*m[2]*m[5];
    float det = m[0]*inv[0] + m[1]*inv[4] + m[2]*inv[8] + m[3]*inv[12];
    // Upper-3x3 column norms (column c = m[c*4+0..2], this file is column-major).
    const float n0 = std::sqrt(m[0]*m[0] + m[1]*m[1] + m[2]*m[2]);
    const float n1 = std::sqrt(m[4]*m[4] + m[5]*m[5] + m[6]*m[6]);
    const float n2 = std::sqrt(m[8]*m[8] + m[9]*m[9] + m[10]*m[10]);
    const float nprod = n0 * n1 * n2;
    // |det|/(n0*n1*n2) rounds to 1 for any rotation*diagonal-scale; 1e-6 is a
    // few ulp above that rounding noise in float, while rank-deficient matrices
    // give ~0. A zero column norm makes nprod 0 -> singular.
    const float eps = 1e-6f;
    if (!(std::fabs(det) > eps * nprod))
      return std::nullopt; // (near-)singular: det not resolvable at this scale.
    float idet = 1.0f / det;
    Mat4 r;
    for (int i = 0; i < 16; ++i) r.m[i] = inv[i] * idet;
    return r;
  }

  Mat4 inverse() const {
    auto r = tryInverse();
    return r ? *r : identity();
  }

  static Mat4 translation(const SFVec3f &t) {
    Mat4 r = identity();
    r.m[12] = t.x; r.m[13] = t.y; r.m[14] = t.z;
    return r;
  }

  static Mat4 scale(const SFVec3f &s) {
    Mat4 r; // zero
    r.m[0] = s.x; r.m[5] = s.y; r.m[10] = s.z; r.m[15] = 1.0f;
    return r;
  }

  // Axis-angle SFRotation -> rotation matrix, via the existing quaternion path.
  static Mat4 rotation(const SFRotation &rot) {
    Quat q = quatFromRotation(rot); // unit quaternion (x,y,z,w)
    const float x = static_cast<float>(q.x), y = static_cast<float>(q.y),
                z = static_cast<float>(q.z), w = static_cast<float>(q.w);
    Mat4 r;
    r.m[0] = 1 - 2 * (y * y + z * z); r.m[1] = 2 * (x * y + w * z); r.m[2] = 2 * (x * z - w * y); r.m[3] = 0;
    r.m[4] = 2 * (x * y - w * z);     r.m[5] = 1 - 2 * (x * x + z * z); r.m[6] = 2 * (y * z + w * x); r.m[7] = 0;
    r.m[8] = 2 * (x * z + w * y);     r.m[9] = 2 * (y * z - w * x);     r.m[10] = 1 - 2 * (x * x + y * y); r.m[11] = 0;
    r.m[12] = 0; r.m[13] = 0; r.m[14] = 0; r.m[15] = 1;
    return r;
  }
};

// Transform a plane (a,b,c,d), with a point X visible when a*X.x+b*X.y+c*X.z+d
// >= 0, from the frame of plane p into the frame of matrix M: n' = M^-T n, so
// (M^-T n)·(M X) = n·X (the visible half-space is preserved). Used to carry a
// ClipPlane equation from its local frame to world (extraction) or eye (render).
// Column-major inverse `inv`: inv^T component i is the inverse's column i, i.e.
// (inv^T p)_i = sum_j a[i*4 + j] * p_j.
inline SFVec4f transformPlaneBy(const Mat4 &inv, const SFVec4f &p) {
  const float *a = inv.m.data();
  return SFVec4f{
      a[0] * p.x + a[1] * p.y + a[2] * p.z + a[3] * p.w,
      a[4] * p.x + a[5] * p.y + a[6] * p.z + a[7] * p.w,
      a[8] * p.x + a[9] * p.y + a[10] * p.z + a[11] * p.w,
      a[12] * p.x + a[13] * p.y + a[14] * p.z + a[15] * p.w};
}
// `m` must be invertible (a view matrix); a singular `m` uses the identity.
inline SFVec4f transformPlane(const Mat4 &m, const SFVec4f &p) {
  return transformPlaneBy(m.inverse(), p);
}
// A singular frame (zero scale) has no plane image: nothing.
inline std::optional<SFVec4f> tryTransformPlane(const Mat4 &m, const SFVec4f &p) {
  const auto inv = m.tryInverse();
  if (!inv) return std::nullopt;
  return transformPlaneBy(*inv, p);
}
// (ISO/IEC 19775-1 Transform). Applied to a column vector right-to-left.
inline Mat4 transformMatrix(const SFVec3f &translation, const SFRotation &rotation,
                            const SFVec3f &scale, const SFVec3f &center,
                            const SFRotation &scaleOrientation) {
  // A zero scaleOrientation angle leaves T * C * R * S * -C, which needs no
  // general product. Large or non-finite operands and directed rounding can
  // make the skipped identity products observable (NaNs and signed zeros).
  const auto small = [](float v) { return std::abs(v) < 1e9f; };
  const auto smallVec = [&](const SFVec3f &v) { return small(v.x) && small(v.y) && small(v.z); };
  if (scaleOrientation.angle == 0 && small(scaleOrientation.x) && small(scaleOrientation.y) &&
      small(scaleOrientation.z) && small(rotation.x) && small(rotation.y) && small(rotation.z) &&
      small(rotation.angle) && smallVec(translation) && smallVec(scale) && smallVec(center) &&
      std::fegetround() == FE_TONEAREST) {
    Mat4 r = Mat4::rotation(rotation);
    const float s[3] = {scale.x, scale.y, scale.z};
    const float c[3] = {center.x, center.y, center.z};
    const float t[3] = {translation.x, translation.y, translation.z};
    // The leading zero gives a zero sum the sign the general product gives it.
    for (int col = 0; col < 3; ++col)
      for (int row = 0; row < 3; ++row)
        r.m[col * 4 + row] = 0.0f + r.m[col * 4 + row] * s[col];
    for (int row = 0; row < 3; ++row)
      r.m[12 + row] = 0.0f + r.m[row] * -c[0] + r.m[4 + row] * -c[1] + r.m[8 + row] * -c[2] +
                      (0.0f + c[row] + t[row]);
    return r;
  }
  Mat4 T = Mat4::translation(translation);
  Mat4 C = Mat4::translation(center);
  Mat4 Cinv = Mat4::translation(SFVec3f{-center.x, -center.y, -center.z});
  Mat4 R = Mat4::rotation(rotation);
  Mat4 SR = Mat4::rotation(scaleOrientation);
  Mat4 SRinv = Mat4::rotation(
      SFRotation{scaleOrientation.x, scaleOrientation.y, scaleOrientation.z,
                 -scaleOrientation.angle});
  Mat4 S = Mat4::scale(scale);
  return T * C * R * SR * S * SRinv * Cinv;
}

// Remove scale and shear from an affine matrix's basis. Returns false when
// the basis is degenerate or non-finite, leaving the caller to retain a valid pose.
inline bool orthonormalizeRotation(Mat4 &mat) {
  using V = std::array<double, 3>;
  auto dot = [](const V &a, const V &b) { return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]; };
  auto normalize = [&](V &v) {
    const double n2 = dot(v, v);
    if (!std::isfinite(n2) || n2 < 1e-20) return false;
    const double inv = 1.0 / std::sqrt(n2);
    for (double &x : v) x *= inv;
    return true;
  };
  V x{mat.m[0], mat.m[1], mat.m[2]};
  V y{mat.m[4], mat.m[5], mat.m[6]};
  if (!normalize(x)) return false;
  const double projection = dot(x, y);
  for (int i = 0; i < 3; ++i) y[i] -= projection * x[i];
  if (!normalize(y)) return false;
  V z{x[1]*y[2] - x[2]*y[1], x[2]*y[0] - x[0]*y[2], x[0]*y[1] - x[1]*y[0]};
  for (int i = 0; i < 3; ++i) {
    mat.m[i] = static_cast<float>(x[i]);
    mat.m[4 + i] = static_cast<float>(y[i]);
    mat.m[8 + i] = static_cast<float>(z[i]);
  }
  return true;
}

// Extract the rotation of a rigid matrix as an axis-angle SFRotation (Shepperd's
// quaternion-from-matrix; column-major element (row r,col c) = m[c*4+r]). Assumes
// the upper-left 3x3 is a pure rotation (no scale).
inline SFRotation rotationFromMatrix(const Mat4 &mat) {
  const double m00 = mat.m[0], m10 = mat.m[1], m20 = mat.m[2];
  const double m01 = mat.m[4], m11 = mat.m[5], m21 = mat.m[6];
  const double m02 = mat.m[8], m12 = mat.m[9], m22 = mat.m[10];
  const double tr = m00 + m11 + m22;
  Quat q{0, 0, 0, 1};
  if (tr > 0.0) {
    double s = std::sqrt(tr + 1.0) * 2.0;
    q.w = 0.25 * s; q.x = (m21 - m12) / s; q.y = (m02 - m20) / s; q.z = (m10 - m01) / s;
  } else if (m00 > m11 && m00 > m22) {
    double s = std::sqrt(1.0 + m00 - m11 - m22) * 2.0;
    q.w = (m21 - m12) / s; q.x = 0.25 * s; q.y = (m01 + m10) / s; q.z = (m02 + m20) / s;
  } else if (m11 > m22) {
    double s = std::sqrt(1.0 + m11 - m00 - m22) * 2.0;
    q.w = (m02 - m20) / s; q.x = (m01 + m10) / s; q.y = 0.25 * s; q.z = (m12 + m21) / s;
  } else {
    double s = std::sqrt(1.0 + m22 - m00 - m11) * 2.0;
    q.w = (m10 - m01) / s; q.x = (m02 + m20) / s; q.y = (m12 + m21) / s; q.z = 0.25 * s;
  }
  const double length = std::sqrt(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w);
  return rotationFromQuat({q.x/length, q.y/length, q.z/length, q.w/length});
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_MAT4_HPP
