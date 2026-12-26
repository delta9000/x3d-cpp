// A synthetic parcel bundle contains a taxable land mask and a scale.
// The two parts share a label. A file hit alone cannot approve billing.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <string>
#include <vector>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  constexpr auto ledger = R"(<X3D profile="Full" version="4.1"><Scene>
  <LoadSensor DEF="Bundle" enabled="false" description="Parcel survey">
    <ImageTexture containerField="children" url='"lot-37"'/>
    <GeoMetadata containerField="children" url='"lot-37"' description="Survey scale">
      <MetadataFloat DEF="Rate" name="rate" reference="urn:tax:per-square-metre" value="2.5" containerField="metadata">
        <MetadataString name="currency" reference="urn:tax:unit" value='"EUR"' containerField="metadata"/>
      </MetadataFloat>
    </GeoMetadata>
  </LoadSensor>
 </Scene></X3D>)";
  std::vector<unsigned char> mask;
  int area = 0, polls = 0;
  sdk::SessionOptions opts;
  opts.assetResolverWithBase = [&](const std::string &url, sdk::AssetKind kind,
                                   const std::string &base) {
    if (url != "lot-37" || base != "ledger")
      return sdk::AssetResult::makeFailed();
    if (kind == sdk::AssetKind::Texture) {
      mask = {1, 0, 1, 1, 1, 0};
      return sdk::AssetResult::makeReady(mask);
    }
    if (kind != sdk::AssetKind::Metadata)
      return sdk::AssetResult::makeFailed();
    if (++polls == 1)
      return sdk::AssetResult::makePending();
    area = 25;
    return sdk::AssetResult::makeReady({25});
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(ledger, sdk::Encoding::XML, "ledger"), opts);
  auto bundle = s->scene().defs.at("Bundle");
  s->tick(0);
  if (!mask.empty() || polls ||
      s->context().writeField(bundle.get(), "enabled", true) !=
          sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  if (sdk::readField<float>(*bundle, "progress") != .5f || area)
    return 2;
  s->tick(2);
  if (sdk::readField<bool>(*bundle, "isLoaded") != true)
    return 3;
  auto rate = s->scene().defs.at("Rate");
  auto unit = sdk::readField<SFNode>(*rate, "metadata").value();
  auto currency = sdk::readField<MFString>(*unit, "value").value().at(0);
  auto taxable = std::count(mask.begin(), mask.end(), 1) * area;
  auto levy = taxable * sdk::readField<MFFloat>(*rate, "value").value().at(0);
  std::cout << taxable << " m^2 taxed at " << levy << " " << currency
            << " total\n";
  return !(currency == "EUR" && levy == 250 && polls == 2);
}
