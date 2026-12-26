// Count parcels of icing that reach a pastry belt after the supply closes.
// The curtain travels 25 cm along +Z at constant speed in this bench model.
#include "x3d/nodes/SurfaceEmitter.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <ParticleSystem geometryType="POINT" maxParticles="80" particleLifetime="1" lifetimeVariation="0">
    <SurfaceEmitter DEF="Slot" containerField="emitter" on="false" speed="1" variation="0" mass=".0005">
      <MetadataDouble containerField="metadata" name="beltGap" reference="urn:icing:m" value=".25"/>
      <IndexedFaceSet containerField="surface" coordIndex="0 1 2 3 -1">
        <Coordinate point="0 0 0  .4 0 0  .4 .01 0  0 .01 0"/>
      </IndexedFaceSet>
    </SurfaceEmitter>
  </ParticleSystem></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto id = session->fullSnapshot().added.at(0);
  auto &slot = dynamic_cast<x3d::nodes::SurfaceEmitter &>(
      *session->scene().defs.at("Slot"));
  const double gap =
      sdk::readField<x3d::core::MFDouble>(*slot.getMetadata(), "value")
          .value()
          .at(0);
  auto arrived = [&](double t, int expectedLive) {
    session->tick(t);
    session->delta();
    auto *frame = session->extractor().particleFrame(id);
    if (!frame || int(frame->size()) != expectedLive)
      throw std::runtime_error("unexpected curtain flow");
    double grams = 0;
    for (auto p : frame->positions) {
      if (!(p.x >= 0 && p.x <= .4 && p.y >= 0 && p.y <= .01 && p.z > 0))
        throw std::runtime_error("outside slot");
      if (p.z >= gap)
        grams += 1000. * slot.getMass();
    }
    return grams;
  };
  session->tick(0);
  if (arrived(.25, 0) != 0)
    return 1;
  slot.setOn(true);
  const double atClose = arrived(.75, 40);
  slot.setOn(false);
  const double after = arrived(.875, 40), total = arrived(1, 40);
  std::cout << "Icing at cutoff " << atClose << " g, after 125 ms " << after
            << " g, final " << total << " g\n";
  return !(std::abs(atClose - 10) < .001 && std::abs(after - 15) < .001 &&
           std::abs(total - 20) < .001);
}
