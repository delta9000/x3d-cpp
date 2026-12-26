// Size a flat impact plate for a grain chute. The idealized stream flies at
// constant speed and rebounds elastically, so unfold each path across y = 0.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace {
constexpr auto chute = R"(<X3D profile="Full" version="4.0"><Scene>
  <ParticleSystem geometryType="POINT" maxParticles="511"
                  particleLifetime="1" lifetimeVariation="0">
    <ConeEmitter DEF="Nozzle" containerField="emitter" position="0 1.5 0"
                 direction="0 -1 0" angle="0.3" speed="3" variation="0"/>
    <BoundedPhysicsModel containerField="physics">
      <IndexedFaceSet containerField="geometry" coordIndex="0 1 2 3 -1">
        <Coordinate point="-1 0 -1, -1 0 1, 1 0 1, 1 0 -1"/>
      </IndexedFaceSet>
    </BoundedPhysicsModel>
  </ParticleSystem>
</Scene></X3D>)";

void measure(float angle) {
  // Recreate the session to start each batch at the SDK seed (0x5eed).
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(chute, sdk::Encoding::XML));
  const auto initial = session->fullSnapshot();
  if (initial.truncated || initial.added.size() != 1)
    throw std::runtime_error("missing grain stream");
  auto *nozzle = session->scene().defs.at("Nozzle").get();
  if (session->context().postEvent(nozzle, "set_angle", angle) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("nozzle adjustment failed");

  session->tick(0);
  session->tick(1);
  session->delta();
  const auto *grains =
      session->extractor().particleFrame(initial.added.front());
  if (!grains || grains->size() != 511)
    throw std::runtime_error("incomplete one-second batch");

  std::size_t rebounds = 0;
  double minimumGap = std::numeric_limits<double>::infinity();
  double footprint = 0;
  for (std::size_t i = 0; i < grains->size(); ++i) {
    const auto p = grains->positions[i];
    const auto v = grains->velocities.at(i);
    const double age = grains->ages.at(i);
    const double vertical = std::abs(v.y);
    const double radial = std::hypot(v.x, v.z);
    const double unfolded = 1.5 - age * vertical;
    // Allow 50 micrometres for the solver's clearance at contact.
    if (!(vertical >= 3 * std::cos(angle) - 1e-5 &&
          std::abs(std::hypot(vertical, radial) - 3) < 1e-5 &&
          std::abs(p.x - age * v.x) < 1e-5 &&
          std::abs(p.z - age * v.z) < 1e-5 && p.y >= 0 &&
          std::abs(p.y - std::abs(unfolded)) < 5e-5 &&
          (std::abs(unfolded) < 5e-5 || (v.y > 0) == (unfolded < 0))))
      throw std::runtime_error("grain departed from the reflected cone");
    minimumGap = std::min(minimumGap, double(p.y));
    if (v.y > 0) {
      ++rebounds;
      footprint = std::max(footprint, 1.5 * radial / vertical);
    }
  }

  const double limit = 1.5 * std::tan(angle);
  std::cout << angle << " rad, " << rebounds << " rebounds, " << footprint
            << " m impact radius (limit " << limit << " m), nearest grain "
            << minimumGap * 1e6 << " micrometres above plate\n";
  // The straight batch includes one grain aged exactly half a second.
  if (rebounds < 243 || rebounds > 256 ||
      !(std::abs(footprint - limit) < 0.02) ||
      (angle == 0 && !(rebounds == 256 && minimumGap < 5e-5 && footprint == 0)))
    throw std::runtime_error(
        "impact count or plate coverage outside design range");
}
} // namespace

int main() try {
  measure(0.3f);
  measure(0);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Chute check failed: " << error.what() << '\n';
  return 1;
}
