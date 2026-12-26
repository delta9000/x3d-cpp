// Optical reader on a model pneumatic mail tube. Four carriers pass
// per second at 1 m/s. Scan a metre of tube at 10 mm intervals.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto scene = R"(<X3D profile="Full" version="4.0"><Scene>
   <ParticleSystem geometryType="GEOMETRY" particleSize=".5 .5"
       particleLifetime="1" lifetimeVariation="0" maxParticles="4"
       bboxCenter=".5 0 0" bboxSize="1.2 .25 .25" bboxDisplay="false" visible="true">
     <Box containerField="geometry" size=".1 .08 .08" solid="true"/>
     <PointEmitter containerField="emitter" position="0 0 0" on="true"
             speed="1" direction="1 0 0" variation="0"/>
   </ParticleSystem>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(scene, sdk::Encoding::XML));
  const auto start = session->fullSnapshot();
  if (start.truncated || start.added.size() != 1)
    return 1;
  for (int k = 0; k <= 4; ++k)
    session->tick(k * .25);
  session->delta();
  const auto id = start.added.front();
  const auto &feed = session->extractor();
  const auto &prototype = feed.item(id).mesh;
  const auto live = feed.particleMesh(id);
  if (!prototype || prototype->indices.empty() ||
      live.indices.size() != 4 * prototype->indices.size())
    return 2;

  int streaks = 0, blocked = 0;
  bool previous = false;
  for (int mm = 0; mm < 1000; mm += 10) {
    const auto ray =
        session->context().pick({{mm * .001f, 0, .3f}, {0, 0, -1}});
    // The first release occurs halfway through the first 250 ms tick.
    const bool expected = std::abs(mm % 250 - 125) < 50;
    if (ray.hit != expected)
      return 3;
    streaks += ray.hit && !previous;
    blocked += ray.hit;
    previous = ray.hit;
  }
  // A second beam 5 cm off axis clears the 8 cm wide carriers.
  if (session->context().pick({{.125f, .05f, .3f}, {0, 0, -1}}).hit)
    return 4;
  std::cout << streaks << " carriers, " << blocked * 10 << " mm occupied, "
            << 1000 - blocked * 10 << " mm open\n";
  return streaks == 4 && blocked == 40 ? 0 : 5;
}
