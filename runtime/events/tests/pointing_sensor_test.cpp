#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
// Pointing-device outputs and coordinate frames (§20.4.4, §20.2.1, §20.2.3).

#include "PointingSensorSystem.hpp"
#include "X3DDocument.hpp" // inline Scene::addRootNode
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/Layer.hpp"
#include "x3d/nodes/LayerSet.hpp"
#include "x3d/nodes/PlaneSensor.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/SphereSensor.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/TextureCoordinate.hpp"
#include "x3d/nodes/TextureCoordinate4D.hpp"
#include "x3d/nodes/TouchSensor.hpp"
#include "x3d/nodes/GeoTouchSensor.hpp"
#include "x3d/nodes/GeoOrigin.hpp"
#include "GeoNodes.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::setF;
using x3d::test::addChild;

namespace {
bool feq(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }

// Reflection field setter / child-append helpers (mirror m2d_tick_test).

std::shared_ptr<X3DNode> boxShape(SFVec3f size = {2, 2, 2}) {
  auto shape = std::make_shared<Shape>();
  auto box = std::make_shared<Box>();
  setF(box, "size", std::any(size));
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(box)));
  return shape;
}

// A context wired with the PointingSensorSystem over a built scene.
struct Rig {
  X3DExecutionContext ctx;
  std::shared_ptr<PointingSensorSystem> sys =
      std::make_shared<PointingSensorSystem>();
  void build(Scene &scene) {
    ctx.buildSceneGraph(scene);
    ctx.addSystem(sys);
  }
};

// Drive a ray straight down -Z from z=10 toward the origin.
Ray downZ() { return Ray{{0, 0, 10}, {0, 0, -1}}; }

TEST_CASE("pointing sensor: geo touch") {
  auto origin = std::make_shared<GeoOrigin>();
  origin->setGeoSystemUnchecked(MFString{"GC"});
  origin->setGeoCoords(SFVec3d{6378137, 0, 0});
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<GeoTouchSensor>();
  sensor->setGeoOriginUnchecked(origin);
  addChild(group, sensor);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);
  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  r.ctx.setPointerButton(true);
  r.ctx.tick(1.5);
  CHECK_MESSAGE((sensor->getIsActive()), ("GeoTouchSensor activates on box pick"));
  r.ctx.setPointerButton(false);
  r.ctx.tick(2.0);
  CHECK_MESSAGE((!sensor->getIsActive() && sensor->getTouchTime() == 2.0), ("GeoTouchSensor emits touchTime on release"));
  SFVec3d expected;
  CHECK_MESSAGE((geo::fromWorld(*sensor, SFVec3f{0, 0, 1}, expected, r.ctx.geoProjection())), ("geo hit converts"));
  const auto actual = sensor->getHitGeoCoord_changed();
  CHECK_MESSAGE((std::fabs(actual.x - expected.x) < 1e-6 &&
        std::fabs(actual.y - expected.y) < 1e-6 &&
        std::fabs(actual.z - expected.z) < 1e-3), ("GeoTouchSensor hitGeoCoord matches picked box face"));
}

// ADR-0053: under a translated parent the geographic hit is the geo form of
// the sensor-local hit point (the frame hitPoint_changed uses), not of the raw
// world point.
TEST_CASE("pointing sensor: geo touch under transform") {
  auto origin = std::make_shared<GeoOrigin>();
  origin->setGeoSystemUnchecked(MFString{"GC"});
  origin->setGeoCoords(SFVec3d{6378137, 0, 0});
  auto xf = std::make_shared<Transform>();
  xf->setTranslation(SFVec3f{5, 0, 0});
  auto sensor = std::make_shared<GeoTouchSensor>();
  sensor->setGeoOriginUnchecked(origin);
  addChild(xf, sensor);
  addChild(xf, boxShape());
  Scene scene; scene.addRootNode(xf);
  Rig r; r.build(scene);
  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(Ray{{5, 0, 10}, {0, 0, -1}});
  r.ctx.tick(1.0);
  SFVec3d expected;
  CHECK_MESSAGE((geo::fromWorld(*sensor, SFVec3f{0, 0, 1}, expected, r.ctx.geoProjection())), ("local geo hit converts"));
  const auto actual = sensor->getHitGeoCoord_changed();
  CHECK_MESSAGE((std::fabs(actual.x - expected.x) < 1e-6 && std::fabs(actual.y - expected.y) < 1e-6 &&
            std::fabs(actual.z - expected.z) < 1e-3), ("GeoTouchSensor hitGeoCoord uses the sensor-local hit under a Transform"));
}
// (1) isOver enter/leave + no-event-when-unchanged.
TEST_CASE("pointing sensor: is over and no event when unchanged") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<TouchSensor>();
  auto shape = boxShape();
  addChild(group, sensor);
  addChild(group, shape);
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);

  // Pointer present + over the box.
  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensor->getIsOver() == true), ("(1) isOver TRUE when ray hits the box"));

  // Unchanged pointer next tick: isOver stays `TRUE` (and nothing re-fires; we
  // can only observe the state here — it must remain consistent).
  r.ctx.tick(2.0);
  CHECK_MESSAGE((sensor->getIsOver() == true), ("(1) isOver stays TRUE, no spurious flip"));

  // Move the ray off the box → isOver `FALSE`.
  r.ctx.setPointer(Ray{{100, 0, 10}, {0, 0, -1}});
  r.ctx.tick(3.0);
  CHECK_MESSAGE((sensor->getIsOver() == false), ("(1) isOver FALSE when ray leaves the box"));
}
// (2) resolution = lowest sensor on the path (nested sensors).
//     outer Group[sensorOuter, inner Group[sensorInner, box]]
TEST_CASE("pointing sensor: lowest sensor wins") {
  auto outer = std::make_shared<Group>();
  auto sensorOuter = std::make_shared<TouchSensor>();
  auto inner = std::make_shared<Group>();
  auto sensorInner = std::make_shared<TouchSensor>();
  auto shape = boxShape();
  addChild(inner, sensorInner);
  addChild(inner, shape);
  addChild(outer, sensorOuter);
  addChild(outer, inner);
  Scene scene; scene.addRootNode(outer);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensorInner->getIsOver() == true), ("(2) lowest (inner) sensor resolves"));
  CHECK_MESSAGE((sensorOuter->getIsOver() == false), ("(2) outer sensor gets nothing"));
}
// A sensor among the scene's root nodes watches the other root nodes (§35.4.2:
// they are the content of layer 0).
TEST_CASE("pointing sensor: sensor at the scene root") {
  auto sensor = std::make_shared<TouchSensor>();
  Scene scene;
  scene.addRootNode(sensor);
  scene.addRootNode(boxShape());
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK(sensor->getIsOver() == true);
}
// Layer content is not beside the root nodes.
TEST_CASE("pointing sensor: root sensor ignores geometry in a Layer") {
  auto rootSensor = std::make_shared<TouchSensor>();
  auto layerSensor = std::make_shared<TouchSensor>();
  auto layer = std::make_shared<Layer>();
  addChild(layer, boxShape());
  auto set = std::make_shared<LayerSet>();
  set->setLayers({layer});
  set->setOrder({0, 1});
  Scene scene;
  scene.addRootNode(rootSensor);
  scene.addRootNode(set);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  const auto pick = r.ctx.pickPointer();
  REQUIRE(pick.hit);
  CHECK(resolvePointingSensors(r.ctx, pick).empty());
  r.ctx.tick(1.0);
  CHECK(rootSensor->getIsOver() == false);

  addChild(layer, layerSensor);
  const auto sensors = resolvePointingSensors(r.ctx, pick);
  REQUIRE(sensors.size() == 1);
  CHECK(sensors[0] == layerSensor.get());
}
// The root nodes of an inlined scene are beside each other too.
TEST_CASE("pointing sensor: sensor at the root of an inlined scene") {
  auto mount = std::make_shared<Inline>();
  auto sensor = std::make_shared<TouchSensor>();
  Scene scene;
  scene.addRootNode(mount);
  scene.expandedInlineScenes[mount] = std::make_shared<Scene>();
  auto &inner = *scene.expandedInlineScenes[mount];
  inner.addRootNode(sensor);
  inner.addRootNode(boxShape());
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK(sensor->getIsOver() == true);
}
// (3) nearest geometry's sensor wins (two boxes at different depths).
//     groupNear[sensorNear, boxNear@z=1]  groupFar[sensorFar, boxFar@z=-5]
TEST_CASE("pointing sensor: nearest geometry") {
  auto root = std::make_shared<Group>();
  // near
  auto gNear = std::make_shared<Group>();
  auto sNear = std::make_shared<TouchSensor>();
  auto tNear = std::make_shared<Transform>();
  setF(tNear, "translation", std::any(SFVec3f{0, 0, 2})); // box surface ~z=3
  addChild(tNear, boxShape());
  addChild(gNear, sNear);
  addChild(gNear, tNear);
  // far
  auto gFar = std::make_shared<Group>();
  auto sFar = std::make_shared<TouchSensor>();
  auto tFar = std::make_shared<Transform>();
  setF(tFar, "translation", std::any(SFVec3f{0, 0, -5}));
  addChild(tFar, boxShape());
  addChild(gFar, sFar);
  addChild(gFar, tFar);
  addChild(root, gNear);
  addChild(root, gFar);
  Scene scene; scene.addRootNode(root);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sNear->getIsOver() == true), ("(3) nearer geometry's sensor resolves"));
  CHECK_MESSAGE((sFar->getIsOver() == false), ("(3) farther sensor gets nothing"));
}
// (4) hitPoint/hitNormal in the sensor frame under a translated Transform.
//     Transform(translation (5,0,0)) > Group[sensor, box]. World hit at
//     (5,0,1) on the +Z face → sensor-local (0,0,1); normal world +Z → +Z.
TEST_CASE("pointing sensor: hit in sensor frame translated") {
  auto xform = std::make_shared<Transform>();
  setF(xform, "translation", std::any(SFVec3f{5, 0, 0}));
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<TouchSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  addChild(xform, group);
  Scene scene; scene.addRootNode(xform);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(Ray{{5, 0, 10}, {0, 0, -1}}); // straight at the moved box
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensor->getIsOver() == true), ("(4) over the translated box"));
  SFVec3f hp = sensor->getHitPoint_changed();
  CHECK_MESSAGE((feq(hp.x, 0) && feq(hp.y, 0) && feq(hp.z, 1)), ("(4) hitPoint in sensor frame == (0,0,1)"));
  SFVec3f hn = sensor->getHitNormal_changed();
  CHECK_MESSAGE((feq(hn.x, 0) && feq(hn.y, 0) && feq(hn.z, 1)), ("(4) hitNormal in sensor frame == (0,0,1)"));
}
// (4) rotated Transform: 90° about +Y. World +Z face normal rotates so that,
//     pulled back into the sensor frame, hitNormal is again the box-local +Z.
//     A ray from +X hits the rotated box's face that points toward +X in world.
TEST_CASE("pointing sensor: hit in sensor frame rotated") {
  auto xform = std::make_shared<Transform>();
  // 90° about Y: box-local +Z maps to world +X.
  setF(xform, "rotation", std::any(SFRotation{0, 1, 0, 1.57079632679f}));
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<TouchSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  addChild(xform, group);
  Scene scene; scene.addRootNode(xform);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  // Ray from +X toward -X hits the face whose world-normal is +X.
  r.ctx.setPointer(Ray{{10, 0, 0}, {-1, 0, 0}});
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensor->getIsOver() == true), ("(4r) over the rotated box"));
  // World hit point (1,0,0); pulled back through the 90°-Y rotation → local
  // box +Z face: (0,0,1).
  SFVec3f hp = sensor->getHitPoint_changed();
  CHECK_MESSAGE((feq(hp.x, 0) && feq(hp.y, 0) && feq(hp.z, 1)), ("(4r) hitPoint in rotated sensor frame == (0,0,1)"));
  SFVec3f hn = sensor->getHitNormal_changed();
  CHECK_MESSAGE((feq(hn.x, 0) && feq(hn.y, 0) && feq(hn.z, 1)), ("(4r) hitNormal in rotated sensor frame == box-local +Z"));
}
// (4b) hitTexCoord — PRIMITIVE (Box §13.3.1) and invariance under the sensor
//      transform. Box +Z face center → texcoord (0.5,0.5).
TEST_CASE("pointing sensor: hit tex coord primitive invariant") {
  auto makeScene = [](SFVec3f tr) {
    auto xform = std::make_shared<Transform>();
    setF(xform, "translation", std::any(tr));
    auto group = std::make_shared<Group>();
    auto sensor = std::make_shared<TouchSensor>();
    addChild(group, sensor);
    addChild(group, boxShape());
    addChild(xform, group);
    return std::make_pair(xform, sensor);
  };
  // Untransformed.
  {
    auto [xform, sensor] = makeScene({0, 0, 0});
    Scene scene; scene.addRootNode(xform);
    Rig r; r.build(scene);
    r.ctx.setPointerPresent(true);
    r.ctx.setPointer(downZ());
    r.ctx.tick(1.0);
    SFVec2f tc = sensor->getHitTexCoord_changed();
    CHECK_MESSAGE((feq(tc.x, 0.5f) && feq(tc.y, 0.5f)), ("(4b) Box +Z face center texcoord == (0.5,0.5)"));
  }
  // Translated — texcoord is a surface attribute, must be identical.
  {
    auto [xform, sensor] = makeScene({5, 0, 0});
    Scene scene; scene.addRootNode(xform);
    Rig r; r.build(scene);
    r.ctx.setPointerPresent(true);
    r.ctx.setPointer(Ray{{5, 0, 10}, {0, 0, -1}});
    r.ctx.tick(1.0);
    SFVec2f tc = sensor->getHitTexCoord_changed();
    CHECK_MESSAGE((feq(tc.x, 0.5f) && feq(tc.y, 0.5f)), ("(4b) Box texcoord invariant under sensor transform"));
  }
}
// (4b) hitTexCoord — MESH (barycentric). A single quad in the z=0 plane spanning
//      x,y in [-1,1] with texcoords mapping the unit square. A ray down -Z at
//      the quad center hits texcoord (0.5,0.5).
TEST_CASE("pointing sensor: hit tex coord mesh barycentric") {
  auto ifs = std::make_shared<IndexedFaceSet>();
  auto coord = std::make_shared<Coordinate>();
  setF(coord, "point",
       std::any(std::vector<SFVec3f>{
           {-1, -1, 0}, {1, -1, 0}, {1, 1, 0}, {-1, 1, 0}}));
  auto tcn = std::make_shared<TextureCoordinate>();
  setF(tcn, "point",
       std::any(std::vector<SFVec2f>{{0, 0}, {1, 0}, {1, 1}, {0, 1}}));
  setF(ifs, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(ifs, "texCoord", std::any(std::shared_ptr<X3DNode>(tcn)));
  setF(ifs, "coordIndex", std::any(std::vector<int>{0, 1, 2, 3, -1}));
  auto shape = std::make_shared<Shape>();
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(ifs)));

  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<TouchSensor>();
  addChild(group, sensor);
  addChild(group, shape);
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(Ray{{0, 0, 10}, {0, 0, -1}}); // center of the quad
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensor->getIsOver() == true), ("(4b-mesh) over the quad"));
  SFVec2f tc = sensor->getHitTexCoord_changed();
  CHECK_MESSAGE((feq(tc.x, 0.5f, 1e-2f) && feq(tc.y, 0.5f, 1e-2f)), ("(4b-mesh) barycentric texcoord at quad center == (0.5,0.5)"));

  // §33.4.5: the same corners with the fourth components 1, 1, 3, 1. Halfway
  // along the diagonal the coordinate is (0 + 3) / (1 + 3).
  auto projected = std::make_shared<TextureCoordinate4D>();
  setF(projected, "point",
       std::any(std::vector<SFVec4f>{{0, 0, 0, 1}, {1, 0, 0, 1}, {3, 3, 0, 3}, {0, 1, 0, 1}}));
  setF(ifs, "texCoord", std::any(std::shared_ptr<X3DNode>(projected)));
  Rig r2; r2.build(scene);
  r2.ctx.setPointerPresent(true);
  r2.ctx.setPointer(Ray{{0, 0, 10}, {0, 0, -1}});
  r2.ctx.tick(1.0);
  tc = sensor->getHitTexCoord_changed();
  CHECK(feq(tc.x, 0.75f));
  CHECK(feq(tc.y, 0.75f));
}
// (5) isActive + touchTime click. Down-over→up-over ⇒ touchTime==now;
//     up-after-leave ⇒ no touchTime.
TEST_CASE("pointing sensor: is active touch time") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<TouchSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensor->getIsActive() == false), ("(5) not active before button"));

  // Button down while over → isActive `TRUE`.
  r.ctx.setPointerButton(true);
  r.ctx.tick(2.0);
  CHECK_MESSAGE((sensor->getIsActive() == true), ("(5) isActive TRUE on button-down over"));

  // Button up still over → isActive `FALSE` + touchTime == now.
  r.ctx.setPointerButton(false);
  r.ctx.tick(3.0);
  CHECK_MESSAGE((sensor->getIsActive() == false), ("(5) isActive FALSE on button-up"));
  CHECK_MESSAGE((std::fabs(sensor->getTouchTime() - 3.0) < 1e-9), ("(5) touchTime == now on up-while-over"));

  // Second click that releases after leaving → no touchTime update.
  double before = sensor->getTouchTime();
  r.ctx.setPointer(downZ());
  r.ctx.setPointerButton(true);
  r.ctx.tick(4.0); // grab begins, over
  CHECK_MESSAGE((sensor->getIsActive() == true), ("(5) second grab started"));
  r.ctx.setPointer(Ray{{100, 0, 10}, {0, 0, -1}}); // leave
  r.ctx.tick(5.0); // still grabbed, no longer over
  r.ctx.setPointerButton(false);
  r.ctx.tick(6.0); // release after leaving
  CHECK_MESSAGE((sensor->getIsActive() == false), ("(5) isActive FALSE after up-off"));
  CHECK_MESSAGE((std::fabs(sensor->getTouchTime() - before) < 1e-9), ("(5) NO touchTime when released off the geometry"));
}
//  enabled=`FALSE` during an active drag: the grabbed sensor must stop
//        tracking and deactivate (isActive `FALSE`), not keep emitting.
TEST_CASE("pointing sensor: drag enabled false mid drag") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<PlaneSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.setPointerButton(true);
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensor->getIsActive() == true), ("(ds2) drag active on button-down over"));

  // Disable the sensor mid-drag, then move the pointer (the system is
  // pointer-event-driven). On that next motion the grabbed-but-disabled sensor
  // must deactivate instead of emitting drag output.
  sensor->setEnabled(false);
  r.ctx.setPointer(Ray{{0, 1, 10}, {0, 0, -1}});
  r.ctx.tick(2.0);
  CHECK_MESSAGE((sensor->getIsActive() == false), ("(ds2) enabled=FALSE mid-drag deactivates the grabbed sensor on next motion"));
}
// (6) grab exclusivity. During an active drag, moving onto a second sensor's
//     geometry must emit no events to the second sensor.
TEST_CASE("pointing sensor: grab exclusivity") {
  auto root = std::make_shared<Group>();
  auto gA = std::make_shared<Group>();
  auto sA = std::make_shared<TouchSensor>();
  addChild(gA, sA);
  addChild(gA, boxShape()); // at origin, surface z=1
  auto gB = std::make_shared<Group>();
  auto sB = std::make_shared<TouchSensor>();
  auto tB = std::make_shared<Transform>();
  setF(tB, "translation", std::any(SFVec3f{20, 0, 0}));
  addChild(tB, boxShape());
  addChild(gB, sB);
  addChild(gB, tB);
  addChild(root, gA);
  addChild(root, gB);
  Scene scene; scene.addRootNode(root);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ()); // over A
  r.ctx.tick(1.0);
  r.ctx.setPointerButton(true);
  r.ctx.tick(2.0); // grab A
  CHECK_MESSAGE((sA->getIsActive() == true), ("(6) sensor A grabbed"));

  // Move onto B's geometry while grabbed: B must receive nothing.
  r.ctx.setPointer(Ray{{20, 0, 10}, {0, 0, -1}});
  r.ctx.tick(3.0);
  CHECK_MESSAGE((sB->getIsOver() == false), ("(6) B gets no isOver during A's grab"));
  CHECK_MESSAGE((sB->getIsActive() == false), ("(6) B never activates during A's grab"));
  CHECK_MESSAGE((sA->getIsActive() == true), ("(6) A still owns the grab"));
}
// (7) enabled=`FALSE`: disabled sensor produces nothing; next-lowest enabled
//     sensor resolves instead. inner sensor disabled → outer resolves.
TEST_CASE("pointing sensor: disabled sensor skipped") {
  auto outer = std::make_shared<Group>();
  auto sensorOuter = std::make_shared<TouchSensor>();
  auto inner = std::make_shared<Group>();
  auto sensorInner = std::make_shared<TouchSensor>();
  sensorInner->setEnabled(false); // disabled → skipped
  addChild(inner, sensorInner);
  addChild(inner, boxShape());
  addChild(outer, sensorOuter);
  addChild(outer, inner);
  Scene scene; scene.addRootNode(outer);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensorInner->getIsOver() == false), ("(7) disabled inner gets nothing"));
  CHECK_MESSAGE((sensorOuter->getIsOver() == true), ("(7) next-lowest enabled (outer) resolves"));
}
// (8) PlaneSensor drag dispatch (§20.4.2 + §20.2.2). A PlaneSensor sibling
//     of a Box at the origin (surface +Z face at z=1, identity sensor frame).
//     - button-down over the box → isActive `TRUE`, no value yet
//     - drag the ray to x=+0.5 → trackPoint_changed=(0.5,0,1),
//       translation_changed=(0.5,0,0) (default unclamped, offset 0)
//     - button-up with autoOffset (default `TRUE`) → offset == last translation
//       and isActive `FALSE`
TEST_CASE("pointing sensor: planesensor drag and auto offset") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<PlaneSensor>();
  addChild(group, sensor);
  addChild(group, boxShape()); // box at origin; +Z face at z=1
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ()); // over the box at (0,0,1)
  r.ctx.tick(1.0);
  CHECK_MESSAGE((sensor->getIsOver() == true), ("(8) PlaneSensor isOver over the box"));
  CHECK_MESSAGE((sensor->getIsActive() == false), ("(8) not active before button-down"));

  // Button down while over → grab + isActive `TRUE`.
  r.ctx.setPointerButton(true);
  r.ctx.tick(2.0);
  CHECK_MESSAGE((sensor->getIsActive() == true), ("(8) isActive TRUE on button-down over"));

  // Drag to x=+0.5 (ray still down -Z): tracking plane z=1 unchanged.
  r.ctx.setPointer(Ray{{0.5f, 0, 10}, {0, 0, -1}});
  r.ctx.tick(3.0);
  SFVec3f tp = sensor->getTrackPoint_changed();
  CHECK_MESSAGE((feq(tp.x, 0.5f) && feq(tp.y, 0) && feq(tp.z, 1)), ("(8) trackPoint_changed == (0.5,0,1)"));
  SFVec3f tr = sensor->getTranslation_changed();
  CHECK_MESSAGE((feq(tr.x, 0.5f) && feq(tr.y, 0) && feq(tr.z, 0)), ("(8) translation_changed == (0.5,0,0) [default unclamped, offset 0]"));

  // Button up with autoOffset default `TRUE` → offset ← last translation_changed.
  CHECK_MESSAGE((sensor->getAutoOffset() == true), ("(8) autoOffset default TRUE"));
  r.ctx.setPointerButton(false);
  r.ctx.tick(4.0);
  CHECK_MESSAGE((sensor->getIsActive() == false), ("(8) isActive FALSE on button-up"));
  SFVec3f off = sensor->getOffset();
  CHECK_MESSAGE((feq(off.x, 0.5f) && feq(off.y, 0) && feq(off.z, 0)), ("(8) autoOffset wrote offset == last translation_changed (0.5,0,0)"));
}
TEST_CASE("pointing sensor: a drag that leaves the virtual sphere holds its last rotation") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<SphereSensor>();
  addChild(group, sensor);
  addChild(group, boxShape()); // grab at (0,0,1): virtual sphere radius 1
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  r.ctx.setPointerButton(true);
  r.ctx.tick(2.0);
  REQUIRE(sensor->getIsActive());
  r.ctx.setPointer(Ray{{0.5f, 0, 10}, {0, 0, -1}}); // on the sphere: rotates about +Y
  r.ctx.tick(3.0);
  const SFRotation held = sensor->getRotation_changed();
  REQUIRE(held.angle > 0.1f);
  // Off the silhouette: the bearing misses the sphere. The output keeps the
  // last valid rotation rather than snapping back to the offset.
  r.ctx.setPointer(Ray{{5, 0, 10}, {0, 0, -1}});
  r.ctx.tick(4.0);
  CHECK(feq(sensor->getRotation_changed().angle, held.angle));
  r.ctx.setPointerButton(false);
  r.ctx.tick(5.0);
  CHECK(feq(sensor->getOffset().angle, held.angle)); // autoOffset stores the held value
}

// (9) PlaneSensor offset accumulation + min/max clamp. With offset=(1,0,0) and
//     minPosition=(0,0) maxPosition=(2,0) (Y locked at 0): a drag of +0.5 in X
//     gives unclamped X = 0.5 + 1.0 = 1.5 (within [0,2]); Y locked to 0.
TEST_CASE("pointing sensor: planesensor offset and clamp") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<PlaneSensor>();
  setF(sensor, "offset", std::any(SFVec3f{1, 0, 0}));
  setF(sensor, "minPosition", std::any(SFVec2f{0, 0}));
  setF(sensor, "maxPosition", std::any(SFVec2f{2, 0})); // X clamps [0,2]; Y locked 0
  addChild(group, sensor);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  r.ctx.setPointerButton(true);
  r.ctx.tick(2.0);
  CHECK_MESSAGE((sensor->getIsActive() == true), ("(9) active"));

  r.ctx.setPointer(Ray{{0.5f, 3.0f, 10}, {0, 0, -1}}); // drag +0.5 X, +3 Y
  r.ctx.tick(3.0);
  SFVec3f tr = sensor->getTranslation_changed();
  CHECK_MESSAGE((feq(tr.x, 1.5f)), ("(9) X = delta(0.5)+offset(1.0)=1.5 within [0,2]"));
  CHECK_MESSAGE((feq(tr.y, 0.0f)), ("(9) Y locked to 0 (minY==maxY line sensor)"));
}

} // namespace


TEST_CASE("tied lowest pointing sensors all receive the event") {
  auto group = std::make_shared<Group>();
  auto touch = std::make_shared<TouchSensor>();
  auto plane = std::make_shared<PlaneSensor>();
  addChild(group, touch);
  addChild(group, plane);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);
  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK(touch->getIsOver());
  CHECK(plane->getIsOver());
  r.ctx.setPointerButton(true);
  r.ctx.tick(2.0);
  CHECK(touch->getIsActive());
  CHECK(plane->getIsActive());
  r.ctx.setPointer(Ray{{0.5f, 0, 10}, {0, 0, -1}});
  r.ctx.tick(3.0);
  CHECK(feq(touch->getHitPoint_changed().x, 0.5f));
  CHECK(feq(plane->getTranslation_changed().x, 0.5f));
  r.ctx.setPointerButton(false);
  r.ctx.tick(4.0);
  CHECK_FALSE(touch->getIsActive());
  CHECK_FALSE(plane->getIsActive());
  CHECK(feq(plane->getOffset().x, 0.5f));
}

TEST_CASE("tied PlaneSensors retain independent drag offsets") {
  auto group = std::make_shared<Group>();
  auto first = std::make_shared<PlaneSensor>();
  auto second = std::make_shared<PlaneSensor>();
  second->setOffset(SFVec3f{2, 0, 0});
  addChild(group, first);
  addChild(group, second);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);
  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.setPointerButton(true);
  r.ctx.tick(1.0);
  REQUIRE(first->getIsActive());
  REQUIRE(second->getIsActive());
  r.ctx.setPointer(Ray{{0.5f, 0, 10}, {0, 0, -1}});
  r.ctx.tick(2.0);
  CHECK(feq(first->getTranslation_changed().x, 0.5f));
  CHECK(feq(second->getTranslation_changed().x, 2.5f));
  r.ctx.setPointerButton(false);
  r.ctx.tick(3.0);
  CHECK(feq(first->getOffset().x, 0.5f));
  CHECK(feq(second->getOffset().x, 2.5f));
}

TEST_CASE("disabling an active PlaneSensor deactivates without pointer motion") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<PlaneSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);
  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.setPointerButton(true);
  r.ctx.tick(1.0);
  REQUIRE(sensor->getIsActive());
  r.ctx.postEvent(sensor.get(), "enabled", std::any(SFBool{false}));
  r.ctx.tick(2.0);
  REQUIRE_FALSE(sensor->getEnabled());
  CHECK_FALSE(sensor->getIsActive());
}

TEST_CASE("pointing sensors ignore geometry in an unchosen Switch branch") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<TouchSensor>();
  auto choice = std::make_shared<Switch>(); // whichChoice defaults to -1
  addChild(choice, boxShape());
  addChild(group, sensor);
  addChild(group, choice);
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);
  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  CHECK_FALSE(sensor->getIsOver());
}

TEST_CASE("removing an active PlaneSensor reports isActive FALSE and applies autoOffset") {
  auto root = std::make_shared<Group>();
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<PlaneSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  addChild(root, group);
  Scene scene; scene.addRootNode(root);
  Rig r; r.build(scene);
  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.setPointerButton(true);
  r.ctx.tick(1.0);
  REQUIRE(sensor->getIsActive());
  REQUIRE(sensor->getIsOver());
  r.ctx.setPointer(Ray{{0.5f, 0, 10}, {0, 0, -1}});
  r.ctx.tick(2.0);
  REQUIRE(feq(sensor->getTranslation_changed().x, 0.5f));
  r.ctx.postEvent(root.get(), "removeChildren", std::any(MFNode{group}));
  r.ctx.tick(3.0);
  CHECK_FALSE(sensor->getIsActive());
  CHECK_FALSE(sensor->getIsOver());
  CHECK(feq(sensor->getOffset().x, 0.5f));
}

namespace {
// Counts cascade deliveries per "field" name over the rig's lifetime.
struct DeliveryCount {
  std::vector<std::string> fields;
  explicit DeliveryCount(X3DExecutionContext &ctx) {
    ctx.addDeliveryTap([this](const FieldAddress &a, const std::any &, bool) {
      fields.push_back(a.field);
    });
  }
  std::size_t operator()(const std::string &field) const {
    return static_cast<std::size_t>(std::count(fields.begin(), fields.end(), field));
  }
};
} // namespace

TEST_CASE("a press and release between two ticks still click, one tick each") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<TouchSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);
  DeliveryCount count(r.ctx);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  r.ctx.setPointerButton(true);
  r.ctx.setPointerButton(false);
  r.ctx.tick(2.0);
  CHECK(sensor->getIsActive()); // the press, alone in its timestamp (§4.4.8.3)
  r.ctx.tick(3.0);
  CHECK_FALSE(sensor->getIsActive());
  CHECK(std::fabs(sensor->getTouchTime() - 3.0) < 1e-9);
  CHECK(count("isActive") == 2);
  CHECK(count("touchTime") == 1);
  // §20.4.4: hit outputs come from the move onto the box, not from the clicks.
  CHECK(count("hitPoint_changed") == 1);
}

TEST_CASE("a drag shorter than a tick starts where it was pressed") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<PlaneSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  r.ctx.setPointerButton(true);
  r.ctx.setPointer(Ray{{0.5f, 0.25f, 10}, {0, 0, -1}});
  r.ctx.setPointerButton(false);
  r.ctx.tick(2.0);
  CHECK(sensor->getIsActive());
  r.ctx.tick(3.0);
  CHECK_FALSE(sensor->getIsActive());
  CHECK(feq(sensor->getTranslation_changed().x, 0.5f));
  CHECK(feq(sensor->getTranslation_changed().y, 0.25f));
  CHECK(feq(sensor->getOffset().x, 0.5f)); // autoOffset at the release (§20.2.2)
}

TEST_CASE("drag sensors send no tracking output for a press or release that does not move") {
  auto group = std::make_shared<Group>();
  auto sensor = std::make_shared<PlaneSensor>();
  addChild(group, sensor);
  addChild(group, boxShape());
  Scene scene; scene.addRootNode(group);
  Rig r; r.build(scene);
  DeliveryCount count(r.ctx);

  r.ctx.setPointerPresent(true);
  r.ctx.setPointer(downZ());
  r.ctx.tick(1.0);
  r.ctx.setPointerButton(true);
  r.ctx.tick(2.0);
  r.ctx.setPointer(Ray{{0.5f, 0, 10}, {0, 0, -1}});
  r.ctx.tick(3.0);
  r.ctx.setPointerButton(false);
  r.ctx.tick(4.0);
  // §20.4.2: each movement while active sends trackPoint_changed and
  // translation_changed; the press and the release are not movements.
  CHECK(count("trackPoint_changed") == 1);
  CHECK(count("translation_changed") == 1);
  CHECK(feq(sensor->getOffset().x, 0.5f));
}
