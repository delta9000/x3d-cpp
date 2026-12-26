// Tilt a holographic security seal under a fixed camera. The left edge
// carries opaque black ink. The right edge reveals a four-band colour ramp.
// The synthetic foil uses a lookup table indexed by viewing angle.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto film = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform DEF="Tilt"><Shape><Appearance>
      <MultiTexture mode='"REPLACE" "MODULATE"'>
        <PixelTexture image="2 1 1 0x00 0xff">
          <TextureProperties magnificationFilter="NEAREST_PIXEL"/>
        </PixelTexture>
        <PixelTexture repeatS="false" image="4 1 3 0xff0000 0xffff00 0x00ff00 0x0000ff">
          <TextureProperties boundaryModeS="MIRRORED_REPEAT"
            boundaryModeT="CLAMP_TO_EDGE" magnificationFilter="NEAREST_PIXEL"/>
        </PixelTexture>
      </MultiTexture>
      <MultiTextureTransform>
        <TextureTransform/>
        <TextureTransform scale="2 1"/>
      </MultiTextureTransform>
    </Appearance>
    <IndexedTriangleSet index="0 1 2  2 3 0">
      <Coordinate point="-.02 0 0  .02 0 0  .02 .01 0  -.02 .01 0"/>
      <MultiTextureCoordinate>
        <TextureCoordinate point=".25 .5  .75 .5  .75 .5  .25 .5"/>
        <TextureCoordinateGenerator mode="CAMERASPACENORMAL"/>
      </MultiTextureCoordinate>
    </IndexedTriangleSet></Shape></Transform>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(film, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing security seal");
  auto *tilt = session->scene().defs.at("Tilt").get();
  int tick = 0;
  const auto inspect = [&](int degrees, int expectedRGB) {
    const x3d::core::SFRotation turn{0, 1, 0,
                                     degrees * std::numbers::pi_v<float> / 180};
    if (session->context().writeField(tilt, "rotation", turn) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("cannot tilt foil");
    session->tick(++tick * .1);
    session->delta();
    const auto &item = session->extractor().item(frame.added.front());
    const auto &mask = item.material.textures.at(0);
    const auto &foil = item.material.textures.at(1);
    const auto &sampler = foil.extSampler;
    using Mode = decltype(foil.texCoordGen.mode);
    using Wrap = decltype(sampler.boundaryModeS);
    using Filter = decltype(sampler.magnificationFilter);
    if (mask.channel != 0 || mask.hasTexCoordGen ||
        mask.multiMode != "REPLACE" || foil.channel != 1 ||
        !foil.hasTexCoordGen || foil.multiMode != "MODULATE" ||
        foil.texCoordGen.mode != Mode::CameraSpaceNormal || !foil.repeatS ||
        sampler.boundaryModeS != Wrap::MirroredRepeat ||
        sampler.magnificationFilter != Filter::NearestPixel ||
        mask.extSampler.magnificationFilter != Filter::NearestPixel)
      throw std::runtime_error("incorrect foil mapping or filter");
    const auto &mesh = *item.mesh;
    const auto &uv = mesh.texcoordSets.at(mask.channel);
    const auto &ramp = foil.inlinePixels;
    if (ramp.width != 4 || ramp.height != 1 || ramp.numComponents != 3 ||
        mask.inlinePixels.data.size() != 2 || mesh.indices.size() != 6)
      throw std::runtime_error("unexpected seal or strip dimensions");
    int exposed = 0, rgb = 0;
    for (auto i : mesh.indices) {
      // With an unrotated camera and rigid tilt this gives the eye-space
      // normal. Generated UVs need the transform supplied on the texture.
      const auto n = item.worldTransform.transformDirection(mesh.normals.at(i));
      const float s =
          applyTextureTransform(n.x, n.y, foil.generatedTransform)[0];
      // Mirror about odd integers. Exactly s=1 samples the final texel.
      const float u = std::abs(std::remainder(s, 2.f));
      const int offset = 3 * std::min(int(u * ramp.width), int(ramp.width) - 1);
      const auto &data = ramp.data;
      rgb = (data.at(offset) << 16) | (data.at(offset + 1) << 8) |
            data.at(offset + 2);
      const int ink = mask.inlinePixels.data.at(int(uv.at(i).x * 2));
      const bool clear = mesh.positions.at(i).x > 0;
      if (ink != (clear ? 255 : 0) ||
          (ink ? rgb : 0) != (clear ? expectedRGB : 0))
        throw std::runtime_error("colour or ink leak at seal edge");
      exposed += clear;
    }
    if (exposed != 3)
      throw std::runtime_error("missing edge samples");
    std::cout << degrees << " deg, exposed RGB " << (rgb >> 16) << ' '
              << ((rgb >> 8) & 255) << ' ' << (rgb & 255)
              << ", masked RGB 0 0 0\n";
  };
  inspect(0, 0xff0000);
  inspect(15, 0x00ff00);
  inspect(30, 0x0000ff);
  inspect(45, 0x00ff00);
  inspect(60, 0xffff00);
  inspect(-60, 0xffff00);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Hologram inspection failed. " << e.what() << '\n';
  return 1;
}
