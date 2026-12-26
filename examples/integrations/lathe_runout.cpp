// Sample a turning blank's high and low radii. A disabled inspection
// head must not fetch profiles or spend the acquisition time budget.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  constexpr auto bench = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape DEF="Blank"><InlineGeometry DEF="Probe" url='"radius.x3d"' description="Dial profile"
   load="false" solid="true" autoRefresh=".25" autoRefreshTimeLimit=".75">
   <MetadataDouble containerField="metadata" name="limit_mm" reference="urn:lathe:runout" value=".3"/>
  </InlineGeometry></Shape>
 </Scene></X3D>)";
  const std::array samples{.050, .0502, .0498, .050, .052};
  std::size_t reads = 0;
  sdk::SessionOptions options;
  options.inlineResolver = [&](const auto &urls,
                               const auto &) -> std::shared_ptr<sdk::Scene> {
    if (urls.at(0) != "radius.x3d")
      return {};
    auto profile =
        R"(<X3D profile="Full" version="4.1"><Scene><Shape><Cylinder height=".2" radius=")" +
        std::to_string(samples.at(reads++)) + R"("/></Shape></Scene></X3D>)";
    return std::make_shared<sdk::Scene>(
        sdk::parseDocument(profile, sdk::Encoding::XML).scene);
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(bench, sdk::Encoding::XML, "", {},
                         options.inlineResolver),
      options);
  auto probe = s->scene().defs.at("Probe");
  auto limit = sdk::readField<x3d::core::SFNode>(*probe, "metadata").value();
  s->tick(0);
  s->tick(2);
  if (reads || !s->fullSnapshot().added.empty())
    return 1;
  if (s->context().writeField(probe.get(), "load", true) !=
      sdk::FieldWriteResult::Ok)
    return 2;
  std::array<float, 5> radii{};
  for (std::size_t i = 0; i < radii.size(); ++i) {
    s->tick(3 + i * .25);
    auto cylinder = sdk::readField<x3d::core::SFNode>(
                        *s->scene().defs.at("Blank"), "geometry")
                        .value();
    radii.at(i) = sdk::readField<float>(*cylinder, "radius").value();
  }
  auto [low, high] = std::minmax_element(radii.begin(), radii.end());
  auto mm = 1000 * (*high - *low);
  auto maxRunout =
      sdk::readField<x3d::core::MFDouble>(*limit, "value").value().at(0);
  std::cout << reads << " profiles, runout " << mm << " mm, allowed "
            << maxRunout << " mm\n";
  return !(reads == 4 && radii[3] == radii[4] && std::abs(mm - .4) < .001 &&
           mm > maxRunout);
}
