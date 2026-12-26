// Compare eight greenhouse bench bays under an opaque two-metre service
// bridge at three representative sun angles. Counts are direct sightlines,
// not hours of daylight or a diffuse-light estimate.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

namespace {
constexpr auto house = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <DirectionalLight DEF="Sun" global="true" shadows="true"/>
  <Transform translation="0 2 0">
    <Shape DEF="Bridge"><Box size="2 0.1 6"/></Shape>
  </Transform>
  <Transform translation="0 -0.25 0">
    <Shape DEF="Bench"><Box size="8 0.5 3"/></Shape>
  </Transform>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(house, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  const auto &feed = session->extractor();
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 2)
    throw std::runtime_error("expected one bridge and one bench");

  std::array<unsigned, 8> direct{};
  double time = 0;
  for (float slope : {-1.f, 0.f, 1.f}) {
    if (ctx.postEvent(defs.at("Sun").get(), "set_direction",
                      SFVec3f{slope, -1, 0}) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("sun direction update rejected");
    session->tick(++time);
    session->delta();
    const auto &sun = feed.snapshotLights().at(0);
    if (sun.type != sdk::LightDesc::Type::Directional || !sun.shadows)
      throw std::runtime_error("expected shadow-casting sun");
    // Lights report the direction of propagation. Reverse it for a
    // visibility test and offset the origin above the bench surface.
    const auto d = sun.worldDirection;
    for (std::size_t i = 0; i < direct.size(); ++i) {
      const float x = float(i) - 3.5f;
      const auto hit = ctx.pick({{x, 0.001f, 0}, {-d.x, -d.y, -d.z}});
      // At y=2 the ray crosses x-2*slope. All samples are at least
      // 0.5 m away from an edge, well clear of the bridge thickness.
      const bool underBridge = std::abs(x - 2 * slope) < 1;
      if (hit.hit != underBridge ||
          (hit.hit && hit.node != defs.at("Bridge").get()))
        throw std::runtime_error("shadow footprint disagrees with plan");
      if (!hit.hit)
        ++direct[i];
    }
  }

  for (std::size_t i = 0; i < direct.size(); ++i) {
    std::cout << "Bay " << i + 1 << "  " << direct[i] << "/3 direct samples\n";
    if (direct[i] != (i == 0 || i == 7 ? 3u : 2u))
      throw std::runtime_error("unexpected sun exposure");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Bench survey failed: " << e.what() << '\n';
  return 1;
}
