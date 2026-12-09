// Viewpoint binds in a session: what the viewer-dependent nodes see of them.
#include <x3d/sdk.hpp>
#include "doctest/doctest.h"

#include <any>
#include <cmath>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::SFBool;
using x3d::core::SFVec3f;

namespace {

// Viewpoint A at z = 10 is bound first; B at x = 8 waits.
std::unique_ptr<sdk::RuntimeSession> twoViews(const char *transition, const char *jump) {
  return sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"EXAMINE" "ANY"' )") + transition + R"(/>
  <Viewpoint DEF='A' position='0 0 10'/>
  <Viewpoint DEF='B' position='8 0 10' jump=')" + jump + R"('/>
  <ProximitySensor DEF='P' size='10000 10000 10000'/>
</Scene></X3D>)"), sdk::SessionOptions{});
}

// The position_changed values the sensor sent, with the tick of each.
struct Positions {
  std::vector<std::pair<int, SFVec3f>> sent;
  int tick = 0;
  explicit Positions(sdk::RuntimeSession &s) {
    s.context().addDeliveryTap([this, &s](const auto &addr, const std::any &value, bool) {
      if (addr.node == s.scene().resolve("P").get() && addr.field == "position_changed")
        sent.emplace_back(tick, std::any_cast<SFVec3f>(value));
    });
  }
};

bool near(const SFVec3f &a, const SFVec3f &b) {
  return std::fabs(a.x - b.x) < 1e-4f && std::fabs(a.y - b.y) < 1e-4f &&
         std::fabs(a.z - b.z) < 1e-4f;
}

void bindB(sdk::RuntimeSession &s) {
  s.context().postEvent(s.scene().resolve("B").get(), "set_bind", std::any(SFBool{true}));
}

} // namespace

TEST_CASE("Session viewpoint bind: jump FALSE leaves the view where it was") {
  // §23.3.1: with jump FALSE the view does not move. The sensors used to see
  // B's authored pose for one tick before the bind rules ran.
  auto s = twoViews("transitionType='\"TELEPORT\"'", "false");
  Positions p(*s);
  s->tick(0);
  bindB(*s);
  for (p.tick = 1; p.tick <= 3; ++p.tick) s->tick(p.tick * 0.125);
  REQUIRE(p.sent.size() == 1);
  CHECK(near(p.sent[0].second, {0, 0, 10}));
}

TEST_CASE("Session viewpoint bind: a LINEAR transition moves in proportion from the bind") {
  // §23.4.4: the transition starts when the viewpoint is bound and lasts
  // transitionTime. It used to start a tick late, after a one-tick flash to
  // B's authored pose in the bind tick.
  auto s = twoViews("transitionType='\"LINEAR\"' transitionTime='0.5'", "true");
  Positions p(*s);
  s->tick(0);
  bindB(*s);
  for (p.tick = 1; p.tick <= 6; ++p.tick) s->tick(p.tick * 0.125);
  std::vector<std::pair<int, SFVec3f>> moves(p.sent.begin() + 1, p.sent.end());
  // Bound at tick 1 (t = 0.125): a quarter of the way per 1/8 s, there at tick 5.
  REQUIRE(moves.size() == 4);
  for (int i = 0; i < 4; ++i) {
    CHECK(moves[static_cast<std::size_t>(i)].first == i + 2);
    CHECK(near(moves[static_cast<std::size_t>(i)].second, {2.0f * static_cast<float>(i + 1), 0, 10}));
  }
}

TEST_CASE("Session viewpoint bind: eager Inline bindables are excluded from startup stacks") {
  x3d::runtime::InlineResolver resolver = [](const x3d::core::MFString &, const std::string &) {
    auto child = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
      <Viewpoint DEF='InlineView' position='0 0 80'/>
      <NavigationInfo DEF='InlineNav' type='"NONE"'/>
      <Fog/><Background/>
      <EXPORT localDEF='InlineView'/>
    </Scene></X3D>)");
    return std::make_shared<x3d::runtime::Scene>(std::move(child.scene));
  };
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Inline DEF='Library' url='"library.x3d"'/>
    <ProtoDeclare name='LocalCamera'><ProtoBody><Viewpoint position='0 0 10'/></ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='LocalView' name='LocalCamera'/>
    <NavigationInfo DEF='LocalNav' transitionType='"TELEPORT"'/>
    <Fog DEF='LocalFog'/><Background DEF='LocalBackground'/>
    <IMPORT inlineDEF='Library' importedDEF='InlineView'/>
  </Scene></X3D>)", x3d::codec::Encoding::XML, "", x3d::codec::localFileProtoResolver, resolver);
  sdk::SessionOptions options;
  options.inlineResolver = resolver;
  auto s = sdk::RuntimeSession::create(std::move(doc), options);
  const auto local = s->scene().resolve("LocalView");
  const auto nav = s->scene().resolve("LocalNav");
  const auto included = s->scene().resolve("InlineView");
  const auto inl = s->scene().resolve("Library");
  REQUIRE(local);
  REQUIRE(nav);
  REQUIRE(included);
  REQUIRE(inl);
  CHECK(s->context().boundViewpoint() == local.get());
  CHECK(s->context().boundNavigationInfo() == nav.get());
  CHECK(s->context().boundFog() == s->scene().resolve("LocalFog").get());
  CHECK(s->context().boundBackground() == s->scene().resolve("LocalBackground").get());
  for (const char *name : {"LocalView", "LocalNav", "LocalFog", "LocalBackground"}) {
    const auto node = s->scene().resolve(name);
    REQUIRE(node);
    CHECK(x3d::runtime::geombounds::getField<bool>(*node, "isBound", false));
  }
  s->tick(0);
  s->context().postEvent(included.get(), "set_bind", SFBool{true});
  s->tick(1);
  CHECK(s->context().boundViewpoint() == included.get());
  s->context().postEvent(inl.get(), "load", SFBool{false});
  s->tick(2);
  CHECK(s->context().boundViewpoint() == local.get());
}
