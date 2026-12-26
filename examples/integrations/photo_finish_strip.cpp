// Retain one requested still on a virtual dog agility finish line display.
// A disabled camera must keep the pending request until the gate opens.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  auto race = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><RenderedTexture DEF="Finish" enabled="false" update="NEXT_FRAME_ONLY"
      singleFrame="true" width="160" height="64" colorDepth="3">
      <MetadataInteger name="tickRate" reference="urn:agility:hz" value="200" containerField="metadata"/>
      <Transform DEF="Runner"><Shape><Sphere radius=".12"/></Shape></Transform>
    </RenderedTexture></Appearance><Rectangle2D/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &defs = race->scene().defs;
  auto *camera = defs.at("Finish").get();
  const auto tag =
      sdk::readField<x3d::core::SFNode>(*camera, "metadata").value();
  int hz = sdk::readField<x3d::core::MFInt32>(*tag, "value").value().at(0);
  int exposures = 0, held = -1;
  for (int tick = 0; tick < 6; ++tick) {
    if (tick == 2 && race->context().writeField(camera, "enabled", true) !=
                         sdk::FieldWriteResult::Ok)
      return 1;
    if (race->context().writeField(
            defs.at("Runner").get(), "translation",
            x3d::core::SFVec3f{(tick - 2) * .04f, 0, 0}) !=
        sdk::FieldWriteResult::Ok)
      return 2;
    race->tick(double(tick) / hz);
    const auto frame = race->fullSnapshot();
    const auto still = race->extractor().renderedTextures().at(0);
    if (still.render) {
      ++exposures;
      for (auto id : frame.added) {
        const auto &item = race->extractor().item(id);
        if (item.renderedTexture == camera &&
            item.worldTransform.transformPoint({}).x == 0)
          held = 1000 * tick / hz;
      }
    }
    if (sdk::readField<std::string>(*camera, "update").value() !=
        (tick <= 2 ? "NEXT_FRAME_ONLY" : "NONE"))
      return 3;
  }
  std::cout << exposures << " exposure at " << held << " ms\n";
  return exposures != 1 || held != 10;
}
