#include "HAnimNames.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

using namespace x3d::nodes;
using namespace x3d::runtime::hanim;

namespace {
using Kind = HAnimDiagnostic::Kind;

bool contains(const std::vector<HAnimDiagnostic> &diagnostics, Kind kind,
              std::string_view name) {
  return std::ranges::any_of(diagnostics, [=](const auto &d) {
    return d.kind == kind && d.name == name;
  });
}
} // namespace

TEST_CASE("HAnim 2.0 name tables include the full articulation hierarchy and feature points") {
  const auto joints = standardJointNames();
  std::array<int, 5> levels{};
  for (const auto &joint : joints) {
    REQUIRE(joint.loa >= 0);
    REQUIRE(joint.loa <= 4);
    ++levels[static_cast<std::size_t>(joint.loa)];
    if (!joint.parent.empty())
      CHECK(std::ranges::find(joints, joint.parent, &HAnimName::name) != joints.end());
  }
  CHECK(levels == std::array<int, 5>{1, 17, 53, 23, 52});
  const auto ankle = std::ranges::find(joints, "l_talocrural", &HAnimName::name);
  REQUIRE(ankle != joints.end());
  CHECK(ankle->parent == "l_knee");
  CHECK(ankle->loa == 1);
  const auto toe = std::ranges::find(joints, "l_tarsometatarsal_2", &HAnimName::name);
  REQUIRE(toe != joints.end());
  CHECK(toe->parent == "l_cuneonavicular_2");
  CHECK(toe->loa == 2);
  CHECK(standardSegmentNames().size() == 146);
  const auto sites = standardSiteNames();
  CHECK(sites.size() == 118);
  const auto vertex = std::ranges::find(sites, "skull_vertex", &HAnimName::name);
  REQUIRE(vertex != sites.end());
  CHECK(vertex->parent == "skull");
}

TEST_CASE("validateHAnim checks declared LOA, canonical names and skeleton placements") {
  using Pair = std::pair<const char *, const char *>;
  const Pair hierarchy[] = {
      {"humanoid_root", ""}, {"sacroiliac", "humanoid_root"},
      {"l_hip", "sacroiliac"}, {"l_knee", "l_hip"}, {"l_talocrural", "l_knee"},
      {"l_metatarsophalangeal_2", "l_talocrural"},
      {"r_hip", "sacroiliac"}, {"r_knee", "r_hip"}, {"r_talocrural", "r_knee"},
      {"r_metatarsophalangeal_2", "r_talocrural"},
      {"vl5", "humanoid_root"}, {"skullbase", "vl5"},
      {"l_shoulder", "vl5"}, {"l_elbow", "l_shoulder"}, {"l_radiocarpal", "l_elbow"},
      {"r_shoulder", "vl5"}, {"r_elbow", "r_shoulder"}, {"r_radiocarpal", "r_elbow"},
  };
  HAnimHumanoid human;
  human.setLoa(1);
  std::unordered_map<std::string, std::shared_ptr<HAnimJoint>> joints;
  x3d::core::MFNode refs;
  for (auto [name, parent] : hierarchy) {
    auto joint = std::make_shared<HAnimJoint>();
    joint->setName(name);
    joints.emplace(name, joint);
    refs.push_back(joint);
    if (*parent) {
      auto children = joints.at(parent)->getChildren();
      children.push_back(joint);
      joints.at(parent)->setChildren(std::move(children));
    }
  }
  human.setSkeleton({joints.at("humanoid_root")});
  human.setJoints(refs);
  auto segment = std::make_shared<HAnimSegment>();
  segment->setName("skull");
  auto site = std::make_shared<HAnimSite>();
  site->setName("skull_vertex_tip");
  segment->setChildren({site});
  joints.at("skullbase")->setChildren({segment});
  human.setSegments({segment});
  human.setSites({site});
  CHECK(validateHAnim(human).empty());

  SUBCASE("humanoid-qualified names satisfy the same LOA and parent checks") {
    human.setName("First_Figure");
    for (const auto &[name, joint] : joints) joint->setName("First_Figure_" + name);
    segment->setName("First_Figure_skull");
    site->setName("First_Figure_skull_vertex_tip");
    CHECK(validateHAnim(human).empty());
    joints.at("l_knee")->setName("Other_l_knee");
    const auto diagnostics = validateHAnim(human);
    CHECK(contains(diagnostics, Kind::NonStandardJointName, "Other_l_knee"));
    CHECK(contains(diagnostics, Kind::MissingRequiredJoint, "l_knee"));
  }
  SUBCASE("reference-only joint does not satisfy a required skeleton joint") {
    joints.at("l_elbow")->setChildren({});
    CHECK(contains(validateHAnim(human), Kind::MissingRequiredJoint, "l_radiocarpal"));
  }
  SUBCASE("higher declaration needs its additional joints") {
    human.setLoa(2);
    const auto diagnostics = validateHAnim(human);
    CHECK(contains(diagnostics, Kind::MissingRequiredJoint, "vt6"));
    CHECK(contains(diagnostics, Kind::UnexpectedJointParent, "l_shoulder"));
  }
  SUBCASE("shared placement is checked under both parents") {
    auto children = joints.at("r_hip")->getChildren();
    children.push_back(joints.at("l_knee"));
    joints.at("r_hip")->setChildren(std::move(children));
    const auto diagnostics = validateHAnim(human);
    CHECK(contains(diagnostics, Kind::UnexpectedJointParent, "l_knee"));
    CHECK_FALSE(contains(diagnostics, Kind::DuplicateJointName, "l_knee"));
  }
  SUBCASE("custom names and distinct joints with matching names are reported") {
    auto custom = std::make_shared<HAnimJoint>();
    custom->setName("custom_joint");
    auto duplicate = std::make_shared<HAnimJoint>();
    duplicate->setName("l_knee");
    refs.push_back(custom);
    refs.push_back(duplicate);
    human.setJoints(refs);
    segment->setName("custom_segment");
    site->setName("custom_tip");
    const auto diagnostics = validateHAnim(human);
    CHECK(contains(diagnostics, Kind::NonStandardJointName, "custom_joint"));
    CHECK(contains(diagnostics, Kind::NonStandardSegmentName, "custom_segment"));
    CHECK(contains(diagnostics, Kind::NonStandardSiteName, "custom_tip"));
    CHECK(contains(diagnostics, Kind::DuplicateJointName, "l_knee"));
  }
  SUBCASE("site and viewpoint lists validate reference-only sites once") {
    auto camera = std::make_shared<HAnimSite>();
    camera->setName("unknown_view");
    human.setSites({nullptr, site, camera});
    human.setViewpoints({camera});
    const auto diagnostics = validateHAnim(human);
    REQUIRE(diagnostics.size() == 1);
    CHECK(contains(diagnostics, Kind::NonStandardSiteName, "unknown_view"));
    camera->setName("skull_vertex_view");
    site->setName("navel_pt");
    CHECK(validateHAnim(human).empty());
    camera->setName("skull_vertex");
    CHECK(contains(validateHAnim(human), Kind::NonStandardSiteName, "skull_vertex"));
  }
  SUBCASE("an out-of-range declaration is distinct from missing joints") {
    human.setLoaUnchecked(5);
    CHECK(contains(validateHAnim(human), Kind::InvalidLoa, ""));
  }
}
