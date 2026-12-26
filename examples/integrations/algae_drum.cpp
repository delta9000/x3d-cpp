// Bin a cylindrical algae culture into twelve sectors by blue exposure.
// The synthetic lamp is calibrated to 100 W/m² per unit of irradiance / pi.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <numbers>

namespace sdk = x3d::sdk;
namespace lighting = x3d::runtime::extract;

int main() {
  // Two nonzero coefficients give 0.4 + 0.4*y in the light's frame.
  // A quarter turn about Z puts the brightest sector toward negative X.
  constexpr auto tank = R"(<X3D profile="Full" version="4.1"><Scene>
    <EnvironmentLight DEF="Lamp" on="true" color="0 0 .5" intensity=".8"
      rotation="0 0 1 1.570796327" diffuseCoefficients="
        0 0 4.45465911  0 0 2.57189797  0 0 0
        0 0 0  0 0 0  0 0 0  0 0 0  0 0 0  0 0 0"/>
    <Shape><Cylinder radius=".5" height="2" top="false" bottom="false"/></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(tank, sdk::Encoding::XML));
  const auto frame = s->fullSnapshot();
  auto &feed = s->extractor();
  if (frame.added.size() != 1 || feed.environmentLights().size() != 1)
    return 1;
  auto light = feed.environmentLights().front();
  const auto c = lighting::irradianceCoefficients(light);
  if (!c ||
      !sdk::environmentLightApplies(light, feed.item(frame.added.front())))
    return 1;
  const auto size = feed.localBounds(frame.added.front()).size();
  const auto area = std::numbers::pi * size.x * size.y;
  int bright = 0;
  double watts = 0;
  for (int i = 0; i < 12; ++i) {
    const auto angle = (2 * i + 1) * std::numbers::pi_v<float> / 12;
    const auto local = lighting::irradianceDirection(
        light, {std::cos(angle), 0, std::sin(angle)});
    const double flux = 100 * light.color.b * light.intensity *
                        lighting::evalIrradiance(*c, local).z;
    if (!(std::abs(flux - 16 * (1 - std::cos(angle))) < 1e-4))
      return 1;
    bright += flux > 24;
    watts += flux * area / 12;
  }
  // A truncated calibration with no diffuse cubemap cannot yield a reading.
  light.diffuseCoefficients.pop_back();
  if (lighting::irradianceCoefficients(light))
    return 1;
  std::cout << bright << " sectors above 24 W/m², drum receives " << watts
            << " W blue light\n";
  return bright == 4 && std::abs(watts - 32 * std::numbers::pi) < 1e-3 ? 0 : 1;
}
