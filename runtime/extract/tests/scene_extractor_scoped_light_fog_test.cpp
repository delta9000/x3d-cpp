#include "SceneExtractor.hpp"
#include "ViewDependentSystem.hpp"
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
}

void compare(const Feed &actual, const Feed &full) {
  REQUIRE(actual.size() == full.size());
  std::map<PathKey, const RenderItem *> byPath;
  for (const auto &[id, item] : actual) byPath.emplace(item.path, &item);
  REQUIRE(byPath.size() == full.size());
  for (const auto &[id, expected] : full) {
    REQUIRE(byPath.count(expected.path) == 1);
    const auto &item = *byPath.at(expected.path);
    CHECK(item.geometry == expected.geometry);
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
  bool hasSwitchedState = true;
  bool hasSpotLight = false;
  SUBCASE("selected subtree has a light") {
    hasSpotLight = true;
    const auto light = createX3DNode("SpotLight");
    setF(light, "global", false);
    x3d::test::addChild(statefulGroup, light);
  }
  SUBCASE("selected subtree has a LocalFog") {
    x3d::test::addChild(statefulGroup, localFog(4.0f));
  }
  SUBCASE("only ancestors supply lights and LocalFog") {
    hasSwitchedState = false;
  }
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
    result.externalGeometryResolverWithContext = [&](const ExternalGeometryRequest &) {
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
  step(40.0f, hasSwitchedState, hasSpotLight);
  step(16.0f, hasSwitchedState, hasSpotLight);
  ctx.postEvent(point.get(), "location", SFVec3f{1, 2, 3});
  step(0.0f, true, true);
}
