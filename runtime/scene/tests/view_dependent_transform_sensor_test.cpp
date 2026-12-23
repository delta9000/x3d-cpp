#include "view_dependent_test_detail.hpp"

#include "ViewDependentSystem.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DFieldAddress.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"

#include <cmath>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::feq;
using x3d::test::setF;
using x3d::test::view_dependent_detail::getF;

TEST_SUITE_BEGIN("view_dependent_transform_sensor");

// TransformSensor (§22.4.2)
//
// TransformSensor fires enterTime/exitTime when targetObject's bounding box
// intersects a sensor-local box (center + size), and position_changed /
// orientation_changed while the target is inside the box and pose changes —
// both relative to center, in the sensor's local coordinate frame.
//
// (1) Target inside box at load → isActive TRUE + enterTime fired.
TEST_CASE("view dependent: transform sensor enter") {
  auto target = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(target, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{10, 10, 10})); // big box centered on origin
  setF(ts, "center", std::any(SFVec3f{0, 0, 0}));
  setF(ts, "targetObject", std::any(std::static_pointer_cast<X3DNode>(target)));
  auto vp = createX3DNode("Viewpoint"); // default viewer at (0,0,10)
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ts); scene.addRootNode(target);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  bool active = false; double enter = -1;
  vds->setSensorHook([&](X3DNode *n, bool a, double t){ if (n==ts.get()){ active=a; if(a) enter=t; } });
  ctx.tick(2.0);
  CHECK((active && feq((float)enter, 2.0f)));      // entered at t=2
  // EnterTime field should also be set via the cascade.
  SFTime et = getF<SFTime>(ts, "enterTime", SFTime{-1});
  CHECK((feq((float)et, 2.0f)));
}

// X3D 4.1 §22.3.1: a size of -1 -1 -1 is unbounded.
TEST_CASE("view dependent: an unbounded transform sensor holds its target anywhere") {
  auto target = createX3DNode("Shape");
  setF(target, "geometry", std::any(createX3DNode("Box")));
  auto xf = createX3DNode("Transform");
  setF(xf, "children", std::any(MFNode{target}));
  setF(xf, "translation", std::any(SFVec3f{5000, 0, 0}));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{-1, -1, -1}));
  setF(ts, "targetObject", std::any(target));
  Scene scene; scene.addRootNode(ts); scene.addRootNode(xf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  ctx.tick(1.0);
  CHECK(getF<SFBool>(ts, "isActive"));
  CHECK(getF<SFVec3f>(ts, "position_changed").x == doctest::Approx(5000));
}

// (2) Target leaves box → isActive FALSE + exitTime fired.
TEST_CASE("view dependent: transform sensor exit") {
  auto target = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(target, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  // Wrap target in a Transform so we can move it out of the sensor box.
  auto xf = createX3DNode("Transform");
  for (auto &f : xf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*xf, std::any(std::vector<std::shared_ptr<X3DNode>>{target}));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{2, 2, 2}));   // small sensor box at origin
  setF(ts, "center", std::any(SFVec3f{0, 0, 0}));
  setF(ts, "targetObject", std::any(std::static_pointer_cast<X3DNode>(target)));
  setF(xf, "translation", std::any(SFVec3f{0, 0, 0})); // inside initially
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ts); scene.addRootNode(xf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  bool active = true; double exit = -1;
  vds->setSensorHook([&](X3DNode *n, bool a, double t){ if (n==ts.get()){ active=a; if(!a) exit=t; } });
  ctx.tick(0.0); CHECK((active));                  // entered
  // setF (direct write, no dirty tracking) — worldTransformAny reads via
  // TransformSystem::localMatrix which reads current field values, so this is
  // picked up immediately even though TransformSystem's worldTransform cache
  // stays stale until the next tick's propagate.
  setF(xf, "translation", std::any(SFVec3f{100, 0, 0}));
  ctx.tick(1.0);
  CHECK((!active && feq((float)exit, 1.0f)));      // exited at t=1
}

// (3) Target inside box at a known translation → position_changed emitted in
// the sensor's local frame, relative to center. We put the sensor at origin
// (size covers), the target at translation (3, 0, 0) via a parent Transform.
// Expected position_changed ≈ (3, 0, 0).
TEST_CASE("view dependent: transform sensor position changed") {
  auto target = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(target, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto xf = createX3DNode("Transform");
  setF(xf, "translation", std::any(SFVec3f{3, 0, 0}));
  for (auto &f : xf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*xf, std::any(std::vector<std::shared_ptr<X3DNode>>{target}));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{10, 10, 10}));
  setF(ts, "center", std::any(SFVec3f{0, 0, 0}));
  setF(ts, "targetObject", std::any(std::static_pointer_cast<X3DNode>(target)));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ts); scene.addRootNode(xf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  SFVec3f pc = getF<SFVec3f>(ts, "position_changed", SFVec3f{99, 99, 99});
  // Target Shape's world AABB center is at (3, 0, 0); sensor frame is identity,
  // center is (0,0,0), so position_changed (relative) ≈ (3, 0, 0).
  CHECK((feq(pc.x, 3.0f) && feq(pc.y, 0.0f) && feq(pc.z, 0.0f)));
}

// (4) Change-gate: a no-movement tick must not re-fire position_changed.
// Routing to a Transform.translation sink; after a no-move tick the sentinel
// must survive (no spurious event).
TEST_CASE("view dependent: transform sensor change gate") {
  auto target = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(target, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto xf = createX3DNode("Transform");
  setF(xf, "translation", std::any(SFVec3f{0, 0, 0}));
  for (auto &f : xf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*xf, std::any(std::vector<std::shared_ptr<X3DNode>>{target}));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{10, 10, 10}));
  setF(ts, "targetObject", std::any(std::static_pointer_cast<X3DNode>(target)));
  auto sink = createX3DNode("Transform");
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ts); scene.addRootNode(xf); scene.addRootNode(sink);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  ctx.addRoute(FieldAddress{ts.get(), "position_changed"}, FieldAddress{sink.get(), "translation"});
  ctx.tick(1.0);                                  // first emit: position_changed fires
  setF(sink, "translation", std::any(SFVec3f{99, 99, 99})); // sentinel
  ctx.tick(2.0);                                  // target did not move -> no re-emit
  SFVec3f tr = getF<SFVec3f>(sink, "translation");
  CHECK((feq(tr.x, 99) && feq(tr.y, 99) && feq(tr.z, 99)));
}

// (5) Disable while active fires exit.
TEST_CASE("view dependent: transform sensor disable fires exit") {
  auto target = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(target, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{10, 10, 10}));
  setF(ts, "targetObject", std::any(std::static_pointer_cast<X3DNode>(target)));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ts); scene.addRootNode(target);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  bool sawExit = false;
  vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==ts.get() && !a) sawExit = true; });
  ctx.tick(0.0);                                  // target inside -> active
  setF(ts, "enabled", std::any(SFBool{false}));
  ctx.tick(1.0);                                  // disable -> exit
  CHECK((sawExit));
}

// (6) Null targetObject → inactive (degenerate; no enter).
TEST_CASE("view dependent: transform sensor null target") {
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{10, 10, 10}));
  // no targetObject set
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ts);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  bool active = false;        // sensor hook fires only on CHANGE (default off -> off)
  bool wasCalled = false;
  vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==ts.get()){ active=a; wasCalled=true; } });
  ctx.tick(0.0);
  CHECK((!active));            // never active
  CHECK((!wasCalled));         // no edge event fired for null target
}

static SFRotation transformSensorRotation(SFVec3f scale, SFRotation rotation) {
  auto target = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(target, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto xf = createX3DNode("Transform");
  setF(xf, "scale", std::any(scale));
  setF(xf, "rotation", std::any(rotation));
  for (auto &f : xf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*xf, std::any(std::vector<std::shared_ptr<X3DNode>>{target}));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{10, 10, 10}));
  setF(ts, "targetObject", std::any(std::static_pointer_cast<X3DNode>(target)));
  Scene scene;
  scene.addRootNode(createX3DNode("Viewpoint")); scene.addRootNode(ts); scene.addRootNode(xf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  return getF<SFRotation>(ts, "orientation_changed", SFRotation{});
}

// The sensor box is in the sensor's local frame (§22.4.2), so a scaled parent
// scales it: size 2 under scale 2 covers world x in [-2, 2] and contains a
// small target at x = 1.5.
TEST_CASE("view dependent: transform sensor box scales with parent") {
  auto box = createX3DNode("Box");
  setF(box, "size", std::any(SFVec3f{0.1f, 0.1f, 0.1f}));
  auto target = createX3DNode("Shape");
  setF(target, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto targetXf = createX3DNode("Transform");
  setF(targetXf, "translation", std::any(SFVec3f{1.5f, 0, 0}));
  for (auto &f : targetXf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*targetXf, std::any(std::vector<std::shared_ptr<X3DNode>>{target}));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{2, 2, 2}));
  setF(ts, "targetObject", std::any(std::static_pointer_cast<X3DNode>(target)));
  auto sensorXf = createX3DNode("Transform");
  setF(sensorXf, "scale", std::any(SFVec3f{2, 2, 2}));
  for (auto &f : sensorXf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*sensorXf, std::any(std::vector<std::shared_ptr<X3DNode>>{ts}));
  Scene scene; scene.addRootNode(createX3DNode("Viewpoint"));
  scene.addRootNode(sensorXf); scene.addRootNode(targetXf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  bool active = false;
  vds->setSensorHook([&](X3DNode *n, bool a, double) { if (n == ts.get()) active = a; });
  ctx.tick(1.0);
  CHECK(active);
}

TEST_CASE("view dependent: transform sensor uses the union of active instances") {
  auto target = createX3DNode("Transform");
  setF(target, "translation", std::any(SFVec3f{11, 0, 0}));
  auto sensor = createX3DNode("TransformSensor");
  setF(sensor, "size", std::any(SFVec3f{4, 4, 4}));
  setF(sensor, "targetObject", std::any(target));
  auto first = createX3DNode("Transform");
  setF(first, "children", std::any(MFNode{sensor}));
  auto second = createX3DNode("Transform");
  setF(second, "translation", std::any(SFVec3f{10, 0, 0}));
  setF(second, "rotation", std::any(SFRotation{0, 0, 1, 1.57079632679f}));
  setF(second, "children", std::any(MFNode{sensor}));
  auto choice = createX3DNode("Switch");
  setF(choice, "whichChoice", std::any(SFInt32{0}));
  setF(choice, "children", std::any(MFNode{second}));
  Scene scene;
  scene.addRootNode(first);
  scene.addRootNode(choice);
  scene.addRootNode(target);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);

  ctx.tick(1.0);
  CHECK(getF<SFBool>(sensor, "isActive"));
  CHECK(getF<SFTime>(sensor, "enterTime") == 1.0);
  const auto position = getF<SFVec3f>(sensor, "position_changed");
  CHECK(feq(position.x, 0.0f));
  CHECK(feq(position.y, -1.0f));
  const auto orientation = getF<SFRotation>(sensor, "orientation_changed");
  CHECK(feq(orientation.z * orientation.angle, -1.57079632679f));

  ctx.postEvent(choice.get(), "whichChoice", std::any(SFInt32{-1}));
  ctx.tick(2.0);
  CHECK_FALSE(getF<SFBool>(sensor, "isActive"));
  CHECK(getF<SFTime>(sensor, "exitTime") == 2.0);

  ctx.postEvent(target.get(), "translation", std::any(SFVec3f{1, 0, 0}));
  ctx.tick(3.0);
  CHECK(getF<SFBool>(sensor, "isActive"));
  CHECK(getF<SFTime>(sensor, "enterTime") == 3.0);
  CHECK(feq(getF<SFVec3f>(sensor, "position_changed").x, 1.0f));
}

TEST_CASE("view dependent: nested transform sensors track a shared target independently") {
  auto target = createX3DNode("Transform");
  auto outer = createX3DNode("TransformSensor");
  auto inner = createX3DNode("TransformSensor");
  for (const auto &sensor : {outer, inner}) {
    setF(sensor, "targetObject", std::any(target));
    setF(sensor, "size", std::any(SFVec3f{10, 10, 10}));
  }
  auto parent = createX3DNode("Group");
  auto frame = createX3DNode("Transform");
  setF(frame, "translation", std::any(SFVec3f{1, 0, 0}));
  setF(frame, "children", std::any(MFNode{inner}));
  setF(parent, "children", std::any(MFNode{outer, frame}));
  Scene scene;
  scene.addRootNode(target);
  scene.addRootNode(parent);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  ctx.tick(1.0);
  REQUIRE(getF<SFBool>(outer, "isActive"));
  REQUIRE(getF<SFBool>(inner, "isActive"));

  unsigned outerPoses = 0, innerPoses = 0;
  ctx.observe(outer.get(), "position_changed", [&](const auto &) { ++outerPoses; });
  ctx.observe(inner.get(), "position_changed", [&](const auto &) { ++innerPoses; });
  ctx.postEvent(target.get(), "translation", std::any(SFVec3f{2, 0, 0}));
  ctx.tick(2.0);
  CHECK(outerPoses == 1);
  CHECK(innerPoses == 1);
  CHECK(feq(getF<SFVec3f>(outer, "position_changed").x, 2.0f));
  CHECK(feq(getF<SFVec3f>(inner, "position_changed").x, 1.0f));

  ctx.postEvent(inner.get(), "enabled", std::any(SFBool{false}));
  ctx.tick(3.0);
  CHECK(getF<SFBool>(outer, "isActive"));
  CHECK_FALSE(getF<SFBool>(inner, "isActive"));
  ctx.postEvent(target.get(), "translation", std::any(SFVec3f{3, 0, 0}));
  ctx.tick(4.0);
  CHECK(outerPoses == 2);
  CHECK(innerPoses == 1);
}

TEST_CASE("view dependent: transform sensor scale rotation") {
  const SFRotation rx{1, 0, 0, 1.57079632679f};
  const auto uniform = transformSensorRotation({3, 3, 3}, rx);
  CHECK((feq(uniform.x, 1) && feq(uniform.y, 0) && feq(uniform.z, 0)));
  CHECK((feq(uniform.angle, 1.5708f)));
  const auto nonuniform = transformSensorRotation({2, 1, 0.5f}, rx);
  CHECK((std::isfinite(nonuniform.x) && std::isfinite(nonuniform.y) && std::isfinite(nonuniform.z) && std::isfinite(nonuniform.angle)));
  CHECK((feq(nonuniform.x, 1) && feq(nonuniform.y, 0) && feq(nonuniform.z, 0)));
  CHECK((feq(nonuniform.angle, 1.5708f)));
  const auto zero = transformSensorRotation({0, 0, 0}, rx);
  CHECK((std::isfinite(zero.x) && std::isfinite(zero.y) && std::isfinite(zero.z) && std::isfinite(zero.angle)));
}

TEST_CASE("view dependent: TransformSensor target inputs accept only shapes and groups") {
  auto sensor = createX3DNode("TransformSensor");
  auto group = createX3DNode("Transform");
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  auto invalid = createX3DNode("WorldInfo");
  setF(shape, "geometry", std::any(SFNode{box}));
  setF(sensor, "size", std::any(SFVec3f{4, 4, 4}));
  Scene scene;
  for (const auto &root : {sensor, group, shape, invalid}) scene.addRootNode(root);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  CHECK(ctx.postEvent(sensor.get(), "set_targetObject", SFNode{shape}) == FieldWriteResult::Ok);
  ctx.tick(0);
  CHECK(getF<SFNode>(sensor, "targetObject") == shape);
  CHECK(getF<SFBool>(sensor, "isActive"));
  CHECK(ctx.writeField(sensor.get(), "targetObject", SFNode{group}) == FieldWriteResult::Ok);
  CHECK(ctx.postEvent(sensor.get(), "targetObject", SFNode{invalid}) == FieldWriteResult::Filtered);
  CHECK(ctx.writeField(sensor.get(), "targetObject", SFNode{invalid}) == FieldWriteResult::Filtered);

  ctx.addRoute({shape.get(), "geometry_changed"}, {sensor.get(), "set_targetObject"});
  CHECK(ctx.postEvent(shape.get(), "geometry", SFNode{box}) == FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(getF<SFNode>(sensor, "targetObject") == group);
  CHECK(ctx.postEvent(sensor.get(), "targetObject", SFNode{}) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK_FALSE(getF<SFBool>(sensor, "isActive"));
}

TEST_CASE("view dependent: disabling an active TransformSensor sends exitTime") {
  auto target = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(target, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto ts = createX3DNode("TransformSensor");
  setF(ts, "size", std::any(SFVec3f{10, 10, 10}));
  setF(ts, "targetObject", std::any(std::static_pointer_cast<X3DNode>(target)));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ts); scene.addRootNode(target);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ts.get(), ctx); ctx.addSystem(vds);
  ctx.tick(1.0);
  REQUIRE(getF<SFBool>(ts, "isActive", SFBool{false}));
  ctx.postEvent(ts.get(), "enabled", std::any(SFBool{false}));
  ctx.tick(2.0);
  CHECK_FALSE(getF<SFBool>(ts, "isActive", SFBool{true}));
  CHECK(getF<SFTime>(ts, "exitTime", SFTime{-1}) == 2.0);
}

TEST_SUITE_END();
