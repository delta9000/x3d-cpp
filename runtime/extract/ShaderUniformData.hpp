// ShaderUniformData.hpp — the uniform buffer of a translated author program
// (ShaderTranslate.hpp) for one placement in one view.
//
// Each value is looked up in this order: the author <field> of its name, the
// view, light, fog, clip plane and material value its name stands for
// (ShaderUniformVocabulary.hpp), its initializer in the source, zero.
#ifndef X3D_RUNTIME_EXTRACT_SHADER_UNIFORM_DATA_HPP
#define X3D_RUNTIME_EXTRACT_SHADER_UNIFORM_DATA_HPP

#include "RenderPlacement.hpp"
#include "ShaderTranslate.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace x3d::runtime::extract {

/// Lights an author program is given: Annex B.6's minimum, and X_ITE's limit.
inline constexpr std::size_t kMaxShaderLights = 8;

/// The view a program draws in.
struct ShaderFrame {
  Mat4 view = Mat4::identity();
  /// In the host's own clip space. The program's projection matrix is this one
  /// with its depth taken back to OpenGL's -w..w by `depth`.
  Mat4 projection = Mat4::identity();
  /// The host's clip z is depth[0] * z + depth[1] * w of OpenGL's: {0.5, 0.5}
  /// for a depth of 0..1, {-0.5, 0.5} for the same reversed. depth[0] is not 0.
  std::array<float, 2> depth{0.5f, 0.5f};
  std::array<float, 4> viewport{}; // x, y (from the bottom), width, height in pixels
  float targetHeight = 0;          // rows of the colour target, pixels
  float nearPlane = 0, farPlane = 0;
  double time = 0; // seconds
  /// The viewer's headlight (§23.4.4), given after the scene's lights.
  bool headlight = false;
  FogDesc fog; // the bound Fog, or the placement's LocalFog
};

struct ShaderPlacement {
  const RenderItem &item;
  Mat4 worldTransform; // the item's, or the host's own (a Billboard per eye)
  /// The scene's lights and the indices of those that reach the item.
  std::span<const LightDesc> lights;
  std::span<const std::size_t> lit;
};

/// Fill `out`, which has room for translation.uniformBytes.
void fillShaderUniforms(const ShaderTranslation &translation, const ShaderPlacement &placement,
                        const ShaderFrame &frame, std::span<std::byte> out);

/// The texture a TranslatedTexture samples, or null when nothing feeds it (the
/// host then binds white). `material` is the placement's, null without one. A
/// shader field's texture is sampled as stored, without sRGB decoding.
const TextureRef *shaderTexture(const TranslatedTexture &texture, const ShaderProgramDesc &program,
                                const MaterialDesc *material);

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SHADER_UNIFORM_DATA_HPP
