#include "doctest/doctest.h"
// Antipodal normals need a finite unit result when sin(pi) approaches zero.

#include "Interpolation.hpp"

#include <cmath>
#include <string>

using namespace x3d;
using namespace x3d::runtime;

namespace {

bool finite3(const SFVec3f &v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}
bool isUnit(const SFVec3f &v) {
  double len = std::sqrt((double)v.x * v.x + (double)v.y * v.y + (double)v.z * v.z);
  return std::fabs(len - 1.0) < 1e-5;
}
bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

// Antipodal normals (dot == -1 exactly): must return a finite unit vector.
TEST_CASE("slerp normal: antipodal no NaN") {
  SFVec3f r = slerpNormal({0, 0, 1}, {0, 0, -1}, 0.5f);
  CHECK_MESSAGE((finite3(r)), ("antipodal slerpNormal returns finite (no NaN)"));
  CHECK_MESSAGE((isUnit(r)), ("antipodal slerpNormal returns a unit vector"));
}

// Near-antipodal: dot just above -1 must also stay finite/unit.
TEST_CASE("slerp normal: near antipodal no NaN") {
  // Slightly perturbed antipode.
  double e = 1e-7;
  double len = std::sqrt(e * e + 1.0);
  SFVec3f b{(float)(e / len), 0, (float)(-1.0 / len)};
  SFVec3f r = slerpNormal({0, 0, 1}, b, 0.5f);
  CHECK_MESSAGE((finite3(r)), ("near-antipodal slerpNormal returns finite (no NaN)"));
  CHECK_MESSAGE((isUnit(r)), ("near-antipodal slerpNormal returns a unit vector"));
}

TEST_CASE("slerp normal: nearly opposite directions advance by equal angles") {
  // §19.4.5. The x component rounds to -1 in SFVec3f, but y still
  // distinguishes these two arcs from one another and from an antipode.
  for (float y : {-1.e-4f, 1.e-4f}) {
    const SFVec3f b{-1, y, 0};
    const double arc = std::atan2(double(y), -1.0);
    for (float t : {0.25f, 0.5f, 0.75f}) {
      const auto r = slerpNormal({1, 0, 0}, b, t);
      CHECK(isUnit(r));
      CHECK(std::abs(std::atan2(double(r.y), double(r.x)) - t * arc) < 1.e-6);
      CHECK(r.z == 0);
    }
  }
}

// Endpoints (t=0, t=1) are exact.
TEST_CASE("slerp normal: endpoints") {
  SFVec3f a{1, 0, 0}, b{0, 1, 0};
  SFVec3f r0 = slerpNormal(a, b, 0.0f);
  SFVec3f r1 = slerpNormal(a, b, 1.0f);
  CHECK_MESSAGE((near(r0.x, 1) && near(r0.y, 0) && near(r0.z, 0)), ("t=0 returns a"));
  CHECK_MESSAGE((near(r1.x, 0) && near(r1.y, 1) && near(r1.z, 0)), ("t=1 returns b"));
}

// 90-degree apart: midpoint lies on the great-circle arc at 45 degrees.
TEST_CASE("slerp normal: ninety degrees") {
  SFVec3f a{1, 0, 0}, b{0, 1, 0};
  SFVec3f m = slerpNormal(a, b, 0.5f);
  CHECK_MESSAGE((finite3(m) && isUnit(m)), ("90-degree midpoint finite unit"));
  float c = (float)(std::sqrt(2.0) / 2.0); // cos 45
  CHECK_MESSAGE((near(m.x, c) && near(m.y, c) && near(m.z, 0)), ("90-degree midpoint is the 45-degree point on the arc"));
}

// Identical normals (dot == +1): finite unit, equals input.
TEST_CASE("slerp normal: identical") {
  SFVec3f r = slerpNormal({0, 1, 0}, {0, 1, 0}, 0.5f);
  CHECK_MESSAGE((finite3(r) && isUnit(r)), ("identical normals finite unit"));
  CHECK_MESSAGE((near(r.y, 1)), ("identical normals return the input direction"));
}

} // namespace

