// Preflight one folded water bladder while its reserve stays folded.
// Use axis-aligned cuboids as a capacity model. Dimensions are metres.
#include "x3d/sdk.hpp"

#include <iostream>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;
int main() {
  constexpr auto tanks = R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform DEF="Supply" scale="1.5 0 1">
      <Transform translation="0 0.25 0">
        <Shape DEF="Tank"><Box size="2 0.5 1" solid="false"/></Shape>
      </Transform>
    </Transform>
    <Transform DEF="Reserve" translation="4 0.25 0" scale="1 0 1">
      <Shape USE="Tank"/>
    </Transform>
  </Scene></X3D>)";
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(tanks, sdk::Encoding::XML));
  auto &feed = s->extractor();
  auto *supply = s->scene().defs.at("Supply").get();
  auto *reserve = s->scene().defs.at("Reserve").get();
  if (!s->fullSnapshot().added.empty())
    return 1;
  const auto preview = feed.zeroScaleItems({supply});
  if (preview.size() != 1 || !preview.front().mesh ||
      feed.zeroScaleItems({supply, reserve}).size() != 2 ||
      !feed.sceneWorldBounds().empty)
    return 2;
  sdk::Aabb box;
  const auto &tank = preview.front();
  for (auto p : tank.mesh->positions)
    box.expand(tank.worldTransform.transformPoint(p));
  const auto litres = [](SFVec3f d) { return 1000 * d.x * d.y * d.z; };
  const float full = litres(box.size());
  if (box.min.y != 0 || full != 1500)
    return 3;

  // Start at a quarter fill. The preview did not consume the live delta.
  if (s->context().writeField(supply, "scale", SFVec3f{1.5f, 0.25f, 1}) !=
      sdk::FieldWriteResult::Ok)
    return 4;
  s->tick(1);
  const auto fill = s->delta();
  const float current = litres(feed.sceneWorldBounds().size());
  std::cout << "Capacity " << full << " L, stored " << current
            << " L, headroom " << full - current << " L\n";
  return fill.replacement != sdk::ReplacementReason::ZeroScale ||
         fill.added.size() != 1 || !fill.removed.empty() || current != 375 ||
         !feed.zeroScaleItems({supply}).empty();
}
