// Host-owned navigation and pre-press resolution of SDK interaction targets.
#include <x3d/session.hpp>
#include "NavigationSystem.hpp"
#include "doctest/doctest.h"

#include <any>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

TEST_CASE("Session: pointing sensors without navigation and pre-press resolution") {
  for (bool interactive : {false, true}) {
    sdk::SessionOptions options;
    options.interaction.pointingSensors = true;
    if (interactive) options.interaction = {true, true, true};
    auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Interactive' version='4.0'><Scene>
  <NavigationInfo type='"FLY"'/><Viewpoint position='0 0 10'/>
  <Group><TouchSensor DEF='Outer'/>
    <Group><TouchSensor DEF='Touch'/><PlaneSensor DEF='Drag'/>
      <TouchSensor USE='Touch'/>
      <TouchSensor DEF='Disabled' enabled='false'/>
      <Shape><Box/></Shape>
    </Group>
  </Group>
  <Transform translation='5 0 0'><Shape><Box/></Shape></Transform>
</Scene></X3D>)"), options);
    CHECK(bool(session->navigation()) == interactive);
    auto &ctx = session->context();
    auto node = [&](const char *name) { return session->scene().resolve(name).get(); };
    auto flag = [&](const char *name, const char *fieldName) {
      for (const auto &field : node(name)->fields())
        if (field.x3dName == fieldName && field.get)
          return std::any_cast<bool>(field.get(*node(name)));
      FAIL("missing sensor flag " << fieldName);
      return false;
    };
    auto active = [&](const char *name) { return flag(name, "isActive"); };
    unsigned activations = 0;
    ctx.addFieldWriteListener([&](const auto &address) {
      if (address.node == node("Touch") && address.field == "isActive" && active("Touch"))
        ++activations;
    });
    session->tick(0);
    const sdk::Ray ray{{0, 0, 10}, {0, 0, -1}};
    const auto pick = ctx.pick(ray);
    REQUIRE(pick.hit);
    const std::vector<sdk::X3DNode *> expected{node("Touch"), node("Drag")};
    const auto revision = ctx.pointerState().revision;
    CHECK(session->pointingSensors(pick) == expected);
    CHECK(ctx.pointerState().revision == revision);
    CHECK_FALSE(flag("Touch", "isOver"));
    CHECK_FALSE(active("Touch")); // querying does not activate or consume input
    CHECK_FALSE(ctx.pointerConsumedBySensor());
    CHECK(session->pointingSensors(sdk::PickResult{}).empty());
    const auto bare = ctx.pick(sdk::Ray{{5, 0, 10}, {0, 0, -1}});
    REQUIRE(bare.hit);
    CHECK(session->pointingSensors(bare).empty());
    CHECK(session->pointingSensors(ctx.pick(sdk::Ray{{20, 0, 10}, {0, 0, -1}})).empty());

    ctx.setPointerPresent(true);
    ctx.setPointer(ray);
    ctx.setPointerButton(true);
    session->tick(0.1);
    CHECK(active("Touch"));
    CHECK(active("Drag"));
    CHECK_FALSE(active("Outer"));
    CHECK_FALSE(active("Disabled"));
    CHECK(activations == 1); // both flags must not install the driver twice
    ctx.setPointerButton(false);
    session->tick(0.2);
    CHECK_FALSE(active("Touch"));
    CHECK_FALSE(active("Drag"));

    // Enablement is resolved afresh, even when reusing a still-current path.
    ctx.postEvent(node("Touch"), "set_enabled", std::any(false));
    ctx.postEvent(node("Drag"), "set_enabled", std::any(false));
    session->tick(0.3);
    const std::vector<sdk::X3DNode *> outer{node("Outer")};
    CHECK(session->pointingSensors(pick) == outer);
    if (!interactive) {
      const auto eye = ctx.cameraWorldPosition();
      ctx.keys().setKey(x3d::runtime::NavigationSystem::kKeyForward, true);
      session->tick(1.3);
      const auto after = ctx.cameraWorldPosition();
      CHECK(after.x == eye.x);
      CHECK(after.y == eye.y);
      CHECK(after.z == eye.z);
    }
  }
}

TEST_CASE("Session: pointing sensors remain opt-in") {
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Interactive' version='4.0'><Scene>
<Group><TouchSensor DEF='Touch'/><Shape><Box/></Shape></Group>
</Scene></X3D>)"));
  auto &ctx = session->context();
  const sdk::Ray ray{{0, 0, 10}, {0, 0, -1}};
  CHECK_FALSE(session->navigation());
  REQUIRE(session->pointingSensors(ctx.pick(ray)).size() == 1);
  ctx.setPointerPresent(true);
  ctx.setPointer(ray);
  ctx.setPointerButton(true);
  session->tick(0.1);
  CHECK_FALSE(ctx.pointerConsumedBySensor());
  auto sensor = session->scene().resolve("Touch");
  for (const auto &field : sensor->fields())
    if (field.x3dName == "isActive" && field.get)
      CHECK_FALSE(std::any_cast<bool>(field.get(*sensor)));
}

TEST_CASE("Session: Anchors can activate with SDK navigation disabled") {
  sdk::SessionOptions options;
  options.interaction.anchors = true;
  options.baseUrl = "/session-fallback";
  unsigned activations = 0;
  options.anchorActivationHandler = [&](const sdk::AnchorActivation &activation) {
    CHECK(activation.anchor->getDEF() == "Link");
    CHECK(activation.url == x3d::core::MFString{"#Missing", "next.x3d"});
    CHECK(activation.parameter == x3d::core::MFString{"target=_blank"});
    ++activations;
  };
  auto doc = sdk::parseDocument(R"(
<X3D profile='Interactive' version='4.0'><Scene>
  <NavigationInfo type='"EXAMINE"'/><Viewpoint position='0 0 10'/>
  <Anchor DEF='Link' url='"#Missing" "next.x3d"' parameter='"target=_blank"'>
    <TouchSensor DEF='Touch'/><Shape><Box/></Shape>
  </Anchor>
</Scene></X3D>)");
  doc.scene.nodeBaseUrls.erase(doc.scene.resolve("Link"));
  auto session = sdk::RuntimeSession::create(std::move(doc), options);

  auto &ctx = session->context();
  session->tick(0);
  REQUIRE_FALSE(session->navigation());
  const auto eye = ctx.cameraWorldPosition();
  ctx.setPointerPresent(true);
  ctx.setPointer(sdk::Ray{{0, 50, 10}, {0, 0, -1}});
  ctx.setPointerScreen(0.5f, 0.5f);
  ctx.setPointerButton(true);
  session->tick(0.1);
  ctx.setPointerScreen(0.7f, 0.5f);
  session->tick(0.2);
  ctx.setPointerButton(false);
  session->tick(0.3);
  const auto after = ctx.cameraWorldPosition();
  CHECK(after.x == eye.x);
  CHECK(after.y == eye.y);
  CHECK(after.z == eye.z);
  CHECK(activations == 0);

  const sdk::Ray linkRay{{0, 0, 10}, {0, 0, -1}};
  const auto pick = ctx.pick(linkRay);
  REQUIRE(session->pointingSensors(pick).size() == 1);
  const auto targets = session->interactionTargets(pick);
  CHECK(targets.sensors.empty());
  CHECK(targets.anchor == session->scene().resolve("Link").get());
  ctx.setPointer(linkRay);
  ctx.setPointerButton(true);
  session->tick(0.4);
  CHECK(ctx.pointerConsumedBySensor()); // Anchor owns the press.
  CHECK(activations == 0);
  ctx.setPointerButton(false);
  session->tick(0.5);
  CHECK(activations == 1); // The uninstalled TouchSensor cannot win the press.
  REQUIRE(session->anchorDiagnostics().size() == 1);
  CHECK(session->anchorDiagnostics().front().sourceUrl == "/session-fallback");
}

TEST_CASE("Session: an Anchor click shorter than a frame still follows the link") {
  sdk::SessionOptions options;
  options.interaction.anchors = true;
  unsigned activations = 0;
  options.anchorActivationHandler = [&](const sdk::AnchorActivation &) { ++activations; };
  auto doc = sdk::parseDocument(R"(
<X3D profile='Interactive' version='4.0'><Scene>
  <Viewpoint position='0 0 10'/>
  <Anchor DEF='Link' url='"next.x3d"'><Shape><Box/></Shape></Anchor>
</Scene></X3D>)");
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  auto &ctx = session->context();
  session->tick(0);
  ctx.setPointerPresent(true);
  ctx.setPointer(sdk::Ray{{0, 0, 10}, {0, 0, -1}});
  ctx.setPointerButton(true);
  ctx.setPointerButton(false);
  session->tick(0.1); // the press
  CHECK(activations == 0);
  session->tick(0.2); // the release, one tick later
  CHECK(activations == 1);
}

TEST_CASE("Session: Anchor tries a local viewpoint after an unhandled external URL") {
  sdk::SessionOptions options;
  options.interaction.anchors = true;
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Interactive' version='4.0'><Scene>
  <Viewpoint DEF='Start'/><Viewpoint DEF='Destination'/>
  <Anchor url='"" "external.x3d" "#Missing" "#Destination"'
          load='false' autoRefresh='0.1' autoRefreshTimeLimit='5'>
    <Shape><Box/></Shape>
  </Anchor>
</Scene></X3D>)"), options);

  auto &ctx = session->context();
  session->tick(0);
  ctx.setPointerPresent(true);
  ctx.setPointer({{0, 0, 10}, {0, 0, -1}});
  CHECK(ctx.boundViewpoint() == session->scene().resolve("Start").get());
  ctx.setPointerButton(true);
  session->tick(1);
  CHECK(ctx.boundViewpoint() == session->scene().resolve("Start").get());
  ctx.setPointerButton(false);
  session->tick(2);
  CHECK(ctx.boundViewpoint() == session->scene().resolve("Destination").get());
}

TEST_CASE("Session: interaction targets reflect nested Anchor and sensor arbitration") {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  options.interaction.anchors = true;
  std::vector<sdk::X3DNode *> activated;
  options.anchorActivationHandler = [&](const auto &activation) {
    activated.push_back(activation.anchor);
  };
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Interactive' version='4.0'><Scene>
  <Anchor DEF='Outer' url='"outer.x3d"'>
    <Transform translation='-5 0 0'><Shape><Box/></Shape></Transform>
    <Anchor DEF='Inner' url='"inner.x3d"'>
      <Shape><Box/></Shape>
      <Transform translation='5 0 0'>
        <TouchSensor DEF='Touch'/><Shape><Box/></Shape>
      </Transform>
    </Anchor>
  </Anchor>
</Scene></X3D>)"), options);

  auto &ctx = session->context();
  const auto inner = session->scene().resolve("Inner");
  const auto outer = session->scene().resolve("Outer");
  const auto touch = session->scene().resolve("Touch");
  REQUIRE(inner);
  REQUIRE(outer);
  REQUIRE(touch);
  auto sensorFlag = [&](const char *fieldName) {
    for (const auto &field : touch->fields())
      if (field.x3dName == fieldName && field.get)
        return std::any_cast<bool>(field.get(*touch));
    FAIL("missing sensor flag " << fieldName);
    return false;
  };

  unsigned sensorActivations = 0;
  ctx.addFieldWriteListener([&](const auto &address) {
    if (address.node == touch.get() && address.field == "isActive" &&
        sensorFlag("isActive"))
      ++sensorActivations;
  });
  session->tick(0);
  const sdk::Ray sensorRay{{5, 0, 10}, {0, 0, -1}};
  const sdk::Ray innerRay{{0, 0, 10}, {0, 0, -1}};
  const sdk::Ray outerRay{{-5, 0, 10}, {0, 0, -1}};
  const auto revision = ctx.pointerState().revision;
  const auto both = session->interactionTargets(ctx.pick(sensorRay));
  const auto innerOnly = session->interactionTargets(ctx.pick(innerRay));
  const auto outerOnly = session->interactionTargets(ctx.pick(outerRay));
  const auto miss = session->interactionTargets(sdk::PickResult{});
  CHECK(both.sensors == std::vector<sdk::X3DNode *>{touch.get()});
  CHECK(both.anchor == inner.get());
  CHECK(innerOnly.sensors.empty());
  CHECK(innerOnly.anchor == inner.get());
  CHECK(outerOnly.sensors.empty());
  CHECK(outerOnly.anchor == outer.get());
  CHECK(miss.sensors.empty());
  CHECK(miss.anchor == nullptr);
  CHECK(ctx.pointerState().revision == revision);
  CHECK_FALSE(sensorFlag("isOver"));
  CHECK_FALSE(sensorFlag("isActive"));
  CHECK_FALSE(ctx.pointerConsumedBySensor());
  CHECK(activated.empty());

  double now = 0;
  ctx.setPointerPresent(true);
  auto press = [&](const sdk::Ray &ray) {
    ctx.setPointer(ray);
    ctx.setPointerButton(true);
    session->tick(++now);
  };
  auto release = [&] {
    ctx.setPointerButton(false);
    session->tick(++now);
  };
  press(sensorRay);
  CHECK(sensorFlag("isActive"));
  CHECK(sensorActivations == 1);
  CHECK(session->interactionTargets(ctx.pick(outerRay)).anchor == outer.get());
  CHECK(sensorFlag("isActive"));
  CHECK(ctx.pointerConsumedBySensor());
  release();
  CHECK(activated.empty());
  press(innerRay);
  release();
  press(outerRay);
  release();
  CHECK(activated == std::vector<sdk::X3DNode *>{innerOnly.anchor, outerOnly.anchor});
}

TEST_CASE("Session: a sensor directly in an Anchor is tied with it") {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  options.interaction.anchors = true;
  unsigned followed = 0;
  options.anchorActivationHandler = [&](const auto &) { ++followed; };
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Interactive' version='4.0'><Scene>
  <Anchor description='Next' url='"next.x3d"'>
    <TouchSensor DEF='Tied'/>
    <Shape><Box/></Shape>
    <Transform translation='5 0 0'>
      <TouchSensor DEF='Below' description='Lamp'/><Shape><Box/></Shape>
    </Transform>
  </Anchor>
</Scene></X3D>)"), options);
  auto &ctx = session->context();
  unsigned tied = 0, below = 0;
  ctx.addFieldWriteListener([&](const auto &address) {
    if (address.field != "touchTime") return;
    if (address.node->getDEF() == "Tied") ++tied;
    if (address.node->getDEF() == "Below") ++below;
  });
  session->tick(0);
  ctx.setPointerPresent(true);
  double now = 0;
  const auto click = [&](float x) {
    ctx.setPointer(sdk::Ray{{x, 0, 10}, {0, 0, -1}});
    const auto target = session->pointerTarget();
    ctx.setPointerButton(true);
    session->tick(++now);
    ctx.setPointerButton(false);
    session->tick(++now);
    return target;
  };
  auto target = click(0);
  CHECK((target.sensor && target.anchor));
  CHECK(target.description == "Next"); // the sensor has none
  CHECK(tied == 1);
  CHECK(followed == 1);

  target = click(5);
  CHECK((target.sensor && !target.anchor));
  CHECK(target.description == "Lamp");
  CHECK(below == 1);
  CHECK(tied == 1);
  CHECK(followed == 1);
}

TEST_CASE("Interaction: incremental low-level installation retains arbitration order") {
  auto doc = sdk::parseDocument(R"(
<X3D profile='Interactive' version='4.0'><Scene>
  <NavigationInfo type='"LOOKAT"' transitionTime='0'/><Viewpoint position='0 0 10'/>
  <Anchor DEF='Link' url='"next.x3d"'>
    <Shape><Box/></Shape>
    <Transform translation='5 0 0'><TouchSensor/><Shape><Box/></Shape></Transform>
  </Anchor>
</Scene></X3D>)");
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  using x3d::runtime::attachInteraction;
  auto nav = attachInteraction(doc.scene, ctx, {.navigation = true});
  REQUIRE(nav);
  unsigned activations = 0;
  CHECK_FALSE(attachInteraction(doc.scene, ctx, {.anchors = true},
                                [&](const auto &) { ++activations; }));
  CHECK(attachInteraction(doc.scene, ctx,
                          {.pointingSensors = true, .anchors = true, .navigation = true}) == nav);

  ctx.setPointerPresent(true);
  auto click = [&](float x, double now) {
    ctx.setPointer(sdk::Ray{{x, 0, 10}, {0, 0, -1}});
    ctx.setPointerButton(true);
    ctx.tick(now);
    ctx.setPointerButton(false);
    ctx.tick(now + 0.1);
  };
  const auto eye = ctx.cameraWorldPosition();
  click(5, 0.1);
  CHECK(activations == 0); // The sensor claims the press ahead of the Anchor.
  click(0, 0.3);
  CHECK(activations == 1);
  CHECK(ctx.cameraWorldPosition().z == eye.z); // The Anchor claims it ahead of LOOKAT.
}

TEST_CASE("Session: a window position points, clicks and drags with the scene's cameras") {
  sdk::SessionOptions options;
  options.interaction = {true, true, true};
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene>
  <NavigationInfo type='"NONE"'/><Viewpoint position='0 0 10'/>
  <Group><TouchSensor DEF='Touch'/>
    <Transform translation='2 1 0'><Shape><Box size='1 1 1'/></Shape></Transform></Group>
</Scene></X3D>)"), options);
  auto &ctx = session->context();
  int clicks = 0;
  ctx.addFieldWriteListener([&](const auto &address) { clicks += address.field == "touchTime"; });
  ctx.setSurface({400, 200});
  session->tick(0);
  session->fullSnapshot();
  // fieldOfView spans the 200 pixels of the height: 10 units away, 8.284 units.
  const float scale = 200.0f / 8.28427f;
  const sdk::RuntimeSession::WindowPointer over{200 + 2 * scale, 100 - 1 * scale};
  auto at = over;
  session->setPointer(at);
  session->tick(1);
  CHECK(session->pointerTarget().hit);
  CHECK(session->pointerTarget().sensor);
  CHECK(ctx.pointerState().screenX == doctest::Approx(at.x / 400));
  CHECK(ctx.pointerState().screenY == doctest::Approx(1 - at.y / 200));
  // Mirrored about the middle row there is nothing.
  at.y = 200 - at.y;
  session->setPointer(at);
  session->tick(2);
  CHECK_FALSE(session->pointerTarget().hit);
  // A press and a release before one tick stay two changes.
  at = over;
  at.button = true;
  session->setPointer(at);
  at.button = false;
  session->setPointer(at);
  session->tick(3);
  CHECK(clicks == 0);
  session->tick(4);
  CHECK(clicks == 1);
  at.x = std::numeric_limits<float>::quiet_NaN();
  CHECK_THROWS_AS(session->setPointer(at), std::invalid_argument);
}

TEST_CASE("Session: a window position reaches the layer under it") {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  // The second layer covers the right half, over the first one, which is everywhere.
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene><LayerSet order='1 2' activeLayer='1'>
  <Layer><Viewpoint position='0 0 10'/><Group><TouchSensor DEF='Back'/>
    <Shape><Box size='100 100 1'/></Shape></Group></Layer>
  <Layer><Viewport clipBoundary='0.5 1 0 1'/><Viewpoint position='0 0 10'/><Group><TouchSensor DEF='Front'/>
    <Shape><Box size='1 1 1'/></Shape></Group></Layer>
</LayerSet></Scene></X3D>)"), options);
  auto &ctx = session->context();
  ctx.setSurface({400, 200});
  std::string over;
  ctx.addFieldWriteListener([&](const auto &address) {
    if (address.field == "isOver") over += address.node->getDEF() + " ";
  });
  double time = 0;
  session->tick(time);
  session->fullSnapshot();
  const auto point = [&](float x, float y) {
    over.clear();
    session->setPointer({x, y});
    session->tick(++time);
    return over;
  };
  CHECK(point(100, 100) == "Back ");
  CHECK(point(300, 100) == "Back Front "); // the middle of the right half
  CHECK(point(300, 10) == "Front Back ");  // past the small box, into the layer behind
}

TEST_CASE("Session: a ray of the host's own takes over from a window position") {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile='Full' version='4.0'><Scene><Viewpoint position='0 0 10'/>
  <Group><TouchSensor description='left'/><Transform translation='-3 0 0'><Shape><Box/></Shape></Transform></Group>
  <Group><TouchSensor description='right'/><Transform translation='3 0 0'><Shape><Box/></Shape></Transform></Group>
</Scene></X3D>)"), options);
  auto &ctx = session->context();
  ctx.setSurface({400, 200});
  session->tick(0);
  session->setPointer({128, 100});
  CHECK(session->pointerTarget().description == "left");
  ctx.setPointer({{3, 0, 10}, {0, 0, -1}});
  CHECK(session->pointerTarget().description == "right");
  // Layer rays that the host set itself stay for the pointer's rays after them.
  ctx.setPointerLayerRays({{nullptr, {{-3, 0, 10}, {0, 0, -1}}}});
  ctx.setPointer({{3, 0, 10}, {0, 0, -1}});
  CHECK(session->pointerTarget().description == "left");
}
