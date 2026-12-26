// A candle maker adjusts the period of a triangular dip while the wick is
// submerged in the model wax bath. Track how deep the tip actually goes.
#include "x3d/sdk.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto shop = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <TimeSensor DEF="Cam" cycleInterval="8" loop="true"/>
      <PositionInterpolator DEF="Stroke" key="0 .5 1" keyValue="0 0 0  0 -.08 0  0 0 0"/>
      <Transform DEF="Wick"/>
      <ROUTE fromNode="Cam" fromField="fraction_changed" toNode="Stroke" toField="set_fraction"/>
      <ROUTE fromNode="Stroke" fromField="value_changed" toNode="Wick" toField="set_translation"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &ctx = shop->context();
  const auto cam = shop->scene().defs.at("Cam"),
             wick = shop->scene().defs.at("Wick");
  auto check = [&](double now, double depth, int dips) {
    shop->tick(now);
    const double mm = -1000. * ctx.worldOf(wick.get()).transformPoint({}).y;
    const auto count = sdk::readField<std::int32_t>(*cam, "cycleCount").value();
    std::cout << now << " s, depth " << mm << " mm, " << count
              << " completed dips\n";
    return std::abs(mm - depth) < .001 && count == dips;
  };
  auto period = [&](double seconds) {
    return ctx.writeField(cam.get(), "cycleInterval", seconds) ==
           sdk::FieldWriteResult::Ok;
  };
  // Slow from 20 to 10 mm/s without retracting the wick.
  if (!check(0, 0, 0) || !check(3, 60, 0) || !period(16) || !check(4, 70, 0) ||
      !check(5, 80, 0))
    return 1;
  // At half phase the rescaled cycle has already spent eight seconds.
  // A four second period now truncates the dip and starts another one.
  if (!period(4) || !check(6, 40, 1) ||
      sdk::readField<double>(*cam, "cycleCompleteTime").value() != 5 ||
      !check(7, 80, 1) || !check(9, 0, 2))
    return 1;
}
