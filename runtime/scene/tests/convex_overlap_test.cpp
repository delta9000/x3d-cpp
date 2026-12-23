// convex_overlap_test.cpp — ConvexOverlap.hpp against an independent answer, at
// every size: two random volumes are apart when a direction separates them and
// together when a point lies in both, both decided here in double precision.

#include "ConvexOverlap.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <random>

using namespace x3d::runtime;
using convex::Volume;
using Kind = convex::Volume::Kind;

namespace convex_overlap_test {

struct Vec {
  double x = 0, y = 0, z = 0;
  Vec operator+(const Vec &o) const { return {x + o.x, y + o.y, z + o.z}; }
  Vec operator-(const Vec &o) const { return {x - o.x, y - o.y, z - o.z}; }
  Vec operator*(double k) const { return {x * k, y * k, z * k}; }
  double dot(const Vec &o) const { return x * o.x + y * o.y + z * o.z; }
};

// The farthest point of `v` along `d`: the best over its corners, rims and
// round surface.
inline Vec farthest(const Volume &v, const Vec &d) {
  const auto &m = v.world.m;
  const auto column = [&](int c) { return Vec{m[c * 4], m[c * 4 + 1], m[c * 4 + 2]}; };
  const Vec l{column(0).dot(d), column(1).dot(d), column(2).dot(d)};
  const auto place = [&](const Vec &p) {
    return column(0) * p.x + column(1) * p.y + column(2) * p.z + column(3);
  };
  const double ring = std::hypot(l.x, l.z), whole = std::hypot(l.x, l.y, l.z);
  const double r = v.radius, half = v.height / 2.0;
  const Vec rim = ring > 0 ? Vec{l.x * r / ring, 0, l.z * r / ring} : Vec{};
  std::vector<Vec> corners;
  switch (v.kind) {
  case Kind::Sphere: return place(whole > 0 ? l * (r / whole) : Vec{});
  case Kind::Cylinder: corners = {rim + Vec{0, half, 0}, rim - Vec{0, half, 0}}; break;
  case Kind::Cone: corners = {{0, half, 0}, rim - Vec{0, half, 0}}; break;
  case Kind::Box:
    for (int i = 0; i < 8; ++i)
      corners.push_back({i & 1 ? v.half.x : -v.half.x, i & 2 ? v.half.y : -v.half.y,
                         i & 4 ? v.half.z : -v.half.z});
    break;
  case Kind::Hull:
    for (const SFVec3f &p : v.points) corners.push_back({p.x, p.y, p.z});
    break;
  }
  return place(*std::max_element(corners.begin(), corners.end(), [&](const Vec &a, const Vec &b) {
    return a.dot(l) < b.dot(l);
  }));
}

enum class Answer { Apart, Together, Close };

// The point of A - B nearest the origin, by Frank-Wolfe steps. `size` is the
// size of the volumes; a gap under a ten-thousandth of it is too close to call.
inline Answer separation(const Volume &a, const Volume &b, double size) {
  Vec x = farthest(a, {1, 0, 0}) - farthest(b, {-1, 0, 0});
  for (int i = 0; i < 4000; ++i) {
    const double far = std::sqrt(x.dot(x));
    if (far < 1e-5 * size) return Answer::Together;
    const Vec s = farthest(a, x * -1) - farthest(b, x);
    if (x.dot(s) / far > 1e-4 * size) return Answer::Apart;
    const Vec step = s - x;
    const double span = step.dot(step);
    if (span == 0) break;
    x = x + step * std::clamp(-x.dot(step) / span, 0.0, 1.0);
  }
  return Answer::Close;
}

class Random {
public:
  explicit Random(unsigned seed) : engine_(seed) {}
  float in(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(engine_); }
  SFVec3f vec(float lo, float hi) {
    const float x = in(lo, hi), y = in(lo, hi);
    return {x, y, in(lo, hi)};
  }
  Volume volume(float size) {
    const SFVec3f at = vec(-2 * size, 2 * size), axis = vec(0.1f, 1);
    const float angle = in(-3, 3);
    const Mat4 world = Mat4::translation(at) * Mat4::rotation({axis.x, axis.y, axis.z, angle}) *
                       Mat4::scale(vec(0.3f, 1.5f));
    const auto kind = static_cast<Kind>(std::uniform_int_distribution<int>(0, 4)(engine_));
    if (kind == Kind::Hull) {
      std::vector<SFVec3f> points(std::uniform_int_distribution<std::size_t>(1, 6)(engine_));
      for (SFVec3f &p : points) p = vec(-size, size);
      return Volume::hull(points, world);
    }
    const float radius = in(0.3f, 1.5f) * size, height = in(0.6f, 3) * size;
    return Volume::primitive(kind, radius, height, vec(0.3f * size, 1.5f * size), world);
  }

private:
  std::mt19937 engine_;
};

} // namespace convex_overlap_test

using namespace convex_overlap_test;

TEST_CASE("convex volumes overlap exactly when no plane separates them, at any size") {
  for (const float size : {1e4f, 1.0f, 1e-2f, 1e-3f, 1e-4f, 1e-5f}) {
    CAPTURE(size);
    Random random(7);
    int wrong = 0, together = 0, apart = 0;
    for (int i = 0; i < 3000; ++i) {
      const Volume a = random.volume(size), b = random.volume(size);
      const Answer answer = separation(a, b, size);
      if (answer == Answer::Close) continue;
      const bool touch = answer == Answer::Together;
      ++(touch ? together : apart);
      wrong += convex::intersects(a, b) != touch;
      wrong += convex::intersects(b, a) != touch;
    }
    CHECK(wrong == 0);
    CHECK(together > 300);
    CHECK(apart > 1500);
  }
}

TEST_CASE("a point is in a convex volume within a thousandth of the boundary, at any size") {
  for (const float size : {1e4f, 1.0f, 1e-2f, 1e-3f, 1e-4f, 1e-5f}) {
    CAPTURE(size);
    Random random(11);
    int wrong = 0;
    for (int i = 0; i < 3000; ++i) {
      const Volume v = random.volume(size);
      if (v.kind == Kind::Hull && v.points.size() < 5) continue; // flat: no inside
      // A point of the surface, moved toward the middle and away from it.
      const SFVec3f way = random.vec(-1, 1), middle = v.center();
      const Vec edge = farthest(v, {way.x, way.y, way.z}), c{middle.x, middle.y, middle.z};
      const auto at = [&](double k) {
        const Vec p = c + (edge - c) * k;
        return SFVec3f{float(p.x), float(p.y), float(p.z)};
      };
      wrong += !convex::contains(v, at(0.999));
      wrong += convex::contains(v, at(1.001));
    }
    CHECK(wrong == 0);
  }
}

TEST_CASE("volumes that are empty or not finite overlap nothing") {
  const Volume ball = Volume::primitive(Kind::Sphere, 1, 0, {}, Mat4::identity());
  CHECK_FALSE(convex::intersects(ball, Volume{}));
  CHECK_FALSE(convex::intersects(Volume{}, ball));
  const Volume nowhere = Volume::primitive(Kind::Sphere, 1, 0, {}, Mat4::translation({NAN, 0, 0}));
  CHECK_FALSE(convex::intersects(ball, nowhere));
  CHECK_FALSE(convex::intersects(nowhere, ball));
  CHECK_FALSE(convex::intersects(ball, Volume::hull({{0, INFINITY, 0}}, Mat4::identity())));
  CHECK_FALSE(convex::intersects(ball, Volume::box({1, 1, NAN}, Mat4::identity())));
  // One point against the same point, and against another.
  const Volume point = Volume::hull({{1, 2, 3}}, Mat4::identity());
  CHECK(convex::intersects(point, point));
  CHECK_FALSE(convex::intersects(point, Volume::hull({{1, 2, 3.001f}}, Mat4::identity())));
}
