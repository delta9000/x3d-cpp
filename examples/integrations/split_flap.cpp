// Restore a two-drum split-flap board in a postal sorting museum.
// Call chute B1 from C2. Each four-position drum has one unlettered flap.
#include "x3d/session.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto board = R"(#X3D V4.0 utf8
PROFILE Immersive
DEF Row Switch { whichChoice 2 children [
  Shape { geometry Text { string ["A"] } }
  Shape { geometry Text { string ["B"] } }
  Shape { geometry Text { string ["C"] } }
] }
Transform { translation 1 0 0 children [
  DEF Bay Switch { whichChoice 1 children [
    Shape { geometry Text { string ["1"] } }
    Shape { geometry Text { string ["2"] } }
    Shape { geometry Text { string ["3"] } }
  ] }
] }
DEF Letters IntegerSequencer { key [0 .25 .5 .75] keyValue [-1 0 1 2] }
DEF Numbers IntegerSequencer { key [0 .25 .5 .75] keyValue [-1 0 1 2] }
ROUTE Letters.value_changed TO Row.set_whichChoice
ROUTE Numbers.value_changed TO Bay.set_whichChoice
)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(board, sdk::Encoding::ClassicVRML));
  const auto &defs = session->scene().defs;
  const auto send = [&](const char *motor, const char *field, auto value) {
    if (session->context().postEvent(defs.at(motor).get(), field, value) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("motor command rejected");
  };
  const auto read = [&](const char *drum, std::string_view faces) {
    const auto index =
        sdk::readField<std::int32_t>(*defs.at(drum), "whichChoice").value();
    return faces.at(index + 1);
  };
  const auto inspect = [&](int ms, std::string_view expected) {
    session->tick(ms / 1000.0);
    const std::string code{read("Row", " ABC"), read("Bay", " 123")};
    const auto printed = session->fullSnapshot().added.size();
    std::cout << ms << " ms [" << code << "] " << printed << " visible\n";
    const std::size_t visible = (expected[0] != ' ') + (expected[1] != ' ');
    if (code != expected || printed != visible)
      throw std::runtime_error("wrong chute or stale flap");
  };

  // The visible Switch position does not initialise the sequencer cursor.
  // A trial pulse from C therefore shows A instead of the blank.
  inspect(0, "C2");
  send("Letters", "next", true);
  inspect(25, "A2");

  // Restore both cursors from the physical detents before starting the call.
  send("Letters", "set_fraction", 0.75f);
  send("Numbers", "set_fraction", 0.5f);
  inspect(50, "C2");
  constexpr std::string_view expected[] = {"C2", " 2", " 3", "A3", "A3",
                                           "B ", "B ", "B ", "B1", "B1"};
  // Three teeth each at 50 and 75 ms per tooth. At 150 ms both click.
  for (int elapsed = 25; elapsed <= 250; elapsed += 25) {
    if (elapsed <= 150 && elapsed % 50 == 0)
      send("Letters", "next", true);
    if (elapsed % 75 == 0)
      send("Numbers", "next", true);
    inspect(50 + elapsed, expected[elapsed / 25 - 1]);
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Split-flap test failed: " << error.what() << '\n';
  return 1;
}
