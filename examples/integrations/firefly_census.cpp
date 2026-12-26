// Count synthetic fireflies through a centred 1 m square window on a
// 2 m cube. A camera looking along -Z resolves points in the middle
// metre of depth. Assume all lights are on, with no mutual occlusion.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace {
constexpr auto enclosure = R"(<X3D profile="Full" version="4.0"><Scene>
  <ParticleSystem geometryType="POINT" maxParticles="4096"
                  particleLifetime="2" lifetimeVariation="0">
    <VolumeEmitter DEF="Flight" containerField="emitter" internal="true"
                   direction="1 1 1" speed="0" variation="0"
                   coordIndex="4 5 6 7 -1  3 2 1 0 -1  0 1 5 4 -1
                               7 6 2 3 -1  0 4 7 3 -1  1 2 6 5 -1">
      <Coordinate point="-1 -1 -1, 1 -1 -1, 1 1 -1, -1 1 -1,
                         -1 -1  1, 1 -1  1, 1 1  1, -1 1  1"/>
    </VolumeEmitter>
  </ParticleSystem>
</Scene></X3D>)";

void census(bool flying) {
  // Each fresh session repeats the same sequence of starting points.
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(enclosure, sdk::Encoding::XML));
  const auto initial = session->fullSnapshot();
  if (initial.truncated || initial.added.size() != 1)
    throw std::runtime_error("missing enclosure");
  if (flying) {
    auto *flight = session->scene().defs.at("Flight").get();
    if (session->context().postEvent(flight, "set_speed", std::sqrt(3.0f)) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not start flight");
  }
  session->tick(0);
  session->tick(2);
  session->delta();
  const auto *lights =
      session->extractor().particleFrame(initial.added.front());
  if (!lights || lights->size() != 4096)
    throw std::runtime_error("incomplete census");

  std::size_t visible = 0;
  std::size_t sharp = 0;
  for (const auto &p : lights->positions) {
    const float edge = std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)});
    if (!(edge <= 1.0001f && (flying || edge >= 0.9999f)))
      throw std::runtime_error("light outside expected habitat");
    if (std::abs(p.x) <= 0.5 && std::abs(p.y) <= 0.5) {
      ++visible;
      if (std::abs(p.z) <= 0.5)
        ++sharp;
    }
  }
  std::cout << (flying ? "Flying" : "Stationary") << ", " << visible << " of "
            << lights->size() << " visible, " << sharp << " in focus\n";
  // At rest only two of six faces contribute, each through a quarter
  // of its area. In flight each axis covers 2 m per lifetime. Reflection
  // preserves the half-width share of the centred band on each free axis,
  // and the birth face's normal coordinate crosses its band in half the time.
  const double total = double(lights->size());
  if (std::abs(visible / total - (flying ? 0.25 : 1.0 / 12)) > 0.03 ||
      (flying ? std::abs(sharp / total - 0.125) > 0.025 : sharp != 0))
    throw std::runtime_error("counts inconsistent with aperture or depth");
}
} // namespace

int main() try {
  census(false);
  census(true);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Firefly census failed: " << error.what() << '\n';
  return 1;
}
