// A lock keeper lifts a two-metre-wide sluice by sliding its handle.
// Measure the clear aperture even if the pointer strays off the guide.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  constexpr auto lock = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Group>
      <PlaneSensor DEF="Lift" minPosition="0 0" maxPosition="0 .6"/>
      <Transform DEF="Handle">
        <Shape><Box size=".3 .08 .1"/></Shape>
      </Transform>
    </Group>
    <Transform translation="-2 .3 0">
      <Transform DEF="Gate">
        <Shape DEF="Panel"><Box DEF="Slab" size="2 .6 .1"/></Shape>
      </Transform>
    </Transform>
    <ROUTE fromNode="Lift" fromField="translation_changed" toNode="Handle" toField="set_translation"/>
    <ROUTE fromNode="Lift" fromField="translation_changed" toNode="Gate" toField="set_translation"/>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(lock, sdk::Encoding::XML), options);
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  const auto &lift = *defs.at("Lift");
  const auto size = sdk::readField<SFVec3f>(*defs.at("Slab"), "size").value();
  session->tick(0);
  ctx.setPointerPresent(true);

  double now = 0;
  const auto point = [&](float x, float y, bool down) {
    ctx.setPointer({{x, y, 2}, {0, 0, -1}});
    ctx.setPointerButton(down);
    now += .1;
    session->tick(now);
    if (sdk::readField<bool>(lift, "isActive").value() != down)
      throw std::runtime_error("unexpected handle state");
  };
  const auto inspect = [&](float x, float y, float expectedArea) {
    point(x, y, true);
    const auto raw =
        sdk::readField<SFVec3f>(lift, "trackPoint_changed").value();
    const auto handle =
        sdk::readField<SFVec3f>(*defs.at("Handle"), "translation").value();
    // The slab starts with its bottom edge on the sill at world y = 0.
    const auto edge =
        ctx.worldOf(defs.at("Panel").get()).transformPoint({0, -size.y / 2, 0});
    const float area = size.x * edge.y;
    std::cout << "Pointer (" << raw.x << ", " << raw.y << ") m, gate lift "
              << edge.y << " m, clear area " << area << " m^2\n";
    if (!(std::hypot(raw.x - x, raw.y - y) < 1e-5 &&
          std::hypot(handle.x, handle.y - edge.y, handle.z) < 1e-5 &&
          std::abs(edge.x + 2) < 1e-5 && std::abs(area - expectedArea) < 1e-5))
      throw std::runtime_error("gate slipped or passed a stop");
  };

  point(0, 0, true);
  inspect(.2f, .3f, .6f);
  inspect(.4f, 1.1f, 1.2f);
  point(.4f, 1.1f, false);
  const auto saved = sdk::readField<SFVec3f>(lift, "offset").value();
  if (!(std::hypot(saved.x, saved.y - .6f) < 1e-5))
    throw std::runtime_error("release lost the upper stop");
  // Regrip the actual handle position, then lower the gate to the sill.
  point(saved.x, saved.y, true);
  inspect(-.1f, .15f, .3f);
  inspect(.3f, -.2f, 0);
  point(.3f, -.2f, false);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Canal sluice failed: " << error.what() << '\n';
  return 1;
}
