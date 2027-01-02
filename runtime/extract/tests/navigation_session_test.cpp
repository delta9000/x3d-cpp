// SDK navigation in a session: what the viewer-dependent nodes see of it.
#include <x3d/session.hpp>
#include "GeometryFields.hpp"
#include "NavigationSystem.hpp"
#include "CameraFit.hpp"
#include "Vec3.hpp"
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

SFVec3f cameraDirection(const sdk::RuntimeSession &session) {
  return x3d::runtime::vec3::normalize(session.context().cameraPose().transformDirection({0, 0, -1}));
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

TEST_CASE("Session sensors: overlapping proximity, collision and visibility report independently") {
  // §22.2: disabling any one mechanism leaves the other two event streams
  // unchanged. Keep the viewer stationary and change each tested region.
  for (const std::string disabled : {"", "P", "C", "V"}) {
    CAPTURE(disabled);
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <Viewpoint position='0 0 1.1'/><NavigationInfo type='"NONE"'/>
  <ProximitySensor DEF='P' size='2 2 2' center='0 0 1'/>
  <Collision DEF='C'><Shape><Box DEF='B' size='1 1 1'/></Shape></Collision>
  <VisibilitySensor DEF='V' size='2 2 2'/>
</Scene></X3D>)"), options);
    const auto proximity = s->scene().resolve("P");
    const auto collision = s->scene().resolve("C");
    const auto visibility = s->scene().resolve("V");
    const auto box = s->scene().resolve("B");
    auto &ctx = s->context();
    if (!disabled.empty())
      ctx.postEvent(s->scene().resolve(disabled).get(), "enabled", false);

    using Edge = std::pair<double, bool>;
    std::vector<Edge> proximityEdges, collisionEdges, visibilityEdges;
    const auto observe = [&](auto *node, auto &edges) {
      ctx.observe(node, "isActive", [&edges](const auto &event) {
        edges.emplace_back(event.time, std::any_cast<bool>(event.value));
      });
    };
    observe(proximity.get(), proximityEdges);
    observe(collision.get(), collisionEdges);
    observe(visibility.get(), visibilityEdges);

    s->tick(0);
    ctx.postEvent(proximity.get(), "center", SFVec3f{10, 0, 1});
    s->tick(1);
    ctx.postEvent(box.get(), "size", SFVec3f{2, 2, 2});
    s->tick(2);
    ctx.postEvent(visibility.get(), "center", SFVec3f{0, 0, 10});
    s->tick(3);
    ctx.postEvent(box.get(), "size", SFVec3f{1, 1, 1});
    s->tick(4);

    CHECK(proximityEdges == (disabled == "P" ? std::vector<Edge>{} : std::vector<Edge>{{0, true}, {1, false}}));
    CHECK(collisionEdges == (disabled == "C" ? std::vector<Edge>{} : std::vector<Edge>{{2, true}, {4, false}}));
    CHECK(visibilityEdges == (disabled == "V" ? std::vector<Edge>{} : std::vector<Edge>{{0, true}, {3, false}}));
  }
}

TEST_CASE("Session navigation: a viewpoint jump adjusts an occupied destination only") {
  using x3d::core::SFBool;
  for (const bool occupied : {true, false}) {
    CAPTURE(occupied);
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    const auto z = occupied ? "0" : "-5";
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"FLY"' transitionType='"TELEPORT"'/>
  <Viewpoint position='0 0 5'/>
  <Viewpoint DEF='Destination' position='0 0 )") + z + R"('/>
  <Collision DEF='Landing'><Shape containerField='proxy'><Box size='2 2 2'/></Shape></Collision>
  <Transform translation='0 0 3'>
    <Collision DEF='Intermediate'><Shape><Box size='4 4 1'/></Shape></Collision>
  </Transform>
  <ProximitySensor DEF='P' size='100 100 100'/>
</Scene></X3D>)"), options);
    auto &ctx = s->context();
    const auto destination = s->scene().resolve("Destination");
    std::vector<double> contacts, intermediateContacts;
    ctx.observe(s->scene().resolve("Landing").get(), "collideTime",
                [&](const auto &event) { contacts.push_back(event.time); });
    ctx.observe(s->scene().resolve("Intermediate").get(), "collideTime",
                [&](const auto &event) { intermediateContacts.push_back(event.time); });
    Positions positions(*s);
    s->tick(0);
    REQUIRE(positions.sent.size() == 1);
    ctx.postEvent(destination.get(), "set_bind", SFBool{true});
    s->tick(0.5);
    REQUIRE(ctx.boundViewpoint() == destination.get());
    REQUIRE(positions.sent.size() == 2);
    CHECK(near(positions.sent.back(), {0, 0, occupied ? 1.25f : -5.0f}));
    CHECK(contacts == (occupied ? std::vector<double>{0.5} : std::vector<double>{}));
    CHECK(intermediateContacts.empty());
    s->tick(1);
    CHECK(positions.sent.size() == 2);
  }
}

TEST_CASE("Session navigation: a bind keeps the authored pose in modes that pass through geometry") {
  using x3d::core::SFBool;
  for (const std::string type : {"NONE", "ANY", "EXAMINE", "EXPLORE", "LOOKAT"}) {
    CAPTURE(type);
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><NavigationInfo type='\"" + type + R"("'/>
  <Viewpoint position='0 0 0'/>
  <Viewpoint DEF='Destination' position='0 0 -0.5' jump='true'/>
  <Shape><Box size='2 2 2'/></Shape>
</Scene></X3D>)"), options);
    auto &ctx = s->context();
    s->tick(0);
    CHECK(near(ctx.cameraWorldPosition(), {0, 0, 0}));
    ctx.postEvent(s->scene().resolve("Destination").get(), "set_bind", SFBool{true});
    for (const double t : {1.0, 2.0, 3.0}) s->tick(t);
    CHECK(near(ctx.cameraWorldPosition(), {0, 0, -0.5f}));
  }
}

TEST_CASE("Session navigation: animated and initial viewpoint binds adjust their destinations") {
  using x3d::core::SFBool;
  for (const bool animated : {false, true}) {
    CAPTURE(animated);
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    const auto start = animated ? "5" : "0";
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"FLY"' transitionType='"LINEAR"' transitionTime='0.5'/>
  <Viewpoint position='0 0 )") + start + R"('/>
  <Viewpoint DEF='Destination' position='0 0 0'/>
  <Collision DEF='Landing'><Shape><Box size='2 2 2'/></Shape></Collision>
  <ProximitySensor DEF='P' size='100 100 100'/>
</Scene></X3D>)"), options);
    auto &ctx = s->context();
    Positions positions(*s);
    std::vector<double> contacts;
    ctx.observe(s->scene().resolve("Landing").get(), "collideTime",
                [&](const auto &event) { contacts.push_back(event.time); });
    s->tick(0);
    REQUIRE(positions.sent.size() == 1);
    if (animated) {
      ctx.postEvent(s->scene().resolve("Destination").get(), "set_bind", SFBool{true});
      s->tick(0.5);
      s->tick(0.75);
      CHECK(near(positions.sent.back(), {0, 0, 2.5f}));
      s->tick(1);
      CHECK(near(positions.sent.back(), {0, 0, 1.25f}));
      CHECK(contacts == std::vector<double>{1.0});
    } else {
      CHECK(near(positions.sent.back(), {0, 1.25f, 0}));
      CHECK(contacts == std::vector<double>{0.0});
    }
  }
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

TEST_CASE("Session navigation: viewAll fits the clip planes and suspends sensing while framing") {
  using x3d::core::SFBool;
  for (const std::string type : {"Viewpoint", "OrthoViewpoint"}) {
    for (const bool adjustNear : {false, true}) {
      CAPTURE(type);
      CAPTURE(adjustNear);
      const std::string planes = adjustNear ? "nearDistance='20' farDistance='100'"
                                            : "nearDistance='0.01' farDistance='2'";
      sdk::SessionOptions options;
      options.interaction.navigation = true;
      auto s = sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"EXAMINE"' avatarSize='5 1.6 0.75'/>
  <Collision DEF='Solid'><Shape><Box/></Shape></Collision>
  <ProximitySensor DEF='P' size='100 100 100'/>
  <)") + type + " DEF='V' position='0 0 30' " + planes + "/></Scene></X3D>"), options);
      auto &ctx = s->context();
      const auto vp = s->scene().resolve("V");
      const auto solid = s->scene().resolve("Solid");
      REQUIRE(vp);
      REQUIRE(solid);
      Positions positions(*s);
      std::vector<double> collisions;
      ctx.observe(solid.get(), "collideTime", [&](const auto &event) { collisions.push_back(event.time); });
      s->tick(0);
      REQUIRE(positions.sent.size() == 1);
      const auto original = s->extractor().camera();
      ctx.postEvent(vp.get(), "viewAll", SFBool{true});
      s->tick(1);
      const auto framed = s->extractor().camera();
      const float frontDepth = -framed.viewMatrix.transformPoint({0, 0, 1}).z;
      const float backDepth = -framed.viewMatrix.transformPoint({0, 0, -1}).z;
      CHECK(framed.nearPlane < frontDepth);
      CHECK(framed.farPlane > backDepth);
      if (adjustNear) CHECK(framed.farPlane == original.farPlane);
      else CHECK(framed.nearPlane == original.nearPlane);
      CHECK(positions.sent.size() == 1);
      CHECK(collisions.empty());

      ctx.postEvent(vp.get(), "viewAll", SFBool{false});
      s->tick(2);
      const auto cleared = s->extractor().camera();
      CHECK(framed.sameValue(cleared));
      CHECK(positions.sent.size() == 2);
      CHECK(collisions == std::vector<double>{2});
    }
  }
}

TEST_CASE("Session navigation: viewAll frames the points that faces use") {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  const auto framed = [&](const std::string &extra, const std::string &laterIndex) {
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><Viewpoint viewAll='true'/><Shape>"
        "<IndexedFaceSet DEF='F' coordIndex='0 1 2 3 -1'><Coordinate point='0 0 0 1 0 0 1 1 0 0 1 0 " + extra +
        "'/></IndexedFaceSet></Shape></Scene></X3D>"), options);
    s->tick(0);
    if (!laterIndex.empty()) {
      CHECK(s->context().localBounds(s->scene().resolve("F").get()).max == x3d::core::SFVec3f{1, 1, 0});
      s->context().postEvent(s->scene().resolve("F").get(), "set_coordIndex", x3d::core::MFInt32{0, 1, 2, 4, -1});
      s->tick(1);
      CHECK(s->context().localBounds(s->scene().resolve("F").get()).max == x3d::core::SFVec3f{1000, 1000, 1000});
    }
    return s->context().cameraPose().transformPoint({0, 0, 0});
  };
  const auto alone = framed("", "");
  CHECK(near(alone, {0.5f, 0.5f, alone.z}));
  CHECK(alone.z < 3);
  CHECK(near(framed("1000 1000 1000", ""), alone));
  framed("1000 1000 1000", "now used");
}

TEST_CASE("Session navigation: viewAll keeps the near plane of a GeoViewpoint in front of the box") {
  // The avatar, and with it the near plane, grows with the eye's elevation
  // (ADR-0054). Framing lifts the eye from 20 m to about 2,000 m.
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"EXAMINE"'/>
  <GeoViewpoint position='0 0 20' viewAll='true'><GeoOrigin containerField='geoOrigin' geoCoords='0 0 0'/></GeoViewpoint>
  <Transform translation='2000 0 0'><Shape><Box/></Shape></Transform>
</Scene></X3D>)"), options);
  for (const double now : {0.0, 1.0, 2.0}) {
    s->tick(now);
    const auto camera = s->extractor().camera();
    const float depth = -camera.viewMatrix.transformPoint({2000, 0, 0}).z;
    CHECK(camera.nearPlane < depth - 1);
    CHECK(camera.farPlane > depth + 1);
  }
}

TEST_CASE("Session navigation: binding a viewAll Viewpoint keeps the framed pose") {
  using x3d::core::SFBool;
  using x3d::core::SFRotation;
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo transitionType='"LINEAR"' transitionTime='4'/>
  <Viewpoint DEF='A' position='0 0 30'/>
  <Viewpoint DEF='B' position='0 0 50' orientation='0 0 1 0.5' viewAll='true'/>
  <Transform translation='7 0 0'><Shape><Box/></Shape></Transform>
</Scene></X3D>)"), options);
  auto &ctx = s->context();
  const auto b = s->scene().resolve("B");
  REQUIRE(b);
  s->tick(0);
  ctx.postEvent(b.get(), "set_bind", SFBool{true});
  s->tick(1);
  CHECK(ctx.boundViewpoint() == b.get());
  const auto framed = ctx.cameraWorldPosition();
  CHECK(framed.x == doctest::Approx(7));
  CHECK(framed.z < 10);
  CHECK(x3d::runtime::geombounds::getField<SFRotation>(*b, "orientation", {}).angle ==
        doctest::Approx(0));
  s->tick(2);
  CHECK(near(ctx.cameraWorldPosition(), framed));
  s->tick(5);
  CHECK(near(ctx.cameraWorldPosition(), framed));
}

TEST_CASE("Session navigation: viewAll frames the currently visible placements") {
  using x3d::core::MFInt32;
  using x3d::core::SFBool;
  using x3d::core::SFInt32;
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo transitionType='"TELEPORT"'/>
  <Viewpoint DEF='V' position='0 0 30'/>
  <Shape DEF='Shared'><Box/></Shape>
  <Transform DEF='SharedPlacement' translation='10 0 0'><Shape USE='Shared'/></Transform>
  <Switch DEF='Choice' whichChoice='-1'>
    <Transform translation='200 0 0'><Shape USE='Shared'/></Transform>
  </Switch>
  <Group visible='false'>
    <Transform translation='400 0 0'><Shape USE='Shared'/></Transform>
  </Group>
  <LOD range='10000'>
    <Group/>
    <Transform translation='500 0 0'><Shape USE='Shared'/></Transform>
  </LOD>
  <Transform translation='600 0 0' scale='0 1 1'><Shape USE='Shared'/></Transform>
  <LayerSet DEF='Layers' order='0 1 2' activeLayer='0'>
    <Layer DEF='Included'>
      <Transform translation='30 0 0'><Shape USE='Shared'/></Transform>
    </Layer>
    <Layer DEF='Hidden' visible='false'>
      <Transform translation='800 0 0'><Shape USE='Shared'/></Transform>
    </Layer>
    <Layer>
      <Transform translation='1000 0 0'><Shape USE='Shared'/></Transform>
    </Layer>
  </LayerSet>
</Scene></X3D>)"), options);
  auto &ctx = s->context();
  const auto vp = s->scene().resolve("V");
  const auto choice = s->scene().resolve("Choice");
  const auto hidden = s->scene().resolve("Hidden");
  const auto layers = s->scene().resolve("Layers");
  const auto sharedPlacement = s->scene().resolve("SharedPlacement");
  REQUIRE(vp);
  REQUIRE(choice);
  REQUIRE(hidden);
  REQUIRE(layers);
  REQUIRE(sharedPlacement);
  s->tick(0);

  const auto checkCenter = [&](float expected) {
    const auto center = x3d::runtime::geombounds::getField<SFVec3f>(*vp, "centerOfRotation", {});
    CHECK(center.x == doctest::Approx(expected));
    CHECK(ctx.cameraWorldPosition().x == doctest::Approx(expected));
  };
  ctx.postEvent(vp.get(), "viewAll", SFBool{true});
  s->tick(1);
  checkCenter(15);

  using Ingress = std::vector<x3d::runtime::X3DExecutionContext::RetainedInput>;
  // SDK retained ingress applies these edits before navigation in this tick.
  s->navigation()->viewAll();
  s->tick(2, Ingress{
      {{layers.get(), "order"}, MFInt32{0, 2}},
      {{sharedPlacement.get(), "translation"}, SFVec3f{20, 0, 0}},
      {{vp.get(), "viewAll"}, SFBool{false}},
  });
  checkCenter(10);

  ctx.postEvent(choice.get(), "whichChoice", SFInt32{0});
  ctx.postEvent(vp.get(), "viewAll", SFBool{true});
  s->tick(3);
  checkCenter(100);

  s->navigation()->viewAll();
  s->tick(4, Ingress{{{hidden.get(), "visible"}, SFBool{true}}});
  checkCenter(400);
}

TEST_CASE("Session navigation: viewAll fits the whole scene in the Viewpoint parent frame") {
  for (const std::string type : {"Viewpoint", "OrthoViewpoint"}) {
    CAPTURE(type);
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <Transform scale='4 0.5 1'><)") + type + R"( viewAll='true'/></Transform>
  <Shape><Box size='8 10 4'/></Shape>
</Scene></X3D>)"), options);
    s->tick(0);
    const auto camera = s->extractor().camera();
    for (const float aspect : {2.0f, 0.5f}) {
      const auto clip = x3d::runtime::extract::projection(camera, aspect) * camera.viewMatrix;
      for (const float x : {-4.0f, 4.0f})
        for (const float y : {-5.0f, 5.0f})
          for (const float z : {-2.0f, 2.0f}) {
            const auto p = clip.transformPoint({x, y, z});
            const float w = clip.m[3] * x + clip.m[7] * y + clip.m[11] * z + clip.m[15];
            CHECK(w > 0);
            CHECK(std::fabs(p.x) <= w);
            CHECK(std::fabs(p.y) <= w);
            CHECK(std::fabs(p.z) <= w);
          }
    }
  }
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

TEST_CASE("Session navigation: steering follows a live viewpoint orientation in WALK and FLY") {
  using x3d::core::SFRotation;
  using x3d::runtime::Mat4;
  for (const std::string mode : {"WALK", "FLY"}) {
    CAPTURE(mode);
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><NavigationInfo type='&quot;" + mode +
        "&quot;' speed='2'/><Transform DEF='Frame' scale='2 2 2'>"
        "<Viewpoint DEF='V' position='0 0 5'/></Transform></Scene></X3D>"), options);
    auto &ctx = s->context();
    const auto frame = s->scene().resolve("Frame");
    const auto viewpoint = s->scene().resolve("V");
    REQUIRE(frame);
    REQUIRE(viewpoint);
    ctx.setPointerPresent(true);
    ctx.setPointerButton(true);
    ctx.setPointerScreen(0, 0);
    s->tick(0);

    // A rightward quarter-screen drag contributes -pi/4 local yaw on top of
    // the updated authored +pi/2 orientation under the moving parent.
    constexpr float quarterTurn = 1.57079632679f;
    const SFRotation authored{0, 1, 0, quarterTurn};
    const SFRotation roll{0, 0, 1, quarterTurn};
    ctx.postEvent(viewpoint.get(), "orientation", authored);
    ctx.postEvent(viewpoint.get(), "position", SFVec3f{0, 0, 7});
    ctx.postEvent(frame.get(), "rotation", roll);
    ctx.postEvent(frame.get(), "translation", SFVec3f{3, 0, 0});
    s->tick(0.25);
    ctx.setPointerScreen(0.25f, 0);
    s->navigation()->setMove(1, 0, 0);
    s->tick(0.75);

    const auto parent = Mat4::translation({3, 0, 0}) * Mat4::rotation(roll) *
                        Mat4::scale({2, 2, 2});
    const auto localForward = Mat4::rotation({0, 1, 0, quarterTurn * 0.5f})
                                  .transformDirection({0, 0, -1});
    const auto expected = parent.transformPoint({localForward.x, 0, 7 + localForward.z});
    CHECK(near(ctx.cameraWorldPosition(), expected));
    const auto forward = cameraDirection(*s);
    CHECK(near(forward, Mat4::rotation(roll).transformDirection(localForward)));
    CHECK(x3d::runtime::geombounds::getField<SFRotation>(*viewpoint, "orientation", {}) == authored);
    CHECK(near(x3d::runtime::geombounds::getField<SFVec3f>(*viewpoint, "position", {}), {0, 0, 7}));
  }
}

TEST_CASE("Session navigation: pivot gestures compose with authored motion and animated ancestors") {
  using x3d::core::SFRotation;
  using x3d::runtime::Mat4;
  for (const std::string mode : {"ANY", "EXAMINE", "EXPLORE", "LOOKAT"}) {
    CAPTURE(mode);
    const auto make = [&] {
      sdk::SessionOptions options;
      options.interaction.navigation = true;
      return sdk::RuntimeSession::create(sdk::parseDocument(
          "<X3D profile='Full' version='4.0'><Scene><NavigationInfo type='&quot;" + mode +
          "&quot;" + (mode == "LOOKAT" ? "" : " &quot;LOOKAT&quot;") +
          "'/><Transform DEF='Rig'>"
          "<Viewpoint DEF='V' centerOfRotation='1 0 0' position='1 0 10'/></Transform>"
          "</Scene></X3D>"), options);
    };
    auto local = make();
    auto animated = make();
    const auto rig = animated->scene().resolve("Rig");
    REQUIRE(rig);
    for (auto *session : {local.get(), animated.get()}) {
      auto &ctx = session->context();
      ctx.setPointerPresent(true);
      ctx.setPointerButton(true);
      ctx.setPointerScreen(0, 0);
      session->tick(0);
    }

    const SFRotation parentRotation{0, 0, 1, 0.6f};
    const SFVec3f translation{4, -2, 3};
    const SFVec3f scale{2, 2, 2};
    animated->context().postEvent(rig.get(), "rotation", parentRotation);
    animated->context().postEvent(rig.get(), "translation", translation);
    animated->context().postEvent(rig.get(), "scale", scale);
    const auto frame = Mat4::translation(translation) * Mat4::rotation(parentRotation) *
                       Mat4::scale(scale);

    for (auto *session : {local.get(), animated.get()}) {
      auto &ctx = session->context();
      auto vp = session->scene().resolve("V");
      REQUIRE(vp);
      ctx.postEvent(vp.get(), "position", SFVec3f{1, 0, 8});
      ctx.postEvent(vp.get(), "orientation", SFRotation{1, 0, 0, 0.3f});
      session->tick(0.25);
      if (mode == "LOOKAT")
        session->navigation()->pan(0.25f, 0);
      else
        ctx.setPointerScreen(0.25f, 0);
      session->tick(0.5);
      CHECK(near(x3d::runtime::geombounds::getField<SFVec3f>(*vp, "position", {}), {1, 0, 8}));
      CHECK(x3d::runtime::geombounds::getField<SFRotation>(*vp, "orientation", {}) ==
            SFRotation{1, 0, 0, 0.3f});
    }
    const auto localEye = local->context().cameraWorldPosition();
    if (mode == "LOOKAT")
      CHECK(near(localEye, {1 - 4 * std::tan(0.7854f * 0.5f), 0, 8}));
    else
      CHECK(near(localEye, {1 - 8 * std::sqrt(0.5f), 0, 8 * std::sqrt(0.5f)}));
    CHECK(near(animated->context().cameraWorldPosition(), frame.transformPoint(localEye)));
    CHECK(near(cameraDirection(*animated),
               Mat4::rotation(parentRotation).transformDirection(cameraDirection(*local))));

    animated->context().setPointerButton(false);
    animated->context().postEvent(rig.get(), "translation", SFVec3f{5, -2, 3});
    animated->tick(0.75);
    auto shifted = frame.transformPoint(localEye);
    shifted.x += 1.0f;
    CHECK(near(animated->context().cameraWorldPosition(), shifted));
  }
}

TEST_CASE("Session navigation: authored orbit center is used only with LOOKAT available") {
  for (const bool offered : {false, true}) {
    CAPTURE(offered);
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><NavigationInfo type='&quot;EXAMINE&quot;" +
        std::string(offered ? " &quot;LOOKAT&quot;" : "") + "'/>"
        "<Viewpoint position='4 0 5' orientation='1 0 0 0.4' centerOfRotation='4 0 0'/>"
        "</Scene></X3D>"), options);
    auto &ctx = s->context();
    ctx.setPointerPresent(true);
    ctx.setPointerButton(true);
    ctx.setPointerScreen(0, 0);
    s->tick(0);
    ctx.setPointerScreen(0.5f, 0);
    s->tick(0.5);
    CHECK(near(ctx.cameraWorldPosition(), offered ? SFVec3f{-1, 0, 0} : SFVec3f{-5, 0, 4}));
    if (offered) CHECK(near(cameraDirection(*s), {1, 0, 0}));
  }
}

TEST_CASE("Session navigation: WALK follows an animating parent's down axis while the eye pitches") {
  using x3d::core::SFRotation;
  using x3d::runtime::Mat4;
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"WALK"'/>
  <Transform DEF='Rig' scale='2 2 2'>
    <Viewpoint DEF='V' position='0 3 5' orientation='1 0 0 0.6'/>
    <Transform translation='0 -0.5 0'><Shape><Box size='50 1 50'/></Shape></Transform>
  </Transform>
</Scene></X3D>)"), options);
  auto &ctx = s->context();
  const auto rig = s->scene().resolve("Rig");
  REQUIRE(rig);
  const SFRotation tilt{0, 0, 1, 0.7f};
  s->tick(0);
  ctx.postEvent(rig.get(), "rotation", tilt);
  s->tick(0.125);
  CHECK(ctx.cameraWorldPosition().x < -3.0f);
  for (int k = 2; k <= 10; ++k) s->tick(k * 0.125);
  const auto frame = Mat4::rotation(tilt) * Mat4::scale({2, 2, 2});
  CHECK(near(ctx.cameraWorldPosition(), frame.transformPoint({0, 1.6f, 5})));
  CHECK(near(cameraDirection(*s), (Mat4::rotation(tilt) * Mat4::rotation({1, 0, 0, 0.6f}))
                                           .transformDirection({0, 0, -1})));
}

TEST_CASE("Session navigation: EXAMINE speed controls translation and leaves orbit unchanged") {
  SFVec3f referenceOrbit{};
  float normalZoomDistance = 0;
  for (const int speed : {1, 0, 4, -1}) {
    CAPTURE(speed);
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"EXAMINE"' speed=')") + std::to_string(speed) + R"('/>
  <Viewpoint position='0 0 10'/>
</Scene></X3D>)"), options);
    auto &ctx = s->context();
    s->tick(0);
    s->navigation()->setMove(0, 1, 0);
    s->tick(0.5);
    s->navigation()->setMove(0, 0, 0);
    const auto orbit = ctx.cameraWorldPosition();
    CHECK(std::abs(orbit.x) > 1);
    if (speed == 1) referenceOrbit = orbit;
    else CHECK(near(orbit, referenceOrbit));

    s->navigation()->setMove(0.25f, 0, 0);
    s->tick(1);
    s->navigation()->setMove(0, 0, 0);
    const auto zoomed = ctx.cameraWorldPosition();
    const float distance = std::hypot(zoomed.x, zoomed.y, zoomed.z);
    if (speed == 1) normalZoomDistance = distance;
    if (speed == 4) CHECK(distance < normalZoomDistance);
    s->navigation()->pan(0.25f, 0.25f);
    s->navigation()->zoom(0.25f);
    s->tick(1.5);
    if (speed <= 0) {
      CHECK(near(zoomed, orbit));
      CHECK(near(ctx.cameraWorldPosition(), orbit));
    }
  }
}

TEST_CASE("Session navigation: LOOKAT supplies the EXAMINE pivot for collision and proximity") {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"LOOKAT" "EXAMINE"' transitionType='"TELEPORT"' avatarSize='0.5 1.6 0.75'/>
  <Viewpoint DEF='V' position='2 0 10'/>
  <Transform translation='2 0 0'><Shape><Box/></Shape></Transform>
  <Collision DEF='Wall'>
    <Transform translation='7 0 0'><Shape><Box size='1 4 4'/></Shape></Transform>
  </Collision>
  <ProximitySensor DEF='P' center='6.2 0 0' size='0.5 2 2'/>
</Scene></X3D>)"), options);
  auto &ctx = s->context();
  const auto vp = s->scene().resolve("V");
  const auto wall = s->scene().resolve("Wall");
  const auto proximity = s->scene().resolve("P");
  REQUIRE(vp);
  REQUIRE(wall);
  REQUIRE(proximity);
  s->tick(0);
  ctx.setPointerPresent(true);
  ctx.setPointer({{2, 0, 10}, {0, 0, -1}});
  ctx.setPointerButton(true);
  s->tick(0.1);
  CHECK(near(x3d::runtime::geombounds::getField<SFVec3f>(*vp, "centerOfRotation", {}), {2, 0, 0}));
  const auto looked = ctx.cameraWorldPosition();
  REQUIRE(looked.x == doctest::Approx(2));
  REQUIRE(looked.z > 4);
  ctx.setPointerButton(false);
  s->tick(0.2);

  s->navigation()->setForcedMode(x3d::runtime::NavigationMode::Examine);
  s->navigation()->setMove(0, 1, 0);
  s->tick(0.2 + std::acos(-1.0) / 2);
  const auto orbited = ctx.cameraWorldPosition();
  CHECK(near(orbited, {2 + looked.z, 0, 0}));
  CHECK(x3d::runtime::geombounds::getField<bool>(*proximity, "isActive", false));
  s->navigation()->setMove(0, 0, 0);
  s->tick(2);
  CHECK(x3d::runtime::geombounds::getField<bool>(*wall, "isActive", false));
  s->navigation()->setMove(0, -1, 0);
  s->tick(2 + std::acos(-1.0) / 2);
  CHECK(near(ctx.cameraWorldPosition(), looked));
  CHECK_FALSE(x3d::runtime::geombounds::getField<bool>(*proximity, "isActive", true));
  CHECK_FALSE(x3d::runtime::geombounds::getField<bool>(*wall, "isActive", true));
}

TEST_CASE("Session navigation: scaled avatar defaults and short arrays govern WALK and FLY") {
  struct Case {
    const char *fields;
    float radius;
    float height;
    bool clearsStep;
  };
  for (const Case test : {Case{"", 0.5f, 3.2f, true},
                         Case{"avatarSize=''", 0.5f, 3.2f, true},
                         Case{"avatarSize='0.4'", 0.8f, 3.2f, true},
                         Case{"avatarSize='0.4 1.25'", 0.8f, 2.5f, true},
                         Case{"avatarSize='0.4 1.25 0.4'", 0.8f, 2.5f, false}}) {
    CAPTURE(std::string(test.fields));
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    auto s = sdk::RuntimeSession::create(sdk::parseDocument(std::string(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo DEF='Nav' type='"WALK"' )") + test.fields + R"(/>
  <Transform scale='2 2 2'><Viewpoint position='0 3 5'/></Transform>
  <Collision><Transform translation='0 -0.25 0'><Shape><Box size='20 0.5 30'/></Shape></Transform></Collision>
  <Collision DEF='Step'><Transform translation='0 0.45 6'><Shape><Box size='10 0.9 2'/></Shape></Transform></Collision>
  <Collision DEF='Wall'><Transform translation='0 3 3'><Shape><Box size='10 6 2'/></Shape></Transform></Collision>
</Scene></X3D>)"), options);
    auto &ctx = s->context();
    const auto nav = s->scene().resolve("Nav");
    REQUIRE(nav);
    for (int i = 0; i <= 20; ++i) s->tick(i * 0.05);
    CHECK(ctx.cameraWorldPosition().y == doctest::Approx(test.height));
    s->navigation()->setMove(1, 0, 0);
    for (int i = 21; i <= 58; ++i) s->tick(i * 0.05);
    const auto onApproach = ctx.cameraWorldPosition();
    CHECK(onApproach.y == doctest::Approx(test.height + (test.clearsStep ? 0.9f : 0.0f)));
    CHECK(onApproach.z == doctest::Approx(test.clearsStep ? 6.2f : 7.0f + test.radius));

    s->tick(2.95, std::vector<x3d::runtime::X3DExecutionContext::RetainedInput>{
        {{nav.get(), "type"}, x3d::core::MFString{"FLY"}},
    });
    for (int i = 60; i <= 100; ++i) s->tick(i * 0.05);
    CHECK(ctx.cameraWorldPosition().z == doctest::Approx(4.0f + test.radius));
  }
}

TEST_CASE("Session binding: empty stacks use the same world state as unauthored bindables") {
  const auto makeSession = [](const std::string &body) {
    sdk::SessionOptions options;
    options.interaction.navigation = true;
    return sdk::RuntimeSession::create(sdk::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>"), options);
  };
  auto authored = makeSession(R"(
    <Viewpoint DEF='VP' position='3 2 5' fieldOfView='1'/>
    <NavigationInfo DEF='Nav' type='"FLY"' visibilityLimit='80' headlight='false' transitionType='"TELEPORT"'/>
    <Background DEF='BG' skyColor='1 0 0'/>
    <Fog DEF='F' color='0 0 1' visibilityRange='50'/>
  )");
  auto defaults = makeSession("");
  defaults->tick(0);
  authored->tick(0);
  auto &ex = authored->extractor();
  auto &defaultEx = defaults->extractor();
  CHECK_FALSE(ex.camera().sameValue(defaultEx.camera()));
  CHECK_FALSE(ex.background().sameValue(defaultEx.background()));
  CHECK_FALSE(ex.fog().sameValue(defaultEx.fog()));
  CHECK_FALSE(ex.layers().front().headlight);
  CHECK(authored->navigation()->activeMode() == x3d::runtime::NavigationMode::Fly);

  auto &ctx = authored->context();
  for (const char *name : {"VP", "Nav", "BG", "F"})
    ctx.postEvent(authored->scene().resolve(name).get(), "set_bind", x3d::core::SFBool{false});
  authored->tick(1);
  defaults->tick(1);
  CHECK(ctx.boundViewpoint() == nullptr);
  CHECK(ctx.boundNavigationInfo() == nullptr);
  CHECK(ctx.boundBackground() == nullptr);
  CHECK(ctx.boundFog() == nullptr);
  CHECK(ex.camera().sameValue(defaultEx.camera()));
  CHECK(ex.background().sameValue(defaultEx.background()));
  CHECK(ex.fog().sameValue(defaultEx.fog()));
  CHECK(ex.layers().front().headlight);
  CHECK(defaultEx.layers().front().headlight);
  CHECK(defaults->navigation()->activeMode() == x3d::runtime::NavigationMode::Examine);
  CHECK(authored->navigation()->activeMode() == defaults->navigation()->activeMode());
}
