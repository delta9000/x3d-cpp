// Score the face showing on a reversible tabletop counter. Each bright pip
// credits the team of that colour. A counter balanced on edge scores nothing.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto game = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <Transform DEF="Flip"><Shape><Appearance DEF="Counter">
    <MetadataInteger containerField="metadata" name="pointsPerPip" reference="urn:game:rules" value="5"/>
    <UnlitMaterial emissiveColor="1 0 0">
      <PixelTexture DEF="Pips" containerField="emissiveTexture" image="4 2 1 255 0 255 0 0 255 0 0"/>
    </UnlitMaterial>
    <UnlitMaterial containerField="backMaterial" emissiveColor="0 0 1">
      <PixelTexture USE="Pips" containerField="emissiveTexture"/>
    </UnlitMaterial>
  </Appearance><Rectangle2D solid="false"/></Shape></Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto &defs = game->scene().defs;
  auto rules =
      sdk::readField<x3d::core::SFNode>(*defs.at("Counter"), "metadata")
          .value();
  int unit = sdk::readField<x3d::core::MFInt32>(*rules, "value").value().at(0);
  auto id = game->fullSnapshot().added.at(0);
  auto balance = [&](float angle) {
    if (game->context().writeField(defs.at("Flip").get(), "rotation",
                                   x3d::core::SFRotation{0, 1, 0, angle}) !=
        sdk::FieldWriteResult::Ok)
      return -1;
    game->tick(angle);
    game->delta();
    const auto &item = game->extractor().item(id);
    const auto &face = item.material;
    if (!face.backMaterialConstraintMet || !face.doubleSided ||
        !face.backMaterial)
      return -1;
    auto z = item.worldTransform.transformDirection({0, 0, 1}).z;
    if (std::abs(z) < 1e-5f)
      return 0;
    const auto &visible = z > 0 ? face : *face.backMaterial;
    int points = 0;
    for (auto pip : visible.textures.at(0).inlinePixels.data)
      if (pip > 127)
        points += unit;
    return visible.emissive.r > visible.emissive.b ? points : -points;
  };
  int red = balance(0), edge = balance(1.5707963f), blue = balance(3.1415927f);
  std::cout << "Red minus blue " << red << ", " << edge << ", " << blue
            << " points\n";
  return !(red == 15 && edge == 0 && blue == -15);
}
