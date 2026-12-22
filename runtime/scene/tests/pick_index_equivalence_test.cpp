// Picking preserves closest-hit ordering and per-path placement for shared nodes,
// animated transforms and view-dependent billboards.
#include "DirtyTracker.hpp"
#include "PickSystem.hpp"
#include "TransformSystem.hpp"
#include "BoundsSystem.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DDocument.hpp"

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

static bool feq(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) < eps; }

static std::shared_ptr<X3DNode> shapeWith(const std::shared_ptr<X3DNode> &geom) {
  auto s = createX3DNode("Shape");
  setF(s, "geometry", std::any(std::shared_ptr<X3DNode>(geom)));
  return s;
}
// A unit quad (two triangles) in the local z=0 plane over [-1,1]^2.
static std::shared_ptr<X3DNode> quadMesh() {
  auto ifs = createX3DNode("IndexedFaceSet");
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{-1,-1,0},{1,-1,0},{1,1,0},{-1,1,0}}));
  setF(ifs, "coord", std::any(std::static_pointer_cast<X3DNode>(coord)));
  setF(ifs, "coordIndex", std::any(std::vector<int>{0,1,2,3,-1}));
  return ifs;
}

TEST_CASE("pick_index_multi_mesh_closest") {
  auto root = createX3DNode("Group");
  auto nearShape = shapeWith(quadMesh());                 // at z=0
  auto farT = createX3DNode("Transform");
  setF(farT, "translation", std::any(SFVec3f{0, 0, -5}));
  auto farShape = shapeWith(quadMesh());
  addChild(farT, farShape);
  addChild(root, nearShape);
  addChild(root, farT);

  Scene sc; sc.addRootNode(root);
  TransformSystem ts; ts.buildIndex(sc);
  BoundsSystem bs; bs.buildBounds(sc, ts);
  PickSystem ps; ps.build(sc);

  // Nearest mesh wins along a ray that crosses both.
  auto hit = ps.pickClosest(Ray{{0, 0, 10}, {0, 0, -1}}, bs);
  CHECK(hit.hit);
  CHECK(hit.node == nearShape.get());
  CHECK((feq(hit.point.x, 0) && feq(hit.point.y, 0) && feq(hit.point.z, 0)));
  CHECK((feq(hit.normal.x, 0) && feq(hit.normal.y, 0) && feq(hit.normal.z, 1)));
  CHECK(hit.path.size() == 2);
  CHECK((hit.path[0] == root.get() && hit.path[1] == nearShape.get()));

  // The far instance is reachable on its own transform (z=-5) from behind.
  auto far = ps.pickClosest(Ray{{0, 0, -10}, {0, 0, 1}}, bs);
  CHECK(far.hit);
  CHECK(far.node == farShape.get());
  CHECK((feq(far.point.x, 0) && feq(far.point.y, 0) && feq(far.point.z, -5)));
  CHECK(far.path.size() == 3);
  CHECK((far.path[0] == root.get() && far.path[1] == farT.get() &&
         far.path[2] == farShape.get()));
}

TEST_CASE("pick_index_def_use_per_path") {
  // One Shape node placed under two Transforms (DEF/USE). Each placement keeps its
  // own PathKey and world AABB; the pick must resolve the right path, not collapse
  // the two instances to a single entry.
  auto root = createX3DNode("Group");
  auto box = createX3DNode("Box"); setF(box, "size", std::any(SFVec3f{2, 2, 2}));
  auto shared = shapeWith(box);
  auto t1 = createX3DNode("Transform"); setF(t1, "translation", std::any(SFVec3f{-2, 0, 0}));
  auto t2 = createX3DNode("Transform"); setF(t2, "translation", std::any(SFVec3f{ 2, 0, 0}));
  addChild(t1, shared);
  addChild(t2, shared);
  addChild(root, t1);
  addChild(root, t2);

  Scene sc; sc.addRootNode(root);
  TransformSystem ts; ts.buildIndex(sc);
  BoundsSystem bs; bs.buildBounds(sc, ts);
  PickSystem ps; ps.build(sc);

  auto right = ps.pickClosest(Ray{{2, 0, 10}, {0, 0, -1}}, bs);
  CHECK(right.hit);
  CHECK(right.node == shared.get());
  CHECK((feq(right.point.x, 2) && feq(right.point.z, 1)));
  CHECK(right.path.size() == 3);
  CHECK((right.path[0] == root.get() && right.path[1] == t2.get() &&
         right.path[2] == shared.get()));

  auto left = ps.pickClosest(Ray{{-2, 0, 10}, {0, 0, -1}}, bs);
  CHECK(left.hit);
  CHECK(left.node == shared.get());
  CHECK((feq(left.point.x, -2) && feq(left.point.z, 1)));
  CHECK((left.path[1] == t1.get())); // the OTHER placement's path
}

TEST_CASE("pick_index_animated_transform") {
  auto root = createX3DNode("Group");
  auto T = createX3DNode("Transform"); setF(T, "translation", std::any(SFVec3f{5, 0, 0}));
  auto box = createX3DNode("Box"); setF(box, "size", std::any(SFVec3f{2, 2, 2}));
  auto shape = shapeWith(box);
  addChild(T, shape);
  addChild(root, T);

  Scene sc; sc.addRootNode(root);
  TransformSystem ts; ts.buildIndex(sc);
  BoundsSystem bs; bs.buildBounds(sc, ts);
  PickSystem ps; ps.build(sc);

  auto first = ps.pickClosest(Ray{{5, 0, 10}, {0, 0, -1}}, bs);
  CHECK((first.hit && first.node == shape.get() && feq(first.point.x, 5) &&
         feq(first.point.z, 1)));

  // Move the Transform between picks: the index must see the new world frame.
  setF(T, "translation", std::any(SFVec3f{10, 0, 0}));

  auto moved = ps.pickClosest(Ray{{10, 0, 10}, {0, 0, -1}}, bs);
  CHECK((moved.hit && feq(moved.point.x, 10) && feq(moved.point.z, 1)));
  auto stale = ps.pickClosest(Ray{{5, 0, 10}, {0, 0, -1}}, bs);
  CHECK_FALSE(stale.hit); // the shape is at its updated position
}

// A cached index refits only what moved or changed size. Compare it with a
// fresh index after nested, shared and geometry edits, including a gap longer
// than the change logs hold.
TEST_CASE("pick_index_partial_refit_matches_a_fresh_index") {
  const auto transform = [](SFVec3f t, std::initializer_list<std::shared_ptr<X3DNode>> kids) {
    auto node = createX3DNode("Transform");
    setF(node, "translation", std::any(t));
    for (const auto &kid : kids) addChild(node, kid);
    return node;
  };
  auto box = createX3DNode("Box");
  auto boxShape = shapeWith(box);
  auto mesh = quadMesh();
  auto inner = transform({0, 4, 0}, {boxShape});
  auto outer = transform({0, 0, 0}, {inner, shapeWith(mesh)});
  auto shared = transform({0, -4, 0}, {boxShape});
  auto left = transform({-8, 0, 0}, {shared});
  auto right = transform({8, 0, 0}, {shared});
  auto still = transform({0, 8, 0}, {shapeWith(createX3DNode("Sphere"))});
  Scene sc;
  for (const auto &n : {outer, left, right, still}) sc.addRootNode(n);
  TransformSystem ts; ts.buildIndex(sc);
  BoundsSystem bs; bs.buildBounds(sc, ts);
  PickSystem cached; cached.build(sc);
  DirtyTracker dirty;
  const auto apply = [&](const std::shared_ptr<X3DNode> &n, const char *field, std::any value,
                         unsigned flags) {
    setF(n, field, std::move(value));
    dirty.markDirty(n.get(), flags);
    ts.propagate(dirty);
    bs.propagate(dirty, ts);
    dirty.clear();
    if (flags != DirtyLocalTransform) cached.invalidateMeshes();
  };
  const auto same = [&] {
    PickSystem fresh; fresh.build(sc);
    for (int x = -14; x <= 14; ++x)
      for (int y = -10; y <= 14; ++y) {
        const Ray ray{{float(x) + 0.1f, float(y) + 0.1f, 20}, {0, 0, -1}};
        const auto a = cached.pickClosest(ray, bs, {0, 0, 0}, {0, 1, 0},
                                          x3d::kMaxGraphWalkVisits, &ts);
        const auto b = fresh.pickClosest(ray, bs);
        if (a.hit != b.hit || a.node != b.node || a.distance != b.distance || a.path != b.path)
          return false;
      }
    return true;
  };
  const auto move = [&](const std::shared_ptr<X3DNode> &n, SFVec3f t) {
    apply(n, "translation", std::any(t), DirtyLocalTransform);
  };
  REQUIRE(same());
  move(inner, {3, 4, 0});
  CHECK(same());
  move(outer, {0, 2, 0});
  move(inner, {-3, 4, 0});
  CHECK(same());
  move(shared, {2, -5, 0});
  CHECK(same());
  move(right, {9, 3, 0});
  CHECK(same());
  apply(box, "size", std::any(SFVec3f{6, 1, 2}), DirtyField | DirtyBounds);
  CHECK(same());
  apply(box, "size", std::any(SFVec3f{1, 5, 2}), DirtyField | DirtyBounds);
  move(left, {-10, 1, 0});
  CHECK(same());
  move(still, {4, 8, 0});
  for (std::size_t i = 0; i <= ChangeLog::kCapacity; ++i)
    move(outer, {float(i % 5), 2, 0});
  CHECK(same());
}

TEST_CASE("pick_index_billboard_view_dependent") {
  auto bb = createX3DNode("Billboard");
  setF(bb, "axisOfRotation", std::any(SFVec3f{0, 1, 0}));
  auto box = createX3DNode("Box"); setF(box, "size", std::any(SFVec3f{1, 1, 4}));
  auto shape = shapeWith(box);
  addChild(bb, shape);

  Scene sc; sc.addRootNode(bb);
  TransformSystem ts; ts.buildIndex(sc);
  BoundsSystem bs; bs.buildBounds(sc, ts);
  PickSystem ps; ps.build(sc);

  // Viewer on +X: the billboard turns the box's depth (+Z) into world X, so a ray
  // at x=1.5 (outside the un-rotated [-0.5,0.5]) still hits the front face.
  auto hit = ps.pickClosest(Ray{{1.5f, 0, 10}, {0, 0, -1}}, bs, {10, 0, 0}, {0, 1, 0});
  CHECK(hit.hit);
  CHECK(hit.node == shape.get());
  CHECK((feq(hit.point.x, 1.5f) && feq(hit.point.z, 0.5f)));
  CHECK(hit.path.size() == 2);
  CHECK((hit.path[0] == bb.get() && hit.path[1] == shape.get()));

  // Same ray, viewer on +Z: the un-rotated box only spans x in [-0.5,0.5], so the
  // billboard geometry is not cached across camera poses — the pick misses.
  auto missSameRay = ps.pickClosest(Ray{{1.5f, 0, 10}, {0, 0, -1}}, bs, {0, 0, 10}, {0, 1, 0});
  CHECK_FALSE(missSameRay.hit);

  // Beyond the rotated X extent even for the +X viewer.
  auto miss = ps.pickClosest(Ray{{2.5f, 0, 10}, {0, 0, -1}}, bs, {10, 0, 0}, {0, 1, 0});
  CHECK_FALSE(miss.hit);
}
