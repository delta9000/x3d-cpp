// Level a synthetic crater rim enclosing the lunar north pole. Use GC
// as a Cartesian metre grid with its origin at the centre of the Moon.
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/GeoOrigin.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto scene = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><PointSet>
      <GeoCoordinate DEF="Rim" containerField="coord" geoSystem='"GC"'>
        <GeoOrigin DEF="Centre" containerField="geoOrigin" geoSystem='"GC"'/>
      </GeoCoordinate>
    </PointSet></Shape>
  </Scene></X3D>)";

  // Rotate a small circle centred on the pole 0.005 rad towards longitude
  // zero. The rim is 0.01 rad from its centre and crosses the far meridian.
  constexpr double radius = 1737400, tilt = 0.005, angle = 0.01;
  const double s = std::sin(tilt), c = std::cos(tilt);
  const x3d::core::SFVec3d centre{radius * s, 0, radius * c};
  x3d::core::MFVec3d samples;
  constexpr int count = 32;
  for (int i = 0; i < count; ++i) {
    const double azimuth = i * 2 * std::numbers::pi / count;
    const double x = radius * std::sin(angle) * std::cos(azimuth);
    const double y = radius * std::sin(angle) * std::sin(azimuth);
    const double z = radius * std::cos(angle);
    samples.push_back({c * x + s * z, y, c * z - s * x});
  }
  if (!(samples.front().x > 0 && samples.at(count / 2).x < 0))
    throw std::runtime_error("rim did not reach beyond the pole");

  std::cout << std::fixed << std::setprecision(4);
  for (bool earthUp : {true, false}) {
    auto doc = sdk::parseDocument(scene, sdk::Encoding::XML);
    auto &origin =
        dynamic_cast<x3d::nodes::GeoOrigin &>(*doc.scene.defs.at("Centre"));
    origin.setGeoCoords(centre);
    origin.setRotateYUpUnchecked(earthUp);
    dynamic_cast<x3d::nodes::GeoCoordinate &>(*doc.scene.defs.at("Rim"))
        .setPoint(samples);
    auto session = sdk::RuntimeSession::create(std::move(doc));
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 1)
      throw std::runtime_error("missing crater");
    const auto &mesh = session->extractor().item(frame.added.front()).mesh;
    if (!mesh || mesh->topology != sdk::Topology::Points ||
        mesh->indices.size() != count)
      throw std::runtime_error("incomplete rim survey");

    // GeoOrigin rebases in double precision. Its automatic Y rotation
    // uses an Earth normal, so project the unrotated offsets onto the
    // lunar radius for the second pass. Sag follows from half the angle.
    const double sag = 2 * radius * std::pow(std::sin(angle / 2), 2);
    const double rimRadius = std::sqrt(sag * (2 * radius - sag));
    double low = radius, high = -radius;
    for (auto index : mesh->indices) {
      const auto p = mesh->positions.at(index);
      const double up = earthUp ? p.y : s * p.x + c * p.z;
      low = std::min(low, up);
      high = std::max(high, up);
      if (!earthUp &&
          !(std::abs(up + sag) < 0.001 &&
            std::abs(std::hypot(p.y, c * p.x - s * p.z) - rimRadius) < 0.002))
        throw std::runtime_error("rim deviates from the spherical section");
    }
    std::cout << (earthUp ? "Earth" : "Lunar") << " vertical, rim heights "
              << low << " to " << high << " m, relief " << high - low << " m\n";
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Lunar crater failed: " << error.what() << '\n';
  return 1;
}
