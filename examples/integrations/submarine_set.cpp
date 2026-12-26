// Check red-channel headroom on a miniature submarine set. Composite a
// one-texel flare over the water gradient, with black behind the matte.
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto set = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<TextureBackground skyAngle="1.04719755" skyColor=".8 .8 1 .4 .6 .8"
 groundAngle="1.04719755" groundColor=".2 .2 .2 .4 .4 .4" transparency=".25">
 <MetadataFloat DEF="Limit" containerField="metadata" name="clip" reference="urn:stage:red-ceiling" value=".6"/>
 <PixelTexture containerField="topTexture" image="1 1 4 0xffaa0055"/>
 <PixelTexture containerField="bottomTexture" image="1 1 4 0xffaa0000"/>
</TextureBackground></Scene></X3D>)",
                         sdk::Encoding::XML));
  set->tick(0);
  const auto bg = set->extractor().background();
  const auto limit = dynamic_cast<const x3d::nodes::MetadataFloat &>(
                         *set->scene().defs.at("Limit"))
                         .getValue()
                         .at(0);
  const auto red = [&](const auto &face, const auto &colors, float end) {
    // Sightline 30 degrees off the pole stays on the selected face.
    const auto t = std::acos(std::sqrt(.75)) / end;
    const double base =
        std::lerp(double(colors.at(0).r), double(colors.at(1).r), t);
    const auto &rgba = face.inlinePixels.data;
    return std::lerp(base * (1 - bg.transparency), rgba.at(0) / 255.,
                     rgba.at(3) / 255.);
  };
  const auto up = red(bg.top, bg.skyColor, bg.skyAngle.at(0));
  const auto down = red(bg.bottom, bg.groundColor, bg.groundAngle.at(0));
  std::cout << "Red above " << 100 * up << "%, below " << 100 * down
            << "%, limit " << 100 * limit << "%\n";
  return bg.hasPanorama() && up > limit && down < limit &&
                 std::abs(up - 19. / 30) < 1e-6 && std::abs(down - .225) < 1e-6
             ? 0
             : 1;
}
