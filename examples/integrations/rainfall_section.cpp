// Interpolate a shower depth along a straight transect in an offline radio map.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  auto map =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
    <X3D profile="Full" version="4.1"><Scene>
      <TransmitterPdu DEF="Hill" geoSystem='"GC"' geoCoords="6378137 300 400">
        <MetadataDouble containerField="metadata" name="rain_mm" reference="urn:survey:hour" value="24"/>
      </TransmitterPdu>
      <ReceiverPdu DEF="Kiosk" geoSystem='"GC"' geoCoords="6378137 120 160"/>
      <SignalPdu DEF="Beach" geoSystem='"GC"' geoCoords="6378137 0 0">
        <MetadataDouble containerField="metadata" name="rain_mm" reference="urn:survey:hour" value="12"/>
      </SignalPdu>
      <ReceiverPdu description="No recorded fix" geoSystem='"GC"' geoCoords="0 0 0"/>
    </Scene></X3D>)",
                                                     sdk::Encoding::XML));
  map->fullSnapshot();
  std::map<const sdk::X3DNode *, x3d::core::SFVec3f> fixes;
  int missing = 0;
  for (const auto &pin : map->extractor().disPduVisuals()) {
    auto p = pin.world.transformPoint({0, 0, 0});
    if (p.x == 0 && p.y == 0 && p.z == 0)
      ++missing;
    else
      fixes.emplace(pin.node, p);
  }
  const auto &defs = map->scene().defs;
  const auto distance = [&](const char *name) {
    const auto p = fixes.at(defs.at(name).get()),
               q = fixes.at(defs.at("Beach").get());
    return std::hypot(p.x - q.x, p.y - q.y, p.z - q.z);
  };
  const auto depth = [&](const char *name) {
    const auto meta =
        sdk::readField<x3d::core::SFNode>(*defs.at(name), "metadata").value();
    if (!meta)
      throw std::runtime_error("Missing gauge depth");
    return sdk::readField<x3d::core::MFDouble>(*meta, "value").value().at(0);
  };
  const double base = distance("Hill"), along = distance("Kiosk");
  if (base <= 0 || along > base)
    return 1;
  const double mm = std::lerp(depth("Beach"), depth("Hill"), along / base);
  std::cout << "Kiosk at " << along << " m along " << base << " m survey, "
            << mm << " mm rain\n";
  return missing != 1 || fixes.size() != 3 || std::abs(base - 500) > 0.001 ||
         std::abs(along - 200) > 0.001 || std::abs(mm - 16.8) > 1e-6;
}
