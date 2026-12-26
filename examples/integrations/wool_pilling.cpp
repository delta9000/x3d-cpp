// Screen fuzzy pills on a wool sample. A broad box guides the loupe,
// but only the dense core of a pill should accept a selection.
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto loupe = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<GaussianSplats DEF="Pill" visible="false" castShadow="false" pointerEvents="true"
 bboxDisplay="true" bboxCenter=".003 0 0" bboxSize=".008 .004 .004"
 positions=".003 0 0" scales=".001 .0005 .0005" orientations="0 0 0 1" opacities=".75"
 sphericalHarmonicsDegree0Coef0=".3 .2 .1">
 <MetadataFloat containerField="metadata" name="step" reference="urn:loupe:pitch-m" value=".0004"/>
</GaussianSplats></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &pill = dynamic_cast<x3d::nodes::GaussianSplats &>(
      *loupe->scene().defs.at("Pill"));
  const auto step =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*pill.getMetadata())
          .getValue()
          .at(0);
  auto &ctx = loupe->context();
  loupe->tick(0);
  if (!loupe->fullSnapshot().added.empty() || step <= 0)
    return 1;
  const auto box = loupe->extractor().boundingBoxDisplays().at(0);
  if (!box.authored || box.node != &pill)
    return 1;
  const float centre = box.center.x;
  auto probe = [&](int i) {
    return ctx.pick({{centre + i * step, 0, .01f}, {0, 0, -1}});
  };
  // The inspection overlay remains available even with the mesh hidden.
  std::cout << "Hidden sample hit " << probe(0).hit << ", guide width "
            << box.size.x * 1000 << " mm\n";
  if (ctx.postEvent(&pill, "set_visible", true) != sdk::FieldWriteResult::Ok)
    return 1;
  loupe->tick(1);
  const auto frame = loupe->fullSnapshot();
  if (frame.added.size() != 1 ||
      loupe->extractor().item(frame.added.at(0)).castShadow)
    return 1;
  const int limit = std::lround(box.size.x / (2 * step));
  int selected = 0;
  for (int i = -limit; i <= limit; ++i)
    selected += probe(i).hit;
  const auto apex = probe(0);
  std::cout << selected << " of " << 2 * limit + 1
            << " samples selected, height " << apex.point.z * 1000 << " mm\n";
  return selected == 5 && limit == 10 && apex.hit &&
                 std::abs(apex.point.z - .0005) < 1e-7 && !probe(3).hit
             ? 0
             : 1;
}
