#include "view_dependent_test_detail.hpp"

#include "ViewDependentSystem.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"

#include <algorithm>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::feq;
using x3d::test::setF;
using x3d::test::view_dependent_detail::getF;

TEST_SUITE_BEGIN("view_dependent_sensor_paths");

TEST_CASE("view dependent: simultaneous sensors are evaluated in attachment order") {
  auto first = createX3DNode("ProximitySensor");
  auto second = createX3DNode("ProximitySensor");
  auto third = createX3DNode("ProximitySensor");
  auto viewer = createX3DNode("Viewpoint");
  setF(viewer, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene;
  scene.addRootNode(viewer);
  for (const auto &sensor : {first, second, third}) {
    setF(sensor, "size", std::any(SFVec3f{4, 4, 4}));
    scene.addRootNode(sensor);
  }
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  auto *system = ctx.findSystem<ViewDependentSystem>();
  REQUIRE(system);
  std::vector<X3DNode *> activated;
  system->setSensorHook([&](X3DNode *node, bool active, double now) {
    if (active) {
      activated.push_back(node);
      CHECK(now == 0.0);
    }
  });
  ctx.tick(0.0);
  const std::vector<X3DNode *> expected{first.get(), second.get(), third.get()};
  CHECK(activated == expected);
}

// Context-driven integration: build a scene with an LOD nested under a Transform
// plus a ProximitySensor, then use only the production entry point
// (attachViewDependent) — no manual per-node attach — and assert both nodes are
// serviced after a tick. This proves the production path discovers and attaches
// the system to every view-dependent node via the scene walk.
TEST_CASE("view dependent: production wiring") {
  // ProximitySensor at the origin, big box so the default viewer is inside.
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{100, 100, 100}));
  // LOD nested under a Transform (exercise the recursive walk past a group).
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{10.0f}));
  auto tf = createX3DNode("Transform");
  for (auto &f : tf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*tf, std::any(std::vector<std::shared_ptr<X3DNode>>{lod}));
  auto vp = createX3DNode("Viewpoint"); setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx); // production wiring — no manual attach
  ctx.tick(0.0);
  // ProximitySensor must have entered (load-time, viewer inside box): isActive=TRUE.
  bool psActive = false;
  for (auto &f : ps->fields()) if (f.x3dName == "isActive" && f.get)
    psActive = std::any_cast<bool>(f.get(*ps));
  CHECK((psActive)); // the system was attached and ran the sensor
  // LOD must have announced a level (viewer at origin, dist 0 < 10 -> level 0).
  SFInt32 lvl = -99;
  for (auto &f : lod->fields()) if (f.x3dName == "level_changed" && f.get)
    lvl = std::any_cast<SFInt32>(f.get(*lod));
  CHECK((lvl == 0)); // level_changed fired via the wired system
}

// Inactive Switch branch is treated as removed
TEST_CASE("view dependent: sensor switch branch gating") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{100, 100, 100}));
  auto sw = createX3DNode("Switch");
  setF(sw, "whichChoice", std::any(SFInt32{0}));
  for (auto &f : sw->fields()) if (f.x3dName == "children" && f.set)
    f.set(*sw, std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(sw);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  int exits = 0, enters = 0;
  vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==ps.get()){ if(a) ++enters; else ++exits; } });
  ctx.tick(0.0);
  CHECK((enters == 1));                            // selected child 0 -> active
  setF(sw, "whichChoice", std::any(SFInt32{-1}));  // deselect -> treated as removed
  ctx.tick(1.0);
  CHECK((exits == 1));                             // isActive FALSE + exitTime once
  ctx.tick(2.0);
  CHECK((exits == 1));                             // suppressed while inactive
  setF(sw, "whichChoice", std::any(SFInt32{0}));   // reselect -> re-inserted
  ctx.tick(3.0);
  CHECK((enters == 2));                            // enter fires again
}

// Sensor in an inactive LOD level is treated as removed
TEST_CASE("view dependent: sensor LOD level gating") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{100, 100, 100}));
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{5.0f}));
  auto shape = createX3DNode("Shape");
  for (auto &f : lod->fields()) if (f.x3dName == "children" && f.set)
    f.set(*lod, std::any(std::vector<std::shared_ptr<X3DNode>>{ps, shape}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0})); // dist 0 -> level 0 (ps)
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  bool active = false; int exits = 0;
  vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==ps.get()){ active=a; if(!a) ++exits; } });
  ctx.tick(0.0);
  CHECK((active));                                    // level 0 selected -> ps active
  setF(vp, "position", std::any(SFVec3f{0, 0, 20}));  // dist 20 >= 5 -> level 1
  ctx.tick(1.0);
  CHECK((!active && exits == 1));                     // inactive level -> removed
}

// Removed from the active hierarchy (children rewrite)
TEST_CASE("view dependent: sensor removed from children") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{100, 100, 100}));
  auto grp = createX3DNode("Group");
  for (auto &f : grp->fields()) if (f.x3dName == "children" && f.set)
    f.set(*grp, std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(grp);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  bool active = false; int exits = 0;
  vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==ps.get()){ active=a; if(!a) ++exits; } });
  ctx.tick(0.0);
  CHECK((active));
  for (auto &f : grp->fields()) if (f.x3dName == "children" && f.set)
    f.set(*grp, std::any(std::vector<std::shared_ptr<X3DNode>>{})); // remove sensor
  ctx.tick(1.0);
  CHECK((!active && exits == 1));
}

TEST_CASE("view dependent: pose sensors deliver all four events on removal and reinsertion") {
  auto target = createX3DNode("Transform");
  setF(target, "translation", std::any(SFVec3f{2, 0, 0}));
  auto viewer = createX3DNode("Viewpoint");
  setF(viewer, "position", std::any(SFVec3f{2, 0, 0}));
  SFNode sensor;
  SUBCASE("ProximitySensor") { sensor = createX3DNode("ProximitySensor"); }
  SUBCASE("TransformSensor") {
    sensor = createX3DNode("TransformSensor");
    setF(sensor, "targetObject", std::any(target));
  }
  REQUIRE(sensor);
  setF(sensor, "size", std::any(SFVec3f{10, 10, 10}));
  auto holder = createX3DNode("Transform");
  setF(holder, "translation", std::any(SFVec3f{1, 0, 0}));
  setF(holder, "children", std::any(MFNode{sensor}));
  auto sink = createX3DNode("Transform");
  Scene scene;
  scene.addRootNode(viewer);
  scene.addRootNode(target);
  scene.addRootNode(holder);
  scene.addRootNode(sink);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  ctx.addRoute({sensor.get(), "position_changed"}, {sink.get(), "translation"});
  ctx.addRoute({sensor.get(), "orientation_changed"}, {sink.get(), "rotation"});
  ctx.tick(1.0);
  REQUIRE(getF<SFBool>(sensor, "isActive"));
  const auto position = getF<SFVec3f>(sensor, "position_changed");
  const auto orientation = getF<SFRotation>(sensor, "orientation_changed");
  CHECK(feq(position.x, 1.0f));

  std::vector<std::string> delivered;
  double editTime = 2.0;
  ctx.addFieldWriteListener([&](const X3DExecutionContext::FieldEvent &event) {
    if (event.node != sensor.get()) return;
    CHECK(event.time == editTime);
    delivered.emplace_back(event.field);
  });
  setF(sink, "translation", std::any(SFVec3f{99, 0, 0}));
  setF(sink, "rotation", std::any(SFRotation{0, 1, 0, 1}));
  // Removal and motion in the same timestamp use the last occupied pose.
  ctx.postEvent(holder.get(), "translation", SFVec3f{8, 0, 0});
  ctx.postEvent(viewer.get(), "position", SFVec3f{9, 0, 0});
  ctx.postEvent(target.get(), "translation", SFVec3f{9, 0, 0});
  ctx.postEvent(holder.get(), "removeChildren", std::any(MFNode{sensor}));
  ctx.tick(editTime);
  std::sort(delivered.begin(), delivered.end());
  const std::vector<std::string> exitFields = {"exitTime", "isActive", "orientation_changed", "position_changed"};
  CHECK(delivered == exitFields);
  CHECK_FALSE(getF<SFBool>(sensor, "isActive"));
  CHECK(getF<SFTime>(sensor, "exitTime") == editTime);
  CHECK(getF<SFVec3f>(sink, "translation") == position);
  CHECK(getF<SFRotation>(sink, "rotation") == orientation);

  delivered.clear();
  editTime = 3.0;
  setF(sink, "translation", std::any(SFVec3f{99, 0, 0}));
  setF(sink, "rotation", std::any(SFRotation{0, 1, 0, 1}));
  ctx.postEvent(holder.get(), "addChildren", std::any(MFNode{sensor}));
  ctx.tick(editTime);
  std::sort(delivered.begin(), delivered.end());
  const std::vector<std::string> enterFields = {"enterTime", "isActive", "orientation_changed", "position_changed"};
  CHECK(delivered == enterFields);
  CHECK(getF<SFBool>(sensor, "isActive"));
  CHECK(getF<SFTime>(sensor, "enterTime") == editTime);
  CHECK(getF<SFVec3f>(sink, "translation") == position);
  CHECK(getF<SFRotation>(sink, "rotation") == orientation);
}

TEST_CASE("view dependent: removing an occupied shared sensor placement reports its last pose") {
  auto target = createX3DNode("Transform");
  setF(target, "translation", std::any(SFVec3f{2, 0, 0}));
  auto viewer = createX3DNode("Viewpoint");
  setF(viewer, "position", std::any(SFVec3f{2, 0, 0}));
  SFNode sensor;
  SUBCASE("ProximitySensor") { sensor = createX3DNode("ProximitySensor"); }
  SUBCASE("TransformSensor") {
    sensor = createX3DNode("TransformSensor");
    setF(sensor, "targetObject", std::any(target));
  }
  REQUIRE(sensor);
  setF(sensor, "size", std::any(SFVec3f{4, 4, 4}));
  auto occupied = createX3DNode("Transform");
  setF(occupied, "translation", std::any(SFVec3f{1, 0, 0}));
  setF(occupied, "children", std::any(MFNode{sensor}));
  auto other = createX3DNode("Transform");
  setF(other, "translation", std::any(SFVec3f{11, 0, 0}));
  setF(other, "children", std::any(MFNode{sensor}));
  auto holders = createX3DNode("Group");
  setF(holders, "children", std::any(MFNode{occupied, other}));
  auto sink = createX3DNode("Transform");
  Scene scene;
  for (const auto &root : {viewer, target, holders, sink}) scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  ctx.addRoute({sensor.get(), "position_changed"}, {sink.get(), "translation"});
  ctx.addRoute({sensor.get(), "orientation_changed"}, {sink.get(), "rotation"});
  ctx.tick(1.0);
  REQUIRE(getF<SFBool>(sensor, "isActive"));
  const SFVec3f initialPosition{1, 0, 0};
  CHECK(getF<SFVec3f>(sink, "translation") == initialPosition);
  const auto initialOrientation = getF<SFRotation>(sink, "rotation");

  std::vector<std::string> delivered;
  ctx.addFieldWriteListener([&](const X3DExecutionContext::FieldEvent &event) {
    if (event.node == sensor.get() && event.time == 2.0)
      delivered.emplace_back(event.field);
  });
  setF(sink, "translation", std::any(SFVec3f{99, 0, 0}));
  setF(sink, "rotation", std::any(SFRotation{0, 1, 0, 1}));
  ctx.postEvent(occupied.get(), "translation", SFVec3f{4, 0, 0});
  ctx.postEvent(viewer.get(), "position", SFVec3f{3, 0, 0});
  ctx.postEvent(target.get(), "translation", SFVec3f{3, 0, 0});
  ctx.postEvent(holders.get(), "removeChildren", MFNode{occupied});
  ctx.tick(2.0);
  std::sort(delivered.begin(), delivered.end());
  CHECK(delivered == std::vector<std::string>{"exitTime", "isActive", "orientation_changed", "position_changed"});
  CHECK_FALSE(getF<SFBool>(sensor, "isActive"));
  CHECK(getF<SFTime>(sensor, "exitTime") == 2.0);
  CHECK(getF<SFVec3f>(sink, "translation") == initialPosition);
  CHECK(getF<SFRotation>(sink, "rotation") == initialOrientation);

  ctx.postEvent(viewer.get(), "position", SFVec3f{11, 0, 0});
  ctx.postEvent(target.get(), "translation", SFVec3f{11, 0, 0});
  ctx.tick(3.0);
  CHECK(getF<SFBool>(sensor, "isActive"));
  CHECK(getF<SFVec3f>(sink, "translation") == SFVec3f{0, 0, 0});

  std::size_t newEdges = 0;
  ctx.observe(sensor.get(), "isActive", [&](const auto &) { ++newEdges; });
  ctx.postEvent(holders.get(), "addChildren", MFNode{occupied});
  ctx.postEvent(holders.get(), "removeChildren", MFNode{other});
  ctx.postEvent(viewer.get(), "position", SFVec3f{4, 0, 0});
  ctx.postEvent(target.get(), "translation", SFVec3f{4, 0, 0});
  ctx.tick(4.0);
  CHECK(getF<SFBool>(sensor, "isActive"));
  CHECK(newEdges == 0);
}

static std::shared_ptr<X3DNode> sensorDoublingDag(
    int depth, std::shared_ptr<X3DNode> leaf) {
  for (int i = 0; i < depth; ++i) {
    auto group = createX3DNode("Group");
    setF(group, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{leaf, leaf}));
    leaf = group;
  }
  return leaf;
}

TEST_CASE("view_dependent_sensor_path_walk_is_budgeted") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(sensorDoublingDag(24, ps));
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  CHECK(vds->budgetExceeded());
  CHECK(getF<SFBool>(ps, "isActive"));
}

TEST_CASE("view_dependent_prunes_sensor_free_dag") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  scene.addRootNode(sensorDoublingDag(24, createX3DNode("Group")));
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  CHECK_FALSE(vds->budgetExceeded());
  CHECK(getF<SFBool>(ps, "isActive"));
}

TEST_CASE("view_dependent_rebuilds_sensor_reachability_after_child_change") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4}));
  auto group = createX3DNode("Group");
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(group);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  CHECK_FALSE(getF<SFBool>(ps, "isActive"));
  ctx.postEvent(group.get(), "children",
      std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  ctx.tick(1.0);
  CHECK(getF<SFBool>(ps, "isActive"));
}

TEST_SUITE_END();
