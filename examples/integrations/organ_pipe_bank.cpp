// A workshop estimates ideal open-pipe fundamentals from a catalogue.
// The catalogue's showroom positions have no bearing on the chest layout.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto chest = R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform translation="0 .5 0"><Shape>
      <InlineGeometry DEF="Bass" url='"pipes.x3d#Retired" "pipes.x3d#Long"'/>
    </Shape></Transform>
    <Transform translation=".2 .25 0"><Shape>
      <InlineGeometry url='"pipes.x3d#Short"'/>
    </Shape></Transform>
  </Scene></X3D>)";
  const std::string pipes = R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform translation="0 12 0">
      <Shape><Cylinder DEF="Short" height=".5" radius=".025" bottom="false" top="false"/></Shape>
      <Shape><Cylinder DEF="Long" height="1" radius=".05" bottom="false" top="false"/></Shape>
    </Transform>
  </Scene></X3D>)";
  int catalogues = 0;
  auto assets = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (url != "pipes.x3d" || kind != sdk::AssetKind::Inline)
          return sdk::AssetResult::makeFailed();
        ++catalogues;
        return sdk::AssetResult::makeReady({pipes.begin(), pipes.end()});
      });
  auto doc = sdk::parseDocument(chest, sdk::Encoding::XML, "", assets.proto,
                                assets.inlineScene);
  bool skipped = false;
  for (const auto &w : doc.inlineWarnings)
    if (w.inlineDEF == "Bass" &&
        w.resource.reason == sdk::ResourceDiagnostic::Reason::Malformed)
      skipped = true;
  auto s = sdk::RuntimeSession::create(std::move(doc));
  std::vector<double> frequencies;
  auto &feed = s->extractor();
  for (auto id : s->fullSnapshot().added) {
    const auto b =
        feed.localBounds(id).transformed(feed.item(id).worldTransform);
    if (b.empty ||
        !(b.size().y > 0 && std::abs(b.center().y - b.size().y / 2) < 1e-5))
      return 1;
    frequencies.push_back(340. / (2 * b.size().y));
  }
  if (!skipped || catalogues != 1 || frequencies.size() != 2)
    return 1;
  std::cout << "After fallback, fundamentals " << frequencies[0] << " Hz and "
            << frequencies[1] << " Hz\n";
  return frequencies[0] == 170 && frequencies[1] == 340 ? 0 : 1;
}
