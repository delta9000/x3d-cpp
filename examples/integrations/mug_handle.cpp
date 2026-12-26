// A virtual trackball lets a buyer try a mug handle against the lip of
// a storage cubby. Cancel a pose while the pointer is still down.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
using x3d::core::SFRotation;
int main() {
  sdk::SessionOptions opts;
  opts.interaction.pointingSensors = true;
  auto shop =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene><Group>
<SphereSensor DEF="Spin" description="Turn mug" enabled="true"
 offset="0 0 1 1.570796327" autoOffset="true">
 <MetadataFloat containerField="metadata" name="reach" reference="urn:mug:mm" value="75"/>
</SphereSensor>
<Shape><Sphere radius="1"/></Shape>
</Group></Scene></X3D>)",
                                                     sdk::Encoding::XML),
                                  opts);
  auto spin = shop->scene().defs.at("Spin");
  auto tag = sdk::readField<x3d::core::SFNode>(*spin, "metadata").value();
  float radius =
      sdk::readField<x3d::core::MFFloat>(*tag, "value").value().at(0);
  auto &ctx = shop->context();
  shop->tick(0);
  ctx.setPointerPresent(true);
  ctx.setPointer({{0, 0, 3}, {0, 0, -1}});
  ctx.setPointerButton(true);
  shop->tick(1);
  ctx.setPointer({{.6f, 0, 3}, {0, 0, -1}});
  shop->tick(2);
  if (!sdk::readField<bool>(*spin, "isActive").value())
    return 1;
  // The offset puts the handle on the left. A horizontal turn then
  // carries it forward by 60 percent of its reach, past the 40 mm lip.
  auto gap = [&](const char *field) {
    auto pose = sdk::readField<SFRotation>(*spin, field).value();
    return 40 - sdk::Mat4::rotation(pose).transformDirection({0, radius, 0}).z;
  };
  double preview = gap("rotation_changed");
  if (ctx.writeField(spin.get(), "enabled", false) != sdk::FieldWriteResult::Ok)
    return 2;
  shop->tick(3);
  double saved = gap("offset");
  std::cout << sdk::readField<std::string>(*spin, "description").value()
            << " clearance " << preview << " mm, stored " << saved << " mm\n";
  return !(!sdk::readField<bool>(*spin, "isActive").value() &&
           std::abs(preview + 5) < .001 && std::abs(saved - 40) < .001);
}
