// Measure a ticket's removable foil from the renderer's packed RGBA mask.
#include "x3d/sdk.hpp"
#include <iostream>
#include <variant>

namespace sdk = x3d::sdk;
int main() {
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><ComposedShader DEF="Coat" language="GLSL">
      <MetadataInteger name="cellArea" reference="urn:foil:mm2" value="12" containerField="metadata"/>
      <field name="mask" type="SFImage" accessType="initializeOnly"
             value="3 2 4 0xffff0000 0x008000ff 0x0000007f 0x00000080 0xffffff00 0x123456ff"/>
      <ShaderPart type="VERTEX"><![CDATA[#version 130
        void main(){gl_Position=ftransform();}]]></ShaderPart>
      <ShaderPart type="FRAGMENT"><![CDATA[#version 130
        uniform int mask[9];
        void main() {
          ivec2 p = ivec2(gl_FragCoord.xy);
          if (p.x >= mask[0] || p.y >= mask[1]) discard;
          int i = p.y*mask[0]+p.x;
          if ((mask[3+i]&255)<128) discard;
          gl_FragColor = vec4(0.8,0.8,0.8,1.0);
        }]]></ShaderPart>
    </ComposedShader></Appearance><Rectangle2D size="3 2"/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  auto frame = s->fullSnapshot();
  const auto &coat = *s->scene().defs.at("Coat");
  auto meta = sdk::readField<x3d::core::SFNode>(coat, "metadata").value();
  if (!meta || frame.added.size() != 1)
    return 1;
  const auto &binding = s->extractor()
                            .item(frame.added.front())
                            .shaderProgram.value()
                            .fields.at(0);
  const auto cell = [&](int i) {
    return std::get<x3d::core::SFInt32>(binding.elements.at(i).value);
  };
  if (binding.name != "mask" || cell(2) != 4 || cell(0) * cell(1) != 6 ||
      binding.elements.size() != 9)
    return 2;
  int covered = 0;
  for (int i = 3; i < 9; ++i)
    covered += (cell(i) & 255) >= 128;
  int area = covered *
             sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
  std::cout << covered << " cells use " << area << " mm2 of foil\n";
  return area != 36 || cell(5) != 127 || cell(6) != 128;
}
