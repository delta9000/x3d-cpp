// A washing-machine preview shades the drum by RMS vibration.
// Check active-uniform names reported by two driver adapters.
#include "ShaderBindingPlan.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <variant>

namespace sdk = x3d::sdk;
int main() {
  auto preview = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><ComposedShader DEF="Drum" language="GLSL">
      <MetadataDouble containerField="metadata" name="millimetresPerCount" reference="urn:spin:probe" value=".25"/>
      <field name="stroke" type="MFFloat" accessType="inputOutput" value="3 -4 -3 4"/>
      <ShaderPart type="VERTEX"><![CDATA[void main(){gl_Position=ftransform();}]]></ShaderPart>
      <ShaderPart type="FRAGMENT"><![CDATA[
        uniform float stroke[4];
        void main(){
          float q=0.0;
          for(int i=0;i<4;++i) q+=stroke[i]*stroke[i];
          gl_FragColor=vec4(sqrt(q/4.0)/4.0,0.0,0.0,1.0);
        }
      ]]></ShaderPart>
    </ComposedShader></Appearance><Cylinder/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto id = preview->fullSnapshot().added.at(0);
  const auto &program = preview->extractor().item(id).shaderProgram.value();
  using x3d::runtime::extract::buildBindingPlan;
  auto partial = buildBindingPlan({{"stroke[1]", 8}}, program);
  if (!partial.entries.at(0).unrecognized || partial.diagnostics.size() != 1)
    return 1;
  auto plan = buildBindingPlan({{"stroke[0]", 7}}, program);
  const auto &entry = plan.entries.at(0);
  const auto &series = program.fields.at(0);
  if (!entry.isAuthorField || entry.location != 7 ||
      entry.declaredName != series.name || series.elements.size() != 4)
    return 2;
  auto meta = sdk::readField<x3d::core::SFNode>(
                  *preview->scene().defs.at("Drum"), "metadata")
                  .value();
  if (!meta)
    return 3;
  double squares = 0;
  for (const auto &v : series.elements) {
    double x = std::get<float>(v.value);
    squares += x * x;
  }
  const auto scale =
      sdk::readField<x3d::core::MFDouble>(*meta, "value").value().at(0);
  auto rms = scale * std::sqrt(squares / series.elements.size());
  std::cout << entry.declaredName << " RMS " << rms
            << " mm at uniform location " << entry.location << '\n';
  return !(std::abs(rms - .883883476) < 1e-8);
}
