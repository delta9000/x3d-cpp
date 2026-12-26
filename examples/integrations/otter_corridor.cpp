// Reconstruct an otter's transit between two survey lines from a 35 s
// weighted tracking fit. Find crossing times without assuming uniform speed.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <NurbsPositionInterpolator DEF="Track" order="3" knot="0 0 0 1 1 1" weight="1 2 4">
      <Coordinate DEF="Net" containerField="controlPoint" point="0 0 0 12 12 0 48 0 0"/>
    </NurbsPositionInterpolator>
    <NurbsOrientationInterpolator DEF="Heading" order="3" knot="0 0 0 1 1 1" weight="1 2 4">
      <Coordinate USE="Net" containerField="controlPoint"/>
    </NurbsOrientationInterpolator>
    <Transform DEF="Tag"/>
    <ROUTE fromNode="Track" fromField="value_changed" toNode="Tag" toField="set_translation"/>
    <ROUTE fromNode="Heading" fromField="value_changed" toNode="Tag" toField="set_rotation"/>
    </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  int tick = 0;
  const auto pose = [&](float t) {
    for (auto name : {"Track", "Heading"})
      if (session->context().postEvent(defs.at(name).get(), "set_fraction",
                                       t) != sdk::FieldWriteResult::Ok)
        throw std::runtime_error("lost tracking update");
    session->tick(++tick);
    return session->context().worldOf(defs.at("Tag").get());
  };
  const auto crossing = [&](float x) -> std::optional<double> {
    float lo = 0, hi = 1;
    if (x < pose(lo).transformPoint({}).x || x > pose(hi).transformPoint({}).x)
      return std::nullopt;
    for (int i = 0; i < 22; ++i) {
      float mid = .5f * (lo + hi);
      if (pose(mid).transformPoint({}).x < x)
        lo = mid;
      else
        hi = mid;
    }
    const auto gate = pose(hi);
    const auto p = gate.transformPoint({}),
               v = gate.transformDirection({0, 0, 1});
    // The path is the parabola y=x-x²/12, traversed with x=24t/(1+t).
    if (!(std::abs(p.y - 2.25) < 1e-5 && v.x > 0 &&
          std::abs(v.y / v.x - (1 - x / 6)) < 1e-5))
      throw std::runtime_error("incorrect bank offset or heading");
    std::cout << "Survey line " << x << " m at " << 35 * hi
              << " s, bearing from east " << std::atan2(v.y, v.x) << " rad\n";
    return 35. * hi;
  };
  const double entry = crossing(3).value(), exit = crossing(9).value();
  std::cout << "Corridor occupancy " << exit - entry << " s\n";
  return std::abs(entry - 5) < .0001 && std::abs(exit - 21) < .0001 &&
                 !crossing(13)
             ? 0
             : 1;
}
