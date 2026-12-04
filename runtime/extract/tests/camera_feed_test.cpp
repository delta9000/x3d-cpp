// camera_feed_test.cpp — the camera data a renderer needs from the feed:
// truthful cameraChanged flags, clip planes from the bound Viewpoint or
// NavigationInfo (§23.3.1, §23.4.4), the viewpoint list, and the shared
// projection and framing helpers (CameraFit.hpp).
#include "CameraFit.hpp"
#include "RuntimeSession.hpp"

#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include <any>
#include <cmath>
#include <memory>
#include <string>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using x3d::nodes::X3DNode;

namespace {
std::unique_ptr<RuntimeSession> load(const std::string &body) {
  return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>",
      x3d::codec::Encoding::XML));
}
X3DNode *def(RuntimeSession &s, const char *name) { return s.scene().defs.at(name).get(); }
bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
// Normalized device coordinates of world point `p` under clip matrix `m`.
SFVec3f ndc(const Mat4 &m, const SFVec3f &p) {
  const float w = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
  const SFVec3f c = m.transformPoint(p);
  return {c.x / w, c.y / w, c.z / w};
}
} // namespace

TEST_CASE("camera feed: delta flags camera, background and fog only when they change") {
  auto s = load("<Viewpoint DEF='V' position='0 0 10'/><Background DEF='B'/><Fog DEF='F'/>"
                "<Transform DEF='T'><Shape><Box/></Shape></Transform>");
  auto &ctx = s->context();
  auto &ex = s->extractor();
  const auto full = ex.fullSnapshot();
  CHECK(full.cameraChanged);
  CHECK(full.backgroundChanged);
  CHECK(full.fogChanged);

  // Only a Transform moves: no flag.
  REQUIRE(ctx.writeField(def(*s, "T"), "translation", std::any(SFVec3f{1, 0, 0})) ==
          FieldWriteResult::Ok);
  s->tick(0.1);
  auto d = ex.delta();
  CHECK_FALSE(d.cameraChanged);
  CHECK_FALSE(d.backgroundChanged);
  CHECK_FALSE(d.fogChanged);

  // A Background colour write sets backgroundChanged only.
  REQUIRE(ctx.writeField(def(*s, "B"), "skyColor", std::any(MFColor{SFColor{0, 0, 1}})) ==
          FieldWriteResult::Ok);
  s->tick(0.2);
  d = ex.delta();
  CHECK(d.backgroundChanged);
  CHECK_FALSE(d.cameraChanged);
  CHECK_FALSE(d.fogChanged);

  // Moving the bound Viewpoint sets cameraChanged.
  REQUIRE(ctx.writeField(def(*s, "V"), "position", std::any(SFVec3f{0, 0, 20})) ==
          FieldWriteResult::Ok);
  s->tick(0.3);
  d = ex.delta();
  CHECK(d.cameraChanged);
  CHECK_FALSE(d.backgroundChanged);
  s->tick(0.4);
  CHECK_FALSE(ex.delta().cameraChanged);

  // camera() flags against the previous camera() call.
  CHECK(ex.camera().cameraChanged);
  CHECK_FALSE(ex.camera().cameraChanged);
}

TEST_CASE("camera feed: binding another Viewpoint sets cameraChanged") {
  auto s = load("<Viewpoint DEF='A' position='0 0 10'/><Viewpoint DEF='B' position='5 0 10'/>");
  auto &ex = s->extractor();
  ex.fullSnapshot();
  REQUIRE(s->context().writeField(def(*s, "B"), "set_bind", std::any(SFBool(true))) ==
          FieldWriteResult::Ok);
  s->tick(0.1);
  CHECK(ex.delta().cameraChanged);
}

TEST_CASE("camera feed: clip planes from the Viewpoint, else the NavigationInfo") {
  SUBCASE("nearDistance and farDistance win") {
    auto s = load("<NavigationInfo avatarSize='2 1.6 0.75' visibilityLimit='500'/>"
                  "<Viewpoint nearDistance='0.5' farDistance='50'/>");
    const auto cam = s->extractor().camera();
    CHECK(near(cam.nearPlane, 0.5f));
    CHECK(near(cam.farPlane, 50.0f));
    CHECK(cam.farLimited);
  }
  SUBCASE("avatarSize[0] / 2 and visibilityLimit") {
    auto s = load("<NavigationInfo avatarSize='2 1.6 0.75' visibilityLimit='500'/><Viewpoint/>");
    const auto cam = s->extractor().camera();
    CHECK(near(cam.nearPlane, 1.0f));
    CHECK(near(cam.farPlane, 500.0f));
    CHECK(cam.farLimited);
  }
  SUBCASE("visibilityLimit 0 sets no far limit") {
    auto s = load("<NavigationInfo/><Viewpoint/>");
    const auto cam = s->extractor().camera();
    CHECK(near(cam.nearPlane, 0.125f)); // default avatarSize 0.25
    CHECK_FALSE(cam.farLimited);
  }
}

TEST_CASE("camera feed: viewpoints() lists every viewpoint of the layer with its pose") {
  auto s = load("<Viewpoint DEF='Front' description='Front' position='0 0 10'/>"
                "<Transform translation='100 0 0'>"
                "  <OrthoViewpoint DEF='Side' description='Side' position='0 0 5'"
                "                  fieldOfView='-2 -2 2 2' nearDistance='0.5'/>"
                "</Transform>");
  auto &ctx = s->context();
  const auto list = ctx.viewpoints();
  REQUIRE(list.size() == 2);
  CHECK(list[0].description == "Front");
  CHECK(list[0].bound);
  CHECK(list[0].id == ctx.idOf(def(*s, "Front")));
  CHECK(near(list[0].worldPose.m[14], 10.0f));
  CHECK_FALSE(list[0].camera.ortho);
  CHECK(list[1].description == "Side");
  CHECK_FALSE(list[1].bound);
  CHECK(near(list[1].worldPose.m[12], 100.0f));
  CHECK(near(list[1].worldPose.m[14], 5.0f));
  CHECK(list[1].camera.ortho);
  CHECK(list[1].camera.orthoFieldOfView.size() == 4);
  CHECK(near(list[1].camera.nearPlane, 0.5f));
}

TEST_CASE("camera feed: fitCamera frames an off-origin scene inside the frustum") {
  Aabb box;
  box.expand(SFVec3f{99, -1, -1});
  box.expand(SFVec3f{101, 1, 1});
  const float fov = 0.7854f;
  const auto cam = fitCamera(box, fov, SFVec3f{0.45f, 0.35f, 1.0f}, 1.25f);
  const Mat4 clip = projection(cam, 16.0f / 9.0f) * cam.viewMatrix;
  for (float x : {99.0f, 101.0f})
    for (float y : {-1.0f, 1.0f})
      for (float z : {-1.0f, 1.0f}) {
        const SFVec3f c = ndc(clip, SFVec3f{x, y, z});
        CHECK(std::fabs(c.x) <= 1.0f);
        CHECK(std::fabs(c.y) <= 1.0f);
        CHECK(c.z >= -1.0f);
        CHECK(c.z <= 1.0f);
      }
}

TEST_CASE("camera feed: verticalFov widens the min-dimension angle for a tall viewport") {
  CameraDesc cam;
  cam.fieldOfView = 0.8f;
  CHECK(near(verticalFov(cam, 2.0f), 0.8f));
  CHECK(near(verticalFov(cam, 0.5f), 2.0f * std::atan(std::tan(0.4f) / 0.5f)));
}
