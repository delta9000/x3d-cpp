// view_dependent_test.cpp — LOD / Billboard / sensors / visibility.
#include "ViewDependentSystem.hpp"
#include "Billboard.hpp"
#include "LODSelection.hpp"
#include "PickSystem.hpp"
#include "SceneExtractor.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp" // production attachViewDependent
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DDocument.hpp" // out-of-line Scene::addRootNode
#include "X3DFieldAddress.hpp" // FieldAddress for ROUTE-based change-gate test
#include "x3d/nodes/TransformSensor.hpp"
#include "Aabb.hpp"
#include "TransformSystem.hpp"
#include "GeoNodes.hpp"
#include <any>
#include <array>
#include <limits>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::feq;

template <class T>
static T getF(const std::shared_ptr<X3DNode> &n, const char *nm, T def = T{}) {
  for (auto &f : n->fields()) if (f.x3dName == nm && f.get) return std::any_cast<T>(f.get(*n));
  return def;
}

TEST_CASE("view dependent: camera pose") {
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{1, 2, 3}));
  Scene scene; scene.addRootNode(vp);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);     // binds the Viewpoint by default
  SFVec3f eye = ctx.cameraWorldPosition();
  CHECK((feq(eye.x, 1) && feq(eye.y, 2) && feq(eye.z, 3)));
}

// Billboard, axisOfRotation=(0,1,0): a camera on +X must rotate the billboard's
// local +Z to point toward the camera within the XZ plane.
TEST_CASE("view dependent: billboard axis") {
  Mat4 parent = Mat4::identity();
  SFVec3f cam{10, 0, 0};                 // viewer on +X
  Mat4 r = billboardLocalMatrix(parent, cam, SFVec3f{0, 1, 0}, SFVec3f{0, 1, 0});
  SFVec3f z = r.transformDirection(SFVec3f{0, 0, 1}); // rotated local +Z
  // +Z should point toward +X (the viewer), i.e. ~ (1,0,0).
  CHECK((feq(z.x, 1) && feq(z.y, 0) && feq(z.z, 0)));
}

// Billboard, axisOfRotation=(0,0,0): viewer-alignment. Camera on +Z keeps +Z
// pointing at the viewer and +Y aligned to the viewer up.
TEST_CASE("view dependent: billboard viewer align") {
  Mat4 parent = Mat4::identity();
  SFVec3f cam{0, 0, 5};
  Mat4 r = billboardLocalMatrix(parent, cam, SFVec3f{0, 1, 0}, SFVec3f{0, 0, 0});
  SFVec3f z = r.transformDirection(SFVec3f{0, 0, 1});
  SFVec3f y = r.transformDirection(SFVec3f{0, 1, 0});
  CHECK((feq(z.x, 0) && feq(z.y, 0) && feq(z.z, 1))); // +Z toward viewer
  CHECK((feq(y.x, 0) && feq(y.y, 1) && feq(y.z, 0))); // +Y up
}

TEST_CASE("view dependent: billboard in extractor") {
  auto bb = createX3DNode("Billboard");
  setF(bb, "axisOfRotation", std::any(SFVec3f{0, 1, 0}));
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(shape, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  // add shape as a child of bb
  for (auto &f : bb->fields())
    if (f.x3dName == "children" && f.set)
      f.set(*bb, std::any(std::vector<std::shared_ptr<X3DNode>>{shape}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{10, 0, 0})); // viewer on +X
  Scene scene; scene.addRootNode(vp); scene.addRootNode(bb);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((!snap.added.empty()));
  const auto &item = ex.item(snap.added[0]);
  SFVec3f z = item.worldTransform.transformDirection(SFVec3f{0, 0, 1});
  CHECK((feq(z.x, 1) && feq(z.y, 0) && feq(z.z, 0))); // billboard faces +X viewer
}

// Billboard through PickSystem (via X3DExecutionContext::pick, which threads the
// live viewer pose). An elongated Box (depth 4 along local +Z, thin 1 along X)
// sits under a Billboard with axisOfRotation=(0,1,0); the camera is on +X. The
// billboard rotates local +Z toward +X, so the box's depth becomes its world-X
// extent (x in [-2,2], z in [-0.5,0.5]).
//
// A ray from (1.5,0,10) toward -Z misses the UN-rotated box (whose x in
// [-0.5,0.5]) but hits the view-rotated box (x in [-2,2]) on its front face at
// z=+0.5. This asserts pick resolves against the rotated geometry — it would
// fail if the billboard rotation were absent or applied to the wrong frame.
TEST_CASE("view dependent: billboard in pick") {
  auto bb = createX3DNode("Billboard");
  setF(bb, "axisOfRotation", std::any(SFVec3f{0, 1, 0}));
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(box, "size", std::any(SFVec3f{1, 1, 4})); // thin in X, deep in Z
  setF(shape, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  for (auto &f : bb->fields())
    if (f.x3dName == "children" && f.set)
      f.set(*bb, std::any(std::vector<std::shared_ptr<X3DNode>>{shape}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{10, 0, 0})); // viewer on +X
  Scene scene; scene.addRootNode(vp); scene.addRootNode(bb);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);

  // Control: same ray against the un-rotated box would miss (x=1.5 outside
  // [-0.5,0.5]); the rotation is what brings the depth into the X extent.
  auto hit = ctx.pick(Ray{{1.5f, 0, 10}, {0, 0, -1}});
  CHECK((hit.hit && hit.node == shape.get()));
  CHECK((feq(hit.point.x, 1.5f) && feq(hit.point.z, 0.5f))); // rotated front face

  // Sanity miss: beyond the rotated X extent (x=2.5 > 2).
  auto miss = ctx.pick(Ray{{2.5f, 0, 10}, {0, 0, -1}});
  CHECK((!miss.hit));
}

TEST_CASE("view dependent: LOD select") {
  // 2 ranges -> 3 levels. center default 0,0,0. ranges [5,10].
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{5.0f, 10.0f}));
  // three children: Shapes with Box, Sphere, Cone to tell them apart
  auto mk = [&](const char *g){ auto s=createX3DNode("Shape"); auto geo=createX3DNode(g);
    setF(s,"geometry",std::any(std::static_pointer_cast<X3DNode>(geo))); return s; };
  std::vector<std::shared_ptr<X3DNode>> kids{mk("Box"), mk("Sphere"), mk("Cone")};
  for (auto &f : lod->fields()) if (f.x3dName=="children" && f.set) f.set(*lod, std::any(kids));
  // L(d): d<5 -> level0 (Box); 5<=d<10 -> level1 (Sphere); d>=10 -> level2 (Cone)
  CHECK((lodSelectLevel(*lod, /*distToCenter=*/3.0f) == 0));
  CHECK((lodSelectLevel(*lod, 7.0f) == 1));
  CHECK((lodSelectLevel(*lod, 20.0f) == 2));
  // empty range -> level 0
  auto lod2 = createX3DNode("LOD");
  CHECK((lodSelectLevel(*lod2, 999.0f) == 0));
}

TEST_CASE("view dependent: LOD distance past the float-square range selects by real distance") {
  // A float square overflows above ~1.8e19; the distance must not become inf.
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{1e38f, 3e38f}));
  auto mk = [&](const char *g){ auto s=createX3DNode("Shape"); auto geo=createX3DNode(g);
    setF(s,"geometry",std::any(std::static_pointer_cast<X3DNode>(geo))); return s; };
  std::vector<std::shared_ptr<X3DNode>> kids{mk("Box"), mk("Sphere"), mk("Cone")};
  for (auto &f : lod->fields()) if (f.x3dName=="children" && f.set) f.set(*lod, std::any(kids));
  CHECK((lodDistance(SFVec3f{1e30f, 0, 0}, SFVec3f{0, 0, 0}) < 1e38));
  CHECK((lodSelectLevel(*lod, lodDistance(SFVec3f{1e30f, 0, 0}, SFVec3f{0, 0, 0})) == 0));
  CHECK((lodSelectLevel(*lod, lodDistance(SFVec3f{2e38f, 0, 0}, SFVec3f{0, 0, 0})) == 1));
  for (float d : {1e20f, 1e30f}) {
    Mat4 world = Mat4::identity();
    CHECK((traversedChild(*lod, world, SFVec3f{d, 0, 0}) == kids[0]));
  }
}

TEST_CASE("view dependent: LOD level changed") {
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{5.0f}));
  auto mk=[&](const char*g){auto s=createX3DNode("Shape");auto x=createX3DNode(g);
    setF(s,"geometry",std::any(std::static_pointer_cast<X3DNode>(x)));return s;};
  std::vector<std::shared_ptr<X3DNode>> kids{mk("Box"), mk("Sphere")};
  for (auto &f : lod->fields()) if (f.x3dName=="children"&&f.set) f.set(*lod,std::any(kids));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(lod.get(), ctx); ctx.addSystem(vds);
  // viewer near (default position 0,0,10 -> d=10 >=5 -> level 1)
  setF(vp, "position", std::any(SFVec3f{0,0,10}));
  int captured = -99;
  vds->setLevelChangedHook([&](X3DNode *n, int lvl){ if (n==lod.get()) captured = lvl; });
  ctx.tick(0.0);
  CHECK((captured == 1));                 // first eval announces level 1
  captured = -99;
  setF(vp, "position", std::any(SFVec3f{0,0,1})); // d=1 <5 -> level 0
  ctx.tick(1.0);
  CHECK((captured == 0));                 // level changed -> announced
}

TEST_CASE("view dependent: proximity sensor") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4})); // box [-2,2]^3 around origin
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  bool active = false; double enter = -1, exit = -1;
  vds->setSensorHook([&](X3DNode *n, bool a, double t){ if (n==ps.get()){active=a; if(a)enter=t; else exit=t;} });
  setF(vp, "position", std::any(SFVec3f{0, 0, 1})); // inside box
  ctx.tick(2.0);
  CHECK((active && feq((float)enter, 2.0f)));        // entered at t=2
  setF(vp, "position", std::any(SFVec3f{0, 0, 5})); // outside; crosses z=2 in flight
  ctx.tick(5.0);
  // exitTime is the interpolated boundary crossing between t=2 (eye z=1)
  // and t=5 (eye z=5): 2 + 3*(2-1)/(5-1) = 2.75, not the tick time.
  CHECK((!active && feq((float)exit, 2.75f)));        // exited mid-flight at t=2.75
}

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

TEST_CASE("proximity_sensor_half_turn_orientation_preserves_camera_basis") {
  SFVec3f scale, expectedForward;
  SUBCASE("X half-turn") { scale = {1, -1, -1}; expectedForward = {0, 0, 1}; }
  SUBCASE("Z half-turn") { scale = {-1, -1, 1}; expectedForward = {0, 0, -1}; }
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4}));
  auto parent = createX3DNode("Transform");
  // Two negative scales give an exact half-turn without rounding sin(pi).
  setF(parent, "scale", std::any(scale));
  setF(parent, "children", std::any(MFNode{ps}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  auto sink = createX3DNode("Transform");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(parent); scene.addRootNode(sink);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.addRoute(FieldAddress{ps.get(), "orientation_changed"}, FieldAddress{sink.get(), "rotation"});
  ctx.tick(0.0);
  REQUIRE(getF<SFBool>(ps, "isActive"));
  const Mat4 orientation = Mat4::rotation(getF<SFRotation>(sink, "rotation"));
  const SFVec3f forward = orientation.transformDirection({0, 0, -1});
  const SFVec3f up = orientation.transformDirection({0, 1, 0});
  CHECK(forward.x == doctest::Approx(expectedForward.x).epsilon(1e-5));
  CHECK(forward.y == doctest::Approx(expectedForward.y).epsilon(1e-5));
  CHECK(forward.z == doctest::Approx(expectedForward.z).epsilon(1e-5));
  CHECK(up.x == doctest::Approx(0).epsilon(1e-5));
  CHECK(up.y == doctest::Approx(-1).epsilon(1e-5));
  CHECK(up.z == doctest::Approx(0).epsilon(1e-5));
}

static std::shared_ptr<X3DNode> localGeoOrigin() {
  auto origin = createX3DNode("GeoOrigin");
  setF(origin, "geoSystem", std::any(std::vector<std::string>{"GC"}));
  setF(origin, "geoCoords", std::any(SFVec3d{6378137, 0, 0}));
  setF(origin, "rotateYUp", std::any(SFBool{true}));
  return origin;
}

TEST_CASE("view dependent: geo proximity") {
  auto ps = createX3DNode("GeoProximitySensor");
  setF(ps, "geoOrigin", std::any(localGeoOrigin()));
  setF(ps, "geoCenter", std::any(SFVec3d{0, 0, 0}));
  setF(ps, "size", std::any(SFVec3f{20, 20, 20}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  CHECK(getF<SFBool>(ps, "isActive"));
  const SFVec3d coords = getF<SFVec3d>(ps, "geoCoord_changed");
  SFVec3f roundTrip;
  CHECK(geo::toWorld(*ps, coords, roundTrip, ctx.geoProjection()));
  CHECK((feq(roundTrip.x, 0) && feq(roundTrip.y, 0) && feq(roundTrip.z, 0)));
  setF(vp, "position", std::any(SFVec3f{0, 0, 30}));
  ctx.tick(1.0);
  CHECK_FALSE(getF<SFBool>(ps, "isActive"));
  CHECK(getF<SFTime>(ps, "exitTime") > 0);
}

// X3D 3.3 renamed geoCenter to center (an SFVec3d in geoSystem coordinates).
TEST_CASE("view dependent: GeoProximitySensor center places the box") {
  auto ps = createX3DNode("GeoProximitySensor");
  setF(ps, "geoOrigin", std::any(localGeoOrigin()));
  setF(ps, "size", std::any(SFVec3f{20, 20, 20}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{100, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SFVec3d there;
  REQUIRE(geo::fromWorld(*ps, SFVec3f{100, 0, 0}, there, ctx.geoProjection()));
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  CHECK_FALSE(getF<SFBool>(ps, "isActive")); // box at the origin
  setF(ps, "center", std::any(there));
  ctx.tick(1.0);
  CHECK(getF<SFBool>(ps, "isActive"));
}

TEST_CASE("view dependent: geo proximity use union") {
  auto ps = createX3DNode("GeoProximitySensor");
  setF(ps, "geoOrigin", std::any(localGeoOrigin()));
  setF(ps, "size", std::any(SFVec3f{20, 20, 20}));
  auto a = createX3DNode("Transform");
  auto b = createX3DNode("Transform");
  setF(b, "translation", std::any(SFVec3f{100, 0, 0}));
  setF(a, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  setF(b, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{100, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(a); scene.addRootNode(b);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  CHECK(getF<SFBool>(ps, "isActive"));
}

TEST_CASE("view dependent: geo LOD levels") {
  auto lod = createX3DNode("GeoLOD");
  setF(lod, "geoOrigin", std::any(localGeoOrigin()));
  setF(lod, "range", std::any(SFFloat{10}));
  auto root = createX3DNode("Group");
  setF(lod, "rootNode", std::any(std::vector<std::shared_ptr<X3DNode>>{root}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 30}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(lod.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(getF<std::vector<std::shared_ptr<X3DNode>>>(lod, "children").size() == 1);
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  ctx.tick(1.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(getF<std::vector<std::shared_ptr<X3DNode>>>(lod, "children").size() == 1);
}

TEST_CASE("GeoLOD URL tiles wait, switch, unload, and recurse") {
  auto shape = [] {
    auto box = createX3DNode("Box");
    auto item = createX3DNode("Shape");
    setF(item, "geometry", std::any(std::shared_ptr<X3DNode>(box)));
    return item;
  };
  auto lod = createX3DNode("GeoLOD");
  setF(lod, "geoOrigin", std::any(localGeoOrigin()));
  setF(lod, "range", std::any(SFFloat{10}));
  setF(lod, "rootUrl", std::any(MFString{"root"}));
  setF(lod, "child1Url", std::any(MFString{"one"}));
  setF(lod, "child2Url", std::any(MFString{"two"}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 30}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  int twoAttempts = 0;
  int oneLoads = 0;
  std::shared_ptr<X3DNode> nestedLod;
  InlineResolver resolver = [&](const std::vector<std::string> &urls,
                                const std::string &) -> std::shared_ptr<Scene> {
    if (urls.empty()) return {};
    if (urls[0] == "two" && ++twoAttempts == 1) return {};
    auto tile = std::make_shared<Scene>();
    if (urls[0] == "one") {
      ++oneLoads;
      auto nested = createX3DNode("GeoLOD");
      setF(nested, "geoOrigin", std::any(localGeoOrigin()));
      setF(nested, "range", std::any(SFFloat{10}));
      setF(nested, "rootNode", std::any(MFNode{shape()}));
      setF(nested, "child1Url", std::any(MFString{"nested"}));
      nestedLod = nested;
      tile->addRootNode(nested);
    } else tile->addRootNode(shape());
    return tile;
  };
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachStandardRuntime(scene, ctx, nullptr, resolver);
  extract::SceneExtractor ex(ctx, scene);
  ctx.tick(0.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(getF<MFNode>(lod, "children").size() == 1);
  CHECK(ex.fullSnapshot().added.size() == 1);
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  ctx.tick(1.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(ex.fullSnapshot().added.size() == 1); // pending child never blanks root
  ctx.tick(2.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 1);
  CHECK(getF<MFNode>(lod, "children").size() == 2);
  CHECK(ex.fullSnapshot().added.size() == 2);
  ctx.tick(3.0); // nested GeoLOD's URL tile
  REQUIRE(nestedLod);
  CHECK(getF<SFInt32>(nestedLod, "level_changed") == 1);
  CHECK(getF<MFNode>(nestedLod, "children").size() == 1);
  CHECK(ex.fullSnapshot().added.size() == 2);
  setF(vp, "position", std::any(SFVec3f{0, 0, 30}));
  ctx.tick(4.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(getF<MFNode>(lod, "children").size() == 1);
  CHECK(ex.fullSnapshot().added.size() == 1);
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  ctx.tick(5.0);
  CHECK(oneLoads == 2); // leaving range released the child tile
}

TEST_CASE("view dependent: proximity load time") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{100,100,100}));
  auto vp = createX3DNode("Viewpoint"); setF(vp,"position",std::any(SFVec3f{0,0,0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds=std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(),ctx); ctx.addSystem(vds);
  bool fired=false; vds->setSensorHook([&](X3DNode*n,bool a,double){ if(n==ps.get()&&a)fired=true; });
  ctx.tick(0.0);
  CHECK((fired)); // initial enter at load
}

TEST_CASE("view dependent: empty view volumes preserve visibility events") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{2, 2, 2}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 10}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);

  SUBCASE("default volumes") {}
  SUBCASE("explicitly cleared volumes") {
    const std::array volumes{Mat4::translation({-10, 0, 0})};
    REQUIRE(ctx.setViewVolumes(volumes));
    REQUIRE(ctx.setViewVolumes({}));
  }
  ctx.tick(1.0);
  CHECK(getF<bool>(vs, "isActive"));
  CHECK(getF<SFTime>(vs, "enterTime") == 1.0);
  CHECK(getF<SFTime>(vs, "exitTime") == -1.0);
  setF(vs, "center", std::any(SFVec3f{0, 0, 50})); // behind the camera
  ctx.tick(2.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
  CHECK(getF<SFTime>(vs, "enterTime") == 1.0);
  CHECK(getF<SFTime>(vs, "exitTime") == 2.0);
}

static Mat4 visibilityProjection(float left, float right, float bottom, float top) {
  // Perspective bounds at the near plane. Clip depth is -w to +w.
  constexpr float near = 1.0f, far = 20.0f;
  return Mat4{{2 * near / (right - left), 0, 0, 0,
               0, 2 * near / (top - bottom), 0, 0,
               (right + left) / (right - left), (top + bottom) / (top - bottom),
               -(far + near) / (far - near), -1,
               0, 0, -2 * far * near / (far - near), 0}};
}

TEST_CASE("view dependent: visibility uses either off-axis CAVE wall") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
  // In front of the left wall's camera and behind the front wall's camera.
  auto placement = createX3DNode("Transform");
  setF(placement, "translation", std::any(SFVec3f{-4, 0, 1}));
  setF(placement, "children", std::any(MFNode{vs}));
  Scene scene; scene.addRootNode(placement);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  constexpr float quarterTurn = 1.57079632679f;
  const Mat4 leftWall = visibilityProjection(-0.8f, 0.4f, -0.5f, 0.7f) *
                        Mat4::rotation({0, 1, 0, -quarterTurn});
  const Mat4 frontWall = visibilityProjection(-0.4f, 0.8f, -0.5f, 0.7f);
  const std::array both{frontWall, leftWall};
  const std::array frontOnly{frontWall};
  REQUIRE(ctx.setViewVolumes(both));
  ctx.tick(1.0);
  CHECK(getF<bool>(vs, "isActive"));
  REQUIRE(ctx.setViewVolumes(frontOnly));
  ctx.tick(2.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
}

TEST_CASE("view dependent: visibility at the edge of one stereo eye") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.01f, 0.01f, 0.01f}));
  setF(vs, "center", std::any(SFVec3f{2.02f, 0, -2}));
  Scene scene; scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  const Mat4 projection = visibilityProjection(-1, 1, -1, 1);
  constexpr float halfEyeSpacing = 0.065f / 2;
  const Mat4 leftEye = projection * Mat4::translation({halfEyeSpacing, 0, 0});
  const Mat4 rightEye = projection * Mat4::translation({-halfEyeSpacing, 0, 0});
  const std::array leftOnly{leftEye};
  const std::array rightOnly{rightEye};
  const std::array both{leftEye, rightEye};
  REQUIRE(ctx.setViewVolumes(leftOnly));
  ctx.tick(1.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
  REQUIRE(ctx.setViewVolumes(rightOnly));
  ctx.tick(2.0);
  CHECK(getF<bool>(vs, "isActive"));
  REQUIRE(ctx.setViewVolumes(both));
  ctx.tick(3.0);
  CHECK(getF<bool>(vs, "isActive"));
}

TEST_CASE("view dependent: visibility volume inputs are bounded and finite") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
  Scene scene; scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);

  Mat4 nan = Mat4::identity();
  nan.m[12] = std::numeric_limits<float>::quiet_NaN();
  Mat4 infinity = Mat4::identity();
  infinity.m[15] = std::numeric_limits<float>::infinity();
  const Mat4 away = Mat4::translation({-10, 0, 0});
  const std::array mixed{nan, away, infinity};
  REQUIRE(ctx.setViewVolumes(mixed));
  ctx.tick(1.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));

  std::array<Mat4, 16> maxVolumes;
  maxVolumes.fill(away);
  maxVolumes.back() = Mat4::identity();
  REQUIRE(ctx.setViewVolumes(maxVolumes));
  ctx.tick(2.0);
  CHECK(getF<bool>(vs, "isActive"));

  std::array<Mat4, 17> tooMany;
  tooMany.fill(away);
  CHECK_FALSE(ctx.setViewVolumes(tooMany));
  ctx.tick(3.0);
  CHECK(getF<bool>(vs, "isActive"));

  const std::array invalidOnly{nan, infinity};
  setF(vs, "center", std::any(SFVec3f{0, 0, -10}));
  REQUIRE(ctx.setViewVolumes(invalidOnly));
  ctx.tick(4.0);
  CHECK(getF<bool>(vs, "isActive")); // no usable host volumes, so use the viewpoint
}

TEST_CASE("view dependent: visible false skip") {
  auto grp = createX3DNode("Group");
  setF(grp, "visible", std::any(false)); // X3D 4.0: not displayed
  auto shape = createX3DNode("Shape"); auto box = createX3DNode("Box");
  setF(shape, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  for (auto &f : grp->fields()) if (f.x3dName=="children"&&f.set)
    f.set(*grp, std::any(std::vector<std::shared_ptr<X3DNode>>{shape}));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(grp);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.empty())); // visible=FALSE subtree produces no render items
}

TEST_CASE("view dependent: visibility limit tag") {
  auto nav = createX3DNode("NavigationInfo");
  setF(nav, "visibilityLimit", std::any(SFFloat(5.0f)));
  auto shape = createX3DNode("Shape"); auto box = createX3DNode("Box");
  setF(shape, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto tf = createX3DNode("Transform");
  setF(tf, "translation", std::any(SFVec3f{0, 0, -100})); // far from viewer
  for (auto &f : tf->fields()) if (f.x3dName=="children"&&f.set)
    f.set(*tf, std::any(std::vector<std::shared_ptr<X3DNode>>{shape}));
  auto vp = createX3DNode("Viewpoint"); setF(vp,"position",std::any(SFVec3f{0,0,0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(nav); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((!snap.added.empty()));
  CHECK((ex.item(snap.added[0]).beyondVisibilityLimit)); // >5 units away -> tagged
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

// An LOD measures viewer distance in its own frame, so a translated parent
// Transform moves it: LOD at world x = 100, viewer at the origin, range 10
// selects the far child.
TEST_CASE("view dependent: LOD under translated transform") {
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{10.0f}));
  std::vector<std::shared_ptr<X3DNode>> kids{createX3DNode("Shape"), createX3DNode("Shape")};
  for (auto &f : lod->fields()) if (f.x3dName == "children" && f.set) f.set(*lod, std::any(kids));
  auto tf = createX3DNode("Transform");
  setF(tf, "translation", std::any(SFVec3f{100, 0, 0}));
  for (auto &f : tf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*tf, std::any(std::vector<std::shared_ptr<X3DNode>>{lod}));
  auto vp = createX3DNode("Viewpoint"); setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  ctx.tick(0.0);
  CHECK(getF<SFInt32>(lod, "level_changed", SFInt32{-99}) == 1);
}

// (§23.4.3): level_changed must report the index of the child actually
// rendered. With 2 children but 3 range bins, a far viewer (raw level 2) clamps
// to child index 1.
TEST_CASE("view dependent: LOD level clamp") {
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{5.0f, 10.0f})); // bins -> raw levels 0,1,2
  std::vector<std::shared_ptr<X3DNode>> kids{createX3DNode("Shape"), createX3DNode("Shape")};
  for (auto &f : lod->fields()) if (f.x3dName == "children" && f.set) f.set(*lod, std::any(kids));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 20})); // dist 20 >= 10 -> raw level 2
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(lod.get(), ctx); ctx.addSystem(vds);
  int announced = -99; vds->setLevelChangedHook([&](X3DNode *n, int l) { if (n == lod.get()) announced = l; });
  ctx.tick(0.0);
  CHECK((announced == 1)); // clamped to children.size()-1, not the raw bin 2
}

// (§22.4.1): position_changed must fire only when the viewer moves, not
// every tick. Routed to a Transform.translation sink; after a no-move tick the
// sentinel must survive (no spurious event).
TEST_CASE("view dependent: proximity change gate") {
  auto ps = createX3DNode("ProximitySensor"); setF(ps, "size", std::any(SFVec3f{10, 10, 10}));
  auto tf = createX3DNode("Transform");
  auto vp = createX3DNode("Viewpoint"); setF(vp, "position", std::any(SFVec3f{0, 0, 1}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.addRoute(FieldAddress{ps.get(), "position_changed"}, FieldAddress{tf.get(), "translation"});
  ctx.tick(1.0); // inside -> position_changed fires -> tf.translation := eyeLocal
  setF(tf, "translation", std::any(SFVec3f{99, 99, 99})); // sentinel
  ctx.tick(2.0); // viewer did not move -> no position_changed -> sentinel survives
  SFVec3f tr = getF<SFVec3f>(tf, "translation");
  CHECK((feq(tr.x, 99) && feq(tr.y, 99) && feq(tr.z, 99)));
}

// (§22.4.1): enabled FALSE->TRUE with the viewer still inside must re-fire
// the enter (isActive TRUE / enterTime).
TEST_CASE("view dependent: proximity re enable") {
  auto ps = createX3DNode("ProximitySensor"); setF(ps, "size", std::any(SFVec3f{10, 10, 10}));
  auto vp = createX3DNode("Viewpoint"); setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  int enters = 0; vds->setSensorHook([&](X3DNode *n, bool a, double) { if (n == ps.get() && a) ++enters; });
  ctx.tick(0.0); CHECK((enters == 1));               // initial enter (viewer inside)
  setF(ps, "enabled", std::any(SFBool{false})); ctx.tick(1.0); // disabled
  setF(ps, "enabled", std::any(SFBool{true})); ctx.tick(2.0);  // re-enabled, still inside
  CHECK((enters == 2));                              // re-fires enter
}

// (§22.4.1): disabling an active sensor clears isActive for routed consumers.
TEST_CASE("view dependent: proximity disable deactivates") {
  auto ps = createX3DNode("ProximitySensor"); setF(ps, "size", std::any(SFVec3f{10, 10, 10}));
  auto vp = createX3DNode("Viewpoint"); setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  bool sawExit = false; vds->setSensorHook([&](X3DNode *n, bool a, double) { if (n == ps.get() && !a) sawExit = true; });
  ctx.tick(0.0);                                       // enter (active)
  setF(ps, "enabled", std::any(SFBool{false}));
  ctx.tick(1.0);                                       // disable while active -> inactive
  CHECK((sawExit));
}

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

// centerOfRotation_changed (§22.4.1)
// The bound Viewpoint's centerOfRotation (default 0 0 0) is emitted in the
// sensor's frame on entry, change-gated like position/orientation_changed.
TEST_CASE("view dependent: proximity center of rotation changed") {
  auto nav = createX3DNode("NavigationInfo");
  setF(nav, "type", std::any(std::vector<std::string>{"LOOKAT"}));
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{100, 100, 100}));
  auto tf = createX3DNode("Transform");
  setF(tf, "translation", std::any(SFVec3f{10, 0, 0})); // sensor frame origin at (10,0,0)
  for (auto &f : tf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*tf, std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{10, 0, 0}));      // viewer inside the sensor box
  setF(vp, "centerOfRotation", std::any(SFVec3f{2, 3, 4}));
  Scene scene; scene.addRootNode(nav); scene.addRootNode(vp); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  SFVec3f cor = getF<SFVec3f>(ps, "centerOfRotation_changed");
  // world (2,3,4) -> sensor-local (transform inverse): (2-10, 3, 4) = (-8, 3, 4).
  CHECK((feq(cor.x, -8) && feq(cor.y, 3) && feq(cor.z, 4)));

  // centerOfRotation is in the Viewpoint's own frame: a Viewpoint under a
  // Transform translated by (0,0,5) puts it at (2,3,9) in world, (-8,3,9) here.
  auto vpT = createX3DNode("Transform");
  setF(vpT, "translation", std::any(SFVec3f{0, 0, 5}));
  auto vp2 = createX3DNode("Viewpoint");
  setF(vp2, "position", std::any(SFVec3f{10, 0, -5}));
  setF(vp2, "centerOfRotation", std::any(SFVec3f{2, 3, 4}));
  for (auto &f : vpT->fields()) if (f.x3dName == "children" && f.set)
    f.set(*vpT, std::any(std::vector<std::shared_ptr<X3DNode>>{vp2}));
  auto ps2 = createX3DNode("ProximitySensor");
  setF(ps2, "size", std::any(SFVec3f{100, 100, 100}));
  auto tf2 = createX3DNode("Transform");
  setF(tf2, "translation", std::any(SFVec3f{10, 0, 0}));
  for (auto &f : tf2->fields()) if (f.x3dName == "children" && f.set)
    f.set(*tf2, std::any(std::vector<std::shared_ptr<X3DNode>>{ps2}));
  Scene s2; s2.addRootNode(nav); s2.addRootNode(vpT); s2.addRootNode(tf2);
  X3DExecutionContext c2; c2.buildSceneGraph(s2);
  auto v2 = std::make_shared<ViewDependentSystem>(); v2->attach(ps2.get(), c2); c2.addSystem(v2);
  c2.tick(0.0);
  SFVec3f cor2 = getF<SFVec3f>(ps2, "centerOfRotation_changed");
  CHECK((feq(cor2.x, -8) && feq(cor2.y, 3) && feq(cor2.z, 9)));
}

// A wider horizontal projection includes the right box and excludes the upper box.
TEST_CASE("view dependent: visibility frustum per axis") {
  auto mkSensor = [](float x, float y) {
    auto vs = createX3DNode("VisibilitySensor");
    setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
    setF(vs, "center", std::any(SFVec3f{x, y, 0}));
    return vs;
  };
  auto right = mkSensor(6, 0);
  auto up = mkSensor(0, 6);
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 10}));
  setF(vp, "fieldOfView", std::any(SFFloat(0.7854f)));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(right); scene.addRootNode(up);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(right.get(), ctx); vds->attach(up.get(), ctx); ctx.addSystem(vds);
  bool rightActive = false, upActive = false;
  vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==right.get()) rightActive=a; if (n==up.get()) upActive=a; });
  const std::array volumes{visibilityProjection(-0.8f, 0.8f, -0.4f, 0.4f) *
                           Mat4::translation({0, 0, -10})};
  REQUIRE(ctx.setViewVolumes(volumes));
  ctx.tick(0.0);
  CHECK((rightActive));   // ~31deg horizontal off-axis, inside the widened horizontal angle (~40deg)
  CHECK((!upActive));     // ~31deg vertical off-axis, still outside the 22.5deg vertical angle
}

TEST_CASE("view dependent: visibility volume tests near and far planes") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
  Scene scene; scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  const std::array volumes{visibilityProjection(-1, 1, -1, 1)};
  REQUIRE(ctx.setViewVolumes(volumes));

  setF(vs, "center", std::any(SFVec3f{0, 0, -0.5f}));
  ctx.tick(1.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
  setF(vs, "center", std::any(SFVec3f{0, 0, -0.95f})); // straddles the near plane
  ctx.tick(2.0);
  CHECK(getF<bool>(vs, "isActive"));
  setF(vs, "center", std::any(SFVec3f{0, 0, -21}));
  ctx.tick(3.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
}

// Visibility uses world extent, including ancestor scale.
// A large local box under a small scale has a small world extent and is culled.
TEST_CASE("view dependent: visibility world extent scale") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{10, 10, 10}));   // local (big)...
  setF(vs, "center", std::any(SFVec3f{0, 0, 0}));
  auto tf = createX3DNode("Transform");
  setF(tf, "translation", std::any(SFVec3f{6, 0, 0}));
  setF(tf, "scale", std::any(SFVec3f{0.01f, 0.01f, 0.01f}));
  for (auto &f : tf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*tf, std::any(std::vector<std::shared_ptr<X3DNode>>{vs}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 10}));
  setF(vp, "fieldOfView", std::any(SFFloat(0.7854f)));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(vs.get(), ctx); ctx.addSystem(vds);
  bool active = false; vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==vs.get()) active=a; });
  ctx.tick(0.0);
  CHECK((!active)); // world box is 0.1 wide at x=6 -> outside the 22.5deg frustum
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

// enter/exitTime interpolated along viewer motion
TEST_CASE("view dependent: proximity interpolated edge time") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4})); // box [-2,2]^3
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 4})); // outside
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  double enter = -1, exit = -1;
  vds->setSensorHook([&](X3DNode *n, bool a, double t){ if (n==ps.get()){ if(a) enter=t; else exit=t; } });
  ctx.tick(0.0);
  setF(vp, "position", std::any(SFVec3f{0, 0, 0})); // enters z=2 -> frac 0.5 of 0..5
  ctx.tick(5.0);
  CHECK((feq((float)enter, 2.5f)));
  setF(vp, "position", std::any(SFVec3f{0, 0, 4})); // exits z=2 -> frac 0.5 of 5..10
  ctx.tick(10.0);
  CHECK((feq((float)exit, 7.5f)));
}

TEST_CASE("disabling_proximity_sensor_sends_exit_time") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{100, 100, 100}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  int deactivations = 0;
  vds->setSensorHook([&](X3DNode *n, bool active, double) {
    if (n == ps.get() && !active) ++deactivations;
  });
  ctx.tick(0.0);
  setF(ps, "enabled", std::any(SFBool{false}));
  ctx.tick(1.0);
  CHECK(deactivations == 1);
  CHECK(getF<SFBool>(ps, "isActive") == false);
  // §22.4.1: "exitTime events are generated whenever an isActive FALSE event is generated".
  CHECK(getF<SFTime>(ps, "exitTime") == 1.0);
}

TEST_CASE("disabling_visibility_sensor_sends_exit_time") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{4, 4, 4}));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(vs.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  REQUIRE(getF<SFBool>(vs, "isActive"));
  setF(vs, "enabled", std::any(SFBool{false}));
  ctx.tick(1.0);
  CHECK_FALSE(getF<SFBool>(vs, "isActive"));
  CHECK(getF<SFTime>(vs, "exitTime") == 1.0);
}

TEST_CASE("proximity_sensor_uses_union_of_active_instances") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4}));
  auto far = createX3DNode("Transform");
  auto near = createX3DNode("Transform");
  setF(far, "translation", std::any(SFVec3f{100, 0, 0}));
  setF(far, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  setF(near, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  auto sw = createX3DNode("Switch");
  setF(sw, "whichChoice", std::any(SFInt32{0}));
  setF(sw, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{near}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(sw); scene.addRootNode(far);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  bool active = false;
  vds->setSensorHook([&](X3DNode *n, bool a, double) {
    if (n == ps.get()) active = a;
  });
  ctx.tick(0.0);
  CHECK(active);
  setF(sw, "whichChoice", std::any(SFInt32{-1}));
  ctx.tick(1.0);
  CHECK_FALSE(active);
}

TEST_CASE("visibility_sensor_uses_union_of_active_instances") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{4, 4, 4}));
  auto far = createX3DNode("Transform");
  auto near = createX3DNode("Transform");
  setF(far, "translation", std::any(SFVec3f{100, 0, 0}));
  setF(far, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{vs}));
  setF(near, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{vs}));
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{100.0f}));
  setF(lod, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{near, createX3DNode("Shape")}));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod); scene.addRootNode(far);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(vs.get(), ctx); ctx.addSystem(vds);
  bool active = false;
  vds->setSensorHook([&](X3DNode *n, bool a, double) {
    if (n == vs.get()) active = a;
  });
  ctx.tick(0.0);
  CHECK(active);
  setF(lod, "range", std::any(std::vector<float>{0.0f}));
  ctx.tick(1.0);
  CHECK_FALSE(active);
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

TEST_CASE("proximity_sensor_reports_position_on_exit") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  auto sink = createX3DNode("Transform");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps); scene.addRootNode(sink);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.addRoute(FieldAddress{ps.get(), "position_changed"}, FieldAddress{sink.get(), "translation"});
  ctx.addRoute(FieldAddress{ps.get(), "orientation_changed"}, FieldAddress{sink.get(), "rotation"});
  ctx.tick(0.0);
  setF(sink, "translation", std::any(SFVec3f{99, 99, 99}));
  setF(vp, "position", std::any(SFVec3f{0, 0, 5}));
  setF(vp, "orientation", std::any(SFRotation{0, 1, 0, 1.5708f}));
  ctx.tick(1.0);
  const SFVec3f p = getF<SFVec3f>(sink, "translation");
  CHECK((p.z != 99));
  CHECK(getF<SFRotation>(sink, "rotation").angle != 0.0f);
}

TEST_CASE("proximity_center_of_rotation_requires_lookat") {
  auto nav = createX3DNode("NavigationInfo");
  setF(nav, "type", std::any(std::vector<std::string>{"EXAMINE"}));
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{100, 100, 100}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "centerOfRotation", std::any(SFVec3f{2, 3, 4}));
  auto sink = createX3DNode("Transform");
  setF(sink, "translation", std::any(SFVec3f{99, 99, 99}));
  Scene scene; scene.addRootNode(nav); scene.addRootNode(vp);
  scene.addRootNode(ps); scene.addRootNode(sink);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.addRoute(FieldAddress{ps.get(), "centerOfRotation_changed"},
               FieldAddress{sink.get(), "translation"});
  ctx.tick(0.0);
  const SFVec3f p = getF<SFVec3f>(sink, "translation");
  CHECK((p.x == 99 && p.y == 99 && p.z == 99));
}

TEST_CASE("GeoProximitySensor reports GeoViewpoint geographic centerOfRotation") {
  auto origin = localGeoOrigin();
  auto nav = createX3DNode("NavigationInfo");
  setF(nav, "type", std::any(std::vector<std::string>{"LOOKAT"}));
  auto ps = createX3DNode("GeoProximitySensor");
  setF(ps, "geoOrigin", std::any(origin));
  setF(ps, "size", std::any(SFVec3f{100, 100, 100}));
  auto vp = createX3DNode("GeoViewpoint");
  setF(vp, "geoOrigin", std::any(origin));
  setF(vp, "position", std::any(SFVec3d{0, 0, 0}));
  setF(vp, "centerOfRotation", std::any(SFVec3d{0, 0, 2}));
  Scene scene; scene.addRootNode(nav); scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  REQUIRE(getF<SFBool>(ps, "isActive"));
  const auto cor = getF<SFVec3f>(ps, "centerOfRotation_changed");
  CHECK(cor.y == doctest::Approx(2).epsilon(0.001));
}

// ADR-0053: geographic coordinates are placed in the node's local frame, with
// ancestor transforms applied on top like any geometry. A viewer at world x=5
// inside a sensor translated +5 stands at the sensor's own geographic origin.
TEST_CASE("GeoProximitySensor geoCoord is in the sensor's local geo frame") {
  auto ps = createX3DNode("GeoProximitySensor");
  setF(ps, "geoOrigin", std::any(localGeoOrigin()));
  setF(ps, "size", std::any(SFVec3f{20, 20, 20}));
  auto parent = createX3DNode("Transform");
  setF(parent, "translation", std::any(SFVec3f{5, 0, 0}));
  setF(parent, "children", std::any(MFNode{ps}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{5, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(parent);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0);
  REQUIRE(getF<SFBool>(ps, "isActive"));
  SFVec3f reported;
  REQUIRE(geo::toWorld(*ps, getF<SFVec3d>(ps, "geoCoord_changed"), reported, ctx.geoProjection()));
  CHECK(std::fabs(reported.x) < 1e-3f);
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
