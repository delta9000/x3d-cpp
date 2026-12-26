// A two-metre lenticular advert flips from coffee to tea at a viewing
// distance of four metres. Check how much of the panel shows tea up close.
#include "x3d/session.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <variant>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() try {
  // Each lens aims at (0,0,4). Its matrix shifts the viewer into a local
  // frame and shears X so this aim point lies exactly on the switch line.
  constexpr auto sign = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance>
      <PackagedShader DEF="Vendor" language="GLSL" url='"urn:example:lens"'>
        <field name="eye" type="SFVec3f" accessType="inputOutput" value="0 0 4"/>
      </PackagedShader>
      <ComposedShader DEF="Proof" language="GLSL">
        <field name="eye" type="SFVec3f" accessType="inputOutput" value="0 0 4"/>
        <ShaderPart type="VERTEX"><![CDATA[
          attribute mat4 lens;
          uniform vec3 eye;
          varying float side;
          void main() {
            side = (lens * vec4(eye, 1.0)).x;
            gl_Position = ftransform();
          }
        ]]></ShaderPart>
        <ShaderPart type="FRAGMENT"><![CDATA[
          varying float side;
          void main() {
            vec3 coffee = vec3(0.4,0.2,0.1), tea = vec3(0.3,0.7,0.2);
            gl_FragColor = vec4(mix(coffee, tea, step(0.0,side)), 1.0);
          }
        ]]></ShaderPart>
      </ComposedShader>
    </Appearance>
    <IndexedTriangleSet index="0 1 2  2 3 0">
      <Coordinate point="-1 -.5 0  1 -.5 0  1 .5 0  -1 .5 0"/>
      <Matrix4VertexAttribute name="lens" value="
        1 0 0 0  0 1 0 0  -.25 0 1 0   1 .5 0 1
        1 0 0 0  0 1 0 0   .25 0 1 0  -1 .5 0 1
        1 0 0 0  0 1 0 0   .25 0 1 0  -1 -.5 0 1
        1 0 0 0  0 1 0 0  -.25 0 1 0   1 -.5 0 1"/>
    </IndexedTriangleSet></Shape>
    <ROUTE fromNode="Vendor" fromField="eye_changed" toNode="Proof" toField="set_eye"/>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(sign, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("expected one panel");
  const auto &defs = session->scene().defs;
  auto *vendor = defs.at("Vendor").get();
  int tick = 0;
  const auto view = [&](float x, float z, float expected) {
    if (session->context().postEvent(vendor, "set_eye", SFVec3f{x, 0, z}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("viewer update rejected");
    session->tick(++tick * .1);
    session->delta();
    const auto &item = session->extractor().item(frame.added.front());
    if (sdk::readField<bool>(*vendor, "isSelected").value() ||
        !sdk::readField<bool>(*defs.at("Proof"), "isSelected").value() ||
        !item.shaderProgram || item.shaderProgram->stages.size() != 2)
      throw std::runtime_error("expected the inline fallback");
    const auto &field = item.shaderProgram->fields.at(0);
    const auto eye = std::get<SFVec3f>(field.value.value);
    if (field.name != "eye" || eye != SFVec3f{x, 0, z})
      throw std::runtime_error("lost routed eye position");

    const auto &mesh = *item.mesh;
    const auto &lens = mesh.vertexAttributes.at(0);
    if (lens.name != "lens" || lens.components != 16 ||
        lens.values.size() != 16 * mesh.positions.size() ||
        mesh.indices.size() != 6)
      throw std::runtime_error("incomplete lens data");
    // Bind each four consecutive floats as one GLSL column. The horizontal
    // response varies linearly between the panel edges, even across the seam.
    float low = std::numeric_limits<float>::infinity(), high = -low;
    for (auto i : mesh.indices) {
      const auto p = mesh.positions.at(i);
      const auto *m = lens.values.data() + 16 * i;
      const float side = m[0] * eye.x + m[4] * eye.y + m[8] * eye.z + m[12];
      if (side != x - p.x * (1 - z / 4))
        throw std::runtime_error("lens misaligned at triangle corner");
      low = std::min(low, side);
      high = std::max(high, side);
    }
    const float tea = low >= 0 ? 1 : high <= 0 ? 0 : high / (high - low);
    if (tea != expected)
      throw std::runtime_error("incorrect advert coverage");
    std::cout << "Eye X " << x << " m, distance " << z << " m, tea "
              << 100 * tea << "%\n";
  };
  view(-.25f, 4, 0);
  view(0, 4, 1); // At the switching point the whole sign selects tea.
  view(-.25f, 2, .25f);
  view(0, 2, .5f);
  view(.25f, 2, .75f);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Lenticular sign failed. " << e.what() << '\n';
  return 1;
}
