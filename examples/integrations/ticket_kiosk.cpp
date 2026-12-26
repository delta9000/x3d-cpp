// A station kiosk accepts a zone code from a keyboard or a barcode reader.
// Each Enter requests another ticket, even if two passengers go to the same
// zone.
#include "x3d/session.hpp"

#include <any>
#include <exception>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto keypad = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <StringSensor DEF="Zone"/>
  </Scene></X3D>)";
  std::vector<std::string> requests;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(keypad, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto zone = session->scene().defs.at("Zone");
  const auto listener =
      ctx.observe(zone.get(), "finalText", [&](const auto &event) {
        requests.push_back(std::any_cast<const std::string &>(event.value));
      });
  auto &keys = ctx.keys();
  const auto type = [&](const std::string &character) {
    keys.pushCharacter(character, true);
    keys.pushCharacter(character, false);
  };
  int frame = 0;
  const auto preview = [&](const std::string &expected, bool active) {
    session->tick(++frame * 0.05);
    if (sdk::readField<std::string>(*zone, "enteredText") != expected ||
        sdk::readField<bool>(*zone, "isActive") != active)
      throw std::runtime_error("incorrect zone preview at frame " +
                               std::to_string(frame));
  };
  // End each scan on its own tick. Enter clears enteredText silently.
  const auto submit = [&] {
    keys.pushTerminator();
    preview("", false);
  };

  type("A");
  type("\xc3\xa9"); // Accidental é, two UTF-8 bytes.
  preview("A\xc3\xa9", true);
  keys.pushDeletion();
  preview("A", true);
  type("2");
  preview("A2", true);
  if (!requests.empty())
    throw std::runtime_error("charged for an unconfirmed zone");
  submit();
  type("A");
  type("2");
  submit();
  submit(); // Blank confirmation.
  type("X");
  submit(); // Unknown zone.
  type("B");
  type("1");
  submit();
  ctx.removeListener(listener);
  if (requests != std::vector<std::string>{"A2", "A2", "", "X", "B1"})
    throw std::runtime_error("missing or unexpected ticket request");

  const std::map<std::string, int> fares{{"A2", 275}, {"B1", 450}};
  int tickets = 0, cents = 0;
  for (const auto &code : requests) {
    if (const auto fare = fares.find(code); fare != fares.end()) {
      cents += fare->second;
      std::cout << "Ticket " << ++tickets << " to " << code << ", "
                << fare->second << " cents\n";
    }
  }
  std::cout << requests.size() << " requests, " << tickets << " issued, "
            << cents << " cents due\n";
  if (tickets != 3 || cents != 1000)
    throw std::runtime_error("incorrect fare total");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Ticket kiosk: " << error.what() << '\n';
  return 1;
}
