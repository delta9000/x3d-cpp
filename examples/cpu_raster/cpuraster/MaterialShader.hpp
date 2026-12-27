// CPU implementations of the Phong, Physical, and Unlit material shaders.
// Colour-space policy: ADR-0027.
// Factories capture resolved materials, lights, and textures by value.
#ifndef X3D_CPURASTER_MATERIAL_SHADER_HPP
#define X3D_CPURASTER_MATERIAL_SHADER_HPP

#include "EnvironmentLight.hpp"
#include "RenderItem.hpp"
#include "Rasterizer.hpp"
#include "Texture.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <memory>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace x3d::cpuraster {

namespace ex = x3d::runtime::extract;

// A light reduced to what the lit/pbr shaders consume, in eye space, with the
// raw RGB color and separate direct intensity. Mirrors the PoC's EyeLight,
// extended to carry positional (PointLight/SpotLight) lights as well as
// directional ones.
//
//   * Directional (positional=false): `dirEye` is the eye-space direction of
//     travel; the light vector L = normalize(-dirEye) is constant per fragment.
//   * Positional (positional=true): `posEye` is the eye-space light position;
//     per fragment L = normalize(posEye - fragPosEye), with X3D distance
//     attenuation 1/max(c0 + c1·d + c2·d², 1) and no contribution past
//     `radius`.
//   * Spot (isSpot=true): additionally cones the contribution about
//   `spotDirEye`
//     (eye-space beam axis, direction of travel) — full inside `beamWidth`,
//     linear falloff to zero at `cutOffAngle` (radians).
// X3D 4.1 EnvironmentLight (image-based lighting) as the shaders see it. The
// linear values serve the Physical model; the display (sRGB-encoded) ones the
// Phong model, which shades in display space (ADR-0027).
struct EnvironmentEyeLight {
  // Eye-space direction -> specular cube direction, and -> the frame of the
  // irradiance coefficients (ex::environmentDirection, ex::irradianceDirection).
  std::function<glsl::vec3(const glsl::vec3 &)> toEnvironment;
  std::function<glsl::vec3(const glsl::vec3 &)> toIrradiance;
  bool hasIrradiance = false;
  std::array<glsl::vec3, 9> irradiance{}; // ex::irradianceCoefficients, linear.
  // The specular cube map: linear (sRGB-decoded) and display samplers.
  Texture specularLinear, specularDisplay;
  bool hasSpecular() const { return specularLinear.isCube(); }
  // Irradiance / pi toward eye-space direction `dEye` (linear; zero without a
  // diffuse source).
  glsl::vec3 irradianceAt(const glsl::vec3 &dEye) const {
    if (!hasIrradiance) return glsl::vec3(0.0f);
    std::array<SFVec3f, 9> c;
    for (int k = 0; k < 9; ++k) c[k] = irradiance[k].toSF();
    return glsl::vec3(ex::evalIrradiance(c, glsl::normalize(toIrradiance(dEye)).toSF()));
  }
};

struct EyeLight {
  glsl::vec3 dirEye{0, 0, -1};
  glsl::vec3 color{1, 1, 1};
  // §17.2.2.4 per-light ambientIntensity. Scales only the ambient term, gated
  // by attenuation/spot like the rest of the light's contribution.
  float ambientIntensity = 0.0f;
  bool positional = false;
  glsl::vec3 posEye{0, 0, 0};
  x3d::runtime::Mat4 eyeToFalloff = x3d::runtime::Mat4::identity();
  glsl::vec3 attenuation{1, 0, 0}; // X3D (c0,c1,c2)
  float radius = 100.0f;
  bool isSpot = false;
  glsl::vec3 spotDirEye{0, 0, -1};
  float beamWidth = 1.5708f;
  float cutOffAngle = 0.7854f;
  std::function<float(const glsl::vec3 &posEye, const glsl::vec3 &normalEye)> shadowVisibility;
  float intensity = 1; // Direct emission; ambientIntensity is independent.
  // §42 texture projector (ADR-0061): the texel filtering the light colour at
  // an eye-space point; false outside the projection volume. Empty for lights.
  std::function<bool(const glsl::vec3 &, glsl::vec3 &)> projected;
  // X3D 4.1 EnvironmentLight: set for an image-based light (none of the
  // direction/position fields apply).
  std::shared_ptr<const EnvironmentEyeLight> environment;
};

// The selected Fog or LocalFog. Transform the eye-space displacement into
// the scaled fog frame before comparing it with visibilityRange.
struct FogParams {
  glsl::vec3 color{1, 1, 1};
  int type = 0; // 0 = LINEAR, 1 = EXPONENTIAL.
  float visibilityRange = 0.0f;
  x3d::runtime::Mat4 eyeToFogDistance = x3d::runtime::Mat4::identity();
};

namespace detail {
// §17 Table 17.5 fogInterpolant(d) then applyFog. d = eye-space distance to the
// viewer, V = visibilityRange. LINEAR: f = (V-d)/V for d<V else 0. EXPONENTIAL:
// f = exp(-d/(V-d)) for d<V else 0. result = f*color + (1-f)*fogColor. A
// non-positive V disables fog entirely (returns `color` unchanged).
inline glsl::vec3 applyFog(const glsl::vec3 &color, float d,
                           const FogParams &fog) {
  const float V = fog.visibilityRange;
  if (V <= 0.0f) return color; // fog disabled.
  float f = 0.0f;              // d >= V => fully fogged.
  if (d < V)
    f = (fog.type == 1) ? std::exp(-d / (V - d)) : (V - d) / V;
  return color * f + fog.color * (1.0f - f);
}
// The fog step of every model. §24.4.3: an authored FogCoordinate depth (the
// interpolated per-vertex value, in [0,1]) replaces the depth derived from the
// viewer distance and visibilityRange: the fragment is blended `depth` of the
// way to the fog colour, whatever the fog type. Fog with a non-positive
// visibilityRange stays disabled.
inline glsl::vec3 applyFog(const glsl::vec3 &color, const FragmentInput &f,
                           const FogParams &fog) {
  if (fog.visibilityRange <= 0.0f) return color;
  if (f.fogDepth < 0.0f) {
    const auto offset = fog.eyeToFogDistance.transformDirection(f.posEye.toSF());
    return applyFog(color, glsl::length(glsl::vec3(offset)), fog);
  }
  const float depth = std::min(f.fogDepth, 1.0f);
  return color * (1.0f - depth) + fog.color * depth;
}
// Resolve a light at a fragment: returns false when the light does not reach it
// (beyond `radius`, or outside the spot `cutOffAngle`). On success sets `L` (unit
// vector from the fragment toward the light) and `atten` (the scalar multiplier
// folding distance attenuation and any spot-cone falloff).
inline bool resolveLight(const EyeLight &Lt, const glsl::vec3 &posEye,
                         glsl::vec3 &L, float &atten, const glsl::vec3 &normalEye = {}) {
  if (!Lt.positional) {
    L = glsl::normalize(-Lt.dirEye);
    atten = Lt.shadowVisibility ? Lt.shadowVisibility(posEye, normalEye) : 1.0f;
    return true;
  }
  const glsl::vec3 toLight = Lt.posEye - posEye;
  const float dist = glsl::length(toLight);
  L = (dist > 1e-6f) ? toLight * (1.0f / dist) : glsl::vec3{0, 0, 1};
  const auto fromLight = Lt.eyeToFalloff.transformDirection((-toLight).toSF());
  const auto axis = Lt.eyeToFalloff.transformDirection(Lt.spotDirEye.toSF());
  atten = ex::positionalLightFalloff(fromLight, Lt.radius, Lt.attenuation.toSF(),
                                   Lt.isSpot ? &axis : nullptr, Lt.beamWidth, Lt.cutOffAngle);
  if (atten <= 0.0f) return false;
  if (Lt.shadowVisibility)
    atten *= Lt.shadowVisibility(posEye, normalEye);
  return true;
}
// The light's colour at a fragment: its colour, filtered by the projected
// texel for a texture projector (false outside the projection volume).
inline bool lightColorAt(const EyeLight &Lt, const glsl::vec3 &posEye,
                         glsl::vec3 &color) {
  color = Lt.color;
  if (!Lt.projected) return true;
  glsl::vec3 texel;
  if (!Lt.projected(posEye, texel)) return false;
  color = color * texel;
  return true;
}
} // namespace detail

struct TextureCoordinates {
  int channel = 0;
  bool hasGenerator = false;
  ex::TexCoordGenDesc generator;
  ex::TextureTransform2DParams generatedTransform;
  // §34 cube-map lookup inputs (generator and 3D texture transform) for
  // ex::cubeLookupDirection; null for other textures.
  std::shared_ptr<const ex::TextureRef> cube;
  TextureCoordinates() = default;
  explicit TextureCoordinates(const ex::TextureRef &r)
      : channel(r.channel), hasGenerator(r.hasTexCoordGen),
        generator(r.texCoordGen), generatedTransform(r.generatedTransform) {
    if (r.source == ex::TextureRef::Source::Cube) {
      auto c = std::make_shared<ex::TextureRef>();
      c->source = r.source;
      c->hasTexCoordGen = r.hasTexCoordGen;
      c->texCoordGen = r.texCoordGen;
      c->texture3DMatrix = r.texture3DMatrix;
      cube = std::move(c);
    }
  }
};
struct TextureSampleCoordinates {
  glsl::vec2 uv, dx, dy;
};

// The texture set a material can bind, pre-resolved to CPU samplers with the
// correct color space per slot (matches the PoC's sRGB-vs-linear bind rules).
struct MaterialTextures {
  Texture base;      // Stable sampler binding for interpreted author shaders.
  Texture normal;    // Normal map — linear.
  Texture emissive;  // Emissive — sRGB.
  Texture specular;  // Specular — sRGB.
  Texture mr;        // MetallicRoughness — G=roughness, B=metallic (linear).
  Texture occlusion; // Occlusion — R channel (linear); AO source (§12.4.6).
  Texture ambient, shininess;
  std::array<TextureCoordinates,
             static_cast<std::size_t>(ex::TextureRef::Slot::Ambient) + 1>
      coordinates;
  // §18.4.3 MultiTexture: the ordered stages bound to the base-colour slot,
  // combined by detail::combineBaseStages. A single texture is one stage.
  // MODULATE with a white FACTOR reduces to the
  // previous single-texture multiply, so a one-stage scene is unchanged.
  struct MultiStage {
    Texture tex;
    TextureCoordinates coordinates;
    std::string mode = "MODULATE"; // §18.4.3 mode; OpenGL TexEnv operator.
    std::optional<std::string> alphaMode;
    std::string source;            // DEFAULT/DIFFUSE/SPECULAR/FACTOR.
    std::string function;          // COMPLEMENT/ALPHAREPLICATE.
    glsl::vec4 factor{1, 1, 1, 1}; // MultiTexture color.rgb + alpha.
  };
  std::vector<MultiStage> baseStages;
};

namespace detail {
// Deterministic 3D gradient noise with Perlin's quintic interpolation.
// Table 18.6 specifies Perlin solid noise, but no seed or gradient table.
inline float perlinNoise(glsl::vec3 p, unsigned seed) {
  auto lattice = [](float x) {
    return static_cast<int>(std::floor(std::fmod(x, 256.0f)));
  };
  int ix = lattice(p.x), iy = lattice(p.y), iz = lattice(p.z);
  float x = p.x - std::floor(p.x), y = p.y - std::floor(p.y),
        z = p.z - std::floor(p.z);
  auto fade = [](float t) { return t * t * t * (t * (t * 6 - 15) + 10); };
  auto mix = [](float a, float b, float t) { return a + (b - a) * t; };
  auto grad = [seed](int a, int b, int c, float dx, float dy, float dz) {
    unsigned h = (static_cast<unsigned>(a) & 255u) * 374761393u ^
                 (static_cast<unsigned>(b) & 255u) * 668265263u ^
                 (static_cast<unsigned>(c) & 255u) * 2246822519u ^ seed;
    h = (h ^ (h >> 13)) * 1274126177u;
    h = (h ^ (h >> 16)) & 15u;
    float u = h < 8 ? dx : dy;
    float v = h < 4 ? dy : (h == 12 || h == 14 ? dx : dz);
    return ((h & 1u) ? -u : u) + ((h & 2u) ? -v : v);
  };
  float a[2];
  for (int k = 0; k < 2; ++k) {
    float b[2];
    for (int j = 0; j < 2; ++j)
      b[j] = mix(grad(ix, iy + j, iz + k, x, y - j, z - k),
                 grad(ix + 1, iy + j, iz + k, x - 1, y - j, z - k), fade(x));
    a[k] = mix(b[0], b[1], fade(y));
  }
  return mix(a[0], a[1], fade(z));
}

// §18.4.8 Table 18.6. Local modes use geometry coordinates, independently
// of the placement/camera. Refraction follows Snell's law (eta is the authored
// ratio); absent eta defaults to 1. Total internal reflection returns zero.
// The full (s, t, r) vector: 2D textures use (s, t); §34.2.2 environment
// textures look up the direction (s, t, r).
inline glsl::vec3 texCoordGenVec(ex::TexCoordGenMode mode,
                                 const glsl::vec3 &posEye,
                                 const glsl::vec3 &normalEye, bool frontFacing,
                                 const glsl::vec3 &posLocal = {},
                                 const glsl::vec3 &normalLocal = {0, 0, 1},
                                 const std::vector<float> &parameters = {}) {
  using Mode = ex::TexCoordGenMode;
  const auto facingNormal = [frontFacing](glsl::vec3 normal) {
    const auto n = glsl::normalize(normal);
    return frontFacing ? n : -n;
  };
  auto parameter = [&](std::size_t i, float fallback) {
    return i < parameters.size() ? parameters[i] : fallback;
  };
  switch (mode) {
  case Mode::SphereLocal:
    return facingNormal(normalLocal) * 0.5f + glsl::vec3(0.5f);
  case Mode::Coord:
    return posLocal;
  case Mode::Noise:
  case Mode::NoiseEye: {
    glsl::vec3 p = mode == Mode::Noise ? posLocal : posEye;
    p = p * glsl::vec3{parameter(0, 1), parameter(1, 1), parameter(2, 1)} +
        glsl::vec3{parameter(3, 0), parameter(4, 0), parameter(5, 0)};
    return {perlinNoise(p, 0), perlinNoise(p, 1013), perlinNoise(p, 2026)};
  }
  case Mode::SphereReflect:
  case Mode::SphereReflectLocal: {
    const bool local = mode == Mode::SphereReflectLocal;
    glsl::vec3 incident = glsl::normalize(
        local ? posLocal - glsl::vec3{parameter(1, 0), parameter(2, 0),
                                      parameter(3, 0)}
              : posEye);
    glsl::vec3 normal = -facingNormal(local ? normalLocal : normalEye);
    float eta = parameter(0, 1), d = glsl::dot(normal, incident);
    float k = 1 - eta * eta * (1 - d * d);
    return k < 0 ? glsl::vec3{}
                 : incident * eta - normal * (eta * d + std::sqrt(k));
  }
  case Mode::CameraSpaceNormal:
    return facingNormal(normalEye);
  case Mode::CameraSpacePosition:
  case Mode::CoordEye:
    return posEye;
  case Mode::CameraSpaceReflectionVector: {
    const glsl::vec3 E = glsl::normalize(-posEye);
    return glsl::reflect(-E, facingNormal(normalEye));
  }
  default:
    return facingNormal(normalEye) * 0.5f + glsl::vec3(0.5f); // SPHERE, the default.
  }
}
inline glsl::vec2 texCoordGenUv(ex::TexCoordGenMode mode,
                                const glsl::vec3 &posEye,
                                const glsl::vec3 &normalEye, bool frontFacing,
                                const glsl::vec3 &posLocal = {},
                                const glsl::vec3 &normalLocal = {0, 0, 1},
                                const std::vector<float> &parameters = {}) {
  const glsl::vec3 v = texCoordGenVec(mode, posEye, normalEye, frontFacing,
                                      posLocal, normalLocal, parameters);
  return {v.x, v.y};
}
} // namespace detail

inline const ex::TextureRef *
findSlot(const ex::MaterialDesc &m,
         std::initializer_list<ex::TextureRef::Slot> slots) {
  for (const ex::TextureRef &t : m.textures)
    for (ex::TextureRef::Slot s : slots)
      if (t.slot == s) return &t;
  return nullptr;
}

// `linearWorkflow`: PhysicalMaterial decodes its colour textures from sRGB and
// shades in linear; Phong stays in display space and samples them as authored
// (ADR-0027). Data textures (normal, metallic-roughness, occlusion) are never
// decoded.
inline MaterialTextures buildTextures(const ex::MaterialDesc &m, bool linearWorkflow) {
  MaterialTextures tx;
  using Slot = ex::TextureRef::Slot;
  const bool colour = linearWorkflow;
  // §18.4.3 MultiTexture: preserve authored stage order; channel selects UVs.
  // A plain single texture yields a one-stage list, and MODULATE-with-white
  // is exactly `base = base * texel`.
  std::vector<const ex::TextureRef *> baseRefs;
  for (const ex::TextureRef &t : m.textures)
    if (t.slot == Slot::BaseColor || t.slot == Slot::Diffuse ||
        (m.model == ex::MaterialModel::Unlit && t.slot == Slot::Emissive))
      baseRefs.push_back(&t);
  for (const ex::TextureRef *r : baseRefs) {
    MaterialTextures::MultiStage st;
    st.tex = Texture::fromRef(*r, colour);
    st.coordinates = TextureCoordinates(*r);
    // Split independent RGB and alpha operators once per stage.
    const auto comma = r->multiMode.find(',');
    if (comma == std::string::npos) {
      st.mode = r->multiMode;
    } else {
      const auto trim = [](std::string_view token) {
        const auto begin = token.find_first_not_of(' ');
        if (begin == std::string_view::npos) return std::string{};
        return std::string(token.substr(begin, token.find_last_not_of(' ') - begin + 1));
      };
      const std::string_view mode = r->multiMode;
      st.mode = trim(mode.substr(0, comma));
      st.alphaMode = trim(mode.substr(comma + 1));
    }
    st.source = r->multiSource;
    st.function = r->multiFunction;
    st.factor = {r->multiColor.r, r->multiColor.g, r->multiColor.b, r->multiAlpha};
    tx.baseStages.push_back(std::move(st));
  }
  if (!tx.baseStages.empty())
    tx.base = tx.baseStages.front().tex;
  for (const auto &r : m.textures)
    tx.coordinates[static_cast<std::size_t>(r.slot)] = TextureCoordinates(r);
  if (const auto *r = findSlot(m, {Slot::Normal}))
    tx.normal = Texture::fromRef(*r, /*srgb=*/false);
  if (const auto *r = findSlot(m, {Slot::Emissive}))
    tx.emissive = Texture::fromRef(*r, /*srgb=*/colour);
  if (const auto *r = findSlot(m, {Slot::Specular}))
    tx.specular = Texture::fromRef(*r, /*srgb=*/colour);
  if (const auto *r = findSlot(m, {Slot::MetallicRoughness}))
    tx.mr = Texture::fromRef(*r, /*srgb=*/false);
  if (const auto *r = findSlot(m, {Slot::Occlusion}))
    tx.occlusion = Texture::fromRef(*r, /*srgb=*/false);
  if (const auto *r = findSlot(m, {Slot::Ambient}))
    tx.ambient = Texture::fromRef(*r, false);
  if (const auto *r = findSlot(m, {Slot::Shininess}))
    tx.shininess = Texture::fromRef(*r, false);
  return tx;
}

namespace detail {

// §18.4.3 MultiTexture stage combiner. The X3D `mode` names are the OpenGL /
// D3D fixed-function texture-environment operators, so this follows that
// convention:
// arg1 = this stage's texture operand, arg2 = the running accumulation from the
// previous stage (seeded with the surface base colour). Each stage output is
// clamped to [0,1], as the fixed-function pipeline does.
inline glsl::vec4 clamp01(const glsl::vec4 &v) {
  return {glsl::clampf(v.x, 0.0f, 1.0f), glsl::clampf(v.y, 0.0f, 1.0f),
          glsl::clampf(v.z, 0.0f, 1.0f), glsl::clampf(v.w, 0.0f, 1.0f)};
}
// currentAlpha is the previous stage's alpha, whatever source arg2 has.
// OFF is not among them: combineBaseStages leaves the running colour alone.
inline glsl::vec4 multiCombine(std::string_view mode, const glsl::vec4 &arg1,
                               const glsl::vec4 &arg2,
                               float diffuseAlpha = 1, float factorAlpha = 1,
                               float currentAlpha = 1) {
  glsl::vec4 r;
  if (mode == "MODULATE") r = arg1 * arg2;
  else if (mode == "REPLACE" || mode == "SELECTARG1") r = arg1;
  else if (mode == "SELECTARG2") r = arg2;
  else if (mode == "MODULATE2X") r = (arg1 * arg2) * 2.0f;
  else if (mode == "MODULATE4X") r = (arg1 * arg2) * 4.0f;
  else if (mode == "ADD") r = arg1 + arg2;
  else if (mode == "ADDSIGNED") r = arg1 + arg2 - glsl::vec4(0.5f);
  else if (mode == "ADDSIGNED2X") r = (arg1 + arg2 - glsl::vec4(0.5f)) * 2.0f;
  else if (mode == "SUBTRACT") r = arg1 - arg2;
  else if (mode == "ADDSMOOTH")
    r = arg1 + arg2 - arg1 * arg2;
  else if (mode == "BLENDDIFFUSEALPHA" || mode == "BLENDTEXTUREALPHA" ||
           mode == "BLENDFACTORALPHA" || mode == "BLENDCURRENTALPHA") {
    float alpha = mode == "BLENDDIFFUSEALPHA"   ? diffuseAlpha
                  : mode == "BLENDTEXTUREALPHA" ? arg1.w
                  : mode == "BLENDFACTORALPHA"  ? factorAlpha
                                                : currentAlpha;
    r = arg1 * alpha + arg2 * (1 - alpha);
  } else if (mode == "MODULATEALPHA_ADDCOLOR")
    r = glsl::vec4(arg1.xyz() + arg2.xyz() * arg1.w, arg1.w * arg2.w);
  else if (mode == "MODULATEINVALPHA_ADDCOLOR")
    r = glsl::vec4(arg1.xyz() + arg2.xyz() * (1 - arg1.w), arg1.w * arg2.w);
  else if (mode == "MODULATEINVCOLOR_ADDALPHA")
    r = glsl::vec4((glsl::vec3(1) - arg1.xyz()) * arg2.xyz() +
                       glsl::vec3(arg1.w),
                   arg1.w * arg2.w);
  else if (mode == "DOTPRODUCT3")
    r = glsl::vec4(glsl::dot(arg1.xyz() * 2 - glsl::vec3(1),
                             arg2.xyz() * 2 - glsl::vec3(1)));
  else r = arg1 * arg2; // MODULATE, the §18.4.3 default (and any unknown token).
  return clamp01(r);
}
// §18.4.3 source selects ARG2, replacing the previous stage colour.
inline glsl::vec4 multiArg2(const MaterialTextures::MultiStage &st,
                            const glsl::vec4 &previous,
                            const glsl::vec3 &diffuse,
                            const glsl::vec3 &specular, float alpha) {
  if (st.source == "FACTOR")
    return st.factor;
  if (st.source == "SPECULAR")
    return {specular, alpha};
  if (st.source == "DIFFUSE")
    return {diffuse, alpha};
  return previous;
}
inline TextureSampleCoordinates
textureCoordinates(const TextureCoordinates &source, const FragmentInput &f,
                   bool derivatives = true) {
  auto stageUv = f.texcoord, stageDx = f.dTexDx, stageDy = f.dTexDy;
  if (f.pointSprite) {
    const auto transform = [&](glsl::vec2 uv) {
      const auto mapped = ex::applyTextureTransform(uv.x, uv.y, source.generatedTransform);
      return glsl::vec2{mapped[0], mapped[1]};
    };
    stageUv = transform(f.texcoord);
    return {stageUv, transform(f.texcoord + stageDx) - stageUv,
                     transform(f.texcoord + stageDy) - stageUv};
  }
  if (!f.texcoordSets.empty()) {
    auto index = std::min(static_cast<std::size_t>(std::max(source.channel, 0)),
                          f.texcoordSets.size() - 1);
    stageUv = f.texcoordSets[index];
    if (index < f.dTexSetsDx.size())
      stageDx = f.dTexSetsDx[index];
    if (index < f.dTexSetsDy.size())
      stageDy = f.dTexSetsDy[index];
  }
  if (source.hasGenerator) {
    auto generated = [&](glsl::vec3 pe, glsl::vec3 ne, glsl::vec3 pl,
                         glsl::vec3 nl) {
      auto uv = texCoordGenUv(source.generator.mode, pe, ne, f.frontFacing, pl,
                              nl, source.generator.parameter);
      auto t = ex::applyTextureTransform(uv.x, uv.y, source.generatedTransform);
      return glsl::vec2{t[0], t[1]};
    };
    stageUv = generated(f.posEye, f.normalEye, f.posLocal, f.normalLocal);
    if (!derivatives) return {stageUv, {}, {}};
    stageDx = generated(f.posEye + f.dPosEyeDx, f.normalEye + f.dNormalEyeDx,
                        f.posLocal + f.dPosLocalDx,
                        f.normalLocal + f.dNormalLocalDx) -
              stageUv;
    stageDy = generated(f.posEye + f.dPosEyeDy, f.normalEye + f.dNormalEyeDy,
                        f.posLocal + f.dPosLocalDy,
                        f.normalLocal + f.dNormalLocalDy) -
              stageUv;
  }
  return {stageUv, stageDx, stageDy};
}
inline std::optional<glsl::vec3>
authoredTextureCoordinate3(const TextureCoordinates &source, const FragmentInput &f) {
  if (f.texcoordSets3.empty())
    return f.texcoord3Authored ? std::optional{f.texcoord3} : std::nullopt;
  const auto channel = static_cast<std::size_t>(std::max(source.channel, 0));
  return f.texcoordSets3[std::min(channel, f.texcoordSets3.size() - 1)];
}

inline glsl::vec3 volumeTextureCoordinate(const TextureCoordinates &source,
                                           const FragmentInput &f) {
  if (const auto authored = authoredTextureCoordinate3(source, f))
    return *authored;
  if (f.texcoord3BoxDefault && f.texcoordSets3.empty())
    return f.texcoord3;
  const auto uv = textureCoordinates(source, f, false).uv;
  return {uv.x, uv.y, 0.0f};
}

// §34.2.4: a cube map is indexed by a direction (ADR-0108,
// ex::cubeLookupDirection): its generator's (s, t, r), else the mesh's
// authored TextureCoordinate3D/4D, else the camera-space reflection vector
// (CAMERASPACEREFLECTIONVECTOR, the usual environment-map generator).
// Eye-space vectors are carried to world space, where every cube is fixed;
// object-space modes and authored coordinates index the cube as they are. The
// 3D texture transform applies last. Generated-coordinate TextureTransforms
// are 2D and do not apply.
inline glsl::vec3 environmentDirection(const TextureCoordinates &source,
                                       const FragmentInput &f) {
  const glsl::vec3 v =
      source.hasGenerator
          ? texCoordGenVec(source.generator.mode, f.posEye, f.normalEye, f.frontFacing,
                           f.posLocal, f.normalLocal, source.generator.parameter)
          : texCoordGenVec(ex::TexCoordGenMode::CameraSpaceReflectionVector, f.posEye,
                           f.normalEye, f.frontFacing);
  x3d::runtime::Mat4 eyeToWorld = x3d::runtime::Mat4::identity();
  if (f.eyeToWorld)
    for (int c = 0; c < 3; ++c)
      for (int r = 0; r < 3; ++r) eyeToWorld.m[c * 4 + r] = f.eyeToWorld->m[c * 3 + r];
  static const ex::TextureRef plain = [] {
    ex::TextureRef r;
    r.source = ex::TextureRef::Source::Cube;
    return r;
  }();
  const ex::TextureRef &ref = source.cube ? *source.cube : plain;
  const auto selected = authoredTextureCoordinate3(source, f);
  const SFVec3f authored = selected ? selected->toSF() : SFVec3f{};
  return glsl::vec3(ex::cubeLookupDirection(ref, selected ? &authored : nullptr,
                                            v.toSF(), eyeToWorld));
}
inline glsl::vec4 sampleTexture(const Texture &texture, const TextureCoordinates &source,
                                const FragmentInput &f) {
  // §34 a cube map and §33 a 3D texture may fill any material slot.
  if (texture.isCube()) return texture.sampleCube(environmentDirection(source, f));
  if (texture.isVolume()) return texture.sample3D(volumeTextureCoordinate(source, f));
  const auto coordinates = textureCoordinates(source, f, texture.usesFootprint());
  return texture.sample(coordinates.uv, coordinates.dx, coordinates.dy);
}
inline glsl::vec4 sampleTexture(const Texture &texture,
                                const MaterialTextures &tx,
                                ex::TextureRef::Slot slot,
                                const FragmentInput &f) {
  return sampleTexture(texture, tx.coordinates[static_cast<std::size_t>(slot)], f);
}

// Fold every base-colour stage into `initial` (the surface base colour) and
// return the combined RGBA. An empty stage list returns `initial` unchanged.
inline glsl::vec4 combineBaseStages(const MaterialTextures &tx,
                                    const glsl::vec4 &initial,
                                    const FragmentInput &f,
                                    const glsl::vec3 &diffuse,
                                    const glsl::vec3 &specular) {
  glsl::vec4 acc = initial;
  for (const auto &st : tx.baseStages) {
    // An unresolved/multisource stage samples white, so MODULATE is a no-op.
    const auto texel = sampleTexture(st.tex, st.coordinates, f);
    const auto arg2 = multiArg2(st, acc, diffuse, specular, initial.w);
    const auto run = [&](std::string_view mode) {
      return mode == "OFF" ? acc : multiCombine(mode, texel, arg2, initial.w,
                                                  st.factor.w, acc.w);
    };
    auto result = run(st.mode);
    if (st.alphaMode) result.w = run(*st.alphaMode).w;
    // The function applies to what the colour and alpha modes gave together.
    if (st.function == "COMPLEMENT") result = glsl::vec4(1.0f) - result;
    else if (st.function == "ALPHAREPLICATE") result = glsl::vec4(result.w);
    acc = result;
  }
  return acc;
}

// Tangent-space normal mapping via screen-space derivative TBN — the exact
// approach in lit.frag/pbr.frag (no precomputed tangents). Returns the perturbed
// eye-space normal, or Ngeo unchanged when the UV jacobian is degenerate.
inline glsl::vec3 applyNormalMap(const FragmentInput &f, glsl::vec3 Ngeo,
                                 const MaterialTextures &tx, float normalScale) {
  const Texture &normalTex = tx.normal;
  const auto &source = tx.coordinates[static_cast<std::size_t>(ex::TextureRef::Slot::Normal)];
  const auto coordinates = textureCoordinates(source, f);
  const glsl::vec4 texel =
      normalTex.isCube() ? normalTex.sampleCube(environmentDirection(source, f))
      : normalTex.isVolume() ? normalTex.sample3D(volumeTextureCoordinate(source, f))
                             : normalTex.sample(coordinates.uv, coordinates.dx, coordinates.dy);
  glsl::vec3 tsN = texel.xyz() * 2.0f - glsl::vec3(1.0f);
  tsN.x *= normalScale;
  tsN.y *= normalScale;
  tsN = glsl::normalize(tsN);
  // Scale U and V independently. This bounds the products even for very
  // different texture densities. Only the sign of the determinant survives
  // normalization of T and the handedness test for B.
  const auto dx = coordinates.dx, dy = coordinates.dy;
  const float su = std::max({std::fabs(dx.x), std::fabs(dy.x), 1e-37f});
  const float sv = std::max({std::fabs(dx.y), std::fabs(dy.y), 1e-37f});
  const glsl::vec2 u{dx.x / su, dy.x / su}, v{dx.y / sv, dy.y / sv};
  const float det = u.x * v.y - u.y * v.x;
  // A varying can cancel to zero while its interpolation terms are large.
  // Estimate the variation along each axis from its scaled gradient over
  // the projected triangle. Allow two float epsilons for the difference
  // of two interpolants, in addition to roundoff in any constant offset.
  const auto errorOf = [&](float value, float scale, glsl::vec2 gradient) {
    const float variation = std::fabs(gradient.x) * f.triangleSpan.x +
                            std::fabs(gradient.y) * f.triangleSpan.y;
    return 1e-6f * std::fabs(value) / scale + 0x1p-22f * variation;
  };
  const float error = 1e-6f + errorOf(coordinates.uv.x, su, u) + errorOf(coordinates.uv.y, sv, v);
  if (!(std::fabs(det) > error)) return Ngeo;
  const float orientation = det < 0 ? -1.0f : 1.0f;
  glsl::vec3 T = glsl::normalize((f.dPosEyeDx * v.y - f.dPosEyeDy * v.x) * orientation);
  T = glsl::normalize(T - glsl::dot(T, Ngeo) * Ngeo); // Gram-Schmidt.
  const glsl::vec3 uvBitangent =
      (f.dPosEyeDy * u.x - f.dPosEyeDx * u.y) * orientation;
  glsl::vec3 B = glsl::cross(Ngeo, T);
  if (glsl::dot(B, uvBitangent) < 0.0f) B = -B;
  return glsl::normalize(T * tsN.x + B * tsN.y + Ngeo * tsN.z);
}

// GGX helpers — identical to pbr.frag.
constexpr float kPI = 3.14159265358979323846f;
// Split-sum environment BRDF, Karis' analytic approximation ("Physically
// Based Shading on Mobile", 2014): F0 * A + B.
inline glsl::vec3 envBRDFApprox(const glsl::vec3 &F0, float roughness, float NdV) {
  const float r0 = roughness * -1.0f + 1.0f, r1 = roughness * -0.0275f + 0.0425f;
  const float r2 = roughness * -0.572f + 1.04f, r3 = roughness * 0.022f - 0.04f;
  const float a004 = std::min(r0 * r0, std::exp2(-9.28f * NdV)) * r0 + r1;
  const float A = -1.04f * a004 + r2, B = 1.04f * a004 + r3;
  return F0 * A + glsl::vec3(B);
}

inline float D_GGX(float NdotH, float alpha2) {
  float denom = NdotH * NdotH * (alpha2 - 1.0f) + 1.0f;
  return alpha2 / (kPI * denom * denom);
}
inline float V_SmithGGX(float NdotL, float NdotV, float alpha2) {
  float GV = NdotL * std::sqrt(NdotV * NdotV * (1.0f - alpha2) + alpha2);
  float GL = NdotV * std::sqrt(NdotL * NdotL * (1.0f - alpha2) + alpha2);
  return 0.5f / glsl::maxf(GV + GL, 1e-5f);
}
inline float schlickGrazingFactor(float VdotH) {
  float f = 1.0f - VdotH;
  float f2 = f * f;
  return f2 * f2 * f;
}

} // namespace detail

// Per-vertex colours of the mesh being shaded (§17.2.2.3 applyColorPerVertex):
// a Color node replaces the material's colour and keeps its alpha, a ColorRGBA
// node replaces both. A plain bool means colours with their own alpha.
struct VertexColors {
  bool present = false;
  bool alpha = false;
  VertexColors() = default;
  VertexColors(bool rgba) : present(rgba), alpha(rgba) {}
  VertexColors(bool present_, bool alpha_) : present(present_), alpha(present_ && alpha_) {}
  static VertexColors of(const ex::MeshData &mesh) {
    return {mesh.hasColors, mesh.colorsHaveAlpha};
  }
};

// UNLIT (unlit.frag): per-vertex Color or material baseColor; no lighting.
// alpha = 1 - transparency carried on baseColor.a. Used for UnlitMaterial AND
// the lines/points/normal-less paths (caller forces it).
inline FragmentShader makeUnlitShader(const ex::MaterialDesc &m, VertexColors colors,
                                      const FogParams &fog = {}) {
  const glsl::vec4 baseColor = glsl::vec4(m.toRGBA());
  const bool maskMode = (m.alphaMode == ex::AlphaMode::Mask);
  const float alphaCutoff = m.alphaCutoff;
  return [=, tx = buildTextures(m, /*linearWorkflow=*/false)](
             const FragmentInput &f, glsl::vec4 &out) -> bool {
    glsl::vec3 rgb = colors.present ? f.color.xyz() : baseColor.xyz();
    float a = colors.alpha ? f.color.w : baseColor.w;
    if (!tx.baseStages.empty()) { // §18.4.3 MultiTexture.
      glsl::vec4 c = detail::combineBaseStages(tx, glsl::vec4(rgb, a), f, rgb,
                                               glsl::vec3(1.0f));
      rgb = c.xyz();
      a = c.w;
    }
    if (maskMode && a < alphaCutoff)
      return false; // §12.4.2 MASK discard.
    // §17: fog is the final step, applied to unlit output too.
    rgb = detail::applyFog(rgb, f, fog);
    out = glsl::vec4(rgb, a);
    return true;
  };
}

// PHONG (lit.frag): Blinn-Phong, two-sided, textures, normal map. Display
// space: no sRGB decode or encode, so it matches UnlitMaterial (ADR-0027).
inline FragmentShader makePhongShader(const ex::MaterialDesc &m,
                                      std::vector<EyeLight> lights,
                                      VertexColors colors,
                                      const FogParams &fog = {}) {
  const glsl::vec4 uDiffuse = glsl::vec4(m.toRGBA());
  const glsl::vec3 uEmissive = glsl::vec3(m.emissive);
  const float ai = m.phong.ambientIntensity;
  const glsl::vec3 uSpecular = glsl::vec3(m.phong.specular);
  const float uShininess = m.phong.shininess;
  const bool maskMode = (m.alphaMode == ex::AlphaMode::Mask);
  const float alphaCutoff = m.alphaCutoff;
  const float normalScale = m.normalScale;
  const float occlusionStrength = m.phong.occlusionStrength;
  MaterialTextures tx = buildTextures(m, /*linearWorkflow=*/false);
  // Black specular contributes zero for ordinary lights. Keep the full
  // calculation for maps and out-of-range inputs (e.g. pow(0, -1) is infinite).
  const bool specular = uSpecular.x != 0 || uSpecular.y != 0 || uSpecular.z != 0 ||
                        tx.specular.bound() || tx.shininess.bound() ||
                        !(uShininess >= 0 && uShininess <= 1) ||
                        std::any_of(lights.begin(), lights.end(), [](const EyeLight &l) {
                          return l.environment || !(l.intensity >= 0 && l.intensity <= 1) ||
                                 !std::isfinite(l.color.x) || !std::isfinite(l.color.y) ||
                                 !std::isfinite(l.color.z);
                        });

  return [=, lights = std::move(lights), tx = std::move(tx)](
             const FragmentInput &f, glsl::vec4 &out) -> bool {
    glsl::vec3 base = colors.present ? f.color.xyz() : uDiffuse.xyz();
    float alpha = colors.alpha ? f.color.w : uDiffuse.w;
    if (!tx.baseStages.empty()) { // §18.4.3 MultiTexture (one stage == old path).
      glsl::vec4 c = detail::combineBaseStages(
          tx, glsl::vec4(base, alpha), f,
          colors.present ? f.color.xyz() : uDiffuse.xyz(), uSpecular);
      base = c.xyz();
      alpha = c.w;
    }
    if (maskMode && alpha < alphaCutoff)
      return false; // MASK discard.

    glsl::vec3 Ngeo = glsl::normalize(f.normalEye);
    if (!f.frontFacing)
      Ngeo = -Ngeo;
    glsl::vec3 N = tx.normal.bound() ? detail::applyNormalMap(f, Ngeo, tx, normalScale) : Ngeo;

    glsl::vec3 emissive = uEmissive;
    if (tx.emissive.bound())
      emissive =
          emissive * detail::sampleTexture(tx.emissive, tx,
                                           ex::TextureRef::Slot::Emissive, f)
                         .xyz();
    glsl::vec3 specCol = uSpecular;
    if (tx.specular.bound())
      specCol =
          specCol * detail::sampleTexture(tx.specular, tx,
                                          ex::TextureRef::Slot::Specular, f)
                        .xyz();

    const glsl::vec3 V = specular ? glsl::normalize(-f.posEye) : glsl::vec3{};
    const float textureShininess =
        tx.shininess.bound()
            ? detail::sampleTexture(tx.shininess, tx,
                                    ex::TextureRef::Slot::Shininess, f)
                  .w
            : 1;
    const auto textureAmbient =
        tx.ambient.bound()
            ? detail::sampleTexture(tx.ambient, tx,
                                    ex::TextureRef::Slot::Ambient, f)
                  .xyz()
            : glsl::vec3(1);
    // §17.2.2.5 shininessParameter, as written: shininess 0 is the power 0.
    const float expo = uShininess * textureShininess * 128.0f;
    glsl::vec3 lit(0.0f);
    for (const EyeLight &Lt : lights) {
      if (Lt.environment) { // X3D 4.1 EnvironmentLight, in display space.
        const EnvironmentEyeLight &E = *Lt.environment;
        lit = lit + (base * ai * textureAmbient) * Lt.color * Lt.ambientIntensity;
        const glsl::vec3 lc = Lt.color * Lt.intensity;
        lit = lit + base * glsl::encodeIrradiance(E.irradianceAt(N)) * lc;
        if (E.hasSpecular())
          lit = lit + specCol * E.specularDisplay.sampleCube(E.toEnvironment(glsl::reflect(-V, N))).xyz() * lc;
        continue;
      }
      glsl::vec3 L;
      float atten;
      glsl::vec3 lc;
      if (!detail::resolveLight(Lt, f.posEye, L, atten, Ngeo) ||
          !detail::lightColorAt(Lt, f.posEye, lc))
        continue;
      // §17 ambient: light.ambientIntensity × ambientParameter, where
      // ambientParameter = material ambientIntensity × diffuseParameter (the
      // textured/vertex-coloured base) — linear in diffuse (ADR-0027). Gated by
      // attenuation/spot like the light's other terms.
      lit = lit + (base * ai * textureAmbient) * lc *
                      (Lt.ambientIntensity * atten);
      float ndl = glsl::maxf(glsl::dot(N, L), 0.0f);
      lit = lit + base * lc * (Lt.intensity * ndl * atten);
      if (!specular) continue;
      // §17.2.2.5 specular_i = intensity x specularParameter x (N . H)^shininess:
      // the equation has no N . L factor, so it is not gated by the diffuse term.
      const glsl::vec3 halfway = L + V;
      const float halfLength = glsl::length(halfway);
      const float ndh = halfLength > 1e-12f
                            ? glsl::maxf(glsl::dot(N, halfway) / halfLength, 0.0f) : 0.0f;
      lit = lit + specCol * lc * (Lt.intensity * std::pow(ndh, expo) * atten);
    }
    // §17.2.2.3 occlusion(): the summed light contributions, not the emissive
    // term, are scaled towards the occlusionTexture's red by occlusionStrength.
    if (tx.occlusion.bound())
      lit = lit * glsl::mixf(1.0f,
                             detail::sampleTexture(tx.occlusion, tx,
                                                   ex::TextureRef::Slot::Occlusion, f)
                                 .x,
                             occlusionStrength);
    lit = emissive + lit;
    // §17: fog is the final step, in the shader's output (display) space.
    lit = detail::applyFog(lit, f, fog);
    out = glsl::vec4(lit, alpha); // display space: no encode (ADR-0027).
    return true;
  };
}

// PHYSICAL (pbr.frag): metallic-roughness analytic GGX over directional and
// positional (point/spot) lights, plus EnvironmentLight image-based light, as
// the PoC. Two-sided, normal map, sRGB output.
inline FragmentShader makePbrShader(const ex::MaterialDesc &m,
                                    std::vector<EyeLight> lights, VertexColors colors,
                                    const FogParams &fog = {}) {
  const glsl::vec4 uBaseColor =
      glsl::vec4(m.physical.baseColor.r, m.physical.baseColor.g,
                 m.physical.baseColor.b, 1.0f - m.transparency);
  const float uMetallic = m.physical.metallic;
  const float uRoughness = m.physical.roughness;
  const glsl::vec3 uEmissive = glsl::vec3(m.emissive);
  const float normalScale = m.normalScale;
  const float occlusionStrength = m.physical.occlusionStrength;
  const bool maskMode = (m.alphaMode == ex::AlphaMode::Mask);
  const float alphaCutoff = m.alphaCutoff;
  return [=, lights = std::move(lights), tx = buildTextures(m, /*linearWorkflow=*/true)](
             const FragmentInput &f, glsl::vec4 &out) -> bool {
    // Each texture slot selects its mapped/authored/generated coordinates.
    glsl::vec4 baseCol = uBaseColor;
    if (colors.present) {
      baseCol.x = f.color.x;
      baseCol.y = f.color.y;
      baseCol.z = f.color.z;
    }
    if (colors.alpha)
      baseCol.w = f.color.w;
    if (!tx.baseStages.empty()) // §18.4.3 MultiTexture (one stage == old path).
      baseCol = detail::combineBaseStages(tx, baseCol, f, baseCol.xyz(),
                                          glsl::vec3(1.0f));
    float alpha = baseCol.w;
    if (maskMode && alpha < alphaCutoff)
      return false; // MASK.

    float metallic = uMetallic, roughness = uRoughness;
    if (tx.mr.bound()) {
      glsl::vec3 orm =
          detail::sampleTexture(tx.mr, tx,
                                ex::TextureRef::Slot::MetallicRoughness, f)
              .xyz();
      roughness *= orm.y; // G
      metallic *= orm.z;  // B
    }
    float alpha2 = glsl::maxf(roughness * roughness, 0.001f);
    alpha2 = alpha2 * alpha2;

    // AO comes only from the occlusion slot (PhysicalMaterial.occlusionTexture,
    // §12.4.6). The metallic-roughness texture carries roughness in G and
    // metallic in B; its R channel is not an occlusion source unless the map is
    // explicitly ORM-packed (the extractor emits no such marker, so we never
    // derive AO from tx.mr). Matches pbr.frag.
    float ao = 1.0f;
    if (tx.occlusion.bound())
      ao = detail::sampleTexture(tx.occlusion, tx,
                                 ex::TextureRef::Slot::Occlusion, f)
               .x;
    ao = glsl::mixf(1.0f, ao, occlusionStrength);

    glsl::vec3 Ngeo = glsl::normalize(f.normalEye);
    if (!f.frontFacing)
      Ngeo = -Ngeo;
    glsl::vec3 N = tx.normal.bound() ? detail::applyNormalMap(f, Ngeo, tx, normalScale) : Ngeo;

    const glsl::vec3 V = glsl::normalize(-f.posEye);
    const float NdV = glsl::maxf(glsl::dot(N, V), 0.0f);
    const glsl::vec3 F0 = glsl::mix(glsl::vec3(0.04f), baseCol.xyz(), metallic);
    const glsl::vec3 diffColor = (1.0f - metallic) * baseCol.xyz();

    glsl::vec3 emissive = uEmissive;
    if (tx.emissive.bound())
      emissive =
          emissive * detail::sampleTexture(tx.emissive, tx,
                                           ex::TextureRef::Slot::Emissive, f)
                         .xyz();

    glsl::vec3 reflected(0.0f);
    for (const EyeLight &Lt : lights) {
      if (Lt.environment) {
        // X3D 4.1 EnvironmentLight: diffuse from the irradiance coefficients;
        // specular from the specular cube's base level along the reflection
        // (blended toward the irradiance as roughness rises) times the
        // split-sum environment BRDF (Karis' analytic fit).
        const EnvironmentEyeLight &E = *Lt.environment;
        reflected = reflected + diffColor * Lt.color * Lt.ambientIntensity;
        const glsl::vec3 lc = Lt.color * Lt.intensity;
        const glsl::vec3 R = glsl::reflect(-V, N);
        glsl::vec3 radiance = E.irradianceAt(R);
        if (E.hasSpecular())
          radiance = glsl::mix(E.specularLinear.sampleCube(E.toEnvironment(R)).xyz(), radiance,
                               roughness);
        // The dielectric's specular layer takes its share before the diffuse
        // base, as (1 - F) does for the other lights.
        const float diffuseShare =
            1.0f - detail::envBRDFApprox(glsl::vec3(0.04f), roughness, NdV).x;
        reflected = reflected + (diffColor * diffuseShare * E.irradianceAt(N) +
                                 radiance * detail::envBRDFApprox(F0, roughness, NdV)) * lc;
        continue;
      }
      glsl::vec3 L;
      float atten;
      glsl::vec3 lc;
      if (!detail::resolveLight(Lt, f.posEye, L, atten, Ngeo) ||
          !detail::lightColorAt(Lt, f.posEye, lc))
        continue;
      // §17.2.2.4 per-light ambient (normal-independent, so applied before the
      // NdL gate below). PhysicalMaterial has no ambientIntensity field, so the
      // ambient surface is diffColor; gated by attenuation/spot like the rest.
      reflected = reflected + diffColor * lc * (Lt.ambientIntensity * atten);
      float NdL = glsl::maxf(glsl::dot(N, L), 0.0f);
      if (NdL <= 0.0f || NdV <= 0.0f)
        continue;
      glsl::vec3 H = glsl::normalize(L + V);
      float NdH = glsl::maxf(glsl::dot(N, H), 0.0f);
      float VdH = glsl::maxf(glsl::dot(V, H), 0.0f);
      float D = detail::D_GGX(NdH, alpha2);
      float Vis = detail::V_SmithGGX(NdL, NdV, alpha2);
      float grazing = detail::schlickGrazingFactor(VdH);
      glsl::vec3 F = F0 + (glsl::vec3(1.0f) - F0) * grazing;
      glsl::vec3 spec = D * Vis * F;
      // §12.4.6: diffuse is dielectric only. Its Fresnel attenuation
      // uses the dielectric reflectance, while specular is the metallic mix.
      glsl::vec3 diffuse = diffColor * (0.96f * (1.0f - grazing) / detail::kPI);
      reflected = reflected + (diffuse + spec) * lc * (Lt.intensity * NdL * atten);
    }
    // §17.2.2.6: occlusion scales the sum from lights before adding emission.
    glsl::vec3 color = glsl::linearToSRGB(emissive + reflected * ao);
    // §17: fog is the final step, in the shader's output (display) space,
    // matching lit.frag/unlit.frag.
    color = detail::applyFog(color, f, fog);
    out = glsl::vec4(color, alpha);
    return true;
  };
}

// One material model -> its fragment shader (no two-sided wrapping).
inline FragmentShader makeModelShader(const ex::MaterialDesc &m,
                                      const std::vector<EyeLight> &lights,
                                      VertexColors colors, bool forceUnlit,
                                      const FogParams &fog = {}) {
  if (forceUnlit || m.model == ex::MaterialModel::Unlit)
    return makeUnlitShader(m, colors, fog);
  if (m.model == ex::MaterialModel::Physical)
    return makePbrShader(m, lights, colors, fog);
  return makePhongShader(m, lights, colors, fog);
}

// Lines, points, and meshes without normals use Unlit regardless of material.
// The caller computes forceUnlit from topology and hasNormals.
//
// X3D v4 Appearance.backMaterial: when present and model-compatible,
// back-facing fragments are shaded with the back material. The per-model shaders
// already flip the geometric normal for !frontFacing, so each side lights
// correctly.
inline FragmentShader makeMaterialShader(const ex::MaterialDesc &m,
                                         const std::vector<EyeLight> &lights,
                                         VertexColors colors, bool forceUnlit,
                                         const FogParams &fog = {}) {
  FragmentShader front = makeModelShader(m, lights, colors, forceUnlit, fog);
  if (m.backMaterial && m.backMaterialConstraintMet) {
    FragmentShader back =
        makeModelShader(*m.backMaterial, lights, colors, forceUnlit, fog);
    return [front = std::move(front), back = std::move(back)](
               const FragmentInput &f, glsl::vec4 &out) -> bool {
      return f.frontFacing ? front(f, out) : back(f, out);
    };
  }
  return front;
}

// §12.4.3 overlay: the base shader retains alpha and discard coverage. Hatch
// color replaces only RGB, then receives fog in display space.
inline FragmentShader withFillProperties(FragmentShader shader,
                                         ex::FillPropertiesDesc fill,
                                         FogParams fog) {
  if (!fill.hatched) return shader;
  return [shader = std::move(shader), fill, fog](const FragmentInput &f, glsl::vec4 &out) -> bool {
    if (!shader(f, out)) return false;
    if (f.hatch) {
      glsl::vec3 color{fill.hatchColor.r, fill.hatchColor.g, fill.hatchColor.b};
      color = detail::applyFog(color, f, fog);
      out.x = color.x; out.y = color.y; out.z = color.z;
    }
    return true;
  };
}

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_MATERIAL_SHADER_HPP
