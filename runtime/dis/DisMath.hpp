// §28 DIS geometry: the X3D <-> DIS axis change of §28.3.3 ((x, y, z) in X3D is
// (x, -z, y) in DIS), DIS Euler angles, and the IEEE 1278.1 dead-reckoning
// algorithms that extrapolate an entity between Entity State PDUs.
#ifndef X3D_RUNTIME_DIS_MATH_HPP
#define X3D_RUNTIME_DIS_MATH_HPP

#include "DisPdu.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime::dis {

/** @brief A 3x3 rotation in double precision, row-major. */
struct Mat3 {
  double m[3][3] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};

  Mat3 operator*(const Mat3 &o) const {
    Mat3 r;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j)
        r.m[i][j] = m[i][0] * o.m[0][j] + m[i][1] * o.m[1][j] + m[i][2] * o.m[2][j];
    return r;
  }
  Vec3d operator*(const Vec3d &v) const {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
  }
  Mat3 transposed() const {
    Mat3 r;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) r.m[i][j] = m[j][i];
    return r;
  }
};

inline Vec3d toD(const Vec3 &v) { return {v.x, v.y, v.z}; }
inline Vec3 toF(const Vec3d &v) {
  return {static_cast<float>(v.x), static_cast<float>(v.y), static_cast<float>(v.z)};
}
inline Vec3d add(const Vec3d &a, const Vec3d &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vec3d scale(const Vec3d &a, double s) { return {a.x * s, a.y * s, a.z * s}; }

/** @brief X3D (x, y, z) -> DIS (x, -z, y). */
inline Vec3d toDis(double x, double y, double z) { return {x, -z, y}; }
/** @brief DIS (x, y, z) -> X3D (x, z, -y). */
inline Vec3d fromDis(const Vec3d &d) { return {d.x, d.z, -d.y}; }

/** @brief The change of basis from X3D axes to DIS axes. */
inline Mat3 x3dToDisBasis() {
  Mat3 b;
  b.m[0][0] = 1; b.m[0][1] = 0; b.m[0][2] = 0;
  b.m[1][0] = 0; b.m[1][1] = 0; b.m[1][2] = -1;
  b.m[2][0] = 0; b.m[2][1] = 1; b.m[2][2] = 0;
  return b;
}

/** @brief Rotation by `angle` about the unit axis (Rodrigues). */
inline Mat3 axisAngle(double ax, double ay, double az, double angle) {
  const double len = std::sqrt(ax * ax + ay * ay + az * az);
  Mat3 r;
  if (len < 1e-12) return r;
  ax /= len; ay /= len; az /= len;
  const double c = std::cos(angle), s = std::sin(angle), t = 1 - c;
  r.m[0][0] = t * ax * ax + c;      r.m[0][1] = t * ax * ay - s * az; r.m[0][2] = t * ax * az + s * ay;
  r.m[1][0] = t * ax * ay + s * az; r.m[1][1] = t * ay * ay + c;      r.m[1][2] = t * ay * az - s * ax;
  r.m[2][0] = t * ax * az - s * ay; r.m[2][1] = t * ay * az + s * ax; r.m[2][2] = t * az * az + c;
  return r;
}

/** @brief Axis and angle of a rotation matrix: {x, y, z, angle}. */
inline std::array<double, 4> toAxisAngle(const Mat3 &r) {
  // Through the quaternion's largest component, which keeps its digits near a half turn.
  const double trace = r.m[0][0] + r.m[1][1] + r.m[2][2];
  const double skew[3] = {r.m[2][1] - r.m[1][2], r.m[0][2] - r.m[2][0], r.m[1][0] - r.m[0][1]};
  int i = 0;
  if (r.m[1][1] > r.m[i][i]) i = 1;
  if (r.m[2][2] > r.m[i][i]) i = 2;
  double q[3], w; // scaled by the same factor
  if (trace > r.m[i][i]) {
    w = 1 + trace;
    for (int j = 0; j < 3; ++j) q[j] = skew[j];
  } else {
    w = skew[i];
    for (int j = 0; j < 3; ++j) q[j] = j == i ? 1 + 2 * r.m[i][i] - trace : r.m[i][j] + r.m[j][i];
  }
  if (w < 0) {
    w = -w;
    for (double &c : q) c = -c;
  }
  const double len = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
  const double angle = 2 * std::atan2(len, w);
  if (angle < 1e-9) return {0, 0, 1, 0};
  return {q[0] / len, q[1] / len, q[2] / len, angle};
}

/** @brief DIS Euler angles: R = Rz(psi) Ry(theta) Rx(phi), body-to-world. */
inline Mat3 fromEuler(const Orientation &o) {
  return axisAngle(0, 0, 1, o.psi) * axisAngle(0, 1, 0, o.theta) * axisAngle(1, 0, 0, o.phi);
}

inline Orientation toEuler(const Mat3 &r) {
  const double theta = std::asin(std::clamp(-r.m[2][0], -1.0, 1.0));
  double psi, phi;
  if (std::fabs(r.m[2][0]) < 1 - 1e-9) {
    psi = std::atan2(r.m[1][0], r.m[0][0]);
    phi = std::atan2(r.m[2][1], r.m[2][2]);
  } else { // gimbal lock: fold roll into yaw
    psi = std::atan2(-r.m[0][1], r.m[1][1]);
    phi = 0;
  }
  return {static_cast<float>(psi), static_cast<float>(theta), static_cast<float>(phi)};
}

/** @brief An X3D rotation (axis in X3D axes) as DIS Euler angles. */
inline Orientation eulerOfX3dRotation(double ax, double ay, double az, double angle) {
  const Mat3 b = x3dToDisBasis();
  return toEuler(b * axisAngle(ax, ay, az, angle) * b.transposed());
}

/** @brief DIS Euler angles as an X3D rotation {x, y, z, angle}. */
inline std::array<double, 4> x3dRotationOfEuler(const Orientation &o) {
  const Mat3 b = x3dToDisBasis();
  return toAxisAngle(b.transposed() * fromEuler(o) * b);
}

/** @brief Body angular velocity that turns `from` into `to` in `dt` seconds. */
inline Vec3 angularVelocity(const Mat3 &from, const Mat3 &to, double dt) {
  if (dt <= 0) return {};
  const auto aa = toAxisAngle(from.transposed() * to);
  return toF(scale({aa[0], aa[1], aa[2]}, aa[3] / dt));
}

/** @brief Position and orientation of an entity `t` seconds after its PDU. */
struct DeadReckoned {
  Vec3d location;
  Orientation orientation;
};

/**
 * @brief IEEE 1278.1 dead reckoning. Algorithms: 1 static, 2 FPW, 3 RPW,
 *        4 RVW, 5 FVW (world axes), 6 FPB, 7 RPB, 8 RVB, 9 FVB (body axes).
 *        F/R: fixed or rotating orientation; P/V: constant velocity or
 *        constant acceleration. Unknown values (0, 10+) are static. Fixed
 *        body-axis algorithms (6, 9) move along the initial body axes; the
 *        rotating ones (7, 8) integrate the body rates with R1 and R2, using
 *        their Taylor series when the turn |w| t is small.
 */
inline DeadReckoned deadReckon(const EntityStatePdu &s, double t) {
  DeadReckoned out{s.location, s.orientation};
  const int dr = s.deadReckoning;
  if (dr < 2 || dr > 9 || t <= 0) return out;
  const bool body = dr >= 6;
  const bool rotating = dr == 3 || dr == 4 || dr == 7 || dr == 8;
  const bool accelerating = dr == 4 || dr == 5 || dr == 8 || dr == 9;
  const Vec3d v = toD(s.linearVelocity);
  const Vec3d a = accelerating ? toD(s.linearAcceleration) : Vec3d{};
  const Mat3 r0 = fromEuler(s.orientation);
  const Vec3d w = toD(s.angularVelocity);
  const double wl = std::sqrt(w.x * w.x + w.y * w.y + w.z * w.z);
  if (!body) {
    out.location = add(s.location, add(scale(v, t), scale(a, 0.5 * t * t)));
  } else if (!rotating) {
    out.location = add(s.location, r0 * add(scale(v, t), scale(a, 0.5 * t * t)));
  } else {
    // ΔP = R0 (R1 v + R2 a) with the body-rate integration matrices of 1278.1.
    const double wt = wl * t;
    const double ww[3] = {w.x, w.y, w.z};
    Mat3 outer, skew;
    for (int i = 0; i < 3; ++i)
      for (int j = 0; j < 3; ++j) outer.m[i][j] = ww[i] * ww[j];
    skew.m[0][0] = 0;     skew.m[0][1] = -w.z; skew.m[0][2] = w.y;
    skew.m[1][0] = w.z;   skew.m[1][1] = 0;    skew.m[1][2] = -w.x;
    skew.m[2][0] = -w.y;  skew.m[2][1] = w.x;  skew.m[2][2] = 0;
    const auto combine = [&](double kOuter, double kIdentity, double kSkew) {
      Mat3 r;
      for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j)
          r.m[i][j] = kOuter * outer.m[i][j] + (i == j ? kIdentity : 0.0) + kSkew * skew.m[i][j];
      return r;
    };
    const double w2 = wl * wl, w3 = w2 * wl, w4 = w2 * w2;
    Mat3 r1, r2;
    if (wt < 1e-2) {
      // The closed forms cancel catastrophically for a small turn: use
      // R1 = tI + t²/2 Ω + t³/6 Ω², R2 = t²/2 I + t³/3 Ω + t⁴/8 Ω²
      // (Ω² = ωωᵀ − |ω|² I); the dropped terms are O((|ω| t)³) relative.
      const double t2 = t * t, t3 = t2 * t, t4 = t2 * t2;
      r1 = combine(t3 / 6, t - t3 / 6 * w2, t2 / 2);
      r2 = combine(t4 / 8, t2 / 2 - t4 / 8 * w2, t3 / 3);
    } else {
      const double sw = std::sin(wt), cw = std::cos(wt);
      r1 = combine((wt - sw) / w3, sw / wl, (1 - cw) / w2);
      r2 = combine((0.5 * wt * wt - cw - wt * sw + 1) / w4, (cw + wt * sw - 1) / w2, (sw - wt * cw) / w3);
    }
    out.location = add(s.location, r0 * add(r1 * v, r2 * a));
  }
  if (rotating && wl > 1e-9) {
    out.orientation = toEuler(r0 * axisAngle(w.x, w.y, w.z, wl * t));
  }
  return out;
}

} // namespace x3d::runtime::dis

#endif // X3D_RUNTIME_DIS_MATH_HPP
