// Shader stages inspected by the validation callbacks in ShaderOptions.hpp.
#ifndef X3D_RUNTIME_EXTRACT_RENDERITEMSHADER_HPP
#define X3D_RUNTIME_EXTRACT_RENDERITEMSHADER_HPP

#include <string>
#include <vector>

namespace x3d::runtime::extract {

// Shader descriptors — ComposedShader / ShaderProgram introspection surface.
// ShaderProgramDesc is assembled from the Appearance's selected ComposedShader
// or ProgramShader (ShaderExtract.hpp, §31.2.2.3); each stage carries its
// resolved GLSL source. ShaderFieldBinding describes one author-declared
// <field> on the shader with its current value. ShaderProgramDesc on a
// RenderItem means the renderer should bind this program instead of the
// fixed-function material path.
struct ShaderStageDesc {
  enum class Stage { Vertex, Fragment, Geometry, TessControl, TessEval };
  Stage stage = Stage::Fragment;
  std::string source;
  std::string entryPoint = "main";
  bool operator==(const ShaderStageDesc &) const = default;
};

// Stage validation only reads a program by reference. Include RenderItem.hpp
// to own a program or access its texture-bearing fields.
struct ShaderFieldBinding;

struct ShaderProgramDesc {
  std::vector<ShaderStageDesc> stages;
  std::vector<ShaderFieldBinding> fields;
  std::string language; // the selected shader's language ("GLSL")
  bool operator==(const ShaderProgramDesc &) const = default;
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_RENDERITEMSHADER_HPP
