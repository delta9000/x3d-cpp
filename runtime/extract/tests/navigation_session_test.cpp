// SDK navigation in a session: what the viewer-dependent nodes see of it.
#include <x3d/sdk.hpp>
#include "doctest/doctest.h"

#include <any>
#include <cmath>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {

std::unique_ptr<sdk::RuntimeSession> flying(const char *viewpoint) {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  return sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"FLY"' speed='2' transitionType='"TELEPORT"'/>
  <Transform scale='2 2 2'>)") + viewpoint + R"(</Transform>
  <ProximitySensor DEF='P' size='10000 10000 10000'/>
</Scene></X3D>)"), options);
}

// The position_changed values the sensor sent in each tick.
struct Positions {
  std::vector<SFVec3f> sent;
  explicit Positions(sdk::RuntimeSession &s) {
    s.context().addDeliveryTap([this, &s](const auto &addr, const std::any &value, bool) {
      if (addr.node == s.scene().resolve("P").get() && addr.field == "position_changed")
        sent.push_back(std::any_cast<SFVec3f>(value));
    });
  }
};

bool near(const SFVec3f &a, const SFVec3f &b) {
  return std::fabs(a.x - b.x) < 1e-4f && std::fabs(a.y - b.y) < 1e-4f &&
         std::fabs(a.z - b.z) < 1e-4f;
}

} // namespace

TEST_CASE("Session navigation: a ProximitySensor reports each move in the tick it happens") {
  // §22.4.1: position_changed in the timestamp the viewer moves. Navigation
  // used to run after the sensors, so a move was reported a tick late and a
  // move in the tick after another was lost.
  auto s = flying("<Viewpoint position='0 0 5'/>");
  Positions p(*s);
  s->tick(0);
  REQUIRE(p.sent.size() == 1);
  CHECK(near(p.sent[0], {0, 0, 10}));
  s->navigation()->setMove(1, 0, 0);
  for (int k = 1; k <= 3; ++k) {
    s->tick(k * 0.125);
    // speed 2, scaled by 2, for 1/8 s: half a metre a tick.
    REQUIRE(p.sent.size() == static_cast<std::size_t>(k + 1));
    CHECK(near(p.sent.back(), {0, 0, 10 - 0.5f * k}));
  }
  s->navigation()->setMove(0, 0, 0);
  s->tick(0.5);
  CHECK(p.sent.size() == 4);
}

TEST_CASE("Session navigation: FLY rises along the viewpoint's +Y, not the view's") {
  // §23.3.1: the up vector is +Y of the viewpoint's coordinate system; its
  // orientation, here a pitch down, does not tilt it.
  auto s = flying("<Viewpoint position='0 0 5' orientation='1 0 0 -0.5'/>");
  Positions p(*s);
  s->tick(0);
  s->navigation()->setMove(0, 0, 1);
  s->tick(0.125);
  REQUIRE(p.sent.size() == 2);
  CHECK(near(p.sent.back(), {0, 0.5f, 10}));
}

TEST_CASE("Session navigation: dedicated NavigationInfo follows a rescaled frame and pops on removal") {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo DEF='DefaultNav' type='"FLY"' speed='1' transitionType='"TELEPORT"'/>
  <Viewpoint DEF='DefaultView' position='0 0 10'/>
  <Transform DEF='Frame' scale='2 2 2'>
    <Viewpoint DEF='ScaledView' position='0 0 5'>
      <NavigationInfo DEF='ScaledNav' containerField='navigationInfo' type='"FLY"'
                      speed='3' transitionType='"TELEPORT"'/>
    </Viewpoint>
  </Transform>
</Scene></X3D>)"), options);
  auto &ctx = s->context();
  const auto frame = s->scene().resolve("Frame");
  const auto scaledView = s->scene().resolve("ScaledView");
  const auto scaledNav = s->scene().resolve("ScaledNav");
  const auto defaultNav = s->scene().resolve("DefaultNav");
  REQUIRE(frame);
  REQUIRE(scaledView);
  REQUIRE(scaledNav);
  REQUIRE(defaultNav);
  CHECK(ctx.boundNavigationInfo() == defaultNav.get());
  s->tick(0);
  ctx.postEvent(scaledView.get(), "set_bind", x3d::core::SFBool{true});
  s->tick(1);
  REQUIRE(ctx.boundNavigationInfo() == scaledNav.get());
  CHECK(near(ctx.cameraWorldPosition(), {0, 0, 10}));
  s->navigation()->setMove(1, 0, 0);
  s->tick(1.5);
  CHECK(near(ctx.cameraWorldPosition(), {0, 0, 7}));
  s->navigation()->setMove(0, 0, 0);
  ctx.postEvent(frame.get(), "scale", SFVec3f{3, 3, 3});
  s->tick(2);
  CHECK(ctx.boundNavigationInfo() == scaledNav.get());
  CHECK(near(ctx.cameraWorldPosition(), {0, 0, 10.5f}));
  s->navigation()->setMove(1, 0, 0);
  s->tick(2.5);
  CHECK(near(ctx.cameraWorldPosition(), {0, 0, 6}));
  s->navigation()->setMove(0, 0, 0);
  ctx.removeRootNode(s->scene(), frame.get());
  s->tick(3);
  CHECK(ctx.boundViewpoint() == s->scene().resolve("DefaultView").get());
  CHECK(ctx.boundNavigationInfo() == defaultNav.get());
  CHECK(near(ctx.cameraWorldPosition(), {0, 0, 10}));
}

TEST_CASE("Session navigation: switching WALK and FLY uses the rotated Viewpoint frame") {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo DEF='Nav' type='"WALK"' speed='2'/>
  <Transform rotation='0 0 1 1.5707963'>
    <Viewpoint position='0 3 5'/>
    <Transform translation='0 -0.5 0'><Shape><Box size='50 1 50'/></Shape></Transform>
  </Transform>
</Scene></X3D>)"), options);
  const auto nav = s->scene().resolve("Nav");
  REQUIRE(nav);
  auto &ctx = s->context();
  s->tick(0);
  for (int i = 1; i <= 20; ++i) s->tick(i * 0.05);
  CHECK(near(ctx.cameraWorldPosition(), {-1.6f, 0, 5}));

  ctx.postEvent(nav.get(), "type", x3d::core::MFString{"FLY"});
  s->tick(1.25);
  s->navigation()->setMove(0, 0, 1);
  s->tick(1.75);
  CHECK(near(ctx.cameraWorldPosition(), {-2.6f, 0, 5}));
  s->navigation()->setMove(0, 0, 0);
  s->tick(2);
  CHECK(near(ctx.cameraWorldPosition(), {-2.6f, 0, 5}));

  ctx.postEvent(nav.get(), "type", x3d::core::MFString{"WALK"});
  s->tick(2.25);
  for (int i = 1; i <= 20; ++i) s->tick(2.25 + i * 0.05);
  CHECK(near(ctx.cameraWorldPosition(), {-1.6f, 0, 5}));
}
