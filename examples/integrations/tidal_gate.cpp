// Estimate the normal load on small pressure pads around a quarter-circle
// tidal gate. The seawater line passes through the axle at y=0.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <any>
#include <cmath>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;
int main() {
  // The centre control column includes its weight, even along the axle.
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <NurbsSurfaceInterpolator DEF="Skin" uDimension="3" vDimension="2" uOrder="3" vOrder="2"
      uKnot="0 0 0 1 1 1" vKnot="0 0 1 1" weight="1 .707106781 1 1 .707106781 1">
      <MetadataDouble containerField="metadata" name="padArea" reference="urn:tide:m2" value=".01"/>
      <Coordinate containerField="controlPoint" point="2 0 0 1.41421356 -1.41421356 0 0 -2 0
          2 0 4 1.41421356 -1.41421356 2.82842712 0 -2 4"/>
    </NurbsSurfaceInterpolator></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto skin = session->scene().defs.at("Skin");
  const double area =
      sdk::readField<x3d::core::MFDouble>(*skin->getMetadata(), "value")
          .value()
          .at(0);
  auto &ctx = session->context();
  std::optional<SFVec3f> hit;
  const auto token =
      ctx.observe(skin.get(), "position_changed", [&](const auto &event) {
        hit = std::any_cast<SFVec3f>(event.value);
      });
  int step = 0;
  auto load = [&](float u) {
    hit.reset();
    if (ctx.postEvent(skin.get(), "set_fraction",
                      x3d::core::SFVec2f{u, .75f}) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("pad request rejected");
    session->tick(++step);
    auto p = hit.value();
    if (!(std::abs(std::hypot(p.x, p.y) - 2) < .00001 &&
          std::abs(p.z - 3) < .00001))
      throw std::runtime_error("pad off cylinder");
    return 1025 * 9.81 * area * std::max(0.f, -p.y);
  };
  const auto dry = load(0), diagonal = load(.5f), bottom = load(1);
  ctx.removeListener(token);
  std::cout << "Pad loads " << dry << " N at waterline, " << diagonal
            << " N at 45 degrees, " << bottom << " N at sill\n";
  return !(dry == 0 && std::abs(diagonal - 201.105 / std::sqrt(2.)) < .001 &&
           std::abs(bottom - 201.105) < .001);
}
