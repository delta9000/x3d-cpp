// Size separate tracks for a mock outside-broadcast archive. No sockets.
#include "DisPdu.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <map>
#include <memory>
#include <vector>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
struct Track final : dis::Channel {
  int frames = 0;
  void send(const dis::Pdu &) override { ++frames; }
  std::vector<dis::Received> receive() override { return {}; }
};
struct Archive final : dis::Network {
  std::map<dis::Endpoint, std::shared_ptr<Track>> tracks;
  std::shared_ptr<dis::Channel> open(const dis::Endpoint &key) override {
    return tracks[key] = std::make_shared<Track>();
  }
};
int main() {
  auto archive = std::make_shared<Archive>();
  sdk::SessionOptions options;
  options.disNetwork = archive;
  constexpr auto show = R"(<X3D profile="Full" version="4.1"><Scene>
    <TransmitterPdu networkMode="networkWriter" address="show.invalid" port="5010"
        multicastRelayHost="hall.invalid" multicastRelayPort="2010" rtpHeaderExpected="true"/>
    <SignalPdu networkMode="networkWriter" address="show.invalid" port="5010"
        multicastRelayHost="hall.invalid" multicastRelayPort="2010" rtpHeaderExpected="true"
        writeInterval="0.5" dataLength="8" data="12"/>
    <ReceiverPdu networkMode="networkWriter" address="show.invalid" port="5010"
        multicastRelayHost="lobby.invalid" multicastRelayPort="2011" rtpHeaderExpected="true"
        writeInterval="0.25"/>
    <ReceiverPdu networkMode="networkWriter" address="show.invalid" port="5010"
        multicastRelayHost="hall.invalid" multicastRelayPort="2010" rtpHeaderExpected="false"
        writeInterval="0"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(show, sdk::Encoding::XML), options);
  for (int i = 0; i <= 4; ++i)
    session->tick(i / 4.0);
  const auto &tracks = archive->tracks;
  const int stage =
      tracks.at({"show.invalid", 5010, "hall.invalid", 2010, true})->frames;
  const int lobby =
      tracks.at({"show.invalid", 5010, "lobby.invalid", 2011, true})->frames;
  const int paused =
      tracks.at({"show.invalid", 5010, "hall.invalid", 2010, false})->frames;
  std::cout << tracks.size() << " tracks with " << stage + lobby + paused
            << " frames in 1 s\n";
  return tracks.size() != 3 || stage != 5 || lobby != 5 || paused != 0;
}
