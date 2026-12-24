// ShaderUniformVocabulary.hpp — typed portability surface for author-shader
// uniform name resolution.
//
// The vocabulary maps well-known uniform names (modelViewMatrix, baseColor,
// lightColor[], etc.) to their semantic source in the extraction descriptors,
// their GLSL type, and whether they are array-typed. kAliases adds the names
// other browsers define, and findUniform() resolves either kind. A consumer calls
// buildBindingPlan() (ShaderBindingPlan.hpp) to classify each uniform declared
// in a ComposedShader into vocab / author-field / unrecognized buckets.
//
// This header is standalone (no RenderItem.hpp include); it only needs
// X3DReflection.hpp for X3DFieldType and <string_view>.
#ifndef X3D_RUNTIME_EXTRACT_SHADER_UNIFORM_VOCABULARY_HPP
#define X3D_RUNTIME_EXTRACT_SHADER_UNIFORM_VOCABULARY_HPP

#include "x3d/core/X3DReflection.hpp"
#include <cstdint>
#include <string_view>
#include "CoreTypes.hpp"

namespace x3d::runtime::extract::vocab {

enum class UniformSource : uint8_t {
  ModelViewMatrix, ProjectionMatrix, NormalMatrix, ModelViewProjectionMatrix,
  ModelMatrix, ViewMatrix, TextureMatrix,
  NumLights, LightType, LightColor, LightDirection, LightLocation,
  LightAttenuation, LightRadius, LightAmbientIntensity,
  LightBeamWidth, LightCutOffAngle,
  EnvDiffuse, EnvSpecular, EnvSH, BrdfLUT, EnvIntensity, EnvRotation,
  BaseColor, DiffuseColor, SpecularColor, EmissiveColor,
  Metallic, Roughness, Shininess, AmbientIntensity,
  OcclusionStrength, NormalScale, Transparency, AlphaMode, AlphaCutoff,
  BaseColorTex, DiffuseTex, SpecularTex, EmissiveTex, NormalTex,
  OcclusionTex, MetallicRoughnessTex, ShininessTex, AmbientTex,
  HasBaseColorTex, HasDiffuseTex, HasSpecularTex, HasEmissiveTex,
  HasNormalTex, HasOcclusionTex, HasMetallicRoughnessTex,
  HasShininessTex, HasAmbientTex,
  FogColor, FogType, FogRange, FogVisibilityRange,
  Time, ViewportSize, NearFar,
  NumClipPlanes, ClipPlane,
  // Reached only through kAliases: values other browsers define for authors.
  Identity, ViewProjectionMatrix, InverseViewMatrix, EyePosition, Viewport,
  LightKind, LightPlainColor, LightIntensity, LightMatrix, FogKind, FogMatrix, One,
  PointSizeScale, PointSizeMin, PointSizeMax, PointAttenuation,
  Filled, Hatched, HatchColor,
  NumTextures, StageTexture, StageMatrix,
  Unrecognized,
};

struct VocabEntry {
  std::string_view name;
  UniformSource source;
  X3DFieldType glsl_type;
  bool is_array;
  std::string_view doc;
};

inline constexpr VocabEntry kVocabulary[] = {
  // Transform matrices
  {"modelViewMatrix",     UniformSource::ModelViewMatrix,     X3DFieldType::SFMatrix4f, false,
   "RenderItem.worldTransform * CameraDesc.viewMatrix"},
  {"projectionMatrix",    UniformSource::ProjectionMatrix,    X3DFieldType::SFMatrix4f, false,
   "CameraDesc perspective/ortho projection"},
  {"normalMatrix",        UniformSource::NormalMatrix,        X3DFieldType::SFMatrix3f, false,
   "inverse-transpose of view*model"},
  {"modelViewProjectionMatrix", UniformSource::ModelViewProjectionMatrix, X3DFieldType::SFMatrix4f, false,
   "proj * view * model"},
  {"modelMatrix",         UniformSource::ModelMatrix,         X3DFieldType::SFMatrix4f, false,
   "RenderItem.worldTransform"},
  {"viewMatrix",          UniformSource::ViewMatrix,          X3DFieldType::SFMatrix4f, false,
   "CameraDesc.viewMatrix"},
  {"textureMatrix",       UniformSource::TextureMatrix,       X3DFieldType::SFMatrix4f, false,
   "TextureTransform2D baked matrix"},
  // Lights
  {"numLights",           UniformSource::NumLights,           X3DFieldType::SFInt32,   false,
   "active LightDesc count"},
  {"lightType",           UniformSource::LightType,           X3DFieldType::SFInt32,   true,
   "LightDesc::Type enum"},
  {"lightColor",          UniformSource::LightColor,          X3DFieldType::SFColor,   true,
   "LightDesc.color * intensity"},
  {"lightDirection",      UniformSource::LightDirection,      X3DFieldType::SFVec3f,   true,
   "LightDesc.worldDirection (eye-space)"},
  {"lightLocation",       UniformSource::LightLocation,       X3DFieldType::SFVec3f,   true,
   "LightDesc.worldLocation (eye-space)"},
  {"lightAttenuation",    UniformSource::LightAttenuation,    X3DFieldType::SFVec3f,   true,
   "LightDesc.attenuation"},
  {"lightRadius",         UniformSource::LightRadius,         X3DFieldType::SFFloat,   true,
   "LightDesc.radius"},
  {"lightAmbientIntensity", UniformSource::LightAmbientIntensity, X3DFieldType::SFFloat, true,
   "LightDesc.ambientIntensity"},
  {"lightBeamWidth",      UniformSource::LightBeamWidth,      X3DFieldType::SFFloat,   true,
   "LightDesc.beamWidth"},
  {"lightCutOffAngle",    UniformSource::LightCutOffAngle,    X3DFieldType::SFFloat,   true,
   "LightDesc.cutOffAngle"},
  // Material (Phong)
  {"diffuseColor",        UniformSource::DiffuseColor,        X3DFieldType::SFColor,   false,
   "MaterialDesc.phong.diffuse"},
  {"specularColor",       UniformSource::SpecularColor,       X3DFieldType::SFColor,   false,
   "MaterialDesc.phong.specular"},
  {"emissiveColor",       UniformSource::EmissiveColor,       X3DFieldType::SFColor,   false,
   "MaterialDesc.emissive"},
  {"shininess",           UniformSource::Shininess,           X3DFieldType::SFFloat,   false,
   "MaterialDesc.phong.shininess"},
  {"ambientIntensity",    UniformSource::AmbientIntensity,    X3DFieldType::SFFloat,   false,
   "MaterialDesc.phong.ambientIntensity"},
  // Material (Physical)
  {"baseColor",           UniformSource::BaseColor,           X3DFieldType::SFColor,   false,
   "MaterialDesc.physical.baseColor"},
  {"metallic",            UniformSource::Metallic,            X3DFieldType::SFFloat,   false,
   "MaterialDesc.physical.metallic"},
  {"roughness",           UniformSource::Roughness,           X3DFieldType::SFFloat,   false,
   "MaterialDesc.physical.roughness"},
  // Material (shared)
  {"occlusionStrength",   UniformSource::OcclusionStrength,   X3DFieldType::SFFloat,   false,
   "MaterialDesc.phong/physical.occlusionStrength"},
  {"normalScale",         UniformSource::NormalScale,         X3DFieldType::SFFloat,   false,
   "MaterialDesc.normalScale"},
  {"transparency",        UniformSource::Transparency,        X3DFieldType::SFFloat,   false,
   "MaterialDesc.transparency"},
  {"alphaMode",           UniformSource::AlphaMode,           X3DFieldType::SFInt32,   false,
   "MaterialDesc.alphaMode enum"},
  {"alphaCutoff",         UniformSource::AlphaCutoff,         X3DFieldType::SFFloat,   false,
   "MaterialDesc.alphaCutoff"},
  // Texture samplers
  {"baseColorTex",        UniformSource::BaseColorTex,        X3DFieldType::SFNode,    false,
   "TextureRef slot BaseColor sampler"},
  {"diffuseTex",          UniformSource::DiffuseTex,          X3DFieldType::SFNode,    false,
   "TextureRef slot Diffuse sampler"},
  {"specularTex",         UniformSource::SpecularTex,         X3DFieldType::SFNode,    false,
   "TextureRef slot Specular sampler"},
  {"normalTex",           UniformSource::NormalTex,           X3DFieldType::SFNode,    false,
   "TextureRef slot Normal sampler"},
  {"emissiveTex",         UniformSource::EmissiveTex,         X3DFieldType::SFNode,    false,
   "TextureRef slot Emissive sampler"},
  {"occlusionTex",        UniformSource::OcclusionTex,        X3DFieldType::SFNode,    false,
   "TextureRef slot Occlusion sampler"},
  {"metallicRoughnessTex",UniformSource::MetallicRoughnessTex,X3DFieldType::SFNode,    false,
   "TextureRef slot MetallicRoughness sampler"},
  {"shininessTex",        UniformSource::ShininessTex,        X3DFieldType::SFNode,    false,
   "TextureRef slot Shininess sampler"},
  {"ambientTex",          UniformSource::AmbientTex,          X3DFieldType::SFNode,    false,
   "TextureRef slot Ambient sampler"},
  // Texture presence flags
  {"hasBaseColorTex",     UniformSource::HasBaseColorTex,     X3DFieldType::SFInt32,   false,
   "1 if BaseColor texture bound, else 0"},
  {"hasDiffuseTex",       UniformSource::HasDiffuseTex,       X3DFieldType::SFInt32,   false,
   "1 if Diffuse texture bound, else 0"},
  {"hasSpecularTex",      UniformSource::HasSpecularTex,      X3DFieldType::SFInt32,   false,
   "1 if Specular texture bound, else 0"},
  {"hasNormalTex",        UniformSource::HasNormalTex,        X3DFieldType::SFInt32,   false,
   "1 if Normal texture bound, else 0"},
  {"hasEmissiveTex",      UniformSource::HasEmissiveTex,      X3DFieldType::SFInt32,   false,
   "1 if Emissive texture bound, else 0"},
  {"hasOcclusionTex",     UniformSource::HasOcclusionTex,     X3DFieldType::SFInt32,   false,
   "1 if Occlusion texture bound, else 0"},
  {"hasMetallicRoughnessTex", UniformSource::HasMetallicRoughnessTex, X3DFieldType::SFInt32, false,
   "1 if MetallicRoughness texture bound, else 0"},
  {"hasShininessTex",     UniformSource::HasShininessTex,     X3DFieldType::SFInt32,   false,
   "1 if Shininess texture bound, else 0"},
  {"hasAmbientTex",       UniformSource::HasAmbientTex,       X3DFieldType::SFInt32,   false,
   "1 if Ambient texture bound, else 0"},
  // Environment / IBL
  {"envDiffuse",          UniformSource::EnvDiffuse,          X3DFieldType::SFNode,    false,
   "EnvironmentLightDesc.diffuseTexture cubemap"},
  {"envSpecular",         UniformSource::EnvSpecular,         X3DFieldType::SFNode,    false,
   "EnvironmentLightDesc.specularTexture cubemap"},
  {"envSH",               UniformSource::EnvSH,               X3DFieldType::MFColor,   false,
   "irradianceCoefficients(EnvironmentLightDesc), nine RGB"},
  {"brdfLUT",             UniformSource::BrdfLUT,             X3DFieldType::SFNode,    false,
   "consumer-managed BRDF integration LUT"},
  {"envIntensity",        UniformSource::EnvIntensity,        X3DFieldType::SFFloat,   false,
   "EnvironmentLightDesc.intensity"},
  {"envRotation",         UniformSource::EnvRotation,         X3DFieldType::SFVec4f,   false,
   "EnvironmentLightDesc.environmentToWorld rotation (quaternion)"},
  // Fog
  {"fogColor",            UniformSource::FogColor,            X3DFieldType::SFColor,   false,
   "FogDesc.color"},
  {"fogType",             UniformSource::FogType,             X3DFieldType::SFInt32,   false,
   "FogDesc.fogType enum (LINEAR=0, EXPONENTIAL=1)"},
  {"fogRange",            UniformSource::FogRange,            X3DFieldType::SFFloat,   false,
   "FogDesc.visibilityRange / max fog distance"},
  {"fogVisibilityRange",  UniformSource::FogVisibilityRange,  X3DFieldType::SFFloat,   false,
   "FogDesc.visibilityRange"},
  // Clip planes
  {"numClipPlanes",       UniformSource::NumClipPlanes,       X3DFieldType::SFInt32,   false,
   "active ClipPlane count"},
  {"clipPlane",           UniformSource::ClipPlane,           X3DFieldType::SFVec4f,   true,
   "ClipPlane equation (ax+by+cz+d=0, eye-space)"},
  // Per-frame / viewport
  {"time",                UniformSource::Time,                X3DFieldType::SFFloat,   false,
   "wall-clock seconds since viewer start"},
  {"viewportSize",        UniformSource::ViewportSize,        X3DFieldType::SFVec2f,   false,
   "viewport width/height in pixels"},
  {"nearFar",             UniformSource::NearFar,             X3DFieldType::SFVec2f,   false,
   "CameraDesc.nearPlane, farPlane"},
};

// Names that scenes written for other browsers use. An alias of a struct
// member names the member; `[]` stands for an element index.
struct AliasEntry {
  std::string_view name;
  UniformSource source;
};

inline constexpr AliasEntry kAliases[] = {
  // X3DOM
  {"viewProjectionMatrix", UniformSource::ViewProjectionMatrix},
  {"viewMatrixInverse", UniformSource::InverseViewMatrix},
  {"eyePosition", UniformSource::EyePosition},
  // Castle Model Viewer
  {"castle_ModelViewMatrix", UniformSource::ModelViewMatrix},
  {"castle_ProjectionMatrix", UniformSource::ProjectionMatrix},
  {"castle_NormalMatrix", UniformSource::NormalMatrix},
  // OpenGL 2 built-ins (ShaderTranslate declares them under these names)
  {"gl_ModelViewMatrix", UniformSource::ModelViewMatrix},
  {"gl_ProjectionMatrix", UniformSource::ProjectionMatrix},
  {"gl_ModelViewProjectionMatrix", UniformSource::ModelViewProjectionMatrix},
  {"gl_NormalMatrix", UniformSource::NormalMatrix},
  {"gl_TextureMatrix[]", UniformSource::StageMatrix},
  // X_ITE. Its light and fog types count from 1, with 0 for none.
  {"x3d_ModelViewMatrix", UniformSource::ModelViewMatrix},
  {"x3d_ProjectionMatrix", UniformSource::ProjectionMatrix},
  {"x3d_NormalMatrix", UniformSource::NormalMatrix},
  {"x3d_ViewMatrix", UniformSource::ViewMatrix},
  {"x3d_CameraSpaceMatrix", UniformSource::InverseViewMatrix},
  {"x3d_EyeMatrix", UniformSource::Identity},
  {"x3d_Viewport", UniformSource::Viewport},
  {"x3d_AlphaCutoff", UniformSource::AlphaCutoff},
  {"x3d_Exposure", UniformSource::One},
  {"x3d_NumLights", UniformSource::NumLights},
  {"x3d_LightSource[].type", UniformSource::LightKind},
  {"x3d_LightSource[].color", UniformSource::LightPlainColor},
  {"x3d_LightSource[].intensity", UniformSource::LightIntensity},
  {"x3d_LightSource[].ambientIntensity", UniformSource::LightAmbientIntensity},
  {"x3d_LightSource[].attenuation", UniformSource::LightAttenuation},
  {"x3d_LightSource[].location", UniformSource::LightLocation},
  {"x3d_LightSource[].direction", UniformSource::LightDirection},
  {"x3d_LightSource[].radius", UniformSource::LightRadius},
  {"x3d_LightSource[].beamWidth", UniformSource::LightBeamWidth},
  {"x3d_LightSource[].cutOffAngle", UniformSource::LightCutOffAngle},
  {"x3d_LightSource[].matrix", UniformSource::LightMatrix},
  {"x3d_LightType[]", UniformSource::LightKind},
  {"x3d_LightColor[]", UniformSource::LightPlainColor},
  {"x3d_LightIntensity[]", UniformSource::LightIntensity},
  {"x3d_LightAmbientIntensity[]", UniformSource::LightAmbientIntensity},
  {"x3d_LightAttenuation[]", UniformSource::LightAttenuation},
  {"x3d_LightLocation[]", UniformSource::LightLocation},
  {"x3d_LightDirection[]", UniformSource::LightDirection},
  {"x3d_LightRadius[]", UniformSource::LightRadius},
  {"x3d_LightBeamWidth[]", UniformSource::LightBeamWidth},
  {"x3d_LightCutOffAngle[]", UniformSource::LightCutOffAngle},
  {"x3d_LightMatrix[]", UniformSource::LightMatrix},
  {"x3d_Material.ambientIntensity", UniformSource::AmbientIntensity},
  {"x3d_Material.diffuseColor", UniformSource::DiffuseColor},
  {"x3d_Material.specularColor", UniformSource::SpecularColor},
  {"x3d_Material.emissiveColor", UniformSource::EmissiveColor},
  {"x3d_Material.shininess", UniformSource::Shininess},
  {"x3d_Material.baseColor", UniformSource::BaseColor},
  {"x3d_Material.metallic", UniformSource::Metallic},
  {"x3d_Material.roughness", UniformSource::Roughness},
  {"x3d_Material.occlusionStrength", UniformSource::OcclusionStrength},
  {"x3d_Material.normalScale", UniformSource::NormalScale},
  {"x3d_Material.transparency", UniformSource::Transparency},
  {"x3d_FrontMaterial.ambientIntensity", UniformSource::AmbientIntensity},
  {"x3d_FrontMaterial.diffuseColor", UniformSource::DiffuseColor},
  {"x3d_FrontMaterial.specularColor", UniformSource::SpecularColor},
  {"x3d_FrontMaterial.emissiveColor", UniformSource::EmissiveColor},
  {"x3d_FrontMaterial.shininess", UniformSource::Shininess},
  {"x3d_FrontMaterial.transparency", UniformSource::Transparency},
  {"x3d_Fog.type", UniformSource::FogKind},
  {"x3d_Fog.color", UniformSource::FogColor},
  {"x3d_Fog.visibilityRange", UniformSource::FogVisibilityRange},
  {"x3d_Fog.matrix", UniformSource::FogMatrix},
  {"x3d_FogType", UniformSource::FogKind},
  {"x3d_FogColor", UniformSource::FogColor},
  {"x3d_FogVisibilityRange", UniformSource::FogVisibilityRange},
  {"x3d_FogMatrix", UniformSource::FogMatrix},
  {"x3d_NumClipPlanes", UniformSource::NumClipPlanes},
  {"x3d_ClipPlane[]", UniformSource::ClipPlane},
  {"x3d_PointProperties.pointSizeScaleFactor", UniformSource::PointSizeScale},
  {"x3d_PointProperties.pointSizeMinValue", UniformSource::PointSizeMin},
  {"x3d_PointProperties.pointSizeMaxValue", UniformSource::PointSizeMax},
  {"x3d_PointProperties.attenuation", UniformSource::PointAttenuation},
  {"x3d_FillProperties.filled", UniformSource::Filled},
  {"x3d_FillProperties.hatched", UniformSource::Hatched},
  {"x3d_FillProperties.hatchColor", UniformSource::HatchColor},
  {"x3d_NumTextures", UniformSource::NumTextures},
  {"x3d_TextureMatrix[]", UniformSource::StageMatrix},
  {"x3d_Texture2D[]", UniformSource::StageTexture},
  {"x3d_Texture3D[]", UniformSource::StageTexture},
  {"x3d_TextureCube[]", UniformSource::StageTexture},
  {"x3d_CubeMapTexture[]", UniformSource::StageTexture},
};

struct NamedUniform {
  UniformSource source = UniformSource::Unrecognized;
  std::uint32_t index = 0; // the element an array name selects
};

/// What a uniform name stands for, as glGetActiveUniform spells it
/// (`lightColor[0]`, `x3d_LightSource[2].color`): a kVocabulary name or an
/// alias. Unrecognized when it is neither.
constexpr NamedUniform findUniform(std::string_view name) {
  NamedUniform found;
  // Leave out the first element index: "a[12].b" compares as "a[].b".
  std::string_view head = name, tail;
  bool indexed = false;
  if (const auto open = name.find('['); open != std::string_view::npos) {
    const auto close = name.find(']', open);
    if (close == std::string_view::npos || close == open + 1 || close > open + 6) return found;
    for (std::size_t i = open + 1; i < close; ++i) {
      if (name[i] < '0' || name[i] > '9') return found;
      found.index = found.index * 10 + static_cast<std::uint32_t>(name[i] - '0');
    }
    head = name.substr(0, open);
    tail = name.substr(close + 1);
    indexed = true;
  }
  if (tail.empty())
    for (const VocabEntry &e : kVocabulary)
      if (e.name == head && (!indexed || e.is_array || e.source == UniformSource::EnvSH)) {
        found.source = e.source;
        return found;
      }
  for (const AliasEntry &e : kAliases) {
    const auto open = e.name.find("[]");
    const bool array = open != std::string_view::npos;
    const std::string_view first = e.name.substr(0, open);
    const std::string_view rest = array ? e.name.substr(open + 2) : std::string_view{};
    // `x3d_ClipPlane` alone also names the array.
    if (first == head && rest == tail && (array || !indexed)) {
      found.source = e.source;
      return found;
    }
  }
  found.index = 0;
  return found;
}

} // namespace x3d::runtime::extract::vocab
#endif // X3D_RUNTIME_EXTRACT_SHADER_UNIFORM_VOCABULARY_HPP
