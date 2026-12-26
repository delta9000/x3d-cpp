// Rehearse a marionette's kick. A straight string runs from the ankle
// to a guide 320 mm above the knee pivot. The shin is 240 mm long.
#include "x3d/sdk.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto stage = R"(<X3D profile="Full" version="4.1"><Scene>
  <HAnimHumanoid DEF="Doll" name="doll" version="2.0" loa="-1">
    <HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton">
      <HAnimJoint DEF="Pelvis" name="sacroiliac">
        <HAnimJoint DEF="Hip" name="r_hip">
          <HAnimJoint DEF="Knee" name="doll_r_knee" center="0 0.3 0">
            <HAnimSegment DEF="Shin" name="r_calf">
              <HAnimSite DEF="Eyelet" name="r_lateral_malleolus_pt" translation="0 0.06 0">
                <Shape><Sphere radius="0.005"/></Shape>
              </HAnimSite>
            </HAnimSegment>
          </HAnimJoint>
        </HAnimJoint>
      </HAnimJoint>
    </HAnimJoint>
    <HAnimJoint USE="Root" containerField="joints"/>
    <HAnimJoint USE="Pelvis" containerField="joints"/>
    <HAnimJoint USE="Hip" containerField="joints"/>
    <HAnimJoint USE="Knee" containerField="joints"/>
    <HAnimSegment USE="Shin" containerField="segments"/>
    <HAnimSite USE="Eyelet" containerField="sites"/>
    <HAnimPose DEF="Kick" name="kick" containerField="poses" loa="1" transitionDuration="2">
      <HAnimJoint name="doll_r_knee" rotation="1 0 0 1.570796327"/>
    </HAnimPose>
  </HAnimHumanoid>
</Scene></X3D>)";
}

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(stage, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto &doll =
      dynamic_cast<const x3d::nodes::HAnimHumanoid &>(*defs.at("Doll"));
  if (!sdk::validateHAnim(doll).empty())
    throw std::runtime_error("invalid marionette hierarchy");
  auto *pose = defs.at("Kick").get();
  session->tick(0);
  const auto first = session->fullSnapshot();
  if (first.added.size() != 1)
    throw std::runtime_error("expected one ankle eyelet");

  auto cue = [&](const char *field, auto value) {
    if (session->context().postEvent(pose, field, value) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("pose cue rejected");
  };
  auto sample = [&](double time, bool active, double length, double depth) {
    session->tick(time);
    session->delta();
    const auto p = session->extractor()
                       .item(first.added.front())
                       .worldTransform.transformPoint({});
    const double line = std::hypot(p.x, p.y - 0.62, p.z);
    const bool running = sdk::readField<bool>(*pose, "isActive").value();
    std::cout << time << " s, " << (running ? "cue active" : "idle")
              << ", string " << 1000 * line << " mm, take-up "
              << std::lround(1000 * (0.56 - line)) << " mm\n";
    if (running != active ||
        !(std::abs(line - length) < 1e-5 && std::abs(p.z - depth) < 1e-5))
      throw std::runtime_error("unexpected cue state or string travel");
  };

  // The name prefix passes validation, but the pose's level filter
  // looks up the full string and skips the knee even while active.
  cue("commencePose", true);
  sample(1, true, 0.56, 0);
  sample(3, false, 0.56, 0);
  cue("set_loa", -1);
  session->tick(4);
  cue("commencePose", true);
  sample(5, true, 0.56, 0);
  // At 45 degrees use the cosine rule. At 90 degrees the sides
  // form a 3-4-5 triangle.
  const double diagonal = 0.24 / std::sqrt(2.0);
  sample(6, true, std::sqrt(0.16 + 2 * 0.32 * diagonal), -diagonal);
  sample(7, false, 0.40, -0.24);
  cue("resetAllJoints", true);
  sample(8, false, 0.56, 0);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Marionette rehearsal failed: " << error.what() << '\n';
  return 1;
}
