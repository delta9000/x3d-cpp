// Reverse Dutch auction for a freight contract. The buyer raises the offer
// by $25 each second until a carrier accepts. Shorter delivery wins a tie.
#include "x3d/session.hpp"

#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string_view>

namespace sdk = x3d::sdk;

namespace {
constexpr auto floorScene = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <TimeSensor DEF="Clock" cycleInterval="8"/>
  <IntegerSequencer DEF="Dollars" key="0 .125 .25 .375 .5 .625 .75 .875 1"
                    keyValue="800 825 850 875 900 925 950 975 1000"/>
  <BooleanFilter DEF="Accept"/>
  <TimeTrigger DEF="Hammer"/>
  <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Dollars" toField="set_fraction"/>
  <ROUTE fromNode="Accept" fromField="inputTrue" toNode="Hammer" toField="set_boolean"/>
  <ROUTE fromNode="Hammer" fromField="triggerTime" toNode="Clock" toField="set_stopTime"/>
</Scene></X3D>)";

struct Carrier {
  std::string_view name;
  int minimum, days;
};
constexpr Carrier fleet[] = {
    {"Quay", 860, 4}, {"Mast", 875, 2}, {"Hull", 900, 1}};

void auction(bool filtered) {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(floorScene, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto clock = defs.at("Clock"), board = defs.at("Dollars");
  const auto button = defs.at(filtered ? "Accept" : "Hammer");
  auto price = [&] {
    return sdk::readField<std::int32_t>(*board, "value_changed").value();
  };
  const Carrier *winner = nullptr;
  int offers = 0;
  for (int second = 0; second <= 8; ++second) {
    session->tick(second);
    if (!sdk::readField<bool>(*clock, "isActive").value())
      break;
    if (price() != 800 + 25 * second)
      throw std::runtime_error("incorrect offer on the board");
    for (const auto &carrier : fleet)
      if (price() >= carrier.minimum) {
        ++offers;
        if (!winner || carrier.days < winner->days)
          winner = &carrier;
      }
    // Replay a stray button release at one second. A TimeTrigger responds
    // to either boolean, so the live desk routes only presses to the hammer.
    if (second == 1 || winner) {
      if (session->context().postEvent(button.get(), "set_boolean",
                                       winner != nullptr) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("button event rejected");
      session->tick(second); // Timestamp the decision in this price round.
    }
  }
  session->tick(10);
  const auto stop = sdk::readField<double>(*clock, "time").value();
  if (sdk::readField<bool>(*clock, "isActive").value() ||
      stop != (filtered ? 3 : 1) || price() != (filtered ? 875 : 825))
    throw std::runtime_error("clock or price changed after the hammer");
  if (filtered && (!winner || winner->name != "Mast" || offers != 2))
    throw std::runtime_error("failed to resolve simultaneous acceptances");
  if (!filtered && offers)
    throw std::runtime_error("unexpected acceptance before release");
  std::cout << (filtered ? "Filtered" : "Direct") << " at " << stop << " s, $"
            << price() << ", " << offers << " acceptances, "
            << (winner ? winner->name : "no award") << '\n';
}
} // namespace

int main() try {
  auction(false);
  auction(true);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Auction failed: " << error.what() << '\n';
  return 1;
}
