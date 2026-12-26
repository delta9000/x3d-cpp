// Flag pale paving slabs from linear green readings in a virtual street
// survey. Correct for shade before comparing with the finish standard.
#include "x3d/sdk.hpp"
#include <array>
#include <iostream>
#include <optional>
namespace sdk = x3d::sdk;
namespace env = x3d::runtime::extract;
int main() {
  auto street = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <EnvironmentLight shadows="true" shadowIntensity=".75"
      diffuseCoefficients="4.454659 4.454659 4.454659  0 0 0  0 0 0  0 0 0
        0 0 0  0 0 0  0 0 0  0 0 0  0 0 0">
      <MetadataFloat name="maxReflectance" containerField="metadata" reference="urn:street:slate" value=".4"/>
    </EnvironmentLight>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  street->fullSnapshot();
  auto sky = street->extractor().environmentLights().at(0);
  const auto tag =
      sdk::readField<x3d::core::SFNode>(*sky.node, "metadata").value();
  const auto limit =
      sdk::readField<x3d::core::MFFloat>(*tag, "value").value().at(0);
  const auto coeff = env::irradianceCoefficients(sky).value();
  const auto unit =
      env::evalIrradiance(coeff, env::irradianceDirection(sky, {0, 1, 0})).y;
  auto reflectance = [&](int value, bool shaded) -> std::optional<float> {
    const float gain = unit * sky.intensity *
                       (shaded && sky.shadows ? 1 - sky.shadowIntensity : 1);
    if (gain <= 0)
      return {};
    return value / (255 * gain);
  };
  // Alternate readings from the open path and an arcade.
  const std::array counts{51, 13, 31, 8};
  int pale = 0;
  for (int i = 0; i < 4; ++i) {
    auto r = reflectance(counts[i], i % 2).value();
    if ((r > limit) != (i < 2))
      return 1;
    pale += r > limit;
    std::cout << "Slab " << i << " reflects " << 100 * r << "%\n";
  }
  sky.shadowIntensity = 1;
  return pale != 2 || reflectance(0, true).has_value();
}
