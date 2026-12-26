// Delta consumption uses tick generation, including ticks with equal clock values.
// Before a snapshot, delta() supplies one; repeated consumption yields no changes.
#include "SceneExtractor.hpp"

#include "RuntimeSession.hpp"
#include "X3DParse.hpp"

#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <algorithm>
#include <cstdint>
#include <memory>
#include <map>
#include <set>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::addChild;

namespace {
// One Transform over one Box — the Transform is what we animate.
Scene makeScene(std::shared_ptr<X3DNode> &xfOut) {
  auto box = createX3DNode("Box");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(box)));
  auto xf = createX3DNode("Transform");
  addChild(xf, shape);
  Scene scene;
  scene.rootNodes.push_back(xf);
  xfOut = xf;
  return scene;
}

} // namespace

TEST_CASE("delta contract: tickGeneration is monotonic and clock-independent") {
  X3DExecutionContext ctx;
  CHECK(ctx.tickGeneration() == 0); // no advance has happened yet.

  ctx.tick(1.0);
  CHECK(ctx.tickGeneration() == 1);

  // A PAUSED consumer: same clock value, real advances. now() cannot tell these
  // apart; the generation can.
  ctx.tick(1.0);
  ctx.tick(1.0);
  CHECK(ctx.tickGeneration() == 3);
  CHECK(ctx.now() == 1.0);

  // Even a clock that goes backwards (replay/scrub) still advances generation.
  ctx.tick(0.5);
  CHECK(ctx.tickGeneration() == 4);
}

TEST_CASE("delta contract: a PAUSED clock still yields deltas") {
  // Equal timestamps still run the cascade and consume distinct generations.
  std::shared_ptr<X3DNode> xf;
  Scene scene = makeScene(xf);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.buildFrom(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();

  for (int i = 1; i <= 3; ++i) {
    REQUIRE(ctx.writeField(xf.get(), "translation",
                           std::any(SFVec3f{static_cast<float>(i), 0, 0})) ==
            FieldWriteResult::Ok);
    ctx.tick(2.0); // clock FROZEN across every iteration.
    RenderDelta d = ex.delta();
    // Each frozen-clock tick still reports its own change.
    CHECK(d.updatedTransform.size() == 1);
  }
}

TEST_CASE("delta contract: second delta() with no tick returns EMPTY, not garbage") {
  std::shared_ptr<X3DNode> xf;
  Scene scene = makeScene(xf);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.buildFrom(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();

  REQUIRE(ctx.writeField(xf.get(), "translation", std::any(SFVec3f{5, 0, 0})) ==
          FieldWriteResult::Ok);
  ctx.tick(1.0);

  RenderDelta first = ex.delta();
  CHECK(first.updatedTransform.size() == 1);

  // No tick() in between: nothing CAN have changed, so the answer is an
  // empty delta.
  RenderDelta second = ex.delta();
  CHECK(second.updatedTransform.empty());
  CHECK(second.added.empty());
  CHECK(second.removed.empty());
  CHECK(second.updatedGeometry.empty());
  CHECK(second.updatedMaterial.empty());

  // ...and a real advance resumes reporting.
  REQUIRE(ctx.writeField(xf.get(), "translation", std::any(SFVec3f{6, 0, 0})) ==
          FieldWriteResult::Ok);
  ctx.tick(2.0);
  RenderDelta third = ex.delta();
  CHECK(third.updatedTransform.size() == 1);
}

TEST_CASE("delta contract: delta() with no prior fullSnapshot yields the baseline") {
  // No baseline to diff against => a full snapshot is the baseline. Every item
  // lands in `added`, which is the same upload path frame 0 uses, so a consumer
  // that skipped fullSnapshot() still gets a correct first frame rather than an
  // assert (debug) or a walk over zero-initialised state (NDEBUG).
  std::shared_ptr<X3DNode> xf;
  Scene scene = makeScene(xf);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.buildFrom(scene);
  SceneExtractor ex(ctx, scene);

  RenderDelta d = ex.delta(); // no fullSnapshot() first.
  CHECK(d.added.size() == 1);
  CHECK(ex.itemCount() == 1);
  CHECK(d.cameraChanged);
  CHECK(d.backgroundChanged);
  CHECK(d.lightsChanged);

  // The promotion seeds the guard, so the NEXT delta() with no tick is empty
  // rather than a second full snapshot.
  RenderDelta again = ex.delta();
  CHECK(again.added.empty());
}

TEST_CASE("delta contract: geometry replacement removal and reattachment reach consumers") {
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  std::weak_ptr<X3DNode> dead = box;
  setF(shape, "geometry", box);
  Scene scene; scene.rootNodes.push_back(shape);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  const auto initial = ex.fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  auto retained = ex.item(initial.added[0]).mesh;
  box.reset(); // the scene alone owns the old node

  // Simulate a real consumer: removals first, additions/updates second. Keeping
  // only non-owning geometry identity and an immutable mesh makes node lifetime
  // independent of the mirror (a copied RenderItem is not a scene owner).
  std::map<RenderItemId, RenderItem> mirror;
  auto apply = [&](const RenderDelta &d) {
    for (auto id : d.removed) mirror.erase(id);
    for (auto id : d.added) mirror.insert_or_assign(id, ex.item(id));
    for (const auto *updates : {&d.updatedTransform, &d.updatedGeometry, &d.updatedMaterial})
      for (auto id : *updates) {
        REQUIRE(mirror.count(id) == 1);
        mirror.insert_or_assign(id, ex.item(id));
      }
    SceneExtractor oracle(ctx, scene);
    auto snap = oracle.fullSnapshot();
    REQUIRE(mirror.size() == snap.added.size());
    for (auto id : snap.added) {
      const auto &expected = oracle.item(id);
      auto found = std::find_if(mirror.begin(), mirror.end(), [&](const auto &p) {
        return p.second.path == expected.path;
      });
      REQUIRE(found != mirror.end());
      CHECK(found->second.geometry.node == expected.geometry.node);
      CHECK(found->second.mesh->positions == expected.mesh->positions);
      CHECK(found->second.mesh->indices == expected.mesh->indices);
    }
  };
  apply(initial);
  auto sphere = createX3DNode("Sphere");
  for (const auto &geometry : {sphere, std::shared_ptr<X3DNode>{}, sphere}) {
    ctx.postEvent(shape.get(), "set_geometry", geometry);
    ctx.tick(1); // same timestamp, three separate changes
    const auto d = ex.delta();
    apply(d);
    CHECK(dead.expired());
    CHECK(mirror.size() == (geometry ? 1 : 0));
    const auto repeated = ex.delta();
    CHECK(repeated.added.empty());
    CHECK(repeated.removed.empty());
  }
  CHECK_FALSE(retained->positions.empty()); // immutable payload still owned
}

TEST_CASE("delta contract: shared group topology preserves every placement") {
  auto group = createX3DNode("Group");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", createX3DNode("Box"));
  addChild(group, shape);
  auto left = createX3DNode("Transform"), right = createX3DNode("Transform");
  setF(left, "translation", SFVec3f{-10,0,0});
  setF(right, "translation", SFVec3f{10,0,0});
  addChild(left, group); addChild(right, group);
  Scene scene; scene.rootNodes = {left, right};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  REQUIRE(ex.fullSnapshot().added.size() == 2);
  auto extra = createX3DNode("Shape");
  setF(extra, "geometry", createX3DNode("Sphere"));
  ctx.postEvent(group.get(), "children", std::vector<std::shared_ptr<X3DNode>>{shape, extra});
  ctx.tick(0);
  const auto d = ex.delta();
  REQUIRE(d.removed.size() == 2);
  REQUIRE(d.added.size() == 4);
  std::vector<float> positions;
  positions.reserve(d.added.size());
  for (auto id : d.added) positions.push_back(ex.item(id).worldTransform.m[12]);
  std::sort(positions.begin(), positions.end());
  CHECK((positions == std::vector<float>{-10,-10,10,10}));
  CHECK(ex.delta().added.empty()); // at most one rebuild for this tick
}

TEST_CASE("delta contract: structural replacement precedes stale dirty path traversal") {
  auto root = createX3DNode("Group"), child = createX3DNode("Transform");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", createX3DNode("Box"));
  addChild(child, shape); addChild(root, child);
  Scene scene; scene.rootNodes = {root};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  REQUIRE(ex.fullSnapshot().added.size() == 1);
  std::weak_ptr<X3DNode> dead = child;
  ctx.postEvent(child.get(), "translation", SFVec3f{2,0,0});
  ctx.postEvent(root.get(), "children", std::vector<std::shared_ptr<X3DNode>>{});
  child.reset(); shape.reset();
  ctx.tick(0);
  CHECK(dead.expired());
  auto d = ex.delta(); // must not reaccumulate through the destroyed Transform
  CHECK(d.removed == std::vector<RenderItemId>{0});
  CHECK(d.added.empty());
  ctx.tick(0);
  d = ex.delta();
  CHECK(d.removed.empty());
  CHECK(d.updatedTransform.empty());
}

namespace {
struct GeometryMirror {
  std::map<RenderItemId, RenderItem> items;
  void apply(const RenderDelta &delta, const SceneExtractor &ex,
             const X3DExecutionContext &ctx, const Scene &scene) {
    for (auto id : delta.removed) REQUIRE(items.erase(id) == 1);
    for (auto id : delta.added) REQUIRE(items.emplace(id, ex.item(id)).second);
    for (const auto *updates : {&delta.updatedGeometry, &delta.updatedTransform,
                               &delta.updatedMaterial, &delta.updatedSkinPose}) {
      std::set<RenderItemId> seen;
      for (auto id : *updates) {
        REQUIRE(seen.insert(id).second);
        REQUIRE(items.count(id) == 1);
        items.at(id) = ex.item(id);
      }
    }
    SceneExtractor oracle(ctx, scene);
    auto snapshot = oracle.fullSnapshot();
    REQUIRE(items.size() == snapshot.added.size());
    for (auto id : snapshot.added) {
      const auto &expected = oracle.item(id);
      auto found = std::find_if(items.begin(), items.end(), [&](const auto &entry) {
        return entry.second.path == expected.path;
      });
      REQUIRE(found != items.end());
      const auto &actual = found->second;
      CHECK(actual.geometry.node == expected.geometry.node);
      CHECK(actual.mesh->topology == expected.mesh->topology);
      CHECK(actual.mesh->positions == expected.mesh->positions);
      CHECK(actual.mesh->indices == expected.mesh->indices);
      CHECK(actual.mesh->normals == expected.mesh->normals);
      CHECK(actual.mesh->texcoords == expected.mesh->texcoords);
      CHECK(actual.mesh->colors == expected.mesh->colors);
      for (int j = 0; j < 16; ++j)
        CHECK(actual.worldTransform.m[j] == doctest::Approx(expected.worldTransform.m[j]));
      CHECK(actual.material.phong.diffuse == expected.material.phong.diffuse);
    }
  }
};

struct SharedGeometryFixture {
  std::shared_ptr<X3DNode> coord = createX3DNode("Coordinate");
  std::shared_ptr<X3DNode> color = createX3DNode("Color");
  std::shared_ptr<X3DNode> triangles = createX3DNode("TriangleSet");
  std::shared_ptr<X3DNode> lines = createX3DNode("IndexedLineSet");
  std::shared_ptr<X3DNode> left = createX3DNode("Transform");
  std::shared_ptr<X3DNode> right = createX3DNode("Transform");
  std::shared_ptr<X3DNode> material = createX3DNode("Material");
  Scene scene;
  MFVec3f points{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {2, 0, 0}};
  SharedGeometryFixture(bool initiallyEmpty = false) {
    if (!initiallyEmpty) setF(coord, "point", points);
    setF(color, "color", MFColor{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {1, 1, 1}});
    setF(triangles, "coord", coord);
    setF(triangles, "color", color);
    setF(lines, "coord", coord);
    setF(lines, "color", color);
    setF(lines, "coordIndex", MFInt32{0, 3, -1});
    auto triShape = createX3DNode("Shape");
    auto lineShape = createX3DNode("Shape");
    auto appearance = createX3DNode("Appearance");
    setF(appearance, "material", material);
    setF(triShape, "appearance", appearance);
    setF(triShape, "geometry", triangles);
    setF(lineShape, "geometry", lines);
    setF(left, "translation", SFVec3f{-3, 0, 0});
    setF(right, "translation", SFVec3f{3, 0, 0});
    addChild(left, triShape);
    addChild(right, triShape); // one Shape, two placement paths
    auto unchanged = createX3DNode("Shape");
    setF(unchanged, "geometry", createX3DNode("Box"));
    scene.rootNodes = {left, right, lineShape, unchanged};
  }
};
} // namespace

TEST_CASE("geometry delta: shared sources preserve every owner's topology and coalesce builds") {
  SharedGeometryFixture f;
  X3DExecutionContext ctx; ctx.buildSceneGraph(f.scene);
  SceneExtractor ex(ctx, f.scene);
  GeometryMirror mirror;
  auto snapshot = ex.fullSnapshot();
  mirror.apply(snapshot, ex, ctx, f.scene);
  REQUIRE(snapshot.added.size() == 4);
  const auto tri0 = snapshot.added[0], tri1 = snapshot.added[1];
  auto oldMesh = ex.item(tri0).mesh;
  auto unchangedMesh = ex.item(snapshot.added[3]).mesh;
  CHECK(oldMesh == ex.item(tri1).mesh);
  f.points[1].x = 5;
  ctx.postEvent(f.coord.get(), "point", f.points);
  ctx.postEvent(f.color.get(), "color", MFColor{{0, 1, 1}, {1, 1, 0}, {1, 0, 1}, {0, 0, 0}});
  ctx.tick(1);
  const auto builds = buildLocalMeshCallCount();
  const auto delta = ex.delta();
  CHECK(buildLocalMeshCallCount() - builds == 2);
  CHECK(delta.added.empty());
  CHECK(delta.removed.empty());
  REQUIRE(delta.updatedGeometry.size() == 3);
  CHECK(ex.item(tri0).geometry.contentVersion == 1);
  CHECK(ex.item(tri1).geometry == ex.item(tri0).geometry);
  CHECK(ex.item(tri0).mesh == ex.item(tri1).mesh);
  CHECK(ex.item(tri0).mesh != oldMesh);
  CHECK(ex.item(snapshot.added[3]).mesh == unchangedMesh);
  CHECK(oldMesh->positions[1].x == 1);
  mirror.apply(delta, ex, ctx, f.scene);
  CHECK(ex.delta().updatedGeometry.empty());
}

TEST_CASE("geometry delta: empty transitions remove and restore all shared placements") {
  for (bool initiallyEmpty : {false, true}) {
    CAPTURE(initiallyEmpty);
    SharedGeometryFixture f(initiallyEmpty);
    X3DExecutionContext ctx; ctx.buildSceneGraph(f.scene);
    SceneExtractor ex(ctx, f.scene);
    GeometryMirror mirror;
    const auto snapshot = ex.fullSnapshot();
    mirror.apply(snapshot, ex, ctx, f.scene);
    REQUIRE(snapshot.added.size() == (initiallyEmpty ? 1 : 4));
    auto unchangedMesh = ex.item(snapshot.added.back()).mesh;
    for (bool empty : {true, true, false, false, true, false}) {
      CAPTURE(empty);
      const auto previousSize = mirror.items.size();
      ctx.postEvent(f.coord.get(), "point", empty ? MFVec3f{} : f.points);
      ctx.postEvent(f.left.get(), "translation", SFVec3f{empty ? -7.f : -9.f, 0, 0});
      ctx.postEvent(f.material.get(), "diffuseColor", SFColor{0.2f, 0.4f, 0.8f});
      ctx.tick(1); // paused timestamps still advance independent deltas
      const auto builds = buildLocalMeshCallCount();
      const auto delta = ex.delta();
      CHECK(buildLocalMeshCallCount() - builds == 2);
      CHECK(delta.removed.size() == (empty && previousSize == 4 ? 3 : 0));
      if (!empty && previousSize == 1) {
        REQUIRE(delta.added.size() == 3);
        if (initiallyEmpty) {
          // Later geometry group first, then the shared Shape in walk order.
          CHECK(ex.item(delta.added[0]).geometry.node == f.lines.get());
          CHECK(ex.item(delta.added[1]).path.front() == f.left.get());
          CHECK(ex.item(delta.added[2]).path.front() == f.right.get());
        }
      } else {
        CHECK(delta.added.empty());
      }
      CHECK(delta.updatedGeometry.size() == (!empty && previousSize == 4 ? 3 : 0));
      mirror.apply(delta, ex, ctx, f.scene);
      CHECK(mirror.items.size() == (empty ? 1 : 4));
      CHECK(ex.item(snapshot.added.back()).mesh == unchangedMesh);
      if (!empty) {
        std::vector<const RenderItem *> triangles;
        for (const auto &[id, item] : mirror.items) {
          (void)id;
          if (item.geometry.node == f.triangles.get()) triangles.push_back(&item);
        }
        REQUIRE(triangles.size() == 2);
        CHECK(triangles[0]->mesh == triangles[1]->mesh);
        CHECK(triangles[0]->geometry == triangles[1]->geometry);
      }
      CHECK(ex.delta().added.empty());
      CHECK(ex.delta().removed.empty());
    }
  }
}

TEST_CASE("geometry delta: geometry-owned index emptiness is incremental") {
  SharedGeometryFixture f;
  X3DExecutionContext ctx; ctx.buildSceneGraph(f.scene);
  SceneExtractor ex(ctx, f.scene);
  GeometryMirror mirror;
  const auto snapshot = ex.fullSnapshot();
  mirror.apply(snapshot, ex, ctx, f.scene);
  const auto lineId = snapshot.added[2];
  const auto triangleMesh = ex.item(snapshot.added[0]).mesh;
  for (bool empty : {true, false, true, false}) {
    ctx.postEvent(f.lines.get(), "coordIndex", empty ? MFInt32{} : MFInt32{0, 3, -1});
    ctx.tick(1);
    const auto builds = buildLocalMeshCallCount();
    const auto delta = ex.delta();
    CHECK(buildLocalMeshCallCount() - builds == 1);
    CHECK(delta.updatedGeometry.empty());
    if (empty) CHECK(delta.removed == std::vector<RenderItemId>{lineId});
    else CHECK(delta.added == std::vector<RenderItemId>{lineId});
    CHECK(ex.item(snapshot.added[0]).mesh == triangleMesh);
    mirror.apply(delta, ex, ctx, f.scene);
  }
}

TEST_CASE("delta oracle: shared humanoid scalar edit preserves every placement") {
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", createX3DNode("Box"));
  auto humanoid = createX3DNode("HAnimHumanoid");
  setF(humanoid, "skin", MFNode{shape});
  auto left = createX3DNode("Transform"), right = createX3DNode("Transform");
  setF(left, "translation", SFVec3f{-10,0,0});
  setF(right, "translation", SFVec3f{10,0,0});
  addChild(left, humanoid); addChild(right, humanoid);
  Scene scene; scene.rootNodes = {left, right};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  GeometryMirror mirror;
  mirror.apply(ex.fullSnapshot(), ex, ctx, scene);
  REQUIRE(mirror.items.size() == 2);
  ctx.postEvent(humanoid.get(), "name", SFString{"renamed"});
  ctx.tick(1);
  mirror.apply(ex.delta(), ex, ctx, scene);
  CHECK(mirror.items.size() == 2);
}

TEST_CASE("delta oracle: LayerSet order edits reach delta membership") {
  auto first = createX3DNode("Layer"), second = createX3DNode("Layer");
  auto firstShape = createX3DNode("Shape"), secondShape = createX3DNode("Shape");
  setF(firstShape, "geometry", createX3DNode("Box"));
  setF(secondShape, "geometry", createX3DNode("Sphere"));
  addChild(first, firstShape); addChild(second, secondShape);
  auto layers = createX3DNode("LayerSet");
  setF(layers, "layers", MFNode{first, second});
  setF(layers, "order", MFInt32{1}); // §35.4.2: ordinal 1 is the first layer.
  Scene scene; scene.rootNodes = {layers};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  GeometryMirror mirror;
  auto initial = ex.fullSnapshot();
  mirror.apply(initial, ex, ctx, scene);
  REQUIRE(initial.added.size() == 1);
  ctx.postEvent(layers.get(), "order", MFInt32{2}); ctx.tick(1);
  auto d = ex.delta();
  mirror.apply(d, ex, ctx, scene);
  CHECK(d.removed.size() == 1);
  CHECK(d.added.size() == 1);
  if (!d.added.empty()) CHECK(ex.item(d.added.front()).path[1] == second.get());
  auto full = ex.fullSnapshot();
  REQUIRE(full.added.size() == 1);
  CHECK(ex.item(full.added.front()).path[1] == second.get());
}

TEST_CASE("delta oracle: GeoOrigin movement invalidates geographic mesh and placement") {
  auto origin = createX3DNode("GeoOrigin");
  setF(origin, "geoSystem", MFString{"GC"});
  setF(origin, "geoCoords", SFVec3d{6378137,0,0});
  auto coord = createX3DNode("GeoCoordinate");
  setF(coord, "geoSystem", MFString{"GC"}); setF(coord, "geoOrigin", origin);
  setF(coord, "point", MFVec3d{{6378137,0,0},{6378137,1,0},{6378137,0,1}});
  auto geom = createX3DNode("TriangleSet"), shape = createX3DNode("Shape");
  setF(geom, "coord", coord); setF(shape, "geometry", geom);
  auto location = createX3DNode("GeoLocation");
  setF(location, "geoSystem", MFString{"GC"});
  setF(location, "geoCoords", SFVec3d{6378137,0,0});
  setF(location, "geoOrigin", origin);
  auto boxShape = createX3DNode("Shape");
  setF(boxShape, "geometry", createX3DNode("Box")); addChild(location, boxShape);
  Scene scene; scene.rootNodes = {location, shape};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene); GeometryMirror mirror;
  auto initial = ex.fullSnapshot();
  mirror.apply(initial, ex, ctx, scene);
  REQUIRE(initial.added.size() == 2);
  ctx.postEvent(origin.get(), "geoCoords", SFVec3d{6378138,0,0}); ctx.tick(1);
  auto d = ex.delta();
  mirror.apply(d, ex, ctx, scene);
  CHECK((!d.updatedTransform.empty() || !d.added.empty()));
  CHECK((!d.updatedGeometry.empty() || !d.added.empty()));
  CHECK(ex.item(0).worldTransform.m[12] == doctest::Approx(-1));
  CHECK(ex.item(1).mesh->positions.front().x == doctest::Approx(-1));
  ex.fullSnapshot();
  CHECK(ex.item(0).worldTransform.m[12] == doctest::Approx(-1));
  CHECK(ex.item(1).mesh->positions.front().x == doctest::Approx(-1));
}

TEST_CASE("delta oracle: swept trajectory coordinate edits rebuild the surface") {
  auto cross = createX3DNode("NurbsCurve2D");
  setF(cross, "controlPoint", MFVec2d{{1,0},{1,1}});
  setF(cross, "order", SFInt32{2}); setF(cross, "tessellation", SFInt32{1});
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", MFVec3f{{0,0,0},{0,0,1}});
  auto trajectory = createX3DNode("NurbsCurve");
  setF(trajectory, "controlPoint", coord);
  setF(trajectory, "order", SFInt32{2}); setF(trajectory, "tessellation", SFInt32{1});
  auto surface = createX3DNode("NurbsSweptSurface"), shape = createX3DNode("Shape");
  setF(surface, "crossSectionCurve", cross); setF(surface, "trajectoryCurve", trajectory);
  setF(shape, "geometry", surface);
  Scene scene; scene.rootNodes = {shape};
  X3DExecutionContext ctx;
  SceneExtractor ex(ctx, scene); GeometryMirror mirror;
  auto initial = ex.fullSnapshot();
  mirror.apply(initial, ex, ctx, scene);
  REQUIRE(initial.added.size() == 1);
  REQUIRE(ctx.writeField(coord.get(), "point", MFVec3f{{0,0,5},{0,0,6}}) ==
          FieldWriteResult::Ok);
  ctx.tick(1);
  auto d = ex.delta();
  mirror.apply(d, ex, ctx, scene);
  CHECK((!d.updatedGeometry.empty() || !d.added.empty()));
  CHECK(ex.item(0).mesh->positions.front().z == doctest::Approx(5));
  ex.fullSnapshot();
  CHECK(ex.item(0).mesh->positions.front().z == doctest::Approx(5));
}

TEST_CASE("delta oracle: shared GeoOrigin invalidates GeoTransform and GeoElevationGrid") {
  auto origin = createX3DNode("GeoOrigin");
  setF(origin, "geoSystem", MFString{"GC"});
  setF(origin, "geoCoords", SFVec3d{6378137,0,0});
  auto transform = createX3DNode("GeoTransform");
  setF(transform, "geoSystem", MFString{"GC"});
  setF(transform, "geoCenter", SFVec3d{6378137,0,0});
  setF(transform, "geoOrigin", origin);
  setF(transform, "scale", SFVec3f{2,2,2});
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", createX3DNode("Box"));
  addChild(transform, shape);
  auto grid = createX3DNode("GeoElevationGrid");
  setF(grid, "geoSystem", MFString{"GC"});
  setF(grid, "geoOrigin", origin);
  setF(grid, "geoGridOrigin", SFVec3d{6378137,0,0});
  setF(grid, "xDimension", SFInt32{2});
  setF(grid, "zDimension", SFInt32{2});
  setF(grid, "height", MFDouble{0,0,0,0});
  auto gridShape = createX3DNode("Shape");
  setF(gridShape, "geometry", grid);
  Scene scene; scene.rootNodes = {transform, gridShape};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  GeometryMirror mirror;
  mirror.apply(ex.fullSnapshot(), ex, ctx, scene);
  REQUIRE(mirror.items.size() == 2);
  ctx.postEvent(origin.get(), "geoCoords", SFVec3d{6378138,0,0}); ctx.tick(1);
  mirror.apply(ex.delta(), ex, ctx, scene);
}

namespace {
std::unique_ptr<RuntimeSession> sessionOf(const std::string &body) {
  return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>",
      x3d::codec::Encoding::XML));
}
X3DNode *defOf(RuntimeSession &s, const char *name) { return s.scene().resolve(name).get(); }
template <class T> void write(RuntimeSession &s, const char *def, const char *field, const T &value) {
  REQUIRE(s.context().writeField(defOf(s, def), field, std::any(value)) == FieldWriteResult::Ok);
}
void writeChildren(RuntimeSession &s, const char *def, const std::string &body) {
  auto doc = x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>",
      x3d::codec::Encoding::XML);
  write(s, def, "children", MFNode(doc.scene.rootNodes.begin(), doc.scene.rootNodes.end()));
}
bool unique(std::vector<RenderItemId> ids) {
  std::sort(ids.begin(), ids.end());
  return std::adjacent_find(ids.begin(), ids.end()) == ids.end();
}
const char *kViewState = "<Viewpoint DEF='VP' position='0 0 10'/>"
                         "<Fog DEF='F' color='1 1 1' visibilityRange='100'/>"
                         "<Background DEF='BG' skyColor='0 0 1'/>";
} // namespace

TEST_CASE("delta flags: a selection change does not hide camera, fog and background changes") {
  auto s = sessionOf(std::string(kViewState) +
      "<Switch DEF='Sw' whichChoice='0'><Shape><Box/></Shape><Shape><Sphere/></Shape></Switch>");
  s->fullSnapshot();
  s->tick(0.1); s->delta();
  write(*s, "VP", "position", SFVec3f{0, 0, 12});
  write(*s, "F", "color", SFColor{0, 1, 0});
  write(*s, "BG", "skyColor", MFColor{SFColor{0, 1, 0}});
  write(*s, "Sw", "whichChoice", SFInt32{1});
  s->tick(0.2);
  RenderDelta d = s->delta();
  CHECK(d.added.size() == 1);
  CHECK(d.removed.size() == 1);
  CHECK(d.cameraChanged);
  CHECK(d.fogChanged);
  CHECK(d.backgroundChanged);
  s->tick(0.3);
  d = s->delta();
  CHECK_FALSE(d.cameraChanged);
  CHECK_FALSE(d.fogChanged);
  CHECK_FALSE(d.backgroundChanged);
}

TEST_CASE("delta flags: a structural replacement reports camera, fog and background exactly") {
  auto s = sessionOf(std::string(kViewState) + "<Shape><Box/></Shape><Group DEF='G'/>");
  s->fullSnapshot();
  s->tick(0.1); s->delta();
  writeChildren(*s, "G", "<Shape><Sphere/></Shape>");
  s->tick(0.2);
  RenderDelta d = s->delta();
  CHECK(d.added.size() == 2); // replacement: every live placement re-added
  CHECK_FALSE(d.cameraChanged);
  CHECK_FALSE(d.fogChanged);
  CHECK_FALSE(d.backgroundChanged);
  CHECK_FALSE(d.lightsChanged);
  writeChildren(*s, "G", "");
  write(*s, "VP", "position", SFVec3f{0, 0, 12});
  write(*s, "F", "color", SFColor{0, 1, 0});
  write(*s, "BG", "skyColor", MFColor{SFColor{0, 1, 0}});
  s->tick(0.3);
  d = s->delta();
  CHECK(d.added.size() == 1);
  CHECK(d.cameraChanged);
  CHECK(d.fogChanged);
  CHECK(d.backgroundChanged);
}

TEST_CASE("delta identity: a node listed twice under one parent is one placement") {
  for (const char *body : {
           "<Group DEF='P'><Transform DEF='H'><Shape DEF='S'><Box/></Shape></Transform><Transform USE='H'/></Group>",
           "<Transform DEF='H'><Shape DEF='S'><Box/></Shape></Transform><Transform USE='H'/>",
           "<Shape DEF='S'><Box/></Shape><Shape USE='S'/>"}) {
    CAPTURE(body);
    auto s = sessionOf(std::string(body) + "<Group DEF='Other'/>");
    RenderDelta d = s->fullSnapshot();
    CHECK(d.added.size() == 1);
    CHECK(s->extractor().itemCount() == 1);
    // An edit elsewhere leaves its one placement alone.
    writeChildren(*s, "Other", "<Shape><Sphere/></Shape>");
    s->tick(0.1);
    d = s->delta();
    CHECK(unique(d.added));
    CHECK(unique(d.removed));
    CHECK(d.added.size() == 1);
    CHECK(d.removed.empty());
    // A replacement removes and re-adds it once.
    write(*s, "S", "appearance", SFNode(createX3DNode("Appearance")));
    s->tick(0.2);
    d = s->delta();
    CHECK(unique(d.added));
    CHECK(unique(d.removed));
    CHECK(d.added.size() == 2);
    CHECK(d.removed.size() == 2);
  }
}

TEST_CASE("delta identity: nested repeated USE does not multiply the walk") {
  // Each level lists the previous one ten times: 10^6 identical paths at depth 6.
  std::string body = "<Group DEF='G0'><Shape><Box/></Shape></Group>";
  for (int k = 1; k <= 6; ++k) {
    body += "<Group DEF='G" + std::to_string(k) + "'>";
    for (int j = 0; j < 10; ++j) body += "<Group USE='G" + std::to_string(k - 1) + "'/>";
    body += "</Group>";
  }
  auto s = sessionOf(body);
  RenderDelta d = s->fullSnapshot();
  CHECK_FALSE(d.truncated);
  CHECK(d.added.size() == 7); // one placement per distinct path
  CHECK(s->extractor().itemCount() == 7);
}

TEST_CASE("delta identity: GeomId versions never repeat across full baselines") {
  auto s = sessionOf("<Shape DEF='S'><Box DEF='B' size='1 1 1'/></Shape>");
  std::map<std::uint32_t, std::size_t> meshOf; // contentVersion -> MeshData seen
  auto check = [&](RenderItemId id) {
    const RenderItem &it = s->extractor().item(id);
    float maxX = -1;
    for (const auto &p : it.mesh->positions) maxX = std::max(maxX, p.x);
    auto [seen, inserted] = meshOf.emplace(it.geometry.contentVersion,
                                           static_cast<std::size_t>(maxX * 2));
    CHECK(seen->second == static_cast<std::size_t>(maxX * 2)); // one version, one content
  };
  s->fullSnapshot();
  check(0);
  write(*s, "B", "size", SFVec3f{4, 4, 4});
  s->tick(0.1); s->delta(); check(0);
  write(*s, "S", "appearance", SFNode(createX3DNode("Appearance")));
  s->tick(0.2); s->delta(); check(0);
  write(*s, "B", "size", SFVec3f{1, 1, 1});
  s->tick(0.3); s->delta(); check(0);
  write(*s, "B", "size", SFVec3f{9, 9, 9});
  s->tick(0.4); s->delta(); check(0);
  s->fullSnapshot(); check(0);
  CHECK(meshOf.size() == 6);
}

TEST_CASE("delta contract: ticks without a delta are not lost") {
  auto s = sessionOf("<Transform DEF='T'><Shape><Box/></Shape></Transform>");
  s->fullSnapshot();
  write(*s, "T", "translation", SFVec3f{5, 0, 0});
  s->tick(0.1);
  s->tick(0.2);
  RenderDelta d = s->delta();
  // The missed tick's edit reaches the host and the extractor's own record.
  REQUIRE(d.added.size() == 1);
  CHECK(d.removed.size() == 1);
  CHECK(s->extractor().item(d.added.front()).worldTransform.m[12] == 5.0f);
  CHECK(s->extractor().sceneWorldBounds().max.x == doctest::Approx(6.0f));
  // Ticks that changed nothing lose nothing: skipping them stays incremental.
  s->tick(0.3);
  s->tick(0.4);
  d = s->delta();
  CHECK(d.added.empty());
  CHECK(d.removed.empty());
  s->tick(0.5);
  write(*s, "T", "translation", SFVec3f{7, 0, 0});
  s->tick(0.6);
  d = s->delta();
  CHECK(d.removed.empty());
  CHECK(d.updatedTransform.size() == 1);
}

TEST_CASE("snapshot: a TransformSensor's targetObject is not drawn again") {
  auto s = sessionOf("<Transform DEF='M'><Shape><Box/></Shape></Transform>"
                     "<TransformSensor size='2 2 2'><Transform USE='M' containerField='targetObject'/>"
                     "</TransformSensor>");
  RenderDelta d = s->fullSnapshot();
  REQUIRE(d.added.size() == 1);
  CHECK(s->extractor().item(d.added.front()).path.front() == defOf(*s, "M"));
}

TEST_CASE("delta contract: contact reports keep the baseline but their ROUTEs can change it") {
  auto s = sessionOf("<Transform DEF='T'><Shape DEF='S'><Box/></Shape></Transform>"
                     "<CollisionSensor DEF='Probe'/>"
                     "<ROUTE fromNode='Probe' fromField='isActive' toNode='S' toField='set_visible'/>");
  auto &ctx = s->context();
  auto *probe = defOf(*s, "Probe");
  REQUIRE(probe);
  const auto snap = s->fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  int reports = 0;
  ctx.observe(probe, "contacts", [&](const X3DExecutionContext::FieldEvent &event) {
    CHECK(std::any_cast<const MFNode &>(event.value).size() == 1);
    ++reports;
  });
  const auto report = [&] {
    REQUIRE(ctx.postPhysicalEvent(probe, "contacts", MFNode{createX3DNode("Contact")}) == FieldWriteResult::Ok);
    REQUIRE(ctx.postPhysicalEvent(probe, "intersections", MFNode{createX3DNode("CollidableShape")}) ==
            FieldWriteResult::Ok);
  };
  for (int tick = 1; tick <= 3; ++tick) {
    report();
    if (tick == 2) write(*s, "T", "translation", SFVec3f{1, 0, 0});
    s->tick(tick);
    const auto delta = s->delta();
    CHECK(reports == tick);
    CHECK_FALSE(delta.replacement);
    CHECK(delta.removed.empty());
    CHECK(delta.added.empty());
    if (tick == 2) CHECK(delta.updatedTransform == snap.added);
    else CHECK(delta.updatedTransform.empty());
  }
  report();
  REQUIRE(ctx.postPhysicalEvent(probe, "isActive", false) == FieldWriteResult::Ok);
  s->tick(4);
  const auto hidden = s->delta();
  CHECK(reports == 4);
  CHECK(hidden.replacement == ReplacementReason::NodeEdit);
  CHECK(hidden.removed == snap.added);
  CHECK(hidden.added.empty());
}

TEST_CASE("delta contract: a replacement names its reason") {
  auto s = sessionOf("<Transform DEF='T'><Shape DEF='S'><Box/></Shape></Transform><Group DEF='G'/>");
  CHECK_FALSE(s->delta().replacement); // the first delta is a baseline
  int now = 0;
  const auto after = [&](auto &&edit) {
    edit();
    s->tick(++now);
    return s->delta().replacement;
  };
  CHECK_FALSE(after([&] { write(*s, "T", "translation", SFVec3f{1, 0, 0}); }));
  CHECK(after([&] { write(*s, "T", "scale", SFVec3f{0, 1, 1}); }) == ReplacementReason::ZeroScale);
  CHECK(after([&] { write(*s, "T", "scale", SFVec3f{1, 1, 1}); }) == ReplacementReason::ZeroScale);
  CHECK_FALSE(after([&] { writeChildren(*s, "G", "<Shape><Sphere/></Shape>"); }));
  CHECK_FALSE(after([&] { writeChildren(*s, "G", ""); }));
  CHECK(after([&] { write(*s, "S", "appearance", SFNode(createX3DNode("Appearance"))); }) ==
        ReplacementReason::NodeEdit);
  CHECK(after([&] {
    write(*s, "T", "translation", SFVec3f{2, 0, 0});
    s->tick(++now); // never read
  }) == ReplacementReason::MissedTick);
  CHECK_FALSE(after([] {}));
  for (std::size_t i = 0; i < kReplacementReasonCount; ++i)
    CHECK(std::string(replacementReasonName(static_cast<ReplacementReason>(i))) != "unknown");
}
