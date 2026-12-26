// Compare boxed repeat lengths in an archived wallpaper book and its
// current edition. The simpler pattern omits the embossed border.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  for (bool modern : {false, true}) {
    std::string book =
        R"(<X3D profile="Immersive" version="4.1"><Scene><Inline DEF="Block" url='"relief.x3d" "flat.x3d"'>
     <MetadataFloat name="wall_height" containerField="metadata" reference="urn:decor:metres" value="2.6"/>
   </Inline></Scene></X3D>)";
    if (!modern)
      book.replace(book.find("4.1"), 3, "3.3");
    int calls = 0;
    std::size_t batch = 0;
    sdk::InlineResolver catalog =
        [&](const auto &urls, const auto &) -> std::shared_ptr<sdk::Scene> {
      if (!calls++)
        batch = urls.size();
      auto sample =
          urls.at(0) == "relief.x3d"
              ? R"(<X3D profile="Full" version="3.3"><Scene><Shape><Box size=".5 .75 .003"/></Shape></Scene></X3D>)"
              : R"(<X3D profile="Interchange" version="3.3"><Scene><Shape><Box size=".5 .5 .001"/></Shape></Scene></X3D>)";
      return std::make_shared<sdk::Scene>(
          sdk::parseDocument(sample, sdk::Encoding::XML).scene);
    };
    auto doc = sdk::parseDocument(book, sdk::Encoding::XML, "", {}, catalog);
    bool mismatch = false;
    for (const auto &w : doc.inlineWarnings)
      mismatch |= w.kind == sdk::InlineWarning::Kind::CapabilityMismatch &&
                  w.resource.url == "relief.x3d";
    if (mismatch != modern || calls != (modern ? 2 : 1) ||
        batch != (modern ? 1u : 2u))
      return 1;
    auto tag =
        sdk::readField<SFNode>(*doc.scene.defs.at("Block"), "metadata").value();
    if (sdk::readField<std::string>(*tag, "reference") != "urn:decor:metres")
      return 2;
    auto height = sdk::readField<MFFloat>(*tag, "value").value().at(0);
    auto s = sdk::RuntimeSession::create(std::move(doc));
    if (s->fullSnapshot().added.size() != 1)
      return 3;
    auto repeat = s->extractor().sceneWorldBounds().size().y;
    auto drops = std::ceil(height / repeat);
    std::cout << "Resolver calls " << calls << ", " << drops << " repeats of "
              << repeat << " m\n";
    if (drops != (modern ? 6 : 4))
      return 4;
  }
}
