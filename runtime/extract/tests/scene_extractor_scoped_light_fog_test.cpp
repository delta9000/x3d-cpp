#include "GeoFrame.hpp"
#include "LightSystem.hpp"
#include "RuntimeSession.hpp"
#include "SceneExtractor.hpp"
#include "ViewDependentSystem.hpp"
#include "X3DParse.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"

#include <map>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;

namespace {
using Node = std::shared_ptr<X3DNode>;
using Feed = std::map<RenderItemId, RenderItem>;

Node group(const char *type, MFNode children) {
  auto node = createX3DNode(type);
  setF(node, "children", std::move(children));
  return node;
}

Node shape(const char *geometry) {
  auto node = createX3DNode("Shape");
  setF(node, "geometry", createX3DNode(geometry));
  return node;
}

Node localFog(float range) {
  auto node = createX3DNode("LocalFog");
  setF(node, "visibilityRange", range);
  return node;
}

void apply(Feed &feed, const SceneExtractor &extractor, const RenderDelta &delta) {
  for (auto id : delta.removed) REQUIRE(feed.erase(id) == 1);
  for (auto id : delta.added) REQUIRE(feed.emplace(id, extractor.item(id)).second);
  for (const auto *updates : {&delta.updatedTransform, &delta.updatedGeometry,
                              &delta.updatedMaterial, &delta.updatedSkinPose})
    for (auto id : *updates) {
      REQUIRE(feed.count(id) == 1);
      feed.at(id) = extractor.item(id);
    }
  if (delta.lightsChanged)
    for (auto &[id, item] : feed) item.lights = extractor.lightsOf(id);
}

// Content versions count the edits an extractor has seen, so they only match an
// extractor that has seen the same ones.
void compare(const Feed &actual, const Feed &full, bool sameEdits = true) {
  REQUIRE(actual.size() == full.size());
  std::map<PathKey, const RenderItem *> byPath;
  for (const auto &[id, item] : actual) byPath.emplace(item.path, &item);
  REQUIRE(byPath.size() == full.size());
  for (const auto &[id, expected] : full) {
    REQUIRE(byPath.count(expected.path) == 1);
    const auto &item = *byPath.at(expected.path);
    CHECK(item.geometry.node == expected.geometry.node);
    if (sameEdits) CHECK(item.geometry.contentVersion == expected.geometry.contentVersion);
    CHECK(item.worldTransform.m == expected.worldTransform.m);
    CHECK(item.mesh->positions == expected.mesh->positions);
    CHECK(item.mesh->indices == expected.mesh->indices);
    CHECK(item.material == expected.material);
    CHECK(item.shaderProgram == expected.shaderProgram);
    CHECK(item.castShadow == expected.castShadow);
    CHECK(item.layer == expected.layer);
    CHECK(item.lights == expected.lights);
    CHECK(item.localFog == expected.localFog);
  }
}
} // namespace

TEST_CASE("scoped selection inherits light and fog tags and falls back for changed scopes") {
  const auto point = createX3DNode("PointLight");
  setF(point, "global", false);
  const auto inside = shape("Cylinder");
  const auto statefulGroup = group("Group", {inside});
  bool hasSwitchedFog = false;
  bool hasSpotLight = false;
  SUBCASE("selected subtree has a light") {
    hasSpotLight = true;
    const auto light = createX3DNode("SpotLight");
    setF(light, "global", false);
    x3d::test::addChild(statefulGroup, light);
  }
  SUBCASE("selected subtree has a LocalFog") {
    hasSwitchedFog = true;
    x3d::test::addChild(statefulGroup, localFog(4.0f));
  }
  SUBCASE("only ancestors supply lights and LocalFog") {}
  const auto lod = group("LOD", {shape("Box"), shape("Sphere"), statefulGroup});
  setF(lod, "range", MFFloat{10.0f, 30.0f});
  const auto sw = group("Switch", {shape("Cone"), shape("Box")});
  setF(sw, "whichChoice", SFInt32{0});

  const auto outer = group("Transform",
      {group("Group", {lod, sw, localFog(12.0f)}), point, localFog(24.0f)});
  const auto viewpoint = createX3DNode("Viewpoint");
  setF(viewpoint, "position", SFVec3f{0, 0, 0});
  Scene scene;
  // USE the same LOD on a path with different scope. Put the scoped nodes
  // after their geometry siblings to exercise order-independent inheritance.
  scene.rootNodes = {viewpoint, outer, group("Group", {lod, shape("Box")}),
                     createX3DNode("DirectionalLight"), localFog(48.0f),
                     shape("InlineGeometry")};

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  auto view = std::make_shared<ViewDependentSystem>();
  view->attach(lod.get(), ctx);
  ctx.addSystem(view);

  unsigned scopedVisits = 0, fullVisits = 0;
  auto options = [](bool scoped, unsigned &visits) {
    MeshBuildOptions result;
    result.scopedSelectionRefresh = scoped;
    // An unchanged root geometry tells us whether a delta walked the roots.
    result.externalGeometryResolver = [&](const ExternalGeometryRequest &) {
      ++visits;
      return ExternalGeometryResult::unsupported();
    };
    return result;
  };
  SceneExtractor scoped(ctx, scene, options(true, scopedVisits));
  SceneExtractor full(ctx, scene, options(false, fullVisits));
  Feed actual, expected;
  apply(actual, scoped, scoped.fullSnapshot());
  apply(expected, full, full.fullSnapshot());
  REQUIRE(scopedVisits == 1);
  REQUIRE(fullVisits == 1);

  double time = 0.0;
  const auto step = [&](float x, bool expectFull, bool expectLightsChanged) {
    CAPTURE(x);
    ctx.setHeadPose({x, 0, 0}, {0, 1, 0, 0});
    ctx.tick(time += 0.1);
    scopedVisits = fullVisits = 0;
    const auto scopedDelta = scoped.delta();
    const auto fullDelta = full.delta();
    REQUIRE_FALSE(scopedDelta.added.empty());
    CHECK(fullVisits == 1);
    CHECK(scopedVisits == (expectFull ? 1 : 0));
    CHECK(scopedDelta.lightsChanged == expectLightsChanged);
    CHECK(scopedDelta.lightsChanged == fullDelta.lightsChanged);
    apply(actual, scoped, scopedDelta);
    apply(expected, full, fullDelta);
    compare(actual, expected);
    CHECK(scoped.lightFrame()->lights == full.lightFrame()->lights);
    CHECK(scoped.snapshotLocalFogs() == full.snapshotLocalFogs());
  };

  step(16.0f, false, false);
  for (const auto &[id, item] : actual) {
    const bool scopedPlacement = item.path.front() == outer.get();
    CHECK(item.lights.size() == (scopedPlacement ? 2 : 1));
    CHECK(scoped.snapshotLocalFogs().at(item.localFog).visibilityRange ==
          (scopedPlacement ? 12.0f : 48.0f));
  }
  ctx.postEvent(sw.get(), "whichChoice", SFInt32{1});
  step(16.0f, false, false);
  step(40.0f, hasSwitchedFog, hasSpotLight);
  step(16.0f, hasSwitchedFog, hasSpotLight);
  ctx.postEvent(point.get(), "location", SFVec3f{1, 2, 3});
  step(0.0f, false, true);
}

TEST_CASE("switching a light or LocalFog that is loaded through an Inline updates the feed") {
  const auto parse = [](const std::string &body) {
    return x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>");
  };
  const std::string lamp = "<PointLight/>", fog = "<LocalFog visibilityRange='5'/>";
  const std::string cone = "<Shape><Cone/></Shape>";
  for (const std::string &state : {lamp, fog})
    for (const std::string &body : {std::string("<Inline url='\"leaf\"'/>"), std::string("<Inline url='\"nested\"'/>")})
      for (const bool lod : {false, true})
        for (const bool shownFirst : {false, true}) {
          CAPTURE(state);
          CAPTURE(body);
          CAPTURE(lod);
          CAPTURE(shownFirst);
          SessionOptions options;
          options.inlineResolver = [&](const auto &urls, const auto &) {
            const bool nested = urls.front().find("nested") != std::string::npos;
            auto child = parse(nested ? "<Group><Inline url='\"leaf\"'/></Group>" : state + cone);
            return std::make_shared<Scene>(std::move(child.scene));
          };
          const std::string away = "0 0 500", close = "0 0 5";
          auto session = RuntimeSession::create(parse(
              "<Shape><Box/></Shape>" +
              (lod ? "<Transform DEF='Gate' translation='" + (shownFirst ? close : away) +
                         "'><LOD forceTransitions='true' range='20'><Group>" + body + "</Group><Group/></LOD></Transform>"
                   : "<Switch DEF='Gate' whichChoice='" + std::string(shownFirst ? "0" : "-1") + "'><Group>" + body +
                         "</Group></Switch>")), options);
          auto &ctx = session->context();
          const auto gate = session->scene().resolve("Gate");
          session->tick(0);
          Feed live;
          apply(live, session->extractor(), session->fullSnapshot());
          bool shown = shownFirst;
          for (int t = 1; t <= 3; ++t) {
            shown = !shown;
            if (lod) ctx.postEvent(gate.get(), "translation", SFVec3f{0, 0, shown ? 5.0f : 500.0f});
            else ctx.postEvent(gate.get(), "whichChoice", SFInt32{shown ? 0 : -1});
            session->tick(t);
            apply(live, session->extractor(), session->delta());
            SceneExtractor fresh(ctx, session->scene());
            Feed expected;
            apply(expected, fresh, fresh.fullSnapshot());
            compare(live, expected, false);
            CHECK(session->extractor().lightFrame()->lights == fresh.lightFrame()->lights);
            CHECK(session->extractor().snapshotLocalFogs() == fresh.snapshotLocalFogs());
            CHECK(fresh.lightFrame()->lights.size() + fresh.snapshotLocalFogs().size() == (shown ? 1 : 0));
          }
        }
}

TEST_CASE("a node that only names placed content adds no light or LocalFog") {
  // Each sensor or list follows the placement it names, at the scene's root frame.
  for (const std::string &reference : {
           std::string("<LoadSensor><Inline USE='Lamp'/></LoadSensor>"),
           std::string("<TransformSensor><Group USE='Holder' containerField='targetObject'/></TransformSensor>"),
           std::string("<PointPickSensor><Group USE='Holder' containerField='pickTarget'/></PointPickSensor>")}) {
    CAPTURE(reference);
    SessionOptions options;
    options.inlineResolver = [](const auto &, const auto &) {
      auto child = x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene><PointLight/>"
                                             "<LocalFog/><Shape><Box/></Shape></Scene></X3D>");
      return std::make_shared<Scene>(std::move(child.scene));
    };
    auto session = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><Transform translation='9 0 0'><Group DEF='Holder'>"
        "<Inline DEF='Lamp' url='\"lamp.x3d\"'/></Group></Transform>" + reference + "</Scene></X3D>"), options);
    session->tick(0);
    CHECK(session->fullSnapshot().added.size() == 1);
    const auto &lights = session->extractor().lightFrame()->lights;
    REQUIRE(lights.size() == 1);
    CHECK((lights[0].worldLocation == SFVec3f{9, 0, 0}));
    CHECK(session->extractor().snapshotLocalFogs().size() == 1);
  }
}

TEST_CASE("HAnimHumanoid reference lists add no light") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
<HAnimHumanoid><HAnimJoint DEF='Root' name='humanoid_root' containerField='skeleton'>
<HAnimSegment DEF='Hips' name='sacrum'><PointLight/></HAnimSegment></HAnimJoint>
<HAnimJoint USE='Root' containerField='joints'/><HAnimSegment USE='Hips' containerField='segments'/>
</HAnimHumanoid></Scene></X3D>)"));
  session->tick(0);
  (void)session->fullSnapshot();
  CHECK(session->extractor().lightFrame()->lights.size() == 1);
}

TEST_CASE("a moved light's delta matches a walk of the whole scene") {
  std::string shapes;
  for (int i = 0; i < 50; ++i) shapes += "<Transform translation='" + std::to_string(i) + " 0 0'><Shape><Box/></Shape></Transform>";
  const std::string moving = "<Transform DEF='Mover'><PointLight DEF='Lamp'/></Transform>";
  for (const std::string &placed : {
           moving,
           "<Transform translation='3 0 0'>" + moving + "</Transform><Group><Transform USE='Mover'/></Group>",
           "<Billboard>" + moving + "</Billboard>",
           "<Collision><Shape><Box/></Shape><Group containerField='proxy'>" + moving + "</Group></Collision>",
           "<LOD range='1000'>" + moving + "<Group/></LOD>",
           "<ClipPlane/>" + moving,
           "<Shape><Appearance><RenderedTexture>" + moving +
               "<Shape><Box/></Shape></RenderedTexture></Appearance><Box/></Shape><PointLight/>"}) {
    CAPTURE(placed);
    const auto session = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene>" + shapes + placed + "</Scene></X3D>"));
    session->tick(0);
    (void)session->fullSnapshot();
    const auto &extractor = session->extractor();
    for (int step = 1; step < 4; ++step) {
      auto &ctx = session->context();
      REQUIRE(ctx.postEvent(session->scene().resolve("Mover").get(), "translation",
                            std::any(SFVec3f{float(step), 2, -float(step)})) == FieldWriteResult::Ok);
      session->tick(step);
      CHECK(session->delta().lightsChanged);
      LightSystem plain;
      CHECK(extractor.snapshotLights() == plain.collect(session->scene(), ctx.geoProjection(),
                                                        ctx.cameraWorldPosition()));
    }
  }
}

TEST_CASE("light collection visits only the paths it is given") {
  std::string shapes;
  for (int i = 0; i < 50; ++i) shapes += "<Group><Shape><Box/></Shape></Group>";
  const auto document = x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + shapes +
                                                  "<Group DEF='G'><PointLight DEF='L'/></Group></Scene></X3D>");
  const std::unordered_set<const X3DNode *> paths{document.scene.resolve("G").get(),
                                                  document.scene.resolve("L").get()};
  LightSystem lights;
  lights.lightPaths = &paths;
  x3d::WalkBudget budget(2);
  CHECK(lights.collect(document.scene, geo::builtinProjection(), budget).size() == 1);
  CHECK_FALSE(budget.tripped);
}
