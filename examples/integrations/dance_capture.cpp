// Scrub a four-beat travelling turn. The taped marker is halfway along
// a one-metre practice baton, 0.5 m to the dancer's right in the rest pose.
#include "x3d/session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto clip = R"(<X3D profile="Full" version="4.0"><Scene>
  <HAnimHumanoid name="dancer" loa="0" motionsEnabled="true">
    <HAnimJoint DEF="Pivot" name="humanoid_root" containerField="skeleton">
      <HAnimSegment DEF="Belt" name="sacrum">
        <Transform translation="0.5 1 0">
          <Shape><Sphere radius="0.015"/></Shape>
        </Transform>
      </HAnimSegment>
    </HAnimJoint>
    <HAnimJoint USE="Pivot" containerField="joints"/>
    <HAnimSegment USE="Belt" containerField="segments"/>
    <HAnimMotion DEF="Turn" name="turn" containerField="motions"
        enabled="true" joints="humanoid_root" channels="2 Xposition Yrotation"
        frameDuration="0.5" frameIncrement="0" values="0 0  0.25 90  0.5 180  0.75 270"/>
  </HAnimHumanoid>
</Scene></X3D>)";
}

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(clip, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto motion = session->scene().defs.at("Turn");
  session->tick(0);
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 1 ||
      sdk::readField<int>(*motion, "frameCount") != 4)
    throw std::runtime_error("expected four complete beats and one marker");

  // Motion channels are in degrees. Check all four quadrants, the jog
  // wheel past either end of the clip, and a return to an earlier beat.
  using x3d::core::SFVec3f;
  constexpr std::array<SFVec3f, 4> marks{
      {{0.5f, 1, 0}, {0.25f, 1, -0.5f}, {0, 1, 0}, {0.75f, 1, 0.5f}}};
  double now = 0;
  for (int requested : {1, 2, 3, 8, 1, -1}) {
    if (ctx.postEvent(motion.get(), "set_frameIndex", requested) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("scrub request rejected");
    now += 1.25; // Idle time should not advance a manually controlled clip.
    session->tick(now);
    session->delta();
    const auto index = sdk::readField<int>(*motion, "frameIndex").value();
    const auto p = session->extractor()
                       .item(frame.added.front())
                       .worldTransform.transformPoint({});
    const auto &mark = marks.at(index);
    std::cout << "Jog " << requested << ", sampled " << index << ", marker ("
              << p.x << ", " << p.z << ") m\n";
    if (index != std::clamp(requested, 0, 3) ||
        !(std::hypot(p.x - mark.x, p.y - mark.y, p.z - mark.z) < 1e-5f))
      throw std::runtime_error("beat and stage mark disagree");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Capture review failed: " << e.what() << '\n';
  return 1;
}
