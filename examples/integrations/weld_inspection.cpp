// Two thermal camera patches along a seam. Mirror the fragment threshold
// at the six sample locations to verify renderer inputs without a GPU.
#include "x3d/session.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <variant>
#include <vector>

namespace sdk = x3d::sdk;
namespace {
constexpr auto scan = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape><Appearance>
    <ComposedShader DEF="Alarm" language="GLSL">
      <field name="uLimit" type="SFFloat" accessType="inputOutput" value="180"/>
      <ShaderPart type="VERTEX"><![CDATA[
        attribute float temperature;
        varying float heat;
        void main() { heat = temperature; gl_Position = ftransform(); }
      ]]></ShaderPart>
      <ShaderPart type="FRAGMENT"><![CDATA[
        uniform float uLimit;
        varying float heat;
        void main() {
          gl_FragColor = heat > uLimit ? vec4(1,0,0,1) : vec4(0,0,0,1);
        }
      ]]></ShaderPart>
    </ComposedShader>
  </Appearance>
  <TriangleSet>
    <FloatVertexAttribute name="temperature" numComponents="1" value="155 180 190 220 205 160"/>
    <Coordinate point="0 0 0  0.01 0 0  0 0.01 0  0.04 0 0  0.05 0 0  0.04 0.01 0"/>
  </TriangleSet></Shape>
</Scene></X3D>)";
}

int main() try {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(scan, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.added.size() != 1)
    throw std::runtime_error("missing seam");
  const auto id = frame.added.front();
  const auto inspect = [&](float target, int expectedHot) {
    const auto &item = session->extractor().item(id);
    if (!item.shaderProgram || item.shaderProgram->stages.size() != 2 ||
        !item.mesh || item.mesh->vertexAttributes.size() != 1)
      throw std::runtime_error("incomplete shader inputs");
    const auto &fields = item.shaderProgram->fields;
    const auto uniform =
        std::find_if(fields.begin(), fields.end(),
                     [](const auto &f) { return f.name == "uLimit"; });
    if (uniform == fields.end())
      throw std::runtime_error("missing alarm threshold");
    const auto limit = std::get<float>(uniform->value.value);
    const auto &samples = item.mesh->vertexAttributes.front();
    if (samples.name != "temperature" || samples.components != 1 ||
        samples.values.size() != 6 || item.mesh->positions.size() != 6)
      throw std::runtime_error("invalid thermal readings");
    const auto hot = std::count_if(samples.values.begin(), samples.values.end(),
                                   [limit](float c) { return c > limit; });
    if (limit != target || hot != expectedHot)
      throw std::runtime_error("incorrect hot sample count");
    std::cout << hot << " of 6 samples above " << limit << " C\n";
  };
  inspect(180, 3);
  auto *alarm = session->scene().defs.at("Alarm").get();
  std::cout << "Uniform visible to node readField: " << std::boolalpha
            << sdk::readField<float>(*alarm, "uLimit").has_value() << '\n';
  auto &ctx = session->context();
  if (ctx.writeField(alarm, "uLimit", 205.0) !=
          sdk::FieldWriteResult::TypeMismatch ||
      ctx.writeField(alarm, "uLimit", 205.0f) != sdk::FieldWriteResult::Ok)
    throw std::runtime_error("expected an SFFloat threshold");
  session->tick(1);
  const auto changes = session->delta();
  if (changes.updatedMaterial != std::vector{id} ||
      !changes.updatedGeometry.empty())
    throw std::runtime_error("expected only the shader binding to change");
  inspect(205, 1);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Seam inspection failed: " << error.what() << '\n';
  return 1;
}
