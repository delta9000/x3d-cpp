// Estimate a row of independent solar cells crossing a sharp shadow in
// a scale model. Assume uniform output per metre of unshaded width.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;
int main() {
  auto roof =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
<Transform DEF="Row"><Shape><Box DEF="Panel" size="2 1 .1"/></Shape></Transform>
<TransformSensor DEF="Shade" description="Chimney shade" size="2 2 1" enabled="false">
 <MetadataFloat containerField="metadata" name="rating" reference="urn:array:watts" value="200"/>
 <Transform USE="Row" containerField="targetObject"/>
</TransformSensor>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto &defs = roof->scene().defs;
  auto shade = defs.at("Shade");
  auto tag = sdk::readField<x3d::core::SFNode>(*shade, "metadata").value();
  float watts = sdk::readField<x3d::core::MFFloat>(*tag, "value").value().at(0);
  float width = sdk::readField<SFVec3f>(*defs.at("Panel"), "size").value().x;
  float span = sdk::readField<SFVec3f>(*shade, "size").value().x;
  roof->tick(0);
  if (sdk::readField<bool>(*shade, "isActive").value() ||
      roof->context().writeField(shade.get(), "enabled", true) !=
          sdk::FieldWriteResult::Ok)
    return 1;
  int contacts = 0;
  for (int x = 0; x <= 3; ++x) {
    if (roof->context().postEvent(defs.at("Row").get(), "set_translation",
                                  SFVec3f{float(x), 0, 0}) !=
        sdk::FieldWriteResult::Ok)
      return 2;
    roof->tick(x + 1);
    bool hit = sdk::readField<bool>(*shade, "isActive").value();
    float blocked = 0;
    if (hit) {
      ++contacts;
      float p = sdk::readField<SFVec3f>(*shade, "position_changed").value().x;
      blocked = std::min(span / 2, p + width / 2) -
                std::max(-span / 2, p - width / 2);
    }
    float power = watts * (1 - blocked / width);
    std::cout << sdk::readField<std::string>(*shade, "description").value()
              << " at " << x << " m, contact " << hit << ", output " << power
              << " W\n";
    if (power != std::min(200, 100 * x) || hit != (x <= 2))
      return 3;
  }
  return contacts != 3;
}
