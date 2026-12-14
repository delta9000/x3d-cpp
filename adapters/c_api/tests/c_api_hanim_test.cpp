// H-Anim through the C ABI: name tables, humanoid mass and joint-chain IK.
#include "doctest/doctest.h"
#include "x3d/x3d_c.h"

#include <cmath>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("c_api_hanim");

namespace {

std::string text(x3d_string s) { return std::string(s.data, s.size); }

const char kHumanoid[] = R"(<X3D version='4.0' profile='Full'><Scene>
  <HAnimHumanoid DEF='Human' name='human' translation='2 0 0' loa='-1'>
    <HAnimJoint DEF='Root' name='humanoid_root' containerField='skeleton' center='0 1 0'>
      <HAnimSegment DEF='Pelvis' name='sacrum' mass='10' centerOfMass='0 1 0'
                    momentsOfInertia='1 0 0 0 1 0 0 0 1'/>
      <HAnimJoint DEF='Shoulder' name='l_shoulder' center='0 1 0'>
        <HAnimJoint DEF='Elbow' name='l_elbow' center='1 1 0'>
          <HAnimSegment DEF='Forearm' name='l_forearm' mass='2' centerOfMass='1.5 1 0'/>
        </HAnimJoint>
      </HAnimJoint>
    </HAnimJoint>
    <HAnimJoint USE='Root' containerField='joints'/>
    <HAnimJoint USE='Shoulder' containerField='joints'/>
    <HAnimJoint USE='Elbow' containerField='joints'/>
    <HAnimSegment USE='Pelvis' containerField='segments'/>
    <HAnimSegment USE='Forearm' containerField='segments'/>
  </HAnimHumanoid></Scene></X3D>)";

} // namespace

TEST_CASE("C API reads the HAnim 2.0 name tables") {
  for (x3d_hanim_table t : {X3D_HANIM_JOINTS, X3D_HANIM_SEGMENTS, X3D_HANIM_SITES}) {
    size_t count = 0;
    REQUIRE(x3d_hanim_name_count(t, &count) == X3D_OK);
    CHECK(count > 10);
    x3d_hanim_name name{};
    REQUIRE(x3d_hanim_name_get(t, 0, &name) == X3D_OK);
    CHECK(name.name.size > 0);
    CHECK(x3d_hanim_name_get(t, count, &name) == X3D_ERR_NOT_FOUND);
  }
  x3d_hanim_name root{};
  REQUIRE(x3d_hanim_name_get(X3D_HANIM_JOINTS, 0, &root) == X3D_OK);
  CHECK(text(root.name) == "humanoid_root");
  CHECK(root.parent.size == 0);
  CHECK(root.loa == 0);
  size_t count = 0;
  REQUIRE(x3d_hanim_name_count(X3D_HANIM_JOINTS, &count) == X3D_OK);
  bool elbow = false;
  for (size_t i = 0; i < count; ++i) {
    x3d_hanim_name n{};
    REQUIRE(x3d_hanim_name_get(X3D_HANIM_JOINTS, i, &n) == X3D_OK);
    if (text(n.name) == "l_elbow") elbow = text(n.parent) == "l_shoulder";
  }
  CHECK(elbow);
  CHECK(x3d_hanim_name_count(9, &count) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C API combines humanoid segment mass and solves a joint chain") {
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(kHumanoid, sizeof kHumanoid - 1, X3D_ENCODING_XML, nullptr, &doc) ==
          X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  x3d_tick_timings timings{};
  REQUIRE(x3d_session_tick_timed(session, 0, &timings) == X3D_OK);
  CHECK(timings.systems_and_cascade_ms >= 0);
  CHECK(timings.transforms_ms >= 0);
  CHECK(x3d_session_tick_timed(session, -1, &timings) == X3D_ERR_ARGUMENT);
  CHECK(timings.systems_and_cascade_ms == 0);

  const x3d_node *human = nullptr, *shoulder = nullptr, *elbow = nullptr, *pelvis = nullptr;
  REQUIRE(x3d_session_find_def(session, "Human", &human) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Shoulder", &shoulder) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Elbow", &elbow) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Pelvis", &pelvis) == X3D_OK);

  // Mass: 10 at (2, 1, 0) and 2 at (3.5, 1, 0) in world space.
  x3d_mass_properties mass{};
  REQUIRE(x3d_session_hanim_mass(session, human, &mass) == X3D_OK);
  CHECK(mass.mass == doctest::Approx(12));
  CHECK(mass.segments == 2);
  CHECK(mass.center_of_mass[0] == doctest::Approx((10 * 2 + 2 * 3.5) / 12.0));
  CHECK(mass.center_of_mass[1] == doctest::Approx(1));
  CHECK(mass.inertia[0] > 0);
  CHECK(x3d_session_hanim_mass(session, pelvis, &mass) == X3D_ERR_TYPE);

  // IK: the forearm tip (humanoid 2 1 0, world 4 1 0) reaches a point above the shoulder.
  const x3d_node *chain[] = {shoulder, elbow};
  const float effector[3] = {2, 1, 0};  // in the elbow's frame: the humanoid's coordinates
  const float target[3] = {2, 2.5f, 0}; // world: 1.5 m above the shoulder center at (2, 1, 0)
  float rotations[8] = {};
  REQUIRE(x3d_session_hanim_ik(session, chain, 2, effector, target, 64, 1e-5f, rotations) == X3D_OK);
  for (size_t j = 0; j < 2; ++j) {
    x3d_value value{};
    value.type = X3D_SFROTATION;
    value.count = 1;
    value.data = rotations + 4 * j;
    REQUIRE(x3d_session_set_field(session, chain[j], "rotation", &value) == X3D_OK);
  }
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  // Solving again from the new pose needs no further rotation.
  float again[8] = {};
  REQUIRE(x3d_session_hanim_ik(session, chain, 2, effector, target, 64, 1e-4f, again) == X3D_OK);
  for (size_t i = 0; i < 8; ++i) CHECK(again[i] == doctest::Approx(rotations[i]).epsilon(1e-3));

  CHECK(x3d_session_hanim_ik(session, chain, 0, effector, target, 0, -1, rotations) ==
        X3D_ERR_ARGUMENT);
  const float bad[3] = {NAN, 0, 0};
  CHECK(x3d_session_hanim_ik(session, chain, 2, bad, target, 0, -1, rotations) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_SUITE_END();
