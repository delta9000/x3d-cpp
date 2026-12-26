// Verify a mixing tank flow display with an independent circulation integral.
// The two camera axes have different gains and are rotated by a quarter turn.
#include "x3d/sdk.hpp"

#include <iostream>
#include <variant>

namespace sdk = x3d::sdk;
using x3d::core::SFVec2f;

int main() {
  constexpr auto tank = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance><ComposedShader language="GLSL">
      <field name="basis" type="MFVec2f" accessType="initializeOnly" value="0 .5 -2 0"/>
      <ShaderPart type="VERTEX" description="Recover velocity in metres per second"><![CDATA[
        uniform vec2 basis[2]; attribute vec2 sensor; varying vec2 flow;
        void main(){
          flow=vec2(dot(sensor,basis[0]), dot(sensor,basis[1]));
          gl_Position=ftransform();
        }
      ]]></ShaderPart>
      <ShaderPart type="FRAGMENT"><![CDATA[
        varying vec2 flow;
        void main(){ gl_FragColor=vec4(0.5+0.5*flow,0.0,1.0); }
      ]]></ShaderPart>
    </ComposedShader></Appearance>
    <IndexedTriangleSet index="0 1 4 1 2 4 2 3 4 3 0 4">
      <Coordinate point="-1 -1 0  1 -1 0  1 1 0  -1 1 0  0 0 0"/>
      <FloatVertexAttribute name="sensor" numComponents="2" value=".5 2 -.5 2 -.5 -2 .5 -2 0 0"/>
    </IndexedTriangleSet></Shape>
  </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(tank, sdk::Encoding::XML));
  auto frame = s->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto &item = s->extractor().item(frame.added.front());
  if (!item.shaderProgram || item.shaderProgram->stages.size() != 2)
    return 1;
  const auto &basis = item.shaderProgram->fields.at(0);
  const auto &m = *item.mesh;
  const auto &v = m.vertexAttributes.at(0);
  if (basis.name != "basis" || basis.elements.size() != 2 ||
      v.components != 2 || v.name != "sensor" || m.indices.size() != 12)
    return 1;
  auto flow = [&](unsigned i) {
    auto project = [&](int row) {
      const auto axis = std::get<SFVec2f>(basis.elements.at(row).value);
      return v.values.at(2 * i) * axis.x + v.values.at(2 * i + 1) * axis.y;
    };
    return SFVec2f{project(0), project(1)};
  };
  double circulation = 0, outflow = 0;
  // Midpoint speeds are exact for this linear field. Interior edges cancel.
  for (int e = 0; e < 12; ++e) {
    const auto i = m.indices.at(e),
               j = m.indices.at(e % 3 == 2 ? e - 2 : e + 1);
    const auto a = m.positions.at(i), b = m.positions.at(j);
    const auto u = flow(i), v2 = flow(j);
    if (u.x != -a.y || u.y != a.x)
      return 1;
    const auto dx = b.x - a.x, dy = b.y - a.y;
    circulation += ((u.x + v2.x) * dx + (u.y + v2.y) * dy) / 2;
    outflow += ((u.x + v2.x) * dy - (u.y + v2.y) * dx) / 2;
  }
  std::cout << "Circulation " << circulation << " m²/s, net outward flux "
            << outflow << " m²/s\n";
  return circulation == 8 && outflow == 0 ? 0 : 1;
}
