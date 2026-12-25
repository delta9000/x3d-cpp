// Monitor two signal heads through the same placement deltas a display uses.
// Each direction gets 26 seconds green and 4 amber, then both stop for 2.
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string_view>

namespace sdk = x3d::sdk;

namespace {
// At the exact end of each loop the clock emits 1. Both sequences explicitly
// map that key to the starting phase so the next green begins on time.
constexpr auto junction = R"(#X3D V4.0 utf8
PROFILE Immersive
Transform { translation -3 4 0 children [
  DEF NorthSouth Switch { whichChoice 0 children [
    DEF Red Shape {
      appearance Appearance { material Material { emissiveColor 1 0 0 } }
      geometry DEF Lens Sphere { radius 0.15 }
    }
    DEF Amber Shape {
      appearance Appearance { material Material { emissiveColor 1 0.5 0 } }
      geometry USE Lens
    }
    DEF Green Shape {
      appearance Appearance { material Material { emissiveColor 0 1 0 } }
      geometry USE Lens
    }
  ] }
] }
Transform { translation 3 4 0 children [
  DEF EastWest Switch { whichChoice 0 children [ USE Red USE Amber USE Green ] }
] }
DEF Clock TimeSensor { cycleInterval 64 loop TRUE }
DEF NS IntegerSequencer { key [0 0.40625 0.46875 1] keyValue [2 1 0 2] }
DEF EW IntegerSequencer { key [0 0.5 0.90625 0.96875 1] keyValue [0 2 1 0 0] }
ROUTE Clock.fraction_changed TO NS.set_fraction
ROUTE Clock.fraction_changed TO EW.set_fraction
ROUTE NS.value_changed TO NorthSouth.set_whichChoice
ROUTE EW.value_changed TO EastWest.set_whichChoice
)";

std::string_view signal(const sdk::RenderItem &item) {
  using x3d::core::SFColor;
  const auto color = item.material.emissive;
  if (color == SFColor{1, 0, 0})
    return "red";
  if (color == SFColor{1, 0.5f, 0})
    return "amber";
  if (color == SFColor{0, 1, 0})
    return "green";
  throw std::runtime_error("unrecognised signal colour");
}

std::string_view expected(int seconds) {
  return seconds < 26 ? "green" : seconds < 30 ? "amber" : "red";
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(junction, sdk::Encoding::ClassicVRML));
  std::set<sdk::RenderItemId> live;
  std::string_view previousNS, previousEW;
  std::cout << "seconds,north_south,east_west\n";
  // Sample just before, on and after each transition over two full cycles.
  for (int step = 0; step <= 2 * 64 * 4; ++step) {
    const double now = step * 0.25;
    session->tick(now);
    const auto changes = step == 0 ? session->fullSnapshot() : session->delta();
    for (auto id : changes.removed)
      if (!live.erase(id))
        throw std::runtime_error("unknown signal removed");
    for (auto id : changes.added)
      if (!live.insert(id).second)
        throw std::runtime_error("duplicate signal added");
    if (changes.truncated || live.size() != 2)
      throw std::runtime_error("expected exactly two signal heads");

    std::string_view ns, ew;
    for (auto id : live) {
      const auto &item = session->extractor().item(id);
      const auto position = item.worldTransform.transformPoint({});
      (position.x < 0 ? ns : ew) = signal(item);
    }
    if (ns != previousNS || ew != previousEW)
      std::cout << now << ',' << ns << ',' << ew << '\n';
    const int seconds = (step / 4) % 64;
    if (ns != expected(seconds) || ew != expected((seconds + 32) % 64)) {
      std::cerr << "Unexpected phase at " << now << " s: " << ns << ", " << ew
                << '\n';
      return 1;
    }
    previousNS = ns;
    previousEW = ew;
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Junction simulation failed: " << error.what() << '\n';
  return 1;
}
