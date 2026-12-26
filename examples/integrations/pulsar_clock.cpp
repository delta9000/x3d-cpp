// Fold synthetic photon arrivals into a 2 ms pulsar period. A receiver
// accepts photons only in the first 1.5 microseconds of each rotation.
#include "x3d/session.hpp"

#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace {
// A TimeSensor sends fraction 1 at a positive boundary. Both endpoints
// therefore open the gate. The middle key is 1.5 / 2000.
constexpr auto receiver = R"(<X3D profile="Full" version="4.1"><Scene>
  <TimeSensor DEF="Spin" cycleInterval="0.002" loop="true"/>
  <BooleanSequencer DEF="Gate" key="0 0.00075 1" keyValue="true false true"/>
  <ROUTE fromNode="Spin" fromField="fraction_changed" toNode="Gate" toField="set_fraction"/>
</Scene></X3D>)";

auto clockAt(double epoch) {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(receiver, sdk::Encoding::XML));
  const auto spin = session->scene().defs.at("Spin");
  if (session->context().writeField(spin.get(), "startTime", epoch) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not set pulse epoch");
  session->tick(epoch);
  return session;
}
} // namespace

int main() try {
  // 2300-01-01 UTC as Unix seconds. Compare two distinct photon tags
  // with the timestamps that actually reach the absolute-time sensor.
  constexpr std::int64_t epochUs = 10'413'792'000'000'000;
  constexpr double epoch = epochUs / 1e6;
  auto absolute = clockAt(epoch);
  const auto spin = absolute->scene().defs.at("Spin");
  absolute->tick(epoch + 1e-6);
  const double first = sdk::readField<double>(*spin, "time").value();
  absolute->tick(epoch + 2e-6);
  const double second = sdk::readField<double>(*spin, "time").value();
  std::cout << "Absolute offsets (us) " << (first - epoch) * 1e6 << " and "
            << (second - epoch) * 1e6 << '\n';
  if (first != second || !(first > epoch))
    throw std::runtime_error("expected coincident absolute timestamps");

  // Subtract the epoch while both values are still integer microseconds.
  auto local = clockAt(0);
  const auto timer = local->scene().defs.at("Spin");
  const auto gate = local->scene().defs.at("Gate");
  int accepted = 0;
  std::cout << "arrival_us,rotation,phase_us,accepted\n";
  for (int offset : {1, 2, 1999, 2000, 2001, 2002, 86001, 86002}) {
    const auto arrival = epochUs + offset;
    local->tick((arrival - epochUs) / 1e6);
    const int turns =
        sdk::readField<std::int32_t>(*timer, "cycleCount").value();
    const auto phase =
        sdk::readField<float>(*timer, "fraction_changed").value();
    const bool open = sdk::readField<bool>(*gate, "value_changed").value();
    const double phaseUs = phase == 1 ? 0 : phase * 2000.0;
    std::cout << offset << ',' << turns << ',' << phaseUs << ',' << open
              << '\n';
    if (turns != offset / 2000 ||
        !(std::abs(phaseUs - offset % 2000) < 0.001) ||
        open != (offset % 2000 < 2))
      throw std::runtime_error("incorrect photon assignment");
    accepted += open;
  }
  std::cout << accepted << " photons in the pulse window\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Pulsar clock failed: " << error.what() << '\n';
  return 1;
}
