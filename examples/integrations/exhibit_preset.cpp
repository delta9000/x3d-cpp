// Restore a radio museum's optional exhibit records from a catalogue appendix.
#include "DisPdu.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <variant>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
int main() {
  constexpr auto exhibit = R"(<X3D profile="Full" version="4.1"><Scene>
    <TransmitterPdu networkMode="networkWriter" port="5011"
        inputSource="2" modulationTypeMajor="3" modulationTypeDetail="1"
        modulationTypeSystem="1" modulationTypeSpreadSpectrum="1"
        lengthOfModulationParameters="4" antennaPatternType="1" antennaPatternLength="8">
      <MetadataInteger DEF="Appendix" containerField="metadata" name="catalogue_bytes"
          reference="urn:radio:exhibit-2-3-1-1-1-1" value="4 7 2 3  22 9 8 4 6 2 5 17"/>
    </TransmitterPdu>
  </Scene></X3D>)";
  auto tape = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = tape;
  auto museum = sdk::RuntimeSession::create(
      sdk::parseDocument(exhibit, sdk::Encoding::XML), options);
  museum->tick(0);
  dis::Endpoint exhibitTrack;
  exhibitTrack.port = 5011;
  auto record =
      std::get<dis::TransmitterPdu>(tape->sent(exhibitTrack).at(0).body);
  const std::array preset{record.inputSource,
                          record.modulationMajor,
                          record.modulationDetail,
                          record.modulationSystem,
                          record.modulationSpreadSpectrum,
                          record.antennaPatternType};
  std::string key = "urn:radio:exhibit";
  for (int code : preset)
    key += "-" + std::to_string(code);
  if (!record.modulationParameters.empty() || !record.antennaPattern.empty())
    return 1;
  const auto &appendix = *museum->scene().defs.at("Appendix");
  if (sdk::readField<std::string>(appendix, "reference") != key)
    return 4;
  auto bytes = sdk::readField<x3d::core::MFInt32>(appendix, "value").value();
  const auto restore = [&] {
    if (record.lengthOfModulationParameters < 0 ||
        record.antennaPatternLength < 0)
      return false;
    if (bytes.size() != std::size_t(record.lengthOfModulationParameters) +
                            record.antennaPatternLength)
      return false;
    for (int v : bytes)
      if (v < 0 || v > 255)
        return false;
    const auto split = bytes.begin() + record.lengthOfModulationParameters;
    record.modulationParameters.assign(bytes.begin(), split);
    record.antennaPattern.assign(split, bytes.end());
    return true;
  };
  if (!restore())
    return 2;
  bytes.pop_back();
  if (restore())
    return 3;
  std::cout << record.modulationParameters.size() << " parameter bytes and "
            << record.antennaPattern.size() << " pattern bytes recovered\n";
  return record.modulationParameters.size() != 4 ||
         record.antennaPattern.size() != 8 ||
         record.modulationParameters.back() != 3 ||
         record.antennaPattern.front() != 22;
}
