// Estimate jump cadence and sole clearance from a looping capture. Ignore
// tracking drift in X and trim the alignment samples at both ends.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.0"><Scene>
    <HAnimHumanoid name="skipper" loa="0" motionsEnabled="true">
      <HAnimJoint DEF="Foot" containerField="skeleton" name="humanoid_root"
          translation=".25 0 0" description="Sole marker"/>
      <HAnimJoint USE="Foot" containerField="joints"/>
      <HAnimMotion DEF="Hop" name="hop" loa="0" containerField="motions"
          description="One hop with lead-in and out" enabled="true" loop="true"
          joints="humanoid_root" channels="2 Xposition Yposition" channelsEnabled="false true"
          frameDuration=".125" frameIncrement="1" frameIndex="1" startFrame="1" endFrame="4"
          values="1 .7  2 0  3 .04  4 .11  5 .04  6 .8">
        <MetadataString containerField="metadata" name="surface" value='"mat"'/>
      </HAnimMotion>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto &defs = s->scene().defs;
  const auto &clip =
      dynamic_cast<const x3d::nodes::HAnimMotion &>(*defs.at("Hop"));
  double firstCycle = 0;
  struct Sample {
    double time;
    int soleMm;
  };
  for (auto sample : {Sample{0, 0}, Sample{.125, 40}, Sample{.25, 110},
                      Sample{.375, 40}, Sample{.5, 0}, Sample{2.8125, 110}}) {
    s->tick(sample.time);
    const auto p = s->context()
                       .worldTransformAny(defs.at("Foot").get())
                       .transformPoint({});
    // Top of rope passes the foot 20 mm above the mat at mid-cycle.
    std::cout << sample.time << " s, vertical margin " << 1000 * p.y - 20
              << " mm, cycle began at " << clip.getCycleTime() << " s\n";
    if (!(std::abs(p.x - .25) < 1e-6 &&
          std::abs(p.y * 1000 - sample.soleMm) < .01))
      return 1;
    if (sample.time == .5)
      firstCycle = clip.getCycleTime();
  }
  if (firstCycle <= 0)
    return 1;
  const double cadence = 60 / firstCycle;
  std::cout << cadence << " hops/min, sampled motion " << clip.getElapsedTime()
            << " s\n";
  // A late tick lands partway through frame three of the sixth hop.
  return cadence == 120 && clip.getFrameCount() == 6 &&
                 clip.getCycleTime() == 2.5 && clip.getElapsedTime() == 2.75 &&
                 clip.getFrameIndex() == 3
             ? 0
             : 1;
}
