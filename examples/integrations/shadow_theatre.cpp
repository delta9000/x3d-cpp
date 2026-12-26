// A kite puppet hangs halfway between two equal point lamps and a screen.
// Count blocked lamps per patch of cloth, ignoring radiometric falloff.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <initializer_list>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  constexpr auto booth = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform DEF="Bar">
      <PointLight location="-0.1 0 4" shadows="true"/>
      <PointLight location="0.1 0 4" shadows="true"/>
    </Transform>
    <Transform translation="0 0 2">
      <Shape DEF="Kite"><IndexedFaceSet coordIndex="0 1 2 3 -1">
        <Coordinate point="0.3 0 0  0 0.3 0  -0.3 0 0  0 -0.3 0"/>
      </IndexedFaceSet></Shape>
    </Transform>
    <Shape DEF="Cloth" castShadow="false"><Rectangle2D size="2.4 1.4"/></Shape>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(booth, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &feed = session->extractor();
  const auto &defs = session->scene().defs;
  const auto *kite = defs.at("Kite").get();
  const auto *cloth = defs.at("Cloth").get();
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("missing puppet or screen");
  for (auto id : frame.added) {
    const auto &item = feed.item(id);
    if (item.castShadow != (item.path.back() == kite))
      throw std::runtime_error("only the kite should cast shadows");
  }
  for (float shift : {0.f, 0.4f}) {
    if (shift != 0) {
      if (ctx.writeField(defs.at("Bar").get(), "translation",
                         SFVec3f{shift, 0, 0}) != sdk::FieldWriteResult::Ok)
        throw std::runtime_error("lamp bar stuck");
      session->tick(1);
      if (!session->delta().lightsChanged)
        throw std::runtime_error("missing lamp movement");
    }
    const auto &lights = feed.snapshotLights();
    if (lights.size() != 2 || !lights[0].shadows || !lights[1].shadows)
      throw std::runtime_error("expected two shadow lights");

    // Stagger x and y sample centres so no ray grazes a diagonal edge.
    std::array<int, 3> patches{};
    double moment = 0;
    int screenHits = 0;
    for (int row = 0; row < 140; ++row)
      for (int col = 0; col < 120; ++col) {
        const float x = (col - 59.5f) * 0.02f, y = (row - 69.5f) * 0.01f;
        int blocked = 0;
        for (const auto &light : lights) {
          const auto p = light.worldLocation;
          const auto hit = ctx.pick({p, {x - p.x, y - p.y, -p.z}});
          // Picking also returns the non-casting cloth on clear rays.
          if (hit.budgetExceeded || !hit.hit ||
              (hit.node != kite && hit.node != cloth))
            throw std::runtime_error("incomplete lamp sightline");
          blocked += hit.node == kite;
          screenHits += hit.node == cloth;
        }
        ++patches.at(blocked);
        moment += blocked * x;
      }
    const double center = moment / (patches[1] + 2 * patches[2]);
    const double umbra = patches[2] * 0.0002, penumbra = patches[1] * 0.0002;
    std::cout << "Lamp shift " << shift << " m, shadow centre " << center
              << " m, full shade " << umbra << " m^2, half shade " << penumbra
              << " m^2, clear rays hitting cloth " << screenHits << '\n';
    // Each projected diamond has diagonals 1.2 m. Their centres are 0.2 m
    // apart, so both diagonals of the intersection shrink to 1 m.
    if (!(std::abs(center + shift) < 1e-5 && std::abs(umbra - 0.5) < 1e-6 &&
          std::abs(penumbra - 2 * (0.72 - 0.5)) < 1e-6 && screenHits == 26400))
      throw std::runtime_error("unexpected shadow position or overlap");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Shadow theatre failed: " << e.what() << '\n';
  return 1;
}
