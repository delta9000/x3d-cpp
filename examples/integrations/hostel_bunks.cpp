// A youth hostel's mezzanine links back to its own room plan. Admit
// reservations only for distinct berths in the corrected layout.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <set>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto booking = R"(<X3D profile="Full" version="4.0"><Scene>
    <Inline DEF="Room" url='"room.x3d"'/>
  </Scene></X3D>)";
  const std::string room = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape DEF="Bed"><Box size="1 .25 2"/></Shape>
    <Transform translation="2 0 0"><Shape USE="Bed"/></Transform>
    <Transform translation="0 1.5 0">
      <Inline DEF="Loft" url='"old/../room.x3d"'/>
    </Transform>
  </Scene></X3D>)";
  const std::string loft = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Box size="1 .25 2"/></Shape>
  </Scene></X3D>)";
  int requests = 0;
  auto assets = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        ++requests;
        if (kind != sdk::AssetKind::Inline ||
            (url != "inn/room.x3d" && url != "inn/single.x3d"))
          return sdk::AssetResult::makeFailed();
        const auto &xml = url == "inn/room.x3d" ? room : loft;
        return sdk::AssetResult::makeReady({xml.begin(), xml.end()});
      });
  sdk::SessionOptions opts;
  opts.baseUrl = "inn";
  opts.inlineResolver = assets.inlineScene;
  auto doc = sdk::parseDocument(booking, sdk::Encoding::XML, "inn",
                                assets.proto, assets.inlineScene);
  bool cycle = false;
  for (const auto &warning : doc.inlineWarnings)
    if (warning.resource.reason == sdk::ResourceDiagnostic::Reason::Cycle &&
        warning.resource.url == "inn/room.x3d")
      cycle = true;
  auto s = sdk::RuntimeSession::create(std::move(doc), opts);
  s->tick(0);
  const auto ground = s->fullSnapshot().added.size();
  if (!cycle || ground != 2 || requests != 1)
    return 1;
  std::string error;
  auto *upper = s->findByPath(sdk::parseNodePath("Room::Loft", error).value());
  if (!upper || s->context().writeField(upper, "url",
                                        x3d::core::MFString{"single.x3d"}) !=
                    sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  std::set<std::pair<float, float>> berths;
  for (auto id : s->fullSnapshot().added) {
    auto p = s->extractor().item(id).worldTransform.transformPoint({0, 0, 0});
    if (!berths.emplace(p.x, p.y).second)
      return 1;
  }
  std::cout << ground << " lower beds, " << berths.size()
            << " usable beds after repair in " << requests << " requests\n";
  return berths.size() == 3 && berths.contains({0, 1.5f}) && requests == 2 ? 0
                                                                           : 1;
}
