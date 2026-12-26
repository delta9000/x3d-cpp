// Hold a hangar assignment while the glider's wing plan is outstanding.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto hangar = R"(<X3D profile="Full" version="4.0"><Scene>
    <Inline DEF="Glider" url='"plans/frame.x3d"'/>
    <IMPORT inlineDEF="Glider" importedDEF="Span" AS="Wings"/>
  </Scene></X3D>)";
  const std::string frame = R"(<X3D profile="Full" version="4.0"><Scene>
    <ExternProtoDeclare name="Wing" url='"parts.x3d#Wide"'/>
    <Shape><Box size="1 1 8"/></Shape>
    <ProtoInstance name="Wing" DEF="Span"/>
    <EXPORT localDEF="Span"/>
  </Scene></X3D>)";
  const std::string wing = R"(<X3D profile="Full" version="4.0"><Scene>
    <ProtoDeclare name="Wide"><ProtoBody>
      <Shape><Box size="15 .15 1"/></Shape>
    </ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  int airframes = 0;
  bool delivered = false;
  auto parts = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (kind == sdk::AssetKind::Inline && url == "plans/frame.x3d") {
          ++airframes;
          return sdk::AssetResult::makeReady({frame.begin(), frame.end()});
        }
        if (kind != sdk::AssetKind::ExternProto || url != "plans/parts.x3d")
          return sdk::AssetResult::makeFailed();
        if (!delivered)
          return sdk::AssetResult::makePending();
        return sdk::AssetResult::makeReady({wing.begin(), wing.end()});
      },
      sdk::Encoding::Unknown, {}, x3d::codec::InlineExternProtos::Defer);
  sdk::SessionOptions opts;
  opts.inlineResolver = parts.inlineScene;
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(hangar, sdk::Encoding::XML, "", parts.proto,
                         parts.inlineScene),
      opts);
  s->tick(0);
  const auto tag = s->idOf(s->scene().resolve("Wings"));
  if (!tag || s->fullSnapshot().added.size() != 1)
    return 1;
  const float door = 14;
  auto spare = [&] {
    return door - s->extractor().sceneWorldBounds().size().x;
  };
  const auto provisional = spare();
  delivered = true;
  s->tick(1);
  if (s->fullSnapshot().added.size() != 2 ||
      s->nodeById(tag) != s->scene().resolve("Wings").get())
    return 1;
  std::cout << "Door margin with fuselage only " << provisional
            << " m, complete " << spare() << " m, " << airframes
            << " frame read\n";
  return provisional == 13 && spare() == -1 && airframes == 1 ? 0 : 1;
}
