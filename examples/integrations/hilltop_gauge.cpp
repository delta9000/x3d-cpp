// Reconcile a rain gauge rim levelled above a local geoid with its GNSS mark.
#include "GeoBuiltinProjection.hpp"
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <utility>

namespace sdk = x3d::sdk;
namespace geo = x3d::runtime::geo;

int main() {
  // The benchmark uses ellipsoid height. Only the gauge uses geoid height.
  constexpr auto summit = R"(<X3D profile="Full" version="4.0"><Scene>
    <GeoLocation geoCoords="45 -90 805.25" geoSystem='"GD" "WE" "WGS84"'>
      <GeoOrigin containerField="geoOrigin" geoCoords="45 -90 772.50" rotateYUp="true"/>
      <Shape><Cylinder radius="0.1" height="0.02"/></Shape>
    </GeoLocation>
  </Scene></X3D>)";
  auto open = [&](sdk::SessionOptions options) {
    return sdk::RuntimeSession::create(
        sdk::parseDocument(summit, sdk::Encoding::XML), std::move(options));
  };
  sdk::SessionOptions options;
  options.geoProjection = std::make_shared<geo::BuiltinGeoProjection>(
      [](double lat, double lon, double &undulation) {
        // Synthetic single-station calibration, angles supplied in radians.
        undulation = -31.5;
        return std::abs(lat - std::numbers::pi / 4) < 1e-8 &&
               std::abs(lon + std::numbers::pi / 2) < 1e-8;
      });
  auto station = open(std::move(options));
  auto uncalibrated = open({});
  auto rim = [](auto &session) {
    const auto id = session->fullSnapshot().added.at(0);
    return session->extractor()
        .item(id)
        .worldTransform.transformPoint({0, 0, 0})
        .y;
  };
  // Opening an uncalibrated session must leave the first world unchanged.
  const auto fallback = rim(uncalibrated), height = rim(station);
  std::cout << "Rim above mark " << height << " m, without geoid " << fallback
            << " m, bias " << fallback - height << " m\n";
  return std::abs(height - 1.25) < 0.001 && std::abs(fallback - 32.75) < 0.001
             ? 0
             : 1;
}
