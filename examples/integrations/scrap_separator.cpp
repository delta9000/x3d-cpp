// Compare two classes of synthetic scrap in a timed air separator.
// Give each batch the same quarter-second pulse and coast for another.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto scene = R"(<X3D profile="Full" version="4.0"><Scene>
  <ParticleSystem geometryType="POINT" maxParticles="64" particleLifetime="2" lifetimeVariation="0">
   <PolylineEmitter DEF="Foil" containerField="emitter" coordIndex="0 1 -1"
       on="true" mass=".001" surfaceArea=".001" speed="1" variation="0" direction="0 -1 0">
     <Coordinate point="0 1 -.5, 0 1 .5"/>
   </PolylineEmitter>
   <WindPhysicsModel DEF="Fan" containerField="physics" enabled="false"
       direction="1 0 0" speed="2" gustiness="0" turbulence="0"/>
  </ParticleSystem>
  <ParticleSystem geometryType="POINT" maxParticles="64" particleLifetime="2" lifetimeVariation="0">
   <ConeEmitter DEF="Discs" containerField="emitter" on="true" mass=".01" surfaceArea=".001"
        speed="1" variation="0" position="0 1 0" direction="0 -1 0" angle="0"/>
   <WindPhysicsModel USE="Fan" containerField="physics"/>
  </ParticleSystem>
 </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(scene, sdk::Encoding::XML));
  const auto start = session->fullSnapshot();
  if (start.truncated || start.added.size() != 2)
    return 1;
  auto set = [&](const char *name, const char *field, bool on) {
    return session->context().postEvent(session->scene().defs.at(name).get(),
                                        field, on) == sdk::FieldWriteResult::Ok;
  };
  session->tick(0);
  session->tick(.5);
  if (!set("Foil", "set_on", false) || !set("Discs", "set_on", false) ||
      !set("Fan", "set_enabled", true))
    return 2;
  session->tick(.75);
  if (!set("Fan", "set_enabled", false))
    return 3;
  session->tick(1);
  session->delta();
  int far = 0;
  for (auto id : start.added) {
    const auto *batch = session->extractor().particleFrame(id);
    if (!batch || batch->size() != 16)
      return 4;
    // Distinguish the distributed feed from the point feed by its Z span.
    double span = 0;
    for (auto p : batch->positions)
      span += std::abs(p.z);
    const double mass = span > 0 ? .001 : .01;
    const double speed = .64615 * 4 * .001 * .25 / mass;
    for (std::size_t i = 0; i < batch->size(); ++i) {
      // Euler integration can add at most one time step of drift.
      const auto p = batch->positions[i];
      if (!(std::abs(batch->velocities.at(i).x - speed) < 1e-5 &&
            std::abs(p.x - speed * .375) < speed / 60 &&
            (p.x > .2) == (span > 0)))
        return 5;
      far += p.x > .2;
    }
    std::cout << mass * 1000 << " g scrap coasts at "
              << batch->velocities.front().x << " m/s\n";
  }
  std::cout << far << " samples past 20 cm\n";
  return far == 16 ? 0 : 6;
}
