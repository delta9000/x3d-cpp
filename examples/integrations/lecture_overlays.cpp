// Budget decoder modules for a fleet of lecture caption displays.
// Each display already supports Core. Install shared prerequisites once.
#include "x3d/sdk.hpp"
#include <exception>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  const auto feed = sdk::parseDocument(R"(<X3D profile="Core" version="4.0">
    <head><component name="Layout" level="2"/></head>
    <Scene><ScreenGroup DEF="CaptionSlot"/></Scene></X3D>)",
                                       sdk::Encoding::XML);
  const auto edition = sdk::parseX3DVersion(feed.version).value();
  if (!sdk::profileShortfalls(feed.scene, feed.profile, feed.head.components,
                              edition)
           .empty())
    throw std::runtime_error("incomplete display declaration");
  sdk::HostCapabilities display{feed.head.components, {feed.profile}};
  // Vendor module sizes in KiB. A missing table is an unpriced edition.
  const std::map<std::string, int> cost{
      {"Layout", 64}, {"Layering", 32},  {"Grouping", 16}, {"Text", 192},
      {"Shape", 24},  {"Rendering", 48}, {"Texturing", 72}};
  int waves = 0;
  for (;;) {
    auto missing = sdk::hostPrerequisiteShortfalls(display, edition).value();
    if (missing.empty())
      break;
    std::map<std::string, int> order;
    for (const auto &gap : missing) {
      if (!gap.prerequisiteDefined)
        throw std::runtime_error("undefined prerequisite");
      const auto &item = gap.prerequisite;
      if (item.level != 1)
        throw std::runtime_error("no price for requested module level");
      order[item.name] = item.level;
    }
    for (const auto &[name, level] : order)
      display.components.push_back({name, level});
    if (++waves > static_cast<int>(cost.size()))
      throw std::runtime_error("prerequisites did not converge");
  }
  int kib = 0;
  for (const auto &c : display.components)
    kib += cost.at(c.name);
  const auto later = sdk::hostPrerequisiteShortfalls(display, {4, 1});
  const int perLink = 4096 / kib;
  std::cout << waves << " dependency rounds, " << kib << " KiB per display, "
            << perLink << " updates per 4 MiB transfer allowance, 4.1 table "
            << (later ? "available" : "unavailable") << '\n';
  if (waves != 3 || display.components.size() != 7 || kib != 448 ||
      perLink != 9 || later)
    throw std::runtime_error("incorrect rollout plan");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
