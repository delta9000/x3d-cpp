// H-Anim through the C ABI: name tables, humanoid mass and joint-chain IK.
#include "doctest/doctest.h"
#include "c_api_test_calls.hpp"

#include <cmath>
#include <string>
#include <string_view>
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
    REQUIRE(x3d_hanim_name_at(t, 0, &name, sizeof name) == X3D_OK);
    CHECK(name.name.size > 0);
    CHECK(x3d_hanim_name_at(t, count, &name, sizeof name) == X3D_ERR_NOT_FOUND);
  }
  x3d_hanim_name root{};
  REQUIRE(x3d_hanim_name_at(X3D_HANIM_JOINTS, 0, &root, sizeof root) == X3D_OK);
  CHECK(text(root.name) == "humanoid_root");
  CHECK(root.parent.size == 0);
  CHECK(root.loa == 0);
  size_t count = 0;
  REQUIRE(x3d_hanim_name_count(X3D_HANIM_JOINTS, &count) == X3D_OK);
  bool elbow = false;
  for (size_t i = 0; i < count; ++i) {
    x3d_hanim_name n{};
    REQUIRE(x3d_hanim_name_at(X3D_HANIM_JOINTS, i, &n, sizeof n) == X3D_OK);
    if (text(n.name) == "l_elbow") elbow = text(n.parent) == "l_shoulder";
  }
  CHECK(elbow);
  CHECK(x3d_hanim_name_count(x3d_hanim_table(9), &count) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C API combines humanoid segment mass and solves a joint chain") {
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(kHumanoid, sizeof kHumanoid - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) ==
          X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  x3d_tick_timings timings{};
  REQUIRE(x3d_session_tick_timed(session, 0, &timings, sizeof timings) == X3D_OK);
  CHECK(timings.systems_and_cascade_ms >= 0);
  CHECK(timings.transforms_ms >= 0);
  CHECK(x3d_session_tick_timed(session, -1, &timings, sizeof timings) == X3D_ERR_ARGUMENT);
  CHECK(timings.systems_and_cascade_ms == 0);

  const x3d_node *human = nullptr, *shoulder = nullptr, *elbow = nullptr, *pelvis = nullptr;
  REQUIRE(x3d_session_find_def(session, "Human", &human) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Shoulder", &shoulder) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Elbow", &elbow) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Pelvis", &pelvis) == X3D_OK);

  // Mass: 10 at (2, 1, 0) and 2 at (3.5, 1, 0) in world space.
  x3d_mass_properties mass{};
  REQUIRE(x3d_session_hanim_mass(session, human, &mass, sizeof mass) == X3D_OK);
  CHECK(mass.mass == doctest::Approx(12));
  CHECK(mass.segments == 2);
  CHECK(mass.center_of_mass[0] == doctest::Approx((10 * 2 + 2 * 3.5) / 12.0));
  CHECK(mass.center_of_mass[1] == doctest::Approx(1));
  CHECK(mass.inertia[0] > 0);
  CHECK(x3d_session_hanim_mass(session, pelvis, &mass, sizeof mass) == X3D_ERR_TYPE);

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


namespace {

const char kSkin[] = R"(<X3D version='4.1' profile='Full'><Scene>
  <HAnimHumanoid DEF='Human' name='human'>
    <HAnimJoint DEF='Root' name='humanoid_root' containerField='skeleton' rotation='0 1 0 0.6'
                skinCoordIndex='0 1 2 3' skinCoordWeight='1 0.5 1 0.25'>
      <HAnimJoint DEF='Arm' name='l_shoulder' center='1 0 0' rotation='0 0 1 1.1'
                  skinCoordIndex='1' skinCoordWeight='0.5'>
        <HAnimDisplacer name='l_shoulder_bulge' coordIndex='1 2' displacements='0 0 0.25 0.1 0 0'
                        weight='0.5'/>
      </HAnimJoint>
    </HAnimJoint>
    <HAnimJoint USE='Root' containerField='joints'/>
    <HAnimJoint USE='Arm' containerField='joints'/>
    <HAnimDisplacer containerField='displacers' name='body' coordIndex='2 4'
                    displacements='0 0.5 0 0 0 1' weight='1'/>
    <Coordinate DEF='Skin' containerField='skinCoord' point='0 0 0 1 0 0 1 1 0 0 1 0 2 2 0'/>
    <Shape containerField='skin'>
      <IndexedFaceSet coordIndex='0 1 2 -1 0 2 3 -1 2 4 3 -1'><Coordinate USE='Skin'/></IndexedFaceSet>
    </Shape>
  </HAnimHumanoid>
  <Shape><Box/></Shape></Scene></X3D>)";

void transform(const float *m, const float *v, float w, float *out) {
  for (int r = 0; r < 3; ++r) out[r] = m[r] * v[0] + m[4 + r] * v[1] + m[8 + r] * v[2] + m[12 + r] * w;
}

} // namespace

TEST_CASE("C API GPU skinning input reproduces the deformed mesh") {
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(kSkin, sizeof kSkin - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  REQUIRE(changes.added.count == 2);
  int skins = 0;
  for (size_t k = 0; k < changes.added.count; ++k) {
    const uint32_t id = changes.added.data[k];
    x3d_skin *skin = nullptr;
    const x3d_status status = x3d_session_item_skin(session, id, &skin);
    x3d_skin_pose *pose = nullptr;
    if (status != X3D_OK) {
      CHECK(status == X3D_ERR_ARGUMENT);
      CHECK(std::string_view(x3d_last_error()) == "not a skin item");
      CHECK(skin == nullptr);
      CHECK(x3d_session_item_skin_pose(session, id, &pose) == X3D_ERR_ARGUMENT);
      continue;
    }
    ++skins;
    REQUIRE(x3d_session_item_skin_pose(session, id, &pose) == X3D_OK);
    x3d_skin_data s{};
    x3d_skin_pose_data p{};
    REQUIRE(x3d_skin_view(skin, &s, sizeof s) == X3D_OK);
    REQUIRE(x3d_skin_pose_view(pose, &p, sizeof p) == X3D_OK);
    CHECK(s.source_count == 5);
    // Two joints and the entry that holds the rest of point 3.
    CHECK(s.joint_count == 3);
    CHECK(p.joint_count == 3);
    CHECK(s.influence_joints[s.influence_offsets[4] - 1] == 2);
    CHECK(s.influence_weights[s.influence_offsets[4] - 1] == 0.75f);
    CHECK(s.has_displacers == 1);
    REQUIRE(p.pre_offsets != nullptr);
    REQUIRE(p.post_offsets != nullptr);
    x3d_mesh *base = nullptr, *deformed = nullptr;
    REQUIRE(x3d_session_item_mesh(session, id, &base) == X3D_OK);
    REQUIRE(x3d_session_item_deformed_mesh(session, id, &deformed) == X3D_OK);
    x3d_mesh_data b{}, d{};
    REQUIRE(x3d_mesh_view(base, &b, sizeof b) == X3D_OK);
    REQUIRE(x3d_mesh_view(deformed, &d, sizeof d) == X3D_OK);
    REQUIRE(s.vertex_count == d.vertex_count);
    REQUIRE(s.corner_normals != nullptr);
    for (size_t i = 0; i < s.vertex_count; ++i) {
      float position[3] = {b.positions[3 * i], b.positions[3 * i + 1], b.positions[3 * i + 2]};
      float normal[3] = {b.normals[3 * i], b.normals[3 * i + 1], b.normals[3 * i + 2]};
      const uint32_t src = s.corner_sources[i];
      if (src != X3D_SKIN_KEEP) {
        float q[3], sum[3] = {0, 0, 0}, nsum[3] = {0, 0, 0};
        const float *n0 = s.corner_normals + 3 * i;
        for (int c = 0; c < 3; ++c) q[c] = s.bind_positions[3 * src + c] + p.pre_offsets[3 * src + c];
        const uint32_t first = s.influence_offsets[src], last = s.influence_offsets[src + 1];
        for (uint32_t k2 = first; k2 < last; ++k2) {
          const uint32_t j = s.influence_joints[k2];
          if (j >= p.joint_count) continue;
          float t[3], m[3];
          transform(p.palette + 16 * j, q, 1, t);
          transform(p.normal_palette + 16 * j, n0, 0, m);
          for (int c = 0; c < 3; ++c) {
            sum[c] += s.influence_weights[k2] * t[c];
            nsum[c] += s.influence_weights[k2] * m[c];
          }
        }
        const float length = std::sqrt(nsum[0] * nsum[0] + nsum[1] * nsum[1] + nsum[2] * nsum[2]);
        for (int c = 0; c < 3; ++c) {
          position[c] = (first < last ? sum[c] : q[c]) + p.post_offsets[3 * src + c];
          normal[c] = first < last && length > 0 ? nsum[c] / length : n0[c];
          CHECK(std::fabs(p.posed_positions[3 * src + c] - position[c]) < 1e-5f);
        }
      }
      for (int c = 0; c < 3; ++c) {
        CHECK(std::fabs(position[c] - d.positions[3 * i + c]) < 1e-5f);
        CHECK(std::fabs(normal[c] - d.normals[3 * i + c]) < 1e-5f);
      }
    }
    x3d_mesh_free(base);
    x3d_mesh_free(deformed);
    x3d_skin_pose_free(pose);
    x3d_skin_free(skin);
  }
  CHECK(skins == 1);
  CHECK(x3d_skin_view(nullptr, nullptr, sizeof(x3d_skin_data)) == X3D_ERR_ARGUMENT);
  x3d_delta_free(delta);
  x3d_session_destroy(session);
}

TEST_CASE("C API joint chain solving checks its arguments") {
  const char xml[] = "<X3D profile='Full' version='4.0'><Scene><HAnimHumanoid><HAnimJoint DEF='J' "
                     "name='l_shoulder' containerField='skeleton'/></HAnimHumanoid></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  const x3d_node *joint = nullptr;
  REQUIRE(x3d_session_find_def(session, "J", &joint) == X3D_OK);
  const float at[] = {0, 1, 0}, target[] = {1, 0, 0}, bad[] = {0, 0, HUGE_VALF};
  float rotations[4] = {};
  CHECK(x3d_session_hanim_ik(session, &joint, 1, at, target, 0, -1, rotations) == X3D_OK);
  CHECK(x3d_session_hanim_ik(session, &joint, 1, at, bad, 0, -1, rotations) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_hanim_ik(session, &joint, 1, at, target, 0, std::nanf(""), rotations) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_hanim_ik(session, &joint, 1, at, target, 0, -1, nullptr) == X3D_ERR_ARGUMENT);
  const std::vector<const x3d_node *> longChain(4097, joint);
  CHECK(x3d_session_hanim_ik(session, longChain.data(), longChain.size(), at, target, 0, -1, rotations) ==
        X3D_ERR_LIMIT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_SUITE_END();
