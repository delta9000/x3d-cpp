#include "doctest/doctest.h"
// Keyboard-driven sensor outputs and enabled gating (§21).

#include "KeyDeviceSensorSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/KeySensor.hpp"
#include "x3d/nodes/StringSensor.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/WorldInfo.hpp"

#include "X3DFieldAddress.hpp"

#include "X3DDocument.hpp" // out-of-line Scene::addRootNode
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <memory>
#include <string>

using namespace x3d;
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {
// Attach a system to a node + register it, then drive one tick after pushing
// input. tick() runs the System's update (which seeds events) then drains the
// cascade (writing the output fields).
template <class NodeT>
std::shared_ptr<KeyDeviceSensorSystem> wire(X3DExecutionContext &ctx, NodeT *n) {
  auto sys = std::make_shared<KeyDeviceSensorSystem>();
  sys->attach(n, ctx);
  ctx.addSystem(sys);
  return sys;
}

// KeySensor character + isActive
TEST_CASE("key device sensor: keysensor character") {
  auto n = std::make_shared<KeySensor>();
  X3DExecutionContext ctx;
  wire(ctx, n.get());

  ctx.keys().pushCharacter("a", /*down=*/true);
  ctx.tick(1.0);
  CHECK_MESSAGE((n->getKeyPress() == "a"), ("KeySensor key down -> keyPress='a'"));
  CHECK_MESSAGE((n->getIsActive() == true), ("KeySensor key down -> isActive=TRUE"));

  ctx.keys().pushCharacter("a", /*down=*/false);
  ctx.tick(2.0);
  CHECK_MESSAGE((n->getKeyRelease() == "a"), ("KeySensor key up -> keyRelease='a'"));
  CHECK_MESSAGE((n->getIsActive() == false), ("KeySensor key up -> isActive=FALSE"));
}

TEST_CASE("KeySensor reports isActive once when enabled and pressed in the same tick") {
  KeySensor key;
  TimeSensor target;
  key.setEnabled(false);
  target.setEnabled(false);
  X3DExecutionContext ctx;
  wire(ctx, &key);
  ctx.addRoute({&key, "isActive"}, {&target, "set_enabled"});
  std::vector<bool> reports;
  ctx.observe(&key, "isActive", [&](const auto &event) {
    reports.push_back(std::any_cast<bool>(event.value));
  });

  REQUIRE(ctx.postEvent(&key, "set_enabled", true) == FieldWriteResult::Ok);
  ctx.keys().pushCharacter("a", true);
  ctx.tick(1.0);
  CHECK(reports == std::vector<bool>{true});
  CHECK(key.getIsActive());
  CHECK(target.getEnabled());

  ctx.keys().pushCharacter("a", false);
  ctx.tick(2.0);
  CHECK(reports == std::vector<bool>{true, false});
  CHECK_FALSE(key.getIsActive());
  CHECK_FALSE(target.getEnabled());
}

TEST_CASE("a release or terminator wins over keyboard activation in the same tick") {
  for (const bool typing : {false, true}) {
    CAPTURE(typing);
    KeySensor key;
    StringSensor text;
    X3DKeyDeviceSensorNode *sensor = typing ? static_cast<X3DKeyDeviceSensorNode *>(&text) : &key;
    TimeSensor target;
    sensor->setEnabled(false);
    X3DExecutionContext ctx;
    wire(ctx, sensor);
    ctx.addRoute({sensor, "isActive"}, {&target, "set_enabled"});
    std::vector<bool> reports;
    ctx.observe(sensor, "isActive", [&](const auto &event) {
      reports.push_back(std::any_cast<bool>(event.value));
    });

    REQUIRE(ctx.postEvent(sensor, "set_enabled", true) == FieldWriteResult::Ok);
    ctx.keys().pushCharacter("a", true);
    if (typing) ctx.keys().pushTerminator();
    else ctx.keys().pushCharacter("a", false);
    ctx.tick(1.0);
    if (typing) CHECK(text.getFinalText() == "a");
    else CHECK(key.getKeyRelease() == "a");
    CHECK(reports == std::vector<bool>{false});
    CHECK_FALSE(sensor->getIsActive());
    CHECK_FALSE(target.getEnabled());

    ctx.keys().pushCharacter("b", true);
    ctx.tick(2.0);
    CHECK(reports == std::vector<bool>{false, true});
    CHECK(sensor->getIsActive());
    CHECK(target.getEnabled());
  }
}

// action keys (Table 21.2)
TEST_CASE("key device sensor: keysensor action key") {
  auto n = std::make_shared<KeySensor>();
  X3DExecutionContext ctx;
  wire(ctx, n.get());

  ctx.keys().pushActionKey(17, /*down=*/true); // up = 17
  ctx.tick(1.0);
  CHECK_MESSAGE((n->getActionKeyPress() == 17), ("KeySensor action down -> actionKeyPress=17 (UP)"));
  ctx.keys().pushActionKey(17, /*down=*/false);
  ctx.tick(2.0);
  CHECK_MESSAGE((n->getActionKeyRelease() == 17), ("KeySensor action up -> actionKeyRelease=17"));
}

// modifier keys
TEST_CASE("key device sensor: keysensor modifiers") {
  auto n = std::make_shared<KeySensor>();
  X3DExecutionContext ctx;
  wire(ctx, n.get());

  ctx.keys().pushModifierKey(1, /*down=*/true); // 1=shift
  ctx.tick(1.0);
  CHECK_MESSAGE((n->getShiftKey() == true), ("KeySensor shift down -> shiftKey=TRUE"));
  ctx.keys().pushModifierKey(1, /*down=*/false);
  ctx.tick(2.0);
  CHECK_MESSAGE((n->getShiftKey() == false), ("KeySensor shift up -> shiftKey=FALSE"));
  ctx.keys().pushModifierKey(2, /*down=*/true); // 2=control
  ctx.tick(3.0);
  CHECK_MESSAGE((n->getControlKey() == true), ("KeySensor control down -> controlKey=TRUE"));
  ctx.keys().pushModifierKey(3, /*down=*/true); // 3=alt
  ctx.tick(4.0);
  CHECK_MESSAGE((n->getAltKey() == true), ("KeySensor alt down -> altKey=TRUE"));
}

// enabled gate
TEST_CASE("key device sensor: keysensor disabled") {
  auto n = std::make_shared<KeySensor>();
  n->setEnabled(SFBool{false});
  n->emitKeyPress(SFString{"sentinel"});
  X3DExecutionContext ctx;
  wire(ctx, n.get());
  ctx.keys().pushCharacter("a", true);
  ctx.tick(1.0);
  CHECK_MESSAGE((n->getKeyPress() == "sentinel"), ("KeySensor enabled=FALSE -> no keyPress"));
}

// StringSensor accumulate + isActive
TEST_CASE("key device sensor: stringsensor accumulate") {
  auto n = std::make_shared<StringSensor>();
  X3DExecutionContext ctx;
  wire(ctx, n.get());

  ctx.keys().pushCharacter("h", true);
  ctx.tick(1.0);
  CHECK_MESSAGE((n->getIsActive() == true), ("StringSensor first char -> isActive=TRUE"));
  CHECK_MESSAGE((n->getEnteredText() == "h"), ("StringSensor -> enteredText='h'"));
  ctx.keys().pushCharacter("i", true);
  ctx.tick(2.0);
  CHECK_MESSAGE((n->getEnteredText() == "hi"), ("StringSensor accumulates -> enteredText='hi'"));
}

// StringSensor terminator (finalText + reset + isActive `FALSE`)
TEST_CASE("key device sensor: stringsensor terminate") {
  auto n = std::make_shared<StringSensor>();
  X3DExecutionContext ctx;
  wire(ctx, n.get());

  ctx.keys().pushCharacter("h", true);
  ctx.keys().pushCharacter("i", true);
  ctx.tick(1.0);
  ctx.keys().pushTerminator();
  ctx.tick(2.0);
  CHECK_MESSAGE((n->getFinalText() == "hi"), ("StringSensor terminator -> finalText='hi'"));
  CHECK_MESSAGE((n->getIsActive() == false), ("StringSensor terminator -> isActive=FALSE"));
  // After termination the accumulator resets: a new char starts fresh.
  ctx.keys().pushCharacter("x", true);
  ctx.tick(3.0);
  CHECK_MESSAGE((n->getEnteredText() == "x"), ("StringSensor resets after finalText -> enteredText='x'"));
}

// StringSensor deletion (deletionAllowed)
TEST_CASE("key device sensor: stringsensor deletion") {
  auto n = std::make_shared<StringSensor>(); // deletionAllowed defaults `TRUE`
  X3DExecutionContext ctx;
  wire(ctx, n.get());
  ctx.keys().pushCharacter("a", true);
  ctx.keys().pushCharacter("b", true);
  ctx.keys().pushDeletion();
  ctx.tick(1.0);
  CHECK_MESSAGE((n->getEnteredText() == "a"), ("StringSensor deletion removes last char -> 'a'"));

  auto m = std::make_shared<StringSensor>();
  m->setDeletionAllowed(SFBool{false});
  X3DExecutionContext ctx2;
  wire(ctx2, m.get());
  ctx2.keys().pushCharacter("a", true);
  ctx2.keys().pushDeletion();
  ctx2.tick(1.0);
  CHECK_MESSAGE((m->getEnteredText() == "a"), ("StringSensor deletionAllowed=FALSE ignores deletion -> 'a'"));
}

// batched tick: a field's ROUTE gets the last value (last-wins coalesce)
// Two same-field events in one tick must produce one net event; the field and
// its ROUTE consumers must agree on the last value (§4.4.8.3 one-event-per-field-
// per-timestamp). Verified through a ROUTE because the field itself is last-wins
// either way — only the routed fan-out exposes the first-vs-last bug.
TEST_CASE("key device sensor: keysensor batched route last wins") {
  auto ks = std::make_shared<KeySensor>();
  auto sink = std::make_shared<TimeSensor>(); // enabled (SFBool inputOutput) default `TRUE`
  X3DExecutionContext ctx;
  wire(ctx, ks.get());
  ctx.addRoute(FieldAddress{ks.get(), "isActive"}, FieldAddress{sink.get(), "enabled"});
  // Press then release 'a' in one tick: isActive `TRUE` then `FALSE` -> net `FALSE`.
  ctx.keys().pushCharacter("a", true);
  ctx.keys().pushCharacter("a", false);
  ctx.tick(1.0);
  CHECK_MESSAGE((sink->getEnabled() == false), ("KeySensor batched tick: isActive ROUTE gets the LAST value (FALSE), not the first"));
}

// production wiring: attachKeyDeviceSensors
TEST_CASE("key device sensor: attach key device sensors") {
  auto ks = createX3DNode("KeySensor");
  Scene scene;
  scene.addRootNode(ks);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachKeyDeviceSensors(scene, ctx); // production wiring — no manual attach
  ctx.keys().pushCharacter("z", true);
  ctx.tick(1.0);
  SFString kp;
  for (auto &f : ks->fields())
    if (f.x3dName == "keyPress" && f.get) kp = std::any_cast<SFString>(f.get(*ks));
  CHECK_MESSAGE((kp == "z"), ("attachKeyDeviceSensors wires KeySensor (keyPress='z')"));
}

} // namespace


TEST_CASE("StringSensor deletion removes one UTF-8 character") {
  auto sensor = std::make_shared<StringSensor>();
  X3DExecutionContext ctx;
  wire(ctx, sensor.get());
  ctx.keys().pushCharacter("a", true);
  ctx.keys().pushCharacter("\xC3\xA9", true); // U+00E9, encoded in two bytes
  ctx.tick(1.0);
  REQUIRE(sensor->getEnteredText() == "a\xC3\xA9");
  ctx.keys().pushDeletion();
  ctx.tick(2.0);
  CHECK(sensor->getEnteredText() == "a");
}

TEST_CASE("StringSensor enteredText field resets silently at termination") {
  auto sensor = std::make_shared<StringSensor>();
  auto sink = std::make_shared<WorldInfo>();
  X3DExecutionContext ctx;
  wire(ctx, sensor.get());
  ctx.addRoute(FieldAddress{sensor.get(), "enteredText"},
               FieldAddress{sink.get(), "title"});
  ctx.keys().pushCharacter("a", true);
  ctx.tick(1.0);
  REQUIRE(sensor->getEnteredText() == "a");
  ctx.keys().pushTerminator();
  ctx.tick(2.0);
  CHECK(sensor->getFinalText() == "a");
  CHECK(sensor->getEnteredText().empty());
  CHECK(sink->getTitle() == "a"); // reset has no enteredText event
}
