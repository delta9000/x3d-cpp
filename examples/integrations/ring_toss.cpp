// A hanging prize blocks one ring-toss peg. Test the simulated light meter
// on the counter with a separate fill term for the painted backdrop.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto fair = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <SpotLight location="0 4 0" direction="0 -1 0" beamWidth=".7" cutOffAngle="1"
      radius="5" intensity=".8" ambientIntensity=".1" shadows="true" shadowIntensity=".75">
      <MetadataFloat name="luxPerUnit" reference="urn:fair:meter" value="500" containerField="metadata"/>
    </SpotLight>
    <Transform translation="0 2 0"><Shape castShadow="true"><Sphere radius=".2"/></Shape></Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  fair->fullSnapshot();
  const auto lamp = fair->extractor().lights().at(0);
  const auto tag =
      sdk::readField<x3d::core::SFNode>(*lamp.node, "metadata").value();
  const float scale =
      sdk::readField<x3d::core::MFFloat>(*tag, "value").value().at(0);
  int playable = 0;
  for (int peg = -4; peg <= 4; ++peg) {
    const float x = static_cast<float>(peg);
    const auto ray = fair->context().pick({lamp.worldLocation, {x, -4, 0}});
    if (ray.budgetExceeded || ray.hit != (peg == 0))
      return 1;
    const float direct =
        lamp.intensity *
        (ray.hit && lamp.shadows ? 1 - lamp.shadowIntensity : 1);
    const auto lux = scale * sdk::lightFalloff(lamp, {x, 0, 0}) *
                     (lamp.ambientIntensity + direct);
    playable += lux >= 300;
    // The outer pair is inside the cone but beyond the five-metre radius.
    if (!(std::abs(lux - (peg == 0             ? 150
                          : std::abs(peg) == 4 ? 0
                                               : 450)) < .01))
      return 2;
    std::cout << "Peg " << peg << " received " << lux << " lx\n";
  }
  return playable != 6;
}
