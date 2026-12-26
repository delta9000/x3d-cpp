// Partition a server room expansion across two cooling zones at world X = 0.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto room = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform translation="-1.2 0 0">
      <CADAssembly DEF="Rack" name="Compute cabinet" visible="true"
                   bboxDisplay="true" bboxCenter=".3 1 0" bboxSize=".6 2 1.2">
        <MetadataInteger name="heat_W" reference="urn:facilities:design" value="2800" containerField="metadata"/>
        <CADPart translation=".3 1 0"><CADFace><Shape containerField="shape">
          <Box size=".58 2 1.1"/></Shape></CADFace></CADPart>
      </CADAssembly>
    </Transform>
    <Transform translation="-.6 0 0"><CADAssembly USE="Rack"/></Transform>
    <CADAssembly name="Reserved cabinet" visible="false"
                 bboxDisplay="true" bboxCenter=".3 1 0" bboxSize=".6 2 1.2">
      <MetadataInteger name="heat_W" reference="urn:facilities:design" value="3100" containerField="metadata"/>
      <CADPart translation=".3 1 0"><CADFace><Shape containerField="shape">
        <Box size=".58 2 1.1"/></Shape></CADFace></CADPart>
    </CADAssembly>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto online = room->fullSnapshot().added.size();
  std::array<int, 2> watts{};
  int planned = 0;
  for (const auto &bay : room->extractor().boundingBoxDisplays()) {
    const auto label =
        sdk::readField<x3d::core::SFNode>(*bay.node, "metadata").value();
    const int heat =
        sdk::readField<x3d::core::MFInt32>(*label, "value").value().at(0);
    const float x = bay.world.transformPoint(bay.center).x;
    if (std::abs(x) + 1e-5f < bay.size.x / 2)
      return 1;
    planned += heat;
    if (sdk::readField<bool>(*bay.node, "visible").value())
      watts[x >= 0] += heat;
  }
  std::cout << online << " cabinets online, west " << watts[0] << " W, east "
            << watts[1] << " W, build-out " << planned << " W\n";
  return !(online == 2 && watts[0] == 5600 && watts[1] == 0 && planned == 8700);
}
