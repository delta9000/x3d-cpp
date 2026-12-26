// Check a follow spot at three blocking marks and a backstage light meter.
// Levels are relative cue strengths, not photometric measurements.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto stage = R"(<X3D profile="Immersive" version="4.0">
  <Scene>
    <Group>
      <SpotLight DEF="Key" global="false" location="0 4 0" direction="0 -1 0"
        beamWidth="0.2" cutOffAngle="0.8" attenuation="1 0 0.0625" intensity="0.8"/>
      <Shape DEF="Mark"><Sphere radius="0.02"/></Shape>
      <Transform translation="2.18521 0 0"><Shape USE="Mark"/></Transform>
      <Transform translation="5 0 0"><Shape USE="Mark"/></Transform>
    </Group>
    <Transform translation="0 0 -1"><Shape USE="Mark"/></Transform>
  </Scene>
</X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(stage, sdk::Encoding::XML));
  auto &feed = session->extractor();
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 4)
    throw std::runtime_error("missing a blocking mark or meter");

  for (float cue : {0.8f, 0.4f}) {
    if (cue == 0.4f) {
      auto lamp = session->scene().defs.at("Key");
      if (session->context().postEvent(lamp.get(), "set_intensity", cue) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("dimmer command rejected");
      session->tick(1);
      if (!session->delta().lightsChanged)
        throw std::runtime_error("lost dimmer change");
    }
    if (feed.snapshotLights().size() != 1)
      throw std::runtime_error("expected one key light");
    const auto &light = feed.snapshotLights().front();
    int covered = 0;
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      const auto mark = item.worldTransform.transformPoint({});
      const auto falloff = sdk::lightFalloff(light, mark);
      const bool scoped = sdk::lightApplies(light, item);
      if (scoped != (mark.z == 0) || scoped != !feed.lightsOf(id).empty())
        throw std::runtime_error("scope leaked between placements");
      const auto level = scoped ? light.intensity * falloff : 0;
      // The second mark is at 4 tan(0.5) metres, halfway through the
      // penumbra. Both distance and angle reduce its strength.
      const double expected =
          mark.z < 0 || mark.x > 4 ? 0
          : mark.x == 0            ? cue / 2
                        : cue * 0.5 / (1 + 1 / std::pow(std::cos(0.5), 2));
      if (!(std::abs(level - expected) < 1e-5))
        throw std::runtime_error("cue disagrees with stage plan");
      if (level > 0)
        ++covered;
      std::cout << "Cue " << cue << " at (" << mark.x << ", " << mark.z
                << ") m  falloff " << falloff << "  level " << level << '\n';
    }
    if (covered != 2)
      throw std::runtime_error("expected two lit marks");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Follow spot failed: " << e.what() << '\n';
  return 1;
}
