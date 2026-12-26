// A pub's specials board uses a private chalk shader package. Budget
// cache traffic from refresh notifications even on an unsupported renderer.
#include "UrlRefreshSystem.hpp"
#include "x3d/sdk.hpp"

#include <any>
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  auto board = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance>
      <PackagedShader DEF="Menu" description="Lunch menu" language="GLSL"
          url='"chalk.pkg"' load="false" autoRefresh="3" autoRefreshTimeLimit="9">
        <MetadataInteger name="lineKiB" containerField="metadata" reference="urn:pub:cache" value="7"/>
        <field name="lines" accessType="initializeOnly" type="SFInt32" value="6"/>
      </PackagedShader>
    </Appearance><Rectangle2D/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto menu = board->scene().defs.at("Menu");
  auto meta = sdk::readField<x3d::core::SFNode>(*menu, "metadata").value();
  auto &ctx = board->context();
  auto clock = ctx.findSystem<x3d::runtime::UrlRefreshSystem>();
  if (!clock || !meta)
    return 1;
  auto refreshes = [&](double now) {
    board->tick(now);
    return clock->generation(menu.get());
  };
  if (refreshes(0) || refreshes(12) ||
      ctx.writeField(menu.get(), "load", true) != sdk::FieldWriteResult::Ok)
    return 2;
  // The board sleeps through two intervals. Only one update is due on wake.
  if (refreshes(13) || refreshes(19) != 1 || refreshes(22) != 2 ||
      refreshes(25) != 2)
    return 3;
  const auto id = board->fullSnapshot().added.at(0);
  if (board->extractor().item(id).shaderProgram ||
      sdk::readField<bool>(*menu, "isSelected").value())
    return 4;
  const auto lineSize =
      sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
  const auto lines = std::any_cast<x3d::core::SFInt32>(
      ctx.authorFields().getValue(*menu, "lines"));
  const auto budget = lines * lineSize * (1 + clock->generation(menu.get()));
  std::cout << sdk::readField<std::string>(*menu, "description").value()
            << " cache budget " << budget << " KiB\n";
  return budget != 126;
}
