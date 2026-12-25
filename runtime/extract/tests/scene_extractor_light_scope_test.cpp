// scene_extractor_light_scope_test.cpp —  acceptance: non-global DirectionalLight
// scope is honored by tagging RenderItems with in-scope lights only.
//
// X3D §17 / X3DLightNode semantics:
//   * global=TRUE  => light illuminates the WHOLE scene (all RenderItems).
//   * global=FALSE => light illuminates only geometry in the scope of its parent
//     grouping node (the scopeRoot). A RenderItem is in-scope iff the light's
//     scopeRoot is an ANCESTOR (or equal to the last grouping node on the path)
//     of that item's PathKey.
//
// Scene under test:
//
//   Group (outerGroup)
//     ├─ Group (scopeGroup)            ← scopeRoot for the scoped DirectionalLight
//     │    ├─ DirectionalLight(global=false)   [scoped light: only inside scopeGroup]
//     │    └─ Shape (shapeInside)              [INSIDE scope]
//     ├─ Shape (shapeOutside)                  [outside scope]
//     └─ PointLight(global=true)               [global light: illuminates all]
//
// Assertions:
//   A) shapeInside's RenderItem carries both lights (scoped DL + global PL).
//   B) shapeOutside's RenderItem carries only the global PointLight (not the DL).
//   C) A scene with only a global=TRUE PointLight tags all render items.
#include "SceneExtractor.hpp"

#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include "x3d/session.hpp"
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::setF;
using x3d::test::addChild;

static std::shared_ptr<X3DNode> makeTriShape() {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point",
       std::any(std::vector<SFVec3f>{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
  auto tri = createX3DNode("TriangleSet");
  setF(tri, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(tri)));
  return shape;
}

TEST_CASE("scene extractor light scope: a scoped light tags shapes inside its group only") {
  // Build: outerGroup > { scopeGroup > { DL(global=false), shapeInside },
  //                       shapeOutside, PointLight(global=true) }
  auto dl = createX3DNode("DirectionalLight");
  setF(dl, "global", std::any(false)); // explicit false (spec default for DL)

  auto shapeInside = makeTriShape();
  auto scopeGroup = createX3DNode("Group");
  addChild(scopeGroup, dl);
  addChild(scopeGroup, shapeInside);

  auto shapeOutside = makeTriShape();

  auto pl = createX3DNode("PointLight");
  setF(pl, "global", std::any(true)); // explicit true (spec default for PL)

  auto outerGroup = createX3DNode("Group");
  addChild(outerGroup, scopeGroup);
  addChild(outerGroup, shapeOutside);
  addChild(outerGroup, pl);

  Scene scene;
  scene.addRootNode(outerGroup);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.size() == 2)); // exactly two shapes emitted.

  // Find which RenderItemId corresponds to which shape.
  extract::RenderItemId idInside = extract::kInvalidRenderItemId;
  extract::RenderItemId idOutside = extract::kInvalidRenderItemId;
  for (extract::RenderItemId id : snap.added) {
    const extract::RenderItem &rec = ex.item(id);
    for (const X3DNode *n : rec.path) {
      if (n == shapeInside.get()) { idInside = id; break; }
      if (n == shapeOutside.get()) { idOutside = id; break; }
    }
  }
  CHECK((idInside != extract::kInvalidRenderItemId));
  CHECK((idOutside != extract::kInvalidRenderItemId));

  // Retrieve the tagged light lists. lightsOf() indices are positions in
  // snapshotLights() (the cached snapshot from fullSnapshot), not lights().
  const auto &allLights = ex.snapshotLights();
  CHECK((allLights.size() == 2)); // DL + PL collected.

  const std::vector<std::size_t> &insideLights = ex.lightsOf(idInside);
  const std::vector<std::size_t> &outsideLights = ex.lightsOf(idOutside);

  // A) shapeInside must be tagged with both lights.
  CHECK((insideLights.size() == 2));

  // B) shapeOutside must be tagged with only the global PointLight, not the DL.
  CHECK((outsideLights.size() == 1));
  // The one light tagging shapeOutside must be global.
  CHECK((allLights[outsideLights[0]].global == true));
  CHECK((allLights[outsideLights[0]].type == extract::LightDesc::Type::Point));

  // Double-check insideLights contains both types.
  bool hasDir = false, hasPoint = false;
  for (std::size_t li : insideLights) {
    if (allLights[li].type == extract::LightDesc::Type::Directional) hasDir = true;
    if (allLights[li].type == extract::LightDesc::Type::Point) hasPoint = true;
  }
  CHECK((hasDir && hasPoint));

  // lightApplies is the same rule for a host that holds LightDescs without
  // their snapshot indices: it agrees with lightsOf for every pair.
  for (extract::RenderItemId id : {idInside, idOutside}) {
    const auto &tagged = ex.lightsOf(id);
    for (std::size_t li = 0; li < allLights.size(); ++li) {
      const bool listed = std::find(tagged.begin(), tagged.end(), li) != tagged.end();
      CHECK(extract::lightApplies(allLights[li], ex.item(id)) == listed);
      CHECK(extract::lightApplies(allLights[li], ex.item(id).path) == listed);
    }
  }
  // A light a host adds itself (a headlight) has no node and reaches everything.
  CHECK(extract::lightApplies(extract::LightDesc{}, ex.item(idOutside)));
}

// §17.2.1.2: a light with global FALSE in a group of its own lights nothing
// outside that group; one at the scene root has no parent group and is
// scene-wide; the scope reaches descendants at any depth.
TEST_CASE("lightApplies: scope follows the light's parent group") {
  auto scoped = [] {
    auto light = createX3DNode("SpotLight");
    setF(light, "global", std::any(false));
    return light;
  };
  auto alone = createX3DNode("Group"); // holds only its light
  auto aloneLight = scoped();
  addChild(alone, aloneLight);
  auto deep = createX3DNode("Transform");
  auto deepShape = makeTriShape();
  addChild(deep, deepShape);
  auto holder = createX3DNode("Group"); // light beside a Transform holding a shape
  auto holderLight = scoped();
  addChild(holder, holderLight);
  addChild(holder, deep);
  auto rootLight = scoped();
  auto rootShape = makeTriShape();

  Scene scene;
  scene.addRootNode(alone);
  scene.addRootNode(holder);
  scene.addRootNode(rootLight);
  scene.addRootNode(rootShape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  const auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 2);

  auto itemOf = [&](const X3DNode *shape) -> const extract::RenderItem & {
    for (extract::RenderItemId id : snap.added)
      if (ex.item(id).path.back() == shape) return ex.item(id);
    FAIL("no item for the shape");
    return ex.item(snap.added.front());
  };
  auto lightOf = [&](const X3DNode *node) -> const extract::LightDesc & {
    for (const auto &L : ex.snapshotLights())
      if (L.node == node) return L;
    FAIL("no light for the node");
    return ex.snapshotLights().front();
  };
  const auto &inDeep = itemOf(deepShape.get());
  const auto &atRoot = itemOf(rootShape.get());
  CHECK_FALSE(extract::lightApplies(lightOf(aloneLight.get()), inDeep));
  CHECK_FALSE(extract::lightApplies(lightOf(aloneLight.get()), atRoot));
  CHECK(extract::lightApplies(lightOf(holderLight.get()), inDeep));
  CHECK_FALSE(extract::lightApplies(lightOf(holderLight.get()), atRoot));
  CHECK(extract::lightApplies(lightOf(rootLight.get()), inDeep));
  CHECK(extract::lightApplies(lightOf(rootLight.get()), atRoot));
}

TEST_CASE("scene extractor light scope: a global PointLight tags every item") {
  auto pl = createX3DNode("PointLight");
  setF(pl, "global", std::any(true));

  auto shape1 = makeTriShape();
  auto shape2 = makeTriShape();

  auto group = createX3DNode("Group");
  addChild(group, pl);
  addChild(group, shape1);
  addChild(group, shape2);

  Scene scene;
  scene.addRootNode(group);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.size() == 2));

  for (extract::RenderItemId id : snap.added) {
    const std::vector<std::size_t> &lit = ex.lightsOf(id);
    CHECK((lit.size() == 1)); // exactly the one global light.
  }
}

TEST_CASE("scene extractor light scope: no lights gives empty light lists") {
  auto shape = makeTriShape();
  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.size() == 1));
  CHECK((ex.lightsOf(snap.added[0]).empty()));
}

TEST_CASE("delta oracle: lightsChanged exposes current cached descriptors and scope") {
  int edit = 0;
  SUBCASE("on") {}
  SUBCASE("global") { edit = 1; }
  SUBCASE("color") { edit = 2; }
  SUBCASE("ancestor translation") { edit = 3; }
  SUBCASE("enabled from empty cache") { edit = 4; }
  auto light = createX3DNode("PointLight"), parent = createX3DNode("Transform");
  setF(light, "global", false);
  if (edit == 4) setF(light, "on", false);
  addChild(parent, light); addChild(parent, makeTriShape());
  Scene scene; scene.rootNodes = {parent,makeTriShape()};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  REQUIRE(ex.fullSnapshot().added.size() == 2);
  if (edit == 0) ctx.postEvent(light.get(), "on", false);
  if (edit == 1) ctx.postEvent(light.get(), "global", true);
  if (edit == 2) ctx.postEvent(light.get(), "color", SFColor{1,0,0});
  if (edit == 3) ctx.postEvent(parent.get(), "translation", SFVec3f{3,0,0});
  if (edit == 4) ctx.postEvent(light.get(), "on", true);
  ctx.tick(1); CHECK(ex.delta().lightsChanged);
  auto current = ex.lights();
  CHECK(ex.snapshotLights().size() == current.size());
  if (!current.empty() && !ex.snapshotLights().empty()) {
    CHECK(ex.snapshotLights()[0].global == current[0].global);
    CHECK(ex.snapshotLights()[0].color.g == doctest::Approx(current[0].color.g));
    CHECK(ex.snapshotLights()[0].worldLocation.x == doctest::Approx(current[0].worldLocation.x));
  }
  const std::size_t outsideCount = !current.empty() && current[0].global ? 1 : 0;
  CHECK(ex.item(1).lights.size() == outsideCount);
}

TEST_CASE("local lights and projectors retain their USE placement scope") {
  auto shared = createX3DNode("Group");
  auto light = createX3DNode("DirectionalLight");
  auto projector = createX3DNode("TextureProjector");
  setF(light, "global", std::any(false));
  setF(projector, "global", std::any(false));
  addChild(shared, light);
  addChild(shared, projector);
  addChild(shared, makeTriShape());
  auto left = createX3DNode("Transform"), right = createX3DNode("Transform");
  setF(right, "rotation", std::any(SFRotation{0, 1, 0, 1.57079632679f}));
  addChild(left, shared);
  addChild(right, shared);
  Scene scene;
  scene.addRootNode(left);
  scene.addRootNode(right);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 2);
  REQUIRE(ex.snapshotLights().size() == 2);
  auto projectors = ex.projectors();
  REQUIRE(projectors.size() == 2);
  for (auto id : snap.added) {
    const auto &item = ex.item(id);
    REQUIRE(ex.lightsOf(id).size() == 1);
    auto index = ex.lightsOf(id).front();
    CHECK(ex.snapshotLights()[index].scopePath.front() == item.path.front());
    unsigned applicable = 0;
    for (const auto &p : projectors) {
      if (extract::projectorApplies(p, item)) {
        ++applicable;
        CHECK(p.scopePath.front() == item.path.front());
      }
    }
    CHECK(applicable == 1);
  }
}

TEST_CASE("Billboard light and projector frames follow the tracked view") {
  auto billboard = createX3DNode("Billboard");
  auto light = createX3DNode("PointLight");
  auto projector = createX3DNode("TextureProjector");
  setF(light, "location", std::any(SFVec3f{0, 0, 1}));
  setF(projector, "location", std::any(SFVec3f{0, 0, 1}));
  addChild(billboard, light);
  addChild(billboard, projector);
  Scene scene;
  scene.addRootNode(billboard);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  // Head poses are relative to the unbound viewer at (0 0 10): eye at (0 0 10).
  ctx.setHeadPose({0, 0, 0}, {0, 1, 0, 0});
  ctx.tick(0.0);
  extract::SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();
  REQUIRE(ex.lights().size() == 1);
  CHECK(ex.lights()[0].worldLocation.z == doctest::Approx(1));
  ctx.setHeadPose({10, 0, -10}, {0, 1, 0, 0}); // eye at (10 0 0)
  ctx.tick(0.1);
  auto delta = ex.delta();
  CHECK(delta.lightsChanged);
  auto lights = ex.lights();
  CHECK(lights[0].worldLocation.x == doctest::Approx(1));
  CHECK(lights[0].worldLocation.z == doctest::Approx(0).epsilon(0.0001));
  auto projectors = ex.projectors();
  REQUIRE(projectors.size() == 1);
  CHECK(projectors[0].worldLocation.x == doctest::Approx(1));
  CHECK(projectors[0].worldLocation.z == doctest::Approx(0).epsilon(0.0001));
  ctx.tick(0.2);
  CHECK_FALSE(ex.delta().lightsChanged);
}

TEST_CASE("free Billboard lights invalidate on camera roll without eye motion") {
  auto billboard = createX3DNode("Billboard");
  setF(billboard, "axisOfRotation", std::any(SFVec3f{0, 0, 0}));
  auto light = createX3DNode("PointLight");
  setF(light, "location", std::any(SFVec3f{1, 0, 0}));
  addChild(billboard, light);
  Scene scene;
  scene.addRootNode(billboard);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.setHeadPose({0, 0, 10}, {0, 1, 0, 0});
  ctx.tick(0.0);
  extract::SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();
  REQUIRE(ex.snapshotLights().size() == 1);
  CHECK(ex.snapshotLights()[0].worldLocation.x == doctest::Approx(1));
  const auto eye = ctx.cameraWorldPosition();
  ctx.setHeadPose({0, 0, 10}, {0, 0, 1, 1.57079632679f});
  ctx.tick(0.1);
  REQUIRE(ctx.cameraWorldPosition() == eye);
  CHECK(ex.delta().lightsChanged);
  REQUIRE(ex.snapshotLights().size() == 1);
  CHECK(ex.snapshotLights()[0].worldLocation.x == doctest::Approx(0).epsilon(0.0001));
  CHECK(std::fabs(ex.snapshotLights()[0].worldLocation.y) == doctest::Approx(1));
  CHECK(ex.snapshotLights()[0].worldLocation == ex.lights()[0].worldLocation);
  ctx.tick(0.2);
  CHECK_FALSE(ex.delta().lightsChanged);
}

TEST_CASE("LightFrame: one revisioned value of lights and per-placement sets") {
  auto light = createX3DNode("PointLight"), parent = createX3DNode("Transform");
  setF(light, "global", false);
  auto inside = makeTriShape();
  addChild(parent, light); addChild(parent, inside);
  auto other = createX3DNode("Transform");
  addChild(other, makeTriShape());
  auto spare = makeTriShape();
  Scene scene; scene.rootNodes = {parent, other};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 2);

  auto f1 = ex.lightFrame();
  REQUIRE(f1);
  CHECK(f1->revision == 1);
  CHECK(f1->lights == ex.snapshotLights());
  for (auto id : snap.added) {
    const auto &set = f1->lightsOf(id);
    CHECK(std::vector<std::size_t>(set.begin(), set.end()) == ex.lightsOf(id));
  }
  CHECK(f1->sets.size() == 2); // {scoped light} and {}

  // Unrelated animation: same object, same revision.
  ctx.postEvent(other.get(), "translation", SFVec3f{1, 0, 0});
  ctx.tick(1); (void)ex.delta();
  CHECK(ex.lightFrame() == f1);

  // A scalar light edit: new revision, values match the fresh collection.
  ctx.postEvent(light.get(), "intensity", 0.25f);
  ctx.tick(2); CHECK(ex.delta().lightsChanged);
  auto f2 = ex.lightFrame();
  CHECK(f2 != f1);
  CHECK(f2->revision == 2);
  REQUIRE(f2->lights.size() == 1);
  CHECK(f2->lights[0].intensity == doctest::Approx(0.25f));
  CHECK(f1->lights[0].intensity == doctest::Approx(1.0f)); // published frames never change

  // A new placement inside the light's scope joins the scoped set.
  ctx.postEvent(parent.get(), "addChildren", MFNode{spare});
  ctx.tick(3); auto d = ex.delta();
  REQUIRE_FALSE(d.added.empty());
  auto f3 = ex.lightFrame();
  CHECK(f3->revision == 3);
  for (auto id : d.added) {
    if (ex.item(id).path.front() != parent.get()) continue;
    CHECK(f3->lightsOf(id).size() == 1);
  }
  // Removed slots report no set.
  for (auto id : d.removed)
    if (std::find(d.added.begin(), d.added.end(), id) == d.added.end())
      CHECK(f3->lightsOf(id).empty());
}

TEST_CASE("lightFalloff: the §17.2.2.4 radius, attenuation and spot factors") {
  extract::LightDesc point;
  point.type = extract::LightDesc::Type::Point;
  point.worldLocation = {0, 0, 0};
  point.attenuation = {0, 0.5f, 0};
  point.radius = 10;
  CHECK(extract::lightFalloff(point, {1, 0, 0}) == doctest::Approx(1.0f)); // max(.,1)
  CHECK(extract::lightFalloff(point, {4, 0, 0}) == doctest::Approx(0.5f));
  CHECK(extract::lightFalloff(point, {11, 0, 0}) == 0.0f);

  extract::LightDesc spot = point;
  spot.type = extract::LightDesc::Type::Spot;
  spot.attenuation = {1, 0, 0};
  spot.worldDirection = {0, 0, -1};
  spot.beamWidth = 0.2f;
  spot.cutOffAngle = 0.6f;
  CHECK(extract::lightFalloff(spot, {0, 0, -5}) == doctest::Approx(1.0f));
  const float a = 0.4f; // halfway between beam and cutoff
  CHECK(extract::lightFalloff(spot, {5 * std::sin(a), 0, -5 * std::cos(a)}) ==
        doctest::Approx(0.5f));
  CHECK(extract::lightFalloff(spot, {5 * std::sin(0.7f), 0, -5 * std::cos(0.7f)}) == 0.0f);

  extract::LightDesc dir;
  CHECK(extract::lightFalloff(dir, {100, 0, 0}) == 1.0f);
}

TEST_CASE("LightFrame tracks scoped light values and per-placement shadow eligibility") {
  auto light = createX3DNode("DirectionalLight");
  setF(light, "direction", SFVec3f{1, 1, 0});
  setF(light, "color", SFColor{0.25f, 0.5f, 0.75f});
  setF(light, "intensity", 3.0f);
  setF(light, "ambientIntensity", 0.2f);
  setF(light, "shadows", true);
  setF(light, "shadowIntensity", 0.4f);
  auto disabled = createX3DNode("PointLight");
  setF(disabled, "on", false);
  auto inside = makeTriShape();
  auto outside = makeTriShape();
  auto parent = createX3DNode("Transform");
  setF(parent, "scale", SFVec3f{2, 3, 4});
  setF(parent, "rotation", SFRotation{0, 0, 1, 1.57079632679f});
  addChild(parent, light);
  addChild(parent, inside);
  Scene scene;
  scene.rootNodes = {parent, outside, disabled};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto initial = ex.fullSnapshot();
  REQUIRE(initial.added.size() == 2);
  auto scoped = initial.added.front(), other = initial.added.back();
  if (ex.item(scoped).path.empty() || ex.item(scoped).path.front() != parent.get())
    std::swap(scoped, other);
  const auto first = ex.lightFrame();
  REQUIRE(first->lights.size() == 1);
  REQUIRE(first->lightsOf(scoped).size() == 1);
  CHECK(first->lightsOf(other).empty());
  const auto &d = first->lights.front();
  CHECK(d.color == SFColor{0.25f, 0.5f, 0.75f});
  CHECK(d.intensity == doctest::Approx(3));
  CHECK(d.ambientIntensity == doctest::Approx(0.2));
  CHECK(d.worldDirection.x == doctest::Approx(-3 / std::sqrt(13.0f)));
  CHECK(d.worldDirection.y == doctest::Approx(2 / std::sqrt(13.0f)));
  CHECK(extract::lightFalloff(d, {1, 0, 0}) == 1.0f);
  CHECK(extract::lightFalloff(d, {100, 0, 0}) == 1.0f);
  CHECK(d.shadows);
  CHECK(d.shadowIntensity == doctest::Approx(0.4));
  CHECK(ex.item(scoped).castShadow);
  CHECK(ex.item(other).castShadow);

  ctx.postEvent(inside.get(), "visible", false);
  ctx.postEvent(outside.get(), "castShadow", false);
  ctx.postEvent(light.get(), "shadows", false);
  ctx.postEvent(light.get(), "shadowIntensity", 0.7f);
  ctx.tick(1);
  const auto edited = ex.delta();
  CHECK(edited.lightsChanged);
  REQUIRE(edited.added.size() == 1);
  other = edited.added.front();
  REQUIRE(ex.item(other).path.front() == outside.get());
  const auto second = ex.lightFrame();
  REQUIRE(second->lights.size() == 1);
  CHECK_FALSE(second->lights.front().shadows);
  CHECK(second->lights.front().shadowIntensity == doctest::Approx(0.7));
  CHECK(second->lightsOf(other).empty());
  CHECK_FALSE(ex.item(other).castShadow);

  ctx.postEvent(inside.get(), "visible", true);
  ctx.postEvent(light.get(), "global", true);
  ctx.tick(2);
  const auto restored = ex.delta();
  REQUIRE(restored.added.size() == 2);
  const auto third = ex.lightFrame();
  for (const auto id : restored.added) {
    CHECK(third->lightsOf(id).size() == 1);
    CHECK(ex.item(id).castShadow == (ex.item(id).path.front() == parent.get()));
  }
}

TEST_CASE("Shape bboxCenter and bboxSize are exposed as independent bounding hints") {
  // §12.4.8/prose/4: bboxCenter and bboxSize of a Shape specify a bounding box
  // that encloses the Shape's geometry; this is a hint for optimization.
  // §10.2.2/prose/1: bboxSize -1 -1 -1 means "not specified" (behaves as if
  // infinitely large), any nonnegative value is a real hint, and 0 0 0 is a
  // valid point box. The hint is exposed independently of the mesh bounds.
  auto makeHinted = [](SFVec3f center, SFVec3f size) {
    auto coord = createX3DNode("Coordinate");
    setF(coord, "point", std::any(std::vector<SFVec3f>{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
    auto tri = createX3DNode("TriangleSet");
    setF(tri, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
    auto shape = createX3DNode("Shape");
    setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(tri)));
    setF(shape, "bboxCenter", std::any(center));
    setF(shape, "bboxSize", std::any(size));
    return shape;
  };

  // Default hint: bboxCenter 0 0 0, bboxSize -1 -1 -1 (unspecified => infinite).
  auto plain = makeHinted(SFVec3f{0, 0, 0}, SFVec3f{-1, -1, -1});
  // Authored hint: bboxCenter 2 0 0, bboxSize 10 10 10 encloses the triangle.
  auto hinted = makeHinted(SFVec3f{2, 0, 0}, SFVec3f{10, 10, 10});
  // Boundary: bboxSize 0 0 0 is valid and represents a point (§10.2.2).
  auto dot = makeHinted(SFVec3f{0, 0, 0}, SFVec3f{0, 0, 0});

  Scene scene;
  scene.rootNodes = {plain, hinted, dot};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  // The authored hint fields are readable back through the field table.
  const auto fieldOf = [](const X3DNode &n, const char *name) {
    return findField(n, name);
  };
  REQUIRE(fieldOf(*plain, "bboxCenter") != nullptr);
  REQUIRE(fieldOf(*plain, "bboxSize") != nullptr);
  CHECK(std::any_cast<SFVec3f>(fieldOf(*plain, "bboxCenter")->get(*plain)) == SFVec3f{0, 0, 0});
  CHECK(std::any_cast<SFVec3f>(fieldOf(*plain, "bboxSize")->get(*plain)) == SFVec3f{-1, -1, -1});
  CHECK(std::any_cast<SFVec3f>(fieldOf(*hinted, "bboxCenter")->get(*hinted)) == SFVec3f{2, 0, 0});
  CHECK(std::any_cast<SFVec3f>(fieldOf(*hinted, "bboxSize")->get(*hinted)) == SFVec3f{10, 10, 10});
  CHECK(std::any_cast<SFVec3f>(fieldOf(*dot, "bboxSize")->get(*dot)) == SFVec3f{0, 0, 0});

  // The authored bboxCenter 2 0 0 / bboxSize 10 10 10 become the Shape's local
  // bounding box (centred on bboxCenter, dimension bboxSize), not the triangle's
  // own extent of 0..1.
  Aabb hintedB = ctx.localBounds(hinted.get());
  Aabb plainB = ctx.localBounds(plain.get());
  Aabb dotB = ctx.localBounds(dot.get());
  CHECK(!hintedB.empty);
  CHECK(hintedB.min == SFVec3f{-3, -5, -5});   // 2 0 0 minus 10 10 10 / 2
  CHECK(hintedB.max == SFVec3f{7, 5, 5});      // 2 0 0 plus 10 10 10 / 2
  CHECK(hintedB.size() == SFVec3f{10, 10, 10});
  // Default -1 -1 -1 is "not specified": the box falls back to the geometry.
  CHECK(!plainB.empty);
  CHECK(plainB.size().x == doctest::Approx(1));
  CHECK(plainB.min.x == doctest::Approx(0));
  // Boundary: bboxSize 0 0 0 is a valid point box, not an error.
  CHECK(!dotB.empty);
  CHECK(dotB.size() == SFVec3f{0, 0, 0});
  CHECK(dotB.min == SFVec3f{0, 0, 0});
  CHECK(dotB.max == SFVec3f{0, 0, 0});
}

TEST_CASE("DirectionalLight direction composes through nested ancestor Transforms") {
  // World = Outer * Inner * local. Local X -> (Inner: rotZ 90) -> +Y -> (Outer: rotX 90) -> +Z.
  // Inner alone would give +Y; Outer alone would give +X.
  auto light = createX3DNode("DirectionalLight");
  setF(light, "direction", SFVec3f{1, 0, 0});
  auto inner = createX3DNode("Transform");
  setF(inner, "rotation", SFRotation{0, 0, 1, 1.57079632679f});
  auto outer = createX3DNode("Transform");
  setF(outer, "rotation", SFRotation{1, 0, 0, 1.57079632679f});
  addChild(inner, light);
  addChild(inner, makeTriShape());
  addChild(outer, inner);

  Scene scene;
  scene.rootNodes = {outer};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();
  const auto frame = ex.lightFrame();
  REQUIRE(frame->lights.size() == 1);
  const auto &d = frame->lights.front();
  CHECK(std::fabs(d.worldDirection.x) < 1e-4f);
  CHECK(std::fabs(d.worldDirection.y) < 1e-4f);
  CHECK(d.worldDirection.z == doctest::Approx(1).epsilon(1e-4));
}

// lightsOf() is found through an index of the scopes, so check it against
// lightApplies() for every pair: USE instances of one lit group, nested scopes,
// layers, scene-wide lights and a RenderedTexture's own scene.
TEST_CASE("scene extractor light scope: every item lists exactly the lights that apply, in order") {
  auto session = x3d::sdk::RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <LayerSet order='0 1 2'>
      <Layer><PointLight/><Shape><Box/></Shape>
        <Group><DirectionalLight/><Shape><Box/></Shape></Group></Layer>
      <Layer><SpotLight global='false'/><Shape><Box/></Shape></Layer>
    </LayerSet>
    <DirectionalLight DEF='ROOT'/>
    <Group><Shape><Box/></Shape><PointLight DEF='GLOBAL'/></Group>
    <Group DEF='LIT'><DirectionalLight DEF='LAMP'/><Shape><Box/></Shape>
      <Transform><PointLight global='false'/><Shape><Sphere/></Shape></Transform></Group>
    <Transform translation='5 0 0'><Group USE='LIT'/></Transform>
    <Transform translation='9 0 0'><Group USE='LIT'/><Shape><Box/></Shape></Transform>
    <Shape><Appearance><RenderedTexture><DirectionalLight/><Shape><Cone/></Shape>
      <Group><DirectionalLight/><Shape><Cone/></Shape></Group></RenderedTexture></Appearance><Box/></Shape>
  </Scene></X3D>)", x3d::codec::Encoding::XML));
  auto &ex = session->extractor();
  const auto check = [&](std::size_t &pairs) {
    const auto &lights = ex.snapshotLights();
    pairs = 0;
    for (const auto id : ex.placementOrder()) {
      std::vector<std::size_t> expected;
      for (std::size_t i = 0; i < lights.size(); ++i)
        if (extract::lightApplies(lights[i], ex.item(id).path)) expected.push_back(i);
      CHECK(ex.lightsOf(id) == expected);
      pairs += expected.size();
    }
    CHECK(pairs > 0);
    CHECK(pairs < lights.size() * ex.placementOrder().size());
  };
  std::size_t before = 0, after = 0;
  (void)session->fullSnapshot();
  CHECK(ex.snapshotLights().size() == 13);
  check(before);
  // A scope that becomes scene-wide is indexed again.
  X3DNode *lamp = nullptr;
  for (const auto &light : ex.snapshotLights())
    if (light.node && light.node->getDEF() == "LAMP") lamp = const_cast<X3DNode *>(light.node);
  REQUIRE(lamp != nullptr);
  session->context().postEvent(lamp, "global", std::any(true));
  session->tick(1.0);
  (void)session->delta();
  check(after);
  CHECK(after > before);
}

// §9.4.2: Inline.global, new in X3D 4.0, decides whether the global lights of
// the Inline scene reach outside it.
TEST_CASE("Inline.global confines the lights and projectors of its scene") {
  struct Reach {
    std::size_t outside, inside;
    bool projector;
  };
  const auto reach = [](const std::string &version, const std::string &outer,
                        const std::string &inner) {
    const auto world = [&](const std::string &body) {
      return "<X3D profile='Full' version='" + version + "'><Scene>" + body + "</Scene></X3D>";
    };
    const std::string shape =
        "<Shape><Appearance><Material/></Appearance><Box/></Shape>";
    const auto resolvers = x3d::codec::assetResolversFrom(
        [&](const std::string &url, x3d::sdk::AssetKind) {
          const std::string text =
              url == "outer.x3d" ? world("<Inline url='\"inner.x3d\"' " + inner + "/>")
                                 : world("<PointLight/><TextureProjector/>" + shape);
          return x3d::sdk::AssetResult::makeReady({text.begin(), text.end()});
        });
    const auto session = x3d::sdk::RuntimeSession::create(
        x3d::sdk::parseDocument(world("<Inline url='\"outer.x3d\"' " + outer + "/>" + shape),
                                x3d::sdk::Encoding::XML, "", resolvers.proto,
                                resolvers.inlineScene),
        x3d::sdk::SessionOptions{});
    session->tick(0);
    auto &extractor = session->extractor();
    const auto snapshot = extractor.fullSnapshot();
    Reach result{99, 99, false};
    const auto projectors = extractor.projectors();
    REQUIRE(projectors.size() == 1);
    for (const auto id : snapshot.added) {
      const auto &item = extractor.item(id);
      const bool outside = item.path.size() == 1;
      (outside ? result.outside : result.inside) = extractor.lightsOf(id).size();
      if (outside) result.projector = extract::projectorApplies(projectors[0], item);
    }
    return result;
  };
  const std::string yes = "global='true'", no = "global='false'";
  struct Case {
    std::string version, outer, inner;
    bool reaches;
  };
  for (const Case &c : {Case{"4.0", "", "", false}, Case{"4.0", yes, no, false}, Case{"4.0", no, yes, false},
                        Case{"4.0", yes, yes, true}, Case{"3.3", "", "", true}}) {
    CAPTURE(c.version);
    CAPTURE(c.outer);
    CAPTURE(c.inner);
    const Reach r = reach(c.version, c.outer, c.inner);
    CHECK(r.inside == 1);
    CHECK(r.outside == (c.reaches ? 1u : 0u));
    CHECK(r.projector == c.reaches);
  }
}
