// Attach a clearance correction to the appropriate beekeeper's hive drawing.
#include "AssetDocumentResolvers.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  constexpr auto yard = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Inline DEF="North" url='"north.x3d"'/>
    <Transform translation="2 0 0"><Inline DEF="South" url='"south.x3d"'/></Transform>
  </Scene></X3D>)";
  const std::string plans = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Shape DEF="Frame"><Box size=".025 .22 .44"/></Shape>
    <Transform DEF="Frame:2" translation=".03 0 0"><Shape USE="Frame"/></Transform>
  </Scene></X3D>)";
  const auto assets = x3d::codec::assetResolversFrom(
      [&](const std::string &, sdk::AssetKind kind) {
        if (kind != sdk::AssetKind::Inline)
          return sdk::AssetResult::makeFailed();
        return sdk::AssetResult::makeReady({plans.begin(), plans.end()});
      });
  auto model = sdk::RuntimeSession::create(
      sdk::parseDocument(yard, sdk::Encoding::XML, "memory://apiary",
                         assets.proto, assets.inlineScene));
  model->tick(0);
  std::string error;
  if (sdk::parseNodePath("South::Frame:2", error) || error.empty())
    return 1;
  const auto find = [&](const char *path) {
    return model->findByPath(sdk::parseNodePath(path, error).value());
  };
  auto *south = find("South::Frame%3A2"), *north = find("North::Frame%3A2");
  if (!north || !south || north == south || find("Frame%3A2") ||
      sdk::formatNodePath(model->pathOf(south).value()) != "South::Frame%3A2")
    return 1;
  using Vec = x3d::core::SFVec3f;
  if (model->context().writeField(south, "translation", Vec{.033f, 0, 0}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  model->tick(1);
  const auto gap = [&](auto *frame) {
    auto shape = model->childNodes(frame, "children").at(0);
    auto box = model->childNodes(shape.get(), "geometry").at(0);
    return 1000 * (sdk::readField<Vec>(*frame, "translation").value().x -
                   sdk::readField<Vec>(*box, "size").value().x);
  };
  std::cout << "North gap " << gap(north) << " mm, South gap " << gap(south)
            << " mm\n";
  return !(std::abs(gap(north) - 5) < .001 && std::abs(gap(south) - 8) < .001);
}
