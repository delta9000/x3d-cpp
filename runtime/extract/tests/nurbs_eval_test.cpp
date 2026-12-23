// nurbs_eval_test.cpp — pure-math NURBS evaluation (no X3D nodes).
#include "NurbsEval.hpp"
#include "doctest/doctest.h"
#include <cmath>
#include <limits>
#include <vector>

using namespace x3d::core;
using namespace x3d::runtime::extract;

static bool feq(double a, double b, double e = 1e-6) { return std::fabs(a - b) < e; }

TEST_CASE("nurbs_curve_degree1_is_polyline") {
  // order 2 (degree 1), uniform weights => samples lie ON the control polygon.
  nurbs::CurveDef c;
  c.cp = {{0,0,0},{1,0,0},{1,1,0}};
  c.order = 2;
  auto pts = nurbs::tessellateCurve(c, 4);
  CHECK(pts.size() == 5);
  // endpoints interpolated (clamped)
  CHECK((feq(pts.front().x,0) && feq(pts.front().y,0)));
  CHECK((feq(pts.back().x,1)  && feq(pts.back().y,1)));
  // midpoint of a degree-1 spline at t=0.5 of domain is the middle control point
  CHECK((feq(pts[2].x,1) && feq(pts[2].y,0)));
}

TEST_CASE("nurbs_curve_bezier_reduction") {
  // order 4, 4 control points, no interior knots => single cubic Bezier.
  nurbs::CurveDef c;
  c.cp = {{0,0,0},{1,2,0},{3,3,0},{4,0,0}};
  c.order = 4;
  auto pts = nurbs::tessellateCurve(c, 8);
  // compare to direct de Casteljau at the same evenly-spaced t in [0,1]
  auto bez = [&](double t){
    double mt=1-t;
    double b0=mt*mt*mt, b1=3*mt*mt*t, b2=3*mt*t*t, b3=t*t*t;
    return SFVec3f{ (float)(b0*0+b1*1+b2*3+b3*4),
                    (float)(b0*0+b1*2+b2*3+b3*0), 0.f };
  };
  for (int i=0;i<=8;++i){
    auto e = bez(i/8.0);
    CHECK((feq(pts[i].x,e.x,1e-5) && feq(pts[i].y,e.y,1e-5)));
  }
}

TEST_CASE("nurbs_curve_exact_unit_circle") {
  // Rational quadratic, 9 control points, weights cos45 on the corners.
  // Verified in double precision to 2.2e-16; here points are stored as SFVec3f
  // (float), so the achievable radius error is ~1 float ulp (~6e-8). Tolerance
  // 1e-6 is the float-correct bound (the math is exact; only storage is float).
  // Control points are plain Euclidean corners here => Euclidean weight mode.
  const double s = std::sqrt(2.0)/2.0;
  nurbs::CurveDef c;
  c.cp = {{1,0,0},{1,1,0},{0,1,0},{-1,1,0},{-1,0,0},
          {-1,-1,0},{0,-1,0},{1,-1,0},{1,0,0}};
  c.w  = {1,s,1,s,1,s,1,s,1};
  c.knot = {0,0,0, 0.5,0.5, 1,1, 1.5,1.5, 2,2,2};
  c.order = 3;
  c.weightMode = nurbs::NurbsWeightMode::Euclidean;
  auto pts = nurbs::tessellateCurve(c, 64);
  CHECK(pts.size() == 65);
  for (auto& p : pts) CHECK(feq((double)p.x*p.x + (double)p.y*p.y, 1.0, 1e-6));
}

TEST_CASE("nurbs_curve_premultiplied_unit_circle") {
  // same unit circle, but control points premultiplied by weight (the
  // default, ecosystem convention). The corner points become s*(±1,±1) and the
  // evaluator uses them verbatim in the numerator. Must trace the same circle.
  const double s = std::sqrt(2.0)/2.0;
  nurbs::CurveDef c;
  c.cp = {{1,0,0},{(float)s,(float)s,0},{0,1,0},{(float)-s,(float)s,0},{-1,0,0},
          {(float)-s,(float)-s,0},{0,-1,0},{(float)s,(float)-s,0},{1,0,0}};
  c.w  = {1,s,1,s,1,s,1,s,1};
  c.knot = {0,0,0, 0.5,0.5, 1,1, 1.5,1.5, 2,2,2};
  c.order = 3;
  // default weightMode == Premultiplied
  auto pts = nurbs::tessellateCurve(c, 64);
  CHECK(pts.size() == 65);
  for (auto& p : pts) CHECK(feq((double)p.x*p.x + (double)p.y*p.y, 1.0, 1e-6));
}

TEST_CASE("nurbs_curve_unit_weights_mode_agnostic") {
  // with all weights == 1 the two conventions coincide bit-for-bit, so
  // the common case (and every existing unit-weight golden) is unaffected.
  nurbs::CurveDef base;
  base.cp = {{0,0,0},{1,2,0},{3,1,0},{4,4,0}};
  base.order = 3;
  nurbs::CurveDef e = base; e.weightMode = nurbs::NurbsWeightMode::Euclidean;
  nurbs::CurveDef p = base; p.weightMode = nurbs::NurbsWeightMode::Premultiplied;
  auto pe = nurbs::tessellateCurve(e, 20);
  auto pp = nurbs::tessellateCurve(p, 20);
  REQUIRE(pe.size() == pp.size());
  for (std::size_t i = 0; i < pe.size(); ++i) {
    CHECK(pe[i].x == pp[i].x);
    CHECK(pe[i].y == pp[i].y);
    CHECK(pe[i].z == pp[i].z);
  }
}

TEST_CASE("nurbs_curve_closed_periodic") {
  // Square control net, degree 2, closed. Verified against a reference closed
  // spline: wrapping order-1 points + uniform knots traces a smooth closed loop.
  nurbs::CurveDef c;
  c.cp = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0, 0}};
  c.order = 3;
  c.closed = true;
  auto pts = nurbs::tessellateCurve(c, 12);
  CHECK(pts.size() == 13);
  // closed loop: first sample == last sample
  CHECK((feq(pts.front().x, pts.back().x) && feq(pts.front().y, pts.back().y)));
  // golden start points (machine-verified): (0.5,0), (0.7778,0.0556), (0.9444,0.2222)
  CHECK((feq(pts[0].x,0.5,1e-4)    && feq(pts[0].y,0.0,1e-4)));
  CHECK((feq(pts[1].x,0.77778,1e-4) && feq(pts[1].y,0.05556,1e-4)));
  CHECK((feq(pts[2].x,0.94444,1e-4) && feq(pts[2].y,0.22222,1e-4)));
  // C1 across the seam: the seam vertex must be no more "kinked" than the
  // vertex diametrically opposite it. By the square's symmetry those two
  // chord-turning values are identical (verified == to 1e-16) for a correct
  // periodic basis; a C0 kink at the seam would make the seam value far smaller.
  // (An absolute "tangent ~ 1" check is wrong here: adjacent chords straddle the
  // true tangent by the curvature, capping the dot at ~0.923 at every vertex.)
  auto turnDot = [&](int prev, int v, int next){
    SFVec3f a{pts[v].x-pts[prev].x, pts[v].y-pts[prev].y, 0};
    SFVec3f b{pts[next].x-pts[v].x, pts[next].y-pts[v].y, 0};
    double la=std::sqrt(a.x*a.x+a.y*a.y), lb=std::sqrt(b.x*b.x+b.y*b.y);
    return (a.x*b.x+a.y*b.y)/(la*lb);
  };
  double seam = turnDot(11, 12, 1); // incoming pts[11]->pts[12](==pts[0]), outgoing ->pts[1]
  double opp  = turnDot(5, 6, 7);   // diametrically opposite (top-mid) smooth vertex
  CHECK(feq(seam, opp, 1e-3));      // seam as smooth as the symmetric opposite vertex
}

TEST_CASE("nurbs_surface_planar_normals") {
  // Bilinear (order 2x2) patch over a planar z=0 grid => every normal is +Z,
  // every point lies on z=0.
  nurbs::SurfaceDef s;
  s.uDim = 2; s.vDim = 2; s.uOrder = 2; s.vOrder = 2;
  s.cp = {{0,0,0},{2,0,0},   // v=0 row (u fastest)
          {0,3,0},{2,3,0}};  // v=1 row
  auto g = nurbs::tessellateSurface(s, 3, 3);
  CHECK(g.size() == 16);
  for (auto& sm : g) {
    CHECK(feq(sm.p.z, 0.0, 1e-6));
    CHECK((feq(std::fabs(sm.n.z), 1.0, 1e-6))); // unit +/-Z
    CHECK((feq(sm.n.x,0,1e-6) && feq(sm.n.y,0,1e-6)));
  }
}

TEST_CASE("nurbs_surface_analytic_normal_matches_finite_difference") {
  // Curved bicubic-ish patch: analytic normal must match a central-difference
  // normal computed from the point evaluator alone.
  nurbs::SurfaceDef s;
  s.uDim = 3; s.vDim = 3; s.uOrder = 3; s.vOrder = 3;
  s.cp = {{0,0,0},{1,0,1},{2,0,0},
          {0,1,1},{1,1,2},{2,1,1},
          {0,2,0},{1,2,1},{2,2,0}};
  auto g = nurbs::tessellateSurface(s, 8, 8);
  // central-difference point sampler over the same prepared surface
  auto P = [&](double u,double v){
    return nurbs::detail::evalSurface(
      nurbs::detail::prepareSurface(s).cp, nurbs::detail::prepareSurface(s).w,
      nurbs::detail::clampedKnots(3,3), nurbs::detail::clampedKnots(3,3),
      3,3,3,3,u,v).p;
  };
  const float h=1e-4f; // float => (P().x-P().x)/(2*h) stays float (ci preset -Werror=narrowing)
  // check an interior sample (a=4,b=4 in a 9x9 grid => u=v=0.5)
  auto an = g[4*9 + 4].n;
  SFVec3f du{ (P(0.5+h,0.5).x-P(0.5-h,0.5).x)/(2*h),
              (P(0.5+h,0.5).y-P(0.5-h,0.5).y)/(2*h),
              (P(0.5+h,0.5).z-P(0.5-h,0.5).z)/(2*h) };
  SFVec3f dv{ (P(0.5,0.5+h).x-P(0.5,0.5-h).x)/(2*h),
              (P(0.5,0.5+h).y-P(0.5,0.5-h).y)/(2*h),
              (P(0.5,0.5+h).z-P(0.5,0.5-h).z)/(2*h) };
  SFVec3f fd{ du.y*dv.z-du.z*dv.y, du.z*dv.x-du.x*dv.z, du.x*dv.y-du.y*dv.x };
  const auto l=std::sqrt(fd.x*fd.x+fd.y*fd.y+fd.z*fd.z);
  fd.x/=l; fd.y/=l; fd.z/=l;
  double dot = an.x*fd.x + an.y*fd.y + an.z*fd.z;
  CHECK(std::fabs(dot) > 0.999); // same direction (sign may differ)
}

TEST_CASE("nurbs_surface_clamped_knot_vector_retains_its_seam") {
  nurbs::SurfaceDef base;
  base.uDim = 3; base.vDim = 2; base.uOrder = 3; base.vOrder = 2;
  base.cp = {{1,0,0},{0,1,0},{1,0,0},   // v=0: col0 == col2
             {1,1,0},{0,1,1},{1,1,0}};  // v=1: col0 == col2
  base.uKnot = {0, 0, 0, 1, 1, 1};
  auto open   = base;  open.uClosed = false;
  auto closed = base;  closed.uClosed = true;
  auto go = nurbs::tessellateSurface(open, 5, 2);
  auto gc = nurbs::tessellateSurface(closed, 5, 2);
  REQUIRE(go.size() == 18);
  REQUIRE(gc.size() == go.size());
  for (size_t k = 0; k < go.size(); ++k)
    CHECK((feq(go[k].p.x,gc[k].p.x) && feq(go[k].p.y,gc[k].p.y) && feq(go[k].p.z,gc[k].p.z)));
}

TEST_CASE("nurbs_surface_closed_cylinder") {
  // Closed square profile in XZ, swept along +Y, uClosed => a closed tube. The
  // u-seam vertices must coincide and normals stay continuous across it.
  nurbs::SurfaceDef s;
  s.uDim = 5;
  s.vDim = 2;
  s.uOrder = 3;
  s.vOrder = 2;
  s.uClosed = true;
  // v=0 ring (y=0), then v=1 ring (y=4); u fastest
  s.cp = {{1, 0, 0}, {0, 0, 1}, {-1, 0, 0}, {0, 0, -1}, {1, 0, 0},
          {1, 4, 0}, {0, 4, 1}, {-1, 4, 0}, {0, 4, -1}, {1, 4, 0}};
  auto g = nurbs::tessellateSurface(s, 16, 1);
  REQUIRE(g.size() == (16+1)*(1+1));
  int gw = 16 + 1;
  // u-seam: first and last column of each v-row coincide (closed in u)
  for (int b=0;b<=1;++b){
    auto& a0 = g[b*gw + 0];
    auto& a1 = g[b*gw + 16];
    CHECK((feq(a0.p.x,a1.p.x,1e-5) && feq(a0.p.y,a1.p.y,1e-5) && feq(a0.p.z,a1.p.z,1e-5)));
    double ndot = a0.n.x*a1.n.x + a0.n.y*a1.n.y + a0.n.z*a1.n.z;
    CHECK(ndot > 0.99); // continuous normal across the seam
  }
}

TEST_CASE("nurbs_curve_uses_nonempty_spans_at_repeated_active_endpoints") {
  nurbs::CurveDef curve;
  curve.order = 2;
  curve.cp = {{9, 9, 9}, {1, 2, 3}, {4, 5, 6}, {9, 9, 9}};
  curve.knot = {0, 1, 1, 2, 2, 3};
  CHECK(nurbs::tessellateCurve(curve, 1) == MFVec3f{{1, 2, 3}, {4, 5, 6}});
}

TEST_CASE("nurbs_curve_tessellation_matches_point_sampling_across_repeated_knots") {
  nurbs::CurveDef curve;
  curve.order = 3;
  curve.cp = {{9, 9, 9}, {1, 2, 3}, {4, 5, 6}, {2, 5, 4},
              {2, 3, 6}, {4, 1, 2}, {5, 1, 3}, {9, 9, 9}};
  curve.w = {1, 1, .5, .75, .5, 2, 1, 1};
  curve.knot = {-1, 0, 0, 0, .25, .25, .75, 1, 1, 1, 2};

  for (const int segments : {4, 256}) {
    const auto samples = nurbs::tessellateCurve(curve, segments);
    REQUIRE(samples.size() == std::size_t(segments) + 1);
    for (int i = 0; i <= segments; ++i) {
      SFVec3f expected;
      REQUIRE(nurbs::evalCurveAt(curve, double(i) / segments, expected));
      CHECK(samples[i] == expected);
    }
  }
}

TEST_CASE("nurbs_curve_nonunit_weights_near_seam_ignore_closure") {
  nurbs::CurveDef c;
  c.order = 3;
  c.cp = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}, {0, 0, 0}};
  c.w = {1, 0.5, 1, 1, 1};
  auto open = nurbs::tessellateCurve(c, 8);
  c.closed = true;
  REQUIRE_FALSE(open.empty());
  CHECK(nurbs::tessellateCurve(c, 8) == open);
}

TEST_CASE("nurbs_curve_rejects_a_discontinuous_interior_knot") {
  nurbs::CurveDef c;
  c.order = 2;
  c.cp = {{0, 0, 0}, {1, 0, 0}, {4, 0, 0}, {5, 0, 0}};
  c.knot = {0, 0, 1, 1, 2, 2};
  CHECK(nurbs::tessellateCurve(c, 4).empty());
}

TEST_CASE("nurbs_periodic_v_axis_preserves_authored_knot_scale") {
  nurbs::SurfaceDef s;
  s.uDim = 2;
  s.vDim = 5;
  s.uOrder = 2;
  s.vOrder = 3;
  s.vClosed = true;
  s.cp = {{1, 0, 0},  {1, 0, 1},  {0, 1, 0},  {0, 1, 1}, {-1, 0, 0},
          {-1, 0, 1}, {0, -1, 0}, {0, -1, 1}, {1, 0, 0}, {1, 0, 1}};
  // Repeat the four intervals 1,2,3,4 around the ring.
  s.vKnot = {10, 11, 13, 16, 20, 21, 23, 26};
  auto prepared = nurbs::detail::prepareSurface(s);
  CHECK(prepared.vKnot == MFDouble{10, 11, 13, 16, 20, 21, 23, 26, 30});
  const auto grid = nurbs::tessellateSurface(s, 1, 8);
  REQUIRE(grid.size() == 18);
  for (int i = 0; i < 2; ++i) {
    CHECK(grid[i].p == grid[16 + i].p);
    CHECK(grid[i].n == grid[16 + i].n);
  }
}

TEST_CASE("nurbs_tessellation_hints_saturate_without_signed_overflow") {
  CHECK(nurbs::tessellationToSegments(std::numeric_limits<int>::min(), 2) ==
        1024);
  CHECK(nurbs::tessellationToSegments(std::numeric_limits<int>::max(), 2) ==
        1024);
  CHECK(nurbs::tessellationToSegments(-2, std::numeric_limits<int>::max()) ==
        1024);
  CHECK(nurbs::tessellationToSegments(-3, 2) == 6);
  CHECK(nurbs::tessellationToSegments(0, 2) == 4);
}

TEST_CASE("nurbs_positive_weights_preserve_euclidean_geometry_under_uniform_"
          "scaling") {
  nurbs::SurfaceDef surface;
  surface.uDim = surface.vDim = surface.uOrder = surface.vOrder = 2;
  surface.cp = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}};
  surface.weightMode = nurbs::NurbsWeightMode::Euclidean;
  surface.w.assign(4, 1e-100);
  const auto samples = nurbs::tessellateSurface(surface, 2, 2);
  REQUIRE(samples.size() == 9);
  CHECK(samples[4].p == SFVec3f{0.5f, 0.5f, 0});
  CHECK(samples[4].n == SFVec3f{0, 0, 1});
  nurbs::CurveDef curve;
  curve.cp = {{0, 0, 0}, {1, 0, 0}};
  curve.order = 2;
  curve.w.assign(2, 1e-100);
  curve.weightMode = nurbs::NurbsWeightMode::Euclidean;
  const auto points = nurbs::tessellateCurve(curve, 2);
  REQUIRE(points.size() == 3);
  CHECK(points[1] == SFVec3f{0.5f, 0, 0});
}

TEST_CASE("nurbs_surface_sampler_matches_single_samples_in_any_order") {
  using nurbs::detail::SurfaceSampler;
  // More columns than the sampler keeps, so that kept points are replaced.
  nurbs::SurfaceDef s;
  s.uDim = 1100;
  s.vDim = 7;
  s.uOrder = 4;
  s.vOrder = 3;
  for (int j = 0; j < s.vDim; ++j)
    for (int i = 0; i < s.uDim; ++i) {
      s.cp.push_back({float(i), float((i * 7 + j * 5) % 11), float(j * 100)});
      s.w.push_back(1 + (i + j) % 3);
    }
  for (const auto mode : {nurbs::NurbsWeightMode::Euclidean,
                          nurbs::NurbsWeightMode::Premultiplied}) {
    s.weightMode = mode;
    const auto prepared = nurbs::detail::prepareSurface(s);
    REQUIRE(nurbs::detail::validSurfaceDomain(prepared));
    for (const auto fixed : {SurfaceSampler::Fixed::U, SurfaceSampler::Fixed::V}) {
      SurfaceSampler sampler(prepared, fixed, 8);
      const auto matches = [&](double u, double v) {
        const auto expected = nurbs::detail::sampleSurface(prepared, u, v);
        const auto got = sampler(u, v);
        return std::abs(got.p.x - expected.p.x) < 1e-3f &&
               std::abs(got.p.y - expected.p.y) < 1e-5f &&
               std::abs(got.p.z - expected.p.z) < 1e-3f &&
               std::abs(got.n.x - expected.n.x) < 1e-5f &&
               std::abs(got.n.y - expected.n.y) < 1e-5f &&
               std::abs(got.n.z - expected.n.z) < 1e-5f && got.uv == expected.uv;
      };
      for (int i = 0; i <= 8; ++i)
        for (int j = 0; j <= 8; ++j) {
          CHECK(matches(i / 8.0, j / 8.0));
          // Off the grid, and back to a parameter from two samples before.
          CHECK(matches(i / 8.0 * 0.93, j / 8.0 * 0.97));
          CHECK(matches(j / 8.0, i / 8.0));
        }
    }
  }
}
