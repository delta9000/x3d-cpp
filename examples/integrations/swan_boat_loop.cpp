// Fit a looping pond animation to two recorded headings of a swan pedal boat.
#include "DisMath.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <variant>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
int main() {
  constexpr auto pond = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform DEF="Swan" networkMode="networkWriter" writeInterval="2"
      deadReckoning="7" rotation="0 1 0 2.35619449" linearVelocity="1.5 0 0"/>
  </Scene></X3D>)";
  auto log = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = log;
  auto ride = sdk::RuntimeSession::create(
      sdk::parseDocument(pond, sdk::Encoding::XML), options);
  ride->tick(0);
  // The short turn from +135 to -135 degrees crosses the yaw discontinuity.
  if (ride->context().writeField(
          ride->scene().defs.at("Swan").get(), "rotation",
          x3d::core::SFRotation{0, 1, 0, -2.35619449f}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  ride->tick(1);
  if (log->sent({}).size() != 2)
    return 2;
  ride->tick(2);
  const auto &tape = log->sent({});
  const auto &initial = std::get<dis::EntityStatePdu>(tape.at(1).body);
  const auto &boat = std::get<dis::EntityStatePdu>(tape.at(2).body);
  if (initial.angularVelocity.z != 0 || boat.angularVelocity.z <= 0)
    return 3;
  const double period = 2 * std::numbers::pi / boat.angularVelocity.z;
  const auto opposite = dis::deadReckon(boat, period / 2).location;
  const auto home = dis::deadReckon(boat, period).location;
  const double span = std::hypot(opposite.x, opposite.y);
  std::cout << "Swan loop " << period << " s, diameter " << span
            << " m, closing error " << std::hypot(home.x, home.y) << " m\n";
  return !(std::abs(period - 8) < 1e-4 &&
           std::abs(span - 12 / std::numbers::pi) < 1e-5 &&
           std::hypot(home.x, home.y) < 1e-6);
}
