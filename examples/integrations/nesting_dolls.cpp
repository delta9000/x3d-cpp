// A workshop checks wall clearance only once the outer doll and
// its offset insert have arrived. The dolls are modelled as spheres.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  constexpr auto shelf = R"(<X3D profile="Full" version="4.1"><Scene>
  <Inline DEF="Pair" description="Doll set" url='"red/shell.x3d"'/>
  <LoadSensor DEF="Inspect" description="Ready for fit">
   <MetadataDouble name="wall_mm" reference="urn:doll:finish" value="3" containerField="metadata">
     <MetadataString name="colour" reference="urn:doll:series" value='"red"' containerField="metadata"/>
   </MetadataDouble>
   <Inline USE="Pair" containerField="children"/>
  </LoadSensor>
 </Scene></X3D>)";
  bool ready = false;
  auto parts = x3d::codec::assetResolversFrom([&](const std::string &url,
                                                  sdk::AssetKind kind) {
    if (kind != sdk::AssetKind::Inline)
      return sdk::AssetResult::makeFailed();
    std::string xml;
    if (url == "red/shell.x3d")
      xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Sphere radius=".05"/></Shape>
    <Transform translation=".008 0 0"><Inline url='"insert.x3d"'/></Transform></Scene></X3D>)";
    else if (url == "red/insert.x3d") {
      if (!ready)
        return sdk::AssetResult::makePending();
      xml =
          R"(<X3D profile="Full" version="4.1"><Scene><Shape><Sphere radius=".04"/></Shape></Scene></X3D>)";
    } else
      return sdk::AssetResult::makeFailed();
    return sdk::AssetResult::makeReady({xml.begin(), xml.end()});
  });
  sdk::SessionOptions opts;
  opts.inlineResolver = parts.inlineScene;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(shelf, sdk::Encoding::XML, "", parts.proto,
                         parts.inlineScene),
      opts);
  auto watch = s->scene().defs.at("Inspect");
  s->tick(0);
  if (s->fullSnapshot().added.size() != 1 ||
      sdk::readField<bool>(*watch, "isActive") != true)
    return 1;
  ready = true;
  s->tick(1);
  s->tick(2);
  if (sdk::readField<bool>(*watch, "isLoaded") != true)
    return 2;
  auto tag = sdk::readField<SFNode>(*watch, "metadata").value();
  auto series = sdk::readField<SFNode>(*tag, "metadata").value();
  auto wall = sdk::readField<MFDouble>(*tag, "value").value().at(0);
  auto &feed = s->extractor();
  auto ids = s->fullSnapshot().added;
  if (ids.size() != 2 ||
      sdk::readField<MFString>(*series, "value").value().at(0) != "red")
    return 3;
  double mm = -wall;
  for (auto id : ids) {
    auto b = feed.localBounds(id).transformed(feed.item(id).worldTransform);
    mm += (b.center().x == 0 ? 1 : -1) * 1000 * (b.center().x + b.size().x / 2);
  }
  std::cout << "Radial clearance " << mm << " mm\n";
  return !(std::abs(mm + 1) < .01);
}
