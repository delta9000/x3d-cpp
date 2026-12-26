// Apply two opposite air pulses to a frictionless miniature puck.
// The second pulse arrests the puck without moving it back to the start.
#include "x3d/nodes/ForcePhysicsModel.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ParticleSystem geometryType="POINT" maxParticles="1" particleLifetime="4" lifetimeVariation="0">
      <ExplosionEmitter containerField="emitter" mass=".05" speed="0" variation="0"/>
      <ForcePhysicsModel DEF="Port" containerField="physics" force=".1 0 0" enabled="false">
        <MetadataDouble containerField="metadata" name="pulse" reference="urn:air-table:s" value=".25"/>
      </ForcePhysicsModel>
      <ForcePhysicsModel DEF="Starboard" containerField="physics" force="-.1 0 0" enabled="false"/>
    </ParticleSystem></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &defs = session->scene().defs;
  auto &left = dynamic_cast<x3d::nodes::ForcePhysicsModel &>(*defs.at("Port"));
  auto &right =
      dynamic_cast<x3d::nodes::ForcePhysicsModel &>(*defs.at("Starboard"));
  const double pulse =
      sdk::readField<x3d::core::MFDouble>(*left.getMetadata(), "value")
          .value()
          .at(0);
  auto id = session->fullSnapshot().added.at(0);
  auto sample = [&](double time, double speed) {
    session->tick(time);
    session->delta();
    auto *frame = session->extractor().particleFrame(id);
    if (!frame || frame->size() != 1 ||
        !(std::abs(frame->velocities.at(0).x - speed) < 1e-5))
      throw std::runtime_error("incorrect impulse");
    return frame->positions.at(0).x;
  };
  sample(0, 0);
  left.setEnabled(true);
  const double launched = sample(pulse, .5);
  left.setEnabled(false);
  const double coasted = sample(1 + pulse, .5);
  right.setEnabled(true);
  const double stopped = sample(1 + 2 * pulse, 0);
  right.setEnabled(false);
  std::cout << "Glide " << coasted - launched << " m, stopping mark " << stopped
            << " m\n";
  // Symmetric acceleration and braking cancel the step bias in displacement.
  return !(std::abs(coasted - launched - .5) < 1e-5 &&
           std::abs(stopped - .625) < 1e-5 &&
           std::abs(sample(3, 0) - stopped) < 1e-5);
}
