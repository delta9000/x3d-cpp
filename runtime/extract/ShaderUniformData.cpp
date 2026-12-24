#include "ShaderUniformData.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <optional>
#include <type_traits>
#include <unordered_map>
#include <variant>
#include <vector>

namespace x3d::runtime::extract {

namespace {

using S = vocab::UniformSource;
using Slot = TextureRef::Slot;

// One value of a uniform: up to a 4x4 matrix, columns first. A program value
// that holds no component leaves the uniform as it was.
struct Value {
  std::array<float, 16> f{};
  std::uint32_t columns = 1, rows = 0;
};

Value scalar(float v) { return {{v}, 1, 1}; }
Value vec(const SFVec3f &v) { return {{v.x, v.y, v.z}, 1, 3}; }
Value color(const SFColor &v) { return {{v.r, v.g, v.b}, 1, 3}; }
Value vec4(float x, float y, float z, float w) { return {{x, y, z, w}, 1, 4}; }
Value matrix(const Mat4 &m) { return {m.m, 4, 4}; }

SFVec3f normalized(const SFVec3f &v) {
  const float length = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return length > 0 ? SFVec3f{v.x / length, v.y / length, v.z / length} : v;
}

Mat4 transposed(const Mat4 &m) {
  Mat4 r;
  for (std::size_t c = 0; c < 4; ++c)
    for (std::size_t k = 0; k < 4; ++k) r.m[c * 4 + k] = m.m[k * 4 + c];
  return r;
}

Mat4 linearPart(Mat4 m) {
  for (const std::size_t i : {3u, 7u, 11u, 12u, 13u, 14u}) m.m[i] = 0;
  m.m[15] = 1;
  return m;
}

const TextureRef *slotTexture(const MaterialDesc &material, Slot slot) {
  const auto it = std::ranges::find(material.textures, slot, &TextureRef::slot);
  return it == material.textures.end() ? nullptr : &*it;
}

std::optional<Slot> slotOf(S source) {
  switch (source) {
    case S::BaseColorTex: case S::HasBaseColorTex: return Slot::BaseColor;
    case S::DiffuseTex: case S::HasDiffuseTex: return Slot::Diffuse;
    case S::SpecularTex: case S::HasSpecularTex: return Slot::Specular;
    case S::EmissiveTex: case S::HasEmissiveTex: return Slot::Emissive;
    case S::NormalTex: case S::HasNormalTex: return Slot::Normal;
    case S::OcclusionTex: case S::HasOcclusionTex: return Slot::Occlusion;
    case S::MetallicRoughnessTex: case S::HasMetallicRoughnessTex: return Slot::MetallicRoughness;
    case S::ShininessTex: case S::HasShininessTex: return Slot::Shininess;
    case S::AmbientTex: case S::HasAmbientTex: return Slot::Ambient;
    default: return std::nullopt;
  }
}

// Texture `stage` of Appearance.texture: a stage of a MultiTexture, or the
// texture itself.
const TextureRef *stageTexture(const MaterialDesc &material, std::size_t stage) {
  for (const TextureRef &t : material.textures) {
    if (!t.appearanceTexture) continue;
    if (t.source == TextureRef::Source::Multi)
      return stage < t.multiStages.size() ? &t.multiStages[stage] : nullptr;
    if (stage-- == 0) return &t;
  }
  return nullptr;
}

class Sources {
public:
  Sources(const ShaderPlacement &placement, const ShaderFrame &frame)
      : p_(placement), f_(frame), material_(placement.item.material) {
    projection_ = frame.projection;
    if (frame.depth[0] != 0)
      for (std::size_t c = 0; c < 4; ++c)
        projection_.m[c * 4 + 2] =
            (frame.projection.m[c * 4 + 2] - frame.depth[1] * frame.projection.m[c * 4 + 3]) /
            frame.depth[0];
    modelView_ = frame.view * placement.worldTransform;
    viewInverse_ = frame.view.inverse();
    for (const std::size_t i : placement.lit) {
      if (lights_.size() == kMaxShaderLights) break;
      if (i < placement.lights.size()) lights_.push_back(&placement.lights[i]);
    }
    if (frame.headlight && lights_.size() < kMaxShaderLights) {
      headlight_.worldDirection =
          normalized(viewInverse_.transformDirection(SFVec3f{0, 0, -1}));
      lights_.push_back(&headlight_);
    }
  }

  /// Element `index` of a source; nullopt when the scene has no such value.
  std::optional<Value> value(S source, std::uint32_t index) const {
    if (const LightDesc *l = index < lights_.size() ? lights_[index] : nullptr)
      if (const auto v = light(source, *l)) return v;
    if (const auto slot = slotOf(source)) return scalar(slotTexture(material_, *slot) ? 1.0f : 0.0f);
    if (index != 0 && source != S::ClipPlane && source != S::StageMatrix) return std::nullopt;
    const PointPropertiesDesc &point = material_.point;
    switch (source) {
      case S::ModelViewMatrix: return matrix(modelView_);
      case S::ProjectionMatrix: return matrix(projection_);
      case S::NormalMatrix: return matrix(transposed(linearPart(modelView_).inverse()));
      case S::ModelViewProjectionMatrix: return matrix(projection_ * modelView_);
      case S::ModelMatrix: return matrix(p_.worldTransform);
      case S::ViewMatrix: return matrix(f_.view);
      case S::ViewProjectionMatrix: return matrix(projection_ * f_.view);
      case S::InverseViewMatrix: return matrix(viewInverse_);
      case S::EyePosition: return vec(viewInverse_.transformPoint(SFVec3f{0, 0, 0}));
      // The mesh's texture coordinates already hold the texture transform.
      case S::TextureMatrix: case S::StageMatrix: case S::Identity: return matrix(Mat4::identity());
      case S::NumLights: return scalar(static_cast<float>(lights_.size()));
      case S::BaseColor: return color(material_.physical.baseColor);
      case S::DiffuseColor: return color(material_.phong.diffuse);
      case S::SpecularColor: return color(material_.phong.specular);
      case S::EmissiveColor: return color(material_.emissive);
      case S::Metallic: return scalar(material_.physical.metallic);
      case S::Roughness: return scalar(material_.physical.roughness);
      case S::Shininess: return scalar(material_.phong.shininess);
      case S::AmbientIntensity: return scalar(material_.phong.ambientIntensity);
      case S::OcclusionStrength:
        return scalar(material_.model == MaterialModel::Physical ? material_.physical.occlusionStrength
                                                                : material_.phong.occlusionStrength);
      case S::NormalScale: return scalar(material_.normalScale);
      case S::Transparency: return scalar(material_.transparency);
      case S::AlphaMode: return scalar(static_cast<float>(material_.alphaMode));
      case S::AlphaCutoff: return scalar(material_.alphaCutoff);
      case S::FogColor: return color(f_.fog.color);
      case S::FogType: return scalar(static_cast<float>(f_.fog.fogType));
      case S::FogKind:
        return scalar(f_.fog.visibilityRange > 0 ? static_cast<float>(f_.fog.fogType) + 1 : 0.0f);
      case S::FogRange: case S::FogVisibilityRange: return scalar(f_.fog.visibilityRange);
      case S::FogMatrix: return matrix(linearPart(f_.fog.worldToFogDistance) * linearPart(viewInverse_));
      case S::Time: return scalar(static_cast<float>(f_.time));
      case S::ViewportSize: return Value{{f_.viewport[2], f_.viewport[3]}, 1, 2};
      case S::Viewport:
        return vec4(f_.viewport[0], f_.viewport[1], f_.viewport[2], f_.viewport[3]);
      case S::NearFar: return Value{{f_.nearPlane, f_.farPlane}, 1, 2};
      case S::NumClipPlanes: return scalar(static_cast<float>(p_.item.clipPlanes.size));
      case S::ClipPlane: return clipPlane(index);
      case S::One: return scalar(1);
      case S::PointSizeScale: return scalar(point.pointSizeScaleFactor);
      case S::PointSizeMin: return scalar(point.pointSizeMinValue);
      case S::PointSizeMax: return scalar(point.pointSizeMaxValue);
      case S::PointAttenuation: return vec(point.attenuation);
      case S::Filled: return scalar(material_.fill.filled ? 1.0f : 0.0f);
      case S::Hatched: return scalar(material_.fill.hatched ? 1.0f : 0.0f);
      case S::HatchColor: return color(material_.fill.hatchColor);
      case S::NumTextures: {
        std::uint32_t count = 0;
        while (count < kMaxShaderTextures && stageTexture(material_, count)) ++count;
        return scalar(static_cast<float>(count));
      }
      default: return std::nullopt;
    }
  }

private:
  std::optional<Value> light(S source, const LightDesc &l) const {
    switch (source) {
      case S::LightType: return scalar(static_cast<float>(l.type));
      case S::LightKind: return scalar(static_cast<float>(l.type) + 1);
      case S::LightColor:
        return color({l.color.r * l.intensity, l.color.g * l.intensity, l.color.b * l.intensity});
      case S::LightPlainColor: return color(l.color);
      case S::LightIntensity: return scalar(l.intensity);
      case S::LightDirection: return vec(normalized(f_.view.transformDirection(l.worldDirection)));
      case S::LightLocation: return vec(f_.view.transformPoint(l.worldLocation));
      case S::LightAttenuation: return vec(l.attenuation);
      case S::LightRadius: return scalar(l.radius);
      case S::LightAmbientIntensity: return scalar(l.ambientIntensity);
      case S::LightBeamWidth: return scalar(l.beamWidth);
      case S::LightCutOffAngle: return scalar(l.cutOffAngle);
      case S::LightMatrix: return matrix(linearPart(l.worldToFalloff) * linearPart(viewInverse_));
      default: return std::nullopt;
    }
  }

  // An unused plane reads as X_ITE's x3d_NoneClipPlane, which ends its list.
  std::optional<Value> clipPlane(std::uint32_t index) const {
    if (index >= p_.item.clipPlanes.size) return vec4(88, 51, 68, 33);
    const SFVec4f eye = transformPlane(f_.view, p_.item.clipPlanes.items[index].planeWorld);
    return vec4(eye.x, eye.y, eye.z, eye.w);
  }

  const ShaderPlacement &p_;
  const ShaderFrame &f_;
  const MaterialDesc &material_;
  Mat4 projection_, modelView_, viewInverse_;
  LightDesc headlight_;
  std::vector<const LightDesc *> lights_;
};

// A field value in the form glUniform* takes, with its GLSL type.
struct PackedField {
  Value value;
  ShaderScalar scalar = ShaderScalar::Float;
};

PackedField fieldValue(const X3DFieldValue &from) {
  return std::visit(
      [](const auto &x) -> PackedField {
        using T = std::decay_t<decltype(x)>;
        if constexpr (std::is_same_v<T, float>) return {scalar(x)};
        else if constexpr (std::is_same_v<T, SFColor>) return {color(x)};
        else if constexpr (std::is_same_v<T, SFColorRGBA>) return {vec4(x.r, x.g, x.b, x.a)};
        else if constexpr (std::is_same_v<T, SFVec2f>) return {Value{{x.x, x.y}, 1, 2}};
        else if constexpr (std::is_same_v<T, SFVec3f>) return {vec(x)};
        else if constexpr (std::is_same_v<T, SFVec4f>) return {vec4(x.x, x.y, x.z, x.w)};
        else if constexpr (std::is_same_v<T, bool>) return {scalar(x ? 1.0f : 0.0f), ShaderScalar::Bool};
        else if constexpr (std::is_same_v<T, SFMatrix3f> || std::is_same_v<T, SFMatrix4f>) {
          // GLSL column i is row i as authored: X3D multiplies row vectors.
          constexpr std::uint32_t n = std::is_same_v<T, SFMatrix3f> ? 3 : 4;
          Value v;
          v.columns = v.rows = n;
          for (std::uint32_t i = 0; i < n; ++i)
            for (std::uint32_t j = 0; j < n; ++j) v.f[i * n + j] = x.matrix[i][j];
          return {v};
        } else return {};
      },
      from.value);
}

class UniformWriter {
public:
  explicit UniformWriter(std::span<std::byte> out) : out_(out) {}

  void host(const ShaderFrame &frame) {
    const float values[8] = {frame.depth[0], frame.depth[1], frame.targetHeight, 0,
                             std::max(frame.viewport[2], 1.0f), std::max(frame.viewport[3], 1.0f), 0, 0};
    std::memcpy(out_.data(), values, sizeof values);
  }

  /// Store element `element`. A 4x4 value also feeds a mat3.
  bool put(const TranslatedUniform &u, std::uint32_t element, const Value &v) {
    if (v.rows < u.rows || v.columns < u.columns || (v.columns == 1) != (u.columns == 1)) return false;
    if (v.columns == 1 && v.rows != u.rows) return false;
    for (std::uint32_t c = 0; c < u.columns; ++c)
      for (std::uint32_t r = 0; r < u.rows; ++r)
        word(u, element, c, r, bits(u.scalar, v.f[c * v.rows + r]));
    return true;
  }
  void integer(const TranslatedUniform &u, std::uint32_t element, std::int32_t v) {
    word(u, element, 0, 0, u.scalar == ShaderScalar::Bool ? (v != 0) : static_cast<std::uint32_t>(v));
  }

private:
  static std::uint32_t bits(ShaderScalar scalar, float v) {
    if (scalar == ShaderScalar::Bool) return v != 0;
    std::uint32_t word = 0;
    if (scalar == ShaderScalar::Float) {
      std::memcpy(&word, &v, sizeof word);
      return word;
    }
    // Saturate: a float beyond the integer has no conversion.
    const double d = std::isnan(v) ? 0.0 : static_cast<double>(v);
    const auto i = static_cast<std::int64_t>(std::clamp(d, -2147483648.0, 4294967295.0));
    return static_cast<std::uint32_t>(i);
  }
  void word(const TranslatedUniform &u, std::uint32_t element, std::uint32_t column, std::uint32_t row,
            std::uint32_t bits) {
    const std::size_t at = u.offset + std::size_t{element} * u.arrayStride +
                           std::size_t{column} * u.columnStride + row * std::size_t{4};
    std::memcpy(out_.data() + at, &bits, sizeof bits);
  }

  std::span<std::byte> out_;
};

// The author's field value. False when it does not have the uniform's type, as
// glUniform* then leaves the uniform alone.
bool putField(UniformWriter &out, const TranslatedUniform &u, const ShaderFieldBinding &field) {
  const std::uint32_t room = std::max(u.count, 1u);
  const auto put = [&](std::uint32_t element, const X3DFieldValue &from) {
    if (const int *i = std::get_if<int>(&from.value)) {
      if (u.scalar == ShaderScalar::Float || u.columns * u.rows != 1) return false;
      out.integer(u, element, *i);
      return true;
    }
    const PackedField v = fieldValue(from);
    const bool floats = v.scalar == ShaderScalar::Float;
    if (floats && u.scalar != ShaderScalar::Float && u.scalar != ShaderScalar::Bool) return false;
    if (!floats && u.scalar == ShaderScalar::Float) return false;
    return v.value.columns == u.columns && v.value.rows == u.rows && out.put(u, element, v.value);
  };
  if (field.elements.empty()) return put(0, field.value);
  bool any = false;
  for (std::uint32_t i = 0; i < room && i < field.elements.size(); ++i)
    any = put(i, field.elements[i]) || any;
  return any;
}

} // namespace

void fillShaderUniforms(const ShaderTranslation &translation, const ShaderPlacement &placement,
                        const ShaderFrame &frame, std::span<std::byte> out) {
  if (out.size() < translation.uniformBytes || translation.uniformBytes < 32) return;
  std::fill(out.begin(), out.end(), std::byte{0});
  UniformWriter writer(out);
  writer.host(frame);
  const Sources sources(placement, frame);
  static const ShaderProgramDesc kNone;
  const ShaderProgramDesc &program =
      placement.item.shaderProgram ? *placement.item.shaderProgram : kNone;
  std::unordered_map<std::string_view, const ShaderFieldBinding *> fields;
  for (const ShaderFieldBinding &f : program.fields) fields.emplace(f.name, &f);

  for (const TranslatedUniform &u : translation.uniforms) {
    if (!u.initial.empty()) {
      Value v;
      v.columns = u.columns;
      v.rows = u.rows;
      std::copy_n(u.initial.begin(), std::min(u.initial.size(), v.f.size()), v.f.begin());
      writer.put(u, 0, v);
    }
    if (!u.field.empty()) {
      if (const auto f = fields.find(u.field); f != fields.end()) putField(writer, u, *f->second);
      continue;
    }
    if (u.source == S::Unrecognized) continue;
    // No source has more elements than there are lights.
    const std::uint32_t elements = std::min<std::uint32_t>(std::max(u.count, 1u), 32);
    for (std::uint32_t i = 0; i < elements; ++i)
      if (const auto v = sources.value(u.source, u.index + i)) writer.put(u, i, *v);
  }
}

const TextureRef *shaderTexture(const TranslatedTexture &texture, const ShaderProgramDesc &program,
                                const MaterialDesc *material) {
  const TextureRef *found = nullptr;
  if (!texture.field.empty()) {
    const auto f = std::ranges::find(program.fields, texture.field, &ShaderFieldBinding::name);
    if (f != program.fields.end() && texture.element < f->textures.size())
      found = &f->textures[texture.element];
  } else if (material) {
    if (const auto slot = slotOf(texture.source)) found = slotTexture(*material, *slot);
    else if (texture.source == S::StageTexture) found = stageTexture(*material, texture.element);
  }
  if (!found) return nullptr;
  // Annex I Table I.2: a sampler reads only its own kind of texture. A
  // MultiTexture gives its first stage.
  if (found->source == TextureRef::Source::Multi)
    found = found->multiStages.empty() ? nullptr : &found->multiStages.front();
  if (!found) return nullptr;
  using D = TranslatedTexture::Dimension;
  const D dimension = found->source == TextureRef::Source::Cube    ? D::Cube
                      : found->source == TextureRef::Source::Tex3D ? D::Tex3D
                                                                   : D::Tex2D;
  return dimension == texture.dimension ? found : nullptr;
}

} // namespace x3d::runtime::extract
