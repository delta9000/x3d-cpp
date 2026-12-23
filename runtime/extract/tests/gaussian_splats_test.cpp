// gaussian_splats_test.cpp — X3D 4.1 GaussianSplats in the render feed: each
// placement is a point RenderItem whose colours are the degree-0 colour with
// the opacity as alpha, carrying scales, rotations, opacities and the
// spherical-harmonic coefficients of every complete degree.
#include "RenderItem.hpp"
#include "SceneExtractor.hpp"
#include "SplatProjection.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "Splats.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {

std::unique_ptr<RuntimeSession> session(const std::string &body) {
  return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>"));
}

const RenderItem *splatItem(RuntimeSession &s) {
  for (RenderItemId id = 0; id < s.extractor().itemCount(); ++id) {
    const RenderItem &item = s.extractor().item(id);
    if (item.mesh->splats) return &item;
  }
  return nullptr;
}

// Two splats; the second has a non-normalised orientation and out-of-range
// scale and opacity. Degree 1 is complete, degree 2 is not (one coefficient).
const char *kSplats = R"(
<Transform translation='0 0 -5'>
  <GaussianSplats DEF='S' colorSpace='LIN_REC709_DISPLAY' castShadow='false'
    positions='0 0 0  1 2 3' scales='0.1 0.2 0.3  -1 0.5 0.5'
    orientations='0 0 0 1  0 0 2 0' opacities='0.5 1.5'
    sphericalHarmonicsDegree0Coef0='0 0 0  1.7724539 -1.7724539 0'
    sphericalHarmonicsDegree1Coef0='0.1 0.1 0.1  0.2 0.2 0.2'
    sphericalHarmonicsDegree1Coef1='0.3 0.3 0.3  0.4 0.4 0.4'
    sphericalHarmonicsDegree1Coef2='0.5 0.5 0.5  0.6 0.6 0.6'
    sphericalHarmonicsDegree2Coef0='1 1 1  1 1 1'/>
</Transform>)";

} // namespace

TEST_CASE("GaussianSplats: a placement is a point item carrying the splats") {
  auto s = session(kSplats);
  const RenderDelta d = s->fullSnapshot();
  REQUIRE(d.added.size() == 1);
  const RenderItem *item = splatItem(*s);
  REQUIRE(item != nullptr);
  CHECK(item->geometry.node == s->scene().resolve("S").get());
  CHECK(item->worldTransform.m[14] == doctest::Approx(-5.0f));
  CHECK_FALSE(item->castShadow);

  const MeshData &m = *item->mesh;
  CHECK(m.topology == Topology::Points);
  REQUIRE(m.positions.size() == 2);
  CHECK(m.positions[1].z == doctest::Approx(3.0f));
  CHECK(m.indices == std::vector<std::uint32_t>{0, 1});
  REQUIRE(m.hasColors);
  // Degree-0 colour: 0.5 + 0.2820948 * coefficient, clamped to [0, 1].
  CHECK(m.colors[0].r == doctest::Approx(0.5f));
  CHECK(m.colors[0].a == doctest::Approx(0.5f));
  CHECK(m.colors[1].r == doctest::Approx(1.0f));
  CHECK(m.colors[1].g == doctest::Approx(0.0f));
  CHECK(m.colors[1].a == doctest::Approx(1.0f)); // opacity clamped

  const SplatData &sp = *m.splats;
  CHECK(sp.count() == 2);
  CHECK(sp.shDegree == 1);
  CHECK(sp.coefficientsPerSplat() == 4);
  CHECK(sp.sh.size() == 8);
  CHECK(sp.sh[4 + 3].x == doctest::Approx(0.6f)); // splat 1, degree 1 coefficient 2
  CHECK(sp.linearColor);
  CHECK(sp.scales[1].x == doctest::Approx(0.0f)); // negative scale clamped
  CHECK(sp.rotations[1].z == doctest::Approx(1.0f)); // normalised
  CHECK(sp.opacities[1] == doctest::Approx(1.0f));
}

TEST_CASE("GaussianSplats: colour and covariance helpers") {
  auto s = session(kSplats);
  s->fullSnapshot();
  const SplatData &sp = *splatItem(*s)->mesh->splats;
  // Degree 1 along +z adds 0.4886 * coefficient 1 (m = 0).
  const SFVec3f c = splatColor(sp, 0, {0, 0, 1});
  CHECK(c.x == doctest::Approx(0.5f + 0.4886025f * 0.3f));
  CHECK(splatColor(sp, 0, {0, 0, 1}, 0).x == doctest::Approx(0.5f));
  // Identity rotation: the covariance is diag(scale^2).
  const auto cov = splatCovariance(sp, 0);
  CHECK(cov[0] == doctest::Approx(0.01f));
  CHECK(cov[3] == doctest::Approx(0.04f));
  CHECK(cov[5] == doctest::Approx(0.09f));
  CHECK(cov[1] == doctest::Approx(0.0f));
  // 180 degrees about z keeps the axes, so the covariance stays diagonal.
  const auto cov1 = splatCovariance(sp, 1);
  CHECK(cov1[3] == doctest::Approx(0.25f));
  CHECK(cov1[1] == doctest::Approx(0.0f));
}

TEST_CASE("GaussianSplats: field changes rebuild the splats; empty splats draw nothing") {
  auto s = session(kSplats + std::string("<GaussianSplats DEF='Empty' positions='0 0 0'/>"));
  CHECK(s->fullSnapshot().added.size() == 1); // Empty has no scales etc.
  auto node = s->scene().resolve("S");
  s->context().postEvent(node.get(), "opacities", std::any(x3d::core::MFFloat{0.25f}));
  s->tick(0.1);
  s->delta();
  const RenderItem *item = splatItem(*s);
  REQUIRE(item != nullptr);
  CHECK(item->mesh->splats->count() == 1); // the shortest list sets the count
  CHECK(item->mesh->colors[0].a == doctest::Approx(0.25f));
}

TEST_CASE("GaussianSplats: visible FALSE hides them; USE places them twice") {
  auto s = session(R"(
<GaussianSplats DEF='S' positions='0 0 0' scales='1 1 1' orientations='0 0 0 1'
  opacities='1' sphericalHarmonicsDegree0Coef0='0 0 0'/>
<Transform translation='3 0 0'><GaussianSplats USE='S'/></Transform>
<GaussianSplats visible='false' positions='0 0 0' scales='1 1 1' orientations='0 0 0 1'
  opacities='1' sphericalHarmonicsDegree0Coef0='0 0 0'/>)");
  const RenderDelta d = s->fullSnapshot();
  REQUIRE(d.added.size() == 2);
  CHECK(s->extractor().item(d.added[0]).mesh == s->extractor().item(d.added[1]).mesh);
}

TEST_CASE("GaussianSplats: projectSplats sorts back to front and projects the covariance") {
  auto s = session(R"(
<GaussianSplats DEF='S' positions='0 0 0  0 0 2  0 0 20' scales='1 0.5 0.5  0.1 0.1 0.1  1 1 1'
  orientations='0 0 0 1  0 0 0 1  0 0 0 1' opacities='1 0.5 1'
  sphericalHarmonicsDegree0Coef0='0 0 0  0 0 0  0 0 0'/>)");
  s->fullSnapshot();
  std::vector<const RenderItem *> items{splatItem(*s)};
  // Eye at z = 10 looking down -Z; a 90-degree square frustum over 100 px.
  Mat4 view = Mat4::translation({0, 0, -10});
  Mat4 proj = Mat4::identity();
  const float n = 0.1f, f = 100.0f;
  proj.m[10] = -(f + n) / (f - n);
  proj.m[11] = -1;
  proj.m[14] = -2 * f * n / (f - n);
  proj.m[15] = 0;
  const auto out = projectSplats(items, view, proj, 100, 100);
  REQUIRE(out.size() == 2); // the splat at z = 20 is behind the eye
  CHECK(out[0].color.a == doctest::Approx(1.0f)); // z = 0 is farther, drawn first
  CHECK(out[1].color.a == doctest::Approx(0.5f));
  CHECK(out[0].x == doctest::Approx(50.0f));
  CHECK(out[0].y == doctest::Approx(50.0f));
  CHECK(out[0].depth < 1.0f);
  // Splat 0: sigma 1 x 0.5 at distance 10 with focal length 50 px gives a
  // 5 x 2.5 px Gaussian (+0.3 px^2 low-pass): conic A = 1/25.3, C = 1/6.55.
  CHECK(out[0].conicA == doctest::Approx(1.0f / 25.3f));
  CHECK(out[0].conicC == doctest::Approx(1.0f / 6.55f));
  CHECK(out[0].conicB == doctest::Approx(0.0f));
  CHECK(out[0].radius == doctest::Approx(std::ceil(3.0f * std::sqrt(25.3f))));
  CHECK(out[0].color.r == doctest::Approx(0.5f));
}

TEST_CASE("GaussianSplats: equal-distance order includes culled splats across placements") {
  struct SortEntry {
    float distance;
    float opacity;
    bool behind;
  };
  std::vector<SortEntry> expected;
  std::array<RenderItem, 2> placements;
  for (std::size_t k = 0; k < placements.size(); ++k) {
    auto mesh = std::make_shared<MeshData>();
    mesh->topology = Topology::Points;
    auto &splats = mesh->splats.emplace();
    placements[k].mesh = mesh;
    placements[k].worldTransform = Mat4::translation({static_cast<float>(k), 0, 0});
    for (int i = 0; i < 32; ++i) {
      const float z = 4.0f + static_cast<float>(i % 4);
      const bool behind = i % 7 == 0;
      const float opacity = i % 5 == 0 ? 0.0f : static_cast<float>(k * 32 + i + 1) / 64.0f;
      mesh->positions.push_back({1.0f - static_cast<float>(k), 0, behind ? z : -z});
      splats.scales.push_back({0.1f, 0.2f, 0.3f});
      splats.rotations.push_back({0, 0, 0, 1});
      splats.opacities.push_back(opacity);
      splats.sh.push_back({0, 0, 0});
      expected.push_back({1.0f + z * z, opacity, behind});
    }
  }
  // Use the original comparison on the entire input sequence, including splats
  // that won't appear in the result. Equal distances have no portable tie-break.
  std::sort(expected.begin(), expected.end(),
            [](const SortEntry &a, const SortEntry &b) { return a.distance > b.distance; });
  std::erase_if(expected, [](const SortEntry &e) { return e.behind || e.opacity == 0.0f; });

  Mat4 proj = Mat4::identity();
  proj.m[10] = -1.002002f;
  proj.m[11] = -1;
  proj.m[14] = -0.2002002f;
  proj.m[15] = 0;
  const auto out = projectSplats({&placements[0], &placements[1]}, Mat4::identity(), proj, 100, 100);
  REQUIRE(out.size() == expected.size());
  for (std::size_t i = 0; i < out.size(); ++i)
    CHECK(out[i].color.a == expected[i].opacity);
}

TEST_CASE("GaussianSplats: splats without a finite projection are left out") {
  auto mesh = std::make_shared<MeshData>();
  auto &splats = mesh->splats.emplace();
  const float nan = std::numeric_limits<float>::quiet_NaN();
  // The placement's scale overflows the odd centres to infinity minus infinity.
  for (int i = 0; i < 40; ++i) {
    mesh->positions.push_back(i % 2 ? SFVec3f{3e38f, 3e38f, 0} : SFVec3f{0, 0, -1.0f - static_cast<float>(i)});
    splats.scales.push_back({0.1f, 0.1f, 0.1f});
    splats.rotations.push_back({0, 0, 0, 1});
    splats.opacities.push_back(i == 38 ? nan : 1.0f);
    splats.sh.push_back({i == 36 ? nan : 0.0f, 0, 0});
  }
  RenderItem item;
  item.mesh = mesh;
  item.worldTransform.m[0] = 2;
  item.worldTransform.m[4] = -2;
  Mat4 proj = Mat4::identity();
  proj.m[10] = -1.002002f;
  proj.m[11] = -1;
  proj.m[14] = -0.2002002f;
  proj.m[15] = 0;
  const auto out = projectSplats({&item}, Mat4::identity(), proj, 100, 100);
  REQUIRE(out.size() == 19);
  for (std::size_t i = 0; i < out.size(); ++i) {
    const auto &s = out[i];
    CHECK(std::isfinite(s.x + s.y + s.radius + s.conicA + s.conicB + s.conicC + s.color.r));
    if (i > 0) CHECK(out[i - 1].depth > s.depth);
  }
}

TEST_CASE("GaussianSplats: picking hits a splat's one-sigma ellipsoid unless pointerEvents is FALSE") {
  // pointerEvents defaults to FALSE (§43.4.1), so the scene turns it on.
  auto s = session(R"(
<Transform translation='0 0 -2'>
  <GaussianSplats DEF='S' pointerEvents='true' positions='0 0 0  3 0 0' scales='0.5 0.5 0.25  0.5 0.5 0.5'
    orientations='0 0 0 1  0 0 0 1' opacities='1 1'
    sphericalHarmonicsDegree0Coef0='0 0 0  0 0 0'/>
</Transform>)");
  s->fullSnapshot();
  auto &ctx = s->context();
  auto node = s->scene().resolve("S");
  // Bounds: 3 sigma around each splat (x from -1.5 to 4.5).
  const Aabb b = ctx.localBounds(node.get());
  CHECK(b.min.x == doctest::Approx(-1.5f));
  CHECK(b.max.x == doctest::Approx(4.5f));
  CHECK(b.min.z == doctest::Approx(-1.5f)); // the second splat is 0.5 deep

  auto hit = ctx.pick(Ray{{0, 0, 10}, {0, 0, -1}});
  REQUIRE(hit.hit);
  CHECK(hit.node == node.get());
  CHECK(hit.point.z == doctest::Approx(-1.75f)); // front of the 0.25-deep ellipsoid
  CHECK(hit.normal.z == doctest::Approx(1.0f));
  CHECK_FALSE(ctx.pick(Ray{{1.5f, 0, 10}, {0, 0, -1}}).hit); // between the splats

  ctx.postEvent(node.get(), "pointerEvents", std::any(false));
  s->tick(0.1);
  CHECK_FALSE(ctx.pick(Ray{{0, 0, 10}, {0, 0, -1}}).hit);
}
