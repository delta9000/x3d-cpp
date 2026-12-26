// Inspect a cubic 2 m cleanroom from its centre. A panoramic fluorescent
// mask marks the wall patches that need a second wipe. Exclude the floor.
#include "x3d/sdk.hpp"
#include <array>
#include <iostream>
#include <string>
#include <utility>
namespace sdk = x3d::sdk;

int main() {
  bool developed = false;
  sdk::SessionOptions options;
  options.textureResolver = [&](const std::string &name) {
    if (name == "ceiling" && !developed)
      return sdk::TexturePixelResult::makePending();
    // Synthetic 2 by 2 contact sheets. Each marked pixel covers 1 m².
    sdk::TexturePixels image{2, 2, {}};
    const int count = name == "floor"     ? 4
                      : name == "ceiling" ? 2
                      : name == "door"    ? 1
                                          : 0;
    for (int i = 0; i < 4; ++i)
      image.rgba.insert(
          image.rgba.end(),
          {0, static_cast<unsigned char>(i < count ? 255 : 0), 0, 255});
    return sdk::TexturePixelResult::makeReady(std::move(image));
  };
  // The camera was mounted on its side. Face names are in camera axes.
  auto room = sdk::RuntimeSession::create(
      sdk::parseDocument(
          R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform rotation="0 0 1 1.57079633">
        <Background frontUrl='"door"' backUrl='"blank"' leftUrl='"floor"'
          rightUrl='"ceiling"' topUrl='"blank"' bottomUrl='"blank"'/>
      </Transform>
    </Scene></X3D>)",
          sdk::Encoding::XML),
      std::move(options));
  auto &feed = room->extractor();
  for (int pass = 0; pass < 2; ++pass) {
    developed = pass == 1;
    room->tick(pass);
    const auto mask = feed.background();
    if (!mask.hasPanorama())
      return 1;
    using V = x3d::core::SFVec3f;
    const std::array normals{V{0, 0, -1}, V{0, 0, 1}, V{-1, 0, 0},
                             V{1, 0, 0},  V{0, 1, 0}, V{0, -1, 0}};
    const std::array faces{&mask.front, &mask.back, &mask.left,
                           &mask.right, &mask.top,  &mask.bottom};
    int ready = 0, floor = 0, wipe = 0;
    for (std::size_t i = 0; i < faces.size(); ++i) {
      const auto &face = faces[i]->resolvedPixels;
      if (!face.ready())
        continue;
      ++ready;
      const auto n = mask.orientation.transformDirection(normals[i]);
      const auto &pixels = face.pixels->rgba;
      for (std::size_t j = 1; j < pixels.size(); j += 4)
        if (pixels[j])
          ++(n.y < -.99f ? floor : wipe);
    }
    std::cout << ready << " faces, " << floor << " m^2 on floor, " << wipe
              << " m^2 " << (ready < 6 ? "provisional" : "to wipe") << "\n";
    if (!mask.backgroundChanged || ready != 5 + pass || floor != 4 ||
        wipe != 1 + 2 * pass)
      return 1;
  }
}
