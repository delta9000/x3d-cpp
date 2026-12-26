// Prepare a self-contained two-colour trim card for a mail-order sample
// book. Enforce the message budget after URL encoding.
#include "x3d/sdk.hpp"

#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace imp = x3d::sdk::importer;

int main() {
  imp::ImportScene card;
  // One-pixel GIF with the first palette entry filled in per swatch.
  std::vector<std::uint8_t> gif{71, 73,  70, 56, 57, 97, 1, 0,  1, 0, 128, 0,
                                0,  255, 64, 0,  0,  0,  0, 44, 0, 0, 0,   0,
                                1,  0,   1,  0,  0,  2,  2, 68, 1, 0, 59};
  card.embedded.push_back({"vermillion", "gif", gif});
  gif[13] = 0;
  gif[15] = 255;
  card.embedded.push_back({"blue", "gif", gif});
  card.embedded.push_back({"proof", "", {255, 255, 255, 255}, 1, 1});

  for (int swatch : {0, 1, 0, 2}) {
    imp::TextureRef image;
    image.embeddedIndex = swatch;
    card.materials.emplace_back().textures.baseColor = image;
  }
  const auto tight = imp::planTextureUrls(card, "", 34);
  const auto ready = imp::planTextureUrls(card, "", 35);
  if (!tight.urlByKey.empty() || ready.urlByKey.size() != 2)
    return 1;
  const auto url = [&](int variant) {
    return imp::urlForRef(ready,
                          *card.materials.at(variant).textures.baseColor);
  };
  if (!url(3).empty() || url(0) != url(2) || url(0) == url(1) ||
      url(0) != "data:image/"
                "gif;base64,R0lGODlhAQABAIAAAP9AAAAAACwAAAAAAQABAAACAkQBADs=")
    return 1;
  // The client stores one URL per distinct colour and a separate order list.
  const auto bytes = url(0).size() + url(1).size();
  constexpr std::size_t allowance = 128;
  std::cout << "Trim card needs " << bytes << " URL bytes for 70 image bytes, "
            << static_cast<int>(bytes) - static_cast<int>(allowance)
            << " bytes over quota\n";
  return bytes == 140 && bytes > allowance ? 0 : 1;
}
