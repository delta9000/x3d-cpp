// Check the visible rise of a model railway semaphore blade while an
// operator moves its lever. The pivot sits 180 mm above the base.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <HAnimHumanoid name="signal" translation="0 .18 0">
      <HAnimJoint DEF="Pivot" name="humanoid_root" containerField="skeleton"
          bboxCenter=".05 0 0" bboxSize=".10 .012 .004" bboxDisplay="false" visible="true">
        <HAnimSegment DEF="Blade" name="sacrum">
          <Transform translation=".05 0 0"><Shape><Box size=".10 .012 .004"/></Shape></Transform>
        </HAnimSegment>
      </HAnimJoint>
      <HAnimJoint USE="Pivot" containerField="joints"/>
      <HAnimSegment USE="Blade" containerField="segments"/>
      <HAnimPose DEF="Raise" name="raise" description="Move through the upper quadrant"
          enabled="false" containerField="children" loa="0">
        <MetadataString containerField="metadata" name="station" value='"East"'/>
        <HAnimJoint name="humanoid_root" rotation="0 0 1 1.570796327"/>
      </HAnimPose>
    </HAnimHumanoid>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto *command = s->scene().defs.at("Raise").get();
  s->tick(0);
  const auto id = s->fullSnapshot().added.at(0);
  double now = 0;
  auto lever = [&](float fraction, double expected) {
    if (s->context().postEvent(command, "set_fraction", fraction) !=
        sdk::FieldWriteResult::Ok)
      return false;
    s->tick(++now);
    s->delta();
    const auto tip =
        s->extractor().item(id).worldTransform.transformPoint({.05f, 0, 0});
    const double height = tip.y * 1000;
    std::cout << "Lever " << fraction << " blade tip " << height << " mm\n";
    return std::abs(height - expected) < .001;
  };
  // A disabled lever accepts a cue but leaves the blade horizontal.
  if (!lever(1, 180) || s->context().postEvent(command, "set_enabled", true) !=
                            sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(++now);
  // Backing off halfway should indicate 45 degrees, measured from rest.
  return lever(1, 280) && lever(.5f, 180 + 50 * std::sqrt(2.)) && lever(0, 180)
             ? 0
             : 1;
}
