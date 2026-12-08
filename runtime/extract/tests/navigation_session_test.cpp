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
