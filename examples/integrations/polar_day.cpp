// A 2 m survey pole at 80 degrees north during the midnight sun.
// Use a geometric point sun and level ground. Ignore atmospheric refraction.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
// Tilt the celestial pole for latitude, then rotate by solar hour angle
// and declination. In the ground frame +Y is up and +Z points south.
constexpr auto camp = R"(<X3D profile="Immersive" version="4.0">
  <head><unit category="angle" name="degree" conversionFactor="0.017453292519943295"/></head>
  <Scene>
    <Transform rotation="1 0 0 80">
      <Transform DEF="Hour">
        <Transform DEF="Declination" rotation="1 0 0 -10.25">
          <DirectionalLight global="true" direction="0 -1 0"/>
        </Transform>
      </Transform>
    </Transform>
    <Transform translation="0 1 0"><Shape><Cylinder radius="0.01" height="2"/></Shape></Transform>
  </Scene>
</X3D>)";

// Signed distance of the tip's projection along the meridian.
// The two meridian transits have opposite directions.
std::optional<double> shadow(const sdk::LightDesc &sun, double height) {
  const auto d = sun.worldDirection;
  if (sun.type != sdk::LightDesc::Type::Directional ||
      !(std::abs(d.x) < 1e-6 && std::isfinite(d.y) && std::isfinite(d.z)))
    throw std::runtime_error("sun is off the meridian");
  // A horizontal ray can acquire a tiny Y component in float rotations.
  if (d.y >= -1e-6)
    return std::nullopt;
  return -height * d.z / d.y;
}
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(camp, sdk::Encoding::XML));
  auto &feed = session->extractor();
  const auto scene = session->fullSnapshot();
  if (scene.added.size() != 1)
    throw std::runtime_error("missing survey pole");
  const auto pole = scene.added.front();
  const auto height = feed.sceneWorldBounds().size().y;
  const auto transit = [&](const auto &frame) {
    return shadow(frame->lights.at(frame->lightsOf(pole).at(0)), height);
  };
  const auto noon = feed.lightFrame();
  double time = 0;
  const auto rotate = [&](const char *name, x3d::core::SFRotation rotation) {
    auto *node = session->scene().defs.at(name).get();
    if (session->context().postEvent(node, "set_rotation", rotation) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("solar rotation rejected");
    session->tick(++time);
    if (!session->delta().lightsChanged)
      throw std::runtime_error("solar direction did not update");
    return feed.lightFrame();
  };
  // Runtime rotations use radians even when the file uses degrees.
  constexpr float pi = std::numbers::pi_v<float>;
  const auto midnight = rotate("Hour", {0, 0, 1, pi});
  const auto horizon = rotate("Declination", {1, 0, 0, -10 * pi / 180});
  const auto night = rotate("Declination", {1, 0, 0, -9.75f * pi / 180});

  // The immutable noon frame must still point north after midnight.
  // At altitude 20.25 and 0.25 degrees, length is 2 cot(altitude).
  const double north = -transit(noon).value(),
               south = transit(midnight).value();
  std::cout << std::fixed << std::setprecision(3) << "Noon " << north
            << " m north, midnight " << south << " m south\n"
            << "Horizon ray Y " << std::scientific
            << horizon->lights.at(0).worldDirection.y
            << ", no finite tip at or below horizon\n";
  if (!(std::abs(north - 5.421237) < 0.001 &&
        std::abs(south - 458.363327) < 0.03 &&
        std::abs(horizon->lights.at(0).worldDirection.y) < 1e-6 &&
        std::abs(night->lights.at(0).worldDirection.y - 0.00436331) < 1e-6 &&
        midnight->revision > noon->revision) ||
      transit(horizon) || transit(night))
    throw std::runtime_error("unexpected solar transit");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Polar shadow check failed: " << e.what() << '\n';
  return 1;
}
