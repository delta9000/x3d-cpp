// Check a winding guide as the carriage reverses along the spool's Z axis.
// Its feed bore points along local +Z. The rail dimensions are in metres.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto rail = R"(<X3D profile="Full" version="4.0"><Scene>
    <NurbsPositionInterpolator DEF="Track" order="4" knot="2 2 2 2 6 6 6 6">
      <Coordinate DEF="Bend" containerField="controlPoint"
          point="0 0 0  0 0 .04  .04 0 .04  .04 0 0"/>
    </NurbsPositionInterpolator>
    <NurbsOrientationInterpolator DEF="Aim" order="4" knot="2 2 2 2 6 6 6 6">
      <Coordinate USE="Bend" containerField="controlPoint"/>
    </NurbsOrientationInterpolator>
    <Transform DEF="Guide" translation=".04 0 0" rotation="0 1 0 3.14159265">
      <Shape><Box size=".003 .003 .008"/></Shape>
    </Transform>
    <ROUTE fromNode="Track" fromField="value_changed" toNode="Guide" toField="set_translation"/>
    <ROUTE fromNode="Aim" fromField="value_changed" toNode="Guide" toField="set_rotation"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(rail, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  int tick = 0;
  const auto move = [&](float knot) {
    for (auto name : {"Track", "Aim"})
      if (ctx.postEvent(defs.at(name).get(), "set_fraction", knot) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("guide command rejected");
    session->tick(++tick * .01);
    return ctx.worldOf(defs.at("Guide").get());
  };

  // A unit-interval controller sends 0.5 at the halfway mark. Both
  // interpolators clamp this to the beginning of the [2,6] knot span.
  const auto clamped = move(.5f);
  const auto start = clamped.transformPoint({});
  if (!(std::hypot(start.x, start.y, start.z) < 1e-7 &&
        clamped.transformDirection({0, 0, 1}).z > .99999))
    throw std::runtime_error("unexpected clamped guide pose");

  double travel = 0, peak = 0;
  auto previous = start;
  constexpr int steps = 64;
  for (int i = 0; i <= steps; ++i) {
    const float t = i / float(steps);
    const auto pose = move(2 + 4 * t);
    const auto p = pose.transformPoint({});
    const auto axis = pose.transformDirection({0, 0, 1});

    // The cubic Bezier bend has tangent proportional to (2t(1-t),0,1-2t).
    // Checking the axis also covers the exact half-turn at the exit.
    const double dx = 2 * t * (1 - t), dz = 1 - 2 * t;
    const double speed = std::hypot(dx, dz);
    if (!(std::hypot(p.x - .04 * t * t * (3 - 2 * t), p.y,
                     p.z - .12 * t * (1 - t)) < 1e-7 &&
          std::hypot(axis.x - dx / speed, axis.y, axis.z - dz / speed) < 1e-5))
      throw std::runtime_error("guide departed the bend or lost tangency");
    travel += 1000. *
              std::hypot(p.x - previous.x, p.y - previous.y, p.z - previous.z);
    peak = std::max(peak, 1000. * p.z);
    previous = p;
  }

  // Integrating the speed 120(t² + (1-t)²) gives 80 mm of travel.
  std::cout << "Unscaled midpoint " << 1000 * start.z << " mm, peak advance "
            << peak << " mm, guide travel " << travel << " mm\n";
  if (!(std::abs(peak - 30) < .001 && travel < 80 && travel > 79.99))
    throw std::runtime_error("unexpected reversal envelope");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Guide check failed: " << e.what() << '\n';
  return 1;
}
