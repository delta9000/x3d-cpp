// Score the additive glow of an arcade bonus cue. Each full-strength
// spark contributes one unit to the display budget regardless of overlap.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto scene = R"(<X3D profile="Full" version="4.0"><Scene>
    <ParticleSystem geometryType="SPRITE" colorKey="0 1" castShadow="false"
        particleSize=".04 .04" enabled="true" maxParticles="64"
        particleLifetime="2" lifetimeVariation="0">
      <ExplosionEmitter containerField="emitter" on="true" speed="1" variation="0"
         mass="0" surfaceArea="0"/>
      <ColorRGBA containerField="color" color="1 0 0 1, 0 1 0 0"/>
      <Appearance DEF="Skin" containerField="appearance"><Material/></Appearance>
    </ParticleSystem>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(scene, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    return 1;
  const auto id = frame.added.front();
  const auto &feed = session->extractor();
  session->tick(0);
  session->delta();
  // Even the default material suppresses the per-vertex colour ramp.
  if (!feed.particleFrame(id) || feed.particleFrame(id)->colors.size() != 64 ||
      feed.particleMesh(id).hasColors)
    return 2;
  auto *skin = session->scene().defs.at("Skin").get();
  if (session->context().postEvent(skin, "set_material", x3d::core::SFNode{}) !=
      sdk::FieldWriteResult::Ok)
    return 3;

  double exposure = 0;
  for (int k = 0; k <= 4; ++k) {
    session->tick(k * .25);
    session->delta();
    const auto sparks = feed.particleMesh(id, {0, 0, -1}, {0, 1, 0});
    if (!sparks.hasColors || sparks.colors.size() != 64 * 6)
      return 4;
    double brightness = 0;
    for (std::size_t i = 0; i < sparks.colors.size(); i += 6) {
      const auto c = sparks.colors[i];
      if (!(std::abs(c.a - (1 - k * .25)) < 1e-5 &&
            sparks.normals.at(i).x > .999f))
        return 5;
      // Red to green takes the short HSV arc through yellow.
      if (k == 2 && !(c.r > .999f && c.g > .999f && c.b < .001f))
        return 6;
      brightness += c.a;
    }
    exposure += brightness * (k == 0 || k == 4 ? .125 : .25);
  }
  std::cout << "One-second cue " << exposure
            << " full-strength spark seconds\n";
  return std::abs(exposure - 32) < .001 ? 0 : 7;
}
