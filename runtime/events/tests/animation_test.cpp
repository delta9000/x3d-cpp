#include "doctest/doctest.h"
// animation_test.cpp
// End-to-end proof that the event foundation drives a real X3D animation:
// a clock tick drives a TimeSensor, whose fraction_changed ROUTEs to a
// PositionInterpolator, whose value_changed ROUTEs to a Transform's translation.
// This exercises every layer: clock -> system update -> outputOnly emit ->
// cascade -> inputOnly handler -> outputOnly emit -> cascade -> inputOutput sink.

#include "EventUtilitySystem.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "InterpolatorRegistration.hpp"
#include "InterpolatorSystem.hpp"
#include "Interpolation.hpp"
#include "TimeSensorSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/IntegerTrigger.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace x3d;
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {
bool veq(const SFVec3f &a, float x, float y, float z) {
  return a.x == x && a.y == y && a.z == z;
}

SFVec3f tr(const std::shared_ptr<Transform> &t) { return t->getTranslation(); }

// TimeSensor (cycle 1s) -> PositionInterpolator (key 0..1, value (0,0,0)..(10,0,0))
// -> Transform.translation. A tick at fraction f should place the Transform at
// (10*f, 0, 0).
TEST_CASE("animation: animation chain") {
  auto ts = std::make_shared<TimeSensor>();
  ts->setCycleInterval(1.0);
  ts->setStartTime(0.0);
  ts->setLoop(false);

  auto interp = std::make_shared<PositionInterpolator>();
  interp->setKey(MFFloat{0.0f, 1.0f});
  interp->setKeyValue(MFVec3f{SFVec3f{0, 0, 0}, SFVec3f{10, 0, 0}});

  auto target = std::make_shared<Transform>();

  X3DExecutionContext ctx;
  ctx.addRoute({ts.get(), "fraction_changed"}, {interp.get(), "set_fraction"});
  ctx.addRoute({interp.get(), "value_changed"}, {target.get(), "translation"});
  auto timeSys = std::make_shared<TimeSensorSystem>();
  timeSys->attach(ts.get(), ctx);
  ctx.addSystem(timeSys);
  InterpolatorSystem<PositionInterpolator, SFVec3f> interpSys(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return lerpVec3(a, b, t); });
  interpSys.attach(interp.get(), ctx);

  ctx.tick(0.5);
  CHECK_MESSAGE((veq(tr(target), 5, 0, 0)), ("tick(0.5) animates translation to (5,0,0)"));

  ctx.tick(0.25);
  CHECK_MESSAGE((veq(tr(target), 2.5f, 0, 0)), ("tick(0.25) animates translation to (2.5,0,0)"));

  ctx.tick(1.0);
  CHECK_MESSAGE((veq(tr(target), 10, 0, 0)), ("tick(1.0) animates translation to (10,0,0) (clamped end)"));
}

TEST_CASE("animation: warmed routes keep their snapshot and share admission with nested events") {
  TimeSensor clock;
  clock.setLoop(true);
  PositionInterpolator path;
  path.setKey({0, 1});
  path.setKeyValue({{0, 0, 0}, {8, 0, 0}});
  Transform first, second;
  X3DExecutionContext ctx;
  auto clocks = std::make_shared<TimeSensorSystem>();
  clocks->attach(&clock, ctx);
  ctx.addSystem(clocks);
  InterpolatorSystem<PositionInterpolator, SFVec3f> positions(lerpVec3);
  positions.attach(&path, ctx);
  ctx.addRoute({&clock, "fraction_changed"}, {&path, "set_fraction"});
  ctx.addRoute({&path, "value_changed"}, {&first, "set_translation"});
  ctx.tick(0);

  std::vector<std::string> writes;
  ctx.addFieldWriteListener([&](const auto &e) {
    writes.emplace_back(e.field);
    if (e.node == &path && e.field == "value_changed" && e.time == 0.25) {
      CHECK(std::any_cast<SFVec3f>(e.value).x == 2);
      CHECK(path.getValue_changed().x == 2);
      CHECK(ctx.dirtyTracker().flags(&path) == DirtyField);
      ctx.removeRoute({&path, "value_changed"}, {&first, "translation"});
      ctx.addRoute({&path, "value_changed"}, {&second, "translation"});
      // The input is another occurrence. Its generated output and this
      // boxed output compete with the value already admitted above.
      ctx.postEvent(&path, "set_fraction", 0.875f);
      ctx.postOutputEvent(&path, "value_changed", SFVec3f{9, 0, 0});
      ctx.process();
    }
  });
  ctx.tick(0.25);
  CHECK(writes == std::vector<std::string>{"elapsedTime", "time", "fraction_changed",
                                          "set_fraction", "value_changed", "set_fraction", "translation"});
  CHECK(first.getTranslation().x == 2);
  CHECK(second.getTranslation().x == 0);
  CHECK(path.getValue_changed().x == 2);
  CHECK(ctx.dirtyTracker().flags(&first) == DirtyLocalTransform);
  ctx.tick(0.5);
  CHECK(first.getTranslation().x == 2);
  CHECK(second.getTranslation().x == 4);
}

TEST_CASE("animation: a fraction handler subscribes after a cached listener miss") {
  TimeSensor clock;
  clock.setLoop(true);
  PositionInterpolator path;
  X3DExecutionContext ctx;
  auto clocks = std::make_shared<TimeSensorSystem>();
  clocks->attach(&clock, ctx);
  ctx.addSystem(clocks);
  ctx.addRoute({&clock, "fraction_changed"}, {&path, "set_fraction"});
  ctx.addNodeFieldWriteListener(&clock, [](const FieldAddress &) {});
  ctx.tick(0);
  ctx.tick(0.25);

  std::vector<float> writes;
  X3DExecutionContext::ListenerId id = 0;
  path.setOnSet_fractionHandler([&](float f) {
    if (f == 0.5f)
      id = ctx.addNodeFieldWriteListener(&path, [&](const X3DExecutionContext::FieldEvent &event) {
        writes.push_back(std::any_cast<float>(event.value));
      });
  });
  ctx.tick(0.5);
  REQUIRE(ctx.removeListener(id));
  ctx.tick(0.75);
  CHECK(writes == std::vector<float>{0.5f});
}

TEST_CASE("animation: a listener can filter the remaining clock sample and replace an input handler") {
  TimeSensor clock;
  clock.setLoop(true);
  PositionInterpolator path;
  X3DExecutionContext ctx;
  auto clocks = std::make_shared<TimeSensorSystem>();
  clocks->attach(&clock, ctx);
  ctx.addSystem(clocks);
  ctx.addRoute({&clock, "fraction_changed"}, {&path, "set_fraction"});
  ctx.tick(0);
  std::vector<float> inputs;
  path.setOnSet_fractionHandler([&](float f) { inputs.push_back(f); });
  ctx.tick(0.25);
  ctx.addFieldWriteListener([&](const auto &e) {
    if (e.node == &clock && e.field == "elapsedTime") {
      ctx.addInputFilter([&](const FieldAddress &a, const std::any &value) {
        if (a.node != &clock || a.field != "fraction_changed") return true;
        CHECK(std::any_cast<float>(value) == 0.5f);
        return false;
      });
    }
  });
  ctx.tick(0.5);
  CHECK(clock.getTime() == 0.5);
  CHECK(clock.getFraction_changed() == 0.25f);
  CHECK(inputs == std::vector<float>{0.25f});
}

TEST_CASE("animation: rotation fan-out survives queue growth and a change to three sinks") {
  TimeSensor clock;
  clock.setLoop(true);
  OrientationInterpolator spin;
  spin.setKey({0, 1});
  spin.setKeyValue({{0, 1, 0, 0}, {0, 1, 0, 1}});
  Transform a, b, c;
  std::vector<Transform> extra(100);
  X3DExecutionContext ctx;
  auto clocks = std::make_shared<TimeSensorSystem>();
  clocks->attach(&clock, ctx);
  ctx.addSystem(clocks);
  InterpolatorSystem<OrientationInterpolator, SFRotation> rotations(slerpRotation);
  rotations.attach(&spin, ctx);
  ctx.addRoute({&clock, "fraction_changed"}, {&spin, "set_fraction"});
  ctx.addRoute({&spin, "value_changed"}, {&a, "set_rotation"});
  ctx.addRoute({&spin, "value_changed"}, {&b, "rotation"});
  ctx.tick(0);
  std::vector<X3DNode *> order;
  ctx.observe(&spin, "value_changed", [&](const auto &e) {
    CHECK(std::any_cast<SFRotation>(e.value) == spin.getValue_changed());
    if (e.time != 0.25) return;
    for (auto &node : extra) ctx.postEvent(&node, "translation", SFVec3f{1, 0, 0});
    ctx.addRoute({&spin, "value_changed"}, {&c, "rotation"});
  });
  for (auto *node : {&a, &b, &c})
    ctx.addNodeFieldWriteListener(node, [&](const auto &e) {
      CHECK(std::any_cast<SFRotation>(e.value) == spin.getValue_changed());
      order.push_back(e.node);
    });
  ctx.tick(0.25);
  CHECK(order == std::vector<X3DNode *>{&a, &b});
  CHECK(extra.back().getTranslation().x == 1);
  order.clear();
  ctx.tick(0.5);
  CHECK(order == std::vector<X3DNode *>{&a, &b, &c});
  CHECK(c.getRotation() == spin.getValue_changed());
}

TEST_CASE("animation: nested rebinding keeps the original short fan-out and shares its edge stamps") {
  TimeSensor clock;
  clock.setLoop(true);
  PositionInterpolator source, retained, removed;
  std::vector<PositionInterpolator> added(150);
  X3DExecutionContext ctx;
  auto clocks = std::make_shared<TimeSensorSystem>();
  clocks->attach(&clock, ctx);
  ctx.addSystem(clocks);
  const FieldAddress input{&source, "set_fraction"};
  ctx.addRoute({&clock, "fraction_changed"}, input);
  ctx.addRoute(input, {&retained, "set_fraction"});
  ctx.addRoute(input, {&removed, "set_fraction"});
  ctx.tick(0);

  std::vector<float> first, second, last;
  retained.setOnSet_fractionHandler([&](float f) { first.push_back(f); });
  removed.setOnSet_fractionHandler([&](float f) { second.push_back(f); });
  added.back().setOnSet_fractionHandler([&](float f) { last.push_back(f); });
  source.setOnSet_fractionHandler([&](float f) {
    if (f != .25f) return;
    ctx.removeRoute(input, {&removed, "set_fraction"});
    for (auto &node : added) ctx.addRoute(input, {&node, "set_fraction"});
    ctx.postEvent(&source, "set_fraction", .75f);
    ctx.process();
  });
  ctx.tick(.25);
  // The nested drain fired the retained edge already. The removed edge
  // still belongs to the outer delivery, even after the edge table grew.
  CHECK(first == std::vector<float>{.75f});
  CHECK(second == std::vector<float>{.25f});
  CHECK(last == std::vector<float>{.75f});
  ctx.tick(.5);
  CHECK(first == std::vector<float>{.75f, .5f});
  CHECK(second == std::vector<float>{.25f});
  CHECK(last == std::vector<float>{.75f, .5f});
}

// One value per tick of a clock -> track -> target chain, with the dirty bits.
// A delivery tap keeps every event on the reflected path.
struct Track {
  const char *type, *values;
  X3DFieldType valuesType;
  const char *output = "value_changed";
};
std::vector<std::string> playTrack(const Track &track, const char *targetType, const char *sink, bool reflected) {
  TimeSensor clock;
  clock.setLoop(true);
  const auto node = createX3DNode(track.type), target = createX3DNode(targetType);
  REQUIRE(node);
  REQUIRE(target);
  const bool ease = std::string_view(track.type) == "EaseInEaseOut";
  findField(*node, "key")->set(*node, MFFloat{0, .4f, 1});
  findField(*node, ease ? "easeInEaseOut" : "keyValue")
      ->set(*node, codec::parseValue(track.valuesType, track.values));

  X3DExecutionContext ctx;
  auto clocks = std::make_shared<TimeSensorSystem>();
  clocks->attach(&clock, ctx);
  ctx.addSystem(clocks);
  const auto tracks = makeInterpolatorSystems();
  for (const auto &system : tracks) system->attach(node.get(), ctx);
  if (reflected) ctx.addDeliveryTap([](const FieldAddress &, const std::any &, bool) {});
  ctx.addRoute({&clock, "fraction_changed"}, {node.get(), "set_fraction"});
  ctx.addRoute({node.get(), track.output}, {target.get(), sink});

  std::vector<std::string> seen;
  const auto *output = findField(*node, track.output), *input = findField(*target, sink);
  ctx.observe(target.get(), sink, [&](const auto &e) {
    seen.push_back("event " + codec::formatValue(e.type(), e.value));
  });
  for (const double now : {0., .1, .25, .5, .5, .9}) {
    ctx.tick(now);
    seen.push_back(codec::formatValue(output->type, output->get(*node)) + " | " +
                   codec::formatValue(input->type, input->get(*target)) + " | " +
                   std::to_string(ctx.dirtyTracker().flags(target.get())));
  }
  return seen;
}

TEST_CASE("animation: typed and reflected delivery agree for every animated field") {
  const Track scalar{"ScalarInterpolator", "0 0.75 0.25", X3DFieldType::MFFloat},
      splineScalar{"SplineScalarInterpolator", "0 0.75 0.25", X3DFieldType::MFFloat},
      ease{"EaseInEaseOut", "0 0.5 0.25 0.5 0.5 0", X3DFieldType::MFVec2f, "modifiedFraction_changed"},
      color{"ColorInterpolator", "1 0 0 0 1 0.5 0 0 1", X3DFieldType::MFColor},
      position{"PositionInterpolator", "1 1 1 2 3 4 5 6 7", X3DFieldType::MFVec3f},
      spline{"SplinePositionInterpolator", "1 1 1 2 3 4 5 6 7", X3DFieldType::MFVec3f},
      flat{"PositionInterpolator2D", "0 1 2 3 4 5", X3DFieldType::MFVec2f},
      splineFlat{"SplinePositionInterpolator2D", "0 1 2 3 4 5", X3DFieldType::MFVec2f},
      turn{"OrientationInterpolator", "0 1 0 0 0 1 0 1 1 0 0 1", X3DFieldType::MFRotation},
      squad{"SquadOrientationInterpolator", "0 1 0 0 0 1 0 1 1 0 0 1", X3DFieldType::MFRotation};
  const auto agree = [](const Track &track, const char *type, std::initializer_list<const char *> sinks) {
    for (const char *sink : sinks) {
      CAPTURE(track.type);
      CAPTURE(type);
      CAPTURE(sink);
      const auto typed = playTrack(track, type, sink, false);
      CHECK(typed == playTrack(track, type, sink, true));
      CHECK(typed.size() > 6); // events arrived
    }
  };
  for (const auto &track : {scalar, splineScalar, ease}) {
    agree(track, "Material", {"ambientIntensity", "shininess", "transparency"});
    agree(track, "PhysicalMaterial", {"metallic", "roughness", "transparency"});
    agree(track, "UnlitMaterial", {"transparency"});
    agree(track, "TextureTransform", {"rotation"});
  }
  agree(color, "Material", {"diffuseColor", "emissiveColor", "specularColor"});
  agree(color, "PhysicalMaterial", {"baseColor", "emissiveColor"});
  agree(color, "UnlitMaterial", {"emissiveColor"});
  for (const auto &track : {position, spline})
    for (const char *type : {"Transform", "HAnimJoint"})
      agree(track, type, {"translation", "scale", "center"});
  for (const auto &track : {turn, squad})
    for (const char *type : {"Transform", "HAnimJoint"})
      agree(track, type, {"rotation", "scaleOrientation"});
  for (const auto &track : {flat, splineFlat})
    agree(track, "TextureTransform", {"translation", "center", "scale"});
}

TEST_CASE("animation: a routed scale moves the bound viewpoint and the parent bounds in the same tick") {
  const auto clock = std::make_shared<TimeSensor>();
  clock->setLoop(true);
  const auto grow = std::make_shared<PositionInterpolator>();
  grow->setKey({0, 1});
  grow->setKeyValue({{1, 1, 1}, {5, 5, 5}});
  const auto frame = std::make_shared<Transform>(), outer = std::make_shared<Transform>();
  const auto view = std::make_shared<Viewpoint>();
  view->setPosition({1, 0, 0});
  const auto shape = std::make_shared<Shape>();
  shape->setGeometry(std::make_shared<Box>());
  frame->setChildren({view, shape});
  outer->setChildren({frame});
  Scene scene;
  scene.rootNodes = {clock, grow, outer};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  auto clocks = std::make_shared<TimeSensorSystem>();
  clocks->attach(clock.get(), ctx);
  ctx.addSystem(clocks);
  const auto tracks = makeInterpolatorSystems();
  for (const auto &system : tracks) system->attach(grow.get(), ctx);
  ctx.addRoute({clock.get(), "fraction_changed"}, {grow.get(), "set_fraction"});
  ctx.addRoute({grow.get(), "value_changed"}, {frame.get(), "scale"});
  ctx.tick(0);
  for (const auto &[now, scale] : {std::pair{.25, 2.f}, std::pair{.5, 3.f}, std::pair{.75, 4.f}}) {
    // The camera frame is memoized before the write reaches it.
    CHECK(ctx.boundViewpointWorldPose().m[12] == scale - 1);
    ctx.tick(now);
    CHECK(ctx.boundViewpointWorldPose().m[12] == scale);
    CHECK(ctx.localBounds(outer.get()).max.x == scale);
  }
}

TEST_CASE("animation: consecutive writes of one node keep every dirty bit") {
  TimeSensor clock;
  clock.setLoop(true);
  PositionInterpolator path;
  path.setKey({0, 1});
  path.setKeyValue({{0, 0, 0}, {1, 1, 1}});
  Transform target;
  X3DExecutionContext ctx;
  auto clocks = std::make_shared<TimeSensorSystem>();
  clocks->attach(&clock, ctx);
  ctx.addSystem(clocks);
  const auto tracks = makeInterpolatorSystems();
  for (const auto &system : tracks) system->attach(&path, ctx);
  ctx.addRoute({&clock, "fraction_changed"}, {&path, "set_fraction"});
  ctx.addRoute({&path, "value_changed"}, {&target, "translation"});
  ctx.addRoute({&path, "value_changed"}, {&target, "scale"});
  for (const double now : {0., .25, .5}) {
    ctx.tick(now);
    CHECK(ctx.dirtyTracker().flags(&target) == DirtyLocalTransform);
    CHECK(target.getScale() == target.getTranslation());
  }
}

TEST_CASE("animation: an IntegerTrigger hears only its own integerKey") {
  IntegerTrigger first, second;
  X3DExecutionContext ctx;
  IntegerTriggerSystem triggers;
  triggers.attach(&first, ctx);
  triggers.attach(&second, ctx);
  std::vector<std::pair<X3DNode *, SFInt32>> sent;
  for (auto *node : {&first, &second})
    ctx.observe(node, "triggerValue", [&](const auto &e) {
      sent.emplace_back(e.node, std::any_cast<SFInt32>(e.value));
    });
  ctx.postEvent(&first, "integerKey", SFInt32{7});
  ctx.tick(0);
  CHECK(sent == std::vector<std::pair<X3DNode *, SFInt32>>{{&first, 7}});
  triggers.detach(&first, ctx);
  ctx.postEvent(&first, "integerKey", SFInt32{8});
  ctx.postEvent(&second, "integerKey", SFInt32{9});
  ctx.tick(1);
  CHECK(sent == std::vector<std::pair<X3DNode *, SFInt32>>{{&first, 7}, {&second, 9}});
}

} // namespace

