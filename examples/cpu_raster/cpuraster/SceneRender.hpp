// Render a SceneExtractor snapshot to a framebuffer.
// Use a fitted camera when no Viewpoint is authored. Draw opaque items first,
// then blended items back-to-front, then GaussianSplats (SplatRender.hpp). An
// author program can override the material.
#ifndef X3D_CPURASTER_SCENE_RENDER_HPP
#define X3D_CPURASTER_SCENE_RENDER_HPP

#include "../../LayerRender.hpp"
#include "Culling.hpp"
#include "Framebuffer.hpp"
#include "GeometryFields.hpp"
#include "Intersect.hpp"
#include "MaterialShader.hpp"
#include "Rasterizer.hpp"
#include "CameraFit.hpp"
#include "SceneExtractor.hpp"
#include "ShadowMap.hpp"
#include "SplatRender.hpp"
#include "VolumeRender.hpp"
#include "X3DExecutionContext.hpp"
#include "glsl.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::cpuraster {
using core::SFColor;
using core::SFVec3f;
using core::SFVec4f;  // SFColor etc. (ADR-0039 namespaces)

namespace rt = x3d::runtime;

// §34.4.2 GeneratedCubeMapTexture faces, keyed by TextureRef::generatedCube.node
// (six RGBA8 layers, front, back, left, right, top, bottom). Kept across frames
// by the caller: a cube whose update is NONE shows the faces last rendered.
struct GeneratedCubeCache {
  std::unordered_map<const void *, rt::extract::TexturePixelsRef> faces;
};

// §18.4.7 RenderedTexture images, keyed by TextureRef::rendered.node. Kept
// across frames by the caller: a texture not drawn this frame (singleFrame,
// updateInterval) shows the image last drawn.
struct RenderedTextureCache {
  std::unordered_map<const void *, rt::extract::TexturePixelsRef> images;
};

struct HostCamera {
  rt::Mat4 view, projection; // right-handed, reverse Z in [0,w]
};

struct RenderOptions {
  std::optional<HostCamera> hostCamera{};
  // The navigation layer's camera, in place of the bound Viewpoint's. Its far
  // plane still moves out to the scene's content (fitDepthRange).
  std::optional<rt::extract::CameraDesc> camera{};
  // Draw the backgrounds alone.
  bool backgroundOnly = false;
  int width = 800;
  int height = 600;
  glsl::vec3 clearColor{}; // without a bound Background: its default sky (7.2.2).
  // Samples per pixel of the frame: 1, or 4 for 4x multisampling (Framebuffer).
  int samples = 1;
  // Optional glyph atlas (BuiltinFont::atlas). When set, Text glyph meshes
  // (MeshData::isGlyphMesh) sample it (alpha-tested) so text renders as letters
  // instead of solid cells. Must be paired with the matching FontMetrics passed
  // to the extractor via MeshBuildOptions. Null => glyph cells fill flat.
  const Texture *glyphAtlas = nullptr;
  // Optional hook: given a RenderItem, return a FragmentShader to use instead of
  // the material model (the GLSL-interpreter author path). Return a default-
  // constructed (empty) std::function to fall through to the material shader.
  std::function<FragmentShader(const rt::extract::RenderItem &,
                               const std::vector<EyeLight> &, bool /*hasColors*/)>
      authorShaderFor;
  // Optional persistent GeneratedCubeMapTexture cache. Null => a per-call cache,
  // so only cubes whose update is not NONE are drawn (NONE leaves them white).
  GeneratedCubeCache *generatedCubes = nullptr;
  // Optional persistent RenderedTexture cache. Null => a per-call cache, so a
  // RenderedTexture not drawn this frame samples white.
  RenderedTextureCache *renderedTextures = nullptr;
};

namespace render_detail {

inline glsl::vec3 v3norm(glsl::vec3 a) { return glsl::normalize(a); }

// One X3D colour ramp: cols[0] is the pole colour (angle 0); cols[i] sits at
// angs[i-1] (the angle array holds the interior breakpoints, one fewer than the
// colours). Linearly interpolates between segments; clamps past the last angle.
inline glsl::vec3 colorRamp(float ang, const std::vector<SFColor> &cols,
                            const std::vector<float> &angs) {
  const glsl::vec3 c0 = glsl::vec3(cols.front());
  if (cols.size() == 1 || angs.empty()) return c0;
  if (ang <= angs[0]) {
    const float t = angs[0] > 1e-6f ? ang / angs[0] : 0.0f;
    return c0 + (glsl::vec3(cols[1]) - c0) * t;
  }
  for (std::size_t i = 1; i < angs.size() && i + 1 < cols.size(); ++i) {
    if (ang <= angs[i]) {
      const float span = angs[i] - angs[i - 1];
      const float t = span > 1e-6f ? (ang - angs[i - 1]) / span : 0.0f;
      return glsl::vec3(cols[i]) + (glsl::vec3(cols[i + 1]) - glsl::vec3(cols[i])) * t;
    }
  }
  return glsl::vec3(cols.back());
}

// The panorama cube shares the environment-texture face convention
// (Texture.hpp cubeFaceUv).
using x3d::cpuraster::CubeFace;
using x3d::cpuraster::FaceSample;
using x3d::cpuraster::cubeFaceUv;

// Six resolved panorama faces (X3D Background *Url fields).
struct SkyboxTextures {
  Texture front, back, right, left, top, bottom;
  bool any() const {
    return front.valid() || back.valid() || right.valid() || left.valid() ||
           top.valid() || bottom.valid();
  }
  const Texture &face(CubeFace f) const {
    switch (f) {
      case CubeFace::Front:  return front;
      case CubeFace::Back:   return back;
      case CubeFace::Right:  return right;
      case CubeFace::Left:   return left;
      case CubeFace::Top:    return top;
      case CubeFace::Bottom: return bottom;
    }
    return front;
  }
};

// Panorama colour for a view direction: the face texel composited over the
// sky/ground gradient by its alpha (§Background — the cube draws in front of the
// gradient, alpha reveals it). No/empty face -> the gradient unchanged.
inline glsl::vec3 skyboxColor(const glsl::vec3 &dir, const SkyboxTextures &sb,
                              const glsl::vec3 &gradient) {
  const FaceSample fs = cubeFaceUv(dir);
  const Texture &t = sb.face(fs.face);
  if (!t.valid()) return gradient;
  const glsl::vec4 texel = t.sample(fs.uv);
  const float a = glsl::clampf(texel.w, 0.0f, 1.0f);
  return gradient + (texel.xyz() - gradient) * a; // mix(gradient, texel, a)
}

// X3D Background sky/ground sphere (§Background). `angleFromUp` ∈ [0,π] is the
// angle between the view ray and +Y (0 = zenith, π = nadir). The sky ramp keys
// off the zenith; the ground ramp keys off the nadir and occludes the sky where
// it is defined. A lone skyColor with no angles stays flat.
inline glsl::vec3 skyGroundColor(float angleFromUp,
                                 const std::vector<SFColor> &skyColor,
                                 const std::vector<float> &skyAngle,
                                 const std::vector<SFColor> &groundColor,
                                 const std::vector<float> &groundAngle) {
  const glsl::vec3 sky = skyColor.empty()
                             ? glsl::vec3{0, 0, 0}
                             : colorRamp(angleFromUp, skyColor, skyAngle);
  if (!groundColor.empty()) {
    constexpr float kPi = 3.14159265358979323846f;
    const float fromNadir = kPi - angleFromUp;
    const float maxGround = groundAngle.empty() ? 0.0f : groundAngle.back();
    if (fromNadir <= maxGround)
      return colorRamp(fromNadir, groundColor, groundAngle);
  }
  return sky;
}

// Build the eye-space light set: every directional, point, and spot LightDesc is
// resolved into eye space (directions via transformDirection, positions via
// transformPoint). The bound NavigationInfo headlight is added as a camera-space
// directional light WHENEVER headlight is TRUE (default), independent of the
// scene's own lights — §23.4.4: headlight TRUE means the browser turns on a
// headlight regardless of other lights (FALSE turns it off).
inline std::vector<EyeLight>
buildEyeLights(const std::vector<rt::extract::LightDesc> &lights,
               const rt::Mat4 &view, bool headlightOn) {
  using Type = rt::extract::LightDesc::Type;
  const auto eyeToWorld = view.inverse();
  std::vector<EyeLight> out;
  // Annex B.6 requires eight authored lights; the browser headlight is extra.
  for (const auto &L : lights) {
    EyeLight e;
    e.color = glsl::vec3{L.color.r, L.color.g, L.color.b};
    e.intensity = L.intensity;
    e.ambientIntensity = L.ambientIntensity;
    if (L.type == Type::Directional) {
      e.dirEye = view.transformDirection(L.worldDirection);
    } else {
      // Point or Spot: a positional light at an eye-space location.
      e.positional = true;
      e.posEye = view.transformPoint(L.worldLocation);
      e.eyeToFalloff = L.worldToFalloff * eyeToWorld;
      e.attenuation =
          glsl::vec3{L.attenuation.x, L.attenuation.y, L.attenuation.z};
      e.radius = L.radius;
      if (L.type == Type::Spot) {
        e.isSpot = true;
        e.spotDirEye = view.transformDirection(L.worldDirection);
        e.beamWidth = L.beamWidth;
        e.cutOffAngle = L.cutOffAngle;
      }
    }
    out.push_back(e);
  }
  if (headlightOn) {
    EyeLight h;
    h.dirEye = glsl::vec3{0, 0, -1}; // straight down the camera's -Z.
    h.color = glsl::vec3{1, 1, 1};
    // §23.4.4 pins the headlight exactly: intensity 1, color (1 1 1),
    // ambientIntensity 0.0, direction (0 0 -1).
    h.ambientIntensity = 0.0f;
    out.push_back(h);
  }
  return out;
}

// §42 texture projectors as eye-space lights (ADR-0061): a perspective one at
// its location, a parallel one along its direction, no attenuation, its colour
// filtered by the texel it projects (rgb x alpha, as authored, white when the
// texture is unresolved) and zero outside the projection volume.
inline std::vector<EyeLight>
buildProjectorLights(const std::vector<rt::extract::ProjectorDesc> &projectors,
                     const rt::Mat4 &view) {
  std::vector<EyeLight> out;
  const rt::Mat4 invView = view.inverse();
  for (const auto &P : projectors) {
    EyeLight e;
    e.color = glsl::vec3{P.color.r, P.color.g, P.color.b};
    e.intensity = P.intensity;
    e.ambientIntensity = P.ambientIntensity;
    if (P.type == rt::extract::ProjectorDesc::Type::Perspective) {
      e.positional = true;
      e.posEye = view.transformPoint(P.worldLocation);
      e.radius = std::numeric_limits<float>::infinity();
    } else {
      e.dirEye = view.transformDirection(P.worldDirection);
    }
    auto desc = std::make_shared<const rt::extract::ProjectorDesc>(P);
    auto texture = std::make_shared<const Texture>(Texture::fromRef(P.texture, false));
    e.projected = [desc, texture, invView](const glsl::vec3 &posEye, glsl::vec3 &rgb) {
      float s = 0, t = 0;
      if (!desc->project(invView.transformPoint(posEye.toSF()), s, t)) return false;
      const glsl::vec4 texel = texture->sample(glsl::vec2{s, t});
      rgb = texel.xyz() * texel.w;
      return true;
    };
    out.push_back(std::move(e));
  }
  return out;
}

// X3D 4.1 EnvironmentLights as eye-space image-based lights. A
// GeneratedCubeMapTexture diffuse or specular texture takes its faces from
// `cubes` (drawn from the light's origin along the world axes).
inline std::vector<EyeLight>
buildEnvironmentLights(const std::vector<rt::extract::EnvironmentLightDesc> &envs,
                       const rt::Mat4 &view, const GeneratedCubeCache &cubes) {
  namespace ex = rt::extract;
  std::vector<EyeLight> out;
  const rt::Mat4 invView = view.inverse();
  for (ex::EnvironmentLightDesc L : envs) {
    for (ex::TextureRef *r : {&L.diffuseTexture, &L.specularTexture})
      if (r->generatedCube.node) {
        auto found = cubes.faces.find(r->generatedCube.node);
        r->resolvedPixels = found == cubes.faces.end()
                                ? ex::TexturePixelResult::makeFailed()
                                : ex::TexturePixelResult::makeReady(found->second);
      }
    auto E = std::make_shared<EnvironmentEyeLight>();
    auto desc = std::make_shared<const ex::EnvironmentLightDesc>(L);
    E->toEnvironment = [desc, invView](const glsl::vec3 &dEye) {
      return glsl::vec3(ex::environmentDirection(*desc, invView.transformDirection(dEye.toSF()),
                                                 desc->specularTexture));
    };
    E->toIrradiance = [desc, invView](const glsl::vec3 &dEye) {
      return glsl::vec3(ex::irradianceDirection(*desc, invView.transformDirection(dEye.toSF())));
    };
    if (auto c = ex::irradianceCoefficients(L)) {
      E->hasIrradiance = true;
      for (int k = 0; k < 9; ++k) E->irradiance[k] = glsl::vec3((*c)[k]);
    }
    E->specularLinear = Texture::fromRef(L.specularTexture, true);
    E->specularDisplay = Texture::fromRef(L.specularTexture, false);
    EyeLight e;
    e.color = glsl::vec3{L.color.r, L.color.g, L.color.b};
    e.intensity = L.intensity;
    e.ambientIntensity = L.ambientIntensity;
    e.environment = std::move(E);
    out.push_back(std::move(e));
  }
  return out;
}

// MeshData -> rasterizer Vertex array (defaults fill missing normal/color/uv).
// `volumeBoxDefault`: texture3DBoxDefault() of the item's material.
inline std::vector<Vertex> toVertices(const rt::extract::MeshData &m,
                                      bool volumeBoxDefault = true) {
  std::vector<Vertex> v(m.positions.size());
  // §33 3D texture coordinates: authored, or the §33.2.4 default.
  const std::vector<SFVec3f> str =
      m.topology == rt::extract::Topology::Triangles
          ? rt::extract::texCoords3Of(m, volumeBoxDefault)
          : std::vector<SFVec3f>{};
  for (std::size_t i = 0; i < m.positions.size(); ++i) {
    v[i].pos = m.positions[i];
    if (i < str.size()) v[i].texcoord3 = glsl::vec3(str[i]);
    if (m.isGlyphMesh || m.texcoordSets.size() > 1)
      for (const auto &set : m.texcoordSets)
        v[i].texcoordSets.push_back(i < set.size() ? glsl::vec2(set[i])
                                                   : glsl::vec2{});
    for (const auto &set : m.texcoordSets3) {
      auto &str = v[i].texcoordSets3.emplace_back();
      if (set.size() == m.positions.size()) str = glsl::vec3(set[i]);
    }
    v[i].normal = (i < m.normals.size()) ? glsl::vec3(m.normals[i])
                                         : glsl::vec3{0, 1, 0};
    v[i].color = (m.hasColors && i < m.colors.size())
                     ? glsl::vec4(m.colors[i])
                     : glsl::vec4{1, 1, 1, 1};
    v[i].texcoord = (i < m.texcoords.size()) ? glsl::vec2(m.texcoords[i])
                                             : glsl::vec2{0, 0};
    if (i < m.fogDepths.size()) v[i].fogDepth = m.fogDepths[i];
    if (i < m.texcoordWeights.size()) v[i].texcoordWeight = m.texcoordWeights[i];
    for (const auto &set : m.texcoordSetWeights)
      v[i].texcoordSetWeights.push_back(i < set.size() ? set[i] : 1.0f);
  }
  return v;
}

inline glsl::vec3 centroid(const rt::extract::MeshData &m) {
  glsl::vec3 c{0, 0, 0};
  if (m.positions.empty()) return c;
  for (const auto &p : m.positions) c = c + glsl::vec3(p);
  return c / static_cast<float>(m.positions.size());
}

// Each TextureRef reachable from a material (MultiTexture stages and cube
// faces included); `Refs` is a const or mutable TextureRef vector.
template <typename Refs, typename F> void forEachTextureRef(Refs &refs, F &&f) {
  for (auto &r : refs) {
    f(r);
    forEachTextureRef(r.multiStages, f);
    forEachTextureRef(r.cubeFaces, f);
  }
}

// Each TextureRef an item draws with: its material's (back material
// included) and its author shader fields'. `Item` is a const or mutable
// RenderItem.
template <typename Item, typename F> void forEachItemTextureRef(Item &it, F &&f) {
  forEachTextureRef(it.material.textures, f);
  if (it.material.backMaterial) forEachTextureRef(it.material.backMaterial->textures, f);
  if (it.shaderProgram)
    for (auto &field : it.shaderProgram->fields) forEachTextureRef(field.textures, f);
}

inline bool usesGeneratedCube(const rt::extract::RenderItem &it,
                              const void *node) {
  if (!node) return false;
  bool uses = false;
  forEachItemTextureRef(it, [&](const rt::extract::TextureRef &r) {
    uses = uses || r.generatedCube.node == node;
  });
  return uses;
}

inline void drawBackground(Framebuffer &fb, const rt::extract::BackgroundDesc &bg,
                           const rt::extract::ViewportRegion &region,
                           const rt::Mat4 &view, const rt::Mat4 &proj) {
  if (!bg.node) return;
  const float opacity = 1.0f - bg.transparency;
  const glsl::vec3 flat = bg.skyColor.empty() ? glsl::vec3{} : glsl::vec3(bg.skyColor.front());
  // Panorama faces are display-referred, like the background colors.
  const auto face = [](const auto &ref) { return Texture::fromRef(ref, /*srgb=*/false); };
  const SkyboxTextures skybox{face(bg.front), face(bg.back), face(bg.right),
                              face(bg.left), face(bg.top), face(bg.bottom)};
  const bool hasSkybox = skybox.any();
  if (!hasSkybox && opacity <= 0.0f) return;
  const bool hasRamp = bg.skyColor.size() > 1 || !bg.groundColor.empty();
  if (!hasSkybox && !hasRamp && opacity >= 1.0f) {
    fb.fillColor(region.x, region.y, region.width, region.height, flat);
    return;
  }

  const rt::Mat4 eyeToBackground = bg.orientation.inverse() * view.inverse();
  const bool ortho = proj.m[11] == 0.0f;
  for (int y = 0; y < region.height; ++y) {
    for (int x = 0; x < region.width; ++x) {
      glsl::vec3 color = flat;
      if (hasSkybox || hasRamp) {
        const float xn = 2.0f * (x + 0.5f) / region.width - 1.0f;
        const float yn = 2.0f * (y + 0.5f) / region.height - 1.0f;
        const SFVec3f ray = ortho ? SFVec3f{0, 0, -1}
                                 : SFVec3f{(xn + proj.m[8]) / proj.m[0], (yn + proj.m[9]) / proj.m[5], -1.0f};
        const glsl::vec3 dir = v3norm(glsl::vec3(eyeToBackground.transformDirection(ray)));
        const float angle = std::acos(glsl::clampf(dir.y, -1.0f, 1.0f));
        color = skyGroundColor(angle, bg.skyColor, bg.skyAngle, bg.groundColor, bg.groundAngle);
        if (hasSkybox) {
          // §24.4.5: only the gradient uses Background transparency. Each
          // panorama face composites over it with the texel's own alpha.
          const auto below = fb.colorAt(region.x + x, region.y + y).xyz();
          color = below + (color - below) * opacity;
          fb.setColor(region.x + x, region.y + y, {skyboxColor(dir, skybox, color), 1});
          continue;
        }
      }
      fb.blendColor(region.x + x, region.y + y, glsl::vec4(color, opacity));
    }
  }
}

// The textures a renderView() pass samples that the renderer draws itself.
struct DrawnTextures {
  const GeneratedCubeCache &cubes;
  const RenderedTextureCache &rendered;
};

inline const rt::extract::RenderItem &resolveTextures(const rt::extract::RenderItem &item,
                                                      const DrawnTextures &drawn,
                                                      rt::extract::RenderItem &withFaces) {
  namespace ex = rt::extract;
  // §34.4.2: give generated cube refs their rendered faces, as if decoded
  // from a six-layer image (Texture::fromCubeRef); §18.4.7: give rendered
  // texture refs their last drawn image.
  bool generated = false;
  auto scan = [&](const ex::TextureRef &r) {
    generated = generated || r.generatedCube.node || r.rendered.node;
  };
  forEachItemTextureRef(item, scan);
  if (!generated) return item;

  withFaces = item;
  auto patch = [&](ex::TextureRef &r) {
    if (r.rendered.node) {
      auto found = drawn.rendered.images.find(r.rendered.node);
      r.resolvedPixels = found == drawn.rendered.images.end()
                             ? ex::TexturePixelResult::makeFailed()
                             : ex::TexturePixelResult::makeReady(found->second);
      return;
    }
    if (!r.generatedCube.node) return;
    auto found = drawn.cubes.faces.find(r.generatedCube.node);
    r.resolvedPixels = found == drawn.cubes.faces.end()
                           ? ex::TexturePixelResult::makeFailed()
                           : ex::TexturePixelResult::makeReady(found->second);
  };
  forEachItemTextureRef(withFaces, patch);
  return withFaces;
}

// Use the same skinned positions and camera-facing §40 sprites in both passes.
inline const rt::extract::MeshData &meshForView(const rt::extract::SceneExtractor &extractor,
                                                rt::extract::RenderItemId id,
                                                const rt::Mat4 &cameraToWorld,
                                                rt::extract::MeshData &deformed) {
  const auto &it = extractor.item(id);
  if (it.skin) deformed = extractor.deformedMesh(id);
  else if (it.particles)
    deformed = extractor.particleMesh(id, cameraToWorld.transformDirection({1, 0, 0}),
                                     cameraToWorld.transformDirection({0, 1, 0}));
  else return *it.mesh;
  return deformed;
}

inline std::vector<glsl::vec4> clipPlanes(const rt::extract::RenderItem &it,
                                          const rt::Mat4 &viewRT) {
  namespace ex = rt::extract;
  // (§11.4.1): the descriptor carries world-space clip planes;
  // the rasterizer tests them in eye space, so map each through the view
  // matrix as a plane (p_eye = view^-T p_world).
  std::vector<glsl::vec4> clipEye;
  for (const ex::ClipPlaneDesc &cp : it.clipPlanes) {
    const SFVec4f q = rt::transformPlane(viewRT, cp.planeWorld);
    clipEye.push_back(glsl::vec4{q.x, q.y, q.z, q.w});
  }
  return clipEye;
}

// The retained particle mesh is only a template. A live colour ramp can
// lower alpha unless a Material or the template's own colours override it
// (§40.4.5). Inspect the frame without expanding all its quads a second time.
inline bool blendedForView(const rt::extract::SceneExtractor &extractor,
                           rt::extract::RenderItemId id, const rt::extract::RenderItem &it) {
  if (it.material.blended(it.mesh->colorsHaveAlpha)) return true;
  if (!it.particles || it.mesh->hasColors || it.material.alphaMode != rt::extract::AlphaMode::Auto)
    return false;
  const auto *frame = extractor.particleFrame(id);
  if (!frame || std::none_of(frame->colors.begin(), frame->colors.end(),
                             [](const auto &c) { return c.a < 1; })) return false;
  const auto appearance = rt::geombounds::getNode(*it.particles->node, "appearance");
  return !appearance || !rt::geombounds::getNode(*appearance, "material");
}

inline void drawShadowMaps(std::vector<EyeLight> &eyeLights,
                           const rt::extract::SceneExtractor &extractor,
                           const RenderOptions &opt, const examples::LayerPass &pass,
                           const rt::Mat4 &cameraToWorld, const void *exclude, const rt::Mat4 *hostClip,
                           const DrawnTextures &drawn, culling::MeshBounds &meshBounds) {
  namespace ex = rt::extract;
  const auto enabled = [](const auto &l) { return l.shadows && l.shadowIntensity > 0; };
  if (std::none_of(pass.lights.begin(), pass.lights.end(), enabled)) return;

  // Compute world bounds once per placement, then fit each directional
  // light to its own scope. Retain no copies of the expanded meshes.
  struct Placement {
    ex::RenderItemId id;
    rt::Aabb bounds;
    bool casts;
  };
  const bool fit = std::any_of(pass.lights.begin(), pass.lights.end(), [&](const auto &l) {
    return enabled(l) && l.type == ex::LightDesc::Type::Directional;
  });
  std::vector<Placement> items;
  for (auto id : pass.items) {
    const auto &it = extractor.item(id);
    if (it.volume || it.mesh->splats || usesGeneratedCube(it, exclude)) continue;
    ex::MeshData deformed;
    const auto &mesh = meshForView(extractor, id, cameraToWorld, deformed);
    if (mesh.positions.empty() || mesh.indices.empty()) continue;
    const bool casts = it.castShadow && mesh.topology == ex::Topology::Triangles &&
                       !blendedForView(extractor, id, it);
    rt::Aabb bounds;
    if (fit)
      for (const auto &p : mesh.positions) bounds.expand(it.worldTransform.transformPoint(p));
    items.push_back({id, bounds, casts});
  }

  std::size_t remaining = shadow::maxFaces;
  for (std::size_t i = 0; i < pass.lights.size() && remaining; ++i) {
    const auto &light = pass.lights[i];
    if (!enabled(light)) continue;
    rt::Aabb bounds;
    std::vector<ex::RenderItemId> casters;
    for (const auto &item : items) {
      if (!ex::lightApplies(light, extractor.item(item.id))) continue;
      bounds.unionWith(item.bounds);
      if (item.casts) casters.push_back(item.id);
    }
    if (casters.empty()) continue;
    const auto views = shadow::frusta(light, bounds, hostClip);
    if (views.empty() || views.size() > remaining) continue;
    remaining -= views.size();
    std::vector<Framebuffer> targets;
    targets.reserve(views.size());
    for (std::size_t f = 0; f < views.size(); ++f)
      targets.emplace_back(shadow::side, shadow::side, 1, Framebuffer::Attachments::DepthOnly);

    for (auto id : casters) {
      const auto &source = extractor.item(id);
      ex::MeshData deformed;
      const auto &mesh = meshForView(extractor, id, cameraToWorld, deformed);
      const auto box = meshBounds.get(source, mesh);
      const ex::ViewportRegion face{0, 0, shadow::side, shadow::side, 1};
      std::array<bool, shadow::maxFaces> visible{};
      bool any = false;
      for (std::size_t f = 0; f < views.size(); ++f) {
        const auto &[view, proj] = views[f];
        visible[f] = !culling::culled(source, mesh, box, glsl::mat4(view), glsl::mat4(proj),
                                      face, 1, /*shadow=*/true);
        any |= visible[f];
      }
      if (!any) continue;
      ex::RenderItem withFaces;
      const auto &it = resolveTextures(source, drawn, withFaces);
      const bool boxDefault = ex::texture3DBoxDefault(it.material.textures);
      const auto verts = toVertices(mesh, boxDefault);
      FragmentShader discard;
      if (it.material.alphaMode == ex::AlphaMode::Mask)
        discard = makeMaterialShader(it.material, {}, VertexColors::of(mesh), !mesh.hasNormals);
      if (mesh.isGlyphMesh && mesh.atlas && opt.glyphAtlas)
        discard = [atlas = opt.glyphAtlas, mask = std::move(discard)](
                      const FragmentInput &f, glsl::vec4 &out) {
          return atlas->sample(f.texcoord).w >= 0.5f && (!mask || mask(f, out));
        };
      for (std::size_t f = 0; f < views.size(); ++f) {
        if (!visible[f]) continue;
        const auto &[view, proj] = views[f];
        Rasterizer raster(targets[f]);
        raster.setTexcoords3BoxDefault(boxDefault);
        raster.setTexcoords3Authored(!mesh.texcoords3.empty() &&
                                     mesh.texcoords3.size() == mesh.positions.size());
        raster.drawTriangles(verts, mesh.indices, glsl::mat4(it.worldTransform),
                             glsl::mat4(view), glsl::mat4(proj),
                             glsl::normalMatrix(view * it.worldTransform), mesh.ccw,
                             false, BlendMode::ShadowDepth, discard, it.material.fill,
                             clipPlanes(it, view));
      }
    }
    auto map = std::make_shared<shadow::Map>();
    for (std::size_t f = 0; f < views.size(); ++f) {
      const auto &[view, proj] = views[f];
      map->faces.push_back({glsl::mat4(proj * (view * cameraToWorld)),
                            std::move(targets[f]).takeDepth()});
    }
    const float intensity = std::min(1.0f, light.shadowIntensity);
    eyeLights[i].shadowVisibility = [map, intensity](const glsl::vec3 &posEye,
                                                     const glsl::vec3 &normalEye) {
      return 1.0f - intensity * map->occlusion(posEye, normalEye);
    };
  }
}

using rt::extract::reverseProjection;

// Orthographic projection and linear depth images need a finite span.
// For an unlimited perspective depth image this only sets the white point.
inline void fitDepthRange(rt::extract::CameraDesc &camera, const examples::LayerPass &pass,
                          const rt::extract::SceneExtractor &extractor, bool depthMap = false) {
  if (camera.farLimited || !(camera.ortho || depthMap)) return;
  auto bounds = examples::layerBounds(extractor, pass);
  // Include the positions drawn this frame, even when a skin has moved
  // beyond the base mesh or the particle template has no vertices.
  const auto cameraToWorld = camera.viewMatrix.inverse();
  for (auto id : pass.items) {
    const auto &it = extractor.item(id);
    if (!it.skin && !it.particles) continue;
    rt::extract::MeshData deformed;
    rt::Aabb local;
    for (const auto &p : meshForView(extractor, id, cameraToWorld, deformed).positions)
      local.expand(p);
    bounds.unionWith(local.transformed(it.worldTransform));
  }
  if (bounds.empty) return;
  const double depth = std::max(camera.nearPlane, -bounds.transformed(camera.viewMatrix).min.z);
  camera.farPlane = static_cast<float>(std::min<double>(std::numeric_limits<float>::max(), 2 * depth));
}

// Draw one layer into the target. A generated cube face uses the same draw
// path with a face camera and excludes the geometry sampling that cube. A
// RenderedTexture pass (examples::renderedTexturePass) draws its scene into
// the whole target (`fixedRegion`). Generated cube and rendered texture refs
// sample the images in `drawn`.
inline void renderView(Framebuffer &fb, rt::extract::SceneExtractor &extractor,
                       const RenderOptions &opt, const examples::LayerPass &pass,
                       const rt::extract::CameraDesc &camera,
                       const rt::extract::ViewportRegion &region,
                       const void *exclude, const DrawnTextures &drawn, culling::MeshBounds &meshBounds,
                       bool fixedRegion = false, const rt::Mat4 *hostProjection = nullptr) {
  namespace ex = rt::extract;

  const rt::Mat4 &viewRT = camera.viewMatrix;
  const glsl::mat4 viewG(viewRT);
  fb.clearDepth(region.x, region.y, region.width, region.height);
  const auto projection = hostProjection ? *hostProjection : reverseProjection(camera, region.aspect);
  drawBackground(fb, pass.layer.background, region, viewRT, projection);
  if (pass.items.empty() && pass.boxes.empty()) return;

  const auto &lights = pass.lights;
  std::vector<EyeLight> eyeLights = buildEyeLights(lights, viewRT, pass.layer.headlight);
  const auto &projectors = pass.projectors;
  std::vector<EyeLight> projectorLights = buildProjectorLights(projectors, viewRT);
  const std::vector<EyeLight> environmentLights =
      buildEnvironmentLights(pass.environmentLights, viewRT, drawn.cubes);
  const rt::Mat4 cameraToWorld = viewRT.inverse();
  const auto clip = hostProjection ? projection * viewRT : rt::Mat4{};
  drawShadowMaps(eyeLights, extractor, opt, pass, cameraToWorld, exclude,
                 hostProjection ? &clip : nullptr, drawn, meshBounds);

  // §42.3.1 texture projectors retain their eye-space ray test.
  if (std::any_of(projectors.begin(), projectors.end(), [](const auto &p) { return p.shadows; })) {
    const auto extent = examples::layerBounds(extractor, pass).size();
    const float scale = std::hypot(extent.x, extent.y, extent.z);
    const float inverseScale = scale > 0 ? 1.0f / scale : 1.0f;
    auto triangles = std::make_shared<std::vector<std::array<SFVec3f, 3>>>();
    for (ex::RenderItemId id : pass.items) {
      const auto &it = extractor.item(id);
      if (!it.castShadow || it.mesh->topology != ex::Topology::Triangles ||
          usesGeneratedCube(it, exclude))
        continue;
      const ex::MeshData deformed =
          it.skin ? extractor.deformedMesh(id) : ex::MeshData{};
      const auto &mesh = it.skin ? deformed : *it.mesh;
      const auto mv = viewRT * it.worldTransform;
      for (std::size_t j = 0; j + 2 < mesh.indices.size(); j += 3) {
        std::array<SFVec3f, 3> t;
        for (int k = 0; k < 3; ++k)
          t[k] = (glsl::vec3(
                      mv.transformPoint(mesh.positions[mesh.indices[j + k]])) *
                  inverseScale)
                     .toSF();
        triangles->push_back(t);
      }
    }
    const auto shadowOf = [&](const EyeLight &light, float intensity) {
      intensity = std::clamp(intensity, 0.0f, 1.0f);
      return [triangles, light, intensity, inverseScale](const glsl::vec3 &p, const glsl::vec3 &) {
        const auto delta = light.positional ? light.posEye - p : -light.dirEye;
        const float distance = light.positional
                                   ? glsl::length(delta)
                                   : std::numeric_limits<float>::infinity();
        const auto direction = glsl::normalize(delta);
        // Offset along the ray to avoid numerical self-intersections.
        constexpr float epsilon = 1e-5f;
        rt::Ray ray{(p * inverseScale + direction * epsilon).toSF(),
                    direction.toSF()};
        for (const auto &t : *triangles)
          if (auto hit = rt::rayTriangle(ray, t[0], t[1], t[2]);
              hit && *hit > epsilon && *hit < distance * inverseScale - epsilon)
            return 1.0f - intensity;
        return 1.0f;
      };
    };
    for (std::size_t p = 0; p < projectors.size(); ++p)
      if (projectors[p].shadows)
        projectorLights[p].shadowVisibility =
            shadowOf(projectorLights[p], projectors[p].shadowIntensity);
  }

  // §24.4.2: both the selected range and the fragment distance use
  // the same scaled fog frame.
  const std::vector<ex::LocalFogDesc> &localFogs = extractor.snapshotLocalFogs();
  auto fogParams = [&](const ex::RenderItem &it) {
    const ex::FogDesc fd = ex::fogOfItem(it, pass.layer.fog, localFogs);
    FogParams fog;
    fog.color = glsl::vec3(fd.color);
    fog.type = (fd.fogType == ex::FogDesc::Type::Exponential) ? 1 : 0;
    fog.visibilityRange = fd.visibilityRange;
    fog.eyeToFogDistance = fd.worldToFogDistance * cameraToWorld;
    return fog;
  };

  // Share only local sort and culling data across placements in this view.
  // Each binding has one pose, but can drive meshes with different corners.
  struct SkinMetrics {
    SFVec3f center;
    rt::Aabb bounds;
  };
  using SkinKey = std::pair<const ex::MeshData *, const rt::hanim::SkinBinding *>;
  std::map<SkinKey, SkinMetrics> metrics;
  const auto metricsFor = [&](ex::RenderItemId id, const ex::RenderItem &item) -> const SkinMetrics & {
    const auto &mesh = *item.mesh;
    auto [entry, inserted] = metrics.try_emplace(SkinKey{&mesh, item.skin->binding.get()});
    auto &result = entry->second;
    if (inserted) {
      // Match deformedMesh's gather, including repeated and unbound corners.
      const auto &positions = extractor.skinFrame(id).posedPositions;
      glsl::vec3 sum{0, 0, 0};
      bool finite = true;
      const auto &index = mesh.sourceCoordIndex;
      for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
        const auto &p = i < index.size() && index[i] < positions.size()
                            ? positions[index[i]] : mesh.positions[i];
        sum = sum + glsl::vec3(p);
        finite = finite && std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z);
        if (finite) result.bounds.expand(p);
      }
      if (!finite) result.bounds = {};
      result.center = (sum / static_cast<float>(mesh.positions.size())).toSF();
    }
    return result;
  };

  // Partition opaque and transparent items.
  std::vector<ex::RenderItemId> opaque;
  std::vector<std::pair<float, ex::RenderItemId>> blended; // (eyeZ, id)
  std::vector<const ex::RenderItem *> splats;              // X3D 4.1 GaussianSplats
  std::vector<const ex::RenderItem *> volumes;             // §41 volume data
  for (ex::RenderItemId id : pass.items) {
    const ex::RenderItem &it = extractor.item(id);
    if (it.mesh->positions.empty() && !it.particles) continue;
    if (it.volume) {
      volumes.push_back(&it);
      continue;
    }
    if (it.mesh->splats) {
      splats.push_back(&it);
      continue;
    }
    if (!blendedForView(extractor, id, it)) { // §12.4.2: OPAQUE and MASK are never mixed
      opaque.push_back(id);
    } else {
      const SFVec3f local = it.particles ? SFVec3f{0, 0, 0}
                            : it.skin ? metricsFor(id, it).center : centroid(*it.mesh).toSF();
      glsl::vec3 wc = it.worldTransform.transformPoint(local);
      glsl::vec3 ec = viewRT.transformPoint(wc.toSF());
      blended.emplace_back(ec.z, id);
    }
  }
  std::stable_sort(blended.begin(), blended.end(),
                   [](const auto &a, const auto &b) { return a.first < b.first; });

  // Retain at most one fully deformed mesh, only for draws needing corners.
  const ex::RenderItem *lastSkin = nullptr;
  ex::MeshData posed;
  auto drawOne = [&](ex::RenderItemId id, BlendMode blend) {
    const auto &source = extractor.item(id);
    if (usesGeneratedCube(source, exclude)) return;
    // Keep the full blended list through the sort: dropping an invisible
    // item can change the order of equal-depth neighbours.
    const auto itemRegion = exclude || fixedRegion ? region : ex::viewportRegion(source.viewport, fb.width(), fb.height());
    if (itemRegion.empty()) return;
    const glsl::mat4 projG(hostProjection ? projection : reverseProjection(camera, itemRegion.aspect));
    ex::MeshData deformed;
    const bool skin = source.skin && blend == BlendMode::Blend && !source.particles;
    const auto &layout = skin ? *source.mesh : meshForView(extractor, id, cameraToWorld, deformed);
    if (layout.positions.empty() || layout.indices.empty()) return;
    const auto bounds = skin ? metricsFor(id, source).bounds : meshBounds.get(source, layout);
    const auto fetchMesh = [&]() -> const ex::MeshData & {
      if (!skin) return layout;
      if (!lastSkin || lastSkin->geometry != source.geometry || lastSkin->skin != source.skin) {
        posed = extractor.deformedMesh(id);
        lastSkin = &source;
      }
      return posed;
    };
    if (culling::culled(source, layout.topology, fetchMesh, bounds, viewG, projG, itemRegion, fb.samples())) return;
    const auto &mesh = fetchMesh();
    ex::RenderItem withFaces;
    const auto &it = resolveTextures(source, drawn, withFaces);
    // §36.4.3: a LayoutLayer's content is drawn only inside its rectangle.
    const auto scissor = exclude || fixedRegion
                             ? itemRegion
                             : ex::clipRegion(it.clip, fb.width(), fb.height());
    Rasterizer raster(fb, itemRegion, scissor);
    // §17.2.1.2: the lights in scope at this placement, then the headlight
    // (the entry buildEyeLights appends after the scene's lights).
    std::vector<EyeLight> scopedLights;
    for (std::size_t i = 0; i < lights.size(); ++i)
      if (ex::lightApplies(lights[i], it)) scopedLights.push_back(eyeLights[i]);
    scopedLights.insert(scopedLights.end(),
                        eyeLights.begin() + static_cast<std::ptrdiff_t>(lights.size()),
                        eyeLights.end());
    // §42: the texture projectors in scope join the built-in shaders' lights
    // (author shaders see only scopedLights).
    std::vector<EyeLight> itemLights = scopedLights;
    for (std::size_t p = 0; p < projectors.size(); ++p)
      if (ex::projectorApplies(projectors[p], it)) itemLights.push_back(projectorLights[p]);
    // X3D 4.1 EnvironmentLights in scope.
    for (std::size_t e = 0; e < pass.environmentLights.size(); ++e)
      if (ex::environmentLightApplies(pass.environmentLights[e], it))
        itemLights.push_back(environmentLights[e]);

    // §24.4.3: an item inside a LocalFog's grouping scope is fogged by that
    // LocalFog (nearest wins); otherwise the bound global Fog applies.
    const FogParams fog = fogParams(it);
    const bool boxDefault = ex::texture3DBoxDefault(it.material.textures);
    std::vector<Vertex> verts = toVertices(mesh, boxDefault);
    raster.setTexcoords3BoxDefault(boxDefault);
    // §17.2.2.3: a Color node keeps the material's alpha. The surface shaders
    // take it from the material; lines, points and author shaders read it here.
    if (mesh.hasColors && !mesh.colorsHaveAlpha)
      for (Vertex &vertex : verts) vertex.color.w = 1.0f - it.material.transparency;
    raster.setTexcoords3Authored(!mesh.texcoords3.empty() &&
                                 mesh.texcoords3.size() == mesh.positions.size());
    const glsl::mat4 modelG(it.worldTransform);
    const glsl::mat3 normalMat = glsl::normalMatrix(viewRT * it.worldTransform);
    const ex::FillPropertiesDesc &fill = it.material.fill;

    const auto clipEye = clipPlanes(it, viewRT);

    const bool textured = !it.material.textures.empty() ||
                          (it.material.backMaterial && !it.material.backMaterial->textures.empty());
    // Glyph coverage uses atlas UVs. The material shader samples the
    // independent Text appearance coordinates from the surface UV sets.
    if (mesh.isGlyphMesh && mesh.atlas && opt.glyphAtlas) {
      FragmentShader glyphFs = [atlas = opt.glyphAtlas,
                                surface = makeMaterialShader(it.material, itemLights, VertexColors::of(mesh), false,
                                                             fog)](const FragmentInput &f, glsl::vec4 &out) {
        return atlas->sample(f.texcoord).w >= 0.5f && surface(f, out);
      };
      raster.drawTriangles(verts, mesh.indices, modelG, viewG, projG, normalMat,
                           mesh.ccw, /*solid=*/false, blend,
                           withFillProperties(std::move(glyphFs), fill, fog), fill,
                           clipEye);
      return;
    }

    // §11.2.2.5: authored normals light lines/points; otherwise use their
    // unlit material color, which differs from a lit Material's diffuse color.
    const glsl::vec4 linePointColor =
        glsl::vec4(it.material.unlitGeometryRGBA());
    FragmentShader linePointShader;
    if (mesh.hasNormals && mesh.topology != ex::Topology::Triangles)
      linePointShader = makeMaterialShader(it.material, itemLights, VertexColors::of(mesh), false, fog);
    raster.setPrimitiveBlend(blend);
    if (mesh.topology == ex::Topology::Lines) {
      // §12.4.4 LineProperties.linewidthScaleFactor (0/absent => default width).
      const float w = it.material.line.applied && it.material.line.linewidthScaleFactor > 0.0f
                          ? it.material.line.linewidthScaleFactor
                          : 1.0f;
      // §12.4.4: linetype applies only when `applied` is TRUE.
      const int linetype = it.material.line.applied ? it.material.line.linetype : 1;
      raster.drawLines(verts, mesh.indices, modelG, viewG, projG, linePointColor,
                       mesh.hasColors, w, linePointShader, linetype);
      return;
    }
    if (mesh.topology == ex::Topology::Points) {
      // §12.4.7 PointProperties: scale + distance attenuation clamped to [min,max].
      const ex::PointPropertiesDesc &pp = it.material.point;
      if (pp.sprite && !linePointShader) {
        auto material = it.material;
        material.model = ex::MaterialModel::Unlit;
        linePointShader = makeUnlitShader(material, VertexColors::of(mesh), fog);
      }
      raster.drawPoints(verts, mesh.indices, modelG, viewG, projG, linePointColor,
                        mesh.hasColors, pp.pointSizeScaleFactor,
                        glsl::vec3{pp.attenuation.x, pp.attenuation.y,
                                   pp.attenuation.z},
                        pp.pointSizeMinValue, pp.pointSizeMaxValue,
                        linePointShader, pp.sprite);
      return;
    }

    const bool forceUnlit = !mesh.hasNormals;
    FragmentShader fs;
    if (opt.authorShaderFor) fs = opt.authorShaderFor(it, scopedLights, mesh.hasColors);
    if (!fs) {
      raster.setTextureInputs(textured);
      if (auto stream = extractor.normalFrameStream(id); stream.count) {
        const auto mv = viewRT * it.worldTransform;
        raster.uvFrame = [&mesh, mv, stream = std::move(stream)](std::size_t i) {
          auto f = normalmap::frame(mesh, i, stream[i]);
          auto eye = [&](normalmap::Axis &v) {
            auto d = mv.transformDirection({v.x, v.y, v.z});
            v = normalmap::scale(d.x, d.y, d.z);
          };
          eye(f.tangent);
          eye(f.companion);
          return f;
        };
      }
      fs = makeMaterialShader(it.material, itemLights, VertexColors::of(mesh), forceUnlit,
                              fog);
    }
    raster.drawTriangles(verts, mesh.indices, modelG, viewG, projG, normalMat,
                         mesh.ccw, mesh.solid, blend,
                         withFillProperties(std::move(fs), fill, fog), fill, clipEye);
  };

  for (ex::RenderItemId id : opaque) drawOne(id, BlendMode::Opaque);
  if (!pass.boxes.empty()) {
    std::vector<Vertex> corners;
    for (const SFVec3f &corner : examples::kBoxCorners) corners.push_back({.pos = glsl::vec3(corner)});
    const std::vector<std::uint32_t> edges(examples::kBoxEdges.begin(), examples::kBoxEdges.end());
    for (const rt::Mat4 &box : pass.boxes)
      Rasterizer(fb, region).drawLines(corners, edges, glsl::mat4(box), viewG,
                                       glsl::mat4(projection), glsl::vec4(1), false);
  }
  for (const auto &kv : blended) drawOne(kv.second, BlendMode::Blend);
  drawVolumes(fb, volumes, pass.lights, pass.layer.headlight, pass.layer.fog, localFogs, viewRT, projection, region);
  drawSplats(fb, splats, viewRT, projection, region);
}

// A drawn RenderedTexture as texture pixels: colorDepth channels (1: R as
// grey, 2: R as grey + alpha, 3: RGB, 4: RGBA, as a GPU target of that many
// channels stores them), or with depthMap the linear eye depth
// between the near and far planes as grey (0 near, 1 far; empty pixels far).
inline rt::extract::TexturePixels
renderedTexturePixels(const Framebuffer &image, const rt::extract::RenderedTextureDesc &d,
                      const rt::extract::CameraDesc &camera) {
  rt::extract::TexturePixels px;
  px.width = static_cast<std::uint32_t>(image.width());
  px.height = static_cast<std::uint32_t>(image.height());
  px.components = static_cast<std::uint32_t>(d.depthMap ? 1 : d.colorDepth);
  px.rgba = image.pixels();
  for (int y = 0; y < image.height(); ++y)
    for (int x = 0; x < image.width(); ++x) {
      std::uint8_t *p = px.rgba.data() + (static_cast<std::size_t>(y) * image.width() + x) * 4;
      if (d.depthMap) {
        const float z = image.depth(x, y);
        float depth = 1.0f - z;
        if (!camera.ortho && z > 0) {
          const float a = camera.nearPlane * (1.0f - z);
          const float span = camera.farLimited ? a + camera.farPlane * z
                                               : (camera.farPlane - camera.nearPlane) * z;
          depth = std::min(1.0f, a / span);
        }
        p[0] = p[1] = p[2] = static_cast<std::uint8_t>(std::lround(depth * 255.0f));
        p[3] = 255;
        continue;
      }
      if (d.colorDepth <= 2) p[1] = p[2] = p[0]; // a one-channel target keeps R
      if (d.colorDepth == 1 || d.colorDepth == 3) p[3] = 255;
    }
  return px;
}

} // namespace render_detail

inline Framebuffer renderScene(const rt::X3DExecutionContext &ctx,
                               rt::extract::SceneExtractor &extractor,
                               const RenderOptions &opt) {
  namespace ex = rt::extract;
  using render_detail::DrawnTextures;
  using render_detail::forEachItemTextureRef;
  using render_detail::renderView;
  using render_detail::renderedTexturePixels;
  using render_detail::v3norm;

  Framebuffer fb(opt.width, opt.height, opt.samples);
  fb.fillColor(0, 0, fb.width(), fb.height(), opt.clearColor);
  // The CPU host refreshes the full snapshot before each frame.
  auto passes = examples::planLayers(extractor, fb.width(), fb.height(),
                                     [&opt](ex::RenderItemId) { return !opt.backgroundOnly; });
  const bool layered = ctx.layerIndex().layerSet() != nullptr;
  culling::MeshBounds meshBounds;
  for (auto &pass : passes) {
    auto &layer = pass.layer;
    auto &camera = layer.camera;
    if (opt.hostCamera && layer.active) {
      camera.viewMatrix = opt.hostCamera->view;
      continue; // The host projection owns both depth planes.
    }
    if (opt.camera && layer.active) {
      camera = *opt.camera;
    } else if (!layered && !ctx.boundViewpoint(layer.node)) {
      // Frame the scene when it provides no Viewpoint. A bound NavigationInfo
      // still supplies the clipping distances for this camera (§23.4.4).
      if (const auto bounds = extractor.sceneWorldBounds(); !bounds.empty) {
        camera.viewMatrix =
            rt::extract::fitCamera(bounds, camera.fieldOfView, {0.45f, 0.35f, 1.0f}, 1.25f)
                .viewMatrix;
        if (!layer.navigationInfo) rt::extract::fitClipPlanes(camera, bounds);
      }
    }
    render_detail::fitDepthRange(camera, pass, extractor);
  }

  // §18.4.7 RenderedTexture images, drawn before anything samples them
  // (renderedTextures() lists nested textures first). A texture not drawn this
  // frame keeps its last image. A scene without a Background clears to
  // transparent black.
  RenderedTextureCache frameImages;
  RenderedTextureCache &images = opt.renderedTextures ? *opt.renderedTextures : frameImages;
  const auto textures = opt.backgroundOnly ? std::vector<ex::RenderedTextureDesc>{}
                                           : extractor.renderedTextures();
  {
    GeneratedCubeCache noCubes;
    const GeneratedCubeCache &cubesSoFar = opt.generatedCubes ? *opt.generatedCubes : noCubes;
    for (const ex::RenderedTextureDesc &d : textures) {
      if (!d.render) continue;
      auto pass = examples::renderedTexturePass(extractor, d, [](ex::RenderItemId) { return true; });
      // The shared GL pass fits both distances. Preserve the capture's
      // effective near distance and any authored far limit.
      pass.layer.camera = d.camera;
      render_detail::fitDepthRange(pass.layer.camera, pass, extractor, d.depthMap);
      Framebuffer image(pass.region.width, pass.region.height);
      for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) image.setColor(x, y, glsl::vec4{0, 0, 0, 0});
      renderView(image, extractor, opt, pass, pass.layer.camera, pass.region, nullptr,
                 DrawnTextures{cubesSoFar, images}, meshBounds, /*fixedRegion=*/true);
      images.images[d.node] = std::make_shared<const ex::TexturePixels>(renderedTexturePixels(
          image, d, pass.layer.camera));
    }
  }

  // §34.4.2 GeneratedCubeMapTexture faces (SceneExtractor::generatedCubeMaps)
  // Each cube whose update is not NONE is re-rendered before the frame: six
  // size x size views with a pi/2 field of view from its origin along the world
  // axes (ADR-0108), in Figure 34.1 face order, with the pass generatedCubePass picks.
  // Faces of other generated cubes come from the cache as it was before this
  // frame.
  GeneratedCubeCache frameCache;
  GeneratedCubeCache &cache = opt.generatedCubes ? *opt.generatedCubes : frameCache;
  struct PendingCube {
    const void *node;
    int size;
    rt::Mat4 world;
    const examples::LayerPass *pass;
  };
  std::vector<PendingCube> pending;
  // With one populated default layer and no nested scenes, planLayers has
  // already collected every environment light. If there are none, the only
  // possible cube users are the placements, including those outside the
  // camera. Avoid another scene walk when no cube view can be requested.
  const auto samplesCube = [&](ex::RenderItemId id) {
    bool found = false;
    forEachItemTextureRef(extractor.item(id), [&](const ex::TextureRef &r) {
      if (r.generatedCube.node) found = true;
    });
    return found;
  };
  if (opt.backgroundOnly) {
    // Nothing in the picture samples a cube.
  } else if (layered || !textures.empty() || passes.size() != 1 || passes.front().items.empty() ||
      passes.front().items.size() != extractor.itemCount() || !passes.front().environmentLights.empty() ||
      std::ranges::any_of(passes.front().items, samplesCube)) {
    for (const ex::GeneratedCubeMapDesc &d : extractor.generatedCubeMaps()) {
      const examples::LayerPass *pass = examples::generatedCubePass(passes, d);
      if (!d.render || !pass) continue;
      pending.push_back({d.node, examples::renderTargetSide(d.size),
                         rt::Mat4::translation(d.worldOrigin), pass});
    }
  }
  if (!pending.empty()) {
    const GeneratedCubeCache previous = cache;
    for (const auto &p : pending) {
      const glsl::vec3 origin(p.world.transformPoint({0, 0, 0}));
      auto axis = [&](float x, float y, float z) {
        return v3norm(glsl::vec3(p.world.transformDirection({x, y, z})));
      };
      // front -Z, back +Z, left -X, right +X, top +Y, bottom -Y: (look, up).
      const std::array<std::array<glsl::vec3, 2>, 6> faces{{
          {axis(0, 0, -1), axis(0, 1, 0)},
          {axis(0, 0, 1), axis(0, 1, 0)},
          {axis(-1, 0, 0), axis(0, 1, 0)},
          {axis(1, 0, 0), axis(0, 1, 0)},
          {axis(0, 1, 0), axis(0, 0, 1)},
          {axis(0, -1, 0), axis(0, 0, -1)},
      }};
      auto faceCamera = p.pass->layer.camera;
      faceCamera.ortho = false;
      faceCamera.fieldOfView = 1.57079632679f;
      const ex::ViewportRegion faceRegion{0, 0, p.size, p.size, 1.0f};
      ex::TexturePixels pixels;
      pixels.width = pixels.height = static_cast<std::uint32_t>(p.size);
      pixels.layers = 6;
      for (const auto &[look, up] : faces) {
        Framebuffer face(p.size, p.size);
        face.fillColor(0, 0, p.size, p.size, opt.clearColor);
        const glsl::vec3 at = origin + look;
        faceCamera.viewMatrix = rt::extract::lookAt({origin.x, origin.y, origin.z},
                                                    {at.x, at.y, at.z}, {up.x, up.y, up.z});
        renderView(face, extractor, opt, *p.pass, faceCamera, faceRegion, p.node,
                   DrawnTextures{previous, images}, meshBounds);
        const std::vector<std::uint8_t> facePixels = face.pixels();
        pixels.rgba.insert(pixels.rgba.end(), facePixels.begin(), facePixels.end());
      }
      for (std::size_t i = 3; i < pixels.rgba.size(); i += 4)
        pixels.rgba[i] = 255; // an environment is opaque.
      cache.faces[p.node] =
          std::make_shared<const ex::TexturePixels>(std::move(pixels));
    }
  }

  for (const auto &pass : passes)
    renderView(fb, extractor, opt, pass, pass.layer.camera, pass.region, nullptr,
               DrawnTextures{cache, images}, meshBounds, false,
               opt.hostCamera && pass.layer.active ? &opt.hostCamera->projection : nullptr);
  return fb;
}

} // namespace x3d::cpuraster

#endif // X3D_CPURASTER_SCENE_RENDER_HPP
