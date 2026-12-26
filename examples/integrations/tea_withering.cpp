// Each replay second is one hour in a withering trough. Freeze the last
// surveyed volume at the end of a four-hour trial.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto bench = R"(<X3D profile="Full" version="4.0"><Scene>
    <Inline url='"bed.x3d"' autoRefresh="2" autoRefreshTimeLimit="4"/>
  </Scene></X3D>)";
  const std::array depths{.25, .20, .15, .10};
  std::size_t sample = 0;
  std::uint64_t lastRefresh = 0;
  auto assets = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (url != "bed.x3d" || kind != sdk::AssetKind::Inline)
          return sdk::AssetResult::makeFailed();
        const auto stamp = x3d::runtime::extract::RefreshScope::current();
        if (stamp > lastRefresh) {
          ++sample;
          lastRefresh = stamp;
        }
        const auto xml = R"(<X3D profile="Interchange" version="4.0"><Scene>
          <Shape><Box size="4 )" +
                         std::to_string(depths.at(sample)) + R"( 1.5"/></Shape>
        </Scene></X3D>)";
        return sdk::AssetResult::makeReady({xml.begin(), xml.end()});
      });
  sdk::SessionOptions options;
  options.inlineResolver = assets.inlineScene;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(bench, sdk::Encoding::XML, "", assets.proto,
                         assets.inlineScene),
      options);
  const std::array expected{1500, 1500, 1200, 1200, 900, 900, 900};
  for (std::size_t hour = 0; hour < expected.size(); ++hour) {
    s->tick(static_cast<double>(hour));
    if (s->fullSnapshot().added.size() != 1)
      return 1;
    const auto size = s->extractor().sceneWorldBounds().size();
    const double litres = size.x * size.y * size.z * 1000.;
    std::cout << hour << " h, sample " << sample << ", " << litres << " L\n";
    if (!(std::abs(litres - expected[hour]) < .01))
      return 1;
  }
  return sample == 2 ? 0 : 1;
}
