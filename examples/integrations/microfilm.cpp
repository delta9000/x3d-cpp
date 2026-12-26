// Calibrate a microfilm reader with four frames of a test reel.
// The corners of each frame spell a four-bit serial, dark = 1,
// read left to right from the top. The scan stores the bottom row first.
#include "x3d/session.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::SFVec2f;

namespace {
constexpr auto reader = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape>
    <Appearance>
      <PixelTexture repeatS="false" repeatT="false" image="4 4 1
          20  20  230 230
         230  20   20 230
         230  20   20 230
         230  20  230  20"/>
      <TextureTransform DEF="Gate" scale="0.5 0.5" translation="0.5 0"/>
    </Appearance>
    <Rectangle2D size="0.02 0.02"/>
  </Shape>
</Scene></X3D>)";

int serial(const sdk::RenderItem &item) {
  if (!item.mesh || item.mesh->texcoords.empty())
    throw std::runtime_error("missing film gate");
  const auto &image = item.material.textures.at(0).inlinePixels;
  if (image.width != 4 || image.height != 4 || image.numComponents != 1 ||
      image.data.size() != 16)
    throw std::runtime_error("expected a 4 by 4 greyscale scan");

  SFVec2f lo{1, 1}, hi{0, 0};
  for (const auto &uv : item.mesh->texcoords) {
    if (!(0 <= uv.x && uv.x <= 1 && 0 <= uv.y && uv.y <= 1))
      throw std::runtime_error("film gate outside scan");
    lo.x = std::min(lo.x, uv.x);
    lo.y = std::min(lo.y, uv.y);
    hi.x = std::max(hi.x, uv.x);
    hi.y = std::max(hi.y, uv.y);
  }
  if (hi.x - lo.x != 0.5f || hi.y - lo.y != 0.5f)
    throw std::runtime_error("wrong gate dimensions");
  const int left = static_cast<int>(lo.x * image.width);
  const int bottom = static_cast<int>(lo.y * image.height);
  int number = 0;
  for (int y = bottom + 1; y >= bottom; --y)
    for (int x = left; x < left + 2; ++x)
      number = 2 * number + (image.data.at(y * 4 + x) < 128);
  return number;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(reader, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 1)
    throw std::runtime_error("expected one reader");
  const auto id = frame.added.front();
  const auto read = [&]() { return serial(session->extractor().item(id)); };

  // A half-unit shift is scaled too. The gate straddles frames 7 and 8.
  const int misread = read();
  if (misread != 14)
    throw std::runtime_error("unexpected half-frame calibration reading");
  std::cout << "Half-step reads " << misread << '\n';
  auto *gate = session->scene().defs.at("Gate").get();
  for (int i = 0; i < 4; ++i) {
    // Translate in whole frames before scaling. Start at the upper left.
    const SFVec2f offset{float(i % 2), float(1 - i / 2)};
    if (session->context().writeField(gate, "translation", offset) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not advance film");
    session->tick(i + 1);
    if (session->delta().updatedGeometry != std::vector{id})
      throw std::runtime_error("missing updated texture coordinates");
    const int number = read();
    std::cout << "Gate " << i + 1 << " reads frame " << number << '\n';
    if (number != 5 + i)
      throw std::runtime_error("skipped or mixed film frames");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Microfilm calibration failed: " << e.what() << '\n';
  return 1;
}
