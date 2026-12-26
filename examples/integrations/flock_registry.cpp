// Replay bird sightings above a wetland. The station only needs model
// identifiers for its census, so no Inline assets or UDP sockets are opened.
#include "DisPdu.hpp"
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;

int main() try {
  // Local exercise codes. A zero ends the matching prefix, so the
  // species-specific entry must specify country before category.
  constexpr auto reserve = R"(<X3D profile="Full" version="4.0"><Scene>
    <Group DEF="Flock"/>
    <DISEntityManager DEF="Station" siteID="7" port="62072">
      <DISEntityTypeMapping kind="3" domain="2"
          url='"bird.x3d"' load="false"/>
      <DISEntityTypeMapping kind="3" domain="2" country="225" category="4"
          url='"crane.x3d"' load="false"/>
    </DISEntityManager>
    <ROUTE fromNode="Station" fromField="addedEntities" toNode="Flock" toField="addChildren"/>
    <ROUTE fromNode="Station" fromField="removedEntities" toNode="Flock" toField="removeChildren"/>
  </Scene></X3D>)";
  auto radio = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = radio;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(reserve, sdk::Encoding::XML), options);
  session->tick(0); // Subscribe before sending sightings.
  dis::Endpoint station;
  station.port = 62072;
  const auto sighting = [&](int site, int tag, int species, double height,
                            bool departed = false) {
    dis::EntityStatePdu fix;
    fix.entity = {site, 1, tag};
    fix.type = {3, 2, 225, species, 0, 0, 0};
    fix.location = {0, 0, height};
    if (departed)
      fix.appearance = dis::kAppearanceDeactivated;
    dis::Pdu packet;
    packet.body = fix;
    radio->inject(station, packet);
  };

  using Census = std::map<int, std::pair<std::string, float>>;
  const auto census = [&](double now, const Census &expected) {
    session->tick(now);
    const auto flock = session->scene().defs.at("Flock");
    const auto birds =
        sdk::readField<x3d::core::MFNode>(*flock, "children").value();
    Census live;
    for (const auto &bird : birds) {
      const auto tag = sdk::readField<int>(*bird, "entityID").value();
      const auto pos =
          sdk::readField<x3d::core::SFVec3f>(*bird, "translation").value();
      const auto models =
          sdk::readField<x3d::core::MFNode>(*bird, "children").value();
      if (models.size() != 1 ||
          sdk::readField<bool>(*models.front(), "load").value())
        throw std::runtime_error("expected one unloaded bird model");
      const auto urls =
          sdk::readField<x3d::core::MFString>(*models.front(), "url").value();
      live.emplace(tag, std::pair{urls.at(0), pos.y});
      std::cout << now << " s, tag " << tag << ", " << urls.at(0) << ", "
                << pos.y << " m above wetland\n";
    }
    if (live != expected || live.size() != birds.size())
      throw std::runtime_error("duplicate or incorrect bird track");
  };

  sighting(7, 11, 4, 35);
  sighting(7, 11, 4, 42); // Same tag again before the census.
  sighting(7, 12, 9, 87); // Unknown species gets a generic silhouette.
  sighting(8, 13, 4, 90); // Outside this station's area.
  census(1, {{11, {"crane.x3d", 42}}, {12, {"bird.x3d", 87}}});
  sighting(7, 11, 4, 42, true);
  census(2, {{12, {"bird.x3d", 87}}});
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Flock registry failed: " << error.what() << '\n';
  return 1;
}
