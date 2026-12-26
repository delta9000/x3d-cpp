// Run a light-powered toy train past a short tunnel. Compare the charge
// reserve with and without the tunnel's attenuation at fixed dwell times.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto track = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <PointLight DEF="Bulb" location="0 .3 0" intensity=".5" radius=".5" shadows="true" shadowIntensity=".75">
      <MetadataDouble containerField="metadata" name="unitPower_mW" reference="urn:model:collector" value="80"/>
    </PointLight>
    <Shape DEF="Tunnel"><Box size=".45 .12 .1"/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto frame = track->fullSnapshot();
  auto &feed = track->extractor();
  const auto tunnel = feed.localBounds(frame.added.at(0));
  auto energy = [&] {
    const auto bulb = feed.lights().at(0);
    auto tag =
        sdk::readField<x3d::core::SFNode>(*bulb.node, "metadata").value();
    const auto milliwatts =
        sdk::readField<x3d::core::MFDouble>(*tag, "value").value().at(0);
    double reserve = 0;
    for (int stop = -5; stop <= 5; ++stop) {
      float x = stop * .1f;
      const bool covered =
          bulb.shadows && x >= tunnel.min.x && x <= tunnel.max.x;
      reserve += .2 * milliwatts * bulb.intensity *
                 sdk::lightFalloff(bulb, {x, 0, 0}) *
                 (covered ? 1 - bulb.shadowIntensity : 1);
    }
    return reserve;
  };
  const auto covered = energy();
  auto *bulb = track->scene().defs.at("Bulb").get();
  if (track->context().writeField(bulb, "shadows", false) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  track->tick(1);
  if (!track->delta().lightsChanged ||
      feed.lights().at(0).shadowIntensity != .75f)
    return 2;
  const auto clear = energy();
  std::cout << "Train harvested " << covered << " mJ, open track " << clear
            << " mJ\n";
  // Nine powered stops, five losing three quarters of their 8 mJ.
  return !(std::abs(covered - 42) < 1e-4 && std::abs(clear - 72) < 1e-4);
}
