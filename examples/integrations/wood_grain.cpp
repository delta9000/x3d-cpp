// Track the pith of a timber billet across four synthetic end-grain scans.
// The board runs along the log and cuts through the middle of each slice.
#include "Texture3D.hpp"
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

int main() try {
  // The scanner stores the radial axis along -T. A quarter turn aligns
  // the board with +S and the depth offset starts at the first slice centre.
  constexpr auto timber = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance>
      <ImageTexture3D url='"billet.nrrd"' repeatS="false" repeatT="false" repeatR="false"/>
      <TextureTransform3D rotation="0 0 1 1.570796327" scale="1 1 2"
                          translation="0 -1 .0625"/>
    </Appearance>
    <IndexedFaceSet coordIndex="0 1 2 3 -1">
      <Coordinate point="0 0 0  .09 0 0  .09 .4 0  0 .4 0"/>
      <TextureCoordinate3D point=".5 1 0  .5 0 0  .5 0 .5  .5 1 .5"/>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  options.textureResolver = [](const std::string &url) {
    if (url != "billet.nrrd")
      return sdk::TexturePixelResult::makeFailed();
    sdk::TexturePixels pixels;
    pixels.width = pixels.height = 9;
    pixels.depth = 4;
    pixels.components = 1;
    // Alternating earlywood and latewood surround a low-density core.
    for (int slice = 0; slice < 4; ++slice)
      for (int y = 0; y < 9; ++y)
        for (int x = 0; x < 9; ++x) {
          const int radius = static_cast<int>(std::hypot(x - 3 - slice, y - 4));
          const std::uint8_t density = radius == 0 ? 20 : radius % 2 ? 180 : 90;
          pixels.rgba.insert(pixels.rgba.end(),
                             {density, density, density, 255});
        }
    return sdk::TexturePixelResult::makeReady(std::move(pixels));
  };
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(timber, sdk::Encoding::XML), std::move(options));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing board");
  const auto &item = session->extractor().item(frame.added.front());
  const auto &ref = item.material.textures.at(0);
  const auto scan = extract::volumeOf(ref);
  if (!scan || scan->width != 9 || scan->height != 9 || scan->depth != 4 ||
      !item.mesh || item.mesh->texcoords3.empty())
    throw std::runtime_error("incomplete scan or board coordinates");
  const auto &mesh = *item.mesh;
  std::array<x3d::core::SFVec3f, 4> corners{};
  for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
    const auto p = mesh.positions[i];
    corners[(p.x > 0) + 2 * (p.y > 0)] =
        extract::applyTexture3DMatrix(ref, mesh.texcoords3.at(i));
  }

  // The registered board lies in a constant-T plane, with S across
  // its width and R along its length.
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const auto p = corners[i];
    if (!(std::abs(p.x - (i % 2)) < 1e-5 && std::abs(p.y - .5) < 1e-5 &&
          std::abs(p.z - (.125 + i / 2)) < 1e-5))
      throw std::runtime_error("misregistered cut plane");
  }

  // Probe 100 mm past the final scan twice. Wrapping the depth axis
  // repeats the first cut and puts the core on the wrong side of the board.
  constexpr std::array expectedMm{35, 45, 55, 65, 65, 35};
  constexpr std::array expectedBands{5, 4, 5, 4, 4, 5};
  for (std::size_t i = 0; i < expectedMm.size(); ++i) {
    const bool wrap = i == 5;
    const int cut = wrap ? 4 : static_cast<int>(i);
    const auto r = std::lerp(corners[0].z, corners[2].z, cut / 4.f);
    int pithMm = 0, denseBands = 0;
    for (int x = 0; x < 9; ++x) {
      const auto s = std::lerp(corners[0].x, corners[1].x, (x + .5f) / 9);
      const auto sample =
          extract::sampleVolume(*scan, s, corners[0].y, r, ref.repeatS,
                                ref.repeatT, wrap || ref.repeatR);
      const auto density = sample[0] * 255;
      if (density < 50) {
        if (pithMm)
          throw std::runtime_error("multiple cores in one section");
        pithMm = 10 * x + 5;
      }
      denseBands += density > 135;
    }
    if (pithMm != expectedMm[i] || denseBands != expectedBands[i])
      throw std::runtime_error("unexpected pith position or growth bands");
    std::cout << "Cut " << cut * 100 << (wrap ? " mm (wrapped)" : " mm")
              << ", pith " << pithMm << " mm from left, dense bands "
              << denseBands << '\n';
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Timber scan failed: " << error.what() << '\n';
  return 1;
}
