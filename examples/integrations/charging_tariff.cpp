// Bill three charging sessions from a table indexed by charging tier,
// district and half-day. Only the time axis should cycle.
#include "Texture3D.hpp"
#include "TextureExtract.hpp"
#include "x3d/nodes/ComposedTexture3D.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto doc = sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene><Shape><Appearance>
<ComposedTexture3D DEF="Rates" description="Fast charging" repeatS="false" repeatT="false" repeatR="false">
 <MetadataInteger containerField="metadata" name="sessionKWh" reference="urn:plug:meter" value="2 1 3"/>
 <TextureProperties boundaryModeS="CLAMP_TO_EDGE" boundaryModeT="CLAMP_TO_EDGE" boundaryModeR="REPEAT"/>
 <PixelTexture image="2 2 1 10 15 12 17"/>
 <PixelTexture image="2 2 1 20 35 22 37"/>
</ComposedTexture3D></Appearance><Box/></Shape></Scene></X3D>)",
      sdk::Encoding::XML);
  auto node = doc.scene.defs.at("Rates");
  auto &table = dynamic_cast<x3d::nodes::ComposedTexture3D &>(*node);
  auto sessions =
      sdk::readField<x3d::core::MFInt32>(*table.getMetadata(), "value").value();
  auto ref = ex::matsys::refOf(node, ex::TextureRef::Slot::BaseColor);
  auto grid = ex::volumeOf(ref).value();
  if (table.getRepeatR() || table.getRepeatS() || table.getRepeatT() ||
      !ref.repeatR || ref.repeatS || ref.repeatT)
    return 1;
  auto cents = [&](int hour) {
    // The upper tier starts at S=.5. Use nearest sampling for tariff steps.
    return std::lround(255 * ex::sampleVolume(grid, .75f, .25f, hour / 24.f,
                                              ref.repeatS, ref.repeatT,
                                              ref.repeatR, false)[0]);
  };
  long bill = cents(11) * sessions.at(0) + cents(12) * sessions.at(1) +
              cents(24) * sessions.at(2);
  std::cout << table.getDescription() << " total " << bill << " cents\n";
  return !(bill == 110 && cents(24) == 15 && cents(-1) == 35);
}
