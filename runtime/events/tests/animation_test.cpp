#include "doctest/doctest.h"
// animation_test.cpp
// End-to-end proof that the event foundation drives a real X3D animation:
// a clock tick drives a TimeSensor, whose fraction_changed ROUTEs to a
// PositionInterpolator, whose value_changed ROUTEs to a Transform's translation.
// This exercises every layer: clock -> system update -> outputOnly emit ->
// cascade -> inputOnly handler -> outputOnly emit -> cascade -> inputOutput sink.

#include "InterpolatorSystem.hpp"
#include "Interpolation.hpp"
#include "TimeSensorSystem.hpp"
#include "X3DExecutionContext.hpp"

#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"

#include <memory>
#include <string>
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

} // namespace

