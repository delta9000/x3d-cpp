#include "BoundsSystem.hpp"
#include "TransformSystem.hpp"
#include "DirtyTracker.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DDocument.hpp" // out-of-line Scene::addRootNode
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <vector>
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::addChild;
using x3d::test::feq;

TEST_CASE("bounds propagation notices a new metadata child on a previously empty animation node") {
  auto clock = createX3DNode("TimeSensor");
  Scene scene;
  scene.addRootNode(clock);
  TransformSystem transforms;
  transforms.buildIndex(scene);
  BoundsSystem bounds;
  bounds.buildBounds(scene, transforms);
  DirtyTracker dirty;
  dirty.markDirty(clock.get(), DirtyField);
  bounds.propagate(dirty, transforms);
  CHECK(bounds.localBounds(clock.get()).empty);

  auto metadata = createX3DNode("MetadataSet");
  setF(metadata, "value", MFNode{createX3DNode("Box")});
  setF(clock, "metadata", metadata);
  bounds.propagate(dirty, transforms);
  CHECK(bounds.localBounds(clock.get()).max == SFVec3f{1, 1, 1});
}

TEST_CASE("bounds propagation retains metadata child bounds on animation nodes") {
  for (const char *type : {"TimeSensor", "PositionInterpolator", "OrientationInterpolator",
                           "ScalarInterpolator", "BooleanSequencer"}) {
    auto node = createX3DNode(type);
    auto metadata = createX3DNode("MetadataSet");
    auto box = createX3DNode("Box");
    setF(metadata, "value", MFNode{box});
    setF(node, "metadata", metadata);
    Scene scene;
    scene.addRootNode(node);
    TransformSystem transforms;
    transforms.buildIndex(scene);
    BoundsSystem bounds;
    bounds.buildBounds(scene, transforms);

    DirtyTracker dirty;
    const auto revision = bounds.revision();
    dirty.markDirty(node.get(), DirtyField);
    bounds.propagate(dirty, transforms);
    CHECK(bounds.revision() == revision);
    CHECK(bounds.localBounds(node.get()).max == SFVec3f{1, 1, 1});

    dirty.clear();
    setF(box, "size", SFVec3f{4, 2, 2});
    dirty.markDirty(box.get(), DirtyBounds);
    bounds.propagate(dirty, transforms);
    CHECK(bounds.revision() == revision + 1);
    CHECK(bounds.localBounds(node.get()).max == SFVec3f{2, 1, 1});
  }
}

TEST_CASE("bounds system: local and world bounds grow incrementally") {
  // Transform(translate +10x) > Shape > Box(size 2) : local bounds of the Transform
  // is the box [-1,1] (children share T's frame; Shape has no transform). World
  // bounds = local * worldTransform(translate +10x) => [9,11]x[-1,1]x[-1,1].
  auto T = createX3DNode("Transform"); setF(T, "translation", std::any(SFVec3f{10,0,0}));
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box"); setF(box, "size", std::any(SFVec3f{2,2,2}));
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(box)));
  addChild(T, shape);
  Scene scene; scene.addRootNode(T);

  TransformSystem ts; ts.buildIndex(scene);
  BoundsSystem bs; bs.buildBounds(scene, ts);

  Aabb lb = bs.localBounds(T.get());
  CHECK((feq(lb.min.x,-1) && feq(lb.max.x,1)));
  Aabb wb = bs.worldBounds(T.get(), ts);
  CHECK((feq(wb.min.x,9) && feq(wb.max.x,11)));

  // Incremental: grow the box, mark dirty, propagate -> Transform bounds grow.
  setF(box, "size", std::any(SFVec3f{4,4,4})); // box bounds [-2,2]
  DirtyTracker dirty; dirty.markDirty(box.get(), DirtyBounds);
  bs.propagate(dirty, ts);
  CHECK((feq(bs.localBounds(T.get()).max.x, 2))); // grew from 1 to 2
  CHECK((dirty.flags(T.get()) & DirtyBounds));     // ancestor re-marked
}

TEST_CASE("bounds_geometry_replacement_and_removal") {
  auto root = createX3DNode("Transform");
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  std::weak_ptr<X3DNode> old = box;
  setF(shape, "geometry", box);
  addChild(root, shape);
  Scene scene; scene.addRootNode(root);
  TransformSystem ts; ts.buildIndex(scene);
  BoundsSystem bs; bs.buildBounds(scene, ts);
  box.reset(); // the scene is the only owner; indexes must not prolong lifetime

  auto replacement = createX3DNode("Box");
  setF(replacement, "size", SFVec3f{6, 4, 2});
  setF(shape, "geometry", replacement);
  CHECK(old.expired());
  old.reset();
  DirtyTracker dirty;
  dirty.markDirty(shape.get(), DirtyChildren | DirtyBounds);
  ts.propagate(dirty);
  bs.propagate(dirty, ts);
  CHECK(feq(bs.localBounds(root.get()).size().x, 6));

  // Newly attached leaves must participate in later incremental updates.
  dirty.clear();
  setF(replacement, "size", SFVec3f{8, 4, 2});
  dirty.markDirty(replacement.get(), DirtyBounds);
  bs.propagate(dirty, ts);
  CHECK(feq(bs.localBounds(root.get()).size().x, 8));

  std::weak_ptr<X3DNode> removed = replacement;
  replacement.reset();
  setF(shape, "geometry", std::shared_ptr<X3DNode>{});
  CHECK(removed.expired());
  removed.reset();
  dirty.clear();
  dirty.markDirty(shape.get(), DirtyChildren | DirtyBounds);
  ts.propagate(dirty);
  bs.propagate(dirty, ts);
  CHECK(bs.localBounds(shape.get()).empty);
  CHECK(bs.localBounds(root.get()).empty);
  const auto revision = bs.revision();
  dirty.clear();
  bs.propagate(dirty, ts);
  CHECK(bs.revision() == revision);
}

TEST_CASE("bounds_shared_geometry_updates_every_parent") {
  auto root = createX3DNode("Group");
  auto frame = createX3DNode("Transform");
  setF(frame, "translation", SFVec3f{100, 20, 0});
  setF(frame, "scale", SFVec3f{2, 3, 1});
  addChild(frame, root);
  auto left = createX3DNode("Transform");
  auto right = createX3DNode("Transform");
  setF(left, "translation", SFVec3f{-10, 0, 0});
  setF(right, "translation", SFVec3f{10, 0, 0});
  auto a = createX3DNode("Shape");
  auto b = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(a, "geometry", box); setF(b, "geometry", box);
  addChild(left, a); addChild(right, b);
  addChild(root, left); addChild(root, right);
  Scene scene; scene.addRootNode(frame);
  TransformSystem ts; ts.buildIndex(scene);
  BoundsSystem bs; bs.buildBounds(scene, ts);
  DirtyTracker dirty;

  setF(box, "size", SFVec3f{4, 4, 4});
  dirty.markDirty(box.get(), DirtyBounds);
  bs.propagate(dirty, ts);
  CHECK(feq(bs.localBounds(a.get()).size().x, 4));
  CHECK(feq(bs.localBounds(b.get()).size().x, 4));
  CHECK(feq(bs.localBounds(root.get()).min.x, -12));
  CHECK(feq(bs.localBounds(root.get()).max.x, 12));
  CHECK(feq(bs.worldBounds(root.get(), ts).min.x, 76));
  CHECK(feq(bs.worldBounds(root.get(), ts).max.y, 26));
  CHECK((dirty.flags(left.get()) & DirtyBounds));
  CHECK((dirty.flags(right.get()) & DirtyBounds));

  // A Transform's local bound does not move with its own TRS, but its parent's
  // union does. This must update even when the geometry itself is unchanged.
  dirty.clear();
  setF(left, "translation", SFVec3f{-20, 0, 0});
  dirty.markDirty(left.get(), DirtyLocalTransform);
  ts.propagate(dirty); bs.propagate(dirty, ts);
  CHECK(feq(bs.localBounds(left.get()).min.x, -2));
  CHECK(feq(bs.localBounds(root.get()).min.x, -22));
  CHECK(feq(bs.localBounds(root.get()).max.x, 12));
  CHECK(feq(bs.worldBounds(root.get(), ts).min.x, 56));
  CHECK(feq(bs.worldBounds(root.get(), ts).max.x, 124));

  dirty.clear();
  setF(frame, "translation", SFVec3f{200, 20, 0});
  dirty.markDirty(frame.get(), DirtyLocalTransform);
  ts.propagate(dirty); bs.propagate(dirty, ts);
  CHECK(feq(bs.localBounds(root.get()).min.x, -22));
  CHECK(feq(bs.worldBounds(root.get(), ts).min.x, 156));

  // Removing one shared edge must remove its union, not the surviving instance.
  dirty.clear();
  setF(a, "geometry", std::shared_ptr<X3DNode>{});
  dirty.markDirty(a.get(), DirtyChildren);
  ts.propagate(dirty); bs.propagate(dirty, ts);
  CHECK(bs.localBounds(left.get()).empty);
  CHECK(feq(bs.localBounds(root.get()).min.x, 8));
  dirty.clear();
  setF(box, "size", SFVec3f{6, 6, 6});
  dirty.markDirty(box.get(), DirtyBounds);
  bs.propagate(dirty, ts);
  CHECK(feq(bs.localBounds(root.get()).min.x, 7));
  CHECK(feq(bs.localBounds(b.get()).size().x, 6));
}

TEST_CASE("bounds_dense_dag_incremental_and_noop") {
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(shape, "geometry", box);
  auto root = shape;
  // Repeated diamonds yield millions of paths but only 50 distinct nodes.
  for (int i = 0; i != 16; ++i) {
    auto a = createX3DNode("Group"), b = createX3DNode("Group");
    auto next = createX3DNode("Group");
    addChild(a, root); addChild(b, root);
    addChild(next, a); addChild(next, b);
    root = next;
  }
  Scene scene; scene.addRootNode(root);
  TransformSystem ts; ts.buildIndex(scene);
  BoundsSystem bs; bs.buildBounds(scene, ts);
  setF(box, "size", SFVec3f{4, 4, 4});
  DirtyTracker dirty; dirty.markDirty(box.get(), DirtyBounds);
  bs.propagate(dirty, ts);
  CHECK(feq(bs.localBounds(root.get()).size().x, 4));
  const auto revision = bs.revision();
  dirty.clear(); dirty.markDirty(box.get(), DirtyBounds);
  bs.propagate(dirty, ts);
  CHECK(bs.revision() == revision);
}

TEST_CASE("bounds propagation stops at an unchanged union and carries a one-ulp change") {
  auto coord = createX3DNode("Coordinate");
  auto mesh = createX3DNode("IndexedFaceSet");
  auto shape = createX3DNode("Shape");
  setF(coord, "point", MFVec3f{{0, 0, 0}, {1, 0, 0}});
  setF(mesh, "coord", coord);
  setF(shape, "geometry", mesh);
  auto box = createX3DNode("Box");
  auto cover = createX3DNode("Shape");
  setF(box, "size", SFVec3f{4, 4, 4});
  setF(cover, "geometry", box);
  auto frame = createX3DNode("Transform");
  setF(frame, "scale", SFVec3f{1024, 1, 1});
  addChild(frame, cover);
  addChild(frame, shape);
  auto root = createX3DNode("Group");
  addChild(root, frame);

  Scene scene;
  scene.addRootNode(root);
  TransformSystem ts;
  ts.buildIndex(scene);
  BoundsSystem bs;
  bs.buildBounds(scene, ts);
  DirtyTracker dirty;
  const auto calls = TransformSystem::localMatrixCallCount();
  setF(coord, "point", MFVec3f{{0, 0, 0}, {2, 0, 0}});
  dirty.markDirty(coord.get(), DirtyField);
  bs.propagate(dirty, ts);
  CHECK(bs.localBounds(coord.get()).empty);
  CHECK(bs.localBounds(mesh.get()).max.x == 2);
  CHECK(bs.localBounds(root.get()).max.x == 2048);
  CHECK(dirty.flags(root.get()) == DirtyNone);
  CHECK(TransformSystem::localMatrixCallCount() == calls);

  dirty.clear();
  const float outside = std::nextafter(2.0f, 3.0f);
  setF(coord, "point", MFVec3f{{0, 0, 0}, {outside, 0, 0}});
  dirty.markDirty(coord.get(), DirtyField);
  bs.propagate(dirty, ts);
  CHECK(bs.localBounds(root.get()).max.x == outside * 1024);
  CHECK((dirty.flags(root.get()) & DirtyBounds));
}

TEST_CASE("bounds_removed_dirty_subtree_is_not_dereferenced") {
  auto root = createX3DNode("Transform");
  auto child = createX3DNode("Transform");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", createX3DNode("Box"));
  addChild(child, shape); addChild(root, child);
  Scene scene; scene.addRootNode(root);
  TransformSystem ts; ts.buildIndex(scene);
  BoundsSystem bs; bs.buildBounds(scene, ts);
  DirtyTracker dirty;
  // Dirty descendants may die before their parent change is processed.
  dirty.markDirty(child.get(), DirtyLocalTransform | DirtyChildren);
  dirty.markDirty(shape.get(), DirtyBounds);
  dirty.markDirty(root.get(), DirtyLocalTransform | DirtyChildren);
  std::weak_ptr<X3DNode> dead = child;
  child.reset(); shape.reset();
  setF(root, "children", std::vector<std::shared_ptr<X3DNode>>{});
  CHECK(dead.expired());
  ts.propagate(dirty); bs.propagate(dirty, ts);
  CHECK(bs.localBounds(root.get()).empty);
}

TEST_CASE("bounds system: an explicit Group bboxSize overrides its children") {
  // Author override: a Group with explicit bboxSize ignores its (bigger) child.
  auto G = createX3DNode("Group");
  setF(G, "bboxCenter", std::any(SFVec3f{0,0,0}));
  setF(G, "bboxSize", std::any(SFVec3f{2,2,2}));
  auto bigShape = createX3DNode("Shape");
  auto bigBox = createX3DNode("Box"); setF(bigBox, "size", std::any(SFVec3f{100,100,100}));
  setF(bigShape, "geometry", std::any(std::shared_ptr<X3DNode>(bigBox)));
  addChild(G, bigShape);
  Scene s2; s2.addRootNode(G);
  TransformSystem ts2; ts2.buildIndex(s2);
  BoundsSystem bs2; bs2.buildBounds(s2, ts2);
  CHECK((feq(bs2.localBounds(G.get()).size().x, 2))); // author bbox, not 100
}

TEST_CASE("bounds system: navigation groups use child bounds when the hint is unspecified") {
  for (const char *name : {"Anchor", "Billboard", "Collision", "LOD"}) {
    auto group = createX3DNode(name);
    CAPTURE(group->nodeTypeName());
    setF(group, "bboxSize", SFVec3f{-1, -1, -1});
    setF(group, "bboxCenter", SFVec3f{100, 200, 300});
    auto mkBox = [] {
      auto shape = createX3DNode("Shape");
      setF(shape, "geometry", createX3DNode("Box"));
      return shape;
    };
    auto translated = createX3DNode("Transform");
    setF(translated, "translation", SFVec3f{6, 0, 0});
    addChild(translated, mkBox());
    addChild(group, mkBox());
    addChild(group, translated);
    std::shared_ptr<X3DNode> proxy;
    if (group->nodeTypeName() == "Collision") {
      proxy = createX3DNode("Transform");
      setF(proxy, "translation", SFVec3f{50, 0, 0});
      addChild(proxy, mkBox());
      setF(group, "proxy", proxy);
    }
    Scene scene;
    scene.addRootNode(group);
    TransformSystem transforms;
    transforms.buildIndex(scene);
    BoundsSystem bounds;
    bounds.buildBounds(scene, transforms);
    CHECK(bounds.localBounds(group.get()).min == SFVec3f{-1, -1, -1});
    CHECK(bounds.localBounds(group.get()).max == SFVec3f{7, 1, 1});
    if (proxy) {
      CHECK(bounds.localBounds(proxy.get()).max == SFVec3f{1, 1, 1});
      addChild(group, proxy);
      DirtyTracker dirty;
      dirty.markDirty(group.get(), DirtyChildren);
      transforms.propagate(dirty);
      bounds.propagate(dirty, transforms);
      CHECK(bounds.localBounds(group.get()).max == SFVec3f{51, 1, 1});
      setF(group, "children", MFNode{mkBox(), translated});
      dirty.clear();
      dirty.markDirty(group.get(), DirtyChildren);
      transforms.propagate(dirty);
      bounds.propagate(dirty, transforms);
      CHECK(bounds.localBounds(group.get()).max == SFVec3f{7, 1, 1});
    }
    setF(group, "bboxSize", SFVec3f{10, 4, 6});
    setF(group, "bboxCenter", SFVec3f{3, 0, 0});
    bounds.buildBounds(scene, transforms);
    CHECK(bounds.localBounds(group.get()).center() == SFVec3f{3, 0, 0});
    CHECK(bounds.localBounds(group.get()).size() == SFVec3f{10, 4, 6});
  }
}
