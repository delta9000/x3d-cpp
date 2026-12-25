// navigation_limits_test.cpp — NavigationInfo.speed and transitionType, the
// halfway point of an orthographic LOOKAT, and the fields a GeoViewpoint scales,
// each where a neighbouring value would look the same in a coarser check.

#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"

#include "NavigationSystem.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace navigation_limits_test {

using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::addChild;
using x3d::test::setF;

// A 2 m Box at the origin seen from z = 10.
struct Stage {
  std::shared_ptr<X3DNode> view, box = createX3DNode("Box");
  std::shared_ptr<X3DNode> navNode = createX3DNode("NavigationInfo");
  NavigationInfo &nav = dynamic_cast<NavigationInfo &>(*navNode);
  std::shared_ptr<NavigationSystem> system = std::make_shared<NavigationSystem>();
  Scene scene; // the context reads it on later ticks
  X3DExecutionContext ctx;
  explicit Stage(const std::string &mode, const char *viewpoint = "Viewpoint")
      : view(createX3DNode(viewpoint)) {
    nav.setType({mode});
    setF(view, "position", std::any(SFVec3f{0, 0, 10}));
    auto shape = createX3DNode("Shape");
    setF(shape, "geometry", std::any(box));
    for (const auto &node : {shape, view, navNode}) scene.addRootNode(node);
    ctx.buildSceneGraph(scene);
    ctx.addSystem(system);
  }
  void pointer(float x, float y, bool down, int modifiers = 0) {
    ctx.setPointerPresent(true);
    ctx.setPointer(Ray{{0, 0, 10}, {0, 0, -1}});
    ctx.setPointerScreen(x, y);
    ctx.setPointerModifiers(modifiers);
    ctx.setPointerButton(down);
  }
  // Press at the middle of the screen, then drag by (dx, dy).
  void drag(float dx, float dy, int modifiers = 0) {
    pointer(0.5f, 0.5f, true, modifiers);
    ctx.tick(1.0);
    pointer(0.5f + dx, 0.5f + dy, true, modifiers);
    ctx.tick(2.0);
  }
  SFVec3f eye() const { return ctx.cameraWorldPosition(); }
  SFVec3f forward() const { return ctx.viewMatrix().inverse().transformDirection({0, 0, -1}); }
};

} // namespace navigation_limits_test

using namespace navigation_limits_test;

TEST_CASE("EXAMINE Ctrl and Alt drags follow NavigationInfo.speed") {
  const auto zoomed = [](float speed) {
    Stage s("EXAMINE");
    s.nav.setSpeed(speed);
    s.drag(0, 0.1f, kModifierCtrl);
    return std::log(s.eye().z / 10);
  };
  REQUIRE(std::fabs(zoomed(1)) > 0.01f);
  CHECK(zoomed(3) == doctest::Approx(3 * zoomed(1)));
  const auto panned = [](float speed) {
    Stage s("EXAMINE");
    s.nav.setSpeed(speed);
    s.drag(0.02f, 0.05f, kModifierAlt);
    return s.eye();
  };
  REQUIRE(std::fabs(panned(1).x) > 0.01f);
  CHECK(panned(3).x == doctest::Approx(3 * panned(1).x));
  CHECK(panned(3).y == doctest::Approx(3 * panned(1).y));
  // As much of the picture goes by along either axis of a square view.
  CHECK(std::fabs(panned(1).y / panned(1).x) == doctest::Approx(2.5f));
}

TEST_CASE("FLY turns as far for a drag up as for the same drag across") {
  Stage across("FLY"), up("FLY");
  across.drag(0.1f, 0);
  up.drag(0, 0.1f);
  const float yaw = std::asin(std::fabs(across.forward().x)), pitch = std::asin(std::fabs(up.forward().y));
  REQUIRE(yaw > 0.05f);
  CHECK(pitch == doctest::Approx(yaw));
  CHECK(std::fabs(up.forward().x) < 1e-5f);
  CHECK(std::fabs(across.forward().y) < 1e-5f);
}

TEST_CASE("the first known transitionType decides whether LOOKAT travels") {
  struct Case {
    std::vector<std::string> types;
    bool jumps;
  };
  const std::vector<Case> cases{{{}, false},
                                {{"TELEPORT"}, true},
                                {{"ANIMATE", "TELEPORT"}, false},
                                {{"LINEAR", "TELEPORT"}, false},
                                {{"SPIRAL", "TELEPORT", "LINEAR"}, true},
                                {{"SPIRAL"}, false}};
  for (std::size_t i = 0; i < cases.size(); ++i) {
    CAPTURE(i);
    Stage s("LOOKAT");
    s.nav.setTransitionType(cases[i].types);
    s.nav.setTransitionTime(2.0);
    s.ctx.tick(0.0);
    s.pointer(0.5f, 0.5f, true);
    s.ctx.tick(1.0);
    CHECK((s.eye().z != doctest::Approx(10)) == cases[i].jumps);
    s.ctx.tick(3.0);
    // The box's half diagonal fills the default field of view.
    CHECK(s.eye().z == doctest::Approx(std::sqrt(3.0f) / std::tan(3.14159265f / 8)).epsilon(1e-3));
  }
}

TEST_CASE("an orthographic LOOKAT reaches the object's extent in step with the eye") {
  Stage s("LOOKAT", "OrthoViewpoint");
  setF(s.view, "fieldOfView", std::any(MFFloat{-4, -5, 6, 7}));
  s.nav.setTransitionTime(4.0);
  s.ctx.tick(0.0);
  s.pointer(0.5f, 0.5f, true);
  s.ctx.tick(1.0);
  const auto extents = [&] { return dynamic_cast<OrthoViewpoint &>(*s.view).getFieldOfView(); };
  const float r = std::sqrt(3.0f), start[4] = {-4, -5, 6, 7}, end[4] = {-r, -r, r, r};
  for (const float t : {0.25f, 0.75f, 1.0f}) {
    CAPTURE(t);
    s.ctx.tick(1.0 + 4.0 * t);
    REQUIRE(extents().size() == 4);
    for (int i = 0; i < 4; ++i)
      CHECK(extents()[i] == doctest::Approx(start[i] + (end[i] - start[i]) * t));
    CHECK(s.eye().z == doctest::Approx(10 + (2 * r - 10) * t));
  }
}

TEST_CASE("an edit of one field a GeoViewpoint scales leaves the other's authored value") {
  auto origin = createX3DNode("GeoOrigin");
  setF(origin, "geoCoords", std::any(SFVec3d{0, 0, 0}));
  auto view = createX3DNode("GeoViewpoint"), plain = createX3DNode("Viewpoint");
  setF(view, "geoOrigin", std::any(origin));
  setF(view, "position", std::any(SFVec3d{0, 0, 100})); // ten times the authored sizes
  auto navNode = createX3DNode("NavigationInfo");
  auto &nav = dynamic_cast<NavigationInfo &>(*navNode);
  nav.setAvatarSize({0.25f, 1.6f, 0.75f});
  nav.setVisibilityLimit(50);
  Scene scene;
  for (const auto &node : {view, navNode, plain}) scene.addRootNode(node);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.addSystem(std::make_shared<NavigationSystem>());
  ctx.tick(0.0);
  REQUIRE(nav.getAvatarSize()[0] == doctest::Approx(2.5f));

  nav.setVisibilityLimit(70);
  ctx.tick(1.0);
  CHECK(nav.getVisibilityLimit() == doctest::Approx(700));
  CHECK(nav.getAvatarSize()[0] == doctest::Approx(2.5f));
  nav.setAvatarSize({0.5f, 2, 1});
  ctx.tick(2.0);
  CHECK(nav.getAvatarSize()[0] == doctest::Approx(5));
  CHECK(nav.getVisibilityLimit() == doctest::Approx(700));

  // Another kind of viewpoint gives both back.
  ctx.postEvent(plain.get(), "set_bind", std::any(true));
  ctx.tick(3.0);
  ctx.tick(4.0);
  REQUIRE(ctx.boundViewpoint() == plain.get());
  CHECK(nav.getAvatarSize() == MFFloat{0.5f, 2, 1});
  CHECK(nav.getVisibilityLimit() == 70);
}
