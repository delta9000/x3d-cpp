// Planar pick-and-place simulation. Both links are 400 mm long. Stiffness
// locks X and Y rotation, so the tool cannot reach a raised tray.
#include "x3d/sdk.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {
constexpr auto scene = R"(<X3D profile="Full" version="4.0"><Scene>
  <HAnimHumanoid name="arm" loa="0" translation="1 0 0.75">
    <HAnimJoint DEF="Root" containerField="skeleton" name="humanoid_root">
      <HAnimJoint DEF="Mount" name="vl5">
        <HAnimJoint DEF="Base" name="r_shoulder" stiffness="1 1 0">
          <HAnimJoint DEF="Elbow" name="r_elbow" center="0.4 0 0" stiffness="1 1 0">
            <HAnimSegment DEF="Forearm" name="r_forearm">
              <HAnimSite DEF="Tool" name="r_radial_styloid_pt" translation="0.8 0 0">
                <Shape><Box size="0.02 0.02 0.04"/></Shape>
              </HAnimSite>
            </HAnimSegment>
          </HAnimJoint>
        </HAnimJoint>
      </HAnimJoint>
    </HAnimJoint>
    <HAnimJoint USE="Root" containerField="joints"/>
    <HAnimJoint USE="Mount" containerField="joints"/>
    <HAnimJoint USE="Base" containerField="joints"/>
    <HAnimJoint USE="Elbow" containerField="joints"/>
    <HAnimSegment USE="Forearm" containerField="segments"/>
    <HAnimSite USE="Tool" containerField="sites"/>
  </HAnimHumanoid>
</Scene></X3D>)";

struct Station {
  const char *name;
  SFVec3f target;
  float expectedMiss; // metres
};

constexpr Station stations[] = {
    {"pickup", {1.4f, 0.48f, 0.75f}, 0},
    {"dropoff", {0.6f, 0.48f, 0.75f}, 0},
    {"raised tray", {0.6f, 0.48f, 0.90f}, 0.15f},
};
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(scene, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  auto *base = defs.at("Base").get();
  auto *elbow = defs.at("Elbow").get();
  auto *site =
      dynamic_cast<const x3d::nodes::HAnimSite *>(defs.at("Tool").get());
  const auto snapshot = session->fullSnapshot();
  if (!site || snapshot.added.size() != 1)
    throw std::runtime_error("expected a single tool attached to an HAnimSite");
  const auto tool = snapshot.added.front();

  double now = 0;
  for (const auto &station : stations) {
    const auto solution =
        sdk::solveJointChainIK(ctx, {base, elbow}, site->getTranslation(),
                               station.target, {64, 1e-5f});
    if (solution.size() != 2 || solution[0].joint != base ||
        solution[1].joint != elbow)
      throw std::runtime_error(
          "expected base and elbow rotations in chain order");

    // IK proposes joint rotations. Write them back and let the scene compute
    // forward kinematics, measuring the tool at the renderer boundary.
    if (ctx.postEvent(base, "set_rotation", solution[0].rotation) !=
            sdk::FieldWriteResult::Ok ||
        ctx.postEvent(elbow, "set_rotation", solution[1].rotation) !=
            sdk::FieldWriteResult::Ok)
      throw std::runtime_error("failed to apply the proposed joint rotations");
    now += 0.5;
    session->tick(now);
    const auto changes = session->delta();
    if (station.expectedMiss == 0 &&
        changes.updatedTransform != std::vector{tool})
      throw std::runtime_error("expected the tool's transform to change");

    const auto p =
        session->extractor().item(tool).worldTransform.transformPoint({});
    const auto &goal = station.target;
    const auto miss = std::hypot(p.x - goal.x, p.y - goal.y, p.z - goal.z);
    constexpr float tolerance = 0.001f;
    std::cout << station.name << "  tool (" << p.x << ", " << p.y << ", " << p.z
              << ") m  miss " << miss * 1000 << " mm  "
              << (miss <= tolerance ? "reached" : "out of reach") << '\n';
    if (!(std::abs(miss - station.expectedMiss) <= tolerance &&
          std::abs(p.z - 0.75f) <= tolerance))
      throw std::runtime_error(
          "tool missed the expected position by over 1 mm");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Robot arm: " << error.what() << '\n';
  return 1;
}
