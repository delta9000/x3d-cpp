// Differential test for the scoped selection refresh (ADR-0069): random
// viewer walks across nested LODs and Switches, mixed with transform,
// shared-material and shared-coordinate edits, must publish exactly the state
// a fresh full snapshot sees, with the scoped walk and with the full re-walk.
#include "SceneExtractor.hpp"
#include "ViewDependentSystem.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <map>
#include <random>
#include <unordered_set>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {
using Node = std::shared_ptr<X3DNode>;

void set(const Node &node, const char *name, std::any value) {
  for (const auto &field : node->fields())
    if (field.x3dName == name) { field.set(*node, std::move(value)); return; }
  FAIL("fixture field missing");
}

Node group(const char *type, MFNode children) {
  auto node = createX3DNode(type);
  set(node, "children", std::move(children));
  return node;
}

struct Fixture {
  Scene scene;
  std::vector<Node> lods, switches, transforms;
  Node material, coord;
  Node sharedBox;
  Node appearance;

  Node shape(const Node &geometry) {
    auto node = createX3DNode("Shape");
    set(node, "geometry", geometry);
    set(node, "appearance", appearance);
    return node;
  }
  Node faceSet() {
    auto ifs = createX3DNode("IndexedFaceSet");
    set(ifs, "coord", coord);
    set(ifs, "coordIndex", MFInt32{0, 1, 2, -1});
    return ifs;
  }
  Node lod(float near, float far, MFNode levels) {
    auto node = group("LOD", std::move(levels));
    set(node, "range", MFFloat{near, far});
    lods.push_back(node);
    return node;
  }
  Node switchOf(MFNode choices) {
    auto node = group("Switch", std::move(choices));
    set(node, "whichChoice", SFInt32{0});
    switches.push_back(node);
    return node;
  }
  Node transform(SFVec3f at, MFNode children) {
    auto node = group("Transform", std::move(children));
    set(node, "translation", at);
    transforms.push_back(node);
    return node;
  }

  Fixture() {
    material = createX3DNode("Material");
    appearance = createX3DNode("Appearance");
    set(appearance, "material", material);
    coord = createX3DNode("Coordinate");
    set(coord, "point", MFVec3f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}});
    sharedBox = createX3DNode("Box");
    for (int i = 0; i < 6; ++i) {
      const float x = float(i % 3) * 8.0f - 8.0f, z = float(i / 3) * 8.0f - 4.0f;
      auto nested = lod(2, 4, MFNode{transform({0, 1, 0}, MFNode{shape(createX3DNode("Sphere"))}),
                                     shape(sharedBox), group("Group", {})});
      auto near = group("Group", MFNode{
          shape(faceSet()),
          switchOf(MFNode{shape(createX3DNode("Cone")), transform({1, 0, 0}, MFNode{shape(sharedBox)})}),
          nested,
          group("Billboard", MFNode{shape(createX3DNode("Cylinder"))})});
      auto mid = transform({0, 0, 1}, MFNode{shape(sharedBox), shape(faceSet())});
      auto top = lod(3, 7, MFNode{near, mid, group("Group", {})});
      // The same LOD reached on two paths (DEF/USE).
      scene.rootNodes.push_back(transform({x, 0, z}, MFNode{top}));
      if (i == 0) scene.rootNodes.push_back(transform({x, 0, z + 20}, MFNode{top}));
    }
    scene.rootNodes.push_back(shape(sharedBox));
    auto viewpoint = createX3DNode("Viewpoint");
    set(viewpoint, "position", SFVec3f{0, 0, 0});
    scene.rootNodes.push_back(viewpoint);
  }
};

void apply(std::map<RenderItemId, RenderItem> &live, const RenderDelta &delta,
           const SceneExtractor &ex) {
  const std::unordered_set<RenderItemId> removed(delta.removed.begin(), delta.removed.end());
  const std::unordered_set<RenderItemId> added(delta.added.begin(), delta.added.end());
  REQUIRE(removed.size() == delta.removed.size());
  REQUIRE(added.size() == delta.added.size());
  for (auto id : delta.removed) {
    REQUIRE(live.count(id) == 1);
    live.erase(id);
  }
  for (auto id : delta.added) {
    REQUIRE(live.count(id) == 0);
    live.emplace(id, ex.item(id));
  }
  for (const auto *ids : {&delta.updatedTransform, &delta.updatedGeometry, &delta.updatedMaterial})
    for (auto id : *ids) {
      REQUIRE(live.count(id) == 1);
      live.insert_or_assign(id, ex.item(id));
    }
}

void compare(const std::map<RenderItemId, RenderItem> &live, const X3DExecutionContext &ctx,
             const Scene &scene, const MeshBuildOptions &options) {
  SceneExtractor oracle(ctx, scene, options);
  const auto snap = oracle.fullSnapshot();
  REQUIRE(live.size() == snap.added.size());
  std::map<PathKey, const RenderItem *> byPath;
  for (const auto &[id, item] : live) byPath.emplace(item.path, &item);
  REQUIRE(byPath.size() == live.size());
  for (auto id : snap.added) {
    const auto &expected = oracle.item(id);
    auto actual = byPath.find(expected.path);
    REQUIRE(actual != byPath.end());
    CHECK(actual->second->worldTransform.m == expected.worldTransform.m);
    CHECK(actual->second->geometry.node == expected.geometry.node);
    CHECK(actual->second->mesh->positions == expected.mesh->positions);
    CHECK(actual->second->material == expected.material);
  }
}

void run(bool scoped, unsigned seed) {
  Fixture f;
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(f.scene);
  auto view = std::make_shared<ViewDependentSystem>();
  for (const auto &lod : f.lods) view->attach(lod.get(), ctx);
  ctx.addSystem(view);
  MeshBuildOptions options;
  // Each tick builds a fresh snapshot for comparison. Coarse meshes still
  // exercise the same selection paths and geometry updates.
  options.sphereRings = 4;
  options.sphereSegments = 8;
  options.radialSlices = 8;
  options.scopedSelectionRefresh = scoped;
  SceneExtractor ex(ctx, f.scene, options);
  std::map<RenderItemId, RenderItem> live;
  apply(live, ex.fullSnapshot(), ex);
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> pos(-14.0f, 14.0f);
  std::uniform_int_distribution<int> pick(0, 99);
  double now = 0;
  std::size_t selectionTicks = 0;
  for (int step = 0; step < 120; ++step) {
    ctx.setHeadPose({pos(rng), 0, pos(rng) * 0.6f}, {0, 1, 0, pos(rng) * 0.2f});
    if (pick(rng) < 30) {
      const auto &sw = f.switches[std::size_t(pick(rng)) % f.switches.size()];
      ctx.postEvent(sw.get(), "whichChoice", SFInt32{pick(rng) % 3 - 1});
    }
    if (pick(rng) < 30) {
      const auto &t = f.transforms[std::size_t(pick(rng)) % f.transforms.size()];
      ctx.postEvent(t.get(), "translation", SFVec3f{pos(rng) * 0.1f, 1, pos(rng) * 0.1f});
    }
    if (pick(rng) < 20)
      ctx.postEvent(f.material.get(), "diffuseColor", SFColor{pick(rng) / 100.0f, 0.5f, 0.2f});
    if (pick(rng) < 20)
      ctx.postEvent(f.coord.get(), "point",
                    MFVec3f{{0, 0, 0}, {1, pos(rng) * 0.1f, 0}, {0, 1, 0}});
    if (pick(rng) < 10)
      ctx.postEvent(f.sharedBox.get(), "size", SFVec3f{1, pick(rng) / 50.0f + 0.5f, 1});
    ctx.tick(now += 0.02);
    const auto delta = ex.delta();
    if (!delta.added.empty() || !delta.removed.empty()) ++selectionTicks;
    apply(live, delta, ex);
    compare(live, ctx, f.scene, options);
  }
  CHECK(selectionTicks > 20); // the walk crossed many LOD ranges
}
} // namespace

TEST_CASE("scoped selection refresh matches a full snapshot on random walks and edits") {
  for (unsigned seed : {1u, 7u, 42u}) {
    CAPTURE(seed);
    run(true, seed);
  }
}

TEST_CASE("full selection refresh matches a full snapshot on the same walks") {
  for (unsigned seed : {1u, 7u, 42u}) {
    CAPTURE(seed);
    run(false, seed);
  }
}
