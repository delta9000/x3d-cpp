// Move a photometer along a 4 m rail, reflecting at the end stop.
// Integrate one-second midpoint readings of a synthetic light field.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <utility>
namespace sdk = x3d::sdk;
namespace vol = x3d::runtime::extract;

int main() {
  auto xml = R"(<X3D profile="Full" version="4.0"><Scene>
   <VolumeData dimensions="4 1 1">
     <PixelTexture3D containerField="voxels" description="Lux" image="1 4 1 1 10 30 50 70"/>
   </VolumeData>
   <ParticleSystem geometryType="POINT" maxParticles="8" particleLifetime="8" lifetimeVariation="0">
     <PointEmitter DEF="Probe" containerField="emitter" position="-2 0 0"
        direction="1 0 0" speed="1" variation="0" surfaceArea="0"/>
     <BoundedPhysicsModel containerField="physics" enabled="true">
       <Box containerField="geometry" size="4 1 1"/>
     </BoundedPhysicsModel>
   </ParticleSystem>
 </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto snap = session->fullSnapshot();
  if (snap.truncated || snap.added.size() != 2)
    return 1;
  auto rail = snap.added.front(), light = snap.added.back();
  const auto &feed = session->extractor();
  if (feed.item(rail).volume)
    std::swap(rail, light);
  const auto field = feed.item(light).volume;
  if (!field || !feed.item(rail).particles)
    return 2;
  const auto room = vol::prepareVolume(*field);
  const auto *lux = room.texture(field->voxels);
  if (!lux)
    return 3;
  session->tick(0);
  double forward = 0, reverse = 0;
  for (int second = 1; second <= 8; ++second) {
    session->tick(second);
    session->delta();
    const auto *probe = feed.particleFrame(rail);
    if (!probe || probe->size() != 1)
      return 4;
    if (second == 1 && session->context().postEvent(
                           session->scene().defs.at("Probe").get(), "set_on",
                           false) != sdk::FieldWriteResult::Ok)
      return 5;
    const auto uv = vol::volumeTexCoord(*field, probe->positions.front());
    const auto reading = 255 * vol::sampleVolume(*lux, uv.x, uv.y, uv.z, false,
                                                 false, false, false)[0];
    const bool outbound = probe->velocities.at(0).x > 0;
    const int index = second <= 4 ? second - 1 : 8 - second;
    if (!(outbound == (second <= 4) &&
          std::abs(reading - (10 + 20 * index)) < .001))
      return 6;
    (outbound ? forward : reverse) += reading;
  }
  session->tick(9);
  session->delta();
  const auto *done = feed.particleFrame(rail);
  std::cout << "Outbound " << forward << " lux s, return " << reverse
            << " lux s\n";
  return done && done->empty() && std::abs(forward - 160) < .001 &&
                 std::abs(reverse - 160) < .001
             ? 0
             : 7;
}
