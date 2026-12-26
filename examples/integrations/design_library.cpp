// A furniture configurator can ship the old worktop if the new release
// is unavailable. A pending release must not trigger a silent downgrade.
#include "AssetDocumentResolvers.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
namespace {
constexpr auto order = R"(<X3D profile="Full" version="4.0"><Scene>
  <ExternProtoDeclare name="Worktop" url='"v2.x3d#Top" "v1.x3d#Top"'/>
  <ProtoInstance name="Worktop"/>
</Scene></X3D>)";

std::string kit(int width) {
  // The catalog uses centimetres. #Top must skip the first declaration.
  return R"(<X3D profile="Full" version="4.0">
  <head><unit category="length" name="centimetre" conversionFactor="0.01"/></head>
  <Scene>
    <ProtoDeclare name="Leg"><ProtoBody><Shape><Box size="6 75 6"/></Shape></ProtoBody></ProtoDeclare>
    <ProtoDeclare name="Top"><ProtoBody><Shape><Box size=")" +
         std::to_string(width) +
         R"( 4 80"/></Shape></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
}
} // namespace

int main() try {
  auto release = sdk::AssetStatus::Pending;
  int legacyReads = 0;
  const auto loaders = x3d::codec::assetResolversFrom(
      [&](const std::string &url, sdk::AssetKind kind) {
        if (kind != sdk::AssetKind::ExternProto)
          throw std::runtime_error("unexpected resource type");
        const bool legacy = url == "memory://kits/v1.x3d";
        if (legacy)
          ++legacyReads;
        else if (url != "memory://kits/v2.x3d")
          throw std::runtime_error("unexpected library URL " + url);
        else if (release == sdk::AssetStatus::Pending)
          return sdk::AssetResult::makePending();
        else if (release == sdk::AssetStatus::Failed)
          return sdk::AssetResult::makeFailed();
        const auto bytes = kit(legacy ? 150 : 180);
        return sdk::AssetResult::makeReady({bytes.begin(), bytes.end()});
      });
  const auto load = [&] {
    return sdk::loadDocument(order, sdk::Encoding::XML, "memory://kits",
                             loaders.proto, loaders.inlineScene);
  };
  auto waiting = load();
  if (waiting.status != sdk::LoadResult::Status::Pending || legacyReads != 0)
    throw std::runtime_error("pending update did not block fallback");

  // Reparse the order for each independent availability decision.
  for (auto state : {sdk::AssetStatus::Ready, sdk::AssetStatus::Failed}) {
    release = state;
    auto result = load();
    if (!result)
      throw std::runtime_error(result.message);
    auto session = sdk::RuntimeSession::create(std::move(result.document));
    if (session->fullSnapshot().added.size() != 1)
      throw std::runtime_error("missing worktop");
    const auto size = session->extractor().sceneWorldBounds().size();
    const bool latest = state == sdk::AssetStatus::Ready;
    std::cout << (latest ? "v2" : "v1 fallback") << "  surface "
              << size.x * size.z << " m^2  legacy reads " << legacyReads
              << '\n';
    if (!(std::abs(size.x * size.z - (latest ? 1.44 : 1.20)) < 1e-5 &&
          std::abs(size.y - 0.04) < 1e-5 && legacyReads == (latest ? 0 : 1)))
      throw std::runtime_error("wrong revision, fragment or unit conversion");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Worktop selection failed: " << error.what() << '\n';
  return 1;
}
