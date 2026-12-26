// SaiContext field access, directOutput gates, and route delivery.
#include "doctest/doctest.h"
#include "SaiContext.hpp"
#include "ScriptEngine.hpp"
#include "tests/MockScriptEngine.hpp"

#include "DynamicField.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/DirectionalLight.hpp"

#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/Transform.hpp"

#include <any>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>

using namespace x3d;
using namespace x3d::runtime;
using x3d::runtime::test::MockScriptEngine;
using namespace x3d::core;
using namespace x3d::nodes;

namespace {
bool veq(const SFVec3f &a, float x, float y, float z) {
  return a.x == x && a.y == y && a.z == z;
}

SFVec3f transformTranslation(Transform &t) { return t.getTranslation(); }

// The same node identity must resolve author state through the SAI's context,
// never through another live context's table.
TEST_CASE("author field owner isolation") {
  Script script;
  X3DExecutionContext first;
  X3DExecutionContext second;
  first.authorFields().addAuthorField(
      script, AuthorFieldDecl{"level", X3DFieldType::SFFloat,
                              AccessType::InputOutput, std::any(SFFloat(1))});
  second.authorFields().addAuthorField(
      script, AuthorFieldDecl{"level", X3DFieldType::SFFloat,
                              AccessType::InputOutput, std::any(SFFloat(2))});
  first.authorFields().addAuthorField(
      script, AuthorFieldDecl{"onlyFirst", X3DFieldType::SFBool,
                              AccessType::InputOutput, std::any(SFBool(true))});
  SaiContext firstSai(first, script, "b", "v");
  SaiContext secondSai(second, script, "b", "v");
  CHECK_MESSAGE((&first.authorFields() != &second.authorFields()),
                "default contexts own distinct author-field stores");
  CHECK_MESSAGE((std::any_cast<SFFloat>(firstSai.getField(&script, "level")) == 1 &&
            std::any_cast<SFFloat>(secondSai.getField(&script, "level")) == 2), "SAI reads same-node author values from its own context");
  CHECK_MESSAGE((!secondSai.getField(&script, "onlyFirst").has_value()),
                "SAI cannot discover another context's author declarations");

  firstSai.setField(&script, "level", std::any(SFFloat(3)));
  first.process();
  CHECK_MESSAGE((std::any_cast<SFFloat>(firstSai.getField(&script, "level")) == 3 &&
            std::any_cast<SFFloat>(secondSai.getField(&script, "level")) == 2), "author-field cascade writes stay in the originating context");
  first.authorFields().erase(script);
  CHECK_MESSAGE((!firstSai.getField(&script, "level").has_value() &&
            std::any_cast<SFFloat>(secondSai.getField(&script, "level")) == 2), "erasing one context's author state preserves another context's state");

  auto declaredFields = std::make_shared<DynamicFieldStore>();
  declaredFields->addAuthorField(
      script, AuthorFieldDecl{"level", X3DFieldType::SFFloat,
                              AccessType::InputOutput, std::any(SFFloat(4))});
  X3DExecutionContext explicitOwner(declaredFields);
  SaiContext explicitSai(explicitOwner, script, "b", "v");
  CHECK_MESSAGE((&explicitOwner.authorFields() == declaredFields.get() &&
            std::any_cast<SFFloat>(explicitSai.getField(&script, "level")) == 4), "explicit context owner retains fields declared before construction");
}

TEST_CASE("prototype ROUTEs and SDK access prefer the declared field over a same-named body field") {
  auto doc = codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='ColorRelay'><ProtoInterface>
      <field name='translation' type='SFColor' accessType='inputOutput' value='0 1 0'/>
    </ProtoInterface><ProtoBody><Transform translation='1 2 3'/></ProtoBody></ProtoDeclare>
    <DirectionalLight DEF='Source'/>
    <DirectionalLight DEF='Sink'/>
    <DirectionalLight DEF='Dynamic'/>
    <ProtoInstance name='ColorRelay' DEF='Relay'/>
    <ROUTE fromNode='Source' fromField='color_changed' toNode='Relay' toField='set_translation'/>
    <ROUTE fromNode='Relay' fromField='translation_changed' toNode='Sink' toField='set_color'/>
  </Scene></X3D>)");
  auto body = std::dynamic_pointer_cast<Transform>(doc.scene.resolve("Relay"));
  auto source = std::dynamic_pointer_cast<DirectionalLight>(doc.scene.resolve("Source"));
  auto sink = std::dynamic_pointer_cast<DirectionalLight>(doc.scene.resolve("Sink"));
  auto dynamicSink = std::dynamic_pointer_cast<DirectionalLight>(doc.scene.resolve("Dynamic"));
  REQUIRE(body);
  REQUIRE(source);
  REQUIRE(sink);
  REQUIRE(dynamicSink);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  const auto routes = ctx.buildFrom(doc.scene);
  REQUIRE(routes.ok());
  CHECK(routes.routesAdded == 2);
  CHECK(ctx.fieldType(body.get(), "translation") == X3DFieldType::SFColor);
  Script script;
  script.setDirectOutputUnchecked(true);
  SaiContext sai(ctx, script, "b", "v");
  CHECK(std::any_cast<SFColor>(sai.getField(body.get(), "translation")) == SFColor{0, 1, 0});
  REQUIRE(sai.fieldInfo(*body, "set_translation"));
  CHECK(sai.fieldInfo(*body, "set_translation")->type == X3DFieldType::SFColor);
  sai.addRoute(body.get(), "translation_changed", dynamicSink.get(), "set_color");

  std::vector<SFColor> heard;
  ctx.observe(body.get(), "translation_changed", [&](const auto &event) {
    heard.push_back(std::any_cast<SFColor>(event.value));
  });
  const SFColor red{1, 0, 0};
  const SFColor blue{0, 0, 1};
  REQUIRE(ctx.postEvent(source.get(), "set_color", red) == FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(sink->getColor() == red);
  CHECK(dynamicSink->getColor() == red);
  CHECK(heard == std::vector<SFColor>{red});
  CHECK(veq(body->getTranslation(), 1, 2, 3));

  sai.deleteRoute(body.get(), "translation", dynamicSink.get(), "color");
  sai.setField(body.get(), "set_translation", blue);
  sai.commitDirectWrites();
  ctx.tick(2);
  CHECK(sink->getColor() == blue);
  CHECK(dynamicSink->getColor() == red);
  CHECK(heard == std::vector<SFColor>{red, blue});

  REQUIRE(ctx.postPhysicalEvent(body.get(), "translation", SFVec3f{4, 5, 6}) == FieldWriteResult::Ok);
  ctx.tick(3);
  CHECK(veq(body->getTranslation(), 4, 5, 6));
  CHECK(std::any_cast<SFColor>(sai.getField(body.get(), "translation")) == blue);
  CHECK(heard == std::vector<SFColor>{red, blue});

  REQUIRE(ctx.writeField(body.get(), "translation", FieldValue::of(X3DFieldType::SFColor, red)) == FieldWriteResult::Ok);
  CHECK(std::any_cast<SFColor>(sai.getField(body.get(), "translation")) == red);
  CHECK(veq(body->getTranslation(), 4, 5, 6));

  ctx.tick(4, std::vector<X3DExecutionContext::RetainedInput>{{{body.get(), "translation"}, blue}});
  CHECK(sink->getColor() == blue);
  CHECK(std::any_cast<SFColor>(sai.getField(body.get(), "translation")) == blue);
  CHECK(veq(body->getTranslation(), 4, 5, 6));

  REQUIRE(ctx.removeRootNode(doc.scene, body.get()));
  CHECK(ctx.postEvent(body.get(), "set_translation", red) == FieldWriteResult::DetachedNode);
  REQUIRE(ctx.addRootNode(doc.scene, body));
  REQUIRE(ctx.postEvent(body.get(), "set_translation", red) == FieldWriteResult::Ok);
  ctx.tick(5);
  CHECK(sink->getColor() == red);
  CHECK(veq(body->getTranslation(), 4, 5, 6));
}

TEST_CASE("prototype field lookup survives the document used to build the context") {
  X3DExecutionContext ctx;
  std::shared_ptr<X3DNode> relay;
  {
    auto doc = codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
      <ProtoDeclare name='ColorRelay'><ProtoInterface>
        <field name='translation' type='SFColor' accessType='inputOutput' value='0 1 0'/>
      </ProtoInterface><ProtoBody><Transform/></ProtoBody></ProtoDeclare>
      <ProtoInstance name='ColorRelay' DEF='Relay'/>
    </Scene></X3D>)");
    relay = doc.scene.resolve("Relay");
    REQUIRE(relay);
    ctx.buildSceneGraph(doc.scene);
    REQUIRE(ctx.buildFrom(doc.scene).ok());
  }
  CHECK(ctx.fieldType(relay.get(), "translation") == X3DFieldType::SFColor);
  REQUIRE(ctx.postEvent(relay.get(), "set_translation", SFColor{1, 0, 0}) == FieldWriteResult::Ok);
  ctx.process();
  const auto field = ctx.protoFieldInfo(*relay, "translation");
  REQUIRE(field);
  CHECK(std::any_cast<SFColor>(field->get(*relay)) == SFColor{1, 0, 0});
}

TEST_CASE("SAI: a PROTO array output retains the latest body value across topology refresh") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Merged'><ProtoInterface>
      <field name='points' type='MFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Group>
      <CoordinateInterpolator><IS><connect nodeField='value_changed' protoField='points'/></IS></CoordinateInterpolator>
      <CoordinateInterpolator><IS><connect nodeField='value_changed' protoField='points'/></IS></CoordinateInterpolator>
    </Group></ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='Combined' name='Merged'/>
  </Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  const auto primary = doc.scene.resolve("Combined");
  REQUIRE(primary);
  const auto iface = ctx.protoInterfaceField(primary.get(), "points", true);
  REQUIRE(iface);
  REQUIRE(iface->targets.size() == 2);
  Script script;
  SaiContext sai(ctx, script, "b", "v");
  const auto info = sai.fieldInfo(*primary, "points");
  REQUIRE(info);
  CHECK(info->access == AccessType::OutputOnly);
  const MFVec3f first{{1, 2, 3}};
  const MFVec3f latest{{4, 5, 6}, {7, 8, 9}};
  const MFVec3f earlier{{1, 1, 1}};
  ctx.postOutputEvent(iface->targets[0].node, iface->targets[0].field, first);
  ctx.tick(1);
  CHECK(std::any_cast<MFVec3f>(sai.getField(primary.get(), "points")) == first);
  ctx.postOutputEvent(iface->targets[1].node, iface->targets[1].field, latest);
  ctx.tick(3);
  CHECK(std::any_cast<MFVec3f>(sai.getField(primary.get(), "points")) == latest);
  ctx.refreshSceneTopology(doc.scene);
  CHECK(std::any_cast<MFVec3f>(info->get(*primary)) == latest);
  ctx.postOutputEvent(iface->targets[0].node, iface->targets[0].field, earlier);
  ctx.tick(2);
  CHECK(std::any_cast<MFVec3f>(sai.getField(primary.get(), "points")) == latest);
}

// field get/set round-trip, on the owning script's own node
TEST_CASE("field round trip") {
  X3DExecutionContext ctx;
  Transform target;
  target.setTranslation(SFVec3f{1, 2, 3});

  Script script;
  SaiContext sai(ctx, script, "x3d-cpp-gen", "test");

  // getField reads the live value.
  std::any got = sai.getField(&target, "translation");
  CHECK_MESSAGE((got.has_value()), "getField returns a value for a known field");
  CHECK_MESSAGE((veq(std::any_cast<SFVec3f>(got), 1, 2, 3)),
                "getField reads the current translation");

  // getField on an unknown field / null node is empty, not a crash.
  CHECK_MESSAGE((!sai.getField(&target, "nope").has_value()), "getField on unknown field is empty");
  CHECK_MESSAGE((!sai.getField(nullptr, "translation").has_value()),
                "getField on null node is empty");

  // setField on the owning script itself is always allowed (self-write).
  // Use a Script field route into its own node — write metadata-free: just prove
  // self-write does not throw and posts into the cascade.
  bool threw = false;
  try {
    sai.setField(&script, "directOutput", std::any(SFBool(true)));
  } catch (...) {
    threw = true;
  }
  CHECK_MESSAGE((!threw), "setField on the owning script never throws (self-write)");
}

// directOutput write-gate to a second node
TEST_CASE("direct output gate") {
  // directOutput FALSE (default): cross-node write is rejected.
  {
    X3DExecutionContext ctx;
    Transform other;
    other.setTranslation(SFVec3f{0, 0, 0});
    Script script;  // directOutput defaults FALSE
    SaiContext sai(ctx, script, "b", "v");

    bool threw = false;
    try {
      sai.setField(&other, "translation", std::any(SFVec3f{9, 9, 9}));
    } catch (const std::logic_error &) {
      threw = true;
    }
    CHECK_MESSAGE((threw), "directOutput=FALSE: cross-node setField throws (undefined per spec)");
    CHECK_MESSAGE((veq(transformTranslation(other), 0, 0, 0)),
                  "directOutput=FALSE: rejected write left the other node unchanged");
  }

  // directOutput TRUE: cross-node write is allowed and lands via the cascade.
  {
    X3DExecutionContext ctx;
    Transform other;
    other.setTranslation(SFVec3f{0, 0, 0});
    Transform sink;               // a ROUTE target off the written field
    sink.setTranslation(SFVec3f{0, 0, 0});
    Script script;
    script.setDirectOutputUnchecked(true);
    SaiContext sai(ctx, script, "b", "v");

    // A ROUTE leaving the written field (other.translation, inputOutput).
    ctx.addRoute(FieldAddress{&other, "translation"},
                 FieldAddress{&sink, "translation"});

    bool threw = false;
    try {
      sai.setField(&other, "translation", std::any(SFVec3f{4, 5, 6}));
    } catch (...) {
      threw = true;
    }
    CHECK_MESSAGE((!threw), "directOutput=TRUE: cross-node setField is allowed");
    // §29.2.6, 19777-1 §4.3.5.2.2: the event is sent when the function completes.
    CHECK_MESSAGE((veq(transformTranslation(other), 0, 0, 0)),
                  "a directOutput write waits for the function to complete");
    sai.commitDirectWrites();
    ctx.process();
    CHECK_MESSAGE((veq(transformTranslation(other), 4, 5, 6)),
                  "directOutput=TRUE: permitted write mutated the target field");
    // DO-CASCADE (§29.2.6 / ADR-0107): the direct write is an input event in
    // the current cascade, so the ROUTE from the written field fans out.
    CHECK_MESSAGE((veq(transformTranslation(sink), 4, 5, 6)),
                  "DO-CASCADE: a ROUTE fans out from a directOutput cross-node write");
  }

  // A self-write to the Script's own field keeps the routable path (§29.2.4):
  // it must still fan out along a ROUTE leaving that field.
  {
    X3DExecutionContext ctx;
    Script script;
    script.setDirectOutputUnchecked(true);
    Transform sink;
    sink.setTranslation(SFVec3f{0, 0, 0});
    // An outputOnly author field on the Script, ROUTEd to the sink.
    ctx.authorFields().addAuthorField(
        script, AuthorFieldDecl{"out", X3DFieldType::SFVec3f,
                                AccessType::OutputOnly, {}});
    ctx.addRoute(FieldAddress{&script, "out"},
                 FieldAddress{&sink, "translation"});
    SaiContext sai(ctx, script, "b", "v");

    sai.setField(&script, "out", std::any(SFVec3f{7, 8, 9}));
    ctx.process();
    CHECK_MESSAGE((veq(transformTranslation(sink), 7, 8, 9)),
                  "DO-CASCADE: a self-write keeps the routable path (fans out)");
    ctx.authorFields().erase(script);
  }
}

// addRoute / deleteRoute gate + effect
TEST_CASE("route gate and effect") {
  // FALSE: add/delete route both throw.
  {
    X3DExecutionContext ctx;
    Script script;  // directOutput FALSE
    Transform a, b;
    SaiContext sai(ctx, script, "b", "v");

    bool addThrew = false, delThrew = false;
    try { sai.addRoute(&a, "translation", &b, "translation"); }
    catch (const std::logic_error &) { addThrew = true; }
    try { sai.deleteRoute(&a, "translation", &b, "translation"); }
    catch (const std::logic_error &) { delThrew = true; }
    CHECK_MESSAGE((addThrew), "directOutput=FALSE: addRoute throws");
    CHECK_MESSAGE((delThrew), "directOutput=FALSE: deleteRoute throws");
    CHECK_MESSAGE((ctx.graph().routeCount() == 0), "directOutput=FALSE: no route was added");
  }

  // TRUE: add a route, see it carry an event, then delete it.
  {
    X3DExecutionContext ctx;
    Script script;
    script.setDirectOutputUnchecked(true);
    Transform a, b;
    a.setTranslation(SFVec3f{0, 0, 0});
    b.setTranslation(SFVec3f{0, 0, 0});
    SaiContext sai(ctx, script, "b", "v");

    sai.addRoute(&a, "translation", &b, "translation");
    CHECK_MESSAGE((ctx.graph().routeCount() == 1), "directOutput=TRUE: addRoute added a route");

    // Drive the source: posting a's translation should fan out to b.
    ctx.postEvent(&a, "translation", std::any(SFVec3f{7, 8, 9}));
    ctx.process();
    CHECK_MESSAGE((veq(transformTranslation(b), 7, 8, 9)),
                  "added route carried the event from a -> b");

    sai.deleteRoute(&a, "translation", &b, "translation");
    CHECK_MESSAGE((ctx.graph().routeCount() == 0), "deleteRoute removed the route");

    // Deleted routes do not fan out.
    b.setTranslation(SFVec3f{0, 0, 0});
    ctx.postEvent(&a, "translation", std::any(SFVec3f{1, 1, 1}));
    ctx.process();
    CHECK_MESSAGE((veq(transformTranslation(b), 0, 0, 0)),
                  "deleted route no longer carries events");
  }
}

TEST_CASE("dynamic SAI routes deduplicate author field aliases") {
  X3DExecutionContext ctx;
  Script script;
  script.setDirectOutputUnchecked(true);
  ctx.authorFields().addAuthorField(script, {"position", X3DFieldType::SFVec3f,
                                            AccessType::InputOutput, SFVec3f{}});
  Transform target;
  SaiContext sai(ctx, script, "b", "v");
  sai.addRoute(&script, "position", &target, "translation");
  sai.addRoute(&script, "position_changed", &target, "set_translation");
  CHECK(ctx.graph().routeCount() == 1);

  int deliveries = 0;
  ctx.observe(&target, "translation", [&](const auto &) { ++deliveries; });
  ctx.postEvent(&script, "position", std::any(SFVec3f{7, 8, 9}));
  ctx.process();
  CHECK(deliveries == 1);
  CHECK(veq(transformTranslation(target), 7, 8, 9));

  sai.deleteRoute(&script, "position_changed", &target, "set_translation");
  CHECK(ctx.graph().routeCount() == 0);
}

// browser info
TEST_CASE("browser info") {
  X3DExecutionContext ctx;
  Script script;
  SaiContext sai(ctx, script, "x3d-cpp-gen", "4.0");

  CHECK_MESSAGE((sai.getName() == "x3d-cpp-gen"), "getName reports the browser name");
  CHECK_MESSAGE((sai.getVersion() == "4.0"), "getVersion reports the browser version");

  ctx.tick(2.5);
  CHECK_MESSAGE((sai.currentTime() == 2.5), "currentTime follows the context clock");

  CHECK_MESSAGE((sai.currentFrameRate() == 0.0), "currentFrameRate defaults to 0");
  sai.setCurrentFrameRate(60.0);
  CHECK_MESSAGE((sai.currentFrameRate() == 60.0), "currentFrameRate reflects the set value");

  sai.print("hello ");
  sai.print("world");
  CHECK_MESSAGE((sai.log() == "hello world"), "print accumulates into the log");
}

// the seam through the MockScriptEngine
TEST_CASE("seam with mock") {
  X3DExecutionContext ctx;
  Script script;
  script.setDirectOutputUnchecked(true);
  Transform target;
  target.setTranslation(SFVec3f{0, 0, 0});
  SaiContext sai(ctx, script, "b", "v");

  MockScriptEngine engine;
  ScriptEngine &seam = engine;  // exercise via the abstract interface

  ScriptHandle h = seam.load(script, "ecmascript: /* ignored by mock */", sai);
  CHECK_MESSAGE((h != kInvalidScriptHandle), "load returns a valid handle");
  CHECK_MESSAGE((engine.saiFor(h) == &sai), "engine retained the SaiContext for the handle");

  seam.initialize(h);

  // Arm the mock: on "set_target", write the value into the Transform via SAI.
  engine.on("set_target", [&target](SaiContext &s, const std::any &v, double) {
    s.setField(&target, "translation", v);
  });

  seam.prepareEvents(h, 1.0);
  seam.invoke(h, "set_target", std::any(SFVec3f{3, 3, 3}),
              X3DFieldType::SFVec3f, 1.0);
  seam.eventsProcessed(h, 1.0);
  seam.shutdown(h);

  // The reaction posted into the cascade when the function returned (as
  // ScriptSystem does); drain it.
  sai.commitDirectWrites();
  ctx.process();
  CHECK_MESSAGE((veq(transformTranslation(target), 3, 3, 3)),
                "invoke drove the SAI to write through the cascade");

  // The call log records the lifecycle in order.
  CHECK_MESSAGE((engine.count("load") == 1), "one load recorded");
  CHECK_MESSAGE((engine.count("initialize") == 1), "one initialize recorded");
  CHECK_MESSAGE((engine.count("prepareEvents") == 1), "one prepareEvents recorded");
  CHECK_MESSAGE((engine.count("invoke") == 1), "one invoke recorded");
  CHECK_MESSAGE((engine.count("eventsProcessed") == 1), "one eventsProcessed recorded");
  CHECK_MESSAGE((engine.count("shutdown") == 1), "one shutdown recorded");

  // Ordering: load < initialize < prepareEvents < invoke < eventsProcessed < shutdown.
  const auto &c = engine.calls;
  CHECK_MESSAGE((c.size() == 6 && c[0].kind == "load" && c[1].kind == "initialize" &&
            c[2].kind == "prepareEvents" && c[3].kind == "invoke" &&
            c[4].kind == "eventsProcessed" && c[5].kind == "shutdown"), "seam calls were recorded in lifecycle order");
  CHECK_MESSAGE((c[3].eventName == "set_target" && c[3].timestamp == 1.0),
                "invoke recorded the event name and timestamp");
}

TEST_CASE("native SAI resource budgets") {
  X3DExecutionContext ctx;
  Script script;
  SaiContext sai(ctx, script, "test", "1");
  sai.setResourceLimits({8, 6, 3, 2});
  sai.print("hello");
  sai.print("world");
  sai.print("ignored");
  CHECK_MESSAGE((sai.log() == "hellowor" && sai.logTruncated()),
                "bounded cumulative log");
  unsigned calls = 0;
  std::weak_ptr<X3DNode> rejected;
  sai.setSceneFactory([&](const std::string &text, const Budget &) {
    ++calls;
    auto node = std::make_shared<Transform>();
    rejected = node;
    return text == "two" ? MFNode{node, std::make_shared<Transform>()}
                         : MFNode{node};
  });
  auto first = sai.createX3DFromString("one");
  bool threw = false;
  try {
    sai.createX3DFromString("two");
  } catch (const std::length_error &) {
    threw = true;
  }
  CHECK_MESSAGE((threw && rejected.expired()),
                "over-budget batch is not partly retained");
  threw = false;
  try {
    sai.createX3DFromString("x");
  } catch (const std::length_error &) {
    threw = true;
  }
  CHECK_MESSAGE((threw && calls == 2),
                "source budget rejects before host factory");
  CHECK_MESSAGE((first[0] != nullptr), "earlier roots survive rejected batch");
  threw = false;
  try {
    sai.setResourceLimits({0, 0, 0, 0});
  } catch (const std::invalid_argument &) {
    threw = true;
  }
  CHECK_MESSAGE((threw && sai.resourceLimits().logBytes == 8),
                "lowering quotas below usage fails without changing limits");
  SaiContext failing(ctx, script, "test", "1");
  failing.setResourceLimits({0, 10, 1, 2});
  unsigned failedCalls = 0;
  failing.setSceneFactory([&](const std::string &, const Budget &) -> MFNode {
    ++failedCalls;
    throw std::runtime_error("parse failure");
  });
  try {
    failing.createX3DFromString("bad");
  } catch (const std::runtime_error &) {
  }
  threw = false;
  try {
    failing.createX3DFromString("bad");
  } catch (const std::length_error &) {
    threw = true;
  }
  CHECK_MESSAGE((threw && failedCalls == 1),
                "failed factory calls consume attempt quota");
  SaiContext empty(ctx, script, "test", "1");
  empty.setResourceLimits({0, 0, 2, 1});
  calls = 0;
  empty.setSceneFactory([&](const std::string &, const Budget &) {
    ++calls;
    return MFNode{};
  });
  empty.createX3DFromString("");
  empty.createX3DFromString("");
  threw = false;
  try {
    empty.createX3DFromString("");
  } catch (const std::length_error &) {
    threw = true;
  }
  CHECK_MESSAGE((threw && calls == 2),
                "empty-source calls cannot bypass the budget");
  empty.print("x");
  CHECK_MESSAGE((empty.log().empty() && empty.logTruncated()),
                "zero log quota discards output");
  for (int tick = 1; tick <= 5; ++tick) {
    ctx.tick(tick);
    empty.createX3DFromString("");
    empty.createX3DFromString("");
    CHECK_THROWS_AS(empty.createX3DFromString(""), std::length_error);
  }
  CHECK_MESSAGE(calls == 12, "every tick has its own call budget");
}

} // namespace

// A script's own inputOutput write comes back as an event that must not run
// set_<field>; an external write that overtakes it still must.
TEST_CASE("native memory counts what a field holds now, until its node goes") {
  NativeMemory memory;
  memory.setLimit(1000);
  auto a = std::make_shared<Transform>(), b = std::make_shared<Transform>();
  memory.chargeField(a.get(), a, "f", 600);
  memory.chargeField(a.get(), a, "f", 900);
  CHECK(memory.used() == 900);
  CHECK_THROWS_AS(memory.chargeField(b.get(), b, "f", 300), std::length_error);
  CHECK_THROWS_AS(memory.charge(101), std::length_error);
  CHECK(memory.used() == 900);
  memory.chargeField(b.get(), b, "f", NativeMemory::kSmallValue); // too small to count
  CHECK(memory.used() == 900);
  a.reset();
  memory.chargeField(b.get(), b, "f", 300); // the room of the node that went
  CHECK(memory.used() == 300);
  memory.chargeField(b.get(), b, "f", 1);
  CHECK(memory.used() == 0);

  CHECK(NativeMemory::bytesOf(std::any(MFVec3f(10))) == 10 * sizeof(SFVec3f));
  CHECK(NativeMemory::bytesOf(std::any(SFString("abc"))) == 3);
  CHECK(NativeMemory::bytesOf(std::any(MFString{"abc", "de"})) == 2 * sizeof(SFString) + 5);
  CHECK(NativeMemory::bytesOf(std::any(1.0f)) == 0);

  // A Script's created nodes are charged while it lives.
  X3DExecutionContext ctx;
  Script script;
  auto shared = std::make_shared<NativeMemory>();
  {
    SaiContext sai(ctx, script, "x3d-cpp-gen", "dev");
    sai.setNativeMemory(shared);
    sai.retainCreated({std::make_shared<Transform>()}, 3);
    CHECK(shared->used() == 3 * NativeMemory::kNodeBytes);
    sai.setSceneFactory([](const std::string &, const Budget &) { return MFNode{std::make_shared<Transform>()}; });
    sai.createX3DFromString(std::string(5000, ' '));
    CHECK(shared->used() == 4 * NativeMemory::kNodeBytes + 5000);
  }
  CHECK(shared->used() == 0);
}

TEST_CASE("self-post matching uses the written value") {
  X3DExecutionContext ctx;
  Script script;
  SaiContext sai(ctx, script, "x3d-cpp-gen", "test");
  ctx.authorFields().addAuthorField(
      script, AuthorFieldDecl{"v", X3DFieldType::SFFloat, AccessType::InputOutput, {}});
  sai.setField(&script, "v", std::any(SFFloat(1.0f)));
  CHECK_MESSAGE(!sai.takeSelfPost("v", X3DFieldType::SFFloat, std::any(SFFloat(2.0f))),
                "an external value is not the script's own write");
  CHECK(sai.takeSelfPost("v", X3DFieldType::SFFloat, std::any(SFFloat(1.0f))));
  CHECK_MESSAGE(!sai.takeSelfPost("v", X3DFieldType::SFFloat, std::any(SFFloat(1.0f))),
                "each write matches once");

  // A NaN write matches its own NaN event.
  sai.setField(&script, "v", std::any(SFFloat(std::nanf(""))));
  CHECK(sai.takeSelfPost("v", X3DFieldType::SFFloat, std::any(SFFloat(std::nanf("")))));
  ctx.authorFields().erase(script);
}

// Retirement must not throw out of backend callbacks that run inside JS frames.
TEST_CASE("active() reports retirement without throwing") {
  auto ctx = std::make_unique<X3DExecutionContext>();
  Script script;
  auto sai = std::make_unique<SaiContext>(*ctx, script, "x3d-cpp-gen", "test");
  CHECK(sai->active());
  ctx.reset();
  CHECK_FALSE(sai->active());
}

// Ids of destroyed nodes keep neither the table nor the nodes' allocations growing.
TEST_CASE("the node handle table drops the ids of destroyed nodes") {
  NodeHandleTable table;
  const auto kept = std::make_shared<Transform>();
  const auto keptId = table.intern(kept);
  NodeHandleTable::Id last = keptId;
  for (int i = 0; i < 1000; ++i) {
    const auto node = std::make_shared<Transform>();
    const auto id = table.intern(node);
    CHECK_MESSAGE(id > last, "an id is never issued again");
    last = id;
  }
  CHECK(table.size() <= 64);
  CHECK(table.intern(kept) == keptId);
  CHECK(table.resolve(keptId) == kept);
  CHECK(table.resolve(last) == nullptr);
  CHECK(table.resolve(last + 1) == nullptr);
  CHECK(table.resolve(NodeHandleTable::kNull) == nullptr);

  // By address: only a live node with an id.
  CHECK(table.find(nullptr) == nullptr);
  auto node = std::make_shared<Transform>();
  const X3DNode *address = node.get();
  CHECK(table.find(address) == nullptr);
  table.intern(node);
  CHECK(table.find(address) == node);
  node.reset();
  CHECK(table.find(address) == nullptr);
}
