// Train a court reporter on a six-key practice pad. A stroke ends when the
// last finger lifts. Spell each stroke in steno order, regardless of timing.
#include "x3d/session.hpp"

#include <any>
#include <cmath>
#include <cstdint>
#include <exception>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto pad = R"(<X3D profile="Interactive" version="4.0"><Scene>
    <KeySensor DEF="Pad"/>
    <IntegerTrigger DEF="Count" integerKey="1"/>
    <ROUTE fromNode="Pad" fromField="isActive" toNode="Count" toField="set_boolean"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(pad, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto sensor = session->scene().defs.at("Pad");
  const auto counter = session->scene().defs.at("Count");

  // Calibrate the input loop. Two downs on one tick share one keyPress.
  std::vector<std::string> probe;
  const auto test = ctx.observe(sensor.get(), "keyPress", [&](const auto &e) {
    probe.push_back(std::any_cast<std::string>(e.value));
  });
  for (bool down : {true, false}) {
    ctx.keys().pushCharacter("T", down);
    ctx.keys().pushCharacter("H", down);
    session->tick(down ? 0 : 0.01);
  }
  ctx.removeListener(test);
  if (probe != std::vector<std::string>{"H"})
    throw std::runtime_error("unexpected batched input");

  const std::map<std::string, std::string> briefs{{"TH", "the"},
                                                  {"TKOG", "dog"}};
  std::set<char> held, stroke;
  std::vector<std::string> transcript;
  std::vector<long> durations;
  int downs = 0, repeats = 0;
  double start = 0;
  const auto count =
      ctx.observe(counter.get(), "triggerValue", [&](const auto &e) {
        downs += std::any_cast<std::int32_t>(e.value);
      });
  const auto press = ctx.observe(sensor.get(), "keyPress", [&](const auto &e) {
    if (held.empty())
      start = e.time;
    const char key = std::any_cast<std::string>(e.value).at(0);
    if (!held.insert(key).second)
      ++repeats;
    stroke.insert(key);
  });
  const auto release =
      ctx.observe(sensor.get(), "keyRelease", [&](const auto &e) {
        if (!held.erase(std::any_cast<std::string>(e.value).at(0)) ||
            !held.empty())
          return;
        std::string chord;
        for (char key : std::string_view("STKHOG"))
          if (stroke.contains(key))
            chord += key;
        stroke.clear();
        transcript.push_back(briefs.at(chord));
        durations.push_back(std::lround((e.time - start) * 1000));
        std::cout << chord << " -> " << transcript.back() << ", "
                  << durations.back() << " ms\n";
      });

  // Give every transition a separate timestamp, including auto-repeat.
  const auto edge = [&](int ms, const char *key, bool down) {
    ctx.keys().pushCharacter(key, down);
    session->tick(ms / 1000.0);
  };
  edge(100, "H", true);
  edge(120, "T", true);
  edge(140, "T", true);
  edge(160, "H", false);
  edge(185, "T", false);
  edge(300, "O", true);
  edge(311, "K", true);
  edge(320, "T", true);
  edge(326, "G", true);
  edge(410, "G", false);
  edge(415, "T", false);
  edge(418, "O", false);
  edge(426, "K", false);
  for (auto id : {count, press, release})
    ctx.removeListener(id);
  std::cout << downs << " presses, " << repeats << " repeat, "
            << transcript.size() << " strokes\n";
  if (!held.empty() || downs != 7 || repeats != 1 ||
      transcript != std::vector<std::string>{"the", "dog"} ||
      durations != std::vector<long>{85, 126})
    throw std::runtime_error("incorrect transcript or timing");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Stenography: " << error.what() << '\n';
  return 1;
}
