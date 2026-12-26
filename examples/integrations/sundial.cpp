// Reconstruct a missing line on a horizontal dial with equal solar hours.
// The synthetic stone is at 30 degrees north. X points east and -Z north.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  // Look down the polar gnomon toward its foot. In the plane
  // perpendicular to it, solar hour lines are spaced 15 degrees apart.
  constexpr auto slab = R"(<X3D profile="Full" version="4.1"><Scene>
    <TextureProjectorParallel location="0 1 -1.7320508"
        direction="0 -0.5 0.8660254" upVector="0 0 -1"
        fieldOfView="-0.4 -0.2 0.4 0.2" nearDistance="1" farDistance="3">
      <PixelTexture containerField="texture" image="1 1 1 255"/>
    </TextureProjectorParallel>
    <Shape>
      <IndexedLineSet coordIndex="0 1 -1  0 2 -1  0 3 -1  0 4 -1  0 5 -1">
        <Coordinate point="0 0 0   -0.25 0 0   -0.1 0 -0.2
                           0 0 -0.2   0.1 0 -0.2   0.25 0 0"/>
      </IndexedLineSet>
    </Shape>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(slab, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  auto &feed = session->extractor();
  const auto projectors = feed.projectors();
  if (snapshot.truncated || snapshot.added.size() != 1 ||
      projectors.size() != 1)
    throw std::runtime_error("missing dial or polar projection");
  const auto &dial = feed.item(snapshot.added.front());
  const auto &projector = projectors.front();
  constexpr std::array hours{6, 9, 12, 15, 18};
  if (!dial.mesh || dial.mesh->topology != sdk::Topology::Lines ||
      dial.mesh->indices.size() != 2 * hours.size() ||
      projector.type != sdk::ProjectorDesc::Type::Parallel)
    throw std::runtime_error(
        "expected five hour lines and a parallel projection");

  const auto project = [&](std::size_t i) {
    const auto p = dial.mesh->positions.at(dial.mesh->indices.at(i));
    float s = 0, t = 0;
    if (!projector.project(dial.worldTransform.transformPoint(p), s, t))
      throw std::runtime_error("mark outside the projection");
    return x3d::core::SFVec2f{s, t};
  };
  const auto f = projector.parallelFieldOfView;
  constexpr double hourAngle = std::numbers::pi / 12;
  std::cout << std::fixed << std::setprecision(3);
  double noon = 0;
  for (std::size_t i = 0; i < hours.size(); ++i) {
    const auto a = project(2 * i), b = project(2 * i + 1);
    // Restore metres on both axes before measuring an angle. atan2
    // also handles the east-west lines where the north component is zero.
    const double east = (b.x - a.x) * (f.z - f.x);
    const double north = (b.y - a.y) * (f.w - f.y);
    const double hour = 12 + std::atan2(east, north) / hourAngle;
    std::cout << "Line " << i + 1 << " reads " << hour << " solar hours\n";
    if (!(std::hypot(east, north) > 0 && std::abs(hour - hours[i]) < 1e-4))
      throw std::runtime_error("hour line disagrees with calibration");
    if (hours[i] == 15)
      std::cout << "Uncorrected texture coordinates would give "
                << 12 + std::atan2(b.x - a.x, b.y - a.y) / hourAngle
                << " hours\n";
    if (hours[i] == 12)
      noon = north;
  }
  // The missing line reaches the same north edge as noon. Projection
  // leaves east offsets unchanged. On the stone, tan(theta) = sin(30) tan(H).
  const double offset = 1000 * noon * std::tan(2 * hourAngle);
  std::cout << "14 h mark " << offset << " mm east of noon on the north edge\n";
  if (!(std::abs(offset - 200 * 0.5 / std::sqrt(3.)) < 0.001))
    throw std::runtime_error("reconstructed mark misses the control");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Dial calibration failed: " << e.what() << '\n';
  return 1;
}
