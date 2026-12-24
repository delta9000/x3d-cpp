#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
// navigation_gestures_test.cpp — the host gesture seam of NavigationSystem
// (zoom, pan, analog move, viewAll, resetView), EXPLORE navigation
// (ISO/IEC 19775-1:2023 §23.4.4: Ctrl drag zooms, Alt drag pans, Shift click
// sets the point of rotation and overrides pointing-device sensors) and the
// Viewpoint.viewAll field (§23.4.6).

#include "NavigationSystem.hpp"
#include "ViewDependentSystem.hpp"
#include "PointingSensorSystem.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/TouchSensor.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <any>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d;
using namespace x3d::runtime;
using x3d::test::addChild;
using x3d::test::setF;

namespace {
bool feq(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }
float dist(const SFVec3f &a, const SFVec3f &b) {
  return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}
SFVec3f camPos(X3DExecutionContext &ctx) { return ctx.cameraWorldPosition(); }
SFVec3f camFwd(X3DExecutionContext &ctx) {
  return ctx.viewMatrix().inverse().transformDirection(SFVec3f{0, 0, -1});
}

// A 2x2x2 Box at `boxAt` (under a Transform, with a TouchSensor), a
// Viewpoint at `vpPos` and a NavigationInfo of `types`.
struct World {
  std::shared_ptr<X3DNode> vp, nav, xf, shape, box, touch;
  std::shared_ptr<NavigationSystem> navSys = std::make_shared<NavigationSystem>();
  X3DExecutionContext ctx;
};

std::shared_ptr<World> makeWorld(std::vector<std::string> types, SFVec3f vpPos = {0, 0, 10},
                                 SFVec3f boxAt = {0, 0, 0}, const char *vpType = "Viewpoint",
                                 bool sensors = false) {
  auto w = std::make_shared<World>();
  w->box = createX3DNode("Box");
  setF(w->box, "size", std::any(SFVec3f{2, 2, 2}));
  w->shape = createX3DNode("Shape");
  setF(w->shape, "geometry", std::any(std::shared_ptr<X3DNode>(w->box)));
  w->xf = createX3DNode("Transform");
  setF(w->xf, "translation", std::any(boxAt));
  addChild(w->xf, w->shape);
  w->touch = createX3DNode("TouchSensor");
  addChild(w->xf, w->touch);
  w->vp = createX3DNode(vpType);
  setF(w->vp, "position", std::any(vpPos));
  w->nav = createX3DNode("NavigationInfo");
  dynamic_cast<NavigationInfo &>(*w->nav).setType(std::move(types));
  Scene scene;
  scene.addRootNode(w->xf);
  scene.addRootNode(w->vp);
  scene.addRootNode(w->nav);
  w->ctx.buildSceneGraph(scene);
  if (sensors) w->ctx.addSystem(std::make_shared<PointingSensorSystem>());
  w->ctx.addSystem(w->navSys);
  return w;
}

void pointAt(X3DExecutionContext &ctx, const Ray &ray, bool down, float sx = 0.5f, float sy = 0.5f) {
  ctx.setPointerPresent(true);
  ctx.setPointer(ray);
  ctx.setPointerScreen(sx, sy);
  ctx.setPointerButton(down);
}
} // namespace

TEST_CASE("navigation gestures: EXAMINE zoom dollies toward the pivot without passing it") {
  auto w = makeWorld({"EXAMINE"});
  w->ctx.tick(0.0);
  w->navSys->zoom(std::log(2.0f)); // halve the distance
  w->ctx.tick(0.016);
  CHECK(feq(camPos(w->ctx).z, 5.0f, 1e-3f));
  w->navSys->zoom(50.0f); // huge zoom still stops short of the pivot
  w->ctx.tick(0.032);
  CHECK(camPos(w->ctx).z > 0.0f);
  const float near = camPos(w->ctx).z;
  w->navSys->zoom(-1.0f); // backing out scales the distance by e
  w->ctx.tick(0.048);
  CHECK(feq(camPos(w->ctx).z, near * std::exp(1.0f), 1e-6f));
  CHECK(w->navSys->activeMode() == NavigationMode::Examine);
}

TEST_CASE("navigation gestures: EXAMINE pan moves eye and pivot together") {
  auto w = makeWorld({"EXAMINE"});
  w->ctx.tick(0.0);
  // Span at distance 10 with the default fov pi/4: 2 * 10 * tan(pi/8).
  const float span = 2.0f * 10.0f * std::tan(3.14159265f / 8.0f);
  w->navSys->pan(0.25f, 0.0f); // grab the world and drag it right
  w->ctx.tick(0.016);
  CHECK(feq(camPos(w->ctx).x, -0.25f * span, 1e-3f));
  CHECK(feq(camFwd(w->ctx).z, -1.0f, 1e-4f)); // pan does not turn the view
  // An orbit now pivots about the panned centre: distance to it stays 10.
  const SFVec3f pivot{-0.25f * span, 0, 0};
  pointAt(w->ctx, Ray{{0, 0, 10}, {0, 0, -1}}, true, 0.0f, 0.0f);
  w->ctx.tick(0.032);
  pointAt(w->ctx, Ray{{0, 0, 10}, {0, 0, -1}}, true, 0.2f, 0.0f);
  w->ctx.tick(0.048);
  CHECK(feq(dist(camPos(w->ctx), pivot), 10.0f, 1e-2f));
}

TEST_CASE("navigation gestures: FLY zoom, pan and analog move travel at speed") {
  auto w = makeWorld({"FLY"});
  dynamic_cast<NavigationInfo &>(*w->nav).setSpeed(2.0f);
  w->ctx.tick(0.0);
  w->navSys->zoom(0.1f); // 0.1 * kZoomTravel (10) seconds at speed 2 = 2 units forward
  w->ctx.tick(0.0);
  CHECK(feq(camPos(w->ctx).z, 8.0f, 1e-3f));
  w->navSys->pan(-0.5f, 0.0f); // drag the world left: strafe right 0.5 * 2 s * 2
  w->ctx.tick(0.0);
  CHECK(feq(camPos(w->ctx).x, 2.0f, 1e-3f));
  w->navSys->pan(0.0f, -0.25f); // drag the world down: FLY rises
  w->ctx.tick(0.0);
  CHECK(feq(camPos(w->ctx).y, 1.0f, 1e-3f));
  w->navSys->setMove(0.5f, 0.0f, 0.0f); // half deflection for one second
  w->ctx.tick(1.0);
  CHECK(feq(camPos(w->ctx).z, 7.0f, 1e-3f));
  w->navSys->setMove(0, 0, 0);
  w->ctx.tick(2.0);
  CHECK(feq(camPos(w->ctx).z, 7.0f, 1e-3f));
}

TEST_CASE("navigation gestures: WALK pan moves on the ground plane and never rises") {
  auto w = makeWorld({"WALK"}, {0, 1.6f, 10}, {50, 0, 0}); // box out of the way
  w->ctx.tick(0.0);
  const float y0 = camPos(w->ctx).y;
  w->navSys->pan(0.0f, -0.25f); // drag the ground down: walk forward 0.25 * 2 s
  w->navSys->setMove(0.0f, 0.0f, 1.0f); // vertical move is ignored in WALK
  w->ctx.tick(0.0);
  CHECK(feq(camPos(w->ctx).z, 9.5f, 1e-3f));
  CHECK(feq(camPos(w->ctx).y, y0, 1e-3f));
}

TEST_CASE("navigation gestures: viewAll frames the scene and sets centerOfRotation") {
  auto w = makeWorld({"EXAMINE"}, {0, 0, 10}, {5, 0, 0});
  w->ctx.tick(0.0);
  w->navSys->viewAll();
  w->ctx.tick(0.016);
  auto *vp = dynamic_cast<Viewpoint *>(w->vp.get());
  const SFVec3f c = vp->getCenterOfRotation();
  CHECK((feq(c.x, 5.0f) && feq(c.y, 0.0f) && feq(c.z, 0.0f)));
  // Bounding sphere radius sqrt(3) fits the fov pi/4: distance r / sin(pi/8).
  const float d = std::sqrt(3.0f) / std::sin(3.14159265f / 8.0f);
  CHECK(feq(dist(camPos(w->ctx), c), d, 1e-2f));
  const SFVec3f f = camFwd(w->ctx);
  CHECK(feq(f.z, -1.0f, 1e-3f)); // the heading is kept
  CHECK(feq(vp->getPosition().z, 10.0f)); // authored pose untouched
  // resetView returns to the authored pose.
  w->navSys->resetView();
  w->ctx.tick(0.032);
  CHECK((feq(camPos(w->ctx).x, 0.0f) && feq(camPos(w->ctx).z, 10.0f)));
}

TEST_CASE("navigation gestures: Viewpoint.viewAll TRUE frames on bind and on a FALSE->TRUE change") {
  auto w = makeWorld({"EXAMINE"}, {0, 0, 10}, {0, 3, 0});
  setF(w->vp, "viewAll", std::any(SFBool{true}));
  w->ctx.tick(0.0);
  auto *vp = dynamic_cast<Viewpoint *>(w->vp.get());
  CHECK(feq(vp->getCenterOfRotation().y, 3.0f));
  CHECK(feq(camPos(w->ctx).y, 3.0f, 1e-2f));
  // Move away, then toggle viewAll FALSE (no change) and TRUE (frames again).
  w->navSys->zoom(-1.0f);
  w->ctx.tick(0.016);
  const SFVec3f away = camPos(w->ctx);
  setF(w->vp, "viewAll", std::any(SFBool{false}));
  w->ctx.tick(0.032);
  CHECK(dist(camPos(w->ctx), away) < 1e-4f);
  setF(w->vp, "viewAll", std::any(SFBool{true}));
  w->ctx.tick(0.048);
  const float d = std::sqrt(3.0f) / std::sin(3.14159265f / 8.0f);
  CHECK(feq(dist(camPos(w->ctx), SFVec3f{0, 3, 0}), d, 1e-2f));
}

TEST_CASE("navigation gestures: OrthoViewpoint viewAll widens fieldOfView") {
  auto w = makeWorld({"EXAMINE"}, {0, 0, 10}, {0, 0, 0}, "OrthoViewpoint");
  w->ctx.tick(0.0);
  w->navSys->viewAll();
  w->ctx.tick(0.016);
  const auto fov = std::any_cast<MFFloat>(findField(*w->vp, "fieldOfView")->get(*w->vp));
  REQUIRE(fov.size() == 4);
  CHECK(feq(fov[2], std::sqrt(3.0f), 1e-3f));
  CHECK(feq(fov[0], -std::sqrt(3.0f), 1e-3f));
}

TEST_CASE("navigation gestures: EXPLORE Ctrl drag zooms and Alt drag pans") {
  auto w = makeWorld({"EXPLORE"}, {0, 0, 10}, {50, 0, 0});
  w->ctx.tick(0.0);
  CHECK(w->navSys->activeMode() == NavigationMode::Explore);
  w->ctx.setPointerModifiers(kModifierCtrl);
  pointAt(w->ctx, Ray{{0, 0, 10}, {0, 0, -1}}, true, 0.5f, 0.5f);
  w->ctx.tick(0.016);
  pointAt(w->ctx, Ray{{0, 0, 10}, {0, 0, -1}}, true, 0.5f, 0.5f + std::log(2.0f) / 3.0f);
  w->ctx.tick(0.032);
  CHECK(feq(camPos(w->ctx).z, 5.0f, 1e-3f)); // dragging up by ln2/3 halves the distance
  CHECK(feq(camPos(w->ctx).x, 0.0f));
  pointAt(w->ctx, Ray{{0, 0, 5}, {0, 0, -1}}, false, 0.5f, 0.5f + std::log(2.0f) / 3.0f);
  w->ctx.tick(0.048);
  w->ctx.setPointerModifiers(kModifierAlt);
  pointAt(w->ctx, Ray{{0, 0, 5}, {0, 0, -1}}, true, 0.5f, 0.5f);
  w->ctx.tick(0.064);
  pointAt(w->ctx, Ray{{0, 0, 5}, {0, 0, -1}}, true, 0.6f, 0.5f);
  w->ctx.tick(0.080);
  CHECK(camPos(w->ctx).x < -0.1f); // the world moved right with the pointer
  CHECK(feq(camFwd(w->ctx).z, -1.0f, 1e-4f));
}

TEST_CASE("navigation gestures: EXPLORE Shift click sets the point of rotation over a TouchSensor") {
  auto w = makeWorld({"EXPLORE"}, {0, 0, 10}, {0, 0, 0}, "Viewpoint", /*sensors=*/true);
  auto *touch = dynamic_cast<TouchSensor *>(w->touch.get());
  w->ctx.tick(0.0);
  // Without Shift the TouchSensor takes the press.
  pointAt(w->ctx, Ray{{0.5f, 0.5f, 10}, {0, 0, -1}}, true);
  w->ctx.tick(0.016);
  CHECK(touch->getIsActive());
  pointAt(w->ctx, Ray{{0.5f, 0.5f, 10}, {0, 0, -1}}, false);
  w->ctx.tick(0.032);
  CHECK_FALSE(touch->getIsActive());
  // With Shift the press goes to navigation: the hit point (0.5, 0.5, 1)
  // becomes centerOfRotation and the eye closes 20% of the distance.
  w->ctx.setPointerModifiers(kModifierShift);
  pointAt(w->ctx, Ray{{0.5f, 0.5f, 10}, {0, 0, -1}}, true);
  w->ctx.tick(0.048);
  CHECK_FALSE(touch->getIsActive());
  CHECK_FALSE(touch->getIsOver());
  auto *vp = dynamic_cast<Viewpoint *>(w->vp.get());
  const SFVec3f c = vp->getCenterOfRotation();
  CHECK((feq(c.x, 0.5f) && feq(c.y, 0.5f) && feq(c.z, 1.0f)));
  const SFVec3f p = camPos(w->ctx);
  CHECK(feq(dist(p, c), 0.8f * dist(SFVec3f{0, 0, 10}, c), 1e-3f));
  const SFVec3f f = camFwd(w->ctx);
  const float l = dist(p, c);
  CHECK(feq(f.x, (c.x - p.x) / l, 1e-3f));
  CHECK(feq(f.z, (c.z - p.z) / l, 1e-3f));

  // LOOKAT is absent. A separate author edit to centerOfRotation cannot move
  // the point the browser picked, which remains the centre of the next orbit.
  w->ctx.postEvent(vp, "centerOfRotation", SFVec3f{4, 0, 0});
  w->ctx.tick(0.064);
  w->ctx.setPointerScreen(0.25f, 0);
  w->ctx.tick(0.080);
  const auto orbited = camPos(w->ctx);
  CHECK(feq(dist(orbited, c), l, 1e-3f));
  CHECK(dist(orbited, p) > 1e-3f);
}

TEST_CASE("navigation gestures: Shift-click uses the selected mode for TouchSensor arbitration") {
  using Mode = NavigationSystem::Mode;
  for (const bool explore : {false, true}) {
    CAPTURE(explore);
    auto w = makeWorld({explore ? "EXAMINE" : "EXPLORE"}, {0, 0, 10}, {0, 0, 0},
                       "Viewpoint", /*sensors=*/true);
    auto *touch = dynamic_cast<TouchSensor *>(w->touch.get());
    auto *vp = dynamic_cast<Viewpoint *>(w->vp.get());
    REQUIRE(touch);
    REQUIRE(vp);
    w->ctx.tick(0.0);
    w->navSys->setForcedMode(explore ? Mode::Explore : Mode::Examine);
    w->ctx.setPointerModifiers(kModifierShift);
    pointAt(w->ctx, Ray{{0.5f, 0.5f, 10}, {0, 0, -1}}, true);
    w->ctx.tick(0.016);
    CHECK(touch->getIsActive() == !explore);
    CHECK(touch->getIsOver() == !explore);
    CHECK(vp->getCenterOfRotation().z == doctest::Approx(explore ? 1 : 0));
  }
}

TEST_CASE("navigation gestures: EXAMINE arrow keys zoom and orbit") {
  auto w = makeWorld({"EXAMINE"});
  w->ctx.tick(0.0);
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  w->ctx.tick(std::log(2.0)); // one e-fold per second at full deflection
  CHECK(feq(camPos(w->ctx).z, 5.0f, 1e-2f));
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, false);
  w->ctx.keys().setKey(NavigationSystem::kKeyRight, true);
  w->ctx.tick(std::log(2.0) + 0.5);
  CHECK(feq(dist(camPos(w->ctx), SFVec3f{0, 0, 0}), 5.0f, 1e-2f));
  CHECK(camPos(w->ctx).x > 1.0f); // orbited toward +x
}

TEST_CASE("navigation gestures: an EXAMINE zoom-out past float range keeps the eye") {
  auto w = makeWorld({"EXAMINE"});
  w->ctx.tick(0.0);
  w->navSys->zoom(-1.0e30f);
  w->ctx.tick(0.016);
  CHECK(feq(camPos(w->ctx).z, 10.0f, 1e-3f));
}

TEST_CASE("navigation gestures: gestures with no bound viewpoint are dropped") {
  auto w = makeWorld({"EXAMINE"});
  w->ctx.tick(0.0);
  w->ctx.postEvent(w->vp.get(), "set_bind", std::any(SFBool{false}));
  w->ctx.tick(0.016);
  REQUIRE(w->ctx.boundViewpoint() == nullptr);
  w->navSys->zoom(std::log(2.0f));
  w->ctx.tick(0.032);
  w->ctx.postEvent(w->vp.get(), "set_bind", std::any(SFBool{true}));
  w->ctx.tick(0.048);
  w->ctx.tick(0.064);
  REQUIRE(w->ctx.boundViewpoint() == w->vp.get());
  CHECK(feq(camPos(w->ctx).z, 10.0f, 1e-3f));
}

TEST_CASE("navigation gestures: wall pixel hits the off-axis TouchSensor across depth conventions") {
  for (bool reversed : {false, true}) for (bool zero : {false, true}) {
    auto w = makeWorld({"EXAMINE"}, {0,0,10}, {5,0,0}, "Viewpoint", true);
    auto &ctx = w->ctx;
    ctx.addSystem(std::make_shared<ViewDependentSystem>());
    ctx.tick(0);
    const extract::ViewportRegion region{0,0,800,400};
    auto pixel = [&] { return extract::cameraRay(ctx.cameraOf(ctx.activeLayer()), region, 400, 200); };
    CHECK_FALSE(ctx.pick(pixel()).hit);
    // Near 1, infinite far. The centre of the wall looks five units right.
    const float low = zero ? 0.f : -1.f;
    const float nearZ = reversed ? 1.f : low, farZ = reversed ? low : 1.f;
    Mat4 wall{{2,0,0,0, 0,2,0,0, 1,0,-farZ,-1, 0,0,nearZ-farZ,0}};
    REQUIRE(ctx.setViewVolumes(std::array{wall * ctx.viewMatrix()}, {},
                               zero ? ClipDepth::ZeroToOne : ClipDepth::MinusOneToOne));
    CHECK(feq(pixel().origin.z, 9));
    pointAt(ctx, pixel(), true);
    ctx.tick(.016);
    CHECK(dynamic_cast<TouchSensor &>(*w->touch).getIsActive());
    REQUIRE(ctx.setViewVolumes({}));
    CHECK_FALSE(ctx.pick(pixel()).hit);
  }
}

TEST_CASE("navigation gestures: stereo pixels converge and pan spans both views") {
  auto w = makeWorld({"EXAMINE"});
  auto &ctx = w->ctx;
  ctx.addSystem(std::make_shared<ViewDependentSystem>());
  ctx.tick(0);
  const auto eye = [](float sign) {
    Mat4 wall{{2,0,0,0, 0,2,0,0, sign*.3f,0,0,-1, 0,0,1,0}};
    return wall * Mat4::translation({-sign*.5f,0,-10});
  };
  REQUIRE(ctx.setViewVolumes(std::array{eye(-1), eye(1)}, {}, ClipDepth::ZeroToOne,
                             std::array{ViewPixels{400,300}, ViewPixels{800,600}}));
  for (unsigned i : {0u, 1u}) {
    auto ray = extract::cameraRay(ctx.cameraOf(ctx.activeLayer(), i), {0,0,100,100},
                                  i ? 240.f : 280.f, i ? 300.f : 150.f);
    CHECK(feq(ray.pointAt(-ray.origin.z / ray.direction.z).x, 0));
    CHECK(ctx.pickForView(ray, i).hit);
  }
  // At depth ten the two walls cover [-7,3] and [-3,7].
  w->navSys->pan(.1f, .1f);
  ctx.tick(.016);
  CHECK(feq(camPos(ctx).x, -1.4f));
  CHECK(feq(camPos(ctx).y, -1));
}

TEST_CASE("navigation gestures: viewAll fits the outer edges of adjacent walls") {
  auto w = makeWorld({"EXAMINE"});
  auto &ctx = w->ctx;
  ctx.addSystem(std::make_shared<ViewDependentSystem>());
  ctx.tick(0);
  Mat4 wall{{4,0,0,0, 0,1,0,0, -1,0,-1,-1, 0,0,-2,0}};
  const auto left = wall * ctx.viewMatrix();
  wall.m[8] = 1;
  REQUIRE(ctx.setViewVolumes(std::array{left, wall * ctx.viewMatrix()}));
  w->navSys->viewAll();
  ctx.tick(.016);
  // Horizontal slopes +/-0.5, sphere radius sqrt(3).
  CHECK(feq(camPos(ctx).z, std::sqrt(15.f)));
  CHECK(feq(camPos(ctx).x, 0));
}

TEST_CASE("navigation gestures: LOOKAT centres the picked sphere inside an asymmetric wall") {
  auto w = makeWorld({"LOOKAT"});
  auto &ctx = w->ctx;
  ctx.addSystem(std::make_shared<ViewDependentSystem>());
  dynamic_cast<NavigationInfo &>(*w->nav).setTransitionTime(0);
  ctx.tick(0);
  Mat4 wall{{1,0,0,0, 0,2,0,0, .5f,0,-1,-1, 0,0,-2,0}};
  REQUIRE(ctx.setViewVolumes(std::array{wall * ctx.viewMatrix()}));
  pointAt(ctx, extract::cameraRay(ctx.cameraOf(ctx.activeLayer()), {0,0,400,400}, 100, 200), true);
  ctx.tick(.016);
  CHECK(feq(camPos(ctx).z, std::sqrt(15.f)));
  CHECK(camPos(ctx).x < -1);
}

TEST_CASE("navigation gestures: look delta is accumulated once in WALK and FLY") {
    for (const char *mode : {"WALK", "FLY"}) {
        auto w = makeWorld({mode});
        w->ctx.tick(0.0);
        w->navSys->lookDelta(0.1f, 0.1f);
        w->navSys->lookDelta(0.2f, 0.1f);
        w->ctx.tick(0.016);
        const auto fwd = camFwd(w->ctx);
        CHECK(feq(fwd.x, std::sin(0.3f) * std::cos(0.2f), 1e-2f));
        CHECK(feq(fwd.y, std::sin(0.2f), 1e-2f));
        w->ctx.tick(0.032);
        CHECK(dist(fwd, camFwd(w->ctx)) < 1e-3f);
    }
}

TEST_CASE("navigation gestures: look delta is discarded outside WALK and FLY") {
    auto w = makeWorld({"EXAMINE"});
    w->ctx.tick(0.0);
    const auto before = camFwd(w->ctx);
    w->navSys->lookDelta(0.3f, 0.2f);
    w->ctx.tick(0.016);
    CHECK(dist(before, camFwd(w->ctx)) < 1e-3f);
    dynamic_cast<NavigationInfo &>(*w->nav).setType({"FLY"});
    w->ctx.tick(0.032);
    CHECK(dist(before, camFwd(w->ctx)) < 1e-3f);
}

TEST_CASE("navigation gestures: look delta cannot poison orientation") {
    auto w = makeWorld({"FLY"});
    w->ctx.tick(0.0);
    const auto before = camFwd(w->ctx);
    w->navSys->lookDelta(std::numeric_limits<float>::quiet_NaN(), 0.1f);
    w->ctx.tick(0.016);
    CHECK(dist(before, camFwd(w->ctx)) < 1e-3f);
    const float extreme = std::numeric_limits<float>::max();
    w->navSys->lookDelta(extreme, extreme);
    w->navSys->lookDelta(extreme, extreme);
    w->ctx.tick(0.032);
    const auto fwd = camFwd(w->ctx);
    CHECK(std::isfinite(fwd.x));
    CHECK(std::isfinite(fwd.y));
    CHECK(std::isfinite(fwd.z));
}
