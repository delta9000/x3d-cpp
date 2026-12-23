// Viewpoint binds in a session: what the viewer-dependent nodes see of them.
#include <x3d/session.hpp>
#include "GeometryFields.hpp"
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

TEST_CASE("Session viewpoint bind: transition modes preserve roll and complete on time") {
  struct Case {
    const char *types;
    bool immediate;
  };
  for (const Case mode : {Case{"", false},
                         Case{"\"unexpected\"", false},
                         Case{"\"unexpected\" \"LINEAR\" \"TELEPORT\"", false},
                         Case{"\"ANIMATE\"", false},
                         Case{"\"unexpected\" \"TELEPORT\" \"LINEAR\"", true}}) {
    CAPTURE(std::string(mode.types));
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo DEF='Nav' transitionTime='2' transitionType=')") + mode.types + R"('/>
  <Viewpoint DEF='A'/>
  <Viewpoint DEF='B' orientation='0 0 1 1.57079633'/>
</Scene></X3D>)"), sdk::SessionOptions{});
    auto &ctx = s->context();
    const auto nav = s->scene().resolve("Nav");
    REQUIRE(nav);
    std::vector<double> completed;
    ctx.observe(nav.get(), "transitionComplete", [&](const auto &event) {
      if (std::any_cast<SFBool>(event.value)) completed.push_back(event.time);
    });
    s->tick(0);
    bindB(*s);
    s->tick(1);
    const SFVec3f upright{0, 1, 0};
    const SFVec3f rolled{-1, 0, 0};
    CHECK(near(ctx.cameraWorldUp(), mode.immediate ? rolled : upright));
    const std::vector<double> expected{mode.immediate ? 1.0 : 3.0};
    CHECK(completed == (mode.immediate ? expected : std::vector<double>{}));
    if (!mode.immediate) {
      CHECK(completed.empty());
      s->tick(2);
      const float diagonal = std::sqrt(0.5f);
      CHECK(near(ctx.cameraWorldUp(), {-diagonal, diagonal, 0}));
      CHECK(completed.empty());
    }
    s->tick(3);
    CHECK(near(ctx.cameraWorldUp(), rolled));
    CHECK(completed == expected);
    s->tick(4);
    CHECK(completed == expected);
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
  options.scripts.worldUrl = "https://example.test/main.x3d#InlineView";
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

TEST_CASE("Session viewpoint bind: the world URL selects the initial Viewpoint") {
  for (const std::string fragment : {"#Named", "#N%61med", "#Absent", "#NotAViewpoint", "#N%zzmed", "#"}) {
    CAPTURE(fragment);
    sdk::SessionOptions options;
    options.scripts.worldUrl = "https://example.test/world.x3d?version=2" + fragment;
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo DEF='DefaultNav'/>
  <Viewpoint DEF='First' position='0 0 10'/>
  <Viewpoint DEF='Named' position='0 0 30' jump='false'>
    <NavigationInfo DEF='NamedNav' containerField='navigationInfo' type='"NONE"'/>
  </Viewpoint>
  <Group DEF='NotAViewpoint'/>
</Scene></X3D>)"), options);
    const bool named = fragment == "#Named" || fragment == "#N%61med";
    const auto first = s->scene().resolve("First");
    const auto chosen = s->scene().resolve(named ? "Named" : "First");
    const auto nav = s->scene().resolve(named ? "NamedNav" : "DefaultNav");
    REQUIRE(first);
    REQUIRE(chosen);
    REQUIRE(nav);
    CHECK(s->context().boundViewpoint() == chosen.get());
    CHECK(s->context().boundNavigationInfo() == nav.get());
    CHECK(s->context().cameraWorldPosition().z == doctest::Approx(named ? 30 : 10));
    CHECK(x3d::runtime::geombounds::getField<bool>(*first, "isBound", false) == !named);
    CHECK(x3d::runtime::geombounds::getField<bool>(*chosen, "isBound", false));
    if (named) {
      s->context().postEvent(chosen.get(), "set_bind", SFBool{false});
      s->tick(1);
      CHECK(s->context().boundViewpoint() == nullptr);
    }
  }
}

TEST_CASE("Session viewpoint list keeps delayed Inline and PROTO entries in scene order") {
  using x3d::core::MFString;
  sdk::SessionOptions options;
  options.inlineResolver = [](const MFString &urls, const std::string &) {
    auto child = sdk::parseDocument(std::string(R"(<X3D profile='Full' version='4.0'><Scene>
      <Group><Viewpoint description=')") + urls.front() + R"('/></Group>
    </Scene></X3D>)");
    return std::make_shared<x3d::runtime::Scene>(std::move(child.scene));
  };
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <ProtoDeclare name='Camera'><ProtoBody>
    <Viewpoint description='proto'/><Viewpoint description='peer'/>
  </ProtoBody></ProtoDeclare>
  <Viewpoint description='start'/>
  <Inline DEF='Earlier' load='false' url='"earlier.x3d"'/>
  <ProtoInstance name='Camera'/>
  <Inline DEF='Later' load='false' url='"later.x3d"'/>
  <Viewpoint description='end'/>
</Scene></X3D>)"), options);
  auto &ctx = s->context();
  const auto earlier = s->scene().resolve("Earlier");
  const auto later = s->scene().resolve("Later");
  REQUIRE(earlier);
  REQUIRE(later);
  const auto descriptions = [&] {
    std::vector<std::string> names;
    for (const auto &view : ctx.viewpoints()) names.push_back(view.description);
    return names;
  };
  s->tick(0);
  const auto *firstBound = ctx.boundViewpoint();
  CHECK(descriptions() == std::vector<std::string>{"start", "proto", "peer", "end"});
  ctx.postEvent(later.get(), "load", SFBool{true});
  s->tick(1);
  CHECK(descriptions() == std::vector<std::string>{"start", "proto", "peer", "later.x3d", "end"});
  ctx.postEvent(earlier.get(), "load", SFBool{true});
  s->tick(2);
  CHECK(descriptions() == std::vector<std::string>{"start", "earlier.x3d", "proto", "peer", "later.x3d", "end"});
  ctx.postEvent(later.get(), "load", SFBool{false});
  s->tick(3);
  CHECK(descriptions() == std::vector<std::string>{"start", "earlier.x3d", "proto", "peer", "end"});
  CHECK(ctx.boundViewpoint() == firstBound);
}

TEST_CASE("Session viewpoint list keeps secondary PROTO entries in their layer and group") {
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <ProtoDeclare name='Cameras'><ProtoBody>
    <Viewpoint description='primary'/><Viewpoint description='peer'/>
  </ProtoBody></ProtoDeclare>
  <Viewpoint description='base'/>
  <LayerSet activeLayer='1' order='0 1'><Layer DEF='Overlay'>
    <Viewpoint description='start'/>
    <ViewpointGroup DEF='Group' displayed='false' description='hidden'>
      <ProtoInstance DEF='Placed' name='Cameras'/>
    </ViewpointGroup>
    <Viewpoint description='end'/>
  </Layer></LayerSet>
</Scene></X3D>)"));
  auto &ctx = session->context();
  const auto layer = session->scene().resolve("Overlay");
  const auto group = session->scene().resolve("Group");
  REQUIRE(layer);
  REQUIRE(group);
  session->tick(0);
  const auto base = ctx.viewpoints(nullptr);
  REQUIRE(base.size() == 1);
  CHECK(base.front().description == "base");
  const auto overlay = ctx.viewpoints(layer.get());
  REQUIRE(overlay.size() == 4);
  CHECK(overlay[0].description == "start");
  CHECK(overlay[1].description == "primary");
  CHECK(overlay[2].description == "peer");
  CHECK(overlay[3].description == "end");
  REQUIRE(overlay[2].groups.size() == 1);
  CHECK(overlay[2].groups.front().node == group.get());
  CHECK(overlay[2].usable);
  CHECK_FALSE(overlay[2].listed);

  ctx.postEvent(layer.get(), "removeChildren", x3d::core::MFNode{group});
  session->tick(1);
  CHECK(ctx.viewpoints(layer.get()).size() == 2);
  CHECK(ctx.viewpoints(nullptr).size() == 1);
}

TEST_CASE("Session viewpoint bind: Inline retirement routes unbind and interrupts an in-flight transition") {
  x3d::runtime::InlineResolver resolver = [](const x3d::core::MFString &, const std::string &) {
    auto child = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
      <Viewpoint DEF='Away' position='0 0 50'/><EXPORT localDEF='Away'/>
    </Scene></X3D>)");
    return std::make_shared<x3d::runtime::Scene>(std::move(child.scene));
  };
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <NavigationInfo DEF='Nav' transitionTime='4'/>
    <Viewpoint DEF='Home' position='0 0 10'/>
    <Inline DEF='Library' url='"library.x3d"'/><IMPORT inlineDEF='Library' importedDEF='Away'/>
    <BooleanFilter DEF='Control'/><BooleanFilter DEF='AwayEvents'/>
    <ROUTE fromNode='Away' fromField='isBound' toNode='AwayEvents' toField='set_boolean'/>
    <ROUTE fromNode='Control' fromField='inputNegate' toNode='Library' toField='load'/>
    <ProximitySensor DEF='HomeVolume' center='0 0 10' size='4 4 4'/>
    <ProximitySensor DEF='AwayVolume' center='0 0 50' size='4 4 4'/>
  </Scene></X3D>)", x3d::codec::Encoding::XML, "", x3d::codec::localFileProtoResolver, resolver);
  sdk::SessionOptions options;
  options.inlineResolver = resolver;
  auto s = sdk::RuntimeSession::create(std::move(doc), options);
  auto &ctx = s->context();
  const auto home = s->scene().resolve("Home");
  auto away = s->scene().resolve("Away");
  const auto control = s->scene().resolve("Control");
  const auto nav = s->scene().resolve("Nav");
  const auto awayVolume = s->scene().resolve("AwayVolume");
  REQUIRE(home);
  REQUIRE(away);
  REQUIRE(control);
  REQUIRE(nav);
  REQUIRE(awayVolume);
  const auto awayEvents = s->scene().resolve("AwayEvents");
  REQUIRE(awayEvents);
  std::vector<double> completed;
  std::vector<double> homeBindings;
  std::vector<double> awayBindings;
  std::vector<double> restored;
  std::vector<double> awayUnbound;
  std::vector<std::pair<double, bool>> routed;
  ctx.addNodeFieldWriteListener(awayEvents.get(), [&](const auto &event) {
    if (event.field == "set_boolean")
      routed.emplace_back(event.time, std::any_cast<SFBool>(event.value));
  });
  ctx.observe(nav.get(), "transitionComplete", [&](const auto &event) { completed.push_back(event.time); });
  ctx.observe(home.get(), "isBound", [&](const auto &event) {
    if (std::any_cast<SFBool>(event.value)) restored.push_back(event.time);
    else homeBindings.push_back(event.time);
  });
  ctx.observe(away.get(), "isBound", [&](const auto &event) {
    if (std::any_cast<SFBool>(event.value)) awayBindings.push_back(event.time);
    else awayUnbound.push_back(event.time);
  });
  int awayEntries = 0;
  ctx.observe(awayVolume.get(), "enterTime", [&](const auto &) { ++awayEntries; });
  s->tick(0);
  // The read's bind of Home sends its event before the first tick's timestamp.
  REQUIRE(restored.size() == 1);
  CHECK(restored.front() < 0);
  restored.clear();
  ctx.postEvent(away.get(), "set_bind", SFBool{true});
  s->tick(1);
  CHECK(homeBindings == std::vector<double>{1});
  CHECK(awayBindings == homeBindings);
  CHECK((routed == std::vector<std::pair<double, bool>>{{1, true}}));
  s->tick(2);
  CHECK(ctx.cameraWorldPosition().z == doctest::Approx(20));

  bool replaced = false;
  const std::weak_ptr<x3d::nodes::X3DNode> oldNode = away;
  SUBCASE("routed load FALSE") {
    ctx.postEvent(control.get(), "set_boolean", SFBool{true});
    s->tick(2.25);
    CHECK_FALSE(s->scene().resolve("Away"));
  }
  SUBCASE("no caller holds the departing source") {
    away.reset();
    ctx.postEvent(control.get(), "set_boolean", SFBool{true});
    s->tick(2.25);
    CHECK(oldNode.expired());
  }
  SUBCASE("URL replacement") {
    const auto library = s->scene().resolve("Library");
    REQUIRE(library);
    ctx.postEvent(library.get(), "url", x3d::core::MFString{"replacement.x3d"});
    s->tick(2.25);
    replaced = true;
    const auto replacement = s->scene().resolve("Away");
    REQUIRE(replacement);
    CHECK(replacement != away);
    CHECK_FALSE(ctx.graph().sinks({replacement.get(), "isBound"}).empty());
  }
  CHECK(ctx.boundViewpoint() == home.get());
  CHECK(restored == std::vector<double>{2.25});
  CHECK(awayUnbound == restored);
  CHECK((routed == std::vector<std::pair<double, bool>>{{1, true}, {2.25, false}}));
  if (away) {
    CHECK(ctx.graph().sinks({away.get(), "isBound"}).empty());
    CHECK_FALSE(x3d::runtime::geombounds::getField<bool>(*away, "isBound", true));
    CHECK(x3d::runtime::geombounds::getField<double>(*away, "bindTime", -1) == doctest::Approx(2.25));
  }
  s->tick(5);
  CHECK(completed.empty());
  s->tick(6.25);
  CHECK(ctx.cameraWorldPosition().z == doctest::Approx(10));
  CHECK(completed == std::vector<double>{6.25});
  CHECK(awayEntries == 0);
  if (replaced) {
    const auto replacement = s->scene().resolve("Away");
    REQUIRE(replacement);
    ctx.postEvent(replacement.get(), "set_bind", SFBool{true});
    s->tick(7);
    CHECK(ctx.boundViewpoint() == replacement.get());
    CHECK((routed == std::vector<std::pair<double, bool>>{{1, true}, {2.25, false}, {7, true}}));
  }
}

TEST_CASE("Session viewpoint bind: pop uses current jump fields and stored offsets") {
  for (const bool departingJump : {false, true}) {
    for (const bool resumedJump : {false, true}) {
      for (const bool retain : {false, true}) {
        CAPTURE(departingJump);
        CAPTURE(resumedJump);
        CAPTURE(retain);
        auto s = twoViews("transitionType='\"TELEPORT\"'", departingJump ? "false" : "true");
        auto &ctx = s->context();
        const auto a = s->scene().resolve("A");
        const auto b = s->scene().resolve("B");
        REQUIRE(a);
        REQUIRE(b);
        using x3d::runtime::Mat4;
        ctx.setViewpointOffset(a.get(), {Mat4::translation(SFVec3f{0, 0, -3}) *
            Mat4::rotation(x3d::core::SFRotation{0, 1, 0, 0.35f})});
        s->tick(0);
        const SFVec3f front{0, 0, -1};
        const auto storedDirection = ctx.viewMatrix().inverse().transformDirection(front);
        bindB(*s);
        s->tick(1);
        REQUIRE(ctx.boundViewpoint() == b.get());
        ctx.setViewpointOffset(b.get(), {Mat4::translation(SFVec3f{0, -2, 5}) *
            Mat4::rotation(x3d::core::SFRotation{1, 0, 0, -0.4f})});
        s->tick(2);
        REQUIRE(near(ctx.cameraWorldPosition(), {8, -2, 15}));
        const auto departingDirection = ctx.viewMatrix().inverse().transformDirection(front);

        ctx.postEvent(a.get(), "jump", SFBool{resumedJump});
        ctx.postEvent(a.get(), "retainUserOffsets", SFBool{retain});
        ctx.postEvent(b.get(), "jump", SFBool{departingJump});
        ctx.postEvent(b.get(), "set_bind", SFBool{false});
        ctx.postEvent(a.get(), "jump", SFBool{!resumedJump});
        ctx.postEvent(b.get(), "jump", SFBool{!departingJump});
        s->tick(3);
        CHECK(ctx.boundViewpoint() == a.get());
        const bool restore = departingJump && resumedJump;
        const SFVec3f expected = restore ? SFVec3f{0, 0, 7} : SFVec3f{8, -2, 15};
        CHECK(near(ctx.cameraWorldPosition(), expected));
        CHECK(near(ctx.viewMatrix().inverse().transformDirection(front),
                   restore ? storedDirection : departingDirection));
      }
    }
  }
}

TEST_CASE("Session viewpoint bind: removing a jump FALSE Viewpoint preserves the pose") {
  auto s = twoViews("transitionType='\"TELEPORT\"'", "false");
  auto &ctx = s->context();
  const auto a = s->scene().resolve("A");
  const auto b = s->scene().resolve("B");
  REQUIRE(a);
  REQUIRE(b);
  s->tick(0);
  bindB(*s);
  s->tick(1);
  REQUIRE(ctx.boundViewpoint() == b.get());
  ctx.setViewpointOffset(b.get(), {x3d::runtime::Mat4::translation(SFVec3f{1, 2, 3})});
  s->tick(2);
  const auto before = ctx.cameraWorldPosition();
  ctx.removeRootNode(s->scene(), b.get());
  s->tick(3);
  CHECK(ctx.boundViewpoint() == a.get());
  CHECK(near(ctx.cameraWorldPosition(), before));
}
