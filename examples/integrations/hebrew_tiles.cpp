// Find a Hebrew letter by tapping a tile. The texture atlas runs left to right.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string_view>
#include <utility>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions options;
  options.meshOptions.fontMetrics = [](const sdk::FontKey &key) {
    constexpr std::u32string_view cells = U"שלום";
    const auto i = cells.find(key.codepoint);
    sdk::GlyphMetrics tile;
    tile.advanceEm = 1;
    if (i != cells.npos) {
      tile.hasAtlasUv = true;
      tile.atlas = 1;
      tile.u0 = float(i) / 4;
      tile.u1 = tile.u0 + 0.25f;
      tile.v1 = 1;
    }
    return sdk::GlyphResult::makeReady(tile);
  };
  auto board = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Text DEF="Greeting" string='"שלום"' solid="true">
      <FontStyle language="he" horizontal="true" leftToRight="false" size="0.04" justify='"BEGIN" "MIDDLE"'/>
    </Text></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      std::move(options));
  board->tick(0);
  const auto id = board->fullSnapshot().added.at(0);
  const auto &mesh = board->extractor().item(id).mesh;
  if (!mesh || !mesh->solid || mesh->atlas != 1 || mesh->positions.size() != 16)
    return 1;
  const auto origin = sdk::readField<x3d::core::SFVec3f>(
                          *board->scene().defs.at("Greeting"), "origin")
                          .value();
  // Hit boxes measured in mm from the physical left edge of the board.
  auto lookup = [&](float x) {
    for (std::size_t i = 0; i < 16; i += 4) {
      const float left = 1000 * (mesh->positions[i].x - origin.x);
      const float right = 1000 * (mesh->positions[i + 2].x - origin.x);
      if (x >= left && x < right) {
        const auto u = mesh->texcoords.at(i).x;
        if (mesh->texcoords.at(i + 2).x <= u)
          return -2;
        return int(u * 4);
      }
    }
    return -1;
  };
  std::cout << "Reading starts " << -1000 * origin.x
            << " mm from left, atlas slots at 20 and 140 mm are " << lookup(20)
            << " and " << lookup(140) << '\n';
  return !(std::abs(origin.x + 0.16f) < 1e-5f && lookup(20) == 3 &&
           lookup(60) == 2 && lookup(100) == 1 && lookup(140) == 0 &&
           lookup(161) == -1);
}
