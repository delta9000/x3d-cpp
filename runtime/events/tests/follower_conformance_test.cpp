#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
// follower_conformance_test.cpp
// Behavioral-conformance tests for the Followers component runtime (§39):
// FollowerArith ops, DamperSystem (IIR), ChaserSystem (FIR), wiring.
#include "FollowerArith.hpp"
#include "FollowerRegistration.hpp"
#include "FollowerSystem.hpp"
#include "x3d/nodes/CoordinateChaser.hpp"
#include "x3d/nodes/PositionChaser.hpp"
#include "x3d/nodes/OrientationChaser.hpp"
#include "x3d/nodes/OrientationDamper.hpp"
#include "x3d/nodes/PositionDamper.hpp"
#include "x3d/nodes/ScalarChaser.hpp"
#include "x3d/nodes/ScalarDamper.hpp"
#include "X3DExecutionContext.hpp"
#include <cmath>
#include <memory>
#include <numbers>
#include <string>
#include <vector>
using namespace x3d::runtime;
using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::feq;

// One tick of a follower system driven directly, in the context's order:
// dampers hold the destination in beginTick and step in endTick.
template <typename S> void step(S &system, double now, X3DExecutionContext &ctx) {
  system.beginTick(now, ctx);
  system.update(now, ctx);
  system.endTick(now, ctx);
}

TEST_CASE("Followers publish one value on equal-value initialization") {
  auto verify = [](auto &node, auto &system) {
    X3DExecutionContext ctx;
    std::vector<std::string> events;
    std::vector<float> values;
    ctx.addFieldWriteListener([&](const FieldAddress &address) {
      if (address.node != &node) return;
      events.push_back(address.field);
      if (address.field == "value_changed") values.push_back(node.getValue_changed());
    });
    node.setInitialValueUnchecked(7.f);
    node.setInitialDestinationUnchecked(7.f);
    system.attach(&node, ctx);
    CHECK(node.getValue_changed() == 7.f);
    CHECK_FALSE(node.getIsActive());
    ctx.tick(0.0);
    CHECK(events == std::vector<std::string>{"value_changed"});
    CHECK(values == std::vector<float>{7.f});
    step(system, 1.0, ctx);
    ctx.tick(1.0);
    CHECK(events == std::vector<std::string>{"value_changed"});
  };
  SUBCASE("Damper") {
    ScalarDamper node;
    DamperSystem<ScalarDamper, float> system;
    verify(node, system);
  }
  SUBCASE("Chaser") {
    ScalarChaser node;
    ChaserSystem<ScalarChaser, float> system;
    verify(node, system);
  }
}

TEST_CASE("Followers activate before animating unequal initial values") {
  auto verify = [](auto &node, auto &system) {
    X3DExecutionContext ctx;
    std::vector<std::string> events;
    ctx.addFieldWriteListener([&](const FieldAddress &address) {
      if (address.node == &node) events.push_back(address.field);
    });
    node.setInitialValueUnchecked(7.f);
    node.setInitialDestinationUnchecked(9.f);
    system.attach(&node, ctx);
    CHECK(node.getIsActive());
    ctx.tick(0.0);
    REQUIRE(events == std::vector<std::string>{"isActive"});
    step(system, 0.0, ctx); // the transition starts at the first update
    ctx.process(); // drain the first sample before advancing to the next timestamp
    step(system, 0.1, ctx);
    ctx.tick(0.1);
    REQUIRE(events.size() >= 2);
    CHECK(events.front() == "isActive");
    CHECK(events.back() == "value_changed");
    CHECK(node.getValue_changed() > 7.f);
    CHECK(node.getValue_changed() < 9.f);
  };
  SUBCASE("Damper") {
    ScalarDamper node;
    DamperSystem<ScalarDamper, float> system;
    verify(node, system);
  }
  SUBCASE("Chaser") {
    ScalarChaser node;
    ChaserSystem<ScalarChaser, float> system;
    verify(node, system);
  }
}

TEST_CASE("Damper zero tolerance completes on exact agreement after a routed reset") {
  ScalarDamper src;
  ScalarDamper exact;
  ScalarDamper defaultCutoff;
  X3DExecutionContext ctx;
  auto system = std::make_shared<DamperSystem<ScalarDamper, float>>();
  for (ScalarDamper *node : {&exact, &defaultCutoff}) {
    node->setInitialValueUnchecked(0.f);
    node->setInitialDestinationUnchecked(0.0005f);
    node->setOrderUnchecked(1);
    node->setTauUnchecked(1.0);
  }
  exact.setTolerance(0.f);
  defaultCutoff.setTolerance(-1.f);
  system->attach(&exact, ctx);
  system->attach(&defaultCutoff, ctx);
  ctx.addSystem(system);
  ctx.addRoute({&src, "value_changed"}, {&exact, "set_value"});

  ctx.tick(0.0);
  CHECK(exact.getIsActive());
  CHECK(exact.getValue_changed() == 0.f);
  CHECK_FALSE(defaultCutoff.getIsActive());
  CHECK(defaultCutoff.getValue_changed() == 0.0005f);

  ctx.postOutputEvent(&src, "value_changed", 0.0005f);
  ctx.tick(0.5);
  CHECK_FALSE(exact.getIsActive());
  CHECK(exact.getValue_changed() == 0.0005f);
  ctx.tick(1.0);
  CHECK_FALSE(exact.getIsActive());
}

TEST_CASE("follower conformance: arith") {
  // float
  CHECK_MESSAGE((feq(FollowerArith<float>::lerp(0.f,10.f,0.25f), 2.5f)), ("float lerp"));
  CHECK_MESSAGE((feq(FollowerArith<float>::dist(1.f,4.f), 3.f)), ("float dist"));
  // SFVec3f
  SFVec3f a{0,0,0}, b{2,4,6};
  auto m = FollowerArith<SFVec3f>::lerp(a,b,0.5f);
  CHECK_MESSAGE((feq(m.x,1)&&feq(m.y,2)&&feq(m.z,3)), ("vec3 lerp"));
  CHECK_MESSAGE((feq(FollowerArith<SFVec3f>::dist(a,b), std::sqrt(56.f), 1e-3f)), ("vec3 dist"));
  // SFColor
  SFColor c0{0,0,0}, c1{1,1,1};
  auto cm = FollowerArith<SFColor>::lerp(c0,c1,0.5f);
  CHECK_MESSAGE((feq(cm.r,0.5f)&&feq(cm.g,0.5f)&&feq(cm.b,0.5f)), ("color lerp"));
  // SFVec2f
  SFVec2f v0{0,0}, v1{4,8}; auto vm=FollowerArith<SFVec2f>::lerp(v0,v1,0.25f);
  CHECK_MESSAGE((feq(vm.x,1)&&feq(vm.y,2)), ("vec2 lerp"));
  // SFRotation: slerp end-points + stays unit, dist=angle
  SFRotation r0{0,1,0,0.f}, r1{0,1,0,1.5707963f};
  auto re = FollowerArith<SFRotation>::lerp(r0,r1,1.0f);
  CHECK_MESSAGE((feq(re.angle,1.5707963f,1e-3f)), ("rotation slerp reaches end angle"));
  CHECK_MESSAGE((FollowerArith<SFRotation>::dist(r0,r1) > 1.4f), ("rotation dist ~ angle"));
  CHECK_MESSAGE((FollowerArith<SFRotation>::dist(r0,r0) < 1e-4f), ("rotation dist zero when equal"));
  // MFVec3f element-wise; output adopts b's length
  MFVec3f ma{{0,0,0},{0,0,0}}, mb{{2,2,2},{4,4,4}};
  auto mm = FollowerArith<MFVec3f>::lerp(ma,mb,0.5f);
  CHECK_MESSAGE((mm.size()==2 && feq(mm[0].x,1)&&feq(mm[1].x,2)), ("MFVec3f element-wise lerp"));
  CHECK_MESSAGE((FollowerArith<MFVec3f>::dist(ma,mb) > 0.f), ("MFVec3f dist nonzero"));
  // MFVec2f
  MFVec2f na{{0,0}}, nb{{4,4}};
  auto nm = FollowerArith<MFVec2f>::lerp(na,nb,0.5f);
  CHECK_MESSAGE((nm.size()==1 && feq(nm[0].x,2)), ("MFVec2f element-wise lerp"));
}

TEST_CASE("follower conformance: damper") {
  X3DExecutionContext ctx;
  // order-1, tau=0.3 scalar -> 1; sample at t=tau => ~0.6321.
  // tolerance defaults to -1 (no finite tolerance), so omit the setter call.
  auto sd = std::make_shared<ScalarDamper>();
  sd->setOrderUnchecked(1); sd->setTauUnchecked(0.3);
  sd->setInitialValueUnchecked(0.0f); sd->setInitialDestinationUnchecked(0.0f);
  DamperSystem<ScalarDamper, float> dsys;
  dsys.attach(sd.get(), ctx);
  sd->onSet_destination(1.0f);            // begin transition to 1
  step(dsys, 0.0, ctx);                  // the transition starts here
  // tick at dt=0.3 once: out ~ 0.6321
  step(dsys, 0.3, ctx);
  CHECK_MESSAGE((feq(sd->getValue_changed(), 0.6321f, 5e-3f)), ("damper order1 reaches ~63.2% at t=tau"));
  CHECK_MESSAGE((sd->getIsActive()==true), ("damper active during transition"));
  // continue: asymptotes upward toward 1
  for(double t=0.6;t<=3.0;t+=0.3) step(dsys, t, ctx);
  CHECK_MESSAGE((sd->getValue_changed() > 0.95f), ("damper asymptotes toward destination"));

  // order=0 OR tau=0 => passthrough (immediate).
  auto sp = std::make_shared<ScalarDamper>();
  sp->setOrderUnchecked(0); sp->setTauUnchecked(0.3);
  sp->setInitialValueUnchecked(0.0f); sp->setInitialDestinationUnchecked(0.0f);
  DamperSystem<ScalarDamper, float> psys; psys.attach(sp.get(), ctx);
  sp->onSet_destination(5.0f); step(psys, 0.016, ctx);
  CHECK_MESSAGE((feq(sp->getValue_changed(), 5.0f)), ("damper order0 forwards destination immediately"));

  // set_value jumps + stops.
  auto sv = std::make_shared<ScalarDamper>();
  sv->setOrderUnchecked(3); sv->setTauUnchecked(0.3);
  DamperSystem<ScalarDamper, float> vsys; vsys.attach(sv.get(), ctx);
  sv->onSet_destination(1.0f); step(vsys, 0.1, ctx);
  sv->onSet_value(9.0f);
  CHECK_MESSAGE((feq(sv->getValue_changed(), 9.0f)), ("damper set_value jumps to value"));
  CHECK_MESSAGE((sv->getIsActive()==false), ("damper set_value stops transition"));
  // 39.3.3: the output then moves towards the destination that is still set.
  step(vsys, 0.2, ctx);
  CHECK_MESSAGE((sv->getIsActive()==true), ("damper restarts towards the destination on the next tick"));
  CHECK_MESSAGE((sv->getValue_changed() < 9.0f && sv->getValue_changed() > 1.0f), ("damper moves from the set value towards the destination"));
  for (double t = 0.3; t <= 8.0; t += 0.1) step(vsys, t, ctx);
  CHECK_MESSAGE((feq(sv->getValue_changed(), 1.0f)), ("damper reaches the destination after set_value"));
  CHECK_MESSAGE((sv->getIsActive()==false), ("damper ends the restarted transition"));
  // set_value equal to the destination leaves nothing to animate.
  sv->onSet_destination(4.0f); step(vsys, 8.1, ctx);
  sv->onSet_value(4.0f); step(vsys, 8.2, ctx);
  CHECK_MESSAGE((feq(sv->getValue_changed(), 4.0f) && sv->getIsActive()==false), ("damper set_value at the destination stops"));

  // determinism: two identical runs match.
  auto run=[&](){ auto n=std::make_shared<ScalarDamper>(); n->setOrderUnchecked(3); n->setTauUnchecked(0.3);
    DamperSystem<ScalarDamper,float> s; s.attach(n.get(),ctx); n->onSet_destination(1.0f);
    for(double t=0.1;t<=2.0;t+=0.1) { step(s, t,ctx); } return n->getValue_changed(); };
  CHECK_MESSAGE((feq(run(), run(), 1e-6f)), ("damper deterministic"));

  // initial-transition path: initialValue != initialDestination => isActive `TRUE` on attach.
  {
    X3DExecutionContext ctx2;
    auto si = std::make_shared<ScalarDamper>();
    si->setOrderUnchecked(1); si->setTauUnchecked(0.3);
    si->setInitialValueUnchecked(0.0f); si->setInitialDestinationUnchecked(5.0f);
    DamperSystem<ScalarDamper, float> isys; isys.attach(si.get(), ctx2);
    CHECK_MESSAGE((si->getIsActive()==true), ("damper initial-transition emits isActive TRUE on attach"));
  }

  // Vec3 type works through the same template.
  auto pd = std::make_shared<PositionDamper>();
  pd->setOrderUnchecked(2); pd->setTauUnchecked(0.2);
  DamperSystem<PositionDamper, SFVec3f> p3; p3.attach(pd.get(), ctx);
  pd->onSet_destination(SFVec3f{10,0,0});
  for(double t=0.1;t<=3.0;t+=0.1) step(p3, t, ctx);
  CHECK_MESSAGE((pd->getValue_changed().x > 9.5f), ("PositionDamper converges in x"));
}

TEST_CASE("follower conformance: chaser") {
  X3DExecutionContext ctx;
  // D=1 ->1: reaches exactly 1.0 at t=1.0, ~0.5 at t=0.5.
  auto sc = std::make_shared<ScalarChaser>();
  sc->setDurationUnchecked(1.0);
  sc->setInitialValueUnchecked(0.0f); sc->setInitialDestinationUnchecked(0.0f);
  ChaserSystem<ScalarChaser, float> cs; cs.attach(sc.get(), ctx);
  sc->onSet_destination(1.0f);            // event at t=0 (first update establishes start time)
  step(cs, 0.0, ctx);
  step(cs, 0.5, ctx);
  CHECK_MESSAGE((feq(sc->getValue_changed(), 0.5f, 1e-2f)), ("chaser ~0.5 mid-transition"));
  step(cs, 0.25, ctx);
  const float quarter = (1.0f - std::cos(std::numbers::pi_v<float> * 0.25f)) * 0.5f;
  CHECK_MESSAGE((feq(sc->getValue_changed(), quarter)), ("chaser cosine response at 25 percent"));
  step(cs, 0.5, ctx);
  step(cs, 1.0, ctx);
  CHECK_MESSAGE((feq(sc->getValue_changed(), 1.0f, 1e-3f)), ("chaser reaches destination exactly at duration"));
  CHECK_MESSAGE((sc->getIsActive()==false), ("chaser inactive after duration"));

  // A second event adds its own cosine-shaped transition while the first settles.
  auto rc = std::make_shared<ScalarChaser>(); rc->setDurationUnchecked(1.0);
  ChaserSystem<ScalarChaser, float> rs; rs.attach(rc.get(), ctx);
  rc->onSet_destination(1.0f); step(rs, 0.0, ctx); step(rs, 0.5, ctx); // output ~0.5
  rc->onSet_destination(2.0f);
  step(rs, 1.0, ctx);
  CHECK_MESSAGE((feq(rc->getValue_changed(), 1.5f, 1e-2f)), ("chaser superposes completed first tap and active second tap"));
  step(rs, 1.5, ctx);
  CHECK_MESSAGE((feq(rc->getValue_changed(), 2.0f, 1e-2f)), ("chaser reaches new dest duration after last event"));

  // Two destination changes within D add independent R-weighted FIR taps.
  {
    auto overlap = std::make_shared<ScalarChaser>(); overlap->setDurationUnchecked(1.0);
    ChaserSystem<ScalarChaser,float> os; os.attach(overlap.get(), ctx);
    overlap->onSet_destination(1.0f); step(os, 0.0, ctx);
    step(os, 0.25, ctx); overlap->onSet_destination(2.0f);
    step(os, 0.5, ctx);
    const float secondTap = (1.0f - std::cos(std::numbers::pi_v<float> * 0.25f)) * 0.5f;
    CHECK_MESSAGE((feq(overlap->getValue_changed(), 0.5f + secondTap)), ("chaser overlapping taps use the spec response"));
  }

  // Orientation taps compose quaternion deltas and slerp by the cosine response.
  {
    X3DExecutionContext octx;
    auto orientation = std::make_shared<OrientationChaser>();
    orientation->setDurationUnchecked(1.0);
    ChaserSystem<OrientationChaser, SFRotation> os;
    os.attach(orientation.get(), octx);
    const SFRotation start{0,0,1,0.0f}, destination{0,0,1,1.5707963f};
    orientation->onSet_destination(destination);
    step(os, 0.0, octx); step(os, 0.5, octx);
    auto middle = orientation->getValue_changed();
    auto expected = FollowerArith<SFRotation>::lerp(start, destination, 0.5f);
    CHECK_MESSAGE((feq(middle.angle, expected.angle, 1e-3f) && feq(std::fabs(middle.z), 1.0f)), ("OrientationChaser midpoint uses cosine-weighted slerp and unit axis"));

    orientation->onSet_destination(SFRotation{0,0,1,3.1415926f});
    step(os, 0.75, octx);
    auto overlapped = orientation->getValue_changed();
    float axisLength = std::sqrt(overlapped.x*overlapped.x + overlapped.y*overlapped.y + overlapped.z*overlapped.z);
    CHECK_MESSAGE((std::isfinite(overlapped.angle) && feq(axisLength, 1.0f, 1e-3f)), ("OrientationChaser overlapping quaternion taps keep a valid unit axis"));
  }

  // set_value jumps.
  auto vc = std::make_shared<ScalarChaser>(); vc->setDurationUnchecked(1.0);
  ChaserSystem<ScalarChaser, float> vs; vs.attach(vc.get(), ctx);
  vc->onSet_destination(1.0f); step(vs, 0.0, ctx); step(vs, 0.3, ctx);
  vc->onSet_value(7.0f);
  CHECK_MESSAGE((feq(vc->getValue_changed(), 7.0f)), ("chaser set_value jumps"));
  CHECK_MESSAGE((vc->getIsActive()==false), ("chaser set_value stops the transition"));
  // 39.3.3: the output then moves towards the destination that is still set,
  // over one duration measured from set_value.
  step(vs, 0.8, ctx);
  CHECK_MESSAGE((vc->getIsActive()==true), ("chaser restarts towards the destination on the next tick"));
  CHECK_MESSAGE((feq(vc->getValue_changed(), 4.0f, 1e-3f)), ("chaser is halfway from the set value half a duration later"));
  step(vs, 1.3, ctx);
  CHECK_MESSAGE((feq(vc->getValue_changed(), 1.0f) && vc->getIsActive()==false), ("chaser reaches the destination one duration after set_value"));
  // An idle chaser given a value away from its destination starts at once.
  vc->onSet_value(3.0f);
  CHECK_MESSAGE((vc->getIsActive()==true), ("idle chaser set_value starts a transition"));
  step(vs, 2.3, ctx);
  CHECK_MESSAGE((feq(vc->getValue_changed(), 1.0f) && vc->getIsActive()==false), ("idle chaser returns to the destination"));

  // Vec3 reaches.
  auto pc = std::make_shared<PositionChaser>(); pc->setDurationUnchecked(1.0);
  ChaserSystem<PositionChaser, SFVec3f> ps; ps.attach(pc.get(), ctx);
  pc->onSet_destination(SFVec3f{4,0,0}); step(ps, 0.0, ctx); step(ps, 1.0, ctx);
  CHECK_MESSAGE((feq(pc->getValue_changed().x, 4.0f, 1e-2f)), ("PositionChaser reaches dest at duration"));

  // determinism.
  auto run=[&](){ auto n=std::make_shared<ScalarChaser>(); n->setDurationUnchecked(1.0);
    ChaserSystem<ScalarChaser,float> s; s.attach(n.get(),ctx); n->onSet_destination(1.0f);
    for(double t=0.0;t<=1.0;t+=0.1) { step(s, t,ctx); } return n->getValue_changed(); };
  CHECK_MESSAGE((feq(run(), run(), 1e-6f)), ("chaser deterministic"));

  // initial-transition path: initialValue != initialDestination => isActive `TRUE` on attach.
  {
    X3DExecutionContext ctx2;
    auto ic = std::make_shared<ScalarChaser>();
    ic->setDurationUnchecked(1.0);
    ic->setInitialValueUnchecked(0.0f); ic->setInitialDestinationUnchecked(5.0f);
    ChaserSystem<ScalarChaser, float> isys; isys.attach(ic.get(), ctx2);
    CHECK_MESSAGE((ic->getIsActive()==true), ("chaser initial-transition emits isActive TRUE on attach"));
  }
}

TEST_CASE("follower conformance: mf followers") {
  // CoordinateDamper (MFVec3f): length-1 seed → length-2 destination
  {
    X3DExecutionContext ctx;
    auto cd = std::make_shared<CoordinateDamper>();
    // Seed with length-1 initial (default-ish), order 2, tau 0.2.
    cd->setInitialValueUnchecked(MFVec3f{{0,0,0}});
    cd->setOrderUnchecked(2);
    cd->setTauUnchecked(0.2);
    DamperSystem<CoordinateDamper, MFVec3f> dsys;
    dsys.attach(cd.get(), ctx);
    // Destination is length 2 — exercises the reshape path.
    cd->onSet_destination(MFVec3f{{10,0,0},{0,10,0}});
    // Run ~3 s (well beyond 5τ=1s) — must converge.
    for (double t = 0.05; t <= 3.0; t += 0.05) step(dsys, t, ctx);
    auto val = cd->getValue_changed();
    CHECK_MESSAGE((val.size() == 2), ("CoordinateDamper MF output size == 2 after reshape"));
    CHECK_MESSAGE((val.size() >= 1 && val[0].x > 9.5f), ("CoordinateDamper MF element [0].x converges"));
    CHECK_MESSAGE((val.size() >= 2 && val[1].y > 9.5f), ("CoordinateDamper MF element [1].y converges"));
    CHECK_MESSAGE((cd->getIsActive() == false), ("CoordinateDamper MF isActive false after convergence (no hang)"));
  }

  // CoordinateDamper: matching-length (2→2) converges element-wise
  {
    X3DExecutionContext ctx;
    auto cd = std::make_shared<CoordinateDamper>();
    cd->setInitialValueUnchecked(MFVec3f{{0,0,0},{0,0,0}});
    cd->setOrderUnchecked(2);
    cd->setTauUnchecked(0.2);
    DamperSystem<CoordinateDamper, MFVec3f> dsys;
    dsys.attach(cd.get(), ctx);
    cd->onSet_destination(MFVec3f{{5,0,0},{0,5,0}});
    for (double t = 0.05; t <= 3.0; t += 0.05) step(dsys, t, ctx);
    auto val = cd->getValue_changed();
    CHECK_MESSAGE((val.size() == 2), ("CoordinateDamper matching-length output size == 2"));
    CHECK_MESSAGE((val.size() >= 1 && val[0].x > 4.8f), ("CoordinateDamper matching-length [0].x converges"));
    CHECK_MESSAGE((val.size() >= 2 && val[1].y > 4.8f), ("CoordinateDamper matching-length [1].y converges"));
    CHECK_MESSAGE((cd->getIsActive() == false), ("CoordinateDamper matching-length isActive false"));
  }

  // CoordinateChaser (MFVec3f): length-1 seed → length-2 destination
  {
    X3DExecutionContext ctx;
    auto cc = std::make_shared<CoordinateChaser>();
    cc->setDurationUnchecked(1.0);
    ChaserSystem<CoordinateChaser, MFVec3f> csys;
    csys.attach(cc.get(), ctx);
    cc->onSet_destination(MFVec3f{{4,0,0},{0,4,0}});
    step(csys, 0.0, ctx);
    step(csys, 1.0, ctx);
    auto val = cc->getValue_changed();
    CHECK_MESSAGE((val.size() == 2), ("CoordinateChaser MF output size == 2"));
    CHECK_MESSAGE((val.size() >= 1 && feq(val[0].x, 4.0f, 1e-2f)), ("CoordinateChaser MF element [0].x reaches dest"));
    CHECK_MESSAGE((val.size() >= 2 && feq(val[1].y, 4.0f, 1e-2f)), ("CoordinateChaser MF element [1].y reaches dest"));
    CHECK_MESSAGE((cc->getIsActive() == false), ("CoordinateChaser MF isActive false after duration"));
  }

  // ChaserSystem: duration=0 snaps immediately
  {
    X3DExecutionContext ctx;
    auto sc = std::make_shared<ScalarChaser>();
    sc->setDurationUnchecked(0.0);
    ChaserSystem<ScalarChaser, float> csys;
    csys.attach(sc.get(), ctx);
    sc->onSet_destination(7.0f);
    step(csys, 0.0, ctx);
    CHECK_MESSAGE((feq(sc->getValue_changed(), 7.0f)), ("chaser duration=0 snaps immediately"));
    CHECK_MESSAGE((sc->getIsActive() == false), ("chaser duration=0 isActive false after snap"));
  }

  // ChaserSystem initial re-base: mid-transition set_destination re-bases from current output
  {
    X3DExecutionContext ctx;
    auto sc = std::make_shared<ScalarChaser>();
    sc->setDurationUnchecked(1.0);
    sc->setInitialValueUnchecked(0.0f);
    sc->setInitialDestinationUnchecked(10.0f); // initial active transition
    ChaserSystem<ScalarChaser, float> csys;
    csys.attach(sc.get(), ctx); // initiallyActive=true, started=true
    // Advance partway through the initial transition (~50% at t=0.5)
    step(csys, 0.0, ctx);
    step(csys, 0.5, ctx);
    float midVal = sc->getValue_changed(); // ~5.0
    // Now fire a new destination — should re-base from midVal, not from initialValue (0)
    sc->onSet_destination(20.0f);
    step(csys, 0.5, ctx); // immediately after re-base: f~0, output ~midVal
    float afterRebase = sc->getValue_changed();
    // Must not jump backward to near 0; should be close to midVal
    CHECK_MESSAGE((afterRebase >= midVal - 1.0f), ("chaser initial re-base does not backward-jump"));
    step(csys, 1.5, ctx); // 1s after re-base event at t=0.5 → reaches 20
    CHECK_MESSAGE((feq(sc->getValue_changed(), 20.0f, 1e-2f)), ("chaser initial re-base reaches new dest"));
  }
}

TEST_CASE("follower conformance: wiring") {
  // makeFollowerSystems registers all 14 (sanity: non-empty, attaches a damper).
  auto systems = makeFollowerSystems();
  CHECK_MESSAGE((systems.size() == 14), ("makeFollowerSystems registers all 14 follower systems"));
  X3DExecutionContext ctx;
  auto pd = std::make_shared<PositionDamper>();
  pd->setOrderUnchecked(2); pd->setTauUnchecked(0.2);
  bool lit = false;
  for (auto &s : systems) s->attach(pd.get(), ctx);   // exactly one system claims it
  pd->onSet_destination(SFVec3f{5,0,0});
  for (auto &s : systems) for (double t=0.1;t<=3.0;t+=0.1) step(*s, t, ctx);
  lit = pd->getValue_changed().x > 4.5f;
  CHECK_MESSAGE((lit), ("a PositionDamper attached via makeFollowerSystems behaves (was inert)"));
}


TEST_CASE("Followers start at the first tick whatever the clock origin") {
  constexpr double t0 = 1.7e9; // an epoch-seconds host clock
  SUBCASE("Damper") {
    X3DExecutionContext ctx;
    ScalarDamper node;
    node.setOrderUnchecked(1);
    node.setTauUnchecked(0.3);
    node.setInitialValueUnchecked(0.f);
    node.setInitialDestinationUnchecked(1.f);
    DamperSystem<ScalarDamper, float> system;
    system.attach(&node, ctx);
    step(system, t0, ctx);
    CHECK(node.getValue_changed() < 0.01f);
    CHECK(node.getIsActive());
  }
  SUBCASE("Chaser") {
    X3DExecutionContext ctx;
    ScalarChaser node;
    node.setDurationUnchecked(1.0);
    node.setInitialValueUnchecked(0.f);
    node.setInitialDestinationUnchecked(1.f);
    ChaserSystem<ScalarChaser, float> system;
    system.attach(&node, ctx);
    step(system, t0, ctx);
    CHECK(node.getValue_changed() < 0.01f);
    step(system, t0 + 0.5, ctx);
    CHECK(feq(node.getValue_changed(), 0.5f, 1e-3f));
  }
}

TEST_CASE("Chaser bounds its overlapping transitions") {
  X3DExecutionContext ctx;
  ScalarChaser node;
  node.setDurationUnchecked(1.0e6);
  ChaserSystem<ScalarChaser, float> system;
  system.attach(&node, ctx);
  step(system, 0.0, ctx);
  for (int i = 1; i <= 5000; ++i) {
    node.onSet_destination(static_cast<float>(i));
    step(system, i * 0.001, ctx);
  }
  // The oldest transitions completed early; the output stays finite and in range.
  CHECK(std::isfinite(node.getValue_changed()));
  CHECK(node.getValue_changed() <= 5000.f);
  CHECK(node.getValue_changed() > 0.f);
}

TEST_CASE("CoordinateChaser ends older transitions early once they hold too many elements") {
  // Two overlapping transitions of 2^21 + 1 points each exceed the 2^22
  // elements a Chaser keeps, so the first completes at once: the output is
  // already at its destination while the second has barely started.
  const std::size_t n = (std::size_t{1} << 21) + 1;
  CoordinateChaser node;
  node.setDurationUnchecked(10.0);
  node.setInitialValueUnchecked(MFVec3f(n, SFVec3f{0, 0, 0}));
  node.setInitialDestinationUnchecked(MFVec3f(n, SFVec3f{0, 0, 0}));
  ChaserSystem<CoordinateChaser, MFVec3f> system;
  X3DExecutionContext ctx;
  system.attach(&node, ctx);
  step(system, 0.0, ctx);
  node.onSet_destination(MFVec3f(n, SFVec3f{1, 1, 1}));
  step(system, 0.1, ctx);
  node.onSet_destination(MFVec3f(n, SFVec3f{2, 2, 2}));
  step(system, 0.2, ctx);
  REQUIRE(node.getValue_changed().size() == n);
  CHECK(node.getValue_changed().front().x == doctest::Approx(1.0).epsilon(0.01));
}

TEST_CASE("Orientation followers treat equal non-axis-aligned rotations as zero distance") {
  const SFRotation rA{0.00769033423f, 0.184794217f, -0.982747138f, 2.8791945f};
  const SFRotation rB{-0.0639033169f, -0.371704817f, 0.926148951f, -2.1199441f};
  const SFRotation rAFlip{-rA.x, -rA.y, -rA.z, -rA.angle};

  CHECK(FollowerArith<SFRotation>::dist(rA, rA) == 0.0f);
  CHECK(FollowerArith<SFRotation>::dist(rB, rB) == 0.0f);
  CHECK(FollowerArith<SFRotation>::dist(rA, rAFlip) == doctest::Approx(0.0f).epsilon(1e-6f));

  SUBCASE("OrientationDamper stays inactive on equal init and settles on converge") {
    OrientationDamper node;
    node.setOrderUnchecked(1);
    node.setTauUnchecked(0.125);
    node.setTolerance(0.02f);
    node.setInitialValueUnchecked(rA);
    node.setInitialDestinationUnchecked(rA);
    DamperSystem<OrientationDamper, SFRotation> system;
    X3DExecutionContext ctx;
    system.attach(&node, ctx);
    CHECK_FALSE(node.getIsActive());
    step(system, 0.0, ctx);
    CHECK_FALSE(node.getIsActive());

    node.onSet_destination(rB);
    CHECK(node.getIsActive());
    step(system, 0.0, ctx);
    for (int i = 1; i <= 40; ++i)
      step(system, i * 0.03125, ctx);
    CHECK_FALSE(node.getIsActive());
  }

  SUBCASE("OrientationChaser stays inactive on equal init") {
    OrientationChaser node;
    node.setDurationUnchecked(0.5);
    node.setInitialValueUnchecked(rB);
    node.setInitialDestinationUnchecked(rB);
    ChaserSystem<OrientationChaser, SFRotation> system;
    X3DExecutionContext ctx;
    system.attach(&node, ctx);
    CHECK_FALSE(node.getIsActive());
    step(system, 0.0, ctx);
    CHECK_FALSE(node.getIsActive());
  }
}

TEST_CASE("OrientationChaser simultaneous inputs interpolate directly from the reset value") {
  const SFRotation oldDestination{1, 0, 0, 1.3f};
  const SFRotation reset{0, 0, 1, 0.7f};
  const SFRotation destination{0, 1, 0, 1.8f};
  using Arith = FollowerArith<SFRotation>;
  const auto midpoint = Arith::lerp(reset, destination, 0.5f);

  for (const bool resetFirst : {false, true}) {
    CAPTURE(resetFirst);
    OrientationChaser node;
    node.setInitialDestinationUnchecked(oldDestination);
    ChaserSystem<OrientationChaser, SFRotation> system;
    X3DExecutionContext ctx;
    system.attach(&node, ctx);
    step(system, 0, ctx);
    system.beginTick(0.25, ctx);
    if (resetFirst) {
      node.onSet_value(reset);
      node.onSet_destination(destination);
    } else {
      node.onSet_destination(destination);
      node.onSet_value(reset);
    }
    system.endTick(0.25, ctx);
    CHECK(Arith::dist(node.getValue_changed(), reset) < 1e-5f);
    CHECK_FALSE(node.getIsActive());
    step(system, 0.75, ctx);
    CHECK(Arith::dist(node.getValue_changed(), midpoint) < 1e-5f);
    CHECK(node.getIsActive());
    step(system, 1.25, ctx);
    CHECK(Arith::dist(node.getValue_changed(), destination) < 1e-5f);
    CHECK_FALSE(node.getIsActive());
  }
}

TEST_CASE("Dampers of large values reach the destination") {
  // A frame's last steps are smaller than a float step of these values.
  X3DExecutionContext ctx;
  PositionDamper earth;
  earth.setInitialValueUnchecked({6378000, 0, 0});
  earth.setInitialDestinationUnchecked({6378100, 1, 0});
  ScalarDamper exact; // tolerance 0 ends once no float output can differ
  exact.setInitialDestinationUnchecked(1.f);
  exact.setTolerance(0.f);
  OrientationDamper turn;
  turn.setInitialValueUnchecked({0, 1, 0, 0});
  turn.setInitialDestinationUnchecked({0, 1, 0, 3});
  turn.setTolerance(0.f);
  DamperSystem<PositionDamper, SFVec3f> positions;
  DamperSystem<ScalarDamper, float> scalars;
  DamperSystem<OrientationDamper, SFRotation> rotations;
  positions.attach(&earth, ctx);
  scalars.attach(&exact, ctx);
  rotations.attach(&turn, ctx);
  for (int i = 0; i < 900; ++i) {
    step(positions, i / 60.0, ctx);
    step(scalars, i / 60.0, ctx);
    step(rotations, i / 60.0, ctx);
  }
  CHECK_FALSE(earth.getIsActive());
  CHECK((earth.getValue_changed() == SFVec3f{6378100, 1, 0}));
  CHECK_FALSE(exact.getIsActive());
  CHECK(exact.getValue_changed() == 1.f);
  CHECK_FALSE(turn.getIsActive());
  CHECK(feq(turn.getValue_changed().angle, 3.f, 1e-5f));
}

TEST_CASE("Followers run on a clock below zero") {
  for (const double t0 : {-1.0, -100.0}) {
    CAPTURE(t0);
    X3DExecutionContext ctx;
    ScalarChaser chaser;
    chaser.setDurationUnchecked(1.0);
    chaser.setInitialDestinationUnchecked(1.f);
    ScalarDamper damper;
    damper.setInitialDestinationUnchecked(1.f);
    ChaserSystem<ScalarChaser, float> chasers;
    DamperSystem<ScalarDamper, float> dampers;
    chasers.attach(&chaser, ctx);
    dampers.attach(&damper, ctx);
    for (int i = 0; i <= 2; ++i) {
      step(chasers, t0 + i * 0.25, ctx);
      step(dampers, t0 + i * 0.25, ctx);
    }
    CHECK(feq(chaser.getValue_changed(), 0.5f, 1e-3f));
    CHECK(damper.getValue_changed() > 0.1f);
  }
}

TEST_CASE("A damper destination sent before the first tick starts there") {
  X3DExecutionContext ctx;
  ScalarDamper node;
  auto system = std::make_shared<DamperSystem<ScalarDamper, float>>();
  ctx.addSystem(system);
  system->attach(&node, ctx);
  ctx.postPhysicalEvent(&node, "set_destination", std::any(1.f));
  ctx.process();
  ctx.tick(1.7e9);
  CHECK(node.getValue_changed() == 0.f);
  ctx.tick(1.7e9 + 0.1);
  CHECK(node.getValue_changed() > 0.f);
  CHECK(node.getValue_changed() < 0.5f);
}

TEST_CASE("CoordinateChaser moves the points a longer destination adds") {
  X3DExecutionContext ctx;
  CoordinateChaser node;
  node.setDurationUnchecked(1.0);
  node.setInitialValueUnchecked({{5, 0, 0}});
  node.setInitialDestinationUnchecked({{5, 0, 0}, {7, 0, 0}});
  ChaserSystem<CoordinateChaser, MFVec3f> system;
  system.attach(&node, ctx);
  step(system, 0.0, ctx);
  REQUIRE(node.getValue_changed().size() == 2);
  CHECK(feq(node.getValue_changed()[1].x, 5.f));
  step(system, 0.5, ctx);
  CHECK(feq(node.getValue_changed()[0].x, 5.f));
  CHECK(feq(node.getValue_changed()[1].x, 6.f));
}
