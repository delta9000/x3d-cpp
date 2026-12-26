// Check whether a skater can loop a 16 second figure without changing
// direction at the splice. Four 3-4-5 chords join the marks on the rink.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <stdexcept>
namespace sdk = x3d::sdk;

int main() {
  auto rink = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <SplinePositionInterpolator DEF="Glide" closed="true" key="0 .25 .5 .75 1"
        keyValue="3 0 0  0 0 4  -3 0 0  0 0 -4  3 0 0"/>
      <SplinePositionInterpolator DEF="Directed" closed="true" normalizeVelocity="true"
        key="0 .25 .5 .75 1" keyValue="3 0 0  0 0 4  -3 0 0  0 0 -4  3 0 0"
        keyVelocity="0 0 1  0 0 -1"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  using Point = x3d::core::SFVec3f;
  int frame = 0;
  auto join = [&](const char *name, double incoming, double outgoing) {
    const auto path = rink->scene().defs.at(name);
    auto sample = [&](float fraction) {
      if (rink->context().postEvent(path.get(), "set_fraction", fraction) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("skating cue rejected");
      rink->tick(++frame);
      return sdk::readField<Point>(*path, "value_changed").value();
    };
    // Measure velocity along Z over one short step on each side of the splice.
    constexpr float step = 1.f / 16384;
    const auto before = sample(1 - step), end = sample(1);
    const auto start = sample(0), after = sample(step);
    const double in = (end.z - before.z) / (16 * step);
    const double out = (after.z - start.z) / (16 * step);
    std::cout << name << " arrives at " << in << " m/s and departs at " << out
              << " m/s, change " << out - in << " m/s\n";
    return start.x == 3 && end.x == 3 && start.z == 0 && end.z == 0 &&
           std::abs(in - incoming) < .005 && std::abs(out - outgoing) < .005;
  };
  // The automatic tangent spans 4 m per quarter. Normalizing a supplied
  // direction uses the whole 20 m chord sum over the same four seconds.
  return !(join("Glide", 1, 1) && join("Directed", -5, 5));
}
