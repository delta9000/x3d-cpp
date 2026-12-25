#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
// collision_test.cpp — avatar collision in NavigationSystem (ISO/IEC 19775-1
// §23.4.2 Collision, §23.4.4 NavigationInfo avatarSize/`WALK`). Builds small
// scenes in code, holds the forward/back keys, ticks, and reads the effective
// camera position and the Collision nodes' outputs.
// Cases:
//   (1) `FLY` into a wall inside a Collision group stops avatarSize[0] short of
//       it; isActive `TRUE` + collideTime fire once at contact, stay active while
//       resting against the wall, and isActive `FALSE` fires on backing away.
//   (2) enabled `FALSE` on an outer Collision turns collision off for its whole
//       subtree, a nested enabled Collision included: no block, no events.
//   (3) proxy: an invisible proxy blocks; a group whose proxy is elsewhere lets
//       the avatar through its visible children.
//   (4) `WALK`: gravity brings the eye down to avatarSize[1] above the ground; a
//       step lower than avatarSize[2] is climbed; a taller obstacle blocks.
//   (5) Line geometry is not collidable (§23.4.2).
//   (6) An avatar already within avatarSize[0] of a Collision's geometry when
//       the scene is read collides in the first tick, and geometry moved into a
//       still avatar collides in the tick after the move (§23.4.2).

#include "AvatarSweep.hpp"
#include "NavigationSystem.hpp"
#include "RenderItemMesh.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include "x3d/nodes/Collision.hpp"
#include "x3d/nodes/NavigationInfo.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d;
using namespace x3d::runtime;
using x3d::test::setF;
using x3d::test::addChild;

namespace {
bool feq(float a, float b, float e = 2e-2f) { return std::fabs(a - b) < e; }

using NodeP = std::shared_ptr<X3DNode>;

// A Box shape of `size` centred at `at`.
NodeP boxAt(SFVec3f size, SFVec3f at) {
  auto box = createX3DNode("Box");
  setF(box, "size", std::any(size));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(NodeP(box)));
  auto t = createX3DNode("Transform");
  setF(t, "translation", std::any(at));
  addChild(t, shape);
  return t;
}
SFVec3f cam(X3DExecutionContext &ctx) { return ctx.cameraWorldPosition(); }

struct World {
  std::vector<NodeP> keep;
  Scene scene; // the context reads it on later ticks
  X3DExecutionContext ctx;
};

std::shared_ptr<World> makeWorld(const std::string &type, SFVec3f vpPos,
                                 const std::vector<NodeP> &content, float speed = 10.0f) {
  auto w = std::make_shared<World>();
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(vpPos));
  auto nav = createX3DNode("NavigationInfo");
  auto &ni = dynamic_cast<NavigationInfo &>(*nav);
  ni.setType({type});
  ni.setSpeed(speed);
  Scene &scene = w->scene;
  for (const NodeP &n : content) { scene.addRootNode(n); w->keep.push_back(n); }
  scene.addRootNode(vp);
  scene.addRootNode(nav);
  w->keep.push_back(vp);
  w->keep.push_back(nav);
  w->ctx.buildSceneGraph(scene);
  w->ctx.addSystem(std::make_shared<NavigationSystem>());
  return w;
}

// Tick from t0 to t1 in 50 ms steps.
void run(X3DExecutionContext &ctx, double t0, double t1) {
  for (double t = t0; t <= t1 + 1e-9; t += 0.05) ctx.tick(t);
}

// Tick as run() does. Returns the smallest `distance` of the eye on the way.
template <class Distance> float closest(X3DExecutionContext &ctx, double t0, double t1, Distance distance) {
  float least = std::numeric_limits<float>::infinity();
  for (double t = t0; t <= t1 + 1e-9; t += 0.05) {
    ctx.tick(t);
    least = std::min(least, distance(cam(ctx)));
  }
  return least;
}

bool activeOf(const NodeP &c) { return dynamic_cast<Collision &>(*c).getIsActive(); }
double collideTimeOf(const NodeP &c) { return dynamic_cast<Collision &>(*c).getCollideTime(); }

} // namespace

TEST_CASE("collision: landing queries clear closed meshes and the approached side of open surfaces") {
  extract::MeshData mesh;
  mesh.positions = {{0, 0, 0}, {2, 0, 0}, {0, 2, 0}, {0, 0, 2}};
  mesh.indices = {0, 2, 1, 0, 1, 3, 0, 3, 2, 1, 2, 3};
  const Mat4 placement = Mat4::translation({10, 0, 0}) * Mat4::scale({2, 1, 1});
  AvatarSweep landing{Ray{{10.1f, 0.3f, 0.3f}, {1, 0, 0}}, 0, 0.25f, std::nullopt, true};

  const auto inside = sweepAvatar(landing, mesh, placement);
  REQUIRE(inside);
  CHECK(inside->point.x == doctest::Approx(9.75f));
  CHECK(inside->point.y == doctest::Approx(0.3f));
  CHECK(inside->point.z == doctest::Approx(0.3f));

  mesh.indices = {0, 3, 2};
  const auto approaching = sweepAvatar(landing, mesh, placement);
  REQUIRE(approaching);
  CHECK(approaching->point.x == doctest::Approx(10.25f));
  landing.centerPath.origin.x = 10.5f;
  CHECK_FALSE(sweepAvatar(landing, mesh, placement));
}

TEST_CASE("collision: WALK and FLY stop at geometry without a Collision node") {
  auto wall = boxAt({2, 4, 2}, {0, 0, 0});
  for (const std::string mode : {"WALK", "FLY"}) {
    CAPTURE(mode);
    auto world = makeWorld(mode, {0, 0, 5}, {wall});
    auto &ctx = world->ctx;
    ctx.keys().setKey(NavigationSystem::kKeyForward, true);
    run(ctx, 0, 1);
    CHECK(cam(ctx).z == doctest::Approx(1.25f));
  }
}

TEST_CASE("collision: a swept avatar goes round a bare box edge missed by the eye ray") {
  auto wall = boxAt({2, 2, 2}, {1.1f, 0, 0});
  auto world = makeWorld("FLY", {0, 0, 5}, {wall});
  auto &ctx = world->ctx;
  CHECK_FALSE(ctx.collide(Ray{{0, 0, 5}, {0, 0, -1}}, 10).hit);
  ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  // The box's side is the plane x = 0.1 between z = -1 and 1.
  const auto toEdge = [](const SFVec3f &eye) {
    return std::hypot(0.1f - eye.x, std::max(0.0f, std::fabs(eye.z) - 1.0f));
  };
  CHECK(closest(ctx, 0, 1, toEdge) >= 0.25f - 1e-3f);
  CHECK(cam(ctx).x > -0.5f); // it leaves the edge along the tangent where it touched
  CHECK(cam(ctx).z < -1);
}

TEST_CASE("collision: an avatar slides along a transformed box's slanted face at its normal clearance") {
  auto wall = boxAt({4, 4, 0.2f}, {0, 0, 0});
  constexpr float angle = 0.785398163f;
  setF(wall, "rotation", std::any(SFRotation{0, 1, 0, angle}));
  auto world = makeWorld("FLY", {0, 0, 5}, {wall});
  auto &ctx = world->ctx;
  ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  const auto toCentrePlane = [](const SFVec3f &eye) { return std::sin(angle) * eye.x + std::cos(angle) * eye.z; };
  CHECK(closest(ctx, 0, 0.75, toCentrePlane) == doctest::Approx(0.1f + 0.25f).epsilon(1e-3));
  CHECK(cam(ctx).x > 0.1f);
  CHECK(cam(ctx).z < (0.1f + 0.25f) / std::cos(angle) - 0.1f);
}

TEST_CASE("collision: a triangle mesh uses its surface for swept clearance") {
  auto coordinates = createX3DNode("Coordinate");
  setF(coordinates, "point", std::any(MFVec3f{{0.1f, -2, 1}, {2, 0, 1}, {0.1f, 2, 1}}));
  auto triangle = createX3DNode("TriangleSet");
  setF(triangle, "coord", std::any(NodeP(coordinates)));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(NodeP(triangle)));
  for (const float x : {0.0f, -0.2f}) {
    CAPTURE(x);
    auto world = makeWorld("FLY", {x, 0, 5}, {shape});
    auto &ctx = world->ctx;
    ctx.keys().setKey(NavigationSystem::kKeyForward, true);
    // From 0 the avatar touches the edge at (0.1, 1) and goes round it; from -0.2 it passes.
    const auto toEdge = [](const SFVec3f &eye) { return std::hypot(0.1f - eye.x, 1.0f - eye.z); };
    CHECK(closest(ctx, 0, 1, toEdge) >= 0.25f - 1e-3f);
    CHECK(cam(ctx).z < -4);
    CHECK((cam(ctx).x < x) == (x == 0.0f));
  }
}

TEST_CASE("collision: a stationary avatar detects a corner and reports departure") {
  auto group = createX3DNode("Collision");
  auto corner = boxAt({2, 2, 2}, {1.1f, 0, 0});
  addChild(group, corner);
  auto world = makeWorld("NONE", {0, 0, 1.1f}, {group});
  auto &ctx = world->ctx;
  ctx.tick(0);
  CHECK(activeOf(group));
  ctx.tick(0.5);
  CHECK(activeOf(group));
  ctx.postEvent(corner.get(), "translation", SFVec3f{2, 0, 0});
  ctx.tick(1);
  CHECK_FALSE(activeOf(group));
}

TEST_CASE("collision: a geometry edit can bring a corner into stationary contact") {
  auto group = createX3DNode("Collision");
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(box, "size", std::any(SFVec3f{1, 1, 1}));
  setF(shape, "geometry", std::any(NodeP(box)));
  addChild(group, shape);
  auto world = makeWorld("NONE", {1.1f, 0, 1.1f}, {group});
  auto &ctx = world->ctx;
  ctx.tick(0);
  CHECK_FALSE(activeOf(group));
  ctx.postEvent(box.get(), "size", SFVec3f{2, 2, 2});
  ctx.tick(1);
  CHECK(activeOf(group));
  CHECK(collideTimeOf(group) == 1.0);
}

TEST_CASE("collision: the scene moves its own viewpoint through geometry") {
  for (const std::string mode : {"NONE", "EXAMINE", "ANY", "WALK", "FLY"}) {
    CAPTURE(mode);
    auto world = makeWorld(mode, {0, 0, 5}, {boxAt({2, 2, 2}, {0, 0, 0})});
    auto &ctx = world->ctx;
    ctx.tick(0);
    auto *vp = ctx.boundViewpoint();
    REQUIRE(vp);
    double now = 0;
    for (const float z : {-5.0f, 0.0f, 4.0f}) {
      CAPTURE(z);
      ctx.postEvent(vp, "position", SFVec3f{0, 0, z});
      ctx.tick(++now);
      CHECK(cam(ctx).z == z);
      ctx.tick(++now);
      CHECK(cam(ctx).z == z);
    }
  }
}

TEST_CASE("collision: a Transform carries the viewpoint through geometry") {
  Scene scene;
  auto frame = createX3DNode("Transform");
  setF(frame, "translation", std::any(SFVec3f{0, 0, 5}));
  auto viewpoint = createX3DNode("Viewpoint");
  setF(viewpoint, "position", std::any(SFVec3f{0, 0, 0}));
  addChild(frame, viewpoint);
  auto navigation = createX3DNode("NavigationInfo");
  auto &info = dynamic_cast<NavigationInfo &>(*navigation);
  info.setType({"FLY"});
  info.setSpeed(10.0f);
  auto group = createX3DNode("Collision");
  addChild(group, boxAt({2, 2, 2}, {0, 0, 0}));
  scene.addRootNode(frame);
  scene.addRootNode(navigation);
  scene.addRootNode(group);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.addSystem(std::make_shared<NavigationSystem>());
  ctx.tick(0);
  CHECK_FALSE(activeOf(group));

  // Arriving at the surface reports contact without moving the eye.
  ctx.postEvent(frame.get(), "translation", SFVec3f{0, 0, 1.125f});
  ctx.tick(1);
  ctx.tick(2);
  CHECK(cam(ctx).z == 1.125f);
  CHECK(activeOf(group));

  ctx.postEvent(frame.get(), "translation", SFVec3f{0, 0, -5});
  ctx.tick(3);
  ctx.tick(4);
  CHECK(cam(ctx).z == -5.0f);
  CHECK_FALSE(activeOf(group));

  // The user's own movement still stops at the box, now seen from behind.
  ctx.keys().setKey(NavigationSystem::kKeyBack, true);
  run(ctx, 4.05, 6);
  CHECK(cam(ctx).z == doctest::Approx(-1.25f));
  CHECK(activeOf(group));
}

TEST_CASE("collision: the avatar only collides with geometry in its navigation layer") {
  Scene scene;
  auto rootView = createX3DNode("Viewpoint");
  setF(rootView, "position", std::any(SFVec3f{0, 0, 5}));
  auto rootWall = boxAt({2, 2, 2}, {0, 0, -6});
  scene.addRootNode(rootView);
  scene.addRootNode(rootWall);

  auto layers = createX3DNode("LayerSet");
  auto layer = createX3DNode("Layer");
  auto view = createX3DNode("Viewpoint");
  setF(view, "position", std::any(SFVec3f{0, 0, 5}));
  auto closerWall = boxAt({2, 2, 2}, {0, 0, 0});
  addChild(layer, view);
  addChild(layer, closerWall);
  setF(layers, "layers", std::any(MFNode{layer}));
  setF(layers, "order", std::any(MFInt32{0, 1}));
  scene.addRootNode(layers);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  const Ray approach{{0, 0, 5}, {0, 0, -1}};
  REQUIRE(ctx.activeLayer() == nullptr);
  const auto rootHit = ctx.collide(approach, 20.0f);
  REQUIRE(rootHit.hit);
  CHECK(rootHit.distance == doctest::Approx(10.0f));

  ctx.postEvent(layers.get(), "activeLayer", SFInt32{1});
  ctx.tick(1);
  REQUIRE(ctx.activeLayer() == layer.get());
  const auto layerHit = ctx.collide(approach, 20.0f);
  REQUIRE(layerHit.hit);
  CHECK(layerHit.distance == doctest::Approx(4.0f));
  ctx.postEvent(layer.get(), "visible", SFBool{false});
  ctx.postEvent(layer.get(), "pickable", SFBool{false});
  ctx.postEvent(rootWall.get(), "translation", SFVec3f{0, 0, 3});
  ctx.tick(2);
  const auto hiddenHit = ctx.collide(approach, 20.0f);
  REQUIRE(hiddenHit.hit);
  CHECK(hiddenHit.distance == doctest::Approx(4.0f));
}

TEST_CASE("collision: an LOD collides with the level it displays") {
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{4, 20}));
  addChild(lod, boxAt({2, 2, 2}, {0, 0, 0})); // front face at z = 1
  addChild(lod, boxAt({6, 6, 6}, {0, 0, 0})); // front face at z = 3
  addChild(lod, createX3DNode("Group"));      // nothing from 20 m on
  auto view = createX3DNode("Viewpoint");
  setF(view, "position", std::any(SFVec3f{0, 0, 10}));
  Scene scene;
  scene.addRootNode(view);
  scene.addRootNode(lod);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  const Ray ahead{{0, 0, 10}, {0, 0, -1}};
  CHECK(ctx.collide(ahead, 100).distance == doctest::Approx(7));
  ctx.setHeadPose({0, 0, -7}, {0, 0, 1, 0}); // 3 m from the centre
  CHECK(ctx.collide(ahead, 100).distance == doctest::Approx(9));
  ctx.setHeadPose({0, 0, 20}, {0, 0, 1, 0});
  CHECK_FALSE(ctx.collide(ahead, 100).hit);
}

TEST_CASE("collision: FLY into a wall inside a Collision group") {
  auto group = createX3DNode("Collision");
  addChild(group, boxAt({2, 2, 2}, {0, 0, 0})); // front face at z = 1
  auto w = makeWorld("FLY", {0, 0, 5}, {group});
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(w->ctx, 0.0, 1.0); // unobstructed this would reach z = -5
  CHECK_MESSAGE((feq(cam(w->ctx).z, 1.25f)), ("fly: stops avatarSize[0] (0.25) short of the wall"));
  CHECK_MESSAGE((activeOf(group)), ("fly: Collision.isActive TRUE on contact"));
  const double first = collideTimeOf(group);
  CHECK_MESSAGE((first > 0.0 && first < 1.0), ("fly: collideTime is the tick the contact began"));
  run(w->ctx, 1.05, 1.5); // keep pushing into the wall
  CHECK_MESSAGE((collideTimeOf(group) == first), ("fly: collideTime fires once per contact, not per tick"));
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, false);
  run(w->ctx, 1.55, 1.7); // rest against the wall
  CHECK_MESSAGE((activeOf(group)), ("fly: resting against the wall stays in collision"));
  w->ctx.keys().setKey(NavigationSystem::kKeyBack, true);
  run(w->ctx, 1.75, 2.0);
  CHECK_MESSAGE((cam(w->ctx).z > 1.3f), ("fly: backing away moves off the wall"));
  CHECK_MESSAGE((!activeOf(group)), ("fly: isActive FALSE once the collision no longer occurs"));
}

TEST_CASE("collision: enabled FALSE turns collision off for the subtree") {
  auto outer = createX3DNode("Collision");
  setF(outer, "enabled", std::any(SFBool{false}));
  auto inner = createX3DNode("Collision"); // enabled `TRUE` by default
  addChild(inner, boxAt({2, 2, 2}, {0, 0, 0}));
  addChild(outer, inner);
  auto w = makeWorld("FLY", {0, 0, 5}, {outer});
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(w->ctx, 0.0, 1.0);
  CHECK_MESSAGE((cam(w->ctx).z < -4.0f), ("disabled: the avatar passes through the geometry"));
  CHECK_MESSAGE((!activeOf(inner) && !activeOf(outer)), ("disabled: no Collision events fire"));
}

TEST_CASE("collision: proxy semantics") {
  auto wall = createX3DNode("Collision"); // invisible wall: proxy, no children
  auto proxyBox = createX3DNode("Box");
  setF(proxyBox, "size", std::any(SFVec3f{2, 2, 2}));
  auto proxyShape = createX3DNode("Shape");
  setF(proxyShape, "geometry", std::any(NodeP(proxyBox)));
  setF(wall, "proxy", std::any(NodeP(proxyShape)));
  auto w = makeWorld("FLY", {0, 0, 5}, {wall});
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(w->ctx, 0.0, 1.0);
  CHECK_MESSAGE((feq(cam(w->ctx).z, 1.25f)), ("proxy: an invisible proxy blocks the avatar"));
  CHECK_MESSAGE((activeOf(wall)), ("proxy: collision with the proxy fires isActive"));

  w->ctx.postEvent(wall.get(), "enabled", SFBool{false});
  run(w->ctx, 1.05, 2.0);
  CHECK(cam(w->ctx).z < -4.0f);
  CHECK_FALSE(activeOf(wall));

  auto group = createX3DNode("Collision"); // visible children, proxy far away
  addChild(group, boxAt({2, 2, 2}, {0, 0, 0}));
  auto farShape = createX3DNode("Shape");
  auto farBox = createX3DNode("Box");
  setF(farShape, "geometry", std::any(NodeP(farBox)));
  auto farT = createX3DNode("Transform");
  setF(farT, "translation", std::any(SFVec3f{100, 0, 0}));
  addChild(farT, farShape);
  setF(group, "proxy", std::any(NodeP(farT)));
  auto w2 = makeWorld("FLY", {0, 0, 5}, {group});
  w2->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(w2->ctx, 0.0, 1.0);
  CHECK_MESSAGE((cam(w2->ctx).z < -4.0f), ("proxy: the proxy replaces the children for collision"));

  auto platform = createX3DNode("Collision");
  setF(platform, "proxy", boxAt({8, 1, 8}, {0, -0.5f, 0}));
  auto floor = boxAt({8, 1, 8}, {0, -4.5f, 0});
  auto walk = makeWorld("WALK", {0, 3, 0}, {platform, floor});
  run(walk->ctx, 0.0, 1.0);
  CHECK(feq(cam(walk->ctx).y, 1.6f));
  walk->ctx.postEvent(platform.get(), "enabled", SFBool{false});
  run(walk->ctx, 1.05, 3.0);
  CHECK(feq(cam(walk->ctx).y, -2.4f));
}

TEST_CASE("collision: closest child and enclosing parent report the same contact time") {
  auto parent = createX3DNode("Collision");
  auto farther = createX3DNode("Collision");
  auto nearer = createX3DNode("Collision");
  addChild(farther, boxAt({2, 2, 2}, {0, 0, -3}));
  addChild(nearer, boxAt({2, 2, 2}, {0, 0, 0}));
  addChild(parent, farther);
  addChild(parent, nearer);
  auto w = makeWorld("FLY", {0, 0, 5}, {parent});
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(w->ctx, 0.0, 1.0);
  CHECK(activeOf(parent));
  CHECK(activeOf(nearer));
  CHECK_FALSE(activeOf(farther));
  CHECK(collideTimeOf(parent) > 0.0);
  CHECK(collideTimeOf(parent) == collideTimeOf(nearer));
}

TEST_CASE("collision: WALK gravity, terrain following and step height") {
  auto ground = boxAt({100, 1, 100}, {0, -0.5f, 0}); // top at y = 0
  auto step = boxAt({4, 0.5f, 2}, {0, 0.25f, 0});    // top at y = 0.5, z in [-1, 1]
  auto w = makeWorld("WALK", {0, 3, 5}, {ground, step}, 2.0f);
  run(w->ctx, 0.0, 2.0); // fall from y = 3
  CHECK_MESSAGE((feq(cam(w->ctx).y, 1.6f)), ("walk: gravity settles the eye at avatarSize[1] above ground"));
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(w->ctx, 2.05, 4.5); // 2 m/s for ~2.5 s: from z = 5 onto the step (z in [-1, 1])
  CHECK_MESSAGE((cam(w->ctx).z < 0.5f), ("walk: a step lower than avatarSize[2] does not block"));
  CHECK_MESSAGE((feq(cam(w->ctx).y, 2.1f)), ("walk: the eye climbs onto the step (0.5 + 1.6)"));

  auto ground2 = boxAt({100, 1, 100}, {0, -0.5f, 0});
  auto tall = boxAt({4, 2, 2}, {0, 1, 0}); // top at y = 2 > avatarSize[2]
  auto w2 = makeWorld("WALK", {0, 1.6f, 5}, {ground2, tall}, 2.0f);
  w2->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(w2->ctx, 0.0, 3.0);
  CHECK_MESSAGE((feq(cam(w2->ctx).z, 1.25f)), ("walk: an obstacle taller than avatarSize[2] blocks"));
  CHECK_MESSAGE((feq(cam(w2->ctx).y, 1.6f)), ("walk: the eye stays at avatarSize[1] in front of it"));
}

TEST_CASE("collision: WALK follows the surface of an ElevationGrid") {
  // Rises 0.5 m per metre of -z from y = 0 at z = 0; its box is 10 m high.
  auto grid = createX3DNode("ElevationGrid");
  setF(grid, "xDimension", std::any(2));
  setF(grid, "zDimension", std::any(2));
  setF(grid, "xSpacing", std::any(20.0f));
  setF(grid, "zSpacing", std::any(20.0f));
  setF(grid, "height", std::any(std::vector<float>{10, 10, 0, 0}));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(NodeP(grid)));
  auto place = createX3DNode("Transform");
  setF(place, "translation", std::any(SFVec3f{-10, 0, -20}));
  addChild(place, shape);
  auto w = makeWorld("WALK", {0, 6, -4}, {place}, 2.0f);
  auto &ctx = w->ctx;
  run(ctx, 0.0, 2.0);
  CHECK(cam(ctx).y == doctest::Approx(2 + 1.6f).epsilon(0.01));
  ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(ctx, 2.05, 5.0);
  CHECK(cam(ctx).z < -8.0f);
  CHECK(cam(ctx).y == doctest::Approx(-0.5f * cam(ctx).z + 1.6f).epsilon(0.01));
}

TEST_CASE("collision: line geometry does not collide") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(MFVec3f{{-5, 0, 0}, {5, 0, 0}, {0, -5, 0}, {0, 5, 0}}));
  auto lines = createX3DNode("IndexedLineSet");
  setF(lines, "coord", std::any(NodeP(coord)));
  setF(lines, "coordIndex", std::any(MFInt32{0, 1, -1, 2, 3, -1}));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(NodeP(lines)));
  auto w = makeWorld("FLY", {0, 0, 5}, {shape});
  w->ctx.keys().setKey(NavigationSystem::kKeyForward, true);
  run(w->ctx, 0.0, 1.0);
  CHECK_MESSAGE((cam(w->ctx).z < -4.0f), ("lines: an IndexedLineSet is not collidable"));
}

TEST_CASE("collision: an avatar colliding at load, and geometry moved into a still avatar") {
  auto group = createX3DNode("Collision");
  addChild(group, boxAt({2, 2, 2}, {0, 0, 0})); // front face at z = 1
  auto w = makeWorld("FLY", {0, 0, 1.125f}, {group}); // 0.125 from it, radius 0.25
  w->ctx.tick(0.0);
  CHECK_MESSAGE((activeOf(group)), ("load: isActive TRUE in the first tick"));
  CHECK_MESSAGE((collideTimeOf(group) == 0.0), ("load: collideTime is the first tick's"));
  run(w->ctx, 0.05, 0.3);
  CHECK_MESSAGE((activeOf(group)), ("load: a still avatar stays in collision"));

  auto moved = createX3DNode("Collision");
  auto box = boxAt({2, 2, 2}, {0, 0, -10});
  addChild(moved, box);
  auto v = makeWorld("FLY", {0, 0, 1.125f}, {moved});
  run(v->ctx, 0.0, 0.2);
  CHECK_MESSAGE((!activeOf(moved)), ("moved: nothing near the avatar yet"));
  v->ctx.postEvent(box.get(), "translation", std::any(SFVec3f{0, 0, 0}));
  // World placements are propagated after the tick's systems run, so the
  // collision is sampled in the next tick.
  v->ctx.tick(0.25);
  v->ctx.tick(0.3);
  CHECK_MESSAGE((activeOf(moved)), ("moved: geometry arriving within avatarSize[0] collides"));
  CHECK_MESSAGE((collideTimeOf(moved) == 0.3), ("moved: collideTime is the tick that samples it"));

  auto container = createX3DNode("Group");
  auto inserted = createX3DNode("Collision");
  addChild(inserted, boxAt({2, 2, 2}, {0, 0, 0}));
  auto u = makeWorld("FLY", {0, 0, 1.125f}, {container});
  u->ctx.tick(0.0);
  CHECK_FALSE(activeOf(inserted));
  u->ctx.postEvent(container.get(), "addChildren", MFNode{inserted});
  u->ctx.tick(0.25);
  u->ctx.tick(0.5);
  CHECK(activeOf(inserted));
  CHECK(collideTimeOf(inserted) > 0.0);
  CHECK(collideTimeOf(inserted) <= 0.5);
}

TEST_CASE("collision: NONE, ANY and EXAMINE detect contact during scene execution") {
  for (const std::string type : {"NONE", "ANY", "EXAMINE"}) {
    CAPTURE(type);
    auto group = createX3DNode("Collision");
    auto wall = boxAt({2, 2, 2}, {0, 0, -10});
    addChild(group, wall);
    auto w = makeWorld(type, {0, 0, 1.125f}, {group});
    auto &ctx = w->ctx;
    ctx.tick(0.0);
    CHECK_FALSE(activeOf(group));

    ctx.postEvent(wall.get(), "translation", SFVec3f{0, 0, 0});
    ctx.tick(0.25);
    ctx.tick(0.5);
    CHECK(activeOf(group));
    CHECK(collideTimeOf(group) == 0.5);
    CHECK(feq(cam(ctx).z, 1.125f));

    ctx.tick(0.75);
    CHECK(activeOf(group));
    CHECK(collideTimeOf(group) == 0.5);
    ctx.postEvent(wall.get(), "translation", SFVec3f{0, 0, -10});
    ctx.tick(1.0);
    ctx.tick(1.25);
    CHECK_FALSE(activeOf(group));
  }
}
