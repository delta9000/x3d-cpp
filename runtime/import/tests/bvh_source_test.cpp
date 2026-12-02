#include "x3d/sdk.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSite.hpp"

#include "doctest/doctest.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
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
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto &scene = session->document().scene;
  REQUIRE(scene.rootNodes.size() == 1);
  const auto *humanoid = dynamic_cast<HAnimHumanoid *>(scene.rootNodes.front().get());
  REQUIRE(humanoid);
  REQUIRE(humanoid->getJoints().size() == 2);
  REQUIRE(humanoid->getSkeleton().size() == 1);
  REQUIRE(humanoid->getSites().size() == 1);
  REQUIRE(humanoid->getMotions().size() == 1);
  const auto *root = dynamic_cast<HAnimJoint *>(humanoid->getJoints()[0].get());
  const auto *knee = dynamic_cast<HAnimJoint *>(humanoid->getJoints()[1].get());
  const auto *site = dynamic_cast<HAnimSite *>(humanoid->getSites()[0].get());
  const auto *motion = dynamic_cast<HAnimMotion *>(humanoid->getMotions()[0].get());
  REQUIRE(root);
  REQUIRE(knee);
  REQUIRE(site);
  REQUIRE(motion);
  CHECK(humanoid->getSkeleton()[0].get() == root);
  REQUIRE(root->getChildren().size() == 1);
  REQUIRE(knee->getChildren().size() == 1);
  CHECK(root->getChildren()[0].get() == knee);
  CHECK(knee->getChildren()[0].get() == site);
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
  session->tick(0.25);
  CHECK(motion->getFrameIndex() == 2);
  checkVec(root->getTranslation(), {0.2f, -0.05f, 0.08f});
  checkVec(knee->getTranslation(), {0, 0, 0.04f});

  // World rotation is (Rz Rx Ry) * (Rx Ry Rz). Apply each matrix from the
  // right to each basis vector, independently of the runtime's quaternions.
  const auto world = session->context().worldTransformAny(knee);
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
  options.bvhMetresPerUnit = 0;
  CHECK_THROWS_WITH_AS(sdk::importFile(fixture, options),
                       doctest::Contains("bvhMetresPerUnit must be finite and positive"),
                       std::runtime_error);
}

TEST_CASE("BVH: truncated motion values are rejected") {
  const auto path = std::filesystem::temp_directory_path() / "x3d_truncated_motion.bvh";
  std::ifstream source(fixture);
  REQUIRE(source);
  std::string contents((std::istreambuf_iterator<char>(source)), {});
  const auto lastFrame = contents.rfind("20 -5");
  REQUIRE(lastFrame != std::string::npos);
  std::ofstream(path) << contents.substr(0, lastFrame);
  CHECK_THROWS_WITH_AS(sdk::importFile(path.string()), doctest::Contains("invalid motion value"),
                       std::runtime_error);
  std::filesystem::remove(path);
}
