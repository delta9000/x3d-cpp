// Date two samples from a synthetic core. The oldest annual layers are
// thinner than the spacing of single-precision coordinates at 2.5 km.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iomanip>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto core = R"(<X3D profile="Interchange" version="4.0">
  <head><unit category="length" name="millimetre" conversionFactor="0.001"/></head>
  <Scene><Shape>
    <MetadataSet containerField="metadata" name="stratigraphy">
      <MetadataDouble DEF="Depth" containerField="value" name="depth_mm"
        value="0 50000 1000000 2500000 2500000.05 2500000.2"/>
      <MetadataDouble DEF="Age" containerField="value" name="years_before_present"
        value="0 250 10000 100000 100001 100004"/>
    </MetadataSet>
    <PointSet><Coordinate DEF="Marks"
      point="0 0 0  0 -50000 0  0 -1000000 0  0 -2500000 0
             0 -2500000.05 0  0 -2500000.2 0"/></PointSet>
  </Shape></Scene>
</X3D>)";
} // namespace

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(core, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto column = [&](const char *name) {
    return sdk::readField<std::vector<double>>(*defs.at(name), "value").value();
  };
  auto depth = column("Depth");
  const auto age = column("Age");
  const auto marks =
      sdk::readField<x3d::core::MFVec3f>(*defs.at("Marks"), "point").value();
  const auto &unit = session->document().head.units.at(0);
  if (depth.size() != 6 || age.size() != depth.size() ||
      marks.size() != depth.size() || unit.category != "length" ||
      unit.name != "millimetre")
    throw std::runtime_error("incomplete core calibration");

  // Coordinate.point is already in metres. Only the depth metadata
  // needs the conversion. Keep the chronology in years.
  for (std::size_t i = 0; i < depth.size(); ++i) {
    depth[i] *= unit.conversionFactor;
    if (!(std::abs(depth[i] + marks[i].y) < 0.0002 && std::isfinite(age[i])) ||
        (i && (depth[i] <= depth[i - 1] || age[i] <= age[i - 1])))
      throw std::runtime_error("misaligned or reversed core layers");
  }
  const auto date = [&](double metres) -> std::optional<double> {
    if (!(metres >= depth.front() && metres <= depth.back()))
      return std::nullopt;
    const auto next = std::lower_bound(depth.begin(), depth.end(), metres);
    const std::size_t i = next - depth.begin();
    if (i == 0)
      return age.front();
    const auto t = (metres - depth[i - 1]) / (depth[i] - depth[i - 1]);
    return std::lerp(age[i - 1], age[i], t);
  };

  // The shallow sample bisects 250 years. The deep one lies halfway
  // through a three-year interval just 150 micrometres thick.
  const double shallow = date(25).value(), deep = date(2500.000125).value();
  const double layer = (depth[4] - depth[3]) * 1e6;
  std::cout << std::fixed << std::setprecision(2) << "25 m: " << shallow
            << " yr BP, 2500.000125 m: " << deep
            << " yr BP\nDeep layer: " << layer
            << " um, plotted separation: " << (marks[3].y - marks[4].y) * 1e6
            << " um\n";
  if (!(std::abs(shallow - 125) < 1e-6 && std::abs(deep - 100002.5) < 1e-6 &&
        std::abs(layer - 50) < 1e-5) ||
      date(2500.0003) || date(-1))
    throw std::runtime_error("core dating or extrapolation check failed");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Ice core dating failed: " << e.what() << '\n';
  return 1;
}
