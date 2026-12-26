// Budget reflection captures for a pair of cabochons in a jeweller's case.
// The host draws six views per refresh, omitting both stones from each.
#include "x3d/core/X3Denums.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto display = R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform translation="2 1.25 -1">
      <EnvironmentLight DEF="Case" global="false" origin="0 0 0.03">
        <GeneratedCubeMapTexture DEF="Probe" containerField="specularTexture"
                                 size="128" update="NEXT_FRAME_ONLY"/>
      </EnvironmentLight>
      <Transform translation="-0.04 0 0" scale="1 1 0.6">
        <Shape DEF="Stone">
          <Appearance>
            <Material diffuseColor="0.1 0.65 0.5"/>
            <GeneratedCubeMapTexture USE="Probe"/>
          </Appearance>
          <Sphere radius="0.012"/>
        </Shape>
      </Transform>
      <Transform translation="0.04 0 0" scale="1 1 0.6">
        <Shape USE="Stone"/>
      </Transform>
    </Transform>
    <Transform translation="2 1.23 -1">
      <Shape DEF="Tray"><Box size="0.16 0.016 0.08"/></Shape>
    </Transform>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(display, sdk::Encoding::XML));
  auto &feed = session->extractor();
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  auto *probe = defs.at("Probe").get();
  const auto baseline = session->fullSnapshot();
  if (baseline.truncated || baseline.added.size() != 3)
    throw std::runtime_error("expected two cabochons and one tray");

  int texels = 0;
  for (int frame = 0; frame < 4; ++frame) {
    if (frame == 1 && ctx.postEvent(defs.at("Case").get(), "set_on", false) !=
                          sdk::FieldWriteResult::Ok)
      throw std::runtime_error("case switch failed");
    using Update = x3d::core::GeneratedCubeMapTextureUpdateChoices;
    if (frame == 2 &&
        ctx.postEvent(probe, "set_update", Update::NEXT_FRAME_ONLY) !=
            sdk::FieldWriteResult::Ok)
      throw std::runtime_error("refresh request failed");
    session->tick(frame);
    session->delta();
    const auto lights = feed.environmentLights();
    const auto cubes = feed.generatedCubeMaps();
    if (lights.size() != (frame == 0 ? 1u : 0u) || cubes.size() != 1)
      throw std::runtime_error("unexpected light or probe count");
    const auto &cube = cubes.front();
    if (cube.node != probe || cube.users.size() != 2 || cube.size != 128 ||
        cube.render != (frame == 0 || frame == 2))
      throw std::runtime_error("incorrect capture schedule");
    for (auto id : baseline.added) {
      const auto &item = feed.item(id);
      const bool stone = item.path.back() == defs.at("Stone").get();
      const bool excluded =
          std::ranges::find(cube.users, id) != cube.users.end();
      if (excluded != stone ||
          (!lights.empty() &&
           sdk::environmentLightApplies(lights.front(), item) != stone))
        throw std::runtime_error("incorrect capture exclusion or light scope");
    }

    // With the lamp off the first stone supplies the origin. This change
    // alone does not schedule a new capture, so frame 1 keeps the old faces.
    const auto p = cube.worldOrigin;
    if (!(std::abs(p.x - (frame == 0 ? 2 : 1.96)) < 1e-5 &&
          std::abs(p.y - 1.25) < 1e-5 &&
          std::abs(p.z - (frame == 0 ? -0.97 : -1)) < 1e-5))
      throw std::runtime_error("incorrect camera position");
    if (cube.render)
      texels += 6 * cube.size * cube.size;
    std::cout << "Frame " << frame << " probe (" << p.x << ", " << p.y << ", "
              << p.z << ") m, "
              << (cube.render ? "draw six faces" : "reuse faces") << ", "
              << texels << " texels requested so far\n";
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Jewel case: " << e.what() << '\n';
  return 1;
}
