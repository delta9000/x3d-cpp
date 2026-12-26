// Neutralise the colour cast on a rotating vellum facsimile. Five
// grey tent walls and an orange cradle each subtend one sixth of 4 pi.
#include "EnvironmentLight.hpp"
#include "x3d/nodes/ComposedCubeMapTexture.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto tent = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<EnvironmentLight><ComposedCubeMapTexture DEF="Tent" description="Vellum cradle" containerField="diffuseTexture">
 <TextureProperties containerField="textureProperties" generateMipMaps="false"/>
 <PixelTexture DEF="Wall" containerField="frontTexture" image="1 1 3 0x808080"/>
 <PixelTexture USE="Wall" containerField="backTexture"/>
 <PixelTexture USE="Wall" containerField="leftTexture"/>
 <PixelTexture USE="Wall" containerField="rightTexture"/>
 <PixelTexture USE="Wall" containerField="topTexture"/>
 <PixelTexture containerField="bottomTexture" image="1 1 3 0xff8000"/>
</ComposedCubeMapTexture></EnvironmentLight>
</Scene></X3D>)",
                         sdk::Encoding::XML));
  tent->tick(0);
  tent->fullSnapshot();
  const auto light = tent->extractor().environmentLights().at(0);
  const auto &map = dynamic_cast<const x3d::nodes::ComposedCubeMapTexture &>(
      *tent->scene().defs.at("Tent"));
  const auto faces = ex::cubeFacesOf(light.diffuseTexture);
  if (!faces || light.diffuseTexture.sampler.generateMipmaps)
    return 1;
  // Ratios cancel the normalisation of the constant spherical harmonic.
  const auto dc = ex::irradianceCoefficients(light).value().at(0);
  const auto encoded = ex::projectIrradiance(*faces, false).at(0);
  if (!(dc.x > 0 && dc.z > 0 && encoded.x > 0))
    return 1;
  const float red = dc.y / dc.x, blue = dc.y / dc.z;
  const double grey = std::pow((128. / 255 + .055) / 1.055, 2.4);
  std::cout << map.getDescription() << ", red " << 100 * red << "%, blue "
            << 100 * blue << "%, raw red " << 100 * encoded.y / encoded.x
            << "%\n";
  return std::abs(red - 6 * grey / (5 * grey + 1)) < 1e-5 &&
                 std::abs(blue - 1.2) < 1e-5 && encoded.y / encoded.x - red > .2
             ? 0
             : 1;
}
