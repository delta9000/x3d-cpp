// Size a kiosk's scratch buffer for the rows of a postcard collage.
// The printer accepts RGB or grayscale rows, each aligned to 64 bytes.
#include "x3d/sdk.hpp"
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto booth = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance>
      <RenderedTexture DEF="Proof" description="postcard proof" width="320" height="180"
         colorDepth="3" dimensions="257 128 1">
        <MetadataInteger containerField="metadata" name="rowAlignment" reference="urn:kiosk:bytes" value="64"/>
        <Background skyColor=".4 .4 .4"/>
      </RenderedTexture>
    </Appearance><Rectangle2D/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto panel = booth->fullSnapshot().added.at(0);
  auto &feed = booth->extractor();
  auto *proof = booth->scene().defs.at("Proof").get();
  const auto meta =
      sdk::readField<x3d::core::SFNode>(*proof, "metadata").value();
  const int alignment =
      sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
  for (int pass = 0; pass < 2; ++pass) {
    if (pass && booth->context().writeField(proof, "dimensions",
                                            x3d::core::MFInt32{128, 128, 4}) !=
                    sdk::FieldWriteResult::Ok)
      return 1;
    booth->tick(pass);
    booth->delta();
    const auto target = feed.renderedTextures().at(0);
    const auto &ref = feed.item(panel).material.textures.at(0).rendered;
    if (!target.render || target.node != ref.node || ref.width != 320 ||
        ref.height != 180)
      return 2;
    int row = target.width * target.colorDepth;
    int bytes = ((row + alignment - 1) / alignment) * alignment * target.height;
    std::cout << sdk::readField<x3d::core::SFString>(*target.node,
                                                     "description")
                     .value()
              << " needs " << bytes << " bytes for " << target.width << " by "
              << target.height << "\n";
    // Resetting the triple to its exact default restores the separate fields.
    if (bytes != (pass ? 172800 : 40960) || target.colorDepth != (pass ? 3 : 1))
      return 3;
  }
}
