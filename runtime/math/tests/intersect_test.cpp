#include "Intersect.hpp"
#include "doctest/doctest.h"
#include <cmath>
using namespace x3d::runtime;
static bool feq(float a, float b) { return std::fabs(a - b) < 1e-3f; }

TEST_CASE("intersect: ray against cone and cylinder") {
  Aabb box = Aabb::fromCenterSize({0,0,0}, {2,2,2}); // [-1,1]^3
  // ray from +z toward -z hits front face z=1 at t=9 (origin z=10)
  auto a = rayAabb(Ray{{0,0,10},{0,0,-1}}, box);
  CHECK((a && feq(*a, 9)));
  // miss (parallel, outside)
  CHECK((!rayAabb(Ray{{5,5,10},{0,0,-1}}, box)));
  // origin inside -> entry t is the exit (>0)
  auto inside = rayAabb(Ray{{0,0,0},{0,0,-1}}, box);
  CHECK((inside && feq(*inside, 1)));

  // unit sphere at origin, ray from +z
  auto s = raySphere(Ray{{0,0,10},{0,0,-1}}, 1.0f);
  CHECK((s && feq(*s, 9)));
  CHECK((!raySphere(Ray{{5,0,10},{0,0,-1}}, 1.0f))); // miss
  CHECK((!raySphere(Ray{{0,0,10},{0,0,-1}}, 0.0f))); // radius 0 -> none

  // triangle in z=0 plane; ray from +z through (0.25,0.25)
  SFVec3f v0{0,0,0}, v1{1,0,0}, v2{0,1,0};
  auto t = rayTriangle(Ray{{0.25f,0.25f,5},{0,0,-1}}, v0,v1,v2);
  CHECK((t && feq(*t, 5)));
  // outside the triangle
  CHECK((!rayTriangle(Ray{{1,1,5},{0,0,-1}}, v0,v1,v2)));

  // rayCone (X3D §13.3.2)
  // At y=0 the default cone radius is 0.5, so the front hit from z=10 has t=9.5.
  SUBCASE("rayCone (§13.3.2)") {
    auto hc = rayCone(Ray{{0,0,10},{0,0,-1}}, 1.0f, 2.0f);
    // lateral surface at y=0 has r=0.5 -> hit z=0.5, t = 10-0.5 = 9.5
    CHECK((hc && feq(hc->t, 9.5f)));
    CHECK(hc->surface == SolidSurface::Side);

    // At y=0.9 the cone radius is 0.05; x=0.9 stays outside it while crossing the AABB.
    auto cone_corner_miss = rayCone(Ray{{0.9f,0.9f,10},{0,0,-1}}, 1.0f, 2.0f);
    CHECK((!cone_corner_miss)); // tighter than AABB

    // Bottom cap hit: ray straight down from above toward y=-1.
    // The ray (0.5,10,0) going (0,-1,0) first hits the lateral surface at y=0
    // (t=10) where cone radius at y=0 is 0.5, x=0.5 is on the surface. Then
    // hits the base cap at y=-1 (t=11). So best is the lateral hit t=10.
    auto hcap = rayCone(Ray{{0.5f,10,0},{0,-1,0}}, 1.0f, 2.0f);
    CHECK((hcap && feq(hcap->t, 10.0f))); // lateral hit at t=10 beats cap at t=11
    CHECK(hcap->surface == SolidSurface::Side);

    // Ray parallel to axis from outside but inside AABB x-range — hits only cap
    // if x is within base radius (side=false, bottom=true).
    // Same ray, but only the bottom cap: t = (−1 − 10)/(−1) = 11.
    auto hcap2 = rayCone(Ray{{0.5f,10,0},{0,-1,0}}, 1.0f, 2.0f, /*side=*/false, /*bottom=*/true);
    CHECK((hcap2 && feq(hcap2->t, 11.0f)));
    CHECK(hcap2->surface == SolidSurface::Bottom);
    // side=true, bottom=false: ray through y=0 laterally from above
    auto hlat = rayCone(Ray{{0,0,10},{0,0,-1}}, 1.0f, 2.0f, /*side=*/true, /*bottom=*/false);
    CHECK((hlat && feq(hlat->t, 9.5f)));
    // both false -> nullopt
    CHECK((!rayCone(Ray{{0,0,10},{0,0,-1}}, 1.0f, 2.0f, false, false)));
    // degenerate
    CHECK((!rayCone(Ray{{0,0,10},{0,0,-1}}, 0.0f, 2.0f)));
    CHECK((!rayCone(Ray{{0,0,10},{0,0,-1}}, 1.0f, 0.0f)));
  }

  // rayCylinder (X3D §13.3.3)
  // Default cylinder: radius=1, height=2 -> spans y in [-1,1].
  // Ray from +z at (0,0,10) going -z hits lateral surface at z=1, t=9.
  SUBCASE("rayCylinder (§13.3.3)") {
    auto hcyl = rayCylinder(Ray{{0,0,10},{0,0,-1}}, 1.0f, 2.0f);
    CHECK((hcyl && feq(hcyl->t, 9.0f)));
    CHECK(hcyl->surface == SolidSurface::Side);

    // y stays at 1.1, outside the cylinder height [-1,1]; dy=0 also misses the caps.
    auto cyl_height_miss = rayCylinder(Ray{{0.9f,1.1f,10},{0,0,-1}}, 1.0f, 2.0f);
    CHECK((!cyl_height_miss)); // outside height range

    // A ray parallel to the caps and above the cylinder cannot hit it.
    auto cyl_top_miss = rayCylinder(Ray{{0,2,0},{0,0,-1}}, 1.0f, 2.0f);
    CHECK((!cyl_top_miss)); // ray at y=2, cylinder ends at y=1, going -z misses

    // Caps:
    auto htopcap = rayCylinder(Ray{{0.5f,10,0},{0,-1,0}}, 1.0f, 2.0f);
    CHECK((htopcap && feq(htopcap->t, 9.0f))); // top cap at y=1, t=10-1=9
    CHECK(htopcap->surface == SolidSurface::Top);

    auto hbtmcap = rayCylinder(Ray{{0.5f,-10,0},{0,1,0}}, 1.0f, 2.0f);
    CHECK((hbtmcap && feq(hbtmcap->t, 9.0f))); // bottom cap at y=-1, t=10-1=9
    CHECK(hbtmcap->surface == SolidSurface::Bottom);

    // Flags: side=false, top/bottom=false -> no hit
    CHECK((!rayCylinder(Ray{{0,0,10},{0,0,-1}}, 1.0f, 2.0f, false, false, false)));
    // side only
    auto side_only = rayCylinder(Ray{{0,0,10},{0,0,-1}}, 1.0f, 2.0f, true, false, false);
    CHECK((side_only && feq(side_only->t, 9.0f)));
    // degenerate
    CHECK((!rayCylinder(Ray{{0,0,10},{0,0,-1}}, 0.0f, 2.0f)));
    CHECK((!rayCylinder(Ray{{0,0,10},{0,0,-1}}, 1.0f, 0.0f)));
  }
}

// A bearing from 100 m away at a 5 cm shape: x = 0.03 meets radius 0.05 at
// z = 0.04.
TEST_CASE("intersect: a small shape far from the origin keeps its surface") {
  const Ray far{{0.03f, 0, 100}, {0, 0, -1}};
  const auto near = [](std::optional<float> t, float z) {
    return t && std::fabs(100 - *t - z) < 2e-5f;
  };
  CHECK(near(raySphere(far, 0.05f), 0.04f));
  const auto distance = [](std::optional<SolidHit> hit) {
    return hit ? std::optional<float>(hit->t) : std::nullopt;
  };
  CHECK(near(distance(rayCylinder(far, 0.05f, 1.0f)), 0.04f));
  CHECK(near(distance(rayCone(far, 0.1f, 1.0f)), 0.04f)); // radius 0.05 halfway up
}

TEST_CASE("intersect: NaN in the ray or the box is a miss") {
  const float nan = std::nanf("");
  Aabb box = Aabb::fromCenterSize({0, 0, 0}, {2, 2, 2});
  CHECK_FALSE(rayAabb(Ray{{0, 0, 10}, {nan, 0, -1}}, box));
  CHECK_FALSE(rayAabb(Ray{{nan, 0, 10}, {0, 0, -1}}, box));
  Aabb bad = box;
  bad.max.x = nan;
  CHECK_FALSE(rayAabb(Ray{{0, 0, 10}, {0, 0, -1}}, bad));
}

#include "ConvexOverlap.hpp"

TEST_CASE("convex overlap: non-finite volumes do not overlap") {
  using namespace x3d::runtime::convex;
  const float nan = std::nanf("");
  const Volume box = Volume::box({1, 1, 1}, Mat4::identity());
  CHECK(intersects(box, Volume::box({1, 1, 1}, Mat4::translation({0.5f, 0, 0}))));
  CHECK_FALSE(intersects(box, Volume::box({1, 1, 1}, Mat4::translation({5, 0, 0}))));
  CHECK_FALSE(intersects(box, Volume::hull({{nan, 0, 0}, {1, 1, 1}, {0, 1, 0}}, Mat4::identity())));
}

TEST_CASE("intersect: a round shape is hit whatever the length of the direction") {
  // A frame scaled by 1e7 makes the local direction 1e-7 long.
  struct Scaled {
    float operator()(const std::optional<float> &hit, float length) const { return hit ? *hit * length : -1.0f; }
    float operator()(const std::optional<SolidHit> &hit, float length) const { return hit ? hit->t * length : -1.0f; }
  };
  const Scaled t;
  for (const float length : {1.0f, 1e-6f, 1e-7f, 1e-11f, 1e7f}) {
    CAPTURE(length);
    const Ray across{{0, 0, 10}, {0, 0, -length}}, down{{0.5f, 10, 0}, {0, -length, 0}};
    CHECK(t(raySphere(across, 1), length) == doctest::Approx(9));
    CHECK(t(rayCylinder(across, 1, 2), length) == doctest::Approx(9));
    CHECK(t(rayCylinder(down, 1, 2), length) == doctest::Approx(9));
    CHECK(t(rayCone(across, 1, 2), length) == doctest::Approx(9.5));
    CHECK(t(rayCone(down, 1, 2), length) == doctest::Approx(10));
    CHECK(t(rayCone({{0.5f, -10, 0}, {0, length, 0}}, 1, 2), length) == doctest::Approx(9));
  }
}
