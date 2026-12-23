// X3D 4.1 EnvironmentLight: image-based lighting inputs for a renderer.
//
//   EnvironmentLightDesc            one active EnvironmentLight placement,
//                                   world-resolved (SceneExtractor::
//                                   environmentLights()).
//   environmentLightApplies(L, it)  scope (RenderPlacement.hpp): global, or
//                                   placements under the light's enclosing
//                                   grouping placement.
//   environmentDirection(L, d)      a world direction in the environment
//                                   map's frame (cube lookups); with a
//                                   texture, in that texture's frame.
//   irradianceDirection(L, d)       the same for the irradiance coefficients.
//   irradianceCoefficients(L)       the nine RGB spherical-harmonic
//                                   coefficients of irradiance / pi:
//                                   diffuseCoefficients / pi, or projected
//                                   from diffuseTexture's faces.
//   evalIrradiance(c, d)            irradiance / pi from those coefficients
//                                   for an environment-frame direction.
//   projectIrradiance(faces)        coefficients from six cube faces.
//   cubeFacesOf(ref)                the six RGBA8 faces of a cube-map ref.
//
// diffuseCoefficients holds nine RGB triples (27 floats), coefficient-major
// (r0 g0 b0 r1 g1 b1 ...), in the real SH basis order l = 0; l = 1 (m = -1, 0,
// 1); l = 2 (m = -2 .. 2), the layout of glTF EXT_lights_image_based
// irradianceCoefficients that the field mirrors. They are coefficients of
// irradiance: evaluated in that basis a uniform environment of radiance L gives
// pi L. A diffuse surface reflects its colour times irradiance / pi, so the
// functions below work in irradiance / pi, where that environment gives L.
#ifndef X3D_RUNTIME_EXTRACT_ENVIRONMENT_LIGHT_HPP
#define X3D_RUNTIME_EXTRACT_ENVIRONMENT_LIGHT_HPP

#include "Mat4.hpp"
#include "RenderItem.hpp"
#include "Texture3D.hpp"
#include "Vec3.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <vector>

namespace x3d::runtime::extract {

struct EnvironmentLightDesc {
  SFColor color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;
  float ambientIntensity = 0.0f;
  bool shadows = false;
  float shadowIntensity = 1.0f;

  // The authored diffuseCoefficients (27 floats of irradiance, as above); any
  // other count is ignored and irradianceCoefficients() falls back to
  // diffuseTexture.
  std::vector<float> diffuseCoefficients;
  // X3DEnvironmentTextureNode refs (Source::Cube; resolved through the
  // TextureResolver like material cube maps); source Url with no url when the
  // field is NULL. A GeneratedCubeMapTexture ref carries generatedCube: the
  // renderer draws its faces from worldOrigin along the world axes
  // (SceneExtractor::generatedCubeMaps()), so it is looked up with world
  // directions rather than in the environment frame.
  TextureRef diffuseTexture;
  TextureRef specularTexture;

  // origin, world-resolved: where the surrounding scene is observed to make
  // an environment texture (a GeneratedCubeMapTexture's viewpoint).
  SFVec3f worldOrigin{0.0f, 0.0f, 0.0f};
  // The environment frame in world space: the light's world rotation times
  // its rotation field, orthonormal (column-major; translation zero).
  Mat4 environmentToWorld = Mat4::identity();

  bool global = true;                 // authored (default TRUE).
  const X3DNode *scopeRoot = nullptr; // enclosing grouping node (scoping).
  PathKey scopePath; // full placement of scopeRoot; empty means scene-wide.
  // §18.4.7: the RenderedTexture whose scene holds the light (null: the main
  // scene). It lights only placements of that scene.
  const X3DNode *renderedScene = nullptr;
  const X3DNode *node = nullptr;
  PathKey path;

  bool hasDiffuseCoefficients() const { return diffuseCoefficients.size() == 27; }

  bool operator==(const EnvironmentLightDesc &) const = default;
};

/// `worldDir` expressed in the environment map's frame (the inverse of
/// environmentToWorld), for a cube-map or coefficient lookup.
inline SFVec3f environmentDirection(const EnvironmentLightDesc &L, const SFVec3f &worldDir) {
  const auto &m = L.environmentToWorld.m;
  return {m[0] * worldDir.x + m[1] * worldDir.y + m[2] * worldDir.z,
          m[4] * worldDir.x + m[5] * worldDir.y + m[6] * worldDir.z,
          m[8] * worldDir.x + m[9] * worldDir.y + m[10] * worldDir.z};
}

/// `worldDir` in the frame `texture` (L.diffuseTexture or L.specularTexture)
/// is looked up in: the environment frame for an image cube, the world axes
/// for a GeneratedCubeMapTexture, whose faces are drawn along them
/// (GeneratedCubeMapDesc, ADR-0108).
inline SFVec3f environmentDirection(const EnvironmentLightDesc &L, const SFVec3f &worldDir,
                                    const TextureRef &texture) {
  return texture.generatedCube.node ? worldDir : environmentDirection(L, worldDir);
}

/// `worldDir` in the frame of irradianceCoefficients(L): the environment
/// frame for authored coefficients, else that of the diffuse texture.
inline SFVec3f irradianceDirection(const EnvironmentLightDesc &L, const SFVec3f &worldDir) {
  return L.hasDiffuseCoefficients() ? environmentDirection(L, worldDir)
                                    : environmentDirection(L, worldDir, L.diffuseTexture);
}

namespace detail_envlight {

// The real SH basis up to l = 2 at a unit direction.
inline std::array<float, 9> basis(const SFVec3f &d) {
  return {0.282095f,
          0.488603f * d.y,
          0.488603f * d.z,
          0.488603f * d.x,
          1.092548f * d.x * d.y,
          1.092548f * d.y * d.z,
          0.315392f * (3.0f * d.z * d.z - 1.0f),
          1.092548f * d.x * d.z,
          0.546274f * (d.x * d.x - d.y * d.y)};
}

inline float srgbToLinear(std::uint8_t v) {
  const float c = v / 255.0f;
  return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

// The direction through face `f` (X3D order front -Z, back +Z, left -X,
// right +X, top +Y, bottom -Y; each upright seen from the centre, bottom-left
// origin) at face coordinates u, v in [-1, 1]. The inverse of the bundled
// renderers' cube lookups (cpu_raster cubeFaceUv, GL sampleCubeFaces).
inline SFVec3f faceDirection(int f, float u, float v) {
  switch (f) {
  case 0: return {u, v, -1.0f};
  case 1: return {-u, v, 1.0f};
  case 2: return {-1.0f, v, -u};
  case 3: return {1.0f, v, u};
  case 4: return {u, 1.0f, v};
  default: return {u, -1.0f, -v};
  }
}

} // namespace detail_envlight

/// The six RGBA8 faces of a Source::Cube ref in X3D face order: a
/// ComposedCubeMapTexture's decoded faces, or an ImageCubeMapTexture's
/// six-layer image. nullopt while a face is pending or missing, or for a
/// GeneratedCubeMapTexture (the renderer draws those).
inline std::optional<std::array<TexturePixels, 6>> cubeFacesOf(const TextureRef &ref) {
  if (ref.source != TextureRef::Source::Cube) return std::nullopt;
  std::array<TexturePixels, 6> faces;
  if (ref.cubeFaces.size() == 6) {
    for (std::size_t i = 0; i < 6; ++i) {
      auto p = detail_texture3d::sliceOf(ref.cubeFaces[i]);
      if (!p) return std::nullopt;
      faces[i] = std::move(*p);
    }
    return faces;
  }
  if (!ref.resolvedPixels.ready()) return std::nullopt;
  const TexturePixels &p = *ref.resolvedPixels.pixels;
  const std::size_t face = static_cast<std::size_t>(p.width) * p.height * 4;
  if (p.layers != 6 || face == 0 || p.rgba.size() < face * 6) return std::nullopt;
  for (std::size_t i = 0; i < 6; ++i) {
    faces[i].width = p.width;
    faces[i].height = p.height;
    faces[i].components = p.components;
    faces[i].rgba.assign(p.rgba.begin() + static_cast<std::ptrdiff_t>(i * face),
                         p.rgba.begin() + static_cast<std::ptrdiff_t>((i + 1) * face));
  }
  return faces;
}

/// Irradiance / pi coefficients (layout above) of the environment in `faces`:
/// each texel's radiance (sRGB-decoded when `srgb`) weighted by its solid
/// angle, projected on the basis and convolved with the cosine lobe. A texel
/// is a patch of one colour, integrated at enough points that a face has at
/// least 16 along each side: one point per texel would give a cube of 1x1
/// faces almost twice its light.
inline std::array<SFVec3f, 9> projectIrradiance(const std::array<TexturePixels, 6> &faces,
                                                bool srgb = true) {
  std::array<double, 27> acc{};
  for (int f = 0; f < 6; ++f) {
    const TexturePixels &p = faces[static_cast<std::size_t>(f)];
    if (p.width == 0 || p.height == 0 ||
        p.rgba.size() < static_cast<std::size_t>(p.width) * p.height * 4)
      continue;
    const std::uint32_t perX = (p.width + 15) / p.width, perY = (p.height + 15) / p.height;
    const std::uint32_t nx = p.width * perX, ny = p.height * perY;
    for (std::uint32_t y = 0; y < ny; ++y)
      for (std::uint32_t x = 0; x < nx; ++x) {
        const float u = 2.0f * (static_cast<float>(x) + 0.5f) / static_cast<float>(nx) - 1.0f;
        const float v = 2.0f * (static_cast<float>(y) + 0.5f) / static_cast<float>(ny) - 1.0f;
        const float r2 = 1.0f + u * u + v * v;
        const double dOmega = 4.0 / (static_cast<double>(nx) * ny) /
                              (static_cast<double>(r2) * std::sqrt(static_cast<double>(r2)));
        const SFVec3f d = vec3::normalize(detail_envlight::faceDirection(f, u, v));
        const std::uint8_t *px =
            p.rgba.data() + (static_cast<std::size_t>(y / perY) * p.width + x / perX) * 4;
        float rgb[3];
        for (int c = 0; c < 3; ++c) rgb[c] = srgb ? detail_envlight::srgbToLinear(px[c]) : px[c] / 255.0f;
        const auto Y = detail_envlight::basis(d);
        for (int k = 0; k < 9; ++k)
          for (int c = 0; c < 3; ++c) acc[k * 3 + c] += rgb[c] * Y[k] * dOmega;
      }
  }
  // Cosine-lobe convolution A_l / pi: 1, 2/3, 1/4.
  constexpr double band[9] = {1.0, 2.0 / 3, 2.0 / 3, 2.0 / 3, 0.25, 0.25, 0.25, 0.25, 0.25};
  std::array<SFVec3f, 9> out{};
  for (int k = 0; k < 9; ++k)
    out[k] = {static_cast<float>(acc[k * 3] * band[k]), static_cast<float>(acc[k * 3 + 1] * band[k]),
              static_cast<float>(acc[k * 3 + 2] * band[k])};
  return out;
}

/// The light's irradiance / pi coefficients: diffuseCoefficients / pi when it
/// holds 27 values, else projected from diffuseTexture's faces; nullopt when
/// neither is available (no diffuse term, or a face still pending).
inline std::optional<std::array<SFVec3f, 9>> irradianceCoefficients(const EnvironmentLightDesc &L) {
  if (L.hasDiffuseCoefficients()) {
    std::array<SFVec3f, 9> c{};
    constexpr float perPi = 0.318309886f;
    for (int k = 0; k < 9; ++k)
      c[k] = {L.diffuseCoefficients[k * 3] * perPi, L.diffuseCoefficients[k * 3 + 1] * perPi,
              L.diffuseCoefficients[k * 3 + 2] * perPi};
    return c;
  }
  if (auto faces = cubeFacesOf(L.diffuseTexture)) return projectIrradiance(*faces);
  return std::nullopt;
}

/// Irradiance / pi for the environment-frame unit direction `d` (clamped at
/// zero); multiply by intensity * color and the surface's diffuse colour.
inline SFVec3f evalIrradiance(const std::array<SFVec3f, 9> &c, const SFVec3f &d) {
  const auto Y = detail_envlight::basis(d);
  SFVec3f e{0, 0, 0};
  for (int k = 0; k < 9; ++k) {
    e.x += c[k].x * Y[k];
    e.y += c[k].y * Y[k];
    e.z += c[k].z * Y[k];
  }
  return {std::max(e.x, 0.0f), std::max(e.y, 0.0f), std::max(e.z, 0.0f)};
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_ENVIRONMENT_LIGHT_HPP
