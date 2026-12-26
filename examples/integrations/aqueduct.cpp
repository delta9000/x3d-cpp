// Check a synthetic covered aqueduct for backfall between survey stations.
// The watercourse runs along +Z. A local rise matters even with a net fall.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // The two middle columns form the channel floor. The reconstructed
  // stone cover remains visible, but is excluded from the bed survey.
  constexpr auto channel = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Shape DEF="Channel">
      <ElevationGrid xDimension="4" xSpacing="1" zDimension="5" zSpacing="10"
          height="1 0.050 0.050 1
                  1 0.030 0.030 1
                  1 0.030 0.030 1
                  1 0.036 0.036 1
                  1 0.010 0.010 1"/>
    </Shape>
    <Collision enabled="false">
      <Transform translation="1.5 1.1 20">
        <Shape DEF="Cover"><Box size="3 0.2 40"/></Shape>
      </Transform>
    </Collision>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(channel, sdk::Encoding::XML));
  const auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  const auto ray = [](float z) { return sdk::Ray{{1.5f, 2, z}, {0, -1, 0}}; };
  const auto bed = [&](float z) {
    const auto hit = ctx.collide(ray(z), 3);
    if (hit.budgetExceeded || !hit.hit || hit.node != defs.at("Channel").get())
      throw std::runtime_error("missing channel floor");
    return hit;
  };
  // Pointer picking still sees the roof even with collision disabled.
  const auto cover = ctx.pick(ray(25));
  if (!cover.hit || cover.budgetExceeded ||
      cover.node != defs.at("Cover").get() ||
      !(std::abs(cover.point.y - 1.2) < 1e-5 &&
        std::abs(bed(25).point.y - 0.033) < 1e-5))
    throw std::runtime_error("wrong surface above the rising reach");

  std::cout << std::fixed << std::setprecision(3) << "At 25 m, cover "
            << cover.point.y << " m, bed " << bed(25).point.y << " m\n";
  constexpr std::array falls{20, 0, -6, 26}; // millimetres per ten-metre reach
  constexpr double tolerance = 0.01;         // mm
  double total = 0;
  unsigned rises = 0, flats = 0;
  auto upstream = bed(0);
  for (std::size_t i = 0; i < falls.size(); ++i) {
    const float end = 10 * (i + 1);
    const auto downstream = bed(end);
    const double fall = 1000 * (upstream.point.y - downstream.point.y);
    // At a joint either adjacent triangle could supply the normal. Check
    // the slope inside the reach against the difference in station heights.
    const auto n = bed(end - 5).normal;
    const double grade = 1000 * n.z / n.y;
    if (!(std::abs(fall - falls[i]) < tolerance &&
          std::abs(10 * grade - fall) < tolerance))
      throw std::runtime_error("channel grade disagrees with survey");
    const bool level = std::abs(fall) < tolerance;
    const bool rise = fall < -tolerance;
    rises += rise;
    flats += level;
    total += fall;
    std::cout << end - 10 << " to " << end << " m, " << grade << " mm/m, "
              << (rise    ? "backfall"
                  : level ? "level"
                          : "downhill")
              << '\n';
    upstream = downstream;
  }
  std::cout << "Net fall " << total << " mm\n";
  if (rises != 1 || flats != 1 || !(std::abs(total - 40) < tolerance))
    throw std::runtime_error("unexpected gradient breaks");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Aqueduct survey failed: " << e.what() << '\n';
  return 1;
}
