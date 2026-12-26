// Audit a two-frame atlas that flags in-flight messages delayed by
// at least one second. The same key changes meaning in X3D 4.1.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;

int main() {
  std::string xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <ParticleSystem geometryType="QUAD" createParticles="true"
      particleLifetime="2" lifetimeVariation="0" maxParticles="8" texCoordKey="0 .5">
      <PointEmitter containerField="emitter" direction="1 0 0" speed="1" variation="0"/>
      <TextureCoordinate containerField="texCoord" mapping="Latency"
         point="0 0, .5 0, .5 1, 0 1,  .5 0, 1 0, 1 1, .5 1"/>
      <Appearance containerField="appearance">
        <PixelTexture image="2 1 3 0x00ff00 0xff0000" repeatS="false" repeatT="false"/>
      </Appearance>
    </ParticleSystem>
  </Scene></X3D>)";
  for (bool legacy : {false, true}) {
    if (legacy)
      xml.replace(xml.find("4.1"), 3, "4.0");
    auto session = sdk::RuntimeSession::create(
        sdk::parseDocument(xml, sdk::Encoding::XML));
    const auto init = session->fullSnapshot();
    if (init.truncated || init.added.size() != 1)
      return 1;
    session->tick(0);
    session->tick(2);
    session->delta();
    const auto id = init.added.front();
    const auto &feed = session->extractor();
    const auto *messages = feed.particleFrame(id);
    const auto icons = feed.particleMesh(id);
    if (!messages || messages->size() != 8 || icons.texcoords.size() != 48)
      return 2;
    int red = 0, early = 0;
    for (std::size_t i = 0; i < messages->size(); ++i) {
      const auto u = icons.texcoords[6 * i].x;
      const float seconds = messages->ages.at(i);
      if (!(std::abs(messages->positions[i].x - seconds) < .0001 &&
            u == (seconds >= (legacy ? .5f : 1.f) ? .5f : 0.f) &&
            icons.texcoords[6 * i + 2].x == u + .5f))
        return 3;
      red += u == .5f;
      early += u == .5f && seconds < 1;
    }
    std::cout << (legacy ? "4.0" : "4.1") << " red icons " << red
              << ", premature warnings " << early << " at 2 s\n";
    if (red != (legacy ? 6 : 4) || early != (legacy ? 2 : 0))
      return 4;
  }
}
