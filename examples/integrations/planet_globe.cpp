// A classroom globe starts tilted 23.44 degrees. Track the latitude and
// longitude under a fixed central crosshair as a pupil drags the sphere.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto lesson = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Group>
      <SphereSensor DEF="Grab" autoOffset="true"/>
      <Transform DEF="Turn">
        <Transform rotation="0 0 1 .409105177">
          <Shape DEF="Earth"><Sphere radius="1"/></Shape>
        </Transform>
      </Transform>
    </Group>
    <ROUTE fromNode="Grab" fromField="rotation_changed" toNode="Turn" toField="set_rotation"/>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(lesson, sdk::Encoding::XML), options);
  auto &ctx = session->context();
  const auto &defs = session->scene().defs;
  const auto &grab = *defs.at("Grab");
  const auto *earth = defs.at("Earth").get();
  session->tick(0);
  ctx.setPointerPresent(true);

  // Read the same sightline in the globe's own coordinates. Local +Y is
  // north, +Z is the prime meridian on the equator, and +X is east.
  const auto locate = [&](double expectedLat, double expectedLon) {
    const auto hit = ctx.pick({{0, 0, 4}, {0, 0, -1}});
    if (!hit.hit || hit.node != earth)
      throw std::runtime_error("crosshair missed the globe");
    const auto p = ctx.worldOf(earth).inverse().transformPoint(hit.point);
    constexpr double degrees = 180 / std::numbers::pi;
    const double lat = degrees * std::atan2(p.y, std::hypot(p.x, p.z));
    const double lon = degrees * std::atan2(p.x, p.z);
    std::cout << "Crosshair latitude " << lat << " deg, longitude " << lon
              << " deg\n";
    if (!(std::abs(lat - expectedLat) < .001 &&
          std::abs(lon - expectedLon) < .001))
      throw std::runtime_error("globe coordinates disagree with hand rotation");
  };

  double now = 0;
  const auto drag = [&](float x, float y, bool down) {
    ctx.setPointer({{x, y, 4}, {0, 0, -1}});
    ctx.setPointerButton(down);
    now += .1;
    session->tick(now);
    const bool over = sdk::readField<bool>(grab, "isOver").value();
    const bool active = sdk::readField<bool>(grab, "isActive").value();
    if (active != down || over != (std::hypot(x, y) < 1))
      throw std::runtime_error("unexpected globe capture or hover");
  };

  locate(0, 0);
  drag(0, 0, true);
  drag(.6f, 0, true);
  // Undo the horizontal turn to get (-.6,0,.8), then undo the tilt.
  locate(13.8082, -34.5322);
  drag(1.4f, 0, true);
  const auto last =
      sdk::readField<x3d::core::SFVec3f>(grab, "trackPoint_changed").value();
  std::cout << "Outside globe, last surface point (" << last.x << ", " << last.y
            << ", " << last.z << ")\n";
  if (!(std::hypot(last.x - .6f, last.y, last.z - .8f) < 1e-5))
    throw std::runtime_error("lost the last valid surface point");
  drag(1.4f, 0, false);
  locate(13.8082, -34.5322);

  // The new upward turn composes with the first. Undoing both puts
  // the sightline at (-.36,-.8,.48) before correcting for tilt.
  drag(0, 0, true);
  drag(0, .8f, true);
  drag(0, .8f, false);
  locate(-36.2122, -53.4932);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Globe lesson failed: " << error.what() << '\n';
  return 1;
}
