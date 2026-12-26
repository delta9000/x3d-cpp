// Locate the visible sky window at the surface of a pond above a camera.
// The generator's index ratio is dimensionless. Eye coordinates are in cm.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace tex = x3d::runtime::extract;

int main() {
  constexpr auto water = R"(<X3D profile="Full" version="4.1">
    <head><unit category="length" name="centimetre" conversionFactor=".01"/></head>
    <Scene><Shape><Appearance>
      <UnlitMaterial emissiveTextureMapping="sky">
        <PixelTexture containerField="emissiveTexture" image="2 1 3 0x66aaff 0xffbb44"/>
      </UnlitMaterial>
      <TextureTransform mapping="sky" scale=".5 .5" translation="1 1"/>
    </Appearance>
    <TriangleSet solid="false">
      <Coordinate point="0 0 0  -60 0 0  0 80 0"/>
      <TextureCoordinateGenerator mapping="sky" mode="SPHERE_REFLECT_LOCAL"
        parameter="1.33333333 0 0 -60"/>
    </TriangleSet></Shape></Scene></X3D>)";
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(water, sdk::Encoding::XML));
  const auto frame = s->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto &item = s->extractor().item(frame.added.front());
  const auto &ref = item.material.textures.at(0);
  const auto &gen = ref.texCoordGen;
  if (!ref.hasTexCoordGen ||
      gen.mode != tex::TexCoordGenMode::SphereReflectLocal ||
      gen.parameter.size() != 4 || item.mesh->positions.size() != 3)
    return 1;
  const auto &p = gen.parameter;
  const double ratio = p[0], depth = -p[3];
  if (!(ratio > 1 && std::abs(depth - .6) < 1e-6))
    return 1;
  const double radius = depth / std::sqrt(ratio * ratio - 1);
  int blue = 0, amber = 0, reflected = 0;
  for (auto point : item.mesh->positions) {
    const double x = point.x - p[1], y = point.y - p[2];
    const double gain = ratio / std::hypot(x, y, depth);
    // Snell's law on a plane. Test total internal reflection before
    // transforming the refracted ray into the sky lookup coordinates.
    if (gain * std::hypot(x, y) > 1) {
      ++reflected;
      continue;
    }
    auto uv =
        tex::applyTextureTransform(x * gain, y * gain, ref.generatedTransform);
    if (!(uv[0] >= 0 && uv[0] < 1))
      return 1;
    auto red = ref.inlinePixels.data.at(3 * int(2 * uv[0]));
    blue += red == 102;
    amber += red == 255;
  }
  std::cout << "Sky radius " << 100 * radius << " cm, blue " << blue
            << ", amber " << amber << ", internally reflected " << reflected
            << " rays\n";
  return std::abs(radius - 1.8 / std::sqrt(7.)) < 1e-6 && blue == 1 &&
                 amber == 1 && reflected == 1
             ? 0
             : 1;
}
