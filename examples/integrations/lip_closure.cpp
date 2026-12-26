// Detect lip overlap on a stylized talking head. A bind-space expression
// and a joint-space corrective act on the same lower lip vertex.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <HAnimHumanoid name="speaker" loa="-1" skeletalConfiguration="CUSTOM">
      <HAnimJoint DEF="Jaw" name="humanoid_root" containerField="skeleton"
          scale="1 2 1" skinCoordIndex="1" skinCoordWeight="0.5">
        <HAnimDisplacer DEF="Seal" name="seal" containerField="displacers"
            description="Final closure" coordIndex="1" displacements="0 .004 0" weight="0">
          <MetadataString containerField="metadata" name="cue" value='"bilabial"'/>
        </HAnimDisplacer>
      </HAnimJoint>
      <HAnimJoint USE="Jaw" containerField="joints"/>
      <HAnimDisplacer name="purse" containerField="displacers" weight="1"
          coordIndex="1" displacements="0 .004 0"/>
      <Coordinate DEF="Mouth" containerField="skinCoord" point="0 0 0 0 -.008 0 .02 -.004 0"/>
      <Shape containerField="skin">
        <IndexedTriangleSet index="0 1 2"><Coordinate USE="Mouth"/></IndexedTriangleSet>
      </Shape>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto &ex = s->extractor();
  const auto id = s->fullSnapshot().added.at(0);
  const auto binding = ex.skinStream(id).binding;
  if (!binding || binding->displacers.size() != 2)
    return 1;
  auto *seal = s->scene().defs.at("Seal").get();
  // Half of the lower lip follows the 2x stretch. Its resting gap is
  // (8 - 4) * 1.5 mm. The corrective applies after the blend at full scale.
  struct Cue {
    float weight;
    int gap;
  };
  double t = 0;
  for (Cue cue : {Cue{.5f, 2}, Cue{.75f, 0}, Cue{1, -2}, Cue{0, 6}}) {
    if (s->context().postEvent(seal, "set_weight", cue.weight) !=
        sdk::FieldWriteResult::Ok)
      return 1;
    s->tick(++t);
    const auto change = s->delta();
    const auto frame = ex.skinFrame(id);
    const auto gap =
        1000 * (frame.posedPositions.at(0).y - frame.posedPositions.at(1).y);
    std::cout << "Closure " << cue.weight << " leaves " << std::lround(gap)
              << " mm "
              << (gap < -.001            ? "overlap"
                  : std::abs(gap) < .001 ? "sealed"
                                         : "open")
              << '\n';
    if (change.updatedSkinPose.size() != 1 || !change.updatedGeometry.empty() ||
        ex.skinStream(id).binding != binding ||
        !(std::abs(gap - cue.gap) < .001 &&
          std::abs(frame.preOffset.at(1).y - .004) < 1e-6 &&
          std::abs(frame.postOffset.at(1).y - .008 * cue.weight) < 1e-6))
      return 1;
  }
}
