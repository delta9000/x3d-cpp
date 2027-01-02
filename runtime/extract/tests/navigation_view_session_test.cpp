// Navigation and viewpoint binds in a session: views at the poles, moving
// viewpoints, layers, orthographic cameras and avatar clearance.
#include <x3d/session.hpp>
#include "GeometryFields.hpp"
#include "NavigationSystem.hpp"
#include "Vec3.hpp"
#include "doctest/doctest.h"

#include <any>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
namespace vec3 = x3d::runtime::vec3;
using x3d::core::MFFloat;
using x3d::core::MFNode;
using x3d::core::SFBool;
using x3d::core::SFInt32;
using x3d::core::SFVec3f;

namespace {

using Session = std::unique_ptr<sdk::RuntimeSession>;

Session open(const std::string &body) {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  return sdk::RuntimeSession::create(
      sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>"), options);
}

template <class T> void send(const Session &s, const char *def, const char *field, T value) {
  s->context().postEvent(s->scene().resolve(def).get(), field, std::any(std::move(value)));
}

bool near(const SFVec3f &a, const SFVec3f &b, float tolerance = 1e-3f) {
  return vec3::length(vec3::sub(a, b)) < tolerance;
}

SFVec3f eye(const Session &s) { return s->context().cameraWorldPosition(); }
SFVec3f forward(const Session &s) { return s->context().cameraPose().transformDirection({0, 0, -1}); }
SFVec3f up(const Session &s) { return s->context().cameraPose().transformDirection({0, 1, 0}); }

// A pointer drag across (dx, dy) of the screen; advances `time`.
void drag(const Session &s, double &time, float dx, float dy) {
  auto &ctx = s->context();
  ctx.setPointerPresent(true);
  ctx.setPointerScreen(0, 0);
  ctx.setPointerButton(true);
  s->tick(time += 0.1);
  ctx.setPointerScreen(dx, dy);
  s->tick(time += 0.1);
  ctx.setPointerButton(false);
  s->tick(time += 0.1);
}

void lookat(const Session &s, const SFVec3f &from, double time) {
  auto &ctx = s->context();
  ctx.setPointer({from, {0, 0, -1}});
  ctx.setPointerPresent(true);
  ctx.setPointerButton(true);
  s->tick(time);
}

} // namespace

TEST_SUITE("navigation_view_session") {

TEST_CASE("GeoOrigin rotateYUp follows the authored ellipsoid normal") {
  // §25.3.6: changing only the height moves along the ellipsoid normal.
  // At mid-latitudes Clarke 1866 (CC) and WGS84 (WE) have different normals
  // at the same geocentric point.
  for (const std::string code : {"CC", "WE"}) {
    CAPTURE(code);
    const auto s = open(
        "<GeoViewpoint geoSystem='\"GD\" \"" + code + "\" \"longitude_first\"' position='30 45 1000'>"
        "<GeoOrigin geoSystem='\"GD\" \"" + code + "\"' geoCoords='45 30 0' rotateYUp='true'/>"
        "</GeoViewpoint>");
    CHECK(near(eye(s), {0, 1000, 0}));
    CHECK(near(up(s), {0, 1, 0}, 1e-6f));
    CHECK(near(forward(s), {0, 0, -1}, 1e-6f));
  }
}

TEST_CASE("a transition ends at a viewpoint that moved during it") {
  // §23.3.1: the transition leads to the bound viewpoint, wherever it is then.
  const auto s = open(R"(<NavigationInfo type='"NONE"' transitionTime='1'/><Viewpoint/>
    <Transform DEF='T'><Viewpoint DEF='B' position='10 0 10'/></Transform>)");
  s->tick(0);
  send(s, "B", "set_bind", SFBool{true});
  for (int i = 1; i <= 6; ++i) {
    send(s, "T", "translation", SFVec3f{static_cast<float>(i), 0, 0});
    s->tick(i * 0.25);
    if (i == 3) CHECK(near(eye(s), {6.5f, 0, 10})); // half way to x = 13
    if (i >= 5) CHECK(near(eye(s), {10.0f + static_cast<float>(i), 0, 10}));
  }
}

TEST_CASE("head motion during a transition stays head motion") {
  const auto s = open(R"(<NavigationInfo type='"NONE"' transitionTime='1'/><Viewpoint/>
    <Viewpoint DEF='B' position='10 0 10'/>)");
  s->tick(0);
  send(s, "B", "set_bind", SFBool{true});
  for (int i = 1; i <= 5; ++i) {
    const float head = 0.1f * static_cast<float>(i);
    s->context().setHeadPose({head, 0, 0}, {0, 0, 1, 0});
    s->tick(i * 0.25);
    CHECK(near(eye(s), {2.5f * static_cast<float>(i - 1) + head, 0, 10}));
  }
  s->context().setHeadPose({0, 0, 0}, {0, 0, 1, 0});
  s->tick(2);
  CHECK(near(eye(s), {10, 0, 10}));
}

TEST_CASE("a transition outlives the NavigationInfo that timed it") {
  const auto s = open(R"(<Group DEF='G'><NavigationInfo transitionTime='1'/></Group><Viewpoint/>
    <Viewpoint DEF='B' position='10 0 10'/>)");
  s->tick(0);
  send(s, "B", "set_bind", SFBool{true});
  s->tick(0.25);
  send(s, "G", "children", MFNode{});
  for (const double t : {0.5, 0.75, 1.0, 1.25, 1.5}) s->tick(t);
  CHECK(near(eye(s), {10, 0, 10}));
}

TEST_CASE("a viewpoint unbound and bound in one timestamp is bound anew") {
  // §23.3.1: with retainUserOffsets FALSE a bind drops the user's offset.
  const auto s = open(R"(<NavigationInfo type='"FLY"' transitionType='"TELEPORT"'/>
    <Viewpoint position='0 5 10'/><Viewpoint DEF='B' position='0 0 10'/>)");
  s->tick(0);
  send(s, "B", "set_bind", SFBool{true});
  s->tick(1);
  s->navigation()->setMove(1, 0, 0);
  s->tick(2);
  s->navigation()->setMove(0, 0, 0);
  REQUIRE(near(eye(s), {0, 0, 9}));
  send(s, "B", "set_bind", SFBool{false});
  send(s, "B", "set_bind", SFBool{true});
  s->tick(3);
  CHECK(near(eye(s), {0, 0, 10}));
}

TEST_CASE("switching activeLayer keeps each layer's view") {
  // §35.2.3: every layer has its own bound viewpoint and viewer. No bind
  // happens, so nothing travels and no offset is dropped.
  const auto s = open(R"(<LayerSet DEF='L' activeLayer='1' order='1 2'>
    <Layer><NavigationInfo type='"FLY"'/><Viewpoint position='0 0 10'/></Layer>
    <Layer><NavigationInfo type='"FLY"'/><Viewpoint position='100 0 10'/></Layer></LayerSet>)");
  s->tick(0);
  s->navigation()->setMove(1, 0, 0);
  s->tick(1);
  s->navigation()->setMove(0, 0, 0);
  REQUIRE(near(eye(s), {0, 0, 9}));
  send(s, "L", "activeLayer", SFInt32{2});
  for (const double t : {2.0, 2.5, 4.0}) {
    s->tick(t);
    CHECK(near(eye(s), {100, 0, 10}));
  }
  send(s, "L", "activeLayer", SFInt32{1});
  for (const double t : {5.0, 5.5, 7.0}) {
    s->tick(t);
    CHECK(near(eye(s), {0, 0, 9}));
  }
}

TEST_CASE("binds in an inactive layer follow the bind rules") {
  const auto s = open(R"(<LayerSet DEF='L' activeLayer='1' order='1 2'>
    <Layer><NavigationInfo type='"FLY"' transitionType='"TELEPORT"'/>
      <Viewpoint DEF='A' position='0 0 10'/><Viewpoint DEF='A2' position='0 5 10'/></Layer>
    <Layer><Viewpoint position='100 0 10'/></Layer></LayerSet>)");
  s->tick(0);
  s->navigation()->setMove(1, 0, 0);
  s->tick(1);
  s->navigation()->setMove(0, 0, 0);
  send(s, "L", "activeLayer", SFInt32{2});
  s->tick(2);
  send(s, "A2", "set_bind", SFBool{true});
  s->tick(3);
  send(s, "A", "set_bind", SFBool{true});
  s->tick(4);
  const auto *layer = s->context().layerOf(s->scene().resolve("A").get());
  CHECK(near(s->context().cameraWorldPosition(layer), {0, 0, 10}));
}

TEST_CASE("EXAMINE leaves a view from straight above and does not cross the pole") {
  const std::string navigation = R"(<NavigationInfo type='"EXAMINE"'/>)";
  double t = 0;
  auto s = open(navigation + "<Viewpoint position='0 10 0' orientation='1 0 0 -1.5707963'/>");
  s->tick(t);
  drag(s, t, 0, 0.05f);
  // 9 degrees down from the pole on the side the view came from, unrolled.
  CHECK(near(eye(s), {0, 9.877f, 1.564f}, 2e-2f));
  CHECK(near(up(s), {0, 0.156f, -0.988f}, 2e-2f));

  s = open(navigation + "<Viewpoint position='0 0 10'/>");
  s->tick(t = 0);
  drag(s, t, 0, -0.7f);
  CHECK(near(eye(s), {0, 10, 0}, 2e-2f));
  CHECK(near(up(s), {0, 0, -1}, 2e-2f)); // not turned over
}

TEST_CASE("EXAMINE turns about the scene's centre on request where centerOfRotation is left out") {
  const auto world = [](const std::string &centre, const std::string &navigation = "") {
    auto s = open(navigation + "<Viewpoint DEF='V' position='100 0 10'" + centre + "/>" +
                  "<Transform DEF='T' translation='100 0 0'><Shape><Box/></Shape></Transform>");
    s->navigation()->setOrbitScene(true);
    s->tick(0);
    return s;
  };
  const auto distance = [](const Session &s, const SFVec3f &centre) { return vec3::length(vec3::sub(eye(s), centre)); };
  for (const std::string navigation : {"", "<NavigationInfo type='\"EXAMINE\"'/>"}) {
    auto s = world("", navigation);
    double t = 0;
    drag(s, t, 0.3f, 0.1f);
    CHECK(distance(s, {100, 0, 0}) == doctest::Approx(10));
    CHECK(near(forward(s), vec3::normalize(vec3::sub(SFVec3f{100, 0, 0}, eye(s)))));
  }
  double t = 0;
  auto s = world(" centerOfRotation='100 0 5'");
  drag(s, t, 0.3f, 0);
  CHECK(distance(s, {100, 0, 5}) == doctest::Approx(5)); // the file's own centre stands

  s = world("");
  s->navigation()->setOrbitScene(false);
  drag(s, t = 0, 0.3f, 0);
  CHECK(distance(s, {0, 0, 0}) == doctest::Approx(std::hypot(100.0f, 10.0f)));

  // The centre stays during a gesture and is taken again for the next.
  s = world("");
  auto &ctx = s->context();
  ctx.setPointerPresent(true);
  ctx.setPointerScreen(0, 0);
  ctx.setPointerButton(true);
  s->tick(1);
  ctx.setPointerScreen(0.1f, 0);
  s->tick(2);
  send(s, "T", "set_translation", SFVec3f{100, 0, -10});
  ctx.setPointerScreen(0.2f, 0);
  s->tick(3);
  CHECK(distance(s, {100, 0, 0}) == doctest::Approx(10));
  ctx.setPointerButton(false);
  s->tick(4);
  const float away = distance(s, {100, 0, -10});
  drag(s, t = 4, 0.1f, 0);
  CHECK(distance(s, {100, 0, -10}) == doctest::Approx(away));
}

TEST_CASE("WALK forward from a view just past vertical goes where the top of the view points") {
  for (const char *angle : {"-1.5707963", "-1.5708"}) {
    CAPTURE(angle);
    double t = 0;
    const auto s = open(std::string(R"(<NavigationInfo type='"WALK"'/><Viewpoint position='0 10 0' orientation='1 0 0 )") +
                        angle + "'/>");
    s->tick(0);
    s->navigation()->setMove(1, 0, 0);
    s->tick(t = 1);
    s->navigation()->setMove(0, 0, 0);
    CHECK(near(eye(s), {0, 10, -1}));
    drag(s, t, 0.01f, 0);
    CHECK(up(s).z < -0.99f); // a small drag does not turn the view round
  }
}

TEST_CASE("LOOKAT keeps the viewpoint's own up direction") {
  // §23.3.1: +Y of the viewpoint's coordinate system is up.
  const auto s = open(R"(<NavigationInfo type='"LOOKAT"' transitionType='"TELEPORT"'/>
    <Transform rotation='0 0 1 1.5707963'><Viewpoint position='0 0 10'/></Transform>
    <Transform translation='3 0 0'><Shape><Box/></Shape></Transform>)");
  s->tick(0);
  lookat(s, {3, 0, 10}, 1);
  const auto toBox = vec3::normalize(vec3::sub(SFVec3f{3, 0, 0}, eye(s)));
  CHECK(near(forward(s), toBox));
  CHECK(up(s).x < -0.9f);
  CHECK(std::fabs(up(s).y) < 1e-3f);
}

TEST_CASE("LOOKAT fits an OrthoViewpoint's fieldOfView to the object") {
  const auto s = open(R"(<NavigationInfo type='"LOOKAT"' transitionType='"TELEPORT"'/>
    <OrthoViewpoint DEF='V' fieldOfView='-1 -1 1 1'/>
    <Transform translation='3 0 0'><Shape><Box size='20 20 20'/></Shape></Transform>)");
  s->tick(0);
  lookat(s, {3, 0, 100}, 1);
  const float radius = 10 * std::sqrt(3.0f);
  const auto camera = s->context().cameraOf(nullptr);
  REQUIRE(camera.ortho);
  CHECK(camera.orthoFieldOfView[0] == doctest::Approx(-radius));
  CHECK(camera.orthoFieldOfView[3] == doctest::Approx(radius));
  // The eye stands clear of the box, facing its centre.
  const auto toBox = vec3::sub(SFVec3f{3, 0, 0}, eye(s));
  CHECK(vec3::length(toBox) == doctest::Approx(2 * radius));
  CHECK(near(forward(s), vec3::normalize(toBox)));
}

TEST_CASE("a bind ends the fall of the previous view") {
  const auto s = open(R"(<NavigationInfo type='"WALK"' transitionType='"TELEPORT"'/>
    <Viewpoint position='0 1000 0'/><Viewpoint DEF='B' position='0 900 0'/>
    <Shape><Box size='1000 1 1000'/></Shape>)");
  s->tick(0);
  for (int i = 1; i <= 30; ++i) s->tick(i * 0.1);
  REQUIRE(eye(s).y < 970);
  send(s, "B", "set_bind", SFBool{true});
  s->tick(3.1);
  s->tick(3.2);
  CHECK(eye(s).y > 899.5f); // it kept falling at 30 m/s
}

TEST_CASE("VisibilitySensor uses an OrthoViewpoint's extents") {
  // Surface 600 x 600: the view spans +-50 both ways.
  for (const char *x : {"40", "60", "-60"}) {
    const bool visible = std::string(x) == "40";
    CAPTURE(x);
    const auto s = open(std::string("<OrthoViewpoint fieldOfView='-50 -50 50 50'/><Transform translation='") + x +
                        " 0 0'><VisibilitySensor DEF='V' size='1 1 1'/></Transform>");
    s->context().setSurface({600, 600});
    s->tick(0);
    s->tick(1);
    CHECK(x3d::runtime::geombounds::getField<bool>(*s->scene().resolve("V"), "isActive", false) == visible);
  }
}

TEST_CASE("an avatar pressed against a wall far from the origin stays in front of it") {
  // Rounding used to leave the stopped eye a little inside the clearance, and
  // the next move then started past the surface and went through.
  for (const char *mode : {"FLY", "WALK"}) {
    for (const char *radius : {"0.25", "0.01", "0"}) {
      int through = 0;
      int dropped = 0;
      for (int k = 0; k < 40; ++k) {
        const float yaw = 0.15f * static_cast<float>(k) - 3.0f;
        const float x = 37.7f * static_cast<float>(k) - 911.3f;
        const float z = 1234.5f - 61.9f * static_cast<float>(k);
        const SFVec3f into{-std::sin(yaw), 0, -std::cos(yaw)};
        const auto number = [](float v) { return std::to_string(v); };
        auto s = open(std::string("<NavigationInfo type='\"") + mode + "\"' speed='3' avatarSize='" + radius +
                            " 1.6 0.75'/><Viewpoint position='" + number(x - 3 * into.x) + " 0 " +
                            number(z - 3 * into.z) + "' orientation='0 1 0 " + number(yaw) +
                            "'/><Collision DEF='C'><Transform translation='" + number(x) + " 0 " + number(z) +
                            "' rotation='0 1 0 " + number(yaw) +
                            "'><Shape><Box size='4 6 1'/></Shape></Transform></Collision>");
        auto &ctx = s->context();
        s->tick(0);
        s->navigation()->setMove(1, 0, 0);
        double t = 0;
        bool touching = false;
        for (int i = 0; i < 25; ++i) {
          s->tick(t += 0.05 + 0.013 * ((i * 7 + k) % 11));
          const bool active = x3d::runtime::geombounds::getField<bool>(*s->scene().resolve("C"), "isActive", false);
          if (touching && !active) ++dropped;
          touching = active;
        }
        // The face is half a metre in front of the box centre.
        const float along = vec3::dot(vec3::sub(ctx.cameraWorldPosition(), SFVec3f{x, 0, z}), into);
        if (along > -0.5f - std::stof(radius) + 0.01f) ++through;
      }
      CAPTURE(mode);
      CAPTURE(radius);
      CHECK(through == 0);
      CHECK(dropped == 0);
    }
  }
}

// A wall across the way at z = -1.5 (its face at -1), with `extra` geometry.
Session facing(const char *mode, const std::string &extra = {}, const char *orientation = "0 1 0 -0.785398") {
  return open(std::string("<NavigationInfo type='\"") + mode + "\"' speed='1' avatarSize='0.25 1.6 0.75'/>"
              "<Viewpoint position='0 0 0' orientation='" + orientation + "'/><Collision>"
              "<Transform translation='0 0 -1.5'><Shape><Box size='40 6 1'/></Shape></Transform>" + extra +
              "</Collision>");
}

TEST_CASE("an avatar slides along a wall and stops in a corner") {
  for (const char *mode : {"FLY", "WALK"}) {
    CAPTURE(mode);
    const auto run = [](const Session &s) {
      s->tick(0);
      s->navigation()->setMove(1, 0, 0); // 45 degrees to the wall
      for (int i = 1; i <= 40; ++i) s->tick(0.1 * i);
      return eye(s);
    };
    const auto along = run(facing(mode));
    // 0.75 along the wall by the time it is reached, then the wall's share of the speed.
    CHECK(along.z == doctest::Approx(-0.75f).epsilon(0.02));
    CHECK(along.x == doctest::Approx(4 / std::sqrt(2.0f)).epsilon(0.03));
    CHECK(std::fabs(along.y) < 1e-3f);

    const auto corner = run(facing(mode, "<Transform translation='2.5 0 0'><Shape><Box size='1 6 40'/></Shape></Transform>"));
    CHECK(corner.x == doctest::Approx(1.75f).epsilon(0.02));
    CHECK(corner.z == doctest::Approx(-0.75f).epsilon(0.03));
  }
}

TEST_CASE("an avatar going straight into a wall stays where it touches") {
  for (const char *mode : {"FLY", "WALK"}) {
    CAPTURE(mode);
    const auto s = facing(mode, {}, "0 1 0 0");
    s->tick(0);
    s->navigation()->setMove(1, 0, 0);
    for (int i = 1; i <= 100; ++i) s->tick(0.1 * i);
    CHECK(std::fabs(eye(s).x) < 1e-3f);
    CHECK(eye(s).z == doctest::Approx(-0.75f).epsilon(0.02));
  }
}

TEST_CASE("without collision the avatar goes through a wall, and WALK stays on the ground") {
  const char *ground = "<Transform translation='0 -2.1 0'><Shape><Box size='40 1 40'/></Shape></Transform>"
                       "<Collision DEF='C'><Shape><Box size='1 1 1'/></Shape></Collision>";
  for (const char *mode : {"FLY", "WALK"}) {
    CAPTURE(mode);
    const auto s = facing(mode, ground, "0 1 0 0");
    s->navigation()->setCollision(false);
    s->tick(0);
    CHECK_FALSE(x3d::runtime::geombounds::getField<bool>(*s->scene().resolve("C"), "isActive", true));
    s->navigation()->setMove(1, 0, 0);
    for (int i = 1; i <= 30; ++i) s->tick(0.1 * i);
    CHECK(near(eye(s), {0, 0, -3}, 1e-2f));

    s->navigation()->setCollision(true);
    s->navigation()->setMove(-1, 0, 0);
    for (int i = 31; i <= 60; ++i) s->tick(0.1 * i);
    CHECK(eye(s).z == doctest::Approx(-2.25f).epsilon(0.02));
  }
}

TEST_CASE("the user's speed scales travel and leaves the scene's speed") {
  const auto s = open("<NavigationInfo DEF='N' type='\"FLY\"' speed='2'/><Viewpoint position='0 0 0'/>");
  s->tick(0);
  s->navigation()->setSpeedScale(3);
  s->navigation()->setMove(1, 0, 0);
  s->tick(1);
  CHECK(near(eye(s), {0, 0, -6}));
  send(s, "N", "set_speed", 1.0f);
  s->tick(1);
  s->tick(2);
  CHECK(near(eye(s), {0, 0, -9}));
  for (const float bad : {0.0f, -1.0f, std::nanf("")}) s->navigation()->setSpeedScale(bad);
  s->tick(3);
  CHECK(near(eye(s), {0, 0, -12}));
  CHECK(s->navigationState().speed == 1.0f);
}

TEST_CASE("the user goes to the object under the pointer in any mode, or sees the whole scene") {
  for (const char *mode : {"EXAMINE", "FLY", "NONE"}) {
    CAPTURE(mode);
    const auto s = open(std::string("<NavigationInfo type='\"") + mode + "\"' transitionTime='1'/>"
                        "<Viewpoint position='0 0 20'/>"
                        "<Transform translation='6 0 0'><Shape><Sphere/></Shape></Transform>"
                        "<Transform translation='-6 0 0'><Shape><Sphere/></Shape></Transform>");
    auto &ctx = s->context();
    s->tick(0);
    const auto point = [&](const SFVec3f &at) {
      ctx.setPointer({{0, 0, 20}, vec3::normalize(vec3::sub(at, {0, 0, 20}))});
      ctx.setPointerPresent(true);
      s->navigation()->viewObject();
    };
    point({6, 0, 0});
    s->tick(1);
    s->tick(1.5);
    CHECK(eye(s).x > 0);
    s->tick(2);
    const auto arrived = eye(s);
    CHECK(near(forward(s), vec3::normalize(vec3::sub({6, 0, 0}, arrived))));
    CHECK(vec3::length(vec3::sub({6, 0, 0}, arrived)) < 8);

    s->navigation()->resetView();
    s->tick(3);
    CHECK(near(eye(s), {0, 0, 20}));
    point({0, 9, 0});
    s->tick(4);
    CHECK(near({eye(s).x, eye(s).y, 0}, {0, 0, 0}));
    CHECK(eye(s).z != doctest::Approx(20));
    CHECK(near(forward(s), {0, 0, -1}));
  }
}

TEST_CASE("the viewer moves on while the host holds the scene's time") {
  using Nav = x3d::runtime::NavigationSystem;
  struct Case {
    const char *mode;
    bool keys, turns; // what held keys and a held look do
  };
  for (const Case c : {Case{"EXAMINE", true, true}, Case{"EXPLORE", true, true}, Case{"FLY", true, true},
                       Case{"WALK", true, true}, Case{"LOOKAT", false, false}, Case{"NONE", false, false}}) {
    CAPTURE(c.mode);
    const auto open_ = [&] {
      auto s = open(std::string("<NavigationInfo type='\"") + c.mode + "\"'/><Viewpoint position='0 0 20'/>" +
                    "<TimeSensor DEF='Clock' loop='true' cycleInterval='7'/>");
      s->tick(5);
      return s;
    };
    // Half a second of a held scene moves the user as half a second of a running one.
    const auto held = open_(), running = open_();
    int fractions = 0;
    held->context().observe(held->scene().resolve("Clock").get(), "fraction_changed",
                            [&](const auto &event) { fractions += event.time != 5; });
    const auto run = [&](int steps) {
      for (int i = 0; i < steps; ++i) {
        held->context().advanceViewer(0.1);
        held->tick(5);
        running->tick(running->context().now() + 0.1);
      }
    };
    for (const auto &s : {std::cref(held), std::cref(running)}) s.get()->context().keys().setKey(Nav::kKeyForward, true);
    run(5);
    CHECK(near(eye(held), eye(running)));
    CHECK((eye(held).z < 19.7f) == c.keys);
    for (const auto &s : {std::cref(held), std::cref(running)}) {
      s.get()->context().keys().setKey(Nav::kKeyForward, false);
      s.get()->navigation()->setLook(1, 0);
    }
    run(5);
    CHECK(near(forward(held), forward(running)));
    CHECK((std::abs(forward(held).x) > 0.5f) == c.turns);
    CHECK(held->context().now() == 5);
    CHECK(fractions == 0);

    // The scene goes on without a leap.
    held->navigation()->setLook(0, 0);
    held->context().keys().setKey(Nav::kKeyForward, true);
    const auto before = eye(held);
    held->tick(5);
    CHECK(near(eye(held), before));
  }
}

TEST_CASE("a held scene lets WALK fall and transitions arrive") {
  const auto still = [](const Session &s, int steps) {
    for (int i = 0; i < steps; ++i) {
      s->context().advanceViewer(0.1);
      s->tick(1);
    }
  };
  const auto walk = open(R"(<NavigationInfo type='"WALK"'/><Viewpoint position='0 5 0'/>
    <Shape><Box size='100 0.2 100'/></Shape>)");
  walk->tick(1);
  still(walk, 3);
  CHECK(eye(walk).y < 4.9f);
  CHECK(eye(walk).y > 2);
  still(walk, 20);
  CHECK(eye(walk).y == doctest::Approx(1.7).epsilon(0.01));

  const auto s = open(R"(<NavigationInfo DEF='N' type='"EXAMINE"' transitionTime='1'/>
    <Viewpoint position='0 0 20'/><Viewpoint DEF='B' position='8 0 20'/>
    <Transform translation='0 6 0'><Shape><Box/></Shape></Transform>)");
  std::vector<double> completed;
  s->context().observe(s->scene().resolve("N").get(), "transitionComplete",
                       [&](const auto &event) { completed.push_back(event.time); });
  s->tick(1);
  send(s, "B", "set_bind", SFBool{true});
  s->tick(1);
  CHECK(near(eye(s), {0, 0, 20}));
  still(s, 5);
  CHECK(near(eye(s), {4, 0, 20}));
  still(s, 6);
  CHECK(near(eye(s), {8, 0, 20}));
  CHECK(completed == std::vector<double>{1});

  // To the object under the pointer, after which a drag turns the view again.
  s->context().setPointer({{0, 6, 20}, {0, 0, -1}});
  s->context().setPointerPresent(true);
  s->navigation()->viewObject();
  s->tick(1);
  still(s, 11);
  const auto arrived = eye(s);
  CHECK(near(forward(s), vec3::normalize(vec3::sub({0, 6, 0}, arrived))));
  CHECK(completed == std::vector<double>{1, 1});
  s->context().setPointerScreen(0, 0);
  s->context().setPointerButton(true);
  s->tick(1);
  s->context().setPointerScreen(0.2f, 0);
  s->tick(1);
  CHECK(!near(eye(s), arrived, 0.1f));
}

TEST_CASE("viewer time only goes forward") {
  const auto s = open("<Viewpoint/>");
  auto &ctx = s->context();
  for (const double bad : {-1.0, 0.0, std::nan(""), HUGE_VAL}) ctx.advanceViewer(bad);
  CHECK(ctx.viewerLead() == 0);
  ctx.advanceViewer(0.25);
  ctx.advanceViewer(0.5);
  CHECK(ctx.viewerLead() == 0.75);
}

TEST_CASE("levelling the view keeps the eye and the heading in any mode") {
  for (const char *mode : {"EXAMINE", "WALK", "FLY", "NONE"}) {
    CAPTURE(mode);
    const auto open_ = [&](const std::string &orientation) {
      auto s = open(std::string("<NavigationInfo type='\"") + mode + "\"'/>"
                          "<Transform rotation='0 1 0 1.5708'><Viewpoint position='1 2 3' orientation='" +
                          orientation + "'/></Transform>");
      s->tick(0);
      return s;
    };
    // Looking down to the left, with the head on one side.
    const auto s = open_("0.3 0.9 0.4 1");
    const auto at = eye(s), before = forward(s);
    CHECK(std::abs(up(s).y) < 0.99f);
    s->navigation()->levelView();
    s->tick(0.1);
    CHECK(near(eye(s), at));
    CHECK(near(up(s), {0, 1, 0}));
    CHECK(near(forward(s), vec3::normalize({before.x, 0, before.z})));
    s->navigation()->resetView();
    s->tick(0.2);
    CHECK(near(forward(s), before));

    // Straight down, the top of the picture is ahead.
    const auto down = open_("1 0 0 -1.5708");
    const auto ahead = up(down);
    down->navigation()->levelView();
    down->tick(0.1);
    CHECK(near(forward(down), ahead));
  }
}

TEST_CASE("a held look turns FLY and WALK at a steady rate and orbits EXAMINE") {
  for (const char *mode : {"FLY", "WALK"}) {
    for (const double step : {0.1, 0.025}) {
      CAPTURE(mode);
      CAPTURE(step);
      auto s = open(std::string("<NavigationInfo type='\"") + mode + "\"'/><Viewpoint position='0 0 0'/>");
      s->tick(0);
      s->navigation()->setLook(1, 0);
      const int steps = static_cast<int>(std::lround(0.5 / step));
      for (int i = 1; i <= steps; ++i) s->tick(step * i);
      // Half a second at 2 radians per second, to the right.
      CHECK(near(forward(s), {std::sin(1.0f), 0, -std::cos(1.0f)}, 1e-2f));
      s->navigation()->setLook(0, 5); // no more than full deflection
      for (int i = steps + 1; i <= steps + steps / 5; ++i) s->tick(step * i);
      CHECK(forward(s).y == doctest::Approx(std::sin(0.2f)).epsilon(0.02));
      s->navigation()->setLook(0, 0);
      const auto still = forward(s);
      s->tick(10);
      CHECK(near(forward(s), still));
    }
  }
  const auto s = open("<NavigationInfo type='\"EXAMINE\"'/><Viewpoint position='0 0 10'/><Shape><Box/></Shape>");
  s->tick(0);
  s->navigation()->setLook(1, 0);
  for (int i = 1; i <= 5; ++i) s->tick(0.1 * i);
  CHECK(vec3::length(eye(s)) == doctest::Approx(10.0f));
  CHECK(std::fabs(eye(s).x) == doctest::Approx(10 * std::sin(1.0f)).epsilon(0.02));
}

} // TEST_SUITE
