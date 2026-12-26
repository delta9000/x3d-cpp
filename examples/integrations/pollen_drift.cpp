// Estimate how much pollen from a 1 m strip crosses its eastern edge.
// Compare a one-sided flower bed with the same mesh drawn on both sides.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
namespace {
constexpr auto meadow = R"(<X3D profile="Full" version="4.0"><Scene>
  <ParticleSystem geometryType="POINT" maxParticles="2048"
                  particleLifetime="1" lifetimeVariation="0">
    <SurfaceEmitter containerField="emitter" speed="0.4" variation="0"
                    mass="1e-10" surfaceArea="2e-10">
      <IndexedFaceSet containerField="surface" coordIndex="0 1 2 3 -1" solid="true">
        <Coordinate point="0 0 -5, 0 0 5, 1 0 5, 1 0 -5"/>
      </IndexedFaceSet>
    </SurfaceEmitter>
    <WindPhysicsModel containerField="physics" speed="2" direction="1 0 0"
                      gustiness="0" turbulence="0"/>
  </ParticleSystem>
</Scene></X3D>)";

void sample(bool twoSided) {
  std::string source = meadow;
  if (twoSided)
    source.replace(source.find("true"), 4, "false");
  // Start each trial with the standard runtime's fixed particle seed.
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(source, sdk::Encoding::XML));
  const auto items = session->fullSnapshot();
  if (items.truncated || items.added.size() != 1)
    throw std::runtime_error("expected one flowering strip");
  for (int i = 0; i <= 64; ++i)
    session->tick(i / 64.0);
  session->delta();
  const auto *pollen = session->extractor().particleFrame(items.added.front());
  if (!pollen || pollen->size() != 2048)
    throw std::runtime_error("incomplete pollen sample");

  // Pressure times cross-section divided by mass gives acceleration.
  constexpr double wind = 2;
  constexpr double acceleration = 0.64615 * wind * wind * 2e-10 / 1e-10;
  std::size_t underground = 0;
  std::size_t escaped = 0;
  double predicted = 0;
  for (std::size_t i = 0; i < pollen->size(); ++i) {
    const auto p = pollen->positions[i];
    const auto v = pollen->velocities.at(i);
    const double age = pollen->ages.at(i);
    const double risingTime = std::min(age, wind / acceleration);
    const double drift = 0.5 * acceleration * risingTime * risingTime +
                         wind * (age - risingTime);
    // A step at 64 Hz can advance the grain up to one step beyond the
    // continuous solution. Reconstruct its release point with that margin.
    if (!(p.x >= drift - 1e-5 && p.x <= drift + 1 + wind / 64 &&
          std::abs(p.z) <= 5 && std::abs(std::abs(v.y) - 0.4) < 1e-5 &&
          std::abs(p.y - age * v.y) < 2e-5 &&
          std::abs(v.x - std::min(wind, acceleration * age)) < 1e-5))
      throw std::runtime_error("wind speed or release position out of bounds");
    if (p.y < 0)
      ++underground;
    else if (p.x > 1)
      ++escaped;
    // For uniform release across a metre, drift in metres gives the
    // crossing probability up to saturation. Only airborne grains count.
    predicted += std::min(1.0, drift) * (twoSided ? 0.5 : 1.0);
  }
  std::cout << (twoSided ? "Two-sided" : "One-sided") << " bed, " << underground
            << " below ground, " << escaped << " of " << pollen->size()
            << " airborne past the east edge\n";
  if ((twoSided ? std::abs(double(underground) - 1024) > 100
                : underground != 0) ||
      std::abs(double(escaped) - predicted) > 120)
    throw std::runtime_error(
        "pollen counts inconsistent with strip area or sidedness");
}
} // namespace

int main() try {
  sample(false);
  sample(true);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Meadow check failed: " << error.what() << '\n';
  return 1;
}
