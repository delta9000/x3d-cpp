#ifndef X3D_RUNTIME_FOLLOWER_ARITH_HPP
#define X3D_RUNTIME_FOLLOWER_ARITH_HPP
#include "Interpolation.hpp" // slerpRotation, Quat, quatFromRotation
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>
#include "CoreTypes.hpp"
namespace x3d::runtime {
template <typename T> struct FollowerArith;

// A damper keeps its filters in double (`State`): a frame's step near the
// destination is smaller than a float step of a large value, so a float filter
// stops short of the destination and its transition never ends.
// `settled(filter, input, tol)` also holds once no float output can show the
// difference, which ends a transition with tolerance 0.
template <typename V> struct FollowerState;

/// Elements a follower value holds: an MF value's length, else 1.
template <typename T> std::size_t followerWeight(const T &) { return 1; }
template <typename E> std::size_t followerWeight(const std::vector<E> &v) { return v.size(); }

template <> struct FollowerArith<float> {
  static float lerp(const float &a, const float &b, float t){ return a + (b-a)*t; }
  static float dist(const float &a, const float &b){ return std::fabs(a-b); }
  // SF/scalar types: no reshape needed, return v unchanged.
  static float reshapeLike(const float &v, const float &){ return v; }
  using Delta = float;
  static Delta delta(float from, float to) { return to - from; }
  static float applyTap(float value, Delta d, float s) { return value + d * s; }
};
template <> struct FollowerArith<SFVec2f> {
  static SFVec2f lerp(const SFVec2f &a, const SFVec2f &b, float t){ return {a.x+(b.x-a.x)*t, a.y+(b.y-a.y)*t}; }
  static float dist(const SFVec2f &a, const SFVec2f &b){ return std::hypot(a.x-b.x, a.y-b.y); }
  static SFVec2f reshapeLike(const SFVec2f &v, const SFVec2f &){ return v; }
  using Delta = SFVec2f;
  static Delta delta(SFVec2f a, SFVec2f b) { return {b.x-a.x,b.y-a.y}; }
  static SFVec2f applyTap(SFVec2f a, Delta b, float s) { return {a.x+b.x*s,a.y+b.y*s}; }
};
template <> struct FollowerArith<SFVec3f> {
  static SFVec3f lerp(const SFVec3f &a, const SFVec3f &b, float t){ return {a.x+(b.x-a.x)*t, a.y+(b.y-a.y)*t, a.z+(b.z-a.z)*t}; }
  static float dist(const SFVec3f &a, const SFVec3f &b){ float dx=a.x-b.x,dy=a.y-b.y,dz=a.z-b.z; return std::sqrt(dx*dx+dy*dy+dz*dz); }
  static SFVec3f reshapeLike(const SFVec3f &v, const SFVec3f &){ return v; }
  using Delta = SFVec3f;
  static Delta delta(SFVec3f a, SFVec3f b) { return {b.x-a.x,b.y-a.y,b.z-a.z}; }
  static SFVec3f applyTap(SFVec3f a, Delta b, float s) { return {a.x+b.x*s,a.y+b.y*s,a.z+b.z*s}; }
};
template <> struct FollowerArith<SFColor> {
  static SFColor lerp(const SFColor &a, const SFColor &b, float t){ return {a.r+(b.r-a.r)*t, a.g+(b.g-a.g)*t, a.b+(b.b-a.b)*t}; }
  static float dist(const SFColor &a, const SFColor &b){ float dr=a.r-b.r,dg=a.g-b.g,db=a.b-b.b; return std::sqrt(dr*dr+dg*dg+db*db); }
  static SFColor reshapeLike(const SFColor &v, const SFColor &){ return v; }
  using Delta = SFColor;
  static Delta delta(SFColor a, SFColor b) { return {b.r-a.r,b.g-a.g,b.b-a.b}; }
  static SFColor applyTap(SFColor a, Delta b, float s) { return {a.r+b.r*s,a.g+b.g*s,a.b+b.b*s}; }
};
template <> struct FollowerArith<SFRotation> {
  static SFRotation lerp(const SFRotation &a, const SFRotation &b, float t){ return slerpRotation(a, b, t); }
  static float dist(const SFRotation &a, const SFRotation &b){
    if (a.x == b.x && a.y == b.y && a.z == b.z && a.angle == b.angle) return 0.0f;
    Quat qa = quatFromRotation(a), qb = quatFromRotation(b);
    if (qa.x == qb.x && qa.y == qb.y && qa.z == qb.z && qa.w == qb.w) return 0.0f;
    // Geodesic angle via relative quaternion: avoids acos(1 - eps) precision loss near 0.
    Quat rel = quatMul(Quat{-qa.x, -qa.y, -qa.z, qa.w}, qb);
    double v = std::sqrt(rel.x*rel.x + rel.y*rel.y + rel.z*rel.z);
    return static_cast<float>(2.0 * std::atan2(v, std::fabs(rel.w)));
  }
  static SFRotation reshapeLike(const SFRotation &v, const SFRotation &){ return v; }
  using Delta = Quat;
  static Delta delta(const SFRotation &from, const SFRotation &to) {
    Quat a = quatFromRotation(from), b = quatFromRotation(to);
    Quat inverse{-a.x, -a.y, -a.z, a.w};
    return quatMul(inverse, b);
  }
  static SFRotation applyTap(const SFRotation &value, const Delta &delta, float s) {
    Quat current = quatFromRotation(value);
    Quat target = quatMul(current, delta);
    return rotationFromQuat(slerp(current, target, s));
  }
};
// Broadcast v to like's length: element i = v[i] if in range, else v.back().
// An empty v takes like's elements.
template <typename E> std::vector<E> reshapeElements(const std::vector<E> &v, const std::vector<E> &like) {
  if (v.size() == like.size() || v.empty()) return v.empty() ? like : v;
  std::vector<E> out = v;
  out.resize(like.size(), v.back());
  return out;
}

// MF: element-wise, output adopts b's length (the destination's shape).
template <typename Elem> struct MFFollowerArith {
  using V = std::vector<Elem>;
  static V lerp(const V &a, const V &b, float t){
    V out(b.size());
    for(size_t i=0;i<b.size();++i)
      out[i] = (i<a.size()) ? FollowerArith<Elem>::lerp(a[i], b[i], t) : b[i];
    return out;
  }
  static float dist(const V &a, const V &b){
    float m=0.f; size_t n=std::min(a.size(), b.size());
    for(size_t i=0;i<n;++i) m=std::max(m, FollowerArith<Elem>::dist(a[i], b[i]));
    if(a.size()!=b.size()) m=std::max(m, 1e9f); // length mismatch => not converged
    return m;
  }
  static V reshapeLike(const V &v, const V &like) { return reshapeElements(v, like); }
  using Delta = std::vector<typename FollowerArith<Elem>::Delta>;
  static Delta delta(const V &from, const V &to) {
    Delta out(to.size());
    for (size_t i=0;i<to.size();++i)
      out[i] = FollowerArith<Elem>::delta(i<from.size() ? from[i] : Elem{}, to[i]);
    return out;
  }
  static V applyTap(const V &value, const Delta &d, float s) {
    V out(d.size());
    for (size_t i=0;i<d.size();++i)
      out[i] = FollowerArith<Elem>::applyTap(i<value.size() ? value[i] : Elem{}, d[i], s);
    return out;
  }
};
template <std::size_t N> struct FollowerComponents {
  using State = std::array<double, N>;
  static State step(const State &in, const State &current, double a) {
    State out;
    for (std::size_t i = 0; i < N; ++i) out[i] = in[i] + (current[i] - in[i]) * a;
    return out;
  }
  static bool settled(const State &filter, const State &in, double tol) {
    double sum = 0.0;
    bool same = true;
    for (std::size_t i = 0; i < N; ++i) {
      const double d = filter[i] - in[i];
      sum += d * d;
      same = same && static_cast<float>(filter[i]) == static_cast<float>(in[i]);
    }
    return same || !(std::sqrt(sum) > tol);
  }
  static State reshapeLike(const State &v, const State &) { return v; }
};
template <> struct FollowerState<float> : FollowerComponents<1> {
  static State widen(float v) { return {v}; }
  static float narrow(const State &s) { return static_cast<float>(s[0]); }
};
template <> struct FollowerState<SFVec2f> : FollowerComponents<2> {
  static State widen(const SFVec2f &v) { return {v.x, v.y}; }
  static SFVec2f narrow(const State &s) { return {static_cast<float>(s[0]), static_cast<float>(s[1])}; }
};
template <> struct FollowerState<SFVec3f> : FollowerComponents<3> {
  static State widen(const SFVec3f &v) { return {v.x, v.y, v.z}; }
  static SFVec3f narrow(const State &s) {
    return {static_cast<float>(s[0]), static_cast<float>(s[1]), static_cast<float>(s[2])};
  }
};
template <> struct FollowerState<SFColor> : FollowerComponents<3> {
  static State widen(const SFColor &v) { return {v.r, v.g, v.b}; }
  static SFColor narrow(const State &s) {
    return {static_cast<float>(s[0]), static_cast<float>(s[1]), static_cast<float>(s[2])};
  }
};
template <> struct FollowerState<SFRotation> {
  using State = Quat;
  static State widen(const SFRotation &v) { return quatFromRotation(v); }
  static SFRotation narrow(const State &s) { return rotationFromQuat(s); }
  static State step(const State &in, const State &current, double a) {
    const Quat q = slerp(in, current, a);
    const double len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return Quat{q.x / len, q.y / len, q.z / len, q.w / len};
  }
  static bool settled(const State &filter, const State &in, double tol) {
    const Quat rel = quatMul(Quat{-filter.x, -filter.y, -filter.z, filter.w}, in);
    const double v = std::sqrt(rel.x * rel.x + rel.y * rel.y + rel.z * rel.z);
    return !(2.0 * std::atan2(v, std::fabs(rel.w)) > std::max(tol, 1e-7));
  }
  static State reshapeLike(const State &v, const State &) { return v; }
};
template <typename Elem> struct FollowerState<std::vector<Elem>> {
  using One = FollowerState<Elem>;
  using State = std::vector<typename One::State>;
  static State widen(const std::vector<Elem> &v) {
    State out(v.size());
    for (std::size_t i = 0; i < v.size(); ++i) out[i] = One::widen(v[i]);
    return out;
  }
  static std::vector<Elem> narrow(const State &s) {
    std::vector<Elem> out(s.size());
    for (std::size_t i = 0; i < s.size(); ++i) out[i] = One::narrow(s[i]);
    return out;
  }
  // The result has the current value's length; a new element starts there.
  static State step(const State &in, const State &current, double a) {
    State out = current;
    for (std::size_t i = 0; i < std::min(in.size(), current.size()); ++i)
      out[i] = One::step(in[i], current[i], a);
    return out;
  }
  static bool settled(const State &filter, const State &in, double tol) {
    if (filter.size() != in.size()) return false;
    for (std::size_t i = 0; i < in.size(); ++i)
      if (!One::settled(filter[i], in[i], tol)) return false;
    return true;
  }
  static State reshapeLike(const State &v, const State &like) { return reshapeElements(v, like); }
};
template <> struct FollowerArith<MFVec3f> : MFFollowerArith<SFVec3f> {};
template <> struct FollowerArith<MFVec2f> : MFFollowerArith<SFVec2f> {};
} // namespace x3d::runtime
#endif
