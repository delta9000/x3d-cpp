// Score a school beanbag round from a downward-looking panorama. The
// square mat includes its painted perimeter. Beyond it the walls score zero.
#include "EnvironmentLight.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto round = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<Shape><Appearance><ComposedCubeMapTexture description="School mat">
 <MetadataFloat DEF="Camera" containerField="metadata" name="height" reference="urn:mat:metres" value="2"/>
 <TextureProperties containerField="textureProperties" boundaryModeS="CLAMP_TO_EDGE"
  boundaryModeT="CLAMP_TO_EDGE" magnificationFilter="NEAREST_PIXEL"/>
 <PixelTexture DEF="Miss" containerField="frontTexture" image="2 2 1 0 0 0 0"/>
 <PixelTexture USE="Miss" containerField="backTexture"/>
 <PixelTexture USE="Miss" containerField="leftTexture"/>
 <PixelTexture USE="Miss" containerField="rightTexture"/>
 <PixelTexture USE="Miss" containerField="topTexture"/>
 <PixelTexture containerField="bottomTexture" image="2 2 1 1 2 3 5"/>
</ComposedCubeMapTexture></Appearance><Sphere/></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto id = round->fullSnapshot().added.at(0);
  const auto &map = round->extractor().item(id).material.textures.at(0);
  const auto height = dynamic_cast<const x3d::nodes::MetadataFloat &>(
                          *round->scene().defs.at("Camera"))
                          .getValue()
                          .at(0);
  const auto faces = ex::cubeFacesOf(map);
  if (!faces || height <= 0 || map.repeatS || map.repeatT ||
      map.extSampler.magnificationFilter != ex::MagFilter::NearestPixel)
    return 1;
  const auto score = [&](float x, float z) -> int {
    if (std::max(std::abs(x), std::abs(z)) > height)
      return 0;
    const auto &mat = faces->at(5);
    // The bottom face has +X to the right and -Z up.
    const int col = std::clamp(int(1 + x / height), 0, 1);
    const int row = std::clamp(int(1 - z / height), 0, 1);
    return mat.rgba.at(4 * (row * mat.width + col));
  };
  const int line = score(2, -1), outside = score(2.01f, -1);
  const int total = score(-1, 1) + score(-1, -1) + line + outside;
  std::cout << "On the line " << line << ", 1 cm beyond " << outside
            << ", total " << total << " points\n";
  return line == 5 && !outside && total == 9 ? 0 : 1;
}
