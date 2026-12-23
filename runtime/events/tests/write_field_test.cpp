// Reflective writes update storage, notify listeners, and mark the node dirty
// for propagation after systems and the cascade drain. Hosts can write between
// ticks and systems can write during update().
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"
#include "DirtyTracker.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DDocument.hpp" // out-of-line Scene::addRootNode
#include "SaiContext.hpp"
#include "x3d/nodes/Script.hpp"
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::addChild;
using x3d::test::feq;

template <typename T>
static T getField(X3DNode& n, const char* name) {
  for (const auto& f : n.fields())
    if (f.x3dName == name && f.get)
      return std::any_cast<T>(f.get(n));
  return T{};
}

// One-shot System: on the first update, calls ctx.writeField with the given
// value.  Arms a flag so it only fires once.
struct WriteOnceSystem : System {
  X3DNode* target;
  std::string fieldName;
  std::any value;
  bool fired = false;

  WriteOnceSystem(X3DNode* t, const char* f, std::any v)
      : target(t), fieldName(f), value(std::move(v)) {}

  FieldWriteResult result = FieldWriteResult::Ok; // outcome of the one write.

  void attach(X3DNode*, X3DExecutionContext&) override {}
  void update(double /*now*/, X3DExecutionContext& ctx) override {
    if (!fired) {
      result = ctx.writeField(target, fieldName, value);
      fired = true;
    }
  }
};

TEST_CASE("StaticGroup protects descendants through SDK writes and events") {
  auto fixed = createX3DNode("StaticGroup");
  auto inner = createX3DNode("StaticGroup");
  auto child = createX3DNode("Transform");
  child->setDEF("Child");
  addChild(inner, child);
  addChild(fixed, inner);
  auto outside = createX3DNode("Transform");
  auto clock = createX3DNode("TimeSensor");
  addChild(fixed, clock);
  Scene scene;
  scene.addRootNode(fixed);
  scene.addRootNode(outside);
  scene.define("Child", child);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  unsigned events = 0;
  ctx.observe(child.get(), "translation", [&](const auto &) { ++events; });
  ctx.observe(clock.get(), "isActive", [&](const auto &) { ++events; });
  const auto target = scene.resolve("Child");
  REQUIRE(target == child);
  const SFVec3f moved{2, 3, 4};

  CHECK(ctx.writeField(target.get(), "translation", std::any(moved)) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(target.get(), "set_translation", std::any(moved)) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(fixed.get(), "children", std::any(MFNode{})) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(fixed.get(), "bboxCenter", std::any(moved)) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(fixed.get(), "bboxSize", std::any(moved)) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(fixed.get(), "visible", std::any(SFBool{false})) == FieldWriteResult::Ok);
  CHECK_FALSE(getField<SFBool>(*fixed, "visible"));

  Script script;
  script.setDirectOutputUnchecked(true);
  SaiContext sai(ctx, script, "test", "1");
  sai.setField(target, "translation", moved);
  sai.commitDirectWrites();
  CHECK_THROWS_AS(sai.addRoute(outside.get(), "translation_changed", target.get(), "set_translation"),
                  std::invalid_argument);
  ctx.addRoute({outside.get(), "translation"}, {target.get(), "translation"});
  ctx.addRoute({target.get(), "translation"}, {outside.get(), "translation"});
  CHECK(ctx.graph().routeCount() == 0);
  ctx.postOutputEvent(clock.get(), "isActive", std::any(SFBool{true}));
  std::vector<X3DExecutionContext::IngressOutcome> outcomes;
  ctx.tick(1.0, nullptr, {{{target.get(), "translation"}, moved}}, &outcomes);
  CHECK(outcomes == std::vector{X3DExecutionContext::IngressOutcome::Filtered});
  CHECK(events == 0);
  CHECK_FALSE(getField<SFBool>(*clock, "isActive"));
  CHECK(getField<SFVec3f>(*target, "translation") == SFVec3f{});
  CHECK(getField<MFNode>(*fixed, "children").size() == 2);
}

TEST_CASE("StaticGroup freezes newly placed descendants and rejects cross-boundary inserts") {
  auto live = createX3DNode("Group");
  auto existing = createX3DNode("Transform");
  addChild(live, existing);
  Scene scene;
  scene.addRootNode(live);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  auto imported = createX3DNode("StaticGroup");
  auto frozen = createX3DNode("Transform");
  addChild(imported, frozen);
  CHECK(ctx.writeField(live.get(), "addChildren", std::any(MFNode{imported})) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(frozen.get(), "translation", std::any(SFVec3f{1, 0, 0})) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(live.get(), "addChildren", std::any(MFNode{frozen})) == FieldWriteResult::Filtered);
  CHECK_FALSE(ctx.addRootNode(scene, frozen));

  auto crossing = createX3DNode("StaticGroup");
  addChild(crossing, existing);
  CHECK(ctx.writeField(live.get(), "addChildren", std::any(MFNode{crossing})) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(existing.get(), "translation", std::any(SFVec3f{2, 0, 0})) == FieldWriteResult::Ok);
  CHECK(getField<MFNode>(*live, "children") == MFNode{existing, imported});
  CHECK(ctx.writeField(live.get(), "removeChildren", std::any(MFNode{imported})) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(frozen.get(), "translation", std::any(SFVec3f{3, 0, 0})) == FieldWriteResult::DetachedNode);
}

TEST_CASE("StaticGroup enforces placement order in retained input batches") {
  auto live = createX3DNode("Group");
  auto holder = createX3DNode("Group");
  auto fixed = createX3DNode("StaticGroup");
  auto child = createX3DNode("Transform");
  auto later = createX3DNode("Group");
  auto outside = createX3DNode("Transform");
  auto crossing = createX3DNode("StaticGroup");
  addChild(fixed, child);
  addChild(crossing, outside);
  addChild(live, later);
  Scene scene;
  scene.addRootNode(live);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  std::vector<X3DExecutionContext::IngressOutcome> outcomes;
  using Outcome = X3DExecutionContext::IngressOutcome;
  unsigned childEvents = 0;
  ctx.observe(child.get(), "translation", [&](const auto &) { ++childEvents; });
  ctx.tick(1.0, nullptr,
           {{{child.get(), "translation"}, SFVec3f{1, 0, 0}},
            {{live.get(), "children"}, MFNode{holder, later}},
            {{holder.get(), "children"}, MFNode{fixed, outside}},
            {{child.get(), "translation"}, SFVec3f{2, 0, 0}},
            {{later.get(), "children"}, MFNode{child}},
            {{later.get(), "children"}, MFNode{crossing}}}, &outcomes);
  CHECK(outcomes == std::vector{Outcome::Applied, Outcome::Applied, Outcome::Applied,
                                Outcome::Filtered, Outcome::Filtered, Outcome::Filtered});
  CHECK(getField<SFVec3f>(*child, "translation") == SFVec3f{1, 0, 0});
  CHECK(ctx.isStaticDescendant(child.get()));
  CHECK_FALSE(ctx.isStaticDescendant(outside.get()));
  CHECK(getField<MFNode>(*later, "children").empty());
  CHECK(childEvents == 0);

  ctx.tick(2.0, {{{live.get(), "children"}, MFNode{later}}});
  CHECK(ctx.writeField(child.get(), "translation", std::any(SFVec3f{3, 0, 0})) == FieldWriteResult::DetachedNode);
}

// test 1: writeField on a Transform's translation (from a System::update)
// marks DirtyLocalTransform + DirtyWorldTransform and updates the
// world transform — parity with the cascade path.
TEST_CASE("write field: writing a Transform translation marks it dirty") {
  auto root = createX3DNode("Transform");
  auto T = createX3DNode("Transform");
  addChild(root, T);
  Scene scene; scene.addRootNode(root);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  const SFVec3f newTrans{3.0f, 0.0f, 0.0f};
  ctx.addSystem(std::make_shared<WriteOnceSystem>(T.get(), "translation",
                                                  std::any(newTrans)));
  ctx.tick(1.0);

  // (a) DirtyLocalTransform flagged (same as cascade would produce).
  CHECK((ctx.dirtyTracker().flags(T.get()) & DirtyLocalTransform));
  // (b) DirtyWorldTransform flagged (TransformSystem propagated it).
  CHECK((ctx.dirtyTracker().flags(T.get()) & DirtyWorldTransform));

  // (c) Field value actually updated.
  auto stored = getField<SFVec3f>(*T, "translation");
  CHECK((feq(stored.x, newTrans.x) && feq(stored.y, newTrans.y) && feq(stored.z, newTrans.z)));

  // (d) World transform reflects new translation.
  auto wp = ctx.worldTransform(T.get()).transformPoint({0, 0, 0});
  CHECK((feq(wp.x, 3.0f) && feq(wp.y, 0.0f) && feq(wp.z, 0.0f)));

  // Second tick: system no longer fires -> dirty set is empty.
  ctx.tick(2.0);
  CHECK((ctx.dirtyTracker().changedNodes().empty()));
}

TEST_CASE("write field: host aliases carry transform changes into the next tick") {
  auto transform = createX3DNode("Transform");
  Scene scene;
  scene.addRootNode(transform);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0);

  int notifications = 0;
  ctx.addNodeFieldWriteListener(transform.get(), [&](const FieldAddress &address) {
    CHECK(address.field == "translation");
    ++notifications;
  });

  std::string alias = "set_translation";
  SUBCASE("input alias") {}
  SUBCASE("output alias") { alias = "translation_changed"; }

  CHECK(ctx.writeField(transform.get(), alias, SFVec3f{3, 0, 0}) == FieldWriteResult::Ok);
  CHECK(notifications == 1);
  ctx.tick(1.0);
  CHECK((ctx.dirtyTracker().flags(transform.get()) & DirtyWorldTransform));
  CHECK(ctx.worldTransform(transform.get()).transformPoint({0, 0, 0}).x == 3.0f);
  ctx.tick(2.0);
  CHECK(ctx.dirtyTracker().changedNodes().empty());
}

TEST_CASE("write field: detaching a node discards its pending dirty marks") {
  auto root = createX3DNode("Transform");
  auto child = createX3DNode("Transform");
  addChild(root, child);
  Scene scene;
  scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0);

  REQUIRE(ctx.writeField(child.get(), "translation", SFVec3f{1, 0, 0}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(root.get(), "children", MFNode{}) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(child.get(), "translation", SFVec3f{2, 0, 0}) ==
        FieldWriteResult::DetachedNode);
  ctx.tick(1.0);
  CHECK(ctx.dirtyTracker().flags(child.get()) == DirtyNone);
}

// test 2: writeField on a non-transform field (Shape bboxSize) marks
// DirtyField | DirtyBounds (bboxSize is in classifyDirty's kBounds set).
TEST_CASE("write field: writing a non-transform field marks DirtyField") {
  auto shape = createX3DNode("Shape");
  Scene scene; scene.addRootNode(shape);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  ctx.addSystem(std::make_shared<WriteOnceSystem>(shape.get(), "bboxSize",
                                                  std::any(SFVec3f{1, 2, 3})));
  ctx.tick(1.0);
  CHECK((ctx.dirtyTracker().flags(shape.get()) & DirtyField));
  CHECK((ctx.dirtyTracker().flags(shape.get()) & DirtyBounds)); // bboxSize is in kBounds
}

TEST_CASE("write field: writing an unknown field is a no-op") {
  auto sphere = createX3DNode("Sphere");
  Scene scene; scene.addRootNode(sphere);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  ctx.addSystem(std::make_shared<WriteOnceSystem>(sphere.get(), "__nonexistent__",
                                                  std::any(0)));
  ctx.tick(1.0);
  CHECK((ctx.dirtyTracker().flags(sphere.get()) == DirtyNone));
}

// test 4: parity — writeField + tick produces identical dirty flags to
// postEvent + tick for a Transform translation.
TEST_CASE("write field: writeField and postEvent produce the same dirty flags") {
  const SFVec3f val{5.0f, 0.0f, 0.0f};

  // cascade path
  auto T_cascade = createX3DNode("Transform");
  Scene s1; s1.addRootNode(T_cascade);
  X3DExecutionContext ctx1;
  ctx1.buildSceneGraph(s1);
  ctx1.postEvent(T_cascade.get(), "translation", std::any(val));
  ctx1.tick(0.0);
  unsigned cascade_flags = ctx1.dirtyTracker().flags(T_cascade.get());

  // writeField path (via System::update)
  auto T_write = createX3DNode("Transform");
  Scene s2; s2.addRootNode(T_write);
  X3DExecutionContext ctx2;
  ctx2.buildSceneGraph(s2);
  ctx2.addSystem(std::make_shared<WriteOnceSystem>(T_write.get(), "translation",
                                                   std::any(val)));
  ctx2.tick(0.0);
  unsigned write_flags = ctx2.dirtyTracker().flags(T_write.get());

  CHECK((cascade_flags == write_flags));
}
TEST_CASE("writeField: every failure mode has its own answer") {
  X3DExecutionContext ctx;
  auto T = createX3DNode("Transform");

  SUBCASE("Ok — real field, right type") {
    CHECK(ctx.writeField(T.get(), "translation", std::any(SFVec3f{1, 2, 3})) ==
          FieldWriteResult::Ok);
    CHECK(feq(getField<SFVec3f>(*T, "translation").x, 1.0f));
  }

  SUBCASE("NullNode") {
    CHECK(ctx.writeField(nullptr, "translation", std::any(SFVec3f{1, 2, 3})) ==
          FieldWriteResult::NullNode);
  }

  SUBCASE("UnknownField — a typo is now distinguishable from a runtime bug") {
    CHECK(ctx.writeField(T.get(), "translatoin", std::any(SFVec3f{1, 2, 3})) ==
          FieldWriteResult::UnknownField);
    // The real field is untouched — a failed write changes nothing.
    CHECK(feq(getField<SFVec3f>(*T, "translation").x, 0.0f));
  }

  SUBCASE("outputOnly fields require an output event") {
    auto ts = createX3DNode("TouchSensor");
    CHECK(ctx.writeField(ts.get(), "isActive", true) == FieldWriteResult::NotWritable);
    CHECK_FALSE(getField<bool>(*ts, "isActive"));
    CHECK(ctx.dirtyTracker().flags(ts.get()) == DirtyNone);
  }

  SUBCASE("author-declared outputOnly fields are also unwritable") {
    auto script = createX3DNode("Script");
    ctx.authorFields().addAuthorField(script, {"out", X3DFieldType::SFBool,
                                               AccessType::OutputOnly, {}});
    CHECK(ctx.writeField(script.get(), "out", true) == FieldWriteResult::NotWritable);
    CHECK_FALSE(ctx.authorFields().getValue(*script, "out").has_value());
  }

  SUBCASE("a filtered alias leaves the field and observers untouched") {
    ctx.addInputFilter([&](const FieldAddress &address, const std::any &) {
      CHECK(address.node == T.get());
      CHECK(address.field == "translation");
      return false;
    });
    ctx.addFieldWriteListener([](const FieldAddress &) { FAIL("filtered write was observed"); });
    CHECK(ctx.writeField(T.get(), "set_translation", SFVec3f{1, 2, 3}) == FieldWriteResult::Filtered);
    CHECK(getField<SFVec3f>(*T, "translation").x == 0.0f);
    ctx.tick(1.0);
    CHECK(ctx.dirtyTracker().flags(T.get()) == DirtyNone);
  }

  SUBCASE("an undeclared Script field is UnknownField") {
    auto script = createX3DNode("Script");
    CHECK(ctx.writeField(script.get(), "myAuthorField", std::any(1.0f)) ==
          FieldWriteResult::UnknownField);
  }

  SUBCASE("TypeMismatch — contained, not thrown") {
    // Generated setters use unchecked any_cast<T>; writeField must contain its exception.
    CHECK_NOTHROW((void)ctx.writeField(T.get(), "translation", std::any(3.5f)));
    CHECK(ctx.writeField(T.get(), "translation", std::any(3.5f)) ==
          FieldWriteResult::TypeMismatch);
  }

  SUBCASE("a failed write leaves the dirty-tracker clean") {
    // The write is atomic w.r.t. failure: a node must never be flagged dirty for
    // a change that did not happen, or delta() reports phantom updates.
    (void)ctx.writeField(T.get(), "translatoin", std::any(SFVec3f{9, 9, 9}));
    (void)ctx.writeField(T.get(), "translation", std::any(3.5f));
    CHECK(ctx.dirtyTracker().flags(T.get()) == 0u);
  }
}

TEST_CASE("write field: an enum token in the spelling of X3D 4.0 is accepted and sent on in the current one") {
  const auto token = [](const X3DNode &node, const std::string &name) {
    for (const auto &info : node.fields())
      if (info.x3dName == name) return info.getEnumString(node);
    return std::string("no such field");
  };
  std::string type, field, older, current;
  SUBCASE("SFEnum") {
    type = "TextureCoordinateGenerator", field = "mode", older = "SPHERE-LOCAL", current = "SPHERE_LOCAL";
  }
  SUBCASE("MFEnum") {
    type = "CollisionCollection", field = "appliedParameters", older = "SLIP-1 SPEED_2", current = "SLIP_1 SPEED_2";
  }
  const auto from = createX3DNode(type), to = createX3DNode(type);
  REQUIRE(from);
  REQUIRE(to);
  X3DExecutionContext ctx;
  ctx.addRoute({from.get(), field}, {to.get(), field});
  CHECK(ctx.postEvent(from.get(), field, std::any(older)) == FieldWriteResult::Ok);
  ctx.process();
  CHECK(token(*from, field) == current);
  CHECK(token(*to, field) == current);

  const auto written = createX3DNode(type);
  CHECK(ctx.writeField(written.get(), field, std::any(older)) == FieldWriteResult::Ok);
  CHECK(token(*written, field) == current);
}

TEST_CASE("write field: enum tokens update storage, dirty flags, and listeners") {
  std::shared_ptr<X3DNode> node;
  std::string field, valid, invalid;
  SUBCASE("SFEnum") {
    node = createX3DNode("Appearance");
    field = "alphaMode";
    valid = "BLEND";
    invalid = "NOPE";
  }
  SUBCASE("MFEnum") {
    node = createX3DNode("FontStyle");
    field = "justify";
    valid = "MIDDLE END";
    invalid = "BEGIN NOPE";
  }
  REQUIRE(node);
  const FieldInfo *info = nullptr;
  for (const auto &candidate : node->fields())
    if (candidate.x3dName == field) info = &candidate;
  REQUIRE(info);
  REQUIRE(info->getEnumString);

  X3DExecutionContext ctx;
  int notifications = 0;
  ctx.addNodeFieldWriteListener(node.get(), [&](const FieldAddress &address) {
    CHECK(address.field == field);
    CHECK(info->getEnumString(*node) == valid);
    ++notifications;
  });

  CHECK(ctx.writeField(node.get(), field, valid) == FieldWriteResult::Ok);
  CHECK(info->getEnumString(*node) == valid);
  CHECK(notifications == 1);
  ctx.tick(1.0);
  CHECK((ctx.dirtyTracker().flags(node.get()) & DirtyField));
  CHECK(ctx.writeField(node.get(), field, invalid) == FieldWriteResult::TypeMismatch);
  CHECK(info->getEnumString(*node) == valid);
  CHECK(notifications == 1);
  ctx.tick(2.0);
  CHECK(ctx.dirtyTracker().flags(node.get()) == DirtyNone);
}

TEST_CASE("write field: postEvent delivers valid enum tokens through a ROUTE") {
  auto source = createX3DNode("Appearance");
  auto sink = createX3DNode("Appearance");
  X3DExecutionContext ctx;
  ctx.addRoute({source.get(), "alphaMode_changed"}, {sink.get(), "set_alphaMode"});
  int notifications = 0;
  ctx.addFieldWriteListener([&](const FieldAddress &address) {
    CHECK(address.field == "alphaMode");
    CHECK(getField<AlphaModeChoices>(*address.node, "alphaMode") == AlphaModeChoices::BLEND);
    ++notifications;
  });

  CHECK(ctx.postEvent(source.get(), "set_alphaMode", std::string("BLEND")) == FieldWriteResult::Ok);
  CHECK(getField<AlphaModeChoices>(*source, "alphaMode") == AlphaModeChoices::AUTO);
  CHECK_NOTHROW(ctx.tick(1.0));
  CHECK(getField<AlphaModeChoices>(*source, "alphaMode") == AlphaModeChoices::BLEND);
  CHECK(getField<AlphaModeChoices>(*sink, "alphaMode") == AlphaModeChoices::BLEND);
  CHECK(notifications == 2);
  CHECK((ctx.dirtyTracker().flags(source.get()) & DirtyField));
  CHECK((ctx.dirtyTracker().flags(sink.get()) & DirtyField));

  CHECK(ctx.postEvent(source.get(), "set_alphaMode", std::string("NOPE")) ==
        FieldWriteResult::TypeMismatch);
  CHECK_NOTHROW(ctx.tick(2.0));
  CHECK(getField<AlphaModeChoices>(*source, "alphaMode") == AlphaModeChoices::BLEND);
  CHECK(getField<AlphaModeChoices>(*sink, "alphaMode") == AlphaModeChoices::BLEND);
  CHECK(notifications == 2);
  CHECK(ctx.dirtyTracker().changedNodes().empty());
}

TEST_CASE("write field: postEvent rejects an MFEnum list containing an unknown token") {
  auto style = createX3DNode("FontStyle");
  X3DExecutionContext ctx;
  CHECK(ctx.postEvent(style.get(), "justify", std::string("MIDDLE, END")) == FieldWriteResult::Ok);
  ctx.tick(1.0);
  const std::vector expected{JustifyChoices::MIDDLE, JustifyChoices::END};
  CHECK(getField<std::vector<JustifyChoices>>(*style, "justify") == expected);

  CHECK(ctx.postEvent(style.get(), "justify", std::string("BEGIN NOPE")) ==
        FieldWriteResult::TypeMismatch);
  ctx.tick(2.0);
  CHECK(getField<std::vector<JustifyChoices>>(*style, "justify") == expected);
  CHECK(ctx.dirtyTracker().changedNodes().empty());
}

TEST_CASE("write field: font justification keeps empty axes through writes and ROUTEs") {
  auto source = createX3DNode("ScreenFontStyle");
  auto sink = createX3DNode("FontStyle");
  X3DExecutionContext ctx;
  ctx.addRoute({source.get(), "justify_changed"}, {sink.get(), "set_justify"});
  using Choices = std::vector<JustifyChoices>;
  CHECK(ctx.writeField(source.get(), "justify", std::string(R"("" "MIDDLE")")) == FieldWriteResult::Ok);
  CHECK(getField<Choices>(*source, "justify") == Choices{JustifyChoices::BEGIN, JustifyChoices::MIDDLE});

  CHECK(ctx.postEvent(source.get(), "set_justify", std::string(R"("END" "")")) == FieldWriteResult::Ok);
  ctx.tick(1);
  const Choices expected{JustifyChoices::END, JustifyChoices::FIRST};
  CHECK(getField<Choices>(*source, "justify") == expected);
  CHECK(getField<Choices>(*sink, "justify") == expected);

  ctx.tick(2, std::vector<X3DExecutionContext::RetainedInput>{
      {{source.get(), "justify"}, std::string(R"("" "MIDDLE")")}});
  const Choices staged{JustifyChoices::BEGIN, JustifyChoices::MIDDLE};
  CHECK(getField<Choices>(*source, "justify") == staged);
  CHECK(getField<Choices>(*sink, "justify") == staged);
}

TEST_CASE("Text and font extents enforce ranges at live field boundaries") {
  auto font = createX3DNode("FontStyle");
  auto screenFont = createX3DNode("ScreenFontStyle");
  auto text = createX3DNode("Text");
  X3DExecutionContext ctx;

  CHECK(ctx.writeField(font.get(), "size", 0.0f) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(font.get(), "size", -2.0f) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(font.get(), "spacing", -1.0f) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(screenFont.get(), "pointSize", 0.0f) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(screenFont.get(), "spacing", -1.0f) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(text.get(), "maxExtent", -1.0f) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(text.get(), "length", MFFloat{1, -1}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(font.get(), "size", std::numeric_limits<float>::infinity()) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(text.get(), "maxExtent", std::numeric_limits<float>::quiet_NaN()) == FieldWriteResult::Filtered);
  CHECK(ctx.dirtyTracker().changedNodes().empty());

  CHECK(ctx.writeField(font.get(), "size", 2.0f) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(font.get(), "spacing", 0.0f) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(text.get(), "length", MFFloat{2, 0}) == FieldWriteResult::Ok);
  CHECK(ctx.postEvent(text.get(), "set_maxExtent", -1.0f) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(screenFont.get(), "set_pointSize", -1.0f) == FieldWriteResult::Filtered);

  Script script;
  script.setDirectOutputUnchecked(true);
  SaiContext sai(ctx, script, "test", "1");
  sai.setField(font, "size", SFFloat{-3});
  sai.commitDirectWrites();

  ctx.authorFields().addAuthorField(script, {"lengths", X3DFieldType::MFFloat,
                                             AccessType::InputOutput, MFFloat{}});
  ctx.addRoute({&script, "lengths"}, {text.get(), "set_length"});
  REQUIRE(ctx.postEvent(&script, "lengths", MFFloat{-3}) == FieldWriteResult::Ok);
  std::vector<X3DExecutionContext::IngressOutcome> outcomes;
  ctx.tick(1, nullptr, {{{font.get(), "spacing"}, SFFloat{-1}},
                        {{text.get(), "maxExtent"}, SFFloat{0}}}, &outcomes);
  using Outcome = X3DExecutionContext::IngressOutcome;
  CHECK(outcomes == std::vector{Outcome::Filtered, Outcome::Applied});
  CHECK(getField<SFFloat>(*font, "size") == 2.0f);
  CHECK(getField<SFFloat>(*font, "spacing") == 0.0f);
  CHECK(getField<SFFloat>(*screenFont, "pointSize") == 12.0f);
  CHECK(getField<SFFloat>(*screenFont, "spacing") == 1.0f);
  CHECK(getField<SFFloat>(*text, "maxExtent") == 0.0f);
  CHECK(getField<MFFloat>(*text, "length") == MFFloat{2, 0});

  REQUIRE(ctx.postEvent(&script, "lengths", MFFloat{0, 3}) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK(getField<MFFloat>(*text, "length") == MFFloat{0, 3});
}

TEST_CASE("Text accepts concrete font styles and NULL at the live binding") {
  const auto text = createX3DNode("Text");
  const auto font = createX3DNode("FontStyle");
  const auto screen = createX3DNode("ScreenFontStyle");
  const auto wrong = createX3DNode("Group");
  X3DExecutionContext ctx;
  REQUIRE(ctx.writeField(text.get(), "fontStyle", font) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(text.get(), "set_fontStyle", wrong) == FieldWriteResult::Filtered);
  CHECK(getField<SFNode>(*text, "fontStyle") == font);
  REQUIRE(ctx.postEvent(text.get(), "set_fontStyle", screen) == FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(getField<SFNode>(*text, "fontStyle") == screen);
  REQUIRE(ctx.postEvent(text.get(), "set_fontStyle", SFNode{}) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK_FALSE(getField<SFNode>(*text, "fontStyle"));
}

TEST_CASE("Appearance rejects incompatible node children on live field inputs") {
  const auto appearance = createX3DNode("Appearance");
  const auto material = createX3DNode("Material");
  const auto deprecated = createX3DNode("TwoSidedMaterial");
  const auto shader = createX3DNode("ComposedShader");
  const auto invalid = createX3DNode("Box");
  const auto texture = createX3DNode("PixelTexture3D");
  X3DExecutionContext ctx;
  REQUIRE(ctx.writeField(appearance.get(), "material", deprecated) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(appearance.get(), "backMaterial", deprecated) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(appearance.get(), "set_texture", invalid) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(appearance.get(), "set_shaders", MFNode{shader, invalid}) ==
        FieldWriteResult::Filtered);
  REQUIRE(ctx.postEvent(appearance.get(), "set_texture", texture) == FieldWriteResult::Ok);

  Script script;
  ctx.authorFields().addAuthorField(script, {"stage", X3DFieldType::MFNode,
                                             AccessType::InputOutput, MFNode{}});
  ctx.addRoute({&script, "stage"}, {appearance.get(), "set_shaders"});
  REQUIRE(ctx.postEvent(&script, "stage", MFNode{invalid}) == FieldWriteResult::Ok);
  std::vector<X3DExecutionContext::IngressOutcome> outcomes;
  ctx.tick(1, nullptr, {{{appearance.get(), "material"}, SFNode{invalid}},
                        {{appearance.get(), "material"}, SFNode{material}}}, &outcomes);
  using Outcome = X3DExecutionContext::IngressOutcome;
  CHECK(outcomes == std::vector{Outcome::Filtered, Outcome::Applied});
  CHECK(getField<SFNode>(*appearance, "material") == material);
  CHECK(getField<SFNode>(*appearance, "texture") == texture);
  CHECK(getField<MFNode>(*appearance, "shaders").empty());

  REQUIRE(ctx.postEvent(&script, "stage", MFNode{shader}) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK(getField<MFNode>(*appearance, "shaders") == MFNode{shader});
  CHECK(ctx.writeField(appearance.get(), "texture", SFNode{}) == FieldWriteResult::Ok);
  CHECK_FALSE(getField<SFNode>(*appearance, "texture"));
}

TEST_CASE("AcousticProperties coefficients reject out-of-range live inputs") {
  auto surface = createX3DNode("AcousticProperties");
  X3DExecutionContext ctx;
  for (const std::string field : {"absorption", "diffuse", "refraction", "specular"}) {
    CAPTURE(field);
    CHECK(getField<SFFloat>(*surface, field.c_str()) == 0.0f);
    REQUIRE(ctx.writeField(surface.get(), field, SFFloat{1}) == FieldWriteResult::Ok);
    CHECK(ctx.writeField(surface.get(), field, SFFloat{-0.25f}) == FieldWriteResult::Filtered);
    CHECK(ctx.writeField(surface.get(), field, std::numeric_limits<SFFloat>::quiet_NaN()) ==
          FieldWriteResult::Filtered);
    CHECK(ctx.postEvent(surface.get(), "set_" + field, SFFloat{1.25f}) ==
          FieldWriteResult::Filtered);
    CHECK(getField<SFFloat>(*surface, field.c_str()) == 1.0f);
  }

  Script source;
  ctx.authorFields().addAuthorField(source, {"coefficient", X3DFieldType::SFFloat,
                                             AccessType::InputOutput, SFFloat{}});
  ctx.addRoute({&source, "coefficient"}, {surface.get(), "set_specular"});
  REQUIRE(ctx.postEvent(&source, "coefficient", SFFloat{-1}) == FieldWriteResult::Ok);
  std::vector<X3DExecutionContext::IngressOutcome> outcomes;
  ctx.tick(1, nullptr, {{{surface.get(), "absorption"}, SFFloat{2}},
                        {{surface.get(), "diffuse"}, SFFloat{0}}}, &outcomes);
  using Outcome = X3DExecutionContext::IngressOutcome;
  CHECK(outcomes == std::vector{Outcome::Filtered, Outcome::Applied});
  CHECK(getField<SFFloat>(*surface, "specular") == 1.0f);
  CHECK(getField<SFFloat>(*surface, "absorption") == 1.0f);
  CHECK(getField<SFFloat>(*surface, "diffuse") == 0.0f);

  REQUIRE(ctx.postEvent(&source, "coefficient", SFFloat{0.25f}) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK(getField<SFFloat>(*surface, "specular") == 0.25f);
}

TEST_CASE("writeField: fieldWriteResultName round-trips every result for diagnostics") {
  CHECK(std::string(fieldWriteResultName(FieldWriteResult::Ok)) == "Ok");
  CHECK(std::string(fieldWriteResultName(FieldWriteResult::NullNode)) == "NullNode");
  CHECK(std::string(fieldWriteResultName(FieldWriteResult::DetachedNode)) == "DetachedNode");
  CHECK(std::string(fieldWriteResultName(FieldWriteResult::UnknownField)) == "UnknownField");
  CHECK(std::string(fieldWriteResultName(FieldWriteResult::NotWritable)) == "NotWritable");
  CHECK(std::string(fieldWriteResultName(FieldWriteResult::TypeMismatch)) == "TypeMismatch");
  CHECK(std::string(fieldWriteResultName(FieldWriteResult::Filtered)) == "Filtered");
}

TEST_CASE("write field: postEvent checks the field and the value type when queued") {
  X3DExecutionContext ctx;
  auto T = createX3DNode("Transform");
  CHECK(ctx.postEvent(T.get(), "translation", std::any(1.0f)) == FieldWriteResult::TypeMismatch);
  CHECK(ctx.postEvent(T.get(), "set_translation", std::any(1.0)) == FieldWriteResult::TypeMismatch);
  CHECK(ctx.postEvent(T.get(), "translatoin", std::any(SFVec3f{1, 0, 0})) ==
        FieldWriteResult::UnknownField);
  CHECK_NOTHROW(ctx.tick(1.0));
  CHECK(getField<SFVec3f>(*T, "translation").x == 0.0f);
  CHECK(ctx.postEvent(T.get(), "set_translation", std::any(SFVec3f{1, 0, 0})) ==
        FieldWriteResult::Ok);
  CHECK_NOTHROW(ctx.tick(2.0));
  CHECK(getField<SFVec3f>(*T, "translation").x == 1.0f);

  auto script = createX3DNode("Script");
  ctx.authorFields().addAuthorField(script, {"go", X3DFieldType::SFFloat,
                                             AccessType::InputOnly, {}});
  CHECK(ctx.postEvent(script.get(), "go", std::any(std::string("x"))) ==
        FieldWriteResult::TypeMismatch);
  CHECK(ctx.postEvent(script.get(), "go", std::any(1.0f)) == FieldWriteResult::Ok);
  CHECK_NOTHROW(ctx.tick(3.0));
}

TEST_CASE("repeated physical posts keep delivery-time filters, observers and the first routed value") {
  auto body = createX3DNode("RigidBody");
  auto shape = createX3DNode("CollidableShape");
  X3DExecutionContext ctx;
  const SFVec3f initial{1, 0, 0};
  REQUIRE(ctx.postPhysicalEvent(body.get(), "position", initial) == FieldWriteResult::Ok);
  ctx.process(); // Bind position before repeating it.

  CHECK(ctx.postPhysicalEvent(body.get(), "position", 1.0f) == FieldWriteResult::TypeMismatch);
  REQUIRE(ctx.postPhysicalEvent(body.get(), "position", SFVec3f{-1, 0, 0}) == FieldWriteResult::Ok);
  REQUIRE(ctx.postPhysicalEvent(body.get(), "position", initial) == FieldWriteResult::Ok);
  REQUIRE(ctx.postPhysicalEvent(body.get(), "position", initial) == FieldWriteResult::Ok);
  REQUIRE(ctx.postPhysicalEvent(body.get(), "set_position", SFVec3f{2, 0, 0}) == FieldWriteResult::Ok);

  ctx.addRoute({body.get(), "position_changed"}, {shape.get(), "set_translation"});
  std::vector<float> filterInputs;
  ctx.addInputFilter([&](const FieldAddress &, const std::any &value) {
    filterInputs.push_back(std::any_cast<SFVec3f>(value).x);
    return filterInputs.back() >= 0;
  });
  std::vector<float> positions, translations;
  ctx.observe(body.get(), "position", [&](const auto &event) {
    positions.push_back(std::any_cast<SFVec3f>(event.value).x);
  });
  ctx.observe(shape.get(), "translation", [&](const auto &event) {
    translations.push_back(std::any_cast<SFVec3f>(event.value).x);
  });
  ctx.process();
  CHECK(filterInputs == std::vector<float>{-1, 1, 1, 2, 1});
  CHECK(positions == std::vector<float>{1, 1, 2});
  CHECK(translations == std::vector<float>{1});
}

TEST_CASE("write field: a write that would make a node its own ancestor is refused") {
  auto root = createX3DNode("Transform");
  auto mid = createX3DNode("Transform");
  auto leaf = createX3DNode("Group");
  addChild(root, mid);
  addChild(mid, leaf);
  Scene scene; scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  using Nodes = std::vector<std::shared_ptr<X3DNode>>;
  CHECK(ctx.writeField(leaf.get(), "addChildren", std::any(Nodes{root})) ==
        FieldWriteResult::Filtered);
  CHECK(ctx.writeField(leaf.get(), "children", std::any(Nodes{mid})) ==
        FieldWriteResult::Filtered);
  CHECK(ctx.writeField(mid.get(), "children", std::any(Nodes{mid})) ==
        FieldWriteResult::Filtered);
  CHECK(getField<Nodes>(*leaf, "children").empty());
  // A shared node that is not an ancestor is fine (DEF/USE makes a DAG).
  auto shared = createX3DNode("Shape");
  CHECK(ctx.writeField(leaf.get(), "children", std::any(Nodes{shared})) == FieldWriteResult::Ok);
  CHECK(ctx.writeField(root.get(), "addChildren", std::any(Nodes{shared})) == FieldWriteResult::Ok);
  // A cascade delivery is refused the same way.
  ctx.postEvent(leaf.get(), "addChildren", std::any(Nodes{root}));
  ctx.tick(1.0);
  CHECK(getField<Nodes>(*leaf, "children") == Nodes{shared});
}

TEST_CASE("authored fields of the same name retain their per-node dirty effects") {
  auto scalar = std::make_shared<Script>();
  auto reference = std::make_shared<Script>();
  Scene scene;
  scene.addRootNode(scalar);
  scene.addRootNode(reference);
  scene.authorFields->addAuthorField(*scalar, {"sample", X3DFieldType::SFFloat,
                                              AccessType::InputOutput, SFFloat{0}});
  scene.authorFields->addAuthorField(*reference, {"sample", X3DFieldType::SFNode,
                                                 AccessType::InputOutput, SFNode{}});
  X3DExecutionContext ctx(scene.authorFields);
  ctx.buildSceneGraph(scene);
  const auto revision = ctx.sceneTopologyRevision();
  REQUIRE(ctx.writeField(scalar.get(), "sample", SFFloat{1}) == FieldWriteResult::Ok);
  CHECK(ctx.dirtyTracker().flags(scalar.get()) == DirtyField);
  CHECK(ctx.sceneTopologyRevision() == revision);

  SFNode child = createX3DNode("Box");
  REQUIRE(ctx.writeField(reference.get(), "sample", child) == FieldWriteResult::Ok);
  CHECK((ctx.dirtyTracker().flags(reference.get()) & DirtyChildren) != 0);
  CHECK(ctx.sceneTopologyRevision() > revision);
  CHECK(ctx.sceneNodes().contains(child.get()));
}
