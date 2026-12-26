// Compare a monorail silhouette with the position at the film's timecode.
// Three archive takes share a station number. Select the take before playback.
#include "DisSystem.hpp"
#include "x3d/nodes/EspduTransform.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;

int main() {
  constexpr auto reel = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform DEF="Car" networkMode="networkReader" readInterval=".5"
      address="reel.invalid" port="4100" multicastRelayHost="dusk.invalid"
      multicastRelayPort="41" rtpHeaderExpected="true" entityID="8"/>
  </Scene></X3D>)";
  auto archive = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = archive;
  auto movie = sdk::RuntimeSession::create(
      sdk::parseDocument(reel, sdk::Encoding::XML), options);
  auto &car = dynamic_cast<const x3d::nodes::EspduTransform &>(
      *movie->scene().defs.at("Car"));
  movie->tick(0);
  const dis::Endpoint wanted{
      car.getAddress(), car.getPort(), car.getMulticastRelayHost(),
      car.getMulticastRelayPort(), car.getRtpHeaderExpected()};
  dis::EntityStatePdu pose;
  pose.entity.entity = 8;
  pose.location.x = 11;
  pose.deadReckoning = 2;
  pose.linearVelocity.x = 8;
  int matches = 0;
  for (const auto &take :
       {dis::Endpoint{"reel.invalid", 4100, "dusk.invalid", 41, true},
        dis::Endpoint{"reel.invalid", 4100, "dusk.invalid", 42, true},
        dis::Endpoint{"reel.invalid", 4100, "noon.invalid", 41, true}}) {
    if (take != wanted)
      continue;
    ++matches;
    archive->inject(take,
                    {.timestamp = x3d::runtime::DisSystem::disTimestamp(.125),
                     .body = pose},
                    take.rtpHeaderExpected);
  }
  movie->tick(.25);
  if (matches != 1 || car.getIsActive())
    return 1;
  movie->tick(.5);
  movie->tick(.75);
  const auto film = dis::deadReckon(pose, .75 - car.getTimestamp()).location.x;
  const auto preview = car.getTranslation().x;
  std::cout << "At 0.75 s the film shows " << film << " m, preview " << preview
            << " m, lead " << film - preview << " m\n";
  return !(car.getIsRtpHeaderHeard() && std::abs(film - 16) < .00002 &&
           preview == 15);
}
