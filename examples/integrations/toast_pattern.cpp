// Compare incident energy in a virtual patterned toaster with and without
// a rack shading the upper half. The red channel models radiant flux.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto toaster = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <TextureProjectorParallel DEF="Heater" location="0 0 .1" direction="0 0 -1"
      fieldOfView="-.04 -.04 .04 .04" color=".5 .2 .1" intensity=".8"
      ambientIntensity=".1" shadows="true" shadowIntensity=".5">
      <MetadataFloat containerField="metadata" name="flux" reference="urn:toast:watts-per-m2" value="1000"/>
      <PixelTexture containerField="texture" image="2 2 1 255 0 255 255"/>
    </TextureProjectorParallel>
    <Transform translation="0 .02 .05"><Shape castShadow="true"><Box size=".08 .04 .002"/></Shape></Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto tray = toaster->fullSnapshot();
  auto &feed = toaster->extractor();
  const auto h = feed.projectors().at(0);
  auto meta = sdk::readField<x3d::core::SFNode>(
                  *toaster->scene().defs.at("Heater"), "metadata")
                  .value();
  const auto flux =
      sdk::readField<x3d::core::MFFloat>(*meta, "value").value().at(0);
  const auto id = tray.added.at(0);
  const auto &rack = feed.item(id);
  const auto box = feed.localBounds(id).transformed(rack.worldTransform);
  double bare = 0, shielded = 0;
  for (int row = 0; row < 4; ++row)
    for (int col = 0; col < 4; ++col) {
      float x = .02f * (col - 1.5f), y = .02f * (row - 1.5f), s, t;
      if (!h.project({x, y, 0}, s, t))
        return 1;
      const auto level =
          h.texture.inlinePixels.data.at(int(s * 2) + 2 * int(t * 2));
      const bool shade = h.shadows && rack.castShadow && x >= box.min.x &&
                         x <= box.max.x && y >= box.min.y && y <= box.max.y;
      const double joules = 60 * .0004 * flux * h.color.r * level / 255;
      bare += joules * (h.intensity + h.ambientIntensity);
      shielded += joules * (h.intensity * (shade ? 1 - h.shadowIntensity : 1) +
                            h.ambientIntensity);
    }
  std::cout << "Toast received " << shielded << " J through rack and " << bare
            << " J without\n";
  // Eight shaded squares at 250 W/m², four unshaded at 450 and four dark.
  return !(std::abs(shielded - 91.2) < .001 && std::abs(bare - 129.6) < .001);
}
