// Count loan kits by equipment revision in a community centre's rehearsal log.
#include "DisPdu.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <map>
#include <memory>
#include <variant>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
int main() {
  auto log = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = log;
  auto desk =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
    <X3D profile="Full" version="4.1"><Scene>
      <TransmitterPdu networkMode="networkWriter" port="5001" writeInterval="0.5"
          radioID="41" radioEntityTypeKind="7" radioEntityTypeDomain="1"
          radioEntityTypeCountry="39" radioEntityTypeCategory="2"
          radioEntityTypeNomenclature="81" radioEntityTypeNomenclatureVersion="3"/>
      <TransmitterPdu networkMode="networkWriter" port="5001" writeInterval="0.5"
          radioID="42" radioEntityTypeKind="7" radioEntityTypeDomain="1"
          radioEntityTypeCountry="39" radioEntityTypeCategory="2"
          radioEntityTypeNomenclature="81" radioEntityTypeNomenclatureVersion="4"/>
      <TransmitterPdu networkMode="networkWriter" port="5001" writeInterval="0.5"
          radioID="43" description="In repair" enabled="false"/>
    </Scene></X3D>)",
                                                     sdk::Encoding::XML),
                                  options);
  desk->tick(0);
  desk->tick(0.25);
  desk->tick(0.5);
  dis::Endpoint shelf;
  shelf.port = 5001;
  const auto &reports = log->sent(shelf);
  std::map<int, int> revisions;
  for (const auto &packet : reports) {
    const auto &radio = std::get<dis::TransmitterPdu>(packet.body);
    const auto &type = radio.radioType;
    // The generic EntityType holds version and nomenclature in that order.
    if (type.kind != 7 || type.domain != 1 || type.country != 39 ||
        type.category != 2 || type.specific != 81)
      return 1;
    auto [it, first] = revisions.emplace(radio.radioId, type.subcategory);
    if (!first && it->second != type.subcategory)
      return 2;
  }
  std::cout << reports.size() << " reports for " << revisions.size()
            << " kits, revisions " << revisions.at(41) << " and "
            << revisions.at(42) << '\n';
  return reports.size() != 4 || revisions.size() != 2 ||
         revisions.at(41) != 3 || revisions.at(42) != 4;
}
