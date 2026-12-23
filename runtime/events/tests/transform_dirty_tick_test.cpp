// transform_dirty_tick_test.cpp — end-to-end: after buildSceneGraph, a ROUTE delivering into
// a Transform's translation during tick() marks it dirty and updates its world
// transform; the consumer pulls the changed-set + world matrix after tick.
#include "X3DExecutionContext.hpp"
#include "DirtyTracker.hpp"
#include "PickSystem.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DDocument.hpp" // out-of-line Scene::addRootNode definition
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <any>
#include <memory>
#include <stdexcept>
#include <utility>
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::addChild;
using x3d::test::feq;
using x3d::test::setF;

TEST_CASE("transform dirty tick: a delivered translation marks the Transform dirty until the next tick") {
  auto root = createX3DNode("Transform");
  auto T = createX3DNode("Transform");
  addChild(root, T);
  Scene scene; scene.addRootNode(root);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);

  // Seed a translation event onto T and tick. (Directly posting the event models
  // what a ROUTE into T.translation delivers during the cascade.)
  ctx.postEvent(T.get(), "translation", std::any(SFVec3f{4, 0, 0}));
  ctx.tick(0.0);

  // Pull: T appears in the changed-set, flagged local + world dirty, and its
  // world transform reflects the new translation.
  bool found = false;
  for (const X3DNode* n : ctx.dirtyTracker().changedNodes())
    if (n == T.get()) found = true;
  CHECK((found));
  CHECK((ctx.dirtyTracker().flags(T.get()) & DirtyLocalTransform));
  CHECK((ctx.dirtyTracker().flags(T.get()) & DirtyWorldTransform));
  auto w = ctx.worldTransform(T.get()).transformPoint({0,0,0});
  CHECK((feq(w.x,4) && feq(w.y,0) && feq(w.z,0)));

  // A second tick with no events clears the prior changed-set.
  ctx.tick(1.0);
  CHECK((ctx.dirtyTracker().changedNodes().empty()));
}

TEST_CASE("transform dirty tick: the tick after one that throws propagates its writes") {
  struct Faulty : System {
    bool fail = false;
    void attach(X3DNode *, X3DExecutionContext &) override {}
    void update(double, X3DExecutionContext &) override {
      if (std::exchange(fail, false)) throw std::runtime_error("host system");
    }
  };
  auto parent = createX3DNode("Transform"), child = createX3DNode("Transform"), shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(createX3DNode("Box")));
  addChild(child, shape);
  addChild(parent, child);
  Scene scene;
  scene.addRootNode(parent);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  auto faulty = std::make_shared<Faulty>();
  ctx.addSystem(faulty);
  ctx.tick(0);
  const Ray ray{{10, 0, 5}, {0, 0, -1}};
  CHECK_FALSE(ctx.pick(ray).hit);

  REQUIRE(ctx.writeField(child.get(), "translation", std::any(SFVec3f{10, 0, 0})) == FieldWriteResult::Ok);
  faulty->fail = true;
  CHECK_THROWS_AS(ctx.tick(1), std::runtime_error);
  CHECK(ctx.pick(ray).hit);
  ctx.tick(2);
  CHECK((ctx.dirtyTracker().flags(child.get()) & DirtyLocalTransform));
  CHECK(feq(ctx.worldTransform(child.get()).transformPoint({0, 0, 0}).x, 10));
  // A later write above it does not bring the old frame back.
  REQUIRE(ctx.writeField(parent.get(), "translation", std::any(SFVec3f{0, 0.5f, 0})) == FieldWriteResult::Ok);
  ctx.tick(3);
  CHECK(ctx.pick(ray).hit);
  CHECK(ctx.collide(ray, 10).hit);
}
