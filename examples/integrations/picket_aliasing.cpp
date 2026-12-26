// Preview the apparent open area of a fence in a distant garden view.
// The gate designer mirrors each bay. White texels are gaps.
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <iostream>
#include <vector>

namespace sdk = x3d::sdk;
namespace tex = x3d::runtime::extract;

int main() {
  auto s = sdk::RuntimeSession::create(sdk::parseDocument(R"(
  <X3D profile="Full" version="4.0"><Scene><Shape><Appearance>
    <PixelTexture repeatS="false" image="8 1 1 0 0 0 255 255 255 255 0">
      <TextureProperties boundaryModeS="MIRRORED_REPEAT" boundaryModeT="CLAMP_TO_EDGE"
        generateMipMaps="true" minificationFilter="AVG_PIXEL_AVG_MIPMAP"
        anisotropicDegree="2" textureCompression="NICEST" texturePriority=".75"/>
    </PixelTexture>
  </Appearance><Rectangle2D size="8 2"/></Shape></Scene></X3D>)",
                                                          sdk::Encoding::XML));
  auto frame = s->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto &t =
      s->extractor().item(frame.added.front()).material.textures.at(0);
  const auto &p = t.extSampler;
  if (!t.repeatS || t.repeatT ||
      p.boundaryModeS != tex::BoundaryMode::MirroredRepeat ||
      !p.generateMipmaps ||
      p.minificationFilter != tex::MinFilter::AvgPixelAvgMipmap ||
      p.textureCompression != tex::TextureCompression::Nicest ||
      p.texturePriority != .75f || p.anisotropicDegree != 2)
    return 1;
  // Build a box-filtered pyramid in linear coverage units.
  std::vector<std::vector<double>> levels(1);
  for (auto byte : t.inlinePixels.data)
    levels.front().push_back(byte / 255.);
  if (levels.front().size() != 8)
    return 1;
  while (levels.back().size() > 1) {
    const auto &src = levels.back();
    std::vector<double> next;
    for (std::size_t i = 0; i < src.size(); i += 2)
      next.push_back((src[i] + src[i + 1]) / 2);
    levels.push_back(next);
  }
  auto sample = [&](double u, double lod) {
    const double mirror = 1 - std::abs(1 - (u - 2 * std::floor(u / 2)));
    auto linear = [&](int level) {
      auto &row = levels.at(level);
      const auto x =
          std::clamp(mirror * row.size() - .5, 0., double(row.size() - 1));
      return std::lerp(row.at(int(x)), row.at(int(std::ceil(x))),
                       x - std::floor(x));
    };
    return std::lerp(linear(int(lod)), linear(int(std::ceil(lod))),
                     lod - std::floor(lod));
  };
  const auto left = sample(-.125, 1.5), right = sample(1.125, 1.5),
             far = sample(1, 3);
  std::cout << "Visible gaps across bay seams " << 100 * left << "% and "
            << 100 * right << "%, distant average " << 100 * far << "%\n";
  return left == .125 && right == .625 && far == .5 &&
                 left == sample(.125, 1.5) && right == sample(.875, 1.5)
             ? 0
             : 1;
}
