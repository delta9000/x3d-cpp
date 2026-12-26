// Feed two beam breaks to a ride speed overlay. A GPU float cannot resolve
// fractions of a second this far from the clock epoch.
#include "DynamicField.hpp"
#include "x3d/sdk.hpp"
#include <any>
#include <iostream>
#include <string>
#include <variant>

namespace sdk = x3d::sdk;
int main() {
  auto ride = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><ProgramShader language="GLSL">
      <ShaderProgram type="VERTEX" load="false"><![CDATA[
        void main(){gl_Position=ftransform();}
      ]]></ShaderProgram>
      <ShaderProgram DEF="Timer" type="FRAGMENT" description="Drop exit">
        <MetadataFloat containerField="metadata" name="spacing" reference="urn:beam:metres" value="6"/>
        <field name="pulse" accessType="inputOutput" type="MFTime" value="1700000000 1700000000.25"/>
        <![CDATA[uniform float pulse[2];
          void main(){ gl_FragColor=vec4(pulse[1]-pulse[0],0.0,0.0,1.0); }
        ]]>
      </ShaderProgram>
    </ProgramShader></Appearance><Box/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto timer = ride->scene().defs.at("Timer");
  auto meta = sdk::readField<x3d::core::SFNode>(*timer, "metadata").value();
  if (!meta)
    return 1;
  float distance =
      sdk::readField<x3d::core::MFFloat>(*meta, "value").value().at(0);
  auto pair = std::any_cast<x3d::core::MFTime>(
      ride->scene().authorFields->getValue(*timer, "pulse"));
  auto id = ride->fullSnapshot().added.at(0);
  // A disabled vertex stage may be unavailable after a format conversion.
  if (!ride->extractor().item(id).shaderProgram) {
    std::cerr << "No shader program for the speed display. Check vertex stage "
                 "loading.\n";
    return 5;
  }
  auto duration = [&] {
    const auto &edges =
        ride->extractor().item(id).shaderProgram.value().fields.at(0).elements;
    return std::get<float>(edges.at(1).value) -
           std::get<float>(edges.at(0).value);
  };
  if (duration() != 0 || pair.at(0) >= pair.at(1))
    return 2;
  pair[1] -= pair[0];
  pair[0] = 0;
  if (ride->context().writeField(timer.get(), "pulse", pair) !=
      sdk::FieldWriteResult::Ok)
    return 3;
  ride->tick(1);
  ride->delta();
  if (!ride->extractor().item(id).shaderProgram || duration() <= 0)
    return 4;
  const auto speed = distance / duration();
  std::cout << sdk::readField<std::string>(*timer, "description").value()
            << " took " << duration() << " s at " << speed << " m/s\n";
  return speed != 24 || duration() != .25f;
}
