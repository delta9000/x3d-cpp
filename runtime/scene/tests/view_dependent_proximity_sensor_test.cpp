#include "view_dependent_test_detail.hpp"

#include "GeoNodes.hpp"
#include "ViewDependentSystem.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DFieldAddress.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/X3DEnvironmentalSensorNode.hpp"

#include <cmath>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::feq;
using x3d::test::setF;
using x3d::test::view_dependent_detail::getF;
using x3d::test::view_dependent_detail::localGeoOrigin;

TEST_SUITE_BEGIN("view_dependent_proximity_sensor");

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

// X3D 4.1 §22.3.1: a size of -1 -1 -1 is unbounded.
TEST_CASE("view dependent: an unbounded proximity sensor is always active") {
  auto ps = createX3DNode("ProximitySensor");
  dynamic_cast<X3DEnvironmentalSensorNode &>(*ps).setSize({-1, -1, -1}); // passes validation
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{1e6f, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(ps);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(2.0);
  CHECK(getF<SFBool>(ps, "isActive"));
  CHECK(getF<SFTime>(ps, "enterTime") == 2.0);
  setF(vp, "position", std::any(SFVec3f{0, -1e6f, 0}));
  ctx.tick(3.0);
  CHECK(getF<SFBool>(ps, "isActive"));
  // Only -1 in every component is the unbounded value.
  setF(ps, "size", std::any(SFVec3f{-1, 4, 4}));
  ctx.tick(4.0);
  CHECK_FALSE(getF<SFBool>(ps, "isActive"));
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

// The sensor-ancestor cache outlives selection changes and is rebuilt for new
// paths (ADR-0034: unselected removes the sensor, reselecting re-fires).
TEST_CASE("proximity_sensor_follows_selection_and_new_paths_across_ticks") {
  auto ps = createX3DNode("ProximitySensor");
  setF(ps, "size", std::any(SFVec3f{4, 4, 4}));
  auto sw = createX3DNode("Switch");
  setF(sw, "whichChoice", std::any(SFInt32{-1}));
  setF(sw, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  auto group = createX3DNode("Group");
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(sw); scene.addRootNode(group);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  std::vector<bool> edges;
  vds->setSensorHook([&](X3DNode *, bool a, double) { edges.push_back(a); });
  const auto write = [&](const std::shared_ptr<X3DNode> &n, const char *field, std::any v) {
    REQUIRE(ctx.writeField(n.get(), field, std::move(v)) == FieldWriteResult::Ok);
  };
  ctx.tick(0.0);
  CHECK(edges.empty());
  write(sw, "whichChoice", std::any(SFInt32{0}));
  ctx.tick(1.0);
  CHECK(edges == std::vector<bool>{true});
  write(sw, "whichChoice", std::any(SFInt32{-1}));
  ctx.tick(2.0);
  CHECK(edges == std::vector<bool>{true, false});
  // A new path to the sensor, through a node that had no sensor below it.
  write(group, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{ps}));
  ctx.tick(3.0);
  CHECK(edges == std::vector<bool>{true, false, true});
  write(group, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{}));
  ctx.tick(4.0);
  CHECK(edges == std::vector<bool>{true, false, true, false});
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

// At latitude 0, longitude 0 the box's tangent frame has +X along the world's
// +Y. The poses stay in the sensor's own coordinate system, in which
// geoCoord_changed is the geographic form of position_changed (25.3.8).
TEST_CASE("GeoProximitySensor poses are in the sensor's coordinate system") {
  auto origin = localGeoOrigin();
  setF(origin, "rotateYUp", std::any(SFBool{false}));
  auto ps = createX3DNode("GeoProximitySensor");
  setF(ps, "geoOrigin", std::any(origin));
  setF(ps, "geoSystem", std::any(std::vector<std::string>{"GC"}));
  setF(ps, "geoCenter", std::any(SFVec3d{6378137, 0, 0}));
  setF(ps, "size", std::any(SFVec3f{20, 2, 20}));
  auto parent = createX3DNode("Transform");
  setF(parent, "translation", std::any(SFVec3f{100, 0, 0}));
  setF(parent, "children", std::any(MFNode{ps}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{100, 5, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(parent);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(ps.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  REQUIRE(getF<SFBool>(ps, "isActive")); // the box is 20 wide along world Y, 2 along X
  const SFVec3f position = getF<SFVec3f>(ps, "position_changed");
  CHECK(position.x == doctest::Approx(0).epsilon(1e-3));
  CHECK(position.y == doctest::Approx(5).epsilon(1e-3));
  CHECK(position.z == doctest::Approx(0).epsilon(1e-3));
  const SFVec3f forward = Mat4::rotation(getF<SFRotation>(ps, "orientation_changed"))
                              .transformDirection({0, 0, -1});
  CHECK(forward.x == doctest::Approx(0).epsilon(1e-5));
  CHECK(forward.z == doctest::Approx(-1).epsilon(1e-5));
  const SFVec3d coords = getF<SFVec3d>(ps, "geoCoord_changed");
  CHECK(coords.x == doctest::Approx(6378137).epsilon(1e-9));
  CHECK(coords.y == doctest::Approx(5).epsilon(1e-3));
  setF(vp, "position", std::any(SFVec3f{105, 0, 0})); // up, out of the thin side
  ctx.tick(1.0);
  CHECK_FALSE(getF<SFBool>(ps, "isActive"));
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

TEST_SUITE_END();
