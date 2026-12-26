// A coastal atlas shows the name and sheet number of a reef only when its
// survey marker falls inside the map. Check two zoom levels from above.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto atlas = R"(<X3D profile="Full" version="4.0"><Scene>
    <GeoViewpoint DEF="Map" position="0 -80 250" fieldOfView="1.570796327"
                  orientation="1 0 0 -1.570796327">
      <GeoOrigin DEF="Coast" containerField="geoOrigin" rotateYUp="true"
                 geoCoords="0 -80 0"/>
    </GeoViewpoint>
    <GeoLocation geoCoords="0 -79.997 0">
      <GeoOrigin USE="Coast" containerField="geoOrigin"/>
      <Shape DEF="Reef"><Sphere radius="3"/></Shape>
    </GeoLocation>
    <GeoMetadata DEF="Chart" summary='"title" "Sable Reef" "sheetCode" "C17"'>
      <Shape USE="Reef" containerField="data"/>
    </GeoMetadata>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(atlas, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  ctx.setSurface({1000, 1000});
  session->tick(0);
  const auto &feed = session->extractor();

  // The public metadata summary lists standard keys. Look up our private
  // sheet code in the authored keyword/value pairs.
  const auto records = feed.geoMetadata();
  if (records.size() != 1 || records.front().appliesToScene())
    throw std::runtime_error("expected a marker-specific record");
  const auto &chart = records.front();
  if (chart.summary.size() != 1 || chart.summary.front().first != "title" ||
      chart.summary.front().second != "Sable Reef" || chart.data.size() != 1)
    throw std::runtime_error("unexpected atlas metadata");
  const auto fields =
      sdk::readField<x3d::core::MFString>(*defs.at("Chart"), "summary").value();
  std::string sheet;
  for (std::size_t i = 0; i + 1 < fields.size(); i += 2)
    if (fields[i] == "sheetCode")
      sheet = fields[i + 1];
  if (sheet != "C17")
    throw std::runtime_error("lost the local sheet number");

  std::cout << std::fixed << std::setprecision(2);
  const auto draw = [&](double height, double expectedX, bool show) {
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 1)
      throw std::runtime_error("expected exactly one marker placement");
    const auto &item = feed.item(frame.added.front());
    if (item.path.empty() || item.path.back() != chart.data.front())
      throw std::runtime_error("record points to another shape");
    const auto marker = item.worldTransform.transformPoint({});
    const auto camera = feed.camera();
    const auto p = camera.viewMatrix.transformPoint(marker);
    if (camera.ortho || !(-p.z > camera.nearPlane && -p.z < camera.farPlane))
      throw std::runtime_error("marker outside camera depth range");
    const double metresPerPixel = -p.z * std::tan(camera.fieldOfView / 2) / 500;
    const double x = 500 + p.x / metresPerPixel;
    const double y = 500 - p.y / metresPerPixel;
    const bool visible = x >= 0 && x < 1000 && y >= 0 && y < 1000;
    std::cout << height << " m, " << metresPerPixel << " m/px, x=" << x
              << " px, y=" << y << " px, "
              << (visible ? sheet + " " + chart.summary.front().second
                          : "off map")
              << '\n';
    if (!(std::abs(x - expectedX) < .02 && std::abs(y - 500) < .02 &&
          visible == show))
      throw std::runtime_error("reef registration error");
  };

  // At the equator, 0.003 degrees of longitude yields 333.958 m east
  // and 0.00874 m below the tangent plane on the WGS84 ellipsoid.
  draw(250, 1167.89, false);
  if (ctx.writeField(defs.at("Map").get(), "position",
                     x3d::core::SFVec3d{0, -80, 500}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("zoom rejected");
  session->tick(1);
  draw(500, 833.95, true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Coastal atlas failed: " << e.what() << '\n';
  return 1;
}
