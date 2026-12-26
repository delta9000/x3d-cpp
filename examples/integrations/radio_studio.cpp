// Check the studio's off-air monitor against the scheduled FM transmitter.
// Both DIS status reports are synthetic. No audio or radio hardware is used.
#include "DisPdu.hpp"
#include "DisSystem.hpp"
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;

namespace {
struct Check {
  double carrierHz;
  int heardRadio;
  float dBm;
  int displayedHz;
  float marginDb;
  bool confirmed;
};
} // namespace

int main() try {
  constexpr auto studio = R"(<X3D profile="Full" version="4.0"><Scene>
    <TransmitterPdu DEF="Tower" siteID="3" applicationID="1" entityID="15"
      radioID="7" networkMode="networkReader" port="62100" readInterval="0.5"/>
    <ReceiverPdu DEF="Monitor" siteID="3" applicationID="1" entityID="16"
      radioID="2" networkMode="networkReader" port="62100" readInterval="0.5"/>
  </Scene></X3D>)";
  auto network = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = network;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(studio, sdk::Encoding::XML), options);
  session->tick(0);
  const auto &tower = *session->scene().defs.at("Tower");
  const auto &monitor = *session->scene().defs.at("Monitor");
  dis::Endpoint reports;
  reports.port = 62100;

  constexpr int stationHz = 93'700'000;
  constexpr float floorDbm = -75;
  constexpr Check checks[] = {
      {stationHz, 7, -54, stationHz, 21, true},
      {stationHz, 7, -75, stationHz, 0, true},
      {stationHz, 7, -76, stationHz, -1, false},
      {stationHz, 8, -40, stationHz, 35, false},          // Spare radio.
      {2'450'000'000., 7, -52, 2'147'483'647, 23, false}, // SFInt32 limit.
  };
  double now = 0;
  std::cout << "seconds,display_Hz,heard_radio,margin_dB,confirmed\n";
  for (const auto &test : checks) {
    dis::TransmitterPdu tx;
    tx.entity = {3, 1, 15};
    tx.radioId = 7;
    tx.transmitState = 2;
    tx.frequency = test.carrierHz;
    dis::ReceiverPdu rx;
    rx.entity = {3, 1, 16};
    rx.radioId = 2;
    rx.receiverState = 2;
    rx.transmitter = tx.entity;
    rx.transmitterRadioId = test.heardRadio;
    rx.receivedPower = test.dBm;
    now += 0.5;
    const auto stamp = x3d::runtime::DisSystem::disTimestamp(now);
    network->inject(reports, {.timestamp = stamp, .body = tx});
    network->inject(reports, {.timestamp = stamp, .body = rx});
    session->tick(now);

    const auto hz = sdk::readField<int>(tower, "frequency").value();
    const auto heard =
        sdk::readField<int>(monitor, "transmitterRadioID").value();
    const float margin =
        sdk::readField<float>(monitor, "receivedPower").value() - floorDbm;
    // A live receiver can report a different source. Match its full address.
    const bool sameSource =
        sdk::readField<int>(monitor, "transmitterSiteID") == tx.entity.site &&
        sdk::readField<int>(monitor, "transmitterApplicationID") ==
            tx.entity.application &&
        sdk::readField<int>(monitor, "transmitterEntityID") ==
            tx.entity.entity &&
        heard == tx.radioId;
    const bool confirmed = sameSource && hz == stationHz && margin >= 0 &&
                           sdk::readField<int>(tower, "transmitState") == 2 &&
                           sdk::readField<int>(monitor, "receiverState") == 2;
    std::cout << now << ',' << hz << ',' << heard << ',' << margin << ','
              << std::boolalpha << confirmed << '\n';
    if (sdk::readField<bool>(tower, "isActive") != true ||
        sdk::readField<bool>(monitor, "isActive") != true ||
        hz != test.displayedHz || heard != test.heardRadio ||
        margin != test.marginDb || confirmed != test.confirmed)
      throw std::runtime_error("unexpected station confirmation");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Radio studio: " << error.what() << '\n';
  return 1;
}
