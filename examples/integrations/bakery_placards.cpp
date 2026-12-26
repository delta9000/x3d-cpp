// Estimate the artwork budget for a simulated bakery delivery van.
// The model remains unloaded. Its refresh settings describe the proposed
// schedule.
#include "DisPdu.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
using namespace x3d::core;

int main() {
  constexpr auto models = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform entityID="5" applicationID="9" address="localhost"
        networkMode="networkWriter" entityKind="1" entityDomain="1" entityCountry="39"
        entityCategory="12" entitySubcategory="2" entitySpecific="6" entityExtra="4"/>
    <DISEntityManager DEF="Store" applicationID="9" address="localhost">
      <DISEntityTypeMapping kind="1" domain="1" country="39" category="12"
           subcategory="2" specific="6" url='"plain.x3d"' load="false"/>
      <DISEntityTypeMapping DEF="Special" kind="1" domain="1" country="39" category="12"
           subcategory="2" specific="6" extra="4" description="Daily bread"
           url='"bread.x3d"' load="false" autoRefresh="45" autoRefreshTimeLimit="200">
        <MetadataInteger DEF="Size" name="artwork_kib" reference="urn:bakery:sign" value="32" containerField="metadata"/>
      </DISEntityTypeMapping>
    </DISEntityManager>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  options.disNetwork = std::make_shared<dis::LoopbackNetwork>();
  auto shop = sdk::RuntimeSession::create(
      sdk::parseDocument(models, sdk::Encoding::XML), options);
  shop->tick(0);
  shop->tick(.25);
  const auto &defs = shop->scene().defs;
  const auto arrivals =
      sdk::readField<MFNode>(*defs.at("Store"), "addedEntities").value();
  if (arrivals.size() != 1)
    return 1;
  const auto model =
      sdk::readField<MFNode>(*arrivals.at(0), "children").value().at(0);
  if (sdk::readField<MFString>(*model, "url").value() !=
          MFString{"bread.x3d"} ||
      sdk::readField<bool>(*model, "load") != false)
    return 2;
  const auto interval = sdk::readField<double>(*model, "autoRefresh").value();
  const auto limit =
      sdk::readField<double>(*model, "autoRefreshTimeLimit").value();
  if (interval <= 0)
    return 3;
  const auto copies = 1 + std::floor(limit / interval);
  const auto kib =
      copies * sdk::readField<MFInt32>(*defs.at("Size"), "value").value().at(0);
  auto title =
      sdk::readField<std::string>(*defs.at("Special"), "description").value();
  std::cout << title << " would need " << copies << " copies totalling " << kib
            << " KiB\n";
  return title != "Daily bread" || kib != 160 ||
         !sdk::readField<std::string>(*model, "description").value().empty();
}
