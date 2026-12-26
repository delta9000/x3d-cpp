// Replay a regatta on a shore display. Track two sailors approaching a
// finish line 100 m north of the start, including a missed radio report.
#include "DisPdu.hpp"
#include "DisSystem.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;

int main() try {
  constexpr auto course = R"(<X3D profile="Full" version="4.0"><Scene>
    <EspduTransform DEF="Ava" siteID="1" applicationID="2" entityID="17"
        networkMode="networkReader" port="62040" readInterval="0.25">
      <Shape DEF="Marker"><Sphere radius="0.5"/></Shape>
    </EspduTransform>
    <EspduTransform DEF="Bo" siteID="1" applicationID="2" entityID="42"
        networkMode="networkReader" port="62040" readInterval="0.25">
      <Shape USE="Marker"/>
    </EspduTransform>
  </Scene></X3D>)";

  auto radio = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = radio;
  options.disOptions.entityTimeout = 2;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(course, sdk::Encoding::XML), options);
  session->tick(0); // Open the loopback channel before injecting packets.
  session->fullSnapshot();

  dis::Endpoint race;
  race.port = 62040;
  const auto report = [&](double now, int sail, double east, double north,
                          float speed) {
    dis::EntityStatePdu fix;
    fix.entity = {1, 2, sail};
    fix.location = {east, north, 0};
    fix.linearVelocity = {0, speed, 0};
    fix.deadReckoning = 2; // Fixed orientation, constant world velocity.
    dis::Pdu packet;
    packet.timestamp = x3d::runtime::DisSystem::disTimestamp(now);
    packet.body = fix;
    radio->inject(race, packet);
  };

  std::cout << "seconds,sailor,metres_to_finish,tracking\n";
  const auto check = [&](double now, float ava, float bo, bool avaLive) {
    session->tick(now);
    session->delta();
    const auto &feed = session->extractor();
    const auto &ids = feed.placementOrder();
    if (ids.size() != 2)
      throw std::runtime_error("expected one marker per sailor");
    const auto marker = [&](std::size_t i, const char *name, float east,
                            float remaining, bool live) {
      const auto &node = *session->scene().defs.at(name);
      const bool active = sdk::readField<bool>(node, "isActive").value();
      const auto p = feed.item(ids.at(i)).worldTransform.transformPoint({});
      const float distance = 100 + p.z; // DIS north is X3D -Z.
      std::cout << now << ',' << name << ',' << distance << ','
                << (active ? "live" : "stale") << '\n';
      if (active != live ||
          !(std::hypot(p.x - east, p.y, distance - remaining) < 0.001f))
        throw std::runtime_error(std::string(name) + " tracking mismatch at " +
                                 std::to_string(now) + " s");
    };
    marker(0, "Ava", -3, ava, avaLive);
    marker(1, "Bo", 3, bo, true);
  };

  report(1, 42, 3, 95, 2);
  report(1, 17, -3, 94, 3);
  check(1, 6, 5, true);
  check(2, 3, 3, true); // No new packets.
  report(3, 42, 3, 99, 2);
  check(3, 0, 1, true);   // Still live exactly at the timeout.
  check(4, 0, -1, false); // Ava's marker freezes. Bo crosses.
  report(5, 17, -3, 102, 1);
  check(5, -2, -3, true);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Regatta tracking: " << error.what() << '\n';
  return 1;
}
