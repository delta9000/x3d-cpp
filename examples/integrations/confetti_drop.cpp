// Time a digital confetti cue on a theatre backdrop. An orthographic
// projection places the title across the middle half metre of the image.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace {
constexpr auto backdrop = R"(<X3D profile="Full" version="4.0"><Scene>
  <ParticleSystem DEF="Finale" geometryType="QUAD" particleSize="0.02 0.01"
                  maxParticles="2048" particleLifetime="1" lifetimeVariation="0">
    <ExplosionEmitter containerField="emitter" position="0 3 0"
                      speed="2" variation="0"/>
  </ParticleSystem>
</Scene></X3D>)";

void titleOverlap(const sdk::ParticleFrame &frame, double seconds) {
  if (frame.size() != 2048 || frame.type != sdk::ParticleGeometry::Quad)
    throw std::runtime_error("incomplete confetti cue");
  const double radius = 2 * seconds;
  std::size_t overTitle = 0;
  for (std::size_t i = 0; i < frame.size(); ++i) {
    const auto p = frame.positions[i];
    const double height = p.y - 3.0;
    if (!(std::abs(frame.ages.at(i) - seconds) < 1e-5 &&
          std::abs(std::hypot(p.x, height, p.z) - radius) < 1e-5))
      throw std::runtime_error("confetti out of sync");
    if (std::abs(height) <= 0.25)
      ++overTitle;
  }
  // The area of a spherical band is proportional to its height, so a
  // 0.5 m band contains a quarter of the centres on a 2 m diameter sphere.
  std::cout << seconds << " s into cue, " << overTitle << " of " << frame.size()
            << " confetti centres over title\n";
  if (radius <= 0.25
          ? overTitle != frame.size()
          : std::abs(double(overTitle) / frame.size() - 0.25 / radius) > 0.05)
    throw std::runtime_error("unexpected title coverage");
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(backdrop, sdk::Encoding::XML));
  const auto initial = session->fullSnapshot();
  if (initial.truncated || initial.added.size() != 1)
    throw std::runtime_error("missing stage effect");
  auto *cue = session->scene().defs.at("Finale").get();
  auto set = [&](const char *field, bool value) {
    if (session->context().postEvent(cue, field, value) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("cue control failed");
  };
  auto sample = [&](double now) -> const sdk::ParticleFrame & {
    session->tick(now);
    session->delta();
    const auto *frame =
        session->extractor().particleFrame(initial.added.front());
    if (!frame)
      throw std::runtime_error("missing confetti frame");
    return *frame;
  };

  titleOverlap(sample(0), 0);
  titleOverlap(sample(0.5), 0.5);
  if (!sample(1.25).empty())
    throw std::runtime_error("confetti remained after fade");
  // Opening the creation gate cannot replay a completed one-shot cue.
  set("set_createParticles", false);
  sample(1.5);
  set("set_createParticles", true);
  const auto count = sample(1.75).size();
  std::cout << count << " pieces after reopening creation gate\n";
  if (count != 0)
    throw std::runtime_error("unexpected repeat");
  set("set_enabled", false);
  sample(2);
  set("set_enabled", true);
  titleOverlap(sample(2.25), 0);
  titleOverlap(sample(2.75), 0.5);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Confetti check failed: " << error.what() << '\n';
  return 1;
}
