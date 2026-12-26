// Proof a 2/1 twill swatch offline. Each matrix holds three picks (rows)
// across three warp ends (columns). A one means the warp passes on top.
#include "x3d/session.hpp"

#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;
namespace {
// The upper right corner's lift plan was omitted from the export.
constexpr auto swatch = R"(<X3D profile="Full" version="4.0"><Scene>
  <Shape>
    <Appearance><ProgramShader language="GLSL">
      <ShaderProgram type="VERTEX"><![CDATA[
        attribute mat3 lifts;
        varying float cover;
        void main() {
          cover = dot(lifts * vec3(1.0), vec3(1.0)) / 9.0;
          gl_Position = ftransform();
        }
      ]]></ShaderProgram>
      <ShaderProgram type="FRAGMENT"><![CDATA[
        varying float cover;
        void main() {
          gl_FragColor = vec4(cover, 0.0, 1.0 - cover, 1.0);
        }
      ]]></ShaderProgram>
    </ProgramShader></Appearance>
    <IndexedTriangleSet index="0 1 3  0 3 2">
      <Coordinate point="0 0 0  1 0 0  0 1 0  1 1 0"/>
      <Matrix3VertexAttribute DEF="Draft" name="lifts"
        value="1 1 0  0 1 1  1 0 1
               0 1 1  1 0 1  1 1 0
               1 0 1  1 1 0  0 1 1"/>
    </IndexedTriangleSet>
  </Shape>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(swatch, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing swatch");
  const auto id = frame.added.front();
  const auto proof = [&](bool complete) {
    const auto &item = session->extractor().item(id);
    using Stage = sdk::ShaderStageDesc::Stage;
    if (!item.shaderProgram || item.shaderProgram->stages.size() != 2 ||
        item.shaderProgram->stages[0].stage != Stage::Vertex ||
        item.shaderProgram->stages[1].stage != Stage::Fragment || !item.mesh ||
        item.mesh->vertexAttributes.size() != 1)
      throw std::runtime_error("missing shader stages or lift plans");
    const auto &mesh = *item.mesh;
    const auto &plans = mesh.vertexAttributes.front();
    if (plans.name != "lifts" || plans.components != 9 ||
        mesh.indices.size() != 6 ||
        plans.values.size() != 9 * mesh.positions.size())
      throw std::runtime_error("bad matrix layout");

    // The triangles have equal area. Average their corner sums to integrate
    // the vertex shader's linearly interpolated warp fraction over the cloth.
    int raised = 0, blank = 0;
    for (auto i : mesh.indices) {
      const auto p = mesh.positions.at(i);
      const int phase = int(p.x) + 2 * int(p.y);
      const bool missing = !complete && phase == 3;
      int lifts = 0;
      for (int row = 0; row < 3; ++row) {
        for (int end = 0; end < 3; ++end) {
          const float bit = plans.values.at(9 * i + 3 * row + end);
          const bool up = !missing && (end + 6 - row - phase) % 3 < 2;
          if (bit != float(up))
            throw std::runtime_error("incorrect twill phase");
          lifts += int(bit);
        }
      }
      blank += lifts == 0;
      raised += lifts;
    }
    std::cout << blank << " blank triangle corners, warp cover "
              << 100.0 * raised / 54 << "%\n";
    if (blank != (complete ? 0 : 2) || raised != (complete ? 36 : 24))
      throw std::runtime_error("unexpected warp coverage");
  };
  proof(false);
  auto *draft = session->scene().defs.at("Draft").get();
  auto plans = sdk::readField<x3d::core::MFMatrix3f>(*draft, "value").value();
  if (plans.size() != 3)
    throw std::runtime_error("expected three authored matrices");
  plans.push_back(plans.front()); // The diagonal advances by one full repeat.
  if (session->context().writeField(draft, "value", plans) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not complete lift plans");
  session->tick(1);
  if (session->delta().updatedGeometry != std::vector{id})
    throw std::runtime_error("missing swatch update");
  proof(true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Loom proof failed. " << e.what() << '\n';
  return 1;
}
