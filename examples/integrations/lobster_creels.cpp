// Size a taut groundline between three creels on a sloping seabed.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  const std::string chart = R"(<X3D profile="Full" version="4.0"><Scene>
    <Inline url='"active.x3d"'/></Scene></X3D>)";
  const std::string line = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="0 -3 0"><Inline url='"pot.x3dv"'/></Transform>
    <Transform translation="4 -6 0"><Inline url='"./pot.x3dv"'/></Transform>
    <Transform translation="4 -6 12"><Inline url='"parts/../pot.x3dv"'/></Transform>
  </Scene></X3D>)";
  const std::string pot = R"(#X3D V4.0 utf8
PROFILE Interchange
Shape { geometry Box { size 1 0.5 0.5 } }
)";
  int pots = 0;
  const auto loaders = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (kind == sdk::AssetKind::Inline &&
            url == "memory://fleet/active.x3d")
          return sdk::AssetResult::makeReady({line.begin(), line.end()},
                                             "memory://fleet/set3/line.x3d");
        if (kind != sdk::AssetKind::Inline ||
            url != "memory://fleet/set3/pot.x3dv")
          return sdk::AssetResult::makeFailed();
        ++pots;
        return sdk::AssetResult::makeReady({pot.begin(), pot.end()});
      });
  sdk::ParseLimits limits;
  auto load = [&](std::size_t count) {
    limits.maxInlineLoads = count;
    return sdk::loadDocument(chart, sdk::Encoding::XML, "memory://fleet",
                             loaders.proto, loaders.inlineScene, limits);
  };
  if (load(3).status != sdk::LoadResult::Status::LimitExceeded)
    return 1;
  pots = 0;
  auto batch = load(4);
  if (!batch || batch.document.parseStats.inlineLoads != 4 || pots != 1)
    return 1;
  auto s = sdk::RuntimeSession::create(std::move(batch.document));
  const auto ids = s->fullSnapshot().added;
  if (ids.size() != 3)
    return 1;
  const auto centre = [&](auto id) {
    return s->extractor().item(id).worldTransform.transformPoint({0, 0, 0});
  };
  double length = 0;
  for (std::size_t i = 1; i < ids.size(); ++i) {
    const auto a = centre(ids[i - 1]), b = centre(ids[i]);
    length += std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
  }
  std::cout << ids.size() << " creels, " << pots << " pot model read, "
            << length << " m groundline\n";
  return std::abs(length - 17) < 1e-5 ? 0 : 1;
}
