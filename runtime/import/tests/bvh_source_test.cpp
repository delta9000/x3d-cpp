#include "x3d/sdk.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string_view>
#include <numbers>

namespace {
namespace sdk = x3d::sdk;
namespace imp = x3d::runtime::importer;
using x3d::core::SFVec3f;
using namespace x3d::nodes;

const std::string fixture = std::string(X3D_IMPORT_FIXTURES) + "/mixed-order.bvh";

SFVec3f rotate(SFVec3f v, char axis, float degrees) {
  const float angle = degrees * std::numbers::pi_v<float> / 180.0f;
  const float c = std::cos(angle), s = std::sin(angle);
  if (axis == 'X') return {v.x, c * v.y - s * v.z, s * v.y + c * v.z};
  if (axis == 'Y') return {c * v.x + s * v.z, v.y, c * v.z - s * v.x};
  return {c * v.x - s * v.y, s * v.x + c * v.y, v.z};
}

void checkVec(SFVec3f actual, SFVec3f expected) {
  CHECK(actual.x == doctest::Approx(expected.x));
  CHECK(actual.y == doctest::Approx(expected.y));
  CHECK(actual.z == doctest::Approx(expected.z));
}
// Reserve a private directory even when two builds run this suite at once.
struct BvhFile {
  std::filesystem::path dir, path;

  BvhFile() {
    for (unsigned i = 0; ; ++i) {
      dir = std::filesystem::temp_directory_path() / ("x3d_bvh_test_" + std::to_string(i));
      if (std::filesystem::create_directory(dir)) break;
    }
    path = dir / "capture.bvh";
  }

  void write(std::string_view text) const {
    std::ofstream stream(path, std::ios::binary);
    stream << text;
    stream.close();
    REQUIRE(stream.good());
  }

  ~BvhFile() {
    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
  }
};
} // namespace

TEST_CASE("BVH: mixed Euler orders and scaled positions play after XML round trip") {
  const auto imported = sdk::importFile(fixture);
  CHECK(imported.report.backend == "bvh");
  CHECK(imported.report.emit.humanoids == 1);
  CHECK(imported.report.emit.joints == 2);
  CHECK(imported.report.emit.timeSensors == 0);
  CHECK(imported.report.emit.interpolators == 0);
  CHECK(imported.report.emit.routes == 0);

  const auto xml = sdk::XmlWriter{}.writeDocument(imported.document);
  auto parsed = sdk::parseDocument(xml, sdk::Encoding::XML);
  const auto report = sdk::validate(parsed, {.hanim = false, .fileHeader = true});
  CHECK(report.valid());
  auto session = sdk::RuntimeSession::create(std::move(parsed));
  const auto &scene = session->document().scene;
  REQUIRE(scene.rootNodes.size() == 1);
  const auto *humanoid = dynamic_cast<HAnimHumanoid *>(scene.rootNodes.front().get());
  REQUIRE(humanoid);
  REQUIRE(humanoid->getJoints().size() == 2);
  REQUIRE(humanoid->getSkeleton().size() == 1);
  REQUIRE(humanoid->getSites().size() == 1);
  REQUIRE(humanoid->getSegments().size() == 1);
  REQUIRE(humanoid->getMotions().size() == 1);
  const auto *root = dynamic_cast<HAnimJoint *>(humanoid->getJoints()[0].get());
  const auto *knee = dynamic_cast<HAnimJoint *>(humanoid->getJoints()[1].get());
  const auto *site = dynamic_cast<HAnimSite *>(humanoid->getSites()[0].get());
  const auto *motion = dynamic_cast<HAnimMotion *>(humanoid->getMotions()[0].get());
  REQUIRE(root);
  REQUIRE(knee);
  REQUIRE(site);
  REQUIRE(motion);
  CHECK(humanoid->getLoa() == -1);
  CHECK(motion->getLoa() == -1);
  CHECK(motion->getEnabled());
  CHECK(humanoid->getSkeleton()[0].get() == root);
  REQUIRE(root->getChildren().size() == 1);
  REQUIRE(knee->getChildren().size() == 1);
  CHECK(root->getChildren()[0].get() == knee);
  const auto *segment = dynamic_cast<HAnimSegment *>(knee->getChildren()[0].get());
  REQUIRE(segment);
  CHECK(humanoid->getSegments()[0].get() == segment);
  REQUIRE(segment->getChildren().size() == 1);
  CHECK(segment->getChildren()[0].get() == site);
  CHECK(root->getName() == "Capture:Hips");
  CHECK(knee->getName() == "Knee");
  checkVec(root->getCenter(), {0.1f, 0.2f, -0.3f});
  checkVec(knee->getCenter(), {0.15f, 0.3f, -0.1f});
  checkVec(site->getTranslation(), {0.15f, 0.3f, 0.15f});
  CHECK(motion->getJoints() == "Capture:Hips Knee");
  CHECK(motion->getChannels() ==
        "6 Xposition Yposition Zposition Zrotation Xrotation Yrotation "
        "4 Xrotation Yrotation Zrotation Zposition");
  CHECK(motion->getFrameDuration() == doctest::Approx(0.125));
  REQUIRE(motion->getValues().size() == 30);

  session->tick(0);
  CHECK(motion->getFrameCount() == 3);
  checkVec(session->context().worldTransformAny(site).transformPoint({}), {0.15f, 0.3f, 0.15f});
  session->tick(0.125);
  CHECK(motion->getFrameIndex() == 1);
  checkVec(root->getTranslation(), {0.1f, 0, 0});
  session->tick(0.24);
  CHECK(motion->getFrameIndex() == 1);
  session->tick(0.25);
  CHECK(motion->getFrameIndex() == 2);
  checkVec(root->getTranslation(), {0.2f, -0.05f, 0.08f});
  checkVec(knee->getTranslation(), {0, 0, 0.04f});

  // World rotation is (Rz Rx Ry) * (Rx Ry Rz). Apply each matrix from the
  // right to each basis vector, independently of the runtime's quaternions.
  const auto world = session->context().worldTransformAny(knee);
  checkVec(session->context().worldTransformAny(site).transformPoint({}),
           world.transformPoint(site->getTranslation()));
  for (SFVec3f axis : {SFVec3f{1, 0, 0}, SFVec3f{0, 1, 0}, SFVec3f{0, 0, 1}}) {
    auto expected = rotate(axis, 'Z', -35);
    expected = rotate(expected, 'Y', 55);
    expected = rotate(expected, 'X', 15);
    expected = rotate(expected, 'Y', -25);
    expected = rotate(expected, 'X', 40);
    expected = rotate(expected, 'Z', 30);
    checkVec(world.transformDirection(axis), expected);
  }
}

TEST_CASE("BVH: length-scale overrides and autoplay reach the emitted fields") {
  sdk::ImportOptions options;
  options.backend = "bvh";
  options.bvhMetresPerUnit = 1;
  options.autoplay = imp::Autoplay::None;
  const auto imported = sdk::importFile(fixture, options);
  const auto *humanoid = dynamic_cast<HAnimHumanoid *>(imported.document.scene.rootNodes.at(0).get());
  REQUIRE(humanoid);
  const auto *root = dynamic_cast<HAnimJoint *>(humanoid->getJoints().at(0).get());
  const auto *motion = dynamic_cast<HAnimMotion *>(humanoid->getMotions().at(0).get());
  REQUIRE(root);
  REQUIRE(motion);
  checkVec(root->getCenter(), {10, 20, -30});
  CHECK(motion->getValues().at(20) == 20);
  CHECK(motion->getValues().at(23) == 30);
  CHECK_FALSE(motion->getEnabled());
  for (double scale : {0., -1., std::numeric_limits<double>::infinity(),
                       std::numeric_limits<double>::quiet_NaN()}) {
    options.bvhMetresPerUnit = scale;
    CHECK_THROWS_WITH_AS(sdk::importFile(fixture, options),
                         doctest::Contains("bvhMetresPerUnit"), std::runtime_error);
  }
}

TEST_CASE("BVH: malformed hierarchy, timing and frame columns are rejected") {
  BvhFile file;
  CHECK_THROWS_WITH_AS(sdk::importFile(file.path.string()), doctest::Contains("cannot open"),
                       std::runtime_error);
  const std::string valid = "HIERARCHY ROOT Root { OFFSET 0 0 0 CHANNELS 2 Xposition Zrotation "
                            "JOINT Tip { OFFSET 0 1 0 CHANNELS 0 } } MOTION Frames: 2 "
                            "Frame Time: 1\n1 2\n3 4";
  const auto rejects = [&](std::string_view before, std::string_view after, const char *error) {
    CAPTURE(after);
    std::string input = valid;
    input.replace(input.find(before), before.size(), after);
    file.write(input);
    CHECK_THROWS_WITH_AS(sdk::importFile(file.path.string()), doctest::Contains(error),
                         std::runtime_error);
  };
  rejects("Tip", "Root", "duplicate joint name");
  rejects("Tip", "IGNORED", "invalid joint name");
  rejects("Tip", "left\x01" "arm", "invalid joint name");
  rejects("Tip", "left,arm", "invalid joint name");
  rejects("Zrotation", "Xposition", "duplicate channel");
  rejects("Zrotation", "Wrotation", "unknown channel");
  rejects("CHANNELS 2", "CHANNELS 7", "between 0 and 6");
  rejects("2 Xposition Zrotation", "0", "no motion channels");
  rejects("JOINT", "End", "expected 'Site'");
  rejects("Frames: 2", "Frames: 0", "frame count must be positive");
  rejects("Time: 1", "Time: 0", "frame time must be positive");
  rejects("Time: 1", "Time: inf", "invalid frame time");
  rejects("3 4", "", "invalid motion value");
  rejects("3 4", "3", "invalid motion value");
  rejects("3 4", "3 4\n5 6", "extra data");
  rejects("3 4", "3 4 5", "extra data");
  rejects("1 2\n3 4", "1\n2 3 4", "column count");
  rejects("1 2\n3 4", "1 2 3\n4", "column count");
  rejects("3 4", "nan 4", "invalid motion value");
  rejects("3 4", "1e50 4", "float range");
  rejects("OFFSET 0", "OFFSET 1e50", "float range");
}

TEST_CASE("BVH: cumulative offsets retain precision through a zero-channel joint") {
  BvhFile file;
  file.write("HIERARCHY ROOT Hip { OFFSET +16777217 0 0 CHANNELS 0 "
             "JOINT Foot { OFFSET -16777216 0 0 CHANNELS 1 Xposition "
             "End Site { OFFSET 1 0 0 } } } MOTION Frames : +1 Frame Time : 0.25\r\n\r\n+3");
  sdk::ImportOptions options;
  options.bvhMetresPerUnit = 1;
  options.autoplay = imp::Autoplay::All;
  auto imported = sdk::importFile(file.path.string(), options);
  auto session = sdk::RuntimeSession::create(std::move(imported.document));
  auto *foot = dynamic_cast<HAnimJoint *>(session->document().scene.resolve("Foot").get());
  REQUIRE(foot);
  checkVec(foot->getCenter(), {1, 0, 0});
  const auto *segment = dynamic_cast<HAnimSegment *>(foot->getChildren().at(0).get());
  REQUIRE(segment);
  auto *site = dynamic_cast<HAnimSite *>(segment->getChildren().at(0).get());
  REQUIRE(site);
  checkVec(site->getTranslation(), {2, 0, 0});
  session->tick(0);
  checkVec(foot->getTranslation(), {3, 0, 0});
}

TEST_CASE("BVH: --hanim maps CMU joint names and the motion follows them") {
  BvhFile file;
  file.write("HIERARCHY ROOT Hips { OFFSET 0 0 0 CHANNELS 3 Zrotation Xrotation Yrotation "
             "JOINT LeftUpLeg { OFFSET 10 0 0 CHANNELS 1 Xrotation "
             "JOINT Tail { OFFSET 0 -10 0 CHANNELS 1 Xrotation End Site { OFFSET 0 -1 0 } } } } "
             "MOTION Frames: 1 Frame Time: 0.1\n0 0 0 30 0\n");
  sdk::ImportOptions options;
  options.hanim = true;
  options.autoplay = imp::Autoplay::All;
  auto imported = sdk::importFile(file.path.string(), options);
  const auto &warnings = imported.report.emit.warnings;
  CHECK(std::any_of(warnings.begin(), warnings.end(), [](const auto &w) {
    return w.message.find("unmapped joint 'Tail'") != std::string::npos;
  }));
  auto session = sdk::RuntimeSession::create(std::move(imported.document));
  const auto *humanoid =
      dynamic_cast<HAnimHumanoid *>(session->document().scene.rootNodes.at(0).get());
  REQUIRE(humanoid);
  const auto *root = dynamic_cast<HAnimJoint *>(humanoid->getJoints().at(0).get());
  auto *hip = dynamic_cast<HAnimJoint *>(humanoid->getJoints().at(1).get());
  const auto *tail = dynamic_cast<HAnimJoint *>(humanoid->getJoints().at(2).get());
  REQUIRE(root);
  REQUIRE(hip);
  REQUIRE(tail);
  CHECK(root->getName() == "humanoid_root");
  CHECK(root->getDescription() == "Hips");
  CHECK(hip->getName() == "l_hip");
  CHECK(hip->getDescription() == "LeftUpLeg");
  CHECK(tail->getName() == "Tail");
  const auto *motion = dynamic_cast<HAnimMotion *>(humanoid->getMotions().at(0).get());
  REQUIRE(motion);
  CHECK(motion->getJoints() == "humanoid_root l_hip Tail");
  session->tick(0);
  CHECK(hip->getRotation().angle == doctest::Approx(30 * std::numbers::pi / 180).epsilon(1e-4));
}
