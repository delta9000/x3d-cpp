// Verify the height of a water tower on a 1:200 town model and in a supplier's
// standalone file.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto town = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform scale=".005 .005 .005" translation="1 .04 0">
      <Group DEF="Tower" bboxCenter="0 12 0" bboxSize="6 24 6" bboxDisplay="true">
        <MetadataInteger name="model_denominator" reference="urn:town:plan" value="200" containerField="metadata"/>
        <Transform translation="0 9 0"><Shape><Cylinder radius="1" height="18"/></Shape></Transform>
        <Transform translation="0 21 0"><Shape><Cylinder radius="3" height="6"/></Shape></Transform>
      </Group>
    </Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  if (town->fullSnapshot().added.size() != 2)
    return 1;
  const auto base = town->extractor().sceneWorldBounds();
  const auto text =
      town->writeScene(sdk::Encoding::JSON, town->scene().defs.at("Tower"));
  auto part = sdk::RuntimeSession::create(
      sdk::parseDocument(text, sdk::Encoding::JSON));
  if (part->fullSnapshot().added.size() != 2)
    return 2;
  const auto local = part->extractor().sceneWorldBounds();
  const auto drawing = part->extractor().boundingBoxDisplays().at(0);
  auto metadata =
      sdk::readField<x3d::core::SFNode>(*drawing.node, "metadata").value();
  const auto divisor =
      sdk::readField<x3d::core::MFInt32>(*metadata, "value").value().at(0);
  // The local drawing includes its scale note, but its parent transform is
  // outside the export.
  const auto modelTop =
      base.min.y + (drawing.center.y + drawing.size.y / 2) / divisor;
  std::cout << "Standalone tower " << local.max.y << " m, model height "
            << base.size().y * 1000 << " mm, roof elevation " << modelTop * 1000
            << " mm\n";
  return !(std::abs(local.max.y - 24) < 1e-5 && std::abs(local.min.y) < 1e-5 &&
           std::abs(base.size().y - .12) < 1e-5 &&
           std::abs(modelTop - .16) < 1e-5 &&
           std::abs(modelTop - base.max.y) < 1e-5);
}
