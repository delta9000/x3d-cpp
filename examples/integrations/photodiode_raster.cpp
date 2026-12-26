// Compare an omnidirectional blue photodiode's integrated charge on two
// perpendicular scans. The model assigns 100 nA to unit blue response.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto bench = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform scale="2 1 1">
        <PointLight location="0 1.5 0" attenuation="0 0 .25" global="true"
           radius="2.5" color=".1 .2 .8" intensity=".5" ambientIntensity="0"/>
      </Transform>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto lamp = bench->extractor().lights().at(0);
  double along = 0, across = 0;
  for (int i = -3; i <= 3; ++i) {
    const float offset = 2.f * i;
    const float x = sdk::lightFalloff(lamp, {offset, 0, 0});
    const float z = sdk::lightFalloff(lamp, {0, 0, offset});
    // Half-second gate at each stop. The detector is dark between stops.
    const auto charge = 100. * lamp.color.b * lamp.intensity * .5;
    along += charge * x;
    across += charge * z;
    std::cout << offset << " m, " << charge * x << " nC along X, " << charge * z
              << " nC along Z\n";
    // At a local offset of 2 m the lamp is exactly 2.5 m away.
    // That sample is admitted, but every more distant one is dark.
    if (std::abs(i) == 2 && !(std::abs(x - .64) < 1e-5 && z == 0))
      return 1;
    if (i == 0 && (x != 1 || z != 1))
      return 1;
  }
  // Three saturated stops on X and one on Z, with two edge stops each.
  std::cout << "Integrated charge " << along << " nC along X, " << across
            << " nC along Z\n";
  return !(std::abs(along - 85.6) < .001 && std::abs(across - 45.6) < .001);
}
