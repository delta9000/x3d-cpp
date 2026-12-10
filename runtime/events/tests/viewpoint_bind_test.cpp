#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
// viewpoint_bind_test.cpp — bind-time offset rules
// (ISO/IEC 19775-1 §23.3.1). A ViewpointBindSystem (post-cascade) applies, on each
// bind, the jump / retainUserOffsets / stored-offset rules to the user offset —
// never the authored fields.
// Cases: (1) jump=`FALSE` keeps the effective view continuous across a bind;
// (2) jump=`TRUE` + retainUserOffsets=`FALSE` snaps to the authored pose (offset reset);
// (3) retainUserOffsets=`TRUE` keeps the viewpoint's stored offset on rebind,
//     also when it comes from an enclosing ViewpointGroup (§23.4.7).

#include "ViewpointBindSystem.hpp"
#include "ViewpointOffset.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"

#include "Mat4.hpp"
#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/Viewpoint.hpp"
#include "x3d/nodes/ViewpointGroup.hpp"

#include <any>
#include <cmath>
#include <memory>
#include <string>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::setF;

namespace {
bool feq(float a, float b, float e = 1e-3f) { return std::fabs(a - b) < e; }

// (1) jump=`FALSE` bind keeps the effective view continuous (no jump).
TEST_CASE("viewpoint bind: jump false continuous") {
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 100});
  setF(B, "jump", std::any(SFBool{false}));
  Scene scene; scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene); // binds A (first)
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  // Simulate prior navigation on A: eye nudged to (0,0,5).
  ctx.setViewpointOffset(A.get(), ViewpointOffset{Mat4::translation(SFVec3f{0, 0, -5})});
  ctx.tick(1.0); // capture A's effective cam (0,0,5) as lastCam
  SFVec3f before = ctx.cameraWorldPosition();
  CHECK_MESSAGE((feq(before.z, 5)), ("pre-bind effective eye at (0,0,5)"));

  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(2.0);
  SFVec3f after = ctx.cameraWorldPosition();
  CHECK_MESSAGE((feq(after.z, 5)), ("jump=FALSE: effective view continuous across bind (still 0,0,5)"));
  CHECK_MESSAGE((feq(B->getPosition().z, 100)), ("BIND-01: B authored pose pristine"));
}

// (2) jump=`TRUE` + retainUserOffsets=`FALSE` snaps to authored pose (offset reset).
TEST_CASE("viewpoint bind: jump true snaps") {
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 100});
  Scene scene; scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.setViewpointOffset(A.get(), ViewpointOffset{Mat4::translation(SFVec3f{0, 0, -5})});
  ctx.tick(1.0);

  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(2.0);
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 100)), ("jump=TRUE: snap to B authored (0,0,100)"));
  ctx.postEvent(A.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(3.0);
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 10)), ("jump=TRUE + retain=FALSE: rebind A resets offset -> authored (0,0,10)"));
}

// (3) retainUserOffsets=`TRUE` keeps the stored offset on rebind.
TEST_CASE("viewpoint bind: retain user offsets") {
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  setF(A, "retainUserOffsets", std::any(SFBool{true}));
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 100});
  Scene scene; scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.setViewpointOffset(A.get(), ViewpointOffset{Mat4::translation(SFVec3f{0, 0, -5})});
  ctx.tick(1.0);
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(2.0);
  ctx.postEvent(A.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(3.0);
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 5)), ("retainUserOffsets=TRUE: rebind A keeps stored offset (0,0,5)"));
}

// (3b) an enclosing ViewpointGroup's retainUserOffsets=`TRUE` applies to its viewpoints.
TEST_CASE("viewpoint bind: ViewpointGroup retainUserOffsets") {
  bool retain = true;
  SUBCASE("retain the stored offset") {}
  SUBCASE("return to the authored pose") { retain = false; }
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto G = std::make_shared<ViewpointGroup>();
  setF(G, "retainUserOffsets", std::any(SFBool{retain}));
  G->setChildren(MFNode{std::static_pointer_cast<X3DNode>(A)});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 100});
  Scene scene; scene.addRootNode(G); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  REQUIRE(ctx.boundViewpoint() == A.get());
  ctx.setViewpointOffset(A.get(), ViewpointOffset{Mat4::translation(SFVec3f{0, 0, -5})});
  ctx.tick(1.0);
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(2.0);
  ctx.postEvent(A.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(3.0);
  CHECK(feq(ctx.cameraWorldPosition().z, retain ? 5.0f : 10.0f));
}

// (4) binding a viewpoint dispatches set_bind to its navigationInfo.
TEST_CASE("viewpoint bind: navigationinfo dispatch") {
  auto ni0 = std::make_shared<NavigationInfo>(); // first -> default bound
  auto ni1 = std::make_shared<NavigationInfo>(); // the viewpoint's navigationInfo
  auto vp = std::make_shared<Viewpoint>(); vp->setPosition(SFVec3f{0, 0, 10});
  vp->setNavigationInfo(std::static_pointer_cast<X3DNode>(ni1));
  Scene scene; scene.addRootNode(ni0); scene.addRootNode(vp);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene); // binds ni0 + vp (defaults)
  attachViewpointBind(ctx);
  ctx.tick(0.0); // onBind(vp) dispatches set_bind to ni1
  ctx.tick(1.0); // the dispatched set_bind drains -> ni1 bound
  CHECK_MESSAGE((ctx.boundNavigationInfo() == ni1.get()), ("BIND-02: binding the viewpoint binds its navigationInfo (ni1)"));
}

// (5) removing a bound viewpoint behaves as set_bind `FALSE` (pop).
TEST_CASE("viewpoint bind: delete detach") {
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 100});
  Scene scene; scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene); // A default
  attachViewpointBind(ctx);
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(0.0);
  CHECK_MESSAGE((ctx.boundViewpoint() == B.get()), ("B bound after set_bind"));
  ctx.removeBoundNode(B.get()); // B deleted -> behaves as set_bind `FALSE`
  CHECK_MESSAGE((ctx.boundViewpoint() == A.get()), ("BIND-06: removing bound B pops the stack -> A bound again"));
}

// (6) a non-teleport bind animates the effective camera over
// transitionTime and emits transitionComplete (not just for `LOOKAT`).
TEST_CASE("viewpoint bind: bind transition") {
  auto nav = std::make_shared<NavigationInfo>(); nav->setTransitionTime(2.0); // `LINEAR` default
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 110});
  Scene scene; scene.addRootNode(nav); scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0); // A bound, cam (0,0,10)

  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(0.0); // bind B at t0=0; transition starts at the old cam
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 10, 5.0f)), ("transition starts near old cam (~10)"));
  ctx.tick(1.0); // t=0.5 over 2s -> ~ halfway (z ~ 60)
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 60, 5.0f)), ("transition halfway (~60)"));
  ctx.tick(2.0); // complete -> drives to B + posts transitionComplete
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 110, 1e-2f)), ("transition ends at B (110)"));
  ctx.tick(2.0); // drain the posted transitionComplete into the field
  CHECK_MESSAGE((nav->getTransitionComplete() == true), ("BIND-05: transitionComplete emitted"));
}

// (7) The transition uses the bound viewpoint's navigationInfo: `TELEPORT`
// jumps instantly even when the outgoing viewpoint uses a slow `LINEAR` transition.
TEST_CASE("viewpoint bind: per viewpoint navinfo teleport") {
  auto nav0 = std::make_shared<NavigationInfo>(); nav0->setTransitionTime(5.0); // bound, slow `LINEAR`
  auto niB = std::make_shared<NavigationInfo>();
  niB->setTransitionType(std::vector<std::string>{"TELEPORT"});
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 110});
  B->setNavigationInfo(std::static_pointer_cast<X3DNode>(niB));
  Scene scene; scene.addRootNode(nav0); scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(0.0); // B's own navInfo is `TELEPORT` -> instant jump (no 5s animation)
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 110)), ("transition uses the binding viewpoint's navigationInfo (TELEPORT -> instant)"));
}

// (8) A rotation-only bind (same eye position, different orientation) still
// animates over transitionTime (the guard must consider orientation, not just
// translation).
TEST_CASE("viewpoint bind: rotation only transition") {
  auto nav = std::make_shared<NavigationInfo>(); nav->setTransitionTime(2.0);
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 10});
  B->setOrientation(SFRotation{0, 1, 0, 3.14159f}); // same eye, looks the other way
  Scene scene; scene.addRootNode(nav); scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(0.0); // bind B; rotation differs -> a transition must start
  ctx.tick(2.0); // complete
  ctx.tick(2.0); // drain transitionComplete
  CHECK_MESSAGE((nav->getTransitionComplete() == true), ("rotation-only bind animates (transition ran, not an instant snap)"));
}

// (9) a pop (set_bind `FALSE` on the bound vp) restores the popped-to
// vp's stored offset (§23.3.1 r6.3), not resetting it like a fresh push.
TEST_CASE("viewpoint bind: pop restores stored offset") {
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 100});
  Scene scene; scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.setViewpointOffset(A.get(), ViewpointOffset{Mat4::translation(SFVec3f{0, 0, -5})});
  ctx.tick(1.0);

  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(2.0);
  CHECK_MESSAGE((ctx.boundViewpoint() == B.get()), ("B bound after push"));

  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{false}));
  ctx.tick(3.0);
  CHECK_MESSAGE((ctx.boundViewpoint() == A.get()), ("A bound after pop"));
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 5)), ("BIND-09: pop restores A's stored offset (0,0,5), not zero"));
}

// (10) A push resets the offset.
TEST_CASE("viewpoint bind: push still resets") {
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 100});
  Scene scene; scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.setViewpointOffset(A.get(), ViewpointOffset{Mat4::translation(SFVec3f{0, 0, -5})});
  ctx.tick(1.0);

  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(2.0);
  ctx.postEvent(A.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(3.0);
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 10)), ("BIND-09 negative control: push A resets offset (0,0,10), NOT restore"));
}

// (11) a pop still animates over transitionTime.
TEST_CASE("viewpoint bind: pop animates over transition time") {
  auto nav = std::make_shared<NavigationInfo>(); nav->setTransitionTime(2.0);
  auto A = std::make_shared<Viewpoint>(); A->setPosition(SFVec3f{0, 0, 10});
  auto B = std::make_shared<Viewpoint>(); B->setPosition(SFVec3f{0, 0, 110});
  Scene scene; scene.addRootNode(nav); scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0); // A bound, cam (0,0,10)
  ctx.setViewpointOffset(A.get(), ViewpointOffset{Mat4::translation(SFVec3f{0, 0, -5})});
  ctx.tick(1.0); // A's cam now (0,0,5), lastCam_=(0,0,5)

  // Push B: animates from (0,0,5) to (0,0,110) over 2s starting at t=1.0
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(1.0);  // bind B; transition starts at old cam (0,0,5)
  ctx.tick(3.0);  // t=(3-1)/2=1.0; complete -> cam at (0,0,110), posts transitionComplete
  ctx.tick(3.0);  // drain transitionComplete; lastCam_=(0,0,110)

  // Reset transitionComplete so we can verify the pop re-emits it.
  nav->emitTransitionComplete(false);

  // Pop B: animates from B's cam (0,0,110) to A's restored cam (0,0,5) over 2s
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{false}));
  ctx.tick(3.0);  // pop; transition starts at B's cam (0,0,110)
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 110, 5.0f)), ("pop transition starts near B's cam (~110)"));
  ctx.tick(4.0);  // t=(4-3)/2=0.5; halfway -> cam ~57.5
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 57.5f, 5.0f)), ("pop transition halfway (~57.5)"));
  ctx.tick(5.0);  // t=(5-3)/2=1.0; complete -> cam at A's restored (0,0,5), posts transitionComplete
  CHECK_MESSAGE((feq(ctx.cameraWorldPosition().z, 5, 1e-2f)), ("pop transition ends at A's stored offset (5)"));
  ctx.tick(5.0);  // drain transitionComplete
  CHECK_MESSAGE((nav->getTransitionComplete() == true), ("BIND-09: pop emits transitionComplete"));
}

} // namespace

TEST_CASE("viewpoint_unbinds_its_navigation_info") {
  auto navA = std::make_shared<NavigationInfo>();
  auto navB = std::make_shared<NavigationInfo>();
  auto A = std::make_shared<Viewpoint>();
  auto B = std::make_shared<Viewpoint>();
  A->setNavigationInfo(std::static_pointer_cast<X3DNode>(navA));
  B->setNavigationInfo(std::static_pointer_cast<X3DNode>(navB));
  Scene scene; scene.addRootNode(navA); scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(1.0);
  ctx.tick(1.0);
  REQUIRE(ctx.boundNavigationInfo() == navB.get());
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{false}));
  ctx.tick(2.0);
  ctx.tick(2.0);
  CHECK(ctx.boundNavigationInfo() == navA.get());
  ctx.postEvent(navA.get(), "set_bind", std::any(SFBool{false}));
  ctx.tick(3.0);
  CHECK(ctx.boundNavigationInfo() != navB.get());
}

TEST_CASE("teleport_transition_signals_complete") {
  auto nav = std::make_shared<NavigationInfo>();
  nav->setTransitionType(std::vector<std::string>{"TELEPORT"});
  auto A = std::make_shared<Viewpoint>();
  auto B = std::make_shared<Viewpoint>();
  B->setPosition(SFVec3f{0, 0, 100});
  Scene scene; scene.addRootNode(nav); scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(1.0);
  ctx.tick(1.0);
  CHECK(nav->getTransitionComplete());
}

TEST_CASE("zero_duration_transition_signals_complete") {
  auto nav = std::make_shared<NavigationInfo>();
  nav->setTransitionTime(0.0);
  auto A = std::make_shared<Viewpoint>();
  auto B = std::make_shared<Viewpoint>();
  B->setPosition(SFVec3f{0, 0, 100});
  Scene scene; scene.addRootNode(nav); scene.addRootNode(A); scene.addRootNode(B);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  ctx.tick(0.0);
  ctx.postEvent(B.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(1.0);
  ctx.tick(1.0);
  CHECK(nav->getTransitionComplete());
}

// §23.3.1: the read binds the first viewpoint, so it binds that viewpoint's
// navigationInfo too, before any event of the first timestamp. An event in
// the first timestamp then acts on that state.
TEST_CASE("viewpoint_navigation_info_binds_during_read") {
  auto first = std::make_shared<NavigationInfo>();
  auto own = std::make_shared<NavigationInfo>();
  auto vp = std::make_shared<Viewpoint>();
  vp->setNavigationInfo(std::static_pointer_cast<X3DNode>(own));
  Scene scene; scene.addRootNode(first); scene.addRootNode(own); scene.addRootNode(vp);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  REQUIRE(ctx.boundNavigationInfo() == own.get());
  CHECK(own->getIsBound());
  CHECK_FALSE(first->getIsBound());
  ctx.postEvent(first.get(), "set_bind", std::any(SFBool{true}));
  ctx.tick(0.0);
  CHECK(ctx.boundNavigationInfo() == first.get());
}

// §23.3.1 and §4.4.8.3: a viewpoint bound and unbound within one timestamp
// passes set_bind TRUE and then FALSE to its navigationInfo, which leaves the
// NavigationInfo stack.
TEST_CASE("viewpoint_bound_and_unbound_in_one_timestamp_unbinds_its_navigation_info") {
  auto own = std::make_shared<NavigationInfo>(); // first encountered, so bound
  auto home = std::make_shared<Viewpoint>();
  auto brief = std::make_shared<Viewpoint>();
  brief->setNavigationInfo(std::static_pointer_cast<X3DNode>(own));
  Scene scene; scene.addRootNode(own); scene.addRootNode(home); scene.addRootNode(brief);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewpointBind(ctx);
  REQUIRE(ctx.boundNavigationInfo() == own.get());
  ctx.postEvent(brief.get(), "set_bind", std::any(SFBool{true}));
  ctx.postEvent(brief.get(), "set_bind", std::any(SFBool{false}));
  ctx.tick(0.0);
  CHECK(ctx.boundViewpoint() == home.get());
  CHECK(ctx.boundNavigationInfo() == nullptr);
}
