// Replay a vane update from 350 to 10 degrees, then a correction to north
// before the yaw drive settles. Estimate misalignment losses for one turbine.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
constexpr auto turbine = R"(<X3D profile="Full" version="4.0">
  <Scene>
    <OrientationChaser DEF="Yaw" duration="60" initialValue="0 -1 0 6.10865238"
                       initialDestination="0 -1 0 6.10865238"/>
    <Transform DEF="Hub" translation="0 90 0" rotation="0 -1 0 6.10865238">
      <Shape><Box size="4 4 12"/></Shape>
    </Transform>
    <ROUTE fromNode="Yaw" fromField="value_changed" toNode="Hub" toField="set_rotation"/>
  </Scene>
</X3D>)";

constexpr double rad = std::numbers::pi / 180;
double response(int seconds) {
  return (1 -
          std::cos(std::numbers::pi * std::clamp(seconds / 60.0, 0.0, 1.0))) /
         2;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(turbine, sdk::Encoding::XML));
  auto *drive = session->scene().defs.at("Yaw").get();
  session->tick(0);
  const auto initial = session->fullSnapshot();
  if (initial.added.size() != 1)
    throw std::runtime_error("expected one nacelle");
  const auto hub = initial.added.front();
  double moved = 0, previous = -10, loss = 0, fixedLoss = 0;
  std::cout << std::fixed << std::setprecision(3);
  for (int t = 0; t <= 90; ++t) {
    const double wind = t < 30 ? 10 : 0;
    if (t == 0 || t == 30) {
      // Bearings increase clockwise from -Z, so rotate around -Y.
      const x3d::core::SFRotation target{0, -1, 0,
                                         static_cast<float>(wind * rad)};
      if (session->context().postEvent(drive, "set_destination", target) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("vane update rejected");
    }
    session->tick(t + 1);
    session->delta();
    const auto axis =
        session->extractor().item(hub).worldTransform.transformDirection(
            {0, 0, -1});
    const double yaw = std::atan2(axis.x, -axis.z) / rad;
    // Each update contributes a half-cosine step for 60 seconds. The
    // second update changes the target by -10 degrees, not the current pose.
    const double expected = -10 + 20 * response(t) - 10 * response(t - 30);
    if (!(std::abs(yaw - expected) < 0.01))
      throw std::runtime_error("unexpected yaw at second " + std::to_string(t));
    moved += std::abs(yaw - previous);
    previous = yaw;
    if (t % 15 == 0)
      std::cout << t << " s  wind " << wind << " deg, yaw " << yaw << " deg\n";
    if (t < 90) {
      // Left-endpoint quadrature for an illustrative 3 MW cos^3 model.
      const auto missed = [&](double bearing) {
        return 3000 * (1 - std::pow(std::cos((wind - bearing) * rad), 3)) /
               3600;
      };
      loss += missed(yaw);
      fixedLoss += missed(-10);
    }
  }
  std::cout << "Yaw travel " << moved << " deg, recovered " << fixedLoss - loss
            << " kWh\n";
  if (!(moved > 20 && moved < 30 && loss > 0 && loss < fixedLoss) ||
      sdk::readField<bool>(*drive, "isActive").value())
    throw std::runtime_error("unexpected travel, loss or final drive state");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Turbine replay failed: " << e.what() << '\n';
  return 1;
}
