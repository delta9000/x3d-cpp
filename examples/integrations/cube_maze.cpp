// Measure a sliding bead's shortest path through a cube puzzle. Treat the
// border as a solid casing so a step out of the cube never enters the queue.
#include "Texture3D.hpp"
#include "TextureExtract.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <iostream>
#include <queue>
#include <set>
#include <utility>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto doc = sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene><Shape><Appearance>
<PixelTexture3D DEF="Walls" image="1 2 2 2 0 0 255 255 255 0 255 0">
 <TextureProperties boundaryModeS="CLAMP_TO_BOUNDARY" boundaryModeT="CLAMP_TO_BOUNDARY"
   boundaryModeR="CLAMP_TO_BOUNDARY" borderWidth="1" borderColor="1 0 0 1">
  <MetadataInteger containerField="metadata" name="pitchMM" reference="urn:maze:cell" value="7"/>
 </TextureProperties>
</PixelTexture3D></Appearance><Box/></Shape></Scene></X3D>)",
      sdk::Encoding::XML);
  auto node = doc.scene.defs.at("Walls");
  auto props =
      sdk::readField<x3d::core::SFNode>(*node, "textureProperties").value();
  auto spec = sdk::readField<x3d::core::SFNode>(*props, "metadata").value();
  int pitch = sdk::readField<x3d::core::MFInt32>(*spec, "value").value().at(0);
  auto ref = ex::matsys::refOf(node, ex::TextureRef::Slot::Diffuse);
  auto grid = ex::volumeOf(ref).value();
  auto &wall = ref.extSampler;
  using Cell = std::array<int, 3>;
  auto blocked = [&](Cell p) {
    auto lookup = ex::volumeLookup(
        grid, {(p[0] + .5f) / 2, (p[1] + .5f) / 2, (p[2] + .5f) / 2}, wall,
        false);
    if (lookup.border > 0)
      return wall.borderColor.r > .5f;
    auto [s, t, r] = lookup.coordinate;
    return ex::sampleVolume(grid, s, t, r, false, false, false, false)[0] > .5f;
  };
  if (wall.borderWidth != 1 || !blocked({0, 0, -1}) || blocked({0, 0, 0}))
    return 1;
  std::set<Cell> visited{{0, 0, 0}};
  std::queue<std::pair<Cell, int>> path;
  path.push({{0, 0, 0}, 0});
  while (!path.empty()) {
    auto [cell, steps] = path.front();
    path.pop();
    if (cell == Cell{1, 1, 1}) {
      std::cout << "Shortest bead path " << steps * pitch << " mm\n";
      return steps * pitch != 21 || visited.size() != 4;
    }
    for (int axis = 0; axis < 3; ++axis)
      for (int d : {-1, 1}) {
        auto next = cell;
        next[axis] += d;
        if (!blocked(next) && visited.insert(next).second)
          path.push({next, steps + 1});
      }
  }
  return 2;
}
