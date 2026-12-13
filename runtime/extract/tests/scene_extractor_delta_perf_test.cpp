// scene_extractor_delta_perf_test.cpp — PERF-DELTA regression.
//
// delta()'s per-tick world re-accumulation must MEMOIZE shared ancestor
// transforms. A wide scene where M render items share one deep Transform prefix
// must recompose each distinct ancestor's local matrix once per delta(), not
// once per dependent item — the O(items * depth) trap that made the kelp PoC
// run at ~25fps (delta() alone was ~19ms/frame, all in repeated localMatrix()
// recomposition over shared ancestors).
//
// TransformSystem::localMatrixCallCount() counts recompositions. The second
// case checks that each DEF/USE path keeps its own world matrix. Reading
// ctx.worldTransform() would give every instance the first path's matrix.
#include "SceneExtractor.hpp"

#include "TransformSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::addChild;

namespace {
std::shared_ptr<X3DNode> makeTriShape() {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point",
       std::any(std::vector<SFVec3f>{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
  auto tri = createX3DNode("TriangleSet");
  setF(tri, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(tri)));
  return shape;
}

} // namespace

TEST_CASE("delta memoizes shared ancestor transforms (no per-item recompute)") {
  const int D = 6;   // depth of the shared Transform chain (T0..T5)
  const int M = 16;  // render items all sharing the full T0..T5 prefix

  std::vector<std::shared_ptr<X3DNode>> chain;
  chain.reserve(D);
  for (int i = 0; i < D; ++i) chain.push_back(createX3DNode("Transform"));
  for (int i = 0; i + 1 < D; ++i) addChild(chain[i], chain[i + 1]);
  for (int i = 0; i < M; ++i) addChild(chain[D - 1], makeTriShape());

  Scene scene;
  scene.addRootNode(chain[0]);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);

  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == static_cast<size_t>(M));

  // Dirty the ROOT transform -> every one of the M items is updatedTransform.
  ctx.postEvent(chain[0].get(), "translation", std::any(SFVec3f{10, 0, 0}));
  ctx.tick(1.0);

  const std::uint64_t before = TransformSystem::localMatrixCallCount();
  auto d = ex.delta();
  const std::uint64_t calls = TransformSystem::localMatrixCallCount() - before;

  CHECK(d.updatedTransform.size() == static_cast<size_t>(M));

  // The contract: each of the D distinct ancestor transforms is recomposed at
  // most a handful of times across the whole delta() — not once per dependent
  // item. O(items * depth) would be >= M * D = 96 here (in fact higher, since
  // propagate() flags every node in the subtree DirtyWorldTransform, so each
  // item is re-accumulated once per dirty ancestor). Memoized: ~D.
  CHECK(calls <= static_cast<std::uint64_t>(2 * D));

  // Correctness: every item's world origin reflects the +10 X root translation
  // (the inner transforms are identity), proving the memoized path still yields
  // the exact per-path world matrix.
  for (auto id : d.updatedTransform) {
    SFVec3f o = ex.item(id).worldTransform.transformPoint(SFVec3f{0, 0, 0});
    CHECK(std::fabs(o.x - 10.0f) < 1e-4f);
    CHECK(std::fabs(o.y) < 1e-4f);
    CHECK(std::fabs(o.z) < 1e-4f);
  }
}

TEST_CASE("delta keeps per-path world transforms under DEF/USE instancing") {
  // One shared Shape instanced under two sibling transforms at different X. The
  // per-path re-accumulation must give each instance its own world position; a
  // node-keyed first-path table (world_) could only hold one and would collapse
  // both onto the same point.
  auto shared = makeTriShape();
  auto left = createX3DNode("Transform");
  setF(left, "translation", std::any(SFVec3f{-5, 0, 0}));
  auto right = createX3DNode("Transform");
  setF(right, "translation", std::any(SFVec3f{5, 0, 0}));
  addChild(left, shared);
  addChild(right, shared); // USE: same node, second path
  auto root = createX3DNode("Transform");
  addChild(root, left);
  addChild(root, right);

  Scene scene;
  scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);

  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 2);

  // Dirty the common root so both instances re-accumulate through delta().
  ctx.postEvent(root.get(), "translation", std::any(SFVec3f{0, 1, 0}));
  ctx.tick(1.0);
  auto d = ex.delta();
  REQUIRE(d.updatedTransform.size() == 2);

  std::vector<float> xs;
  for (auto id : d.updatedTransform) {
    SFVec3f o = ex.item(id).worldTransform.transformPoint(SFVec3f{0, 0, 0});
    CHECK(std::fabs(o.y - 1.0f) < 1e-4f); // shared root lift applies to both
    xs.push_back(o.x);
  }
  // The two instances stay at distinct, correct X (-5 and +5), not collapsed.
  std::sort(xs.begin(), xs.end());
  CHECK(std::fabs(xs[0] - (-5.0f)) < 1e-4f);
  CHECK(std::fabs(xs[1] - (5.0f)) < 1e-4f);
}

TEST_CASE("overlapping transform edits publish each affected placement once per tick") {
  auto left = createX3DNode("Transform"), right = createX3DNode("Transform");
  auto shared = createX3DNode("Transform");
  setF(left, "translation", SFVec3f{-2, 0, 0});
  setF(right, "translation", SFVec3f{3, 1, 0});
  setF(shared, "center", SFVec3f{1, 2, 0});
  setF(shared, "scale", SFVec3f{2, 1, 3});
  addChild(shared, makeTriShape());
  addChild(shared, makeTriShape());
  addChild(left, shared);
  addChild(right, shared);
  Scene scene;
  scene.rootNodes = {left, right, makeTriShape()};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  const auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 5);

  auto checkWorlds = [&] {
    for (const auto id : snap.added) {
      const auto &item = ex.item(id);
      Mat4 world = Mat4::identity();
      for (const auto *node : item.path)
        if (TransformSystem::isTransform(node))
          world = world * TransformSystem::localMatrix(node, ctx.geoProjection());
      CHECK(item.worldTransform == world);
    }
  };
  // The shared edit reaches four placements through two distinct frames.
  // The edit to the right parent reaches two of those same placements.
  ctx.postEvent(shared.get(), "scaleOrientation", SFRotation{0, 1, 0, 0.7f});
  ctx.postEvent(right.get(), "rotation", SFRotation{1, 0, 0, 0.4f});
  ctx.tick(1);
  auto both = ex.delta();
  REQUIRE(both.updatedTransform.size() == 4);
  CHECK(both.updatedTransform == ex.transformDepsOf(shared.get()));
  checkWorlds();

  // The non-canonical parent's edit reaches only its own two placements.
  ctx.postEvent(right.get(), "translation", SFVec3f{4, 3, 1});
  ctx.tick(2);
  const auto delta = ex.delta();
  REQUIRE(delta.updatedTransform.size() == 2);
  CHECK(delta.updatedTransform == ex.transformDepsOf(right.get()));
  checkWorlds();
}

// Metadata contributes no MaterialDesc value. Reading it during a scalar
// material edit would only rebuild unchanged dependency edges.
#include "x3d/nodes/MetadataString.hpp"
namespace {
class CountingMetadata final : public MetadataString {
public:
  mutable std::size_t reads = 0;
  const FieldTable &fields() const override {
    ++reads;
    return MetadataString::fields();
  }
};
}

TEST_CASE("material delta preserves dependency graph on scalar edits") {
  auto metadata = std::make_shared<CountingMetadata>();
  auto material = createX3DNode("Material");
  auto appearance = createX3DNode("Appearance");
  setF(appearance, "material", std::shared_ptr<X3DNode>{material});
  setF(appearance, "metadata", std::shared_ptr<X3DNode>{metadata});
  auto root = createX3DNode("Group");
  for (int i = 0; i != 8; ++i) {
    auto shape = makeTriShape();
    setF(shape, "appearance", std::shared_ptr<X3DNode>{appearance});
    addChild(root, shape);
  }
  Scene scene; scene.rootNodes = {root};
  X3DExecutionContext context; context.buildSceneGraph(scene);
  extract::SceneExtractor extractor(context, scene);
  auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 8);
  auto originalDeps = extractor.materialDepsOf(material.get());
  context.postEvent(material.get(), "diffuseColor", SFColor{1, 0, 0});
  context.tick(1);
  metadata->reads = 0;
  auto delta = extractor.delta();
  CHECK(delta.updatedMaterial.size() == 8);
  CHECK(metadata->reads == 0);
  CHECK(extractor.materialDepsOf(material.get()) == originalDeps);
  for (auto id : delta.updatedMaterial)
    CHECK(extractor.item(id).material.phong.diffuse == SFColor{1, 0, 0});

  // Node-valued changes still rebuild the index, including the replacement's
  // future dirty source. Scalar-only optimization must not hide later edits.
  auto replacement = createX3DNode("Material");
  context.postEvent(appearance.get(), "material", replacement);
  context.tick(2);
  delta = extractor.delta();
  CHECK(delta.removed.size() == 8);
  REQUIRE(delta.added.size() == 8);
  CHECK(extractor.materialDepsOf(material.get()).empty());
  CHECK(extractor.materialDepsOf(replacement.get()).size() == 8);
  context.postEvent(replacement.get(), "diffuseColor", SFColor{0, 1, 0});
  context.tick(3);
  metadata->reads = 0;
  delta = extractor.delta();
  CHECK(delta.updatedMaterial.size() == 8);
  CHECK(metadata->reads == 0);
  for (auto id : delta.updatedMaterial)
    CHECK(extractor.item(id).material.phong.diffuse == SFColor{0, 1, 0});
}

TEST_CASE("matrix deltas follow dirty order and keep hidden USE paths distinct") {
  auto hidden = createX3DNode("Transform");
  auto visible = createX3DNode("Transform");
  auto shared = createX3DNode("Transform");
  setF(hidden, "visible", false);
  setF(hidden, "translation", SFVec3f{50, 0, 0});
  setF(visible, "translation", SFVec3f{3, 0, 0});
  addChild(shared, makeTriShape());
  addChild(hidden, shared);
  addChild(visible, shared);

  Scene scene;
  scene.rootNodes = {hidden, visible};
  auto clock = createX3DNode("TimeSensor");
  setF(clock, "loop", true);
  scene.addRootNode(clock);
  MFNode moving;
  for (int i = 0; i < 12; ++i) {
    auto frame = createX3DNode("Transform");
    addChild(frame, makeTriShape());
    scene.addRootNode(frame);
    moving.push_back(frame);
  }
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  const auto baseline = ex.fullSnapshot();
  REQUIRE(baseline.added.size() == moving.size() + 1);

  for (int tick = 1; tick <= 3; ++tick) {
    std::reverse(moving.begin(), moving.end());
    for (const auto &frame : moving)
      ctx.postEvent(frame.get(), "translation", SFVec3f{0, 4, 0});
    ctx.postEvent(shared.get(), "translation", SFVec3f{0, 4, 0});
    ctx.tick(tick);
    const auto &dirty = ctx.dirtyTracker();
    std::vector<extract::RenderItemId> expected;
    for (const auto *n : dirty.changedNodes()) {
      if (!(dirty.flags(n) & (DirtyLocalTransform | DirtyWorldTransform))) continue;
      for (auto id : ex.transformDepsOf(n))
        if (std::find(expected.begin(), expected.end(), id) == expected.end())
          expected.push_back(id);
    }
    const auto delta = ex.delta();
    CHECK(delta.updatedTransform == expected);
    CHECK(expected.size() == baseline.added.size());
    for (auto id : baseline.added) {
      const auto &item = ex.item(id);
      const float x = item.path.front() == visible.get() ? 3.f : 0.f;
      CHECK(item.worldTransform == Mat4::translation({x, 4, 0}));
    }
  }
  ctx.postEvent(shared.get(), "scale", SFVec3f{1, 0, 1});
  ctx.tick(4);
  CHECK(ex.delta().added.size() == moving.size());
  ctx.postEvent(shared.get(), "scale", SFVec3f{1, 1, 1});
  ctx.tick(5);
  CHECK(ex.delta().added.size() == baseline.added.size());
}

TEST_CASE("matrix deltas distinguish shared Inline roots from unique mounted transforms") {
  Scene scene;
  auto shared = createX3DNode("Transform");
  addChild(shared, makeTriShape());
  MFNode moving;
  for (float x : {3.f, 50.f}) {
    auto parent = createX3DNode("Transform");
    setF(parent, "translation", SFVec3f{x, 0, 0});
    auto mount = createX3DNode("Inline");
    addChild(parent, mount);
    scene.addRootNode(parent);
    auto child = std::make_shared<Scene>();
    child->addRootNode(shared);
    for (int i = 0; i < 8; ++i) {
      auto frame = createX3DNode("Transform");
      addChild(frame, makeTriShape());
      child->addRootNode(frame);
      moving.push_back(frame);
    }
    scene.expandedInlineScenes.emplace(mount, child);
  }

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  REQUIRE(ex.fullSnapshot().added.size() == moving.size() + 2);
  for (const auto &frame : moving)
    ctx.postEvent(frame.get(), "translation", SFVec3f{0, 4, 0});
  ctx.postEvent(shared.get(), "translation", SFVec3f{0, 4, 0});
  ctx.tick(1);
  const auto before = TransformSystem::localMatrixCallCount();
  const auto delta = ex.delta();
  // Only the two shared paths need local matrices after propagation.
  CHECK(TransformSystem::localMatrixCallCount() - before < moving.size());
  REQUIRE(delta.updatedTransform.size() == moving.size() + 2);
  for (auto id : delta.updatedTransform) {
    const auto &item = ex.item(id);
    const float x = item.path.front() == scene.rootNodes.front().get() ? 3.f : 50.f;
    CHECK(item.worldTransform == Mat4::translation({x, 4, 0}));
  }
}
