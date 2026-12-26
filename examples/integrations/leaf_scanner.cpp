// A pressed-leaf scanner needs the full 1.4 by 0.9 m bed inside a lamp's
// inner beam. Check whether a catalogue upgrade requires moving the lamp.
#include "x3d/sdk.hpp"
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  const auto rig = [](const std::string &version) {
    return sdk::parseDocument("<X3D profile='Full' version='" + version + R"('>
      <Scene>
        <SpotLight DEF="Lamp" location="0 0 1" direction="0 0 -1" cutOffAngle="1"/>
        <Shape><Box DEF="Bed" size="1.4 .9 .02"/></Shape>
      </Scene></X3D>)",
                              sdk::Encoding::XML);
  };
  const auto clearance = [](const sdk::Scene &scene) {
    const auto &lamp = *scene.defs.at("Lamp");
    const auto position = sdk::readField<SFVec3f>(lamp, "location").value();
    const auto angle = sdk::readField<float>(lamp, "beamWidth").value();
    const auto bed =
        sdk::readField<SFVec3f>(*scene.defs.at("Bed"), "size").value();
    const double radius = .5 * std::hypot(bed.x, bed.y);
    return 1000 * (position.z - bed.z / 2 - radius / std::tan(double(angle)));
  };
  // Changing the version in the raw source applies the new default.
  auto old = rig("3.3");
  const double before = clearance(old.scene);
  const double retagged = clearance(rig("4.0").scene);
  // Loading as authored first lets the writer record the earlier angle.
  old.version = "4.0";
  auto upgraded = sdk::parseDocument(sdk::XmlWriter{}.writeDocument(old),
                                     sdk::Encoding::XML);
  const double after = clearance(upgraded.scene);
  std::cout << "Lamp height margin " << before << " mm, header change "
            << retagged << " mm, parsed upgrade " << after << " mm\n";
  if (!(std::abs(before - 157.834) < .01 && retagged < -255 &&
        retagged > -256 && std::abs(after - before) < .001) ||
      upgraded.version != "4.0" ||
      !upgraded.scene.authoredScalarFields.contains(
          upgraded.scene.defs.at("Lamp"), "beamWidth"))
    throw std::runtime_error("unexpected coverage after migration");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
