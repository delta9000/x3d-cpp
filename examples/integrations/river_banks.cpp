// Animate an extension of a river survey. Each pair is a left and a right
// bank fix, with x across the river and z the station distance in metres.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
void extendSurvey(bool seedBothBanks) {
  // A first-order filter with tau = 1/ln(2) halves the error each second.
  constexpr auto reach = R"(<X3D profile="Full" version="4.0"><Scene>
    <CoordinateDamper DEF="Banks" order="1" tau="1.442695041" tolerance=".01"
      initialValue="-4 0 0  4 0 0  -6 0 20  6 0 20"
      initialDestination="-4 0 0  4 0 0  -6 0 20  6 0 20"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(reach, sdk::Encoding::XML));
  const auto banks = session->scene().defs.at("Banks");
  using Points = x3d::core::MFVec3f;
  auto fixes = [&] {
    return sdk::readField<Points>(*banks, "value_changed").value();
  };
  auto send = [&](const char *field, const Points &p) {
    if (session->context().postEvent(banks.get(), field, p) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("survey update rejected");
  };

  session->tick(0);
  const auto original = fixes();
  if (original.size() != 4)
    throw std::runtime_error("expected two surveyed cross-sections");
  auto survey = original;
  survey.push_back({-5, 0, 40});
  survey.push_back({5, 0, 40});
  if (seedBothBanks) {
    // Carry both previous bank offsets to the new station before smoothing.
    auto seed = survey;
    seed[4].x = original[2].x;
    seed[5].x = original[3].x;
    send("set_value", seed);
  }
  send("set_destination", survey);
  session->tick(1);

  auto measure = [&](int time, double station, double width, double area) {
    session->tick(time);
    const auto p = fixes();
    if (p.size() != 6)
      throw std::runtime_error("missing bank pair");
    double water = 0, span = 0;
    for (std::size_t i = 0; i < p.size(); i += 2) {
      const auto a = p[i], b = p[i + 1];
      if (!(a.x < b.x && a.z == b.z) ||
          (i < 4 && (a != original[i] || b != original[i + 1])))
        throw std::runtime_error("bank order or fixed stations changed");
      const double next = b.x - a.x;
      if (i)
        water += (span + next) * (a.z - p[i - 2].z) / 2;
      span = next;
    }
    std::cout << (seedBothBanks ? "Seed both banks" : "Append directly") << ", "
              << time - 1 << " s after update, station " << p.back().z
              << " m, width " << span << " m, mapped area " << water
              << " m^2\n";
    if (!(std::abs(p.back().z - station) < 1e-5 &&
          std::abs(span - width) < 1e-5 && std::abs(water - area) < 1e-4))
      throw std::runtime_error("incorrect mapped reach");
  };

  // A longer destination repeats the last old fix (6,0,20) for both banks.
  // The first 20 m cover 200 m^2. At half response the added reach covers
  // 10*(12+5)/2 or, with both banks seeded, 20*(12+11)/2 square metres.
  if (seedBothBanks)
    measure(2, 40, 11, 430);
  else
    measure(2, 30, 5, 285);
  session->tick(14);
  measure(15, 40, 10, 420);
  if (fixes() != survey || sdk::readField<bool>(*banks, "isActive").value())
    throw std::runtime_error("survey did not settle");
}
} // namespace

int main() try {
  std::cout << std::fixed << std::setprecision(2);
  extendSurvey(false);
  extendSurvey(true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "River survey failed: " << e.what() << '\n';
  return 1;
}
