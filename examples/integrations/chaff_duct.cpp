// Estimate how quickly paper chaff in a recycling duct matches the air speed.
// Only use the central reach so end-wall reflections cannot affect the sample.
#include "x3d/nodes/VolumeEmitter.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ParticleSystem geometryType="POINT" maxParticles="1024" particleLifetime="1" lifetimeVariation="0">
      <VolumeEmitter DEF="Bits" containerField="emitter" internal="true" on="false"
          speed="0" variation="0" mass=".0001" surfaceArea=".0002"
          coordIndex="4 5 6 7 -1 3 2 1 0 -1 0 1 5 4 -1 7 6 2 3 -1 0 4 7 3 -1 1 2 6 5 -1">
        <Coordinate point="-10 -1 -1  10 -1 -1 10 1 -1 -10 1 -1
                           -10 -1 1  10 -1 1  10 1 1 -10 1 1"/>
      </VolumeEmitter>
      <WindPhysicsModel containerField="physics" speed="1" direction="1 0 0" gustiness="0" turbulence="0"/>
    </ParticleSystem></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &bits = dynamic_cast<x3d::nodes::VolumeEmitter &>(
      *session->scene().defs.at("Bits"));
  const auto id = session->fullSnapshot().added.at(0);
  session->tick(0);
  session->tick(1);
  session->delta();
  const auto *off = session->extractor().particleFrame(id);
  if (!off || !off->empty())
    return 1;
  bits.setOn(true);
  session->tick(2);
  session->delta();
  auto *batch = session->extractor().particleFrame(id);
  if (!batch || batch->size() != 1024)
    return 1;
  const double acceleration = .64615 * bits.getSurfaceArea() / bits.getMass();
  int counted = 0, matched = 0;
  for (std::size_t i = 0; i < batch->size(); ++i) {
    if (std::abs(batch->positions[i].x) > 8)
      continue;
    auto vx = batch->velocities.at(i).x;
    if (!(std::abs(vx - std::min(1., acceleration * batch->ages.at(i))) <
          .00001))
      return 1;
    ++counted;
    matched += vx == 1;
  }
  std::cout << matched << " of " << counted << " scraps at 1 m/s, spin-up time "
            << 1 / acceleration << " s\n";
  // Birth times span a second. Scraps older than 0.774 s have caught up.
  return !(counted > 700 && std::abs(double(matched) / counted - .226) < .04);
}
