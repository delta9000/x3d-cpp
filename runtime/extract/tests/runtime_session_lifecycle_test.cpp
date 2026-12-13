#include "Layering.hpp"
#include "RuntimeSessionDecl.hpp"
#include "doctest/doctest.h"
#include "runtime_session_test_detail.hpp"
#include "FieldValueIO.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/DirectionalLight.hpp"
#include "x3d/nodes/Transform.hpp"

#include <any>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using runtime_session_test_detail::parse;

TEST_SUITE_BEGIN("runtime_session_lifecycle");

TEST_CASE("RuntimeSession initial membership ends at attachment, before live snapshot edits") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Viewpoint DEF="View"/>
    <Transform DEF="Frame" translation="2 0 0"><Shape><Box DEF="Leaf"/></Shape></Transform>
    <ScreenGroup DEF="Screen"/>
    </Scene></X3D>)");
  auto session = RuntimeSession::create(std::move(doc));
  auto &scene = session->scene();
  auto &ctx = session->context();
  const auto frame = std::dynamic_pointer_cast<x3d::nodes::Transform>(scene.resolve("Frame"));
  REQUIRE(frame);
  CHECK(scene.normalizedUnitFields.contains(frame, "translation"));
  CHECK(ctx.boundViewpoint() == scene.resolve("View").get());
  CHECK(ctx.layerIndex().contains(scene.resolve("Leaf").get()));
  CHECK(ctx.layerIndex().hasScreenNodes());
  CHECK(ctx.worldBounds(frame.get()).min.x == 1);

  frame->setTranslation({7, 0, 0});
  scene.addRootNode(std::make_shared<x3d::nodes::DirectionalLight>());
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  CHECK(session->extractor().item(snapshot.added.front()).worldTransform.m[12] == 7);
  CHECK(session->extractor().snapshotLights().size() == 1);
}

TEST_CASE("RuntimeSession: wires both builds, so ROUTEs actually fire") {
  auto s = RuntimeSession::create(parse());

  // buildFrom ran: both authored ROUTEs resolved.
  CHECK(s->routes().routesAdded == 2);
  CHECK(s->routes().rejected.empty());

  s->fullSnapshot();
  CHECK(s->extractor().itemCount() == 1);

  // buildSceneGraph ran: the Viewpoint bound, so viewMatrix is not identity.
  // (Skipping buildSceneGraph is silent -- it leaves the camera at identity.)
  const Mat4 view = s->context().viewMatrix();
  CHECK(view.m[14] != 0.0f);

  // The ROUTE chain drives the Transform: tick and the delta reports it.
  s->tick(0.0);
  s->delta();
  s->tick(1.0);
  RenderDelta d = s->delta();
  CHECK_FALSE(d.updatedTransform.empty());
}

TEST_CASE("RuntimeSession: keyed interpolators retain 1000 keys and restore after empty input") {
  struct Example {
    const char *node;
    const char *first;
    const char *last;
    const char *output = "value_changed";
    const char *attributes = "";
  };
  MFFloat keys;
  std::string authoredKeys;
  for (int index = 0; index < 1000; ++index) {
    keys.push_back(static_cast<float>(index));
    authoredKeys += std::to_string(index) + " ";
  }
  const Example examples[] = {
      Example{"ColorInterpolator", "1 0 0", "0 1 0"},
      Example{"CoordinateInterpolator", "0 0 0", "5 0 0"},
      Example{"CoordinateInterpolator2D", "0 0", "5 0"},
      Example{"NormalInterpolator", "0 1 0", "1 0 0"},
      Example{"OrientationInterpolator", "0 0 1 0", "0 0 1 1"},
      Example{"PositionInterpolator", "0 0 0", "5 0 0"},
      Example{"PositionInterpolator2D", "0 0", "5 0"},
      Example{"ScalarInterpolator", "0", "5"},
      Example{"SplinePositionInterpolator", "0 0 0", "5 0 0"},
      Example{"SplinePositionInterpolator2D", "0 0", "5 0"},
      Example{"SplineScalarInterpolator", "0", "5"},
      Example{"SquadOrientationInterpolator", "0 0 1 0", "0 0 1 1"},
      Example{"GeoPositionInterpolator", "6378137 0 0", "6378137 0 100", "geovalue_changed",
              "geoSystem='&quot;GC&quot;'"},
  };
  for (const std::string_view profile : {"Full", "Interchange", "Interactive", "MPEG4Interactive", "Immersive"}) {
    CAPTURE(profile);
    for (const auto &example : examples) {
      const std::string_view type = example.node;
      if (profile != "Full" && (type.ends_with("2D") || type.starts_with("Spline") ||
          type.starts_with("Squad") || type.starts_with("Geo")))
        continue;
      CAPTURE(example.node);
      std::string values;
      for (std::size_t index = 1; index < keys.size(); ++index)
        values += std::string(example.first) + " ";
      values += example.last;
      const std::string scene = "<X3D profile='" + std::string(profile) + "' version='4.0'><Scene><" +
          example.node + " DEF='I' " + example.attributes + " key='" +
          authoredKeys + "' keyValue='" + values + "'/></Scene></X3D>";
      auto session = RuntimeSession::create(x3d::codec::parseDocument(scene, x3d::codec::Encoding::XML));
      auto node = session->scene().resolve("I");
      REQUIRE(node);
      CHECK(std::any_cast<MFFloat>(findField(*node, "key")->get(*node)) == keys);
      auto &ctx = session->context();
      std::vector<double> times;
      std::vector<std::string> output;
      ctx.observe(node.get(), example.output, [&](const X3DExecutionContext::FieldEvent &event) {
        times.push_back(event.time);
        output.push_back(x3d::codec::formatValue(event.type(), event.value));
      });
      ctx.postEvent(node.get(), "set_fraction", SFFloat{999});
      session->tick(1);
      CHECK(times == std::vector<double>{1});
      CHECK(output == std::vector<std::string>{example.last});

      ctx.postEvent(node.get(), "set_key", MFFloat{});
      session->tick(2);
      ctx.postEvent(node.get(), "set_fraction", SFFloat{999});
      session->tick(3);
      CHECK(times == std::vector<double>{1});

      ctx.postEvent(node.get(), "set_key", keys);
      session->tick(4);
      CHECK(times == std::vector<double>{1});
      ctx.postEvent(node.get(), "set_fraction", SFFloat{0});
      session->tick(5);
      CHECK(times == std::vector<double>{1, 5});
      CHECK(output == std::vector<std::string>{example.last, example.first});
    }
  }
}

TEST_CASE("RuntimeSession: interpolators deliver complete coordinate and normal rows at profile limits") {
  struct Example {
    std::string_view profile, node, first, second;
    std::size_t width;
    float expectedX;
  };
  for (const auto &e : {
      Example{"Interchange", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"Interactive", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"MPEG4Interactive", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"Immersive", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"Full", "CoordinateInterpolator", "0 0 0 ", "2 0 0 ", 15000, 1},
      Example{"Full", "CoordinateInterpolator2D", "0 0 ", "2 0 ", 15000, 1},
      Example{"Interchange", "NormalInterpolator", "0 0 1 ", "1 0 0 ", 7500, 0.70710678f},
      Example{"Interactive", "NormalInterpolator", "0 0 1 ", "1 0 0 ", 7500, 0.70710678f},
      Example{"Immersive", "NormalInterpolator", "0 0 1 ", "1 0 0 ", 15000, 0.70710678f},
      Example{"Full", "NormalInterpolator", "0 0 1 ", "1 0 0 ", 15000, 0.70710678f},
  }) {
    CAPTURE(e.profile);
    CAPTURE(e.node);
    std::string values;
    for (const auto tuple : {e.first, e.second})
      for (std::size_t i = 0; i < e.width; ++i) values += tuple;
    const auto xml = "<X3D version='4.0' profile='" + std::string(e.profile) + "'><Scene><" +
        std::string(e.node) + " DEF='Motion' key='0 1' keyValue='" + values + "'/></Scene></X3D>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(xml));
    const auto motion = session->scene().resolve("Motion");
    REQUIRE(motion);
    int deliveries = 0;
    const auto check = [&](const auto &row) {
      REQUIRE(row.size() == e.width);
      CHECK(row.front().x == doctest::Approx(e.expectedX));
      CHECK(row.back().x == doctest::Approx(e.expectedX));
    };
    auto &ctx = session->context();
    ctx.observe(motion.get(), "value_changed", [&](const X3DExecutionContext::FieldEvent &event) {
      ++deliveries;
      if (e.node == "CoordinateInterpolator2D")
        check(std::any_cast<const MFVec2f &>(event.value));
      else
        check(std::any_cast<const MFVec3f &>(event.value));
    });
    ctx.postEvent(motion.get(), "set_fraction", SFFloat{0.5f});
    session->tick(1);
    CHECK(deliveries == 1);
  }
}

TEST_CASE("RuntimeSession: a ROUTE populates a spline before the next fraction") {
  const auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ScalarInterpolator DEF='Source'/>
    <SplineScalarInterpolator DEF='Spline' key='0 0.5 1' keyValue=''/>
    <ROUTE fromNode='Source' fromField='keyValue_changed' toNode='Spline' toField='set_keyValue'/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(doc);
  REQUIRE(session->routes().routesAdded == 1);
  const auto source = session->scene().resolve("Source"), spline = session->scene().resolve("Spline");
  REQUIRE(source);
  REQUIRE(spline);
  auto &ctx = session->context();
  std::vector<double> outputTimes;
  ctx.observe(spline.get(), "value_changed",
      [&](const X3DExecutionContext::FieldEvent &event) { outputTimes.push_back(event.time); });
  const MFFloat values{1, 4, 9};
  ctx.postEvent(source.get(), "set_keyValue", values);
  session->tick(1);
  CHECK(std::any_cast<MFFloat>(findField(*spline, "keyValue")->get(*spline)) == values);
  CHECK(outputTimes.empty());
  ctx.postEvent(spline.get(), "set_fraction", SFFloat{0.5f});
  session->tick(2);
  CHECK(outputTimes == std::vector<double>{2});
  CHECK(std::any_cast<SFFloat>(findField(*spline, "value_changed")->get(*spline)) == 4);
}

TEST_CASE("RuntimeSession: routed easing remaps the fraction and preserves its timestamp") {
  const auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <TimeSensor DEF='Clock' cycleInterval='4' loop='true'/>
    <EaseInEaseOut DEF='Ease' key='0 0.5 1' easeInEaseOut='0 0 0 0.5 0 0'/>
    <ScalarInterpolator DEF='Value' key='0 0.5 1' keyValue='0 10 40'/>
    <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Ease' toField='set_fraction'/>
    <ROUTE fromNode='Ease' fromField='modifiedFraction_changed' toNode='Value' toField='set_fraction'/>
  </Scene></X3D>)");
  auto session = RuntimeSession::create(doc);
  REQUIRE(session->routes().routesAdded == 2);
  auto ease = session->scene().resolve("Ease"), value = session->scene().resolve("Value");
  REQUIRE(ease);
  REQUIRE(value);
  std::vector<double> times;
  session->context().observe(value.get(), "value_changed",
      [&](const X3DExecutionContext::FieldEvent &event) { times.push_back(event.time); });
  session->tick(0);
  times.clear();
  session->tick(3);
  // Local u=0.5 and ease-out=0.5 yield 1/3 inside the interval [0.5,1].
  CHECK(std::any_cast<SFFloat>(findField(*ease, "modifiedFraction_changed")->get(*ease)) ==
        doctest::Approx(2.0 / 3.0));
  CHECK(std::any_cast<SFFloat>(findField(*value, "value_changed")->get(*value)) ==
        doctest::Approx(20));
  CHECK(times == std::vector<double>{3});
}

TEST_CASE("RuntimeSession: the implicit snapshot waits for pending host writes") {
  SessionOptions options;
  options.standardRuntime = false;
  auto s = RuntimeSession::create(parse(), std::move(options));
  auto mover = s->scene().resolve("Mover");
  s->tick(0.0);
  REQUIRE(s->context().writeField(mover.get(), "translation", SFVec3f{4, 0, 0}) ==
          FieldWriteResult::Ok);
  CHECK(s->delta().added.empty());

  s->tick(1.0);
  const auto delta = s->delta();
  REQUIRE(delta.added.size() == 1);
  CHECK(s->extractor().item(delta.added.front()).worldTransform.m[12] == 4.0f);
  s->tick(2.0);
  CHECK(s->delta().updatedTransform.empty());
}

TEST_CASE("RuntimeSession: unattached writes never enter the render delta") {
  SessionOptions options;
  options.standardRuntime = false;
  auto s = RuntimeSession::create(parse(), std::move(options));
  s->fullSnapshot();
  {
    auto material = x3d::nodes::createX3DNode("Material");
    REQUIRE(s->context().writeField(material.get(), "diffuseColor", SFColor{1, 0, 0}) ==
            FieldWriteResult::Ok);
    CHECK_FALSE(s->context().hasPendingFieldChanges());
  }
  s->tick(0.0);
  CHECK(s->delta().updatedMaterial.empty());
}

TEST_CASE("RuntimeSession: equivalent to the low-level path, not a policy layer") {
  // Same document, both ways -- the session must add no behaviour of its own.
  auto s = RuntimeSession::create(parse());
  RenderDelta viaSession = s->fullSnapshot();

  X3DDocument doc = parse();
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  const BridgeResult bridge = ctx.buildFrom(doc.scene);
  extract::SceneExtractor ex(ctx, doc.scene);
  RenderDelta viaLowLevel = ex.fullSnapshot();

  CHECK(s->routes().routesAdded == bridge.routesAdded);
  CHECK(viaSession.added.size() == viaLowLevel.added.size());
  CHECK(s->extractor().itemCount() == ex.itemCount());
  CHECK(viaSession.cameraChanged == viaLowLevel.cameraChanged);
}

TEST_CASE("RuntimeSession: build order does NOT matter (buildFrom first is fine)") {
  // Pins the fact the session's doc comment asserts: the two builds write
  // disjoint state and commute. If this ever stops being true, the session's
  // "you cannot get the order wrong" claim becomes a requirement rather than
  // a convenience -- and this test is where that shows up.
  X3DDocument doc = parse();
  X3DExecutionContext ctx;
  ctx.buildFrom(doc.scene);      // REVERSED order...
  ctx.buildSceneGraph(doc.scene);
  extract::SceneExtractor ex(ctx, doc.scene);
  RenderDelta f0 = ex.fullSnapshot();

  auto s = RuntimeSession::create(parse()); // ...vs the session's order.
  RenderDelta ref = s->fullSnapshot();

  CHECK(f0.added.size() == ref.added.size());
  CHECK(ex.itemCount() == s->extractor().itemCount());
}

TEST_CASE("RuntimeSession: owns the document, so the scene outlives the caller's") {
  // The low-level path's real hazard: doc and ctx must outlive the extractor,
  // which holds references into both. The session takes ownership so a caller
  // cannot drop the document while the extractor still reads it.
  std::unique_ptr<RuntimeSession> s;
  {
    X3DDocument doc = parse();
    s = RuntimeSession::create(std::move(doc)); // caller's doc dies here.
  }
  RenderDelta f0 = s->fullSnapshot(); // still valid: the session owns it.
  CHECK(f0.added.size() == 1);
  CHECK(s->document().scene.rootNodes.size() == 4);
  CHECK((s->scene().resolve("Mover") != nullptr));
}

TEST_CASE("RuntimeSession: delta() totality is inherited, not re-implemented") {
  auto s = RuntimeSession::create(parse());

  // No fullSnapshot() first => delta() promotes to the baseline.
  RenderDelta first = s->delta();
  CHECK(first.added.size() == 1);

  // No tick() in between => empty, not a re-diff.
  RenderDelta second = s->delta();
  CHECK(second.added.empty());
  CHECK(second.updatedTransform.empty());
}

TEST_SUITE_END();
