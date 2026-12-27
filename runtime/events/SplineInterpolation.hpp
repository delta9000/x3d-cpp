// SplineInterpolation.hpp
// Non-linear interpolation math for the spline interpolator family (ISO/IEC
// 19775-1 §19.2.4 Hermite spline, §19.4.13 Squad) and the §19.4.4 EaseInEaseOut
// fraction modifier. Factored out of the Systems so the math is unit-testable.
// Spec-correctness notes:
//   - hermiteSpline: the §19.2.4 algorithm v_s = S^T H C with the standard
//     Hermite basis (h00,h01,h10,h11), per-segment outgoing/incoming tangents
//     scaled by the F+/F- non-uniform-interval factors, author keyVelocity
//     (size 2 = endpoints, size N = per-key) or central-difference tangents,
//     normalizeVelocity scaling, closed-loop key/value wrap, and the open-curve
//     endpoint overrides (zero tangents when no author velocity).
//   - squadOrientation: Shoemake Squad in quaternion space (§19.4.13, [SHOE]);
//     local controls follow the same short arcs as SLERP, clamped at the
//     ends. N=2 reduces to plain SLERP (== OrientationInterpolator).
//   - easeInEaseOut: the §19.4.4 ten-step algorithm; the eased *local* fraction
//     is remapped to the global key domain, so the output is directly usable as
//     a downstream interpolator's set_fraction (finding INTERP-EASE-DOMAIN).
#ifndef X3D_RUNTIME_SPLINE_INTERPOLATION_HPP
#define X3D_RUNTIME_SPLINE_INTERPOLATION_HPP

#include "Interpolation.hpp" // Quat, slerp, quatFromRotation, rotationFromQuat

#include "x3d/core/X3Dtypes.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


// value-type vector ops for the spline value types
inline float vadd(float a, float b) { return a + b; }
inline float vsub(float a, float b) { return a - b; }
inline float vscale(float a, double s) { return static_cast<float>(a * s); }
inline double vlen(float a) { return std::fabs(a); }

inline SFVec2f vadd(const SFVec2f &a, const SFVec2f &b) { return {a.x + b.x, a.y + b.y}; }
inline SFVec2f vsub(const SFVec2f &a, const SFVec2f &b) { return {a.x - b.x, a.y - b.y}; }
inline SFVec2f vscale(const SFVec2f &a, double s) {
  return {vscale(a.x, s), vscale(a.y, s)};
}
inline double vlen(const SFVec2f &a) { return std::sqrt(double(a.x) * a.x + double(a.y) * a.y); }

inline SFVec3f vadd(const SFVec3f &a, const SFVec3f &b) {
  return {a.x + b.x, a.y + b.y, a.z + b.z};
}
inline SFVec3f vsub(const SFVec3f &a, const SFVec3f &b) {
  return {a.x - b.x, a.y - b.y, a.z - b.z};
}
inline SFVec3f vscale(const SFVec3f &a, double s) {
  return {vscale(a.x, s), vscale(a.y, s), vscale(a.z, s)};
}
inline double vlen(const SFVec3f &a) {
  return std::sqrt(double(a.x) * a.x + double(a.y) * a.y + double(a.z) * a.z);
}

// Both splines use the last equal key at an interior jump. Callers have
// clamped the endpoints of the paired prefix (count >= 2). Keep both indices
// in range even if malformed times violate upper_bound's partition rule.
inline std::size_t splineSegment(const MFFloat &key, std::size_t count, float fraction) {
  std::size_t lo = 0, hi = count - 1;
  while (hi - lo > 1) {
    const auto mid = lo + (hi - lo) / 2;
    if (fraction < key[mid]) hi = mid;
    else lo = mid;
  }
  return lo;
}

/**
 * @brief §19.2.4 Hermite spline interpolation for Spline{Scalar,Position,
 *        Position2D}Interpolator.
 * @param key monotonic key times (size N).
 * @param keyValue one value per key. Keys past the last value are ignored, so
 *        a short list holds its last value, as the linear interpolators do.
 * @param keyVelocity empty (auto tangents), size 2 (first/last key velocity), or
 *        size N (per-key velocity); any other size is ignored.
 * @param closed wrap key/keyValue for continuous-velocity closed loops.
 * @param normalizeVelocity scale author velocities to chord-length tangents.
 * @param fraction the set_fraction input.
 */
template <typename T>
T hermiteSpline(const MFFloat &key, const std::vector<T> &keyValue,
                const std::vector<T> &keyVelocity, bool closed,
                bool normalizeVelocity, float fraction) {
  const std::size_t N = std::min(key.size(), keyValue.size());
  if (N == 0) return T{};
  if (N == 1 || !(fraction > key.front())) return keyValue[0];
  if (fraction >= key[N - 1]) return keyValue[N - 1];

  const std::size_t i = splineSegment(key, N, fraction);
  const float seg = key[i + 1] - key[i];
  if (!(seg > 0.0f) || !std::isfinite(seg)) return keyValue[i];
  const float s = (fraction - key[i]) / seg;

  const std::size_t kvN = keyVelocity.size();
  const bool perKey = (kvN == N);
  const bool endOnly = (kvN == 2);
  const bool hasVel = perKey || endOnly;

  // §19.2.3: closed is ignored when the velocities at the first and last keys
  // are specified, and when the first and last keyValue are not identical.
  if (closed && (hasVel || vlen(vsub(keyValue[0], keyValue[N - 1])) != 0.0f)) closed = false;

  double dtot = 0.0;
  if (hasVel && normalizeVelocity) {
    for (std::size_t k = 0; k + 1 < N; ++k)
      dtot += vlen(vsub(keyValue[k], keyValue[k + 1]));
  }

  // Raw base tangent T_j: from keyVelocity (author, optionally normalized) or a
  // central difference (closed-wrapped at the ends).
  auto rawT = [&](long j) -> T {
    const bool author = perKey || (endOnly && (j == 0 || j == (long)N - 1));
    T base{};
    if (perKey) {
      base = keyVelocity[(std::size_t)j];
    } else if (endOnly && j == 0) {
      base = keyVelocity[0];
    } else if (endOnly && j == (long)N - 1) {
      base = keyVelocity[1];
    } else {
      T vprev = (j == 0) ? (closed ? keyValue[N - 2] : keyValue[0])
                         : keyValue[(std::size_t)(j - 1)];
      T vnext = (j == (long)N - 1) ? (closed ? keyValue[1] : keyValue[N - 1])
                                   : keyValue[(std::size_t)(j + 1)];
      base = vscale(vsub(vnext, vprev), 0.5f);
    }
    if (author && normalizeVelocity) {
      // §19.2.3 discards the magnitude of every nonzero velocity.
      // Its square or the scale factor can exceed the float range.
      const double len = vlen(base);
      if (len > 0.0) base = vscale(base, dtot / len);
    }
    return base;
  };

  // Key time with closed wrap, shifted by one loop period P = t_{N-1} - t_0
  // so that the neighbour intervals stay positive: t_{-1} = t_{N-2} - P and
  // t_N = t_1 + P. That gives §19.2.4's closed-curve denominators
  // (t_1 - t_0) + (t_{N-1} - t_{N-2}) at the first and last keys.
  auto tt = [&](long j) -> float {
    const float period = key[N - 1] - key[0];
    if (j < 0) return key[N - 2] - period;
    if (j >= (long)N) return key[1] + period;
    return key[(std::size_t)j];
  };
  auto fplus = [&](long j) -> float {
    const float den = tt(j + 1) - tt(j - 1);
    return den != 0.0f ? 2.0f * (tt(j) - tt(j - 1)) / den : 1.0f;
  };
  auto fminus = [&](long j) -> float {
    const float den = tt(j + 1) - tt(j - 1);
    return den != 0.0f ? 2.0f * (tt(j + 1) - tt(j)) / den : 1.0f;
  };

  // Outgoing tangent T0_j and incoming tangent T1_j, with the open-curve
  // endpoint overrides (zero when no author velocity; raw author velocity at the
  // very ends).
  auto controlOut = [&](long j) -> T { // T0_j
    if (!closed && j == 0) return hasVel ? rawT(0) : T{};
    return vscale(rawT(j), fplus(j));
  };
  auto controlIn = [&](long j) -> T { // T1_j
    if (!closed && j == (long)N - 1) return hasVel ? rawT((long)N - 1) : T{};
    return vscale(rawT(j), fminus(j));
  };

  const T m0 = controlOut((long)i);     // T0_i
  const T m1 = controlIn((long)i + 1);  // T1_{i+1}

  const float s2 = s * s, s3 = s2 * s;
  const float h00 = 2.0f * s3 - 3.0f * s2 + 1.0f;
  const float h01 = -2.0f * s3 + 3.0f * s2;
  const float h10 = s3 - 2.0f * s2 + s;
  const float h11 = s3 - s2;

  return vadd(vadd(vscale(keyValue[i], h00), vscale(keyValue[i + 1], h01)),
              vadd(vscale(m0, h10), vscale(m1, h11)));
}

// Quaternion algebra for Squad
inline Quat quatConj(const Quat &q) { return Quat{-q.x, -q.y, -q.z, q.w}; } // unit inverse

/** @brief log of a unit quaternion -> pure quaternion (w=0). */
inline Quat quatLog(const Quat &q) {
  const double v = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
  if (v < 1e-12) return Quat{0.0, 0.0, 0.0, 0.0};
  const double w = std::clamp(q.w, -1.0, 1.0);
  const double f = std::atan2(v, w) / v;
  return Quat{q.x * f, q.y * f, q.z * f, 0.0};
}
/** @brief exp of a pure quaternion (w=0) -> unit quaternion. */
inline Quat quatExp(const Quat &q) {
  const double v = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z);
  if (v < 1e-12) return Quat{0.0, 0.0, 0.0, 1.0};
  const double s = std::sin(v) / v;
  return Quat{q.x * s, q.y * s, q.z * s, std::cos(v)};
}
/** @brief Shoemake intermediate (control) quaternion at key i. */
inline Quat squadIntermediate(const Quat &qprev, const Quat &qi, const Quat &qnext) {
  const Quat qinv = quatConj(qi);
  // q and -q encode the same rotation. The relative quaternion's scalar
  // component is dot(qi, neighbour). Match SLERP's hemisphere before taking
  // the logarithm, or a wrapped heading gives the tangent an extra turn.
  const auto logDelta = [&](const Quat &neighbour) {
    Quat d = quatMul(qinv, neighbour);
    if (d.w < 0.0) d = {-d.x, -d.y, -d.z, -d.w};
    return quatLog(d);
  };
  const Quat l1 = logDelta(qnext);
  const Quat l2 = logDelta(qprev);
  const Quat e{-(l1.x + l2.x) / 4.0, -(l1.y + l2.y) / 4.0, -(l1.z + l2.z) / 4.0, 0.0};
  return quatMul(qi, quatExp(e));
}

/**
 * @brief §19.4.13 SquadOrientationInterpolator: spherical cubic (Squad)
 *        interpolation of a rotation list. N=2 reduces to SLERP.
 *
 * The node's normalizeVelocity has nothing to act on: it rescales keyVelocity
 * values (§19.2.4), and this node has no such field.
 */
inline SFRotation squadOrientation(const MFFloat &key,
                                   const std::vector<SFRotation> &keyValue,
                                   float fraction) {
  const std::size_t N = std::min(key.size(), keyValue.size());
  if (N == 0) return SFRotation{0.0f, 0.0f, 1.0f, 0.0f};
  if (N == 1 || !(fraction > key.front())) return keyValue[0];
  if (fraction >= key[N - 1]) return keyValue[N - 1];

  const std::size_t lo = splineSegment(key, N, fraction);
  const std::size_t hi = lo + 1;
  const double seg = static_cast<double>(key[hi]) - key[lo];
  if (!(seg > 0.0) || !std::isfinite(seg)) return keyValue[lo];
  const double s = (static_cast<double>(fraction) - key[lo]) / seg;

  // Only the two endpoints and their immediate neighbours affect this span.
  const Quat q0 = quatFromRotation(keyValue[lo]);
  const Quat q1 = quatFromRotation(keyValue[hi]);
  const Quat arc = slerp(q0, q1, s);
  if (N == 2) return rotationFromQuat(arc);
  const Quat a0 = lo == 0 ? q0 : squadIntermediate(quatFromRotation(keyValue[lo - 1]), q0, q1);
  const Quat a1 = hi == N - 1 ? q1 : squadIntermediate(q0, q1, quatFromRotation(keyValue[hi + 1]));
  return rotationFromQuat(slerp(arc, slerp(a0, a1, s), 2.0 * s * (1.0 - s)));
}

/**
 * @brief §19.4.4 EaseInEaseOut: modify a time fraction with ease-in/ease-out.
 * @details easeInEaseOut pairs are (easeIn, easeOut); e_out = eieo[i].y (key i),
 *          e_in = eieo[i+1].x (key i+1). Returns the eased fraction remapped to
 *          the global key domain. Falls back to the identity (pass-through) when
 *          the key/easeInEaseOut data is insufficient.
 */
inline float easeInEaseOut(const MFFloat &key, const std::vector<SFVec2f> &eieo,
                           float fraction) {
  const std::size_t N = key.size();
  if (N < 2 || eieo.size() < N) return fraction;
  if (fraction <= key.front()) return key.front();
  if (fraction >= key.back()) return key.back();

  std::size_t i = 0;
  for (std::size_t k = 1; k < N; ++k) {
    if (fraction < key[k]) {
      i = k - 1;
      break;
    }
  }
  const float span = key[i + 1] - key[i];
  const float u = span > 0.0f ? (fraction - key[i]) / span : 0.0f; // local fraction
  float eout = eieo[i].y;     // easeOut for key i
  float ein = eieo[i + 1].x;  // easeIn for key i+1
  const float S = ein + eout;

  float modified;
  if (S < 0.0f) {
    modified = u;
  } else {
    if (S > 1.0f) {
      ein /= S;
      eout /= S;
    }
    const float t = 1.0f / (2.0f - eout - ein);
    if (u < eout)
      modified = (t / eout) * u * u;
    else if (u <= 1.0f - ein)
      modified = t * (2.0f * u - eout);
    else
      modified = 1.0f - (t * (1.0f - u) * (1.0f - u)) / ein;
  }
  return key[i] + modified * span; // remap local -> global
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SPLINE_INTERPOLATION_HPP
