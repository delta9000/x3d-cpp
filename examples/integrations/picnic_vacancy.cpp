// An offline park map samples occupied tables until the reservation feed
// expires.
#include "x3d/nodes/GeoMetadata.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  sdk::SessionOptions options;
  int polls = 0;
  options.assetResolver = [&](const std::string &url, sdk::AssetKind kind) {
    if (url != "tables.bin" || kind != sdk::AssetKind::Metadata)
      return sdk::AssetResult::makeFailed();
    ++polls;
    return sdk::AssetResult::makeReady({static_cast<unsigned char>(2 * polls)});
  };
  auto park = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <GeoMetadata description="Birch glade" url='"tables.bin"' autoRefresh="3" autoRefreshTimeLimit="7">
    <MetadataInteger DEF="Lease" containerField="metadata" name="tables"
       reference="urn:picnic:site" value="6"/>
  </GeoMetadata>
 </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  const auto record = park->extractor().geoMetadata().at(0);
  if (!record.node || !record.appliesToScene() ||
      record.description != "Birch glade")
    return 1;
  const auto tables = sdk::readField<x3d::core::MFInt32>(
                          *park->scene().defs.at("Lease"), "value")
                          .value()
                          .at(0);
  double next = 0;
  int freeTables = 0, freeSeconds = 0;
  for (int t = 0; t < 10; ++t) {
    park->tick(t);
    if (t >= record.node->getAutoRefreshTimeLimit())
      continue;
    if (t >= next) {
      const auto reading = park->extractor().resolveGeoMetadata(*record.node);
      if (!reading.ready() || reading.bytes.size() != 1)
        return 2;
      freeTables = tables - reading.bytes.front();
      next += record.node->getAutoRefresh();
    }
    freeSeconds += freeTables;
  }
  std::cout << record.description << " had " << freeSeconds
            << " table-seconds available in " << polls << " samples\n";
  return !(polls == 3 && freeSeconds == 18 && freeTables == 0);
}
