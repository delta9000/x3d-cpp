// Recalibrate a submarine cable survey around a fixed seabed splice.
// The sounder recorded half the relief and the heading is 90 degrees out.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// At latitude and longitude zero, geocentric X is up and Y is east.
// The survey datum lies on the equator at geocentric X = 6378137 m.
// Share its tangent frame so the splice retains the last 125 mm of depth.
constexpr auto seabed = R"(<X3D profile="Full" version="4.0"><Scene>
  <GeoTransform DEF="Correction" geoCenter="0 0 -1000.125">
    <GeoOrigin DEF="Datum" containerField="geoOrigin" geoCoords="0 0 0" rotateYUp="true"/>
    <Shape><IndexedLineSet coordIndex="0 1 2 -1">
      <GeoCoordinate containerField="coord" geoSystem='"GC"'
        point="6377136.875 0 0   6377134.875 3 0   6377137.375 15 0">
        <GeoOrigin USE="Datum" containerField="geoOrigin"/>
      </GeoCoordinate>
    </IndexedLineSet></Shape>
  </GeoTransform>
</Scene></X3D>)";

void measure(const sdk::RenderItem &line, bool corrected) {
  if (!line.mesh || line.mesh->topology != sdk::Topology::Lines ||
      line.mesh->indices.size() != 4)
    throw std::runtime_error("expected two cable spans");
  const auto station = [&](std::size_t i) {
    const auto index = line.mesh->indices.at(i);
    return line.worldTransform.transformPoint(line.mesh->positions.at(index));
  };
  const auto splice = station(0), trench = station(1), end = station(3);
  const auto span = [](auto a, auto b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
  };
  const double cable = span(splice, trench) + span(trench, end);
  std::cout << (corrected ? "Corrected" : "Recorded") << "  splice depth "
            << -splice.y << " m  trench depth " << -trench.y
            << " m  end (east, north) " << end.x << ", " << -end.z
            << " m  cable " << cable << " m\n";

  // Corrected spans form 3-4-5 and 12-5-13 right triangles.
  const double expected = corrected ? 18.0 : std::sqrt(13.) + std::sqrt(150.25);
  if (!(std::hypot(splice.x, splice.y + 1000.125, splice.z) < 0.001 &&
        std::abs(trench.y + (corrected ? 1004.125 : 1002.125)) < 0.001 &&
        std::abs(end.x - (corrected ? 0 : 15)) < 0.001 &&
        std::abs(end.z + (corrected ? 15 : 0)) < 0.001 &&
        std::abs(cable - expected) < 0.001))
    throw std::runtime_error("seabed control check failed");
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(seabed, sdk::Encoding::XML));
  session->tick(0);
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 1)
    throw std::runtime_error("expected one cable");
  const auto id = frame.added.front();
  std::cout << std::fixed << std::setprecision(3);
  measure(session->extractor().item(id), false);

  auto *node = session->scene().defs.at("Correction").get();
  auto &ctx = session->context();
  const x3d::core::SFRotation turn{0, 1, 0, std::numbers::pi_v<float> / 2};
  if (ctx.postEvent(node, "set_rotation", turn) != sdk::FieldWriteResult::Ok ||
      ctx.postEvent(node, "set_scale", x3d::core::SFVec3f{1, 2, 1}) !=
          sdk::FieldWriteResult::Ok)
    throw std::runtime_error("calibration rejected");
  session->tick(1);
  const auto delta = session->delta();
  if (delta.updatedTransform.size() != 1 ||
      delta.updatedTransform.front() != id || !delta.updatedGeometry.empty())
    throw std::runtime_error("expected only a new cable placement");
  measure(session->extractor().item(id), true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Cable survey failed: " << e.what() << '\n';
  return 1;
}
