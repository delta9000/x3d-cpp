// Keep the 2 m walkway between two waterfall curtains dry. Treat each
// line streak as one equal-volume sample from a constant-speed spillway.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
namespace {
constexpr auto spillway = R"(<X3D profile="Full" version="4.0"><Scene>
  <ParticleSystem geometryType="LINE" particleSize="0.01 0.12"
                  maxParticles="2048" particleLifetime="1" lifetimeVariation="0">
    <PolylineEmitter DEF="Lip" containerField="emitter" speed="4"
                     direction="0 -1 0" variation="0">
      <Coordinate point="-2 4 0, -1 4 0, 1 4 0, 4 4 0"/>
    </PolylineEmitter>
  </ParticleSystem>
</Scene></X3D>)";

void inspect(bool split) {
  // Fresh sessions give both arrangements the same seed and sample times.
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(spillway, sdk::Encoding::XML));
  const auto initial = session->fullSnapshot();
  if (initial.truncated || initial.added.size() != 1)
    throw std::runtime_error("missing waterfall");
  const auto id = initial.added.front();
  session->tick(0);
  if (split) {
    auto *lip = session->scene().defs.at("Lip").get();
    const std::vector<int> openings{0, 1, -1, 2, 3, -1};
    if (session->context().postEvent(lip, "set_coordIndex", openings) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not divide spillway");
  }
  session->tick(1);
  session->delta();
  const auto &feed = session->extractor();
  const auto *drops = feed.particleFrame(id);
  const auto mesh = feed.particleMesh(id);
  if (!drops || drops->size() != 2048 ||
      mesh.topology != sdk::Topology::Lines ||
      mesh.positions.size() != 2 * drops->size())
    throw std::runtime_error("expected two line ends per water sample");

  std::size_t left = 0;
  std::size_t path = 0;
  for (std::size_t i = 0; i < drops->size(); ++i) {
    const auto centre = drops->positions[i];
    const auto tail = mesh.positions[2 * i];
    const auto head = mesh.positions[2 * i + 1];
    const double height = 4 - 4 * drops->ages.at(i);
    if (!(centre.x >= -2 && centre.x <= 4 && centre.z == 0 &&
          tail.x == centre.x && head.x == centre.x &&
          std::abs(tail.y - height - 0.06) < 1e-5 &&
          std::abs(head.y - height + 0.06) < 1e-5))
      throw std::runtime_error("streak left its vertical drop line");
    if (centre.x <= -1)
      ++left;
    else if (centre.x < 1)
      ++path;
  }

  // The 1 m left opening gets a quarter of the flow when split.
  // A continuous 6 m lip wets the walkway with a third of the flow.
  const double total = double(drops->size());
  std::cout << (split ? "Split" : "Continuous") << " lip, " << left << " left, "
            << path << " above walkway, " << drops->size() - left - path
            << " right, " << 100 * path / total << "% of flow over path\n";
  if (std::abs(left / total - (split ? 0.25 : 1.0 / 6)) > 0.04 ||
      (split ? path != 0 : std::abs(path / total - 1.0 / 3) > 0.04))
    throw std::runtime_error("flow inconsistent with open lengths");
}
} // namespace

int main() try {
  inspect(false);
  inspect(true);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Waterfall check failed: " << error.what() << '\n';
  return 1;
}
