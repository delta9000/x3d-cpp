// Allocate compost to a spare bay. The yard overview stores mean depth
// in metres, while each detailed survey records a 2 m square in cm.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions options;
  options.baseUrl = "memory://yard";
  options.inlineResolver =
      x3d::codec::assetResolversFrom([](const std::string &url,
                                        sdk::AssetKind kind) {
        if (kind != sdk::AssetKind::Inline)
          return sdk::AssetResult::makeFailed();
        const bool mean = url.ends_with("mean.x3d");
        std::string head, size = "4 3 4", center = "0 1.5 0";
        if (!mean) {
          constexpr std::array heights{100, 100, 300, 700};
          const int i = url.at(url.size() - 5) - '1';
          const int h = heights.at(i);
          head = "<head><unit category='length' name='cm' "
                 "conversionFactor='0.01'/></head>";
          center = std::string(i % 2 ? "100 " : "-100 ") +
                   std::to_string(h / 2) + (i < 2 ? " -100" : " 100");
          size = "200 " + std::to_string(h) + " 200";
        }
        const auto tile = "<X3D profile='Full' version='4.0'>" + head +
                          "<Scene><Transform translation='" + center +
                          "'><Shape><Box size='" + size +
                          "'/></Shape></Transform></Scene></X3D>";
        return sdk::AssetResult::makeReady({tile.begin(), tile.end()});
      }).inlineScene;
  auto yard = sdk::RuntimeSession::create(
      sdk::parseDocument(
          R"(<X3D profile="Full" version="4.0"><Scene>
      <Viewpoint DEF="Survey" position="0 0 30"/>
      <GeoLOD geoSystem='"GC"' range="20" rootUrl='"mean.x3d"'
          child1Url='"bay1.x3d"' child2Url='"bay2.x3d"'
          child3Url='"bay3.x3d"' child4Url='"bay4.x3d"'/>
    </Scene></X3D>)",
          sdk::Encoding::XML),
      std::move(options));
  int t = 0;
  for (float distance : {30.f, 10.f, 30.f}) {
    if (yard->context().writeField(
            yard->scene().defs.at("Survey").get(), "position",
            x3d::core::SFVec3f{0, 0, distance}) != sdk::FieldWriteResult::Ok)
      return 1;
    yard->tick(++t);
    yard->tick(++t);
    const auto frame = yard->fullSnapshot();
    auto &feed = yard->extractor();
    double total = 0, excess = 0;
    for (auto id : frame.added) {
      const auto box =
          feed.localBounds(id).transformed(feed.item(id).worldTransform);
      const auto area = box.size().x * box.size().z;
      total += area * box.size().y;
      excess += area * std::max(0.f, box.max.y - 4);
    }
    std::cout << frame.added.size() << " survey blocks, " << total
              << " m^3 total, " << excess << " m^3 above 4 m\n";
    const bool detail = distance < 20;
    if (frame.added.size() != (detail ? 4u : 1u) ||
        !(std::abs(total - 48) < .001 &&
          std::abs(excess - (detail ? 12 : 0)) < .001))
      return 1;
  }
}
