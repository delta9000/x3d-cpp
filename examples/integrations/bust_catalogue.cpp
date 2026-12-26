// Balance green-channel exposure for both sides of a plaster portrait.
// The studio uses a diffuse calibration card held against each cheek.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;
int main() {
  // The first two RGB triples encode irradiance / pi = .5 + .3*y
  // before tint and gain. A quarter turn points the bright pole west.
  auto studio = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <EnvironmentLight DEF="Booth" on="true" color="1 0.5 0.25" intensity="1.5"
          rotation="0 0 1 1.57079633" ambientIntensity="0" shadows="false"
          diffuseCoefficients="5.568324 5.568324 5.568324  1.928923 1.928923 1.928923
             0 0 0  0 0 0  0 0 0  0 0 0  0 0 0  0 0 0  0 0 0"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &feed = studio->extractor();
  studio->tick(0);
  studio->fullSnapshot();
  const auto light = feed.environmentLights().at(0);
  const auto coefficients = extract::irradianceCoefficients(light).value();
  const auto meter = [&](float side) {
    const auto direction = extract::irradianceDirection(light, {side, 0, 0});
    const auto e = extract::evalIrradiance(coefficients, direction);
    return e.y * light.color.g * light.intensity;
  };
  const double west = meter(-1), east = meter(1);
  const auto stops = std::log2(west / east);
  std::cout << "Green response " << west << " west and " << east
            << " east, add " << stops << " stops on the east\n";
  if (!(std::abs(west - .6) < 1e-5 && std::abs(east - .15) < 1e-5 &&
        std::abs(stops - 2) < 1e-4))
    return 1;

  // A cropped calibration file loses even a trailing zero. Invalidate
  // the cached exposure instead of silently recycling the previous light.
  auto cropped = light.diffuseCoefficients;
  cropped.pop_back();
  const auto before = feed.projectedLightRevisions();
  if (studio->context().writeField(studio->scene().defs.at("Booth").get(),
                                   "diffuseCoefficients",
                                   cropped) != sdk::FieldWriteResult::Ok)
    return 1;
  studio->tick(1);
  const auto after = feed.projectedLightRevisions();
  auto update = feed.environmentLights().at(0);
  std::cout << update.diffuseCoefficients.size()
            << " values in cropped calibration\n";
  return update.diffuseCoefficients.size() != 26 ||
         extract::irradianceCoefficients(update) ||
         after.environmentLightBindings <= before.environmentLightBindings;
}
