// A treasury dashboard quotes continuously compounded zero rates at one,
// three and five years. Compare a smooth chart to the desk's linear rule.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <initializer_list>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto rates = R"(<X3D profile="Full" version="4.0"><Scene>
  <ScalarInterpolator DEF="Desk" key="0 0.5 1" keyValue="-10 30 390"/>
  <SplineScalarInterpolator DEF="Chart" key="0 0.5 1" keyValue="-10 30 390"/>
</Scene></X3D>)";

struct Quote {
  int years;
  double deskBp, chartBp, value;
};
// Two-year linear rate = (-10 + 30)/2. The spline's middle tangent
// (390 - (-10))/2 contributes -1/8 of 200 bp at that midpoint.
constexpr Quote checks[] = {{1, -10, -10, 10010.01},
                            {2, 10, -15, 9980.02},
                            {3, 30, 30, 9910.40},
                            {4, 210, 235, 9194.31},
                            {5, 390, 390, 8228.35}};
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(rates, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto desk = defs.at("Desk"), chart = defs.at("Chart");
  std::cout << "years,desk_bp,chart_bp,present_usd,chart_error_usd\n"
            << std::fixed << std::setprecision(2);

  for (const auto &check : checks) {
    const float fraction = (check.years - 1) / 4.f;
    for (const auto &curve : {desk, chart})
      if (session->context().postEvent(curve.get(), "set_fraction", fraction) !=
          sdk::FieldWriteResult::Ok)
        throw std::runtime_error("maturity query rejected");
    session->tick(check.years);
    const double bp = sdk::readField<float>(*desk, "value_changed").value();
    const double smooth =
        sdk::readField<float>(*chart, "value_changed").value();

    // Redeem $10,000 at maturity. Negative rates can put value above par.
    const auto present = [&](double rateBp) {
      return 10000 * std::exp(-check.years * rateBp / 10000);
    };
    const double value = present(bp), error = present(smooth) - value;
    std::cout << check.years << ',' << bp << ',' << smooth << ',' << value
              << ',' << error << '\n';
    if (bp != check.deskBp || smooth != check.chartBp ||
        !(std::abs(value - check.value) < 0.005))
      throw std::runtime_error("rate or redemption value disagrees with quote");
    if (check.years == 2 && !(value < 10000 && present(smooth) > 10000))
      throw std::runtime_error("missed the sign reversal at two years");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Yield curve failed: " << error.what() << '\n';
  return 1;
}
