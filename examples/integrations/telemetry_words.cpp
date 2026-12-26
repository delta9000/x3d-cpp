// Receive a remote weather station's two big-endian 16-bit readings.
// Temperatures are signed tenths of a degree C, humidity unsigned tenths of a
// percent.
#include "DisPdu.hpp"
#include "x3d/session.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <variant>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
using x3d::core::MFInt32;

namespace {
MFInt32 encode(std::int16_t temperature, std::uint16_t humidity) {
  const auto bits = static_cast<std::uint16_t>(temperature);
  return {bits >> 8, bits & 255, humidity >> 8, humidity & 255};
}
} // namespace

int main() try {
  // Start with the common mistake of placing whole words in the MFInt32.
  constexpr auto weather = R"(<X3D profile="Full" version="4.0"><Scene>
    <SignalPdu DEF="Ridge" siteID="4" applicationID="2" entityID="12"
      radioID="1" networkMode="networkWriter" port="62101" writeInterval="1"
      dataLength="32" data="-35 875"/>
    <SignalPdu DEF="Lab" siteID="4" applicationID="2" entityID="12"
      radioID="1" networkMode="networkReader" port="62101" readInterval="0.25"/>
  </Scene></X3D>)";
  auto network = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = network;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(weather, sdk::Encoding::XML), options);
  auto *station = session->scene().defs.at("Ridge").get();
  const auto &lab = *session->scene().defs.at("Lab");
  dis::Endpoint channel;
  channel.port = 62101;
  const auto receive = [&](unsigned second) {
    session->tick(second);        // Writer transmits once per second.
    session->tick(second + 0.25); // Reader polls the loopback queue.
    const auto &log = network->sent(channel);
    if (log.size() != second + 1 ||
        sdk::readField<bool>(lab, "isActive") != true)
      throw std::runtime_error("missed weather report");
    const auto &sent = std::get<dis::SignalPdu>(log.back().body);
    const auto bytes = sdk::readField<MFInt32>(lab, "data").value();
    if (sent.dataLength != 32 || sdk::readField<int>(lab, "dataLength") != 32 ||
        bytes != MFInt32(sent.data.begin(), sent.data.end()))
      throw std::runtime_error("weather report changed in transit");
    return bytes;
  };
  const auto shortReport = receive(0);
  if (shortReport != MFInt32{221, 107})
    throw std::runtime_error("expected just the low byte of each word");
  std::cout << "Rejected " << shortReport.size()
            << " bytes for 32 declared bits\n";

  const auto sample = [&](unsigned second, std::int16_t air, std::uint16_t rh,
                          const MFInt32 &expected) {
    if (session->context().writeField(station, "data", encode(air, rh)) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not load weather report");
    const auto bytes = receive(second);
    if (bytes.size() != 4 || bytes != expected)
      throw std::runtime_error("invalid 32-bit payload");
    const int raw = 256 * bytes[0] + bytes[1];
    const int tenthsC = raw >= 32768 ? raw - 65536 : raw;
    const int tenthsRH = 256 * bytes[2] + bytes[3];
    if (tenthsC != air || tenthsRH != rh)
      throw std::runtime_error("decoded measurements differ from station");
    std::cout << second << " s, " << tenthsC / 10.0 << " C, " << tenthsRH / 10.0
              << "% RH\n";
  };
  sample(1, -35, 875, {255, 221, 3, 107});
  sample(2, 0, 1000, {0, 0, 3, 232});
  sample(3, 263, 520, {1, 7, 2, 8});
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Telemetry: " << error.what() << '\n';
  return 1;
}
