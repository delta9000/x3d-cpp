// Estimate how far a teleprompter pane must tilt to halve a reflected
// camera light. Sweep the half vector relative to each surface normal.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;

int main() {
  constexpr auto pane = R"(<X3D profile="Full" version="3.3"><Scene>
    <Shape><Appearance><TwoSidedMaterial separateBackColor="true"
      ambientIntensity=".1" diffuseColor=".1 .1 .1" emissiveColor=".04 .04 .04"
      specularColor=".8 .8 .8" shininess=".03125" transparency=".5"
      backAmbientIntensity=".25" backDiffuseColor=".2 .2 .2"
      backEmissiveColor=".02 .02 .02" backSpecularColor=".4 .4 .4"
      backShininess=".125" backTransparency=".75"/>
    </Appearance><Rectangle2D solid="false" size=".48 .3"/></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(pane, sdk::Encoding::XML));
  auto frame = s->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  auto &front = s->extractor().item(frame.added.front()).material;
  if (!front.doubleSided || !front.backMaterial)
    return 1;
  for (bool rear : {false, true}) {
    const auto &face = rear ? *front.backMaterial : front;
    const auto &p = face.phong;
    const auto rgba = face.toRGBA();
    // Isolate ambient, emission and the Blinn highlight over black.
    const auto floor = rgba.a * (face.emissive.g + p.ambientIntensity * rgba.g);
    auto intensity = [&](double degrees) {
      const auto cosine = std::cos(degrees * std::numbers::pi / 180);
      return floor +
             rgba.a * p.specular.g * std::pow(cosine, 128 * p.shininess);
    };
    const auto peak = intensity(0);
    double left = 0, right = 90;
    for (int i = 0; i < 24; ++i) {
      const auto tilt = (left + right) / 2;
      if (intensity(tilt) > (peak + floor) / 2)
        left = tilt;
      else
        right = tilt;
    }
    std::cout << (rear ? "Rear" : "Front") << " peak " << 100 * peak
              << "%, half-glare tilt " << right << " deg\n";
    if (!(std::abs(peak - (rear ? .1175 : .425)) < 1e-6 &&
          std::abs(intensity(90) - (rear ? .0175 : .025)) < 1e-6 &&
          std::abs(right - (rear ? 16.74365 : 32.76510)) < 1e-4))
      return 1;
  }
}
