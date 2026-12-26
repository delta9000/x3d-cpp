// Check a display jet's clearance under a 2 m arch. Each 1 g water
// parcel leaves at 5 m/s and feels a constant 0.01 N downward force.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace {
constexpr auto fountain = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform translation="0 0.6 0">
    <ParticleSystem DEF="Jet" geometryType="POINT" maxParticles="256"
                    particleLifetime="1" lifetimeVariation="0">
      <PointEmitter containerField="emitter" direction="0 1 0" speed="5"
                    mass="0.001" variation="0"/>
      <ForcePhysicsModel containerField="physics" force="0 -0.01 0"/>
    </ParticleSystem>
  </Transform>
</Scene></X3D>)";

void run(int hz) {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(fountain, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.truncated || snapshot.added.size() != 1)
    throw std::runtime_error("missing fountain placement");
  const auto id = snapshot.added.front();
  auto &feed = session->extractor();
  // Sample the live frame even when no static geometry upload is requested.
  for (int i = 0; i <= hz; ++i)
    session->tick(double(i) / hz);
  const auto changes = session->delta();
  const auto *frame = feed.particleFrame(id);
  if (!frame || frame->type != sdk::ParticleGeometry::Point ||
      frame->size() != 256)
    throw std::runtime_error("expected a full second of water parcels");

  const auto &world = feed.item(id).worldTransform;
  double peak = 0;
  std::size_t rising = 0;
  for (std::size_t i = 0; i < frame->size(); ++i) {
    const double age = frame->ages.at(i);
    const double y = world.transformPoint(frame->positions[i]).y;
    const double vy = frame->velocities.at(i).y;
    // Semi-implicit Euler can lose up to g * age * dt / 2 in height.
    const double ideal = 0.6 + 5 * age - 5 * age * age;
    if (!(age >= 0 && age < 1 && std::abs(vy - (5 - 10 * age)) < 1e-4 &&
          std::abs(y - ideal) <= 5 * age / hz + 1e-4))
      throw std::runtime_error("parcel outside the ballistic envelope");
    peak = std::max(peak, y);
    if (vy > 0)
      ++rising;
  }
  // The continuous jet rises v^2/(2g) = 1.25 m above the nozzle.
  std::cout << hz << " Hz, " << rising << " rising, " << peak << " m peak, "
            << 2 - peak << " m clearance, " << changes.updatedGeometry.size()
            << " geometry updates\n";
  if (rising != 128 || !(std::abs(peak - 1.85) < 2.6 / hz))
    throw std::runtime_error("unexpected jet apex or flow split");

  auto *jet = session->scene().defs.at("Jet").get();
  if (session->context().postEvent(jet, "set_createParticles", false) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not close valve");
  session->tick(2);
  session->delta();
  const auto *drained = feed.particleFrame(id);
  if (!drained || !drained->empty())
    throw std::runtime_error("jet still flowing one lifetime after shutoff");
}
} // namespace

int main() try {
  run(64);
  run(256);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Fountain check failed: " << error.what() << '\n';
  return 1;
}
