// A timber merchant labels explicitly cut dowels for the saw bench.
// A cut can match the stock length. Preserve that instruction on export.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  auto order = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <ProtoDeclare name="Dowel">
      <ProtoInterface>
        <field name="length" type="SFFloat" accessType="initializeOnly" value="1"/>
      </ProtoInterface>
      <ProtoBody><Cylinder radius=".01">
        <IS><connect nodeField="height" protoField="length"/></IS>
        <MetadataInteger containerField="metadata" name="kerf" reference="urn:dowels:mm" value="3"/>
      </Cylinder></ProtoBody>
    </ProtoDeclare>
    <Shape><ProtoInstance DEF="Stock" name="Dowel" containerField="geometry"/></Shape>
    <Shape><ProtoInstance DEF="Matched" name="Dowel" containerField="geometry">
      <fieldValue name="length" value="1"/>
    </ProtoInstance></Shape>
    <Shape><ProtoInstance DEF="Short" name="Dowel" containerField="geometry">
      <fieldValue name="length" value=".75"/>
    </ProtoInstance></Shape>
  </Scene></X3D>)",
                                  sdk::Encoding::XML);
  const auto copy = sdk::parseDocument(sdk::VrmlWriter{}.writeDocument(order),
                                       sdk::Encoding::ClassicVRML);
  int cuts = 0, waste = 0;
  float custom = 0, stock = 0;
  for (const std::string id : {"Stock", "Matched", "Short"}) {
    auto rod = copy.scene.defs.at(id);
    const auto &source = copy.scene.expandedSources.at(rod.get());
    if (source.name != "Dowel" || rod->nodeTypeName() != "Cylinder")
      return 1;
    auto metres = sdk::readField<float>(*rod, "height").value();
    if (source.fieldValues.empty()) {
      if (id != "Stock")
        return 2;
      stock += metres;
    } else {
      if (source.fieldValues.size() != 1 ||
          source.fieldValues[0].name != "length")
        return 3;
      const auto kerf =
          sdk::readField<x3d::core::SFNode>(*rod, "metadata").value();
      if (!kerf)
        return 4;
      waste += sdk::readField<x3d::core::MFInt32>(*kerf, "value").value().at(0);
      ++cuts;
      custom += metres;
    }
  }
  std::cout << cuts << " saw cuts for " << custom << " m plus " << stock
            << " m from stock, " << waste << " mm kerf\n";
  return waste != 6 || cuts != 2 || custom != 1.75f || stock != 1;
}
