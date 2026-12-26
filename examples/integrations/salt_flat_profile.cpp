// Retain a survey trolley's millimetre-scale rise above an equatorial datum.
#include "DisPdu.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <variant>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;

int main() {
  constexpr auto route = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform DEF="Trolley" geoSystem='"GC"' geoCoords="6378137 0 0"
        translation="3 .125 -4" networkMode="networkWriter">
      <MetadataDouble DEF="Axle" containerField="metadata" name="sensor_offset_m" reference="urn:profile:vertical" value=".1"/>
      <Shape><Sphere radius=".05"/></Shape>
    </EspduTransform>
  </Scene></X3D>)";
  auto log = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = log;
  auto line = sdk::RuntimeSession::create(
      sdk::parseDocument(route, sdk::Encoding::XML), options);
  line->tick(0);
  const auto &defs = line->scene().defs;
  const double datum =
      sdk::readField<x3d::core::SFVec3d>(*defs.at("Trolley"), "geoCoords")
          .value()
          .x;
  const double offset =
      sdk::readField<x3d::core::MFDouble>(*defs.at("Axle"), "value")
          .value()
          .at(0);
  const auto fix =
      std::get<dis::EntityStatePdu>(log->sent({}).at(1).body).location;
  // At zero latitude and longitude, up is X, east is Y and north is Z.
  const auto id = line->fullSnapshot().added.at(0);
  const auto drawn =
      line->extractor().item(id).worldTransform.transformPoint({});
  const double rise = 1000 * (fix.x - datum - offset);
  const double run = std::hypot(fix.y, fix.z);
  std::cout << run << " m along line, corrected rise " << rise
            << " mm, rendered sensor height " << 1000 * (drawn.x - datum)
            << " mm\n";
  return !(run == 5 && fix.y == 3 && fix.z == 4 && std::abs(rise - 25) < 1e-5 &&
           drawn.x == datum && drawn.y == 3 && drawn.z == 4);
}
