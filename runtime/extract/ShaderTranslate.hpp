// ShaderTranslate.hpp — rewrites an author program (§31, Annex I GLSL) for
// hosts whose graphics API has no OpenGL GLSL: WebGPU, wgpu and Vulkan.
//
// The input is what authors write for OpenGL and WebGL: GLSL 1.x to 3.x, GLSL
// ES 1.00 and 3.00, loose uniforms, samplers bound by name, OpenGL's clip
// space and window origin, and the x3d_* and castle_* names other browsers
// define. The output is two GLSL 4.50 stages in the Vulkan form, which naga,
// glslang and Slang read:
//
//   set 0, binding 0   every uniform of both stages in one std430 read-only
//                      storage buffer. `uniforms` lists each value's place and
//                      where it comes from; ShaderUniformData.hpp fills it.
//   set 1, binding 2k  the texture of textures[k]; binding 2k + 1 its sampler.
//   location n (in)    the vertex attributes, one per matrix column.
//   location 0 (out)   the colour, clamped to [0, 1].
//
// The vertex stage's clip z follows ShaderFrame::depth, so one text serves a
// forward and a reversed depth range. gl_FragCoord, dFdy and gl_FragDepth keep
// OpenGL's meaning on a target whose first row is the top.
//
// GEOMETRY and tessellation stages have no form here and are an error, as are
// uniform blocks and shadow, integer and array samplers.
//
// Sources are untrusted: GlslPreprocessor.hpp bounds the text and the limits
// below bound the interface. They are WebGPU's default limits, so a program
// that translates fits every WebGPU device.
#ifndef X3D_RUNTIME_EXTRACT_SHADER_TRANSLATE_HPP
#define X3D_RUNTIME_EXTRACT_SHADER_TRANSLATE_HPP

#include "RenderItem.hpp"
#include "ShaderUniformVocabulary.hpp"

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace x3d::runtime::extract {

inline constexpr std::uint32_t kMaxShaderAttributes = 16; // locations
inline constexpr std::uint32_t kMaxShaderVaryings = 16;   // locations
inline constexpr std::uint32_t kMaxShaderTextures = 16;
inline constexpr std::uint32_t kMaxShaderUniformBytes = 1u << 20;

enum class ShaderScalar : std::uint8_t { Float, Int, Uint, Bool };

/// One uniform, or one member of a uniform struct ("x3d_LightSource[2].color").
struct TranslatedUniform {
  std::string name;
  ShaderScalar scalar = ShaderScalar::Float; // Bool is stored as a uint 0 or 1
  std::uint32_t columns = 1;                 // of a matrix; else 1
  std::uint32_t rows = 1;                    // vector components, matrix rows
  std::uint32_t count = 0;                   // array elements; 0 when not an array
  std::uint32_t offset = 0;                  // bytes from the start of the buffer
  std::uint32_t columnStride = 0;            // bytes between matrix columns
  std::uint32_t arrayStride = 0;             // bytes between array elements
  std::string field;                         // the author <field> that feeds it, if any
  vocab::UniformSource source = vocab::UniformSource::Unrecognized;
  std::uint32_t index = 0;                   // element of an array source to start at
  std::vector<float> initial;                // `uniform float x = 1.0;`: its components
};

struct TranslatedTexture {
  enum class Dimension : std::uint8_t { Tex2D, Tex3D, Cube };
  std::string name;
  Dimension dimension = Dimension::Tex2D;
  std::string field;         // the author <field> that feeds it, if any
  std::uint32_t element = 0; // of an array uniform: the texture in an MFNode field
  vocab::UniformSource source = vocab::UniformSource::Unrecognized;
};

struct TranslatedAttribute {
  /// The mesh stream a name or a layout(location) stands for. A mesh stream of
  /// the attribute's own name (a FloatVertexAttribute) comes first.
  enum class Stream : std::uint8_t { None, Position, Normal, Color, TexCoord, FogDepth };
  std::string name;
  ShaderScalar scalar = ShaderScalar::Float;
  std::uint32_t columns = 1, rows = 1;
  std::uint32_t location = 0; // of the first column
  Stream stream = Stream::None;
  std::uint32_t set = 0; // TexCoord: the texture coordinate set
};

struct ShaderTranslation {
  std::string error; // empty on success
  std::string vertex, fragment;
  /// With `pointSprites`, the vertex stage for points: draw four vertices per
  /// point as a triangle strip and step the attributes once per instance.
  std::string pointVertex;
  bool pointSprites = false; // the program uses gl_PointSize or gl_PointCoord
  /// Both stages again for the glyph quads of Text: a vec2 of atlas coordinates
  /// at location `glyphLocation`, and the atlas at set 2, binding 0 with its
  /// linear sampler at binding 1. A fragment with less than half coverage is
  /// discarded. Empty when the interface has no room for the extra input.
  std::string glyphVertex, glyphFragment;
  std::uint32_t glyphLocation = 0;
  std::uint32_t uniformBytes = 0;
  std::vector<TranslatedUniform> uniforms;
  std::vector<TranslatedTexture> textures;
  std::vector<TranslatedAttribute> attributes;
};

/// Translate a program with one VERTEX and one FRAGMENT stage. A program of
/// one of them alone gives that stage, for a compile check before linking.
ShaderTranslation translateShader(const ShaderProgramDesc &program);

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SHADER_TRANSLATE_HPP
