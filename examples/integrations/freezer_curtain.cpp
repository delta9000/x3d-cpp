// Estimate temperature across a freezer's air curtain. The R axis runs
// towards the shop. Red values 0 through 255 encode -30 through +21 C.
#include "Texture3D.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto store = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <Shape><Appearance><UnlitMaterial emissiveTextureMapping="cold">
   <PixelTexture3D containerField="emissiveTexture" image="1 1 1 2 50 100">
     <TextureProperties boundaryModeR="CLAMP_TO_BOUNDARY" borderColor="1 .2 0 1" borderWidth="1"/>
   </PixelTexture3D>
 </UnlitMaterial>
 <MultiTextureTransform>
   <TextureTransform3D mapping="raw"/>
   <TextureTransform3D mapping="cold" center="0 0 .25" scale="1 1 2"/>
 </MultiTextureTransform></Appearance><IndexedFaceSet coordIndex="0 1 2 -1">
   <Coordinate point="0 0 0 1 0 0 1 1 0"/>
   <TextureCoordinate3D mapping="cold" point=".5 .5 0 .5 .5 .375 .5 .5 .5"/>
 </IndexedFaceSet></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto id = store->fullSnapshot().added.at(0);
  const auto &item = store->extractor().item(id);
  const auto &map = item.material.textures.at(0);
  const auto &sampler = map.extSampler;
  auto volume = ex::volumeOf(map);
  if (!volume || !item.mesh || sampler.borderWidth != 1 || sampler.repeatR)
    return 1;
  std::array<double, 3> temperature{};
  auto probes = ex::texCoords3Of(*item.mesh);
  for (std::size_t i = 0; i < probes.size(); ++i) {
    auto p = ex::applyTexture3DMatrix(map, probes[i]);
    auto q = ex::volumeLookup(*volume, p, sampler, true);
    auto [s, t, r] = q.coordinate;
    auto [a, b, c] = q.repeat;
    auto red = ex::sampleVolume(*volume, s, t, r, a, b, c)[0];
    temperature.at(i) =
        51 * std::lerp(red, sampler.borderColor.r, q.border) - 30;
  }
  std::sort(temperature.begin(), temperature.end());
  auto [core, lip, room] = temperature;
  std::cout << "Freezer " << core << ", lip " << lip << ", shop " << room
            << " C\n";
  return !(std::abs(core + 20) < .001 && std::abs(lip - 5.5) < .001 &&
           std::abs(room - 21) < .001);
}
