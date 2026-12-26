// Recover the red-blue contrast of three festival balloons through haze.
// Sample their centres from one camera at the world origin.
#include "RenderPlacement.hpp"
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;

int main() {
  constexpr auto show = R"(<X3D profile="Full" version="4.0"><Scene>
    <Viewpoint position="0 0 0"/>
    <Group>
      <LocalFog color=".1 .2 .9" visibilityRange="10"/>
      <Transform translation="-3 0 -4">
        <LocalFog enabled="false" color="0 1 0" visibilityRange="1"/>
        <Shape DEF="Balloon"><Appearance><UnlitMaterial emissiveColor=".9 .2 .1"/></Appearance>
          <Sphere radius=".5"/></Shape>
      </Transform>
      <Transform translation="3 0 -4">
        <LocalFog enabled="true" color="1 1 1" visibilityRange="0"/>
        <Shape USE="Balloon"/>
      </Transform>
      <Transform translation="0 0 -10"><Shape USE="Balloon"/></Transform>
    </Group>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(show, sdk::Encoding::XML));
  s->tick(0);
  const auto frame = s->fullSnapshot();
  auto &feed = s->extractor();
  const auto local = feed.snapshotLocalFogs();
  if (frame.added.size() != 3 || local.size() != 2)
    return 1;
  int recovered = 0, lost = 0;
  for (auto id : frame.added) {
    const auto &item = feed.item(id);
    const auto p = item.worldTransform.transformPoint({});
    const auto fog = ex::fogOfItem(item, feed.fog(), local);
    const auto t = ex::fogInterpolant(false, fog.visibilityRange,
                                      std::hypot(p.x, p.y, p.z));
    const auto c = item.material.toRGBA();
    const double red = std::lerp(fog.color.r, c.r, t),
                 blue = std::lerp(fog.color.b, c.b, t);
    std::cout << "X " << p.x << " m, red minus blue "
              << std::lround(100 * (red - blue)) << " percentage points\n";
    if (!(std::abs(red - blue - (p.x < 0 ? 0 : p.x > 0 ? .8 : -.8)) < 1e-5))
      return 1;
    if (t == 0) {
      if (p.x != 0)
        return 1;
      ++lost;
      continue; // No unique colour survives the inversion at the range limit.
    }
    const auto original =
        (red - blue - (1 - t) * (fog.color.r - fog.color.b)) / t;
    if (!(std::abs(original - .8) < 1e-5))
      return 1;
    ++recovered;
  }
  return recovered == 2 && lost == 1 ? 0 : 1;
}
