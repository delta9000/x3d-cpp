// Simulate a museum's two shuttle lifts. An attendant directs a shared
// "next stop" button to either car. Each car keeps its own place in the tour.
#include "x3d/session.hpp"

#include <cstdint>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto tour = R"(<X3D profile="Interactive" version="4.0"><Scene>
    <BooleanFilter DEF="Button"/>
    <IntegerSequencer DEF="East" key="0 0.25 0.5 0.75" keyValue="0 2 5 2"/>
    <IntegerSequencer DEF="West" key="0 0.25 0.5 0.75" keyValue="0 3 5 3"/>
    <ROUTE fromNode="Button" fromField="inputTrue" toNode="East" toField="next"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(tour, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  const auto button = defs.at("Button"), east = defs.at("East"),
             west = defs.at("West");

  // Select the lobby explicitly. 'next' advances past the current index.
  for (const auto &car : {east, west})
    if (ctx.postEvent(car.get(), "set_fraction", 0.f) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not set starting floor");
  session->tick(0);
  const auto floor = [](const auto &car) {
    return sdk::readField<std::int32_t>(*car, "value_changed").value();
  };
  if (floor(east) != 0 || floor(west) != 0)
    throw std::runtime_error("cars did not start in the lobby");

  int step = 0, floors = 0;
  std::cout << "step,button,east_floor,west_floor\n";
  const auto send = [&](bool down, int expectedEast, int expectedWest) {
    const int beforeEast = floor(east), beforeWest = floor(west);
    if (ctx.postEvent(button.get(), "set_boolean", down) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("button event rejected");
    session->tick(++step);
    const int e = floor(east), w = floor(west);
    std::cout << step << ',' << (down ? "press" : "release") << ',' << e << ','
              << w << '\n';
    if (e != expectedEast || w != expectedWest)
      throw std::runtime_error("wrong stop at step " + std::to_string(step));
    floors += std::abs(e - beforeEast) + std::abs(w - beforeWest);
  };
  const auto press = [&](int e, int w) {
    send(true, e, w);
    send(false, e, w);
  };

  press(2, 0);
  press(5, 0);
  session->removeRoute(button.get(), "inputTrue", east.get(), "next");
  // The session validates endpoints before editing the live route graph.
  try {
    session->addRoute(button.get(), "inputTrue", west.get(), "nexxt");
    throw std::runtime_error("accepted an unknown destination field");
  } catch (const sdk::SceneEditError &error) {
    if (error.kind != sdk::SceneEditError::Kind::UnknownField)
      throw;
  }
  press(5, 0); // The button is isolated during handover.
  session->addRoute(button.get(), "inputTrue", west.get(), "next");
  press(5, 3);
  press(5, 5);
  press(5, 3);
  press(5, 0); // Wrap around to the lobby.
  session->removeRoute(button.get(), "inputTrue", west.get(), "next");
  session->addRoute(button.get(), "inputTrue", east.get(), "next");
  press(2, 0); // Resume East on the return leg.
  press(0, 0);

  std::cout << "Combined travel " << floors * 3.25 << " m\n";
  if (floors != 20)
    throw std::runtime_error("expected two round trips to floor five");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Elevator dispatch: " << error.what() << '\n';
  return 1;
}
