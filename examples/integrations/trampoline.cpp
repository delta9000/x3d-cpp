// Preview a trampoline net above a pad 55 cm below the unloaded surface.
// Can a short contact cue put the animated net through the pad after takeoff?
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
void bounce(bool restartAtTakeoff) {
  // Four cords share the moving knot at index 1. All rim anchors stay fixed.
  constexpr auto rig = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><IndexedLineSet coordIndex="0 1 2 -1 3 1 4 -1">
      <Coordinate DEF="Net" point="-1.5 0 0  0 0 0  1.5 0 0  0 0 -1.5  0 0 1.5"/>
    </IndexedLineSet></Shape>
    <CoordinateChaser DEF="Load" duration=".5"
       initialValue="-1.5 0 0  0 0 0  1.5 0 0  0 0 -1.5  0 0 1.5"
       initialDestination="-1.5 0 0  .125 -.8 0  1.5 0 0  0 0 -1.5  0 0 1.5"/>
    <ROUTE fromNode="Load" fromField="value_changed" toNode="Net" toField="set_point"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(rig, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto load = defs.at("Load");
  using Points = x3d::core::MFVec3f;
  auto net = [&] {
    return sdk::readField<Points>(*defs.at("Net"), "point").value();
  };
  const auto flat = net();
  if (flat.size() != 5)
    throw std::runtime_error("missing knot or rim anchor");
  auto post = [&](const char *field, const Points &points) {
    if (session->context().postEvent(load.get(), field, points) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("net update rejected");
  };

  session->tick(0);
  // Halfway through a half-cosine dip the knot has moved half the
  // target displacement. Restarting here cancels the unfinished dip.
  auto release = flat;
  release[1] = {.0625f, -.4f, 0};
  if (restartAtTakeoff)
    post("set_value", release);
  post("set_destination", flat);

  double lowest = .55, peakTime = 0;
  for (int frame = 0; frame <= 8; ++frame) {
    const double seconds = .25 + frame / 16.;
    session->tick(seconds);
    auto points = net();
    if (frame == 0 && !(std::abs(points.at(1).y + .4) < 1e-6))
      throw std::runtime_error("expected a 40 cm dip at takeoff");
    const auto knot = points.at(1);
    points[1] = flat[1];
    if (points != flat || knot.z != 0 ||
        !(std::abs(knot.x * .8 + knot.y * .125) < 1e-6))
      throw std::runtime_error("knot left its path or a rim anchor moved");
    const double gap = .55 + knot.y;
    if (gap < lowest) {
      lowest = gap;
      peakTime = seconds;
    }
  }
  // Two half-cosine responses a quarter second apart differ most at
  // 3/8 s, where the difference is sqrt(1/2). A fresh return only rises.
  const double dip = restartAtTakeoff ? .4 : .8 * std::sqrt(.5);
  if (!(std::abs(lowest - (.55 - dip)) < 1e-5 &&
        std::abs(peakTime - (restartAtTakeoff ? .25 : .375)) < 1e-5) ||
      net() != flat || sdk::readField<bool>(*load, "isActive").value())
    throw std::runtime_error("unexpected minimum clearance or recovery");
  std::cout << (restartAtTakeoff ? "Restart at takeoff" : "Retarget only")
            << ", lowest point at " << peakTime << " s, pad clearance "
            << 1000 * lowest << " mm\n";
}
} // namespace

int main() try {
  std::cout << std::fixed << std::setprecision(3);
  bounce(false);
  bounce(true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Trampoline failed: " << e.what() << '\n';
  return 1;
}
