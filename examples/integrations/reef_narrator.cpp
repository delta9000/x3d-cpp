// Migrate a virtual dive's surface narration cue from a submerged reef
// shelf to the survey origin. The legacy chart uses geoCenter.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3d;
int main() {
  auto dive = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
       <Viewpoint position="0 -12 0"/>
       <GeoProximitySensor DEF="Voice" description="Surface currents" enabled="true"
         geoSystem='"GD" "WE" "longitude_first"' size="6 2 6" geoCenter="0 0 -12" center="0 0 0">
         <GeoOrigin containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
       </GeoProximitySensor>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto cue = dive->scene().defs.at("Voice");
  auto &ctx = dive->context();
  int t = 0;
  double heardAt = 0;
  const auto visit = [&](float depth) {
    if (!ctx.setViewerWorldPose(sdk::Mat4::translation({0, -depth, 0})))
      return false;
    dive->tick(++t);
    const bool active = sdk::readField<bool>(*cue, "isActive").value();
    std::cout << depth << " m below datum, narration "
              << (active ? "on" : "off") << "\n";
    if (active)
      heardAt = -sdk::readField<SFVec3d>(*cue, "geoCoord_changed").value().z;
    return active;
  };
  if (!visit(12) || visit(0))
    return 1;
  const auto before = heardAt;
  // Explicitly clear the old location. A nonzero centre is not needed.
  if (ctx.writeField(cue.get(), "geoCenter", SFVec3d{0, 0, 0}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  if (!visit(0) || visit(12) || !visit(0))
    return 1;
  const auto shift = before - heardAt;
  std::cout << "Narration moved up " << shift << " m\n";
  if (!(std::abs(shift - 12) < .001 && std::abs(heardAt) < .001))
    return 1;
  if (ctx.writeField(cue.get(), "enabled", false) != sdk::FieldWriteResult::Ok)
    return 1;
  return visit(0);
}
