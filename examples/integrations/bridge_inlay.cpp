// Size a floating view of a brass inlay on a model footbridge. Along
// the bottom face centre, one texel spans twice the range divided by N.
#include "EnvironmentLight.hpp"
#include "x3d/nodes/GeneratedCubeMapTexture.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto tour = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<Transform translation="0 1 0" rotation="0 0 1 1.5707963">
 <EnvironmentLight DEF="Rig" rotation="0 0 1 1.5707963">
  <GeneratedCubeMapTexture DEF="Map" containerField="specularTexture"
      description="Deck survey" update="ALWAYS" size="256">
   <MetadataFloat containerField="metadata" name="inlay" reference="urn:bridge:width-m" value=".02"/>
   <TextureProperties containerField="textureProperties" generateMipMaps="true"/>
  </GeneratedCubeMapTexture>
 </EnvironmentLight>
</Transform>
<Transform translation="0 -.05 0"><Shape><Box size="4 .1 1"/></Shape></Transform>
</Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &map = dynamic_cast<const x3d::nodes::GeneratedCubeMapTexture &>(
      *tour->scene().defs.at("Map"));
  const float width =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*map.getMetadata())
          .getValue()
          .at(0);
  tour->tick(0);
  tour->fullSnapshot();
  auto &feed = tour->extractor();
  const auto cube = feed.generatedCubeMaps().at(0);
  const auto light = feed.environmentLights().at(0);
  const auto d = x3d::runtime::extract::environmentDirection(
      light, {0, -1, 0}, light.specularTexture);
  const auto deck = tour->context().pick({cube.worldOrigin, d});
  if (!cube.render || !deck.hit ||
      !light.specularTexture.sampler.generateMipmaps || deck.distance <= 0)
    return 1;
  const double pixels = width * cube.size / (2 * deck.distance);
  std::cout << map.getDescription() << ", " << pixels
            << " texels at full resolution, " << pixels / 2
            << " on first mip\n";
  return std::abs(pixels - 2.56) < 1e-5 && pixels >= 2 && pixels / 2 < 2 ? 0
                                                                         : 1;
}
