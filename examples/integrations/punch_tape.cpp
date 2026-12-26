// Read a BASIC line from a backlit paper tape. The tape advances from
// the bottom of the scan. Each row carries seven ASCII bits and odd parity.
#include "x3d/session.hpp"

#include <bit>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
using x3d::core::SFImage;

namespace {
std::string scene(const std::string &image) {
  return R"(<X3D profile="Full" version="4.0"><Scene><Shape><Appearance>
      <PixelTexture DEF="Tape" image=")" +
         image + R"("/>
      </Appearance><Rectangle2D size="0.0254 0.01524"/></Shape></Scene></X3D>)";
}

std::string decode(const SFImage &image) {
  if (image.width != 9 || image.height <= 0 || image.numComponents != 1 ||
      image.data.size() != 9 * static_cast<std::size_t>(image.height))
    throw std::invalid_argument("incomplete nine-track scan");

  std::string line;
  for (int row = 0; row < image.height; ++row) {
    auto hole = [&](int track) {
      return image.data[9 * static_cast<std::size_t>(row) + track] >= 128;
    };
    // Skip the smaller feed hole between data tracks 3 and 4.
    if (!hole(3)) {
      std::cout << "Missing feed hole at row " << row + 1 << '\n';
      line += '?';
      continue;
    }
    unsigned word = 0;
    for (int bit = 0; bit < 8; ++bit)
      if (hole(bit < 3 ? bit : bit + 1))
        word |= 1u << bit;
    if (std::popcount(word) % 2 == 0) {
      std::cout << "Parity error at row " << row + 1 << '\n';
      line += '?';
    } else {
      line += static_cast<char>(word & 0x7f);
    }
  }
  return line;
}
} // namespace

int main() try {
  const std::string scan = R"(9 6 1
    255   0   0 255   0 255 255   0   0
      0   0   0 255   0 255 255   0 255
      0   0   0 255   0   0 255   0   0
    255   0 255 255   0   0   0 255   0
      0 255 255 255 255   0   0 255 255
      0   0 255 255   0   0   0 255 255)";
  const auto doc = sdk::parseDocument(scene(scan), sdk::Encoding::XML);
  const auto &texture = *doc.scene.defs.at("Tape");
  auto image = sdk::readField<SFImage>(texture, "image").value();
  const auto line = decode(image);
  image.data.at(9 + 3) = 0; // Torn feed track.
  image.data.at(3 * 9) = 0; // E would become D without parity.
  const auto damaged = decode(image);
  if (line != "10 END" || damaged != "1? ?ND")
    throw std::runtime_error("incorrect tape transcription");
  std::cout << "Original " << line << ", damaged " << damaged << '\n';

  // A successful XML load does not guarantee a full final row.
  const auto partial = scan.substr(0, scan.rfind(' '));
  const auto loaded = sdk::loadDocument(scene(partial), sdk::Encoding::XML);
  if (loaded) {
    const auto &node = *loaded.document.scene.defs.at("Tape");
    const auto shortScan = sdk::readField<SFImage>(node, "image").value();
    std::cout << "XML loaded " << shortScan.data.size() << " of 54 samples\n";
  }
  const auto strict =
      sdk::parseFieldValue(x3d::core::X3DFieldType::SFImage, partial);
  if (strict)
    throw std::runtime_error("accepted a partial tape row");
  std::cout << "Rejected partial scan: " << strict.error << '\n';
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Paper tape: " << e.what() << '\n';
  return 1;
}
