// Estimate berth capacity from a marina lease and reconcile it with the
// actual floating dock when its detailed tile comes into range.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  sdk::SessionOptions options;
  options.inlineResolver =
      x3d::codec::assetResolversFrom([](const std::string &url,
                                        sdk::AssetKind kind) {
        if (kind != sdk::AssetKind::Inline || !url.ends_with("dock.x3d"))
          return sdk::AssetResult::makeFailed();
        std::string tile = R"(<X3D version="4.1" profile="Full"><Scene>
     <Transform translation="3 0 0"><Shape><Box size="18 1 2"/></Shape></Transform>
   </Scene></X3D>)";
        return sdk::AssetResult::makeReady({tile.begin(), tile.end()});
      }).inlineScene;
  auto port = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <Viewpoint DEF="Skiff" position="0 0 20"/>
  <GeoLOD DEF="Lease" geoSystem='"GC"' range="20" child1Url='"dock.x3d"' visible="false"
     bboxCenter="4 0 0" bboxSize="24 2 6" bboxDisplay="true">
     <MetadataFloat DEF="Width" containerField="metadata" name="berthMetres"
        reference="urn:marina:beam" value="4"/>
  </GeoLOD>
 </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  auto &map = port->extractor();
  const auto &defs = port->scene().defs;
  const auto pitch =
      sdk::readField<x3d::core::MFFloat>(*defs.at("Width"), "value")
          .value()
          .at(0);
  port->tick(0);
  const auto lease = map.boundingBoxDisplays().at(0);
  if (!lease.authored || !port->fullSnapshot().added.empty())
    return 1;
  auto &ctx = port->context();
  if (ctx.writeField(defs.at("Lease").get(), "visible", true) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  port->tick(1);
  if (!port->fullSnapshot().added.empty())
    return 3; // Still at the range boundary.
  if (ctx.writeField(defs.at("Skiff").get(), "position",
                     x3d::core::SFVec3f{0, 0, 19}) != sdk::FieldWriteResult::Ok)
    return 4;
  port->tick(2);
  port->tick(3);
  if (port->fullSnapshot().added.size() != 1)
    return 5;
  const auto dock = map.sceneWorldBounds();
  auto vacant = dock.min.x - (lease.center.x - lease.size.x / 2);
  auto planned = std::floor(lease.size.x / pitch),
       built = std::floor(dock.size().x / pitch);
  std::cout << planned << " leased berths, " << built << " complete berths, "
            << vacant << " m unused to west\n";
  return !(planned == 6 && built == 4 && vacant == 2);
}
