// Undo deletion of an animated skylight tint in an offline design tool.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
int main() {
  sdk::SceneBuilder design(sdk::parseDocument(
      R"(<X3D profile="Immersive" version="4.0"><Scene>
      <TimeSensor DEF="Day" cycleInterval="12" loop="true"/>
      <ScalarInterpolator DEF="Shade" key="0 .5 1" keyValue=".8 .2 .8"/>
      <Shape>
        <Appearance DEF="Glass"><Material DEF="Tint" transparency=".8"/></Appearance>
        <Box size="3 .01 2"/>
      </Shape>
      <ROUTE fromNode="Day" fromField="fraction_changed" toNode="Shade" toField="set_fraction"/>
      <ROUTE fromNode="Shade" fromField="value_changed" toNode="Tint" toField="set_transparency"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto glass = design.find("Glass");
  auto &scene = design.document().scene;
  const auto cable = scene.routes.at(1);
  auto undo = design.remove(glass, "material", 0);
  if (scene.routes.size() != 1 || scene.resolve("Tint"))
    return 1;
  design.insert(glass, "material", 0, undo);
  if (scene.routes.size() != 1 || scene.resolve("Tint") != undo)
    return 1;
  design.route(design.find(cable.fromNode), cable.fromField, undo,
               cable.toField);
  // The restored route must follow a later rename through publication.
  try {
    design.undefine(undo);
    return 1;
  } catch (const std::invalid_argument &) {
  }
  design.define(undo, "Daylight");
  auto xml = sdk::XmlWriter{}.writeDocument(design.document());
  auto roof =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto material = roof->scene().defs.at("Daylight");
  auto sample = [&](double time) {
    roof->tick(time);
    return 100 * sdk::readField<float>(*material, "transparency").value();
  };
  const float morning = sample(3), noon = sample(6), afternoon = sample(9);
  std::cout << "Restored tint at 3, 6, 9 seconds  " << morning << "%, " << noon
            << "%, " << afternoon << "%\n";
  return !(roof->authored().routes().size() == 2 &&
           !roof->scene().resolve("Tint") && std::abs(morning - 50) < .001 &&
           std::abs(noon - 20) < .001 && std::abs(afternoon - 50) < .001);
}
