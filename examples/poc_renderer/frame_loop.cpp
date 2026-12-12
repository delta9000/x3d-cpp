#include "detail/RendererDetail.hpp"
#include <GLFW/glfw3.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "CameraFit.hpp"
#include "GeometryBounds.hpp"
#include "Mat4.hpp"
#include "MediaTimeSystem.hpp"
#include "SceneExtractor.hpp"
#include "ShaderBindingPlan.hpp"
#include "SplatProjection.hpp"
#include "StbttFontLibrary.hpp"
#include "StbttGlyphAtlas.hpp"
#include "Texture3D.hpp"
#include "VolumeTrace.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "../LayerRender.hpp"
#include "draw_math.hpp"
#include "input.hpp"
#include "volume_gl.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace poc::detail {

namespace {

using x3d::runtime::Mat4;
using x3d::runtime::Aabb;
using namespace x3d::core;
using namespace x3d::nodes;

namespace render = x3d::examples;
using ex::lookAt;
using ex::perspective;

void setRegion(const ex::ViewportRegion &region) {
  glViewport(region.x, region.y, region.width, region.height);
  glScissor(region.x, region.y, region.width, region.height);
}

// The viewport region, then a scissor narrowed to `clip` (§36.4.3).
void setRegion(const ex::ViewportRegion &region, const ex::ViewportRegion &clip) {
  glViewport(region.x, region.y, region.width, region.height);
  const auto s = ex::intersect(region, clip);
  glScissor(s.x, s.y, s.width, s.height);
}

// Minimal vec3 helpers + a right-handed, Y-up, column-major lookAt (GL convention,
// camera looks down its -Z). Used to frame a scene that authors no Viewpoint —
// X3DExecutionContext::viewMatrix() returns identity in that case (eye at origin),
// so a large/offset model would sit mostly behind or far from the camera. A real
// browser "views all"; we do the same: place the eye back along a 3/4 direction at
// a distance that fits the scene's bounding sphere in the FOV, looking at its center.
SFVec3f v3sub(const SFVec3f &a, const SFVec3f &b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
SFVec3f v3add(const SFVec3f &a, const SFVec3f &b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
SFVec3f v3mul(const SFVec3f &a, float s) { return {a.x*s, a.y*s, a.z*s}; }
float v3dot(const SFVec3f &a, const SFVec3f &b) { return a.x*b.x + a.y*b.y + a.z*b.z; }
SFVec3f v3norm(const SFVec3f &a) {
  float L = std::sqrt(v3dot(a, a));
  return L > 1e-9f ? v3mul(a, 1.0f/L) : SFVec3f{0,0,1};
}
// Orthographic projection over [-r,r]^2 and [zNear,zFar] (GL clip-z [-1,1]).
Mat4 orthographic(float r, float zNear, float zFar) {
  Mat4 m = Mat4::identity();
  m.m[0] = 1.0f / r;
  m.m[5] = 1.0f / r;
  m.m[10] = -2.0f / (zFar - zNear);
  m.m[14] = -(zFar + zNear) / (zFar - zNear);
  return m;
}

// §17.3.1 shadows (shadow.glsl): the world view-projection of each depth-map
// layer for one shadow-enabled light, framed on the scene's bounding sphere.
// A DirectionalLight gets one orthographic layer; a SpotLight one perspective
// layer over its cone (or the six cube faces when the cone is too wide for a
// single frustum); a PointLight six 92-degree faces (slight overlap, so every
// direction lands in one).
std::vector<Mat4> shadowLayers(const ex::LightDesc &L, const SFVec3f &center,
                               float radius) {
  const auto upFor = [](const SFVec3f &d) {
    return std::fabs(d.y) > 0.99f ? SFVec3f{1, 0, 0} : SFVec3f{0, 1, 0};
  };
  if (L.type == ex::LightDesc::Type::Directional) {
    const SFVec3f dir = v3norm(L.worldDirection);
    const SFVec3f eye = v3sub(center, v3mul(dir, 2.0f * radius));
    return {orthographic(radius, 0.5f * radius, 3.5f * radius) *
            lookAt(eye, center, upFor(dir))};
  }
  const SFVec3f at = L.worldLocation;
  const float zFar = std::sqrt(v3dot(v3sub(at, center), v3sub(at, center))) +
                     radius * 1.01f;
  const float zNear = (std::max)(zFar * 1e-3f, 1e-4f);
  if (L.type == ex::LightDesc::Type::Spot && L.cutOffAngle < 1.4f) {
    const SFVec3f dir = v3norm(L.worldDirection);
    return {perspective(2.0f * L.cutOffAngle + 0.02f, 1.0f, zNear, zFar) *
            lookAt(at, v3add(at, dir), upFor(dir))};
  }
  const Mat4 proj = perspective(92.0f * 3.14159265f / 180.0f, 1.0f, zNear, zFar);
  const SFVec3f axes[6] = {{1, 0, 0}, {-1, 0, 0}, {0, 1, 0},
                           {0, -1, 0}, {0, 0, 1}, {0, 0, -1}};
  std::vector<Mat4> out;
  for (const SFVec3f &a : axes) out.push_back(proj * lookAt(at, v3add(at, a), upFor(a)));
  return out;
}

// The material slots' texture mappings; stage i is mapping kSlotMappings + i
// (texgen.glsl).
constexpr int kSlotMappings = 7;

// Texture unit of MultiTexture stage i (units 12-15 hold the cube and the
// projectors).
int stageUnit(int i) { return i < 4 ? 8 + i : 16 + (i - 4); }

// The shaders' uHasColors (§17.2.2.3): 0 no per-vertex colour, 1 a Color node
// (replaces the material's colour, keeps its alpha), 2 a ColorRGBA node
// (replaces the alpha too).
int vertexColorMode(const GpuMesh &g) {
  return g.hasColors ? (g.colorsHaveAlpha ? 2 : 1) : 0;
}

// Transform a world-space direction into eye space by the view matrix (w=0).
SFVec3f toEyeDir(const Mat4 &view, const SFVec3f &worldDir) {
  return view.transformDirection(worldDir);
}

// An extracted light in eye space, with RGB color premultiplied by intensity.
struct EyeLight {
  SFVec3f dirEye{0.0f, 0.0f, -1.0f};
  SFColor color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;        // §17.2.2.5: scales the diffuse and specular terms.
  float ambientIntensity = 0.0f; // §17.2.2.5: scales the ambient term alone.
  bool positional = false;
  SFVec3f posEye{0.0f, 0.0f, 0.0f};
  Mat4 eyeToFalloff = Mat4::identity();
  SFVec3f attenuation{1.0f, 0.0f, 0.0f};
  float radius = 100.0f;
  bool spot = false;
  float beamWidth = 1.5708f;
  float cutOffAngle = 0.7854f;
};

// Must match bg.frag kMaxBands; additional color bands are ignored.
inline constexpr int kMaxBgBands = 8;

// §23.4.4 adds the headlight independently of authored lights.
// All authored lights of the layer are included, in order; each draw then
// masks the ones out of its scope (§17.2.1.2, uLightMask).
std::vector<EyeLight> buildEyeLights(const std::vector<ex::LightDesc> &lights,
                                     const Mat4 &view, bool headlightOn) {
  const Mat4 eyeToWorld = view.inverse();
  std::vector<EyeLight> out;
  // Reserve a slot for the headlight so it is never dropped by the cap.
  const std::size_t cap = headlightOn ? static_cast<std::size_t>(kMaxLights - 1)
                                      : static_cast<std::size_t>(kMaxLights);
  for (const ex::LightDesc &L : lights) {
    if (out.size() >= cap) break;
    EyeLight e;
    e.dirEye = toEyeDir(view, L.worldDirection);
    if (L.type != ex::LightDesc::Type::Directional) {
      e.positional = true;
      e.posEye = view.transformPoint(L.worldLocation);
      e.eyeToFalloff = L.worldToFalloff * eyeToWorld;
      e.attenuation = L.attenuation;
      e.radius = L.radius;
      e.spot = L.type == ex::LightDesc::Type::Spot;
      e.beamWidth = L.beamWidth;
      e.cutOffAngle = L.cutOffAngle;
    }
    e.color = L.color;
    e.intensity = L.intensity;
    e.ambientIntensity = L.ambientIntensity;
    out.push_back(e);
  }

  // §23.4.4: headlight TRUE => a headlight regardless of scene lights.
  if (headlightOn) {
    EyeLight head;
    head.dirEye = SFVec3f{0.0f, 0.0f, -1.0f}; // straight down the camera's -Z.
    head.color = SFColor{1.0f, 1.0f, 1.0f};
    // §23.4.4 pins the headlight exactly: intensity 1, color (1 1 1),
    // ambientIntensity 0.0, direction (0 0 -1).
    head.ambientIntensity = 0.0f;
    out.push_back(head);
  }
  return out;
}

// Read the current framebuffer back and write a binary PPM (P6). Used by the
// --screenshot acceptance path so the GL output is captured directly from the
// driver (glReadPixels), independent of the window system's root-pixmap readback
// — which a GPU swap chain under Xvfb does not expose. GL origin is bottom-left,
// so flip rows to top-down for the PPM.
bool writeFramebufferPPM(const std::string &path, int w, int h) {
  if (w <= 0 || h <= 0) return false;
  std::vector<unsigned char> px(static_cast<std::size_t>(w) * h * 3);
  glPixelStorei(GL_PACK_ALIGNMENT, 1);
  glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
  std::ofstream out(path, std::ios::binary);
  if (!out) return false;
  out << "P6\n" << w << " " << h << "\n255\n";
  for (int row = h - 1; row >= 0; --row) // flip bottom-up GL -> top-down PPM.
    out.write(reinterpret_cast<const char *>(
                  px.data() + static_cast<std::size_t>(row) * w * 3),
              static_cast<std::streamsize>(w) * 3);
  return static_cast<bool>(out);
}

} // namespace

int runRenderer(GLFWwindow *win, x3d::runtime::Scene &scene,
                x3d::runtime::X3DExecutionContext &ctx, ex::SceneExtractor &extractor,
                ex::MeshBuildOptions &meshOptions, x3d::runtime::io::stbtt::StbttFontLibrary &fonts,
                const std::string &scenePath, const std::string &sceneDir,
                const RenderOptions &options) {
  const bool uiEnabled = options.screenshotPath.empty() && !options.animate;

  // The context needs physical framebuffer dimensions before extracting layout frames.
  auto updateSurface = [&] {
    int width = 0, height = 0;
    float scaleY = 1.0f;
    glfwGetFramebufferSize(win, &width, &height);
    glfwGetWindowContentScale(win, nullptr, &scaleY);
    ctx.setSurface({width, height, scaleY * (96.0f / 72.0f)});
  };
  updateSurface();

  // Light up the full behavior runtime (TimeSensor clock, interpolators,
  // followers, event utilities, view-dependent, key sensors, viewpoint bind) so
  // authored animation/sensors actually run — then add the interactive systems.
  meshOptions.shaders.compiler = compileAuthorStage;
  x3d::runtime::attachStandardRuntime(scene, ctx, nullptr, {}, {}, meshOptions.shaders);
  auto navSys = x3d::runtime::attachInteractive(scene, ctx);
  InputBridge input(ctx, win, navSys);
  std::vector<render::LayerPass> passes;
  int lastWidth = 0, lastHeight = 0;

  if (uiEnabled) {
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(win, true);
    ImGui_ImplOpenGL3_Init("#version 330");
  }

  // 3. Shaders.
  //   phongProg (lit.vert / lit.frag) — Blinn-Phong + textures + normal-map.
  //   unlitProg (unlit.vert / unlit.frag) — lines/points/normal-less.
  //   pbrProg (lit.vert / pbr.frag) — metallic-roughness analytic BRDF.
  //   authorProg — compiled on demand per ComposedShader (cached by source hash).
  const std::string shaderDir = X3D_POC_SHADER_DIR;

  // Phong program
  GLuint vs = compileShader(GL_VERTEX_SHADER,
                            readTextFile(shaderDir + "/lit.vert"), "lit.vert");
  GLuint fs = compileShader(GL_FRAGMENT_SHADER,
                            readTextFile(shaderDir + "/lit.frag"), "lit.frag");
  GLuint phongProg = (vs && fs) ? linkProgram(vs, fs) : 0;
  if (vs) glDeleteShader(vs);
  if (fs) glDeleteShader(fs);
  if (!phongProg) {
    std::fprintf(stderr, "[poc] Phong shader program unavailable; clear-only mode\n");
  }
  const GLint uModel = phongProg ? glGetUniformLocation(phongProg, "uModel") : -1;
  const GLint uView = phongProg ? glGetUniformLocation(phongProg, "uView") : -1;
  const GLint uProj = phongProg ? glGetUniformLocation(phongProg, "uProjection") : -1;
  const GLint uNormalMat = phongProg ? glGetUniformLocation(phongProg, "uNormalMatrix") : -1;
  const GLint uDiffuse = phongProg ? glGetUniformLocation(phongProg, "uDiffuse") : -1;
  const GLint uEmissive = phongProg ? glGetUniformLocation(phongProg, "uEmissive") : -1;
  const GLint uAmbientColor = phongProg ? glGetUniformLocation(phongProg, "uAmbientColor") : -1;
  const GLint uHasColors = phongProg ? glGetUniformLocation(phongProg, "uHasColors") : -1;
  const GLint uNumLights = phongProg ? glGetUniformLocation(phongProg, "uNumLights") : -1;
  const GLint uLightDirEye = phongProg ? glGetUniformLocation(phongProg, "uLightDirEye") : -1;
  const GLint uLightColor = phongProg ? glGetUniformLocation(phongProg, "uLightColor") : -1;
  const GLint uLightAmbient = phongProg ? glGetUniformLocation(phongProg, "uLightAmbient") : -1;
  // Blinn-Phong specular + alpha-mask uniforms.
  const GLint uSpecular = phongProg ? glGetUniformLocation(phongProg, "uSpecular") : -1;
  const GLint uShininess = phongProg ? glGetUniformLocation(phongProg, "uShininess") : -1;
  const GLint uAlphaMode = phongProg ? glGetUniformLocation(phongProg, "uAlphaMode") : -1;
  const GLint uAlphaCutoff = phongProg ? glGetUniformLocation(phongProg, "uAlphaCutoff") : -1;
  // Material texture uniforms (diffuse/normal/emissive/specular).
  const GLint uHasTexture = phongProg ? glGetUniformLocation(phongProg, "uHasTexture") : -1;
  const GLint uTexture = phongProg ? glGetUniformLocation(phongProg, "uTexture") : -1;
  // when set, uTexture is the font coverage atlas (sample .r as alpha).
  const GLint uGlyphAtlas = phongProg ? glGetUniformLocation(phongProg, "uGlyphAtlas") : -1;

  // upload the baked glyph coverage atlas as an R8 texture (rows already
  // bottom-up, so no flip). Bound on unit 0 only for glyph-mesh draws.
  GLuint glyphAtlasTex = 0;
  std::uint64_t glyphAtlasRevision = 0;
  auto uploadGlyphAtlas = [&] {
    glyphAtlasRevision = fonts.atlasRevision();
    const auto &atlas = fonts.atlas();
    if (!atlas.ok) return;
    if (!glyphAtlasTex) glGenTextures(1, &glyphAtlasTex);
    glBindTexture(GL_TEXTURE_2D, glyphAtlasTex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8, atlas.width, atlas.height, 0, GL_RED,
                 GL_UNSIGNED_BYTE, atlas.coverage.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);
    std::fprintf(stderr, "[poc] glyph atlas %dx%d uploaded\n", atlas.width, atlas.height);
  };
  uploadGlyphAtlas();
  // extended texture slots.
  const GLint uHasNormalTex   = phongProg ? glGetUniformLocation(phongProg, "uHasNormalTex") : -1;
  const GLint uNormalTex      = phongProg ? glGetUniformLocation(phongProg, "uNormalTex") : -1;
  const GLint uNormalScale    = phongProg ? glGetUniformLocation(phongProg, "uNormalScale") : -1;
  const GLint uHasEmissiveTex = phongProg ? glGetUniformLocation(phongProg, "uHasEmissiveTex") : -1;
  const GLint uEmissiveTex    = phongProg ? glGetUniformLocation(phongProg, "uEmissiveTex") : -1;
  const GLint uHasSpecularTex = phongProg ? glGetUniformLocation(phongProg, "uHasSpecularTex") : -1;
  const GLint uSpecularTex    = phongProg ? glGetUniformLocation(phongProg, "uSpecularTex") : -1;
  // §17.2.2.3 Material occlusion (unit 4), ambient and shininess (kAmbientUnit, kShininessUnit) textures.
  const GLint uHasOcclusionTex = phongProg ? glGetUniformLocation(phongProg, "uHasOcclusionTex") : -1;
  const GLint uOcclusionTex    = phongProg ? glGetUniformLocation(phongProg, "uOcclusionTex") : -1;
  const GLint uOcclusionStrength = phongProg ? glGetUniformLocation(phongProg, "uOcclusionStrength") : -1;
  const GLint uHasAmbientTex   = phongProg ? glGetUniformLocation(phongProg, "uHasAmbientTex") : -1;
  const GLint uAmbientTex      = phongProg ? glGetUniformLocation(phongProg, "uAmbientTex") : -1;
  const GLint uHasShininessTex = phongProg ? glGetUniformLocation(phongProg, "uHasShininessTex") : -1;
  const GLint uShininessTex    = phongProg ? glGetUniformLocation(phongProg, "uShininessTex") : -1;
  // gamma toggle for Phong.
  const GLint uGammaOutput    = phongProg ? glGetUniformLocation(phongProg, "uGammaOutput") : -1;
  // Fog (§24.4.2): the bound Fog's colour/type/world-scaled visibilityRange.
  const GLint uFogColor       = phongProg ? glGetUniformLocation(phongProg, "uFogColor") : -1;
  const GLint uFogType        = phongProg ? glGetUniformLocation(phongProg, "uFogType") : -1;
  const GLint uFogRange       = phongProg ? glGetUniformLocation(phongProg, "uFogVisibilityRange") : -1;
  const GLint uFogFrame = phongProg ? glGetUniformLocation(phongProg, "uEyeToFogDistance") : -1;

  // X3D 4.1 GaussianSplats: instanced screen quads (splat.vert / splat.frag)
  // fed with the SDK's sorted screen-space splats each frame.
  GLuint splatProg = 0, splatVao = 0, splatQuad = 0, splatInstances = 0;
  {
    GLuint svs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/splat.vert"),
                               "splat.vert");
    GLuint sfs = compileShader(GL_FRAGMENT_SHADER, readTextFile(shaderDir + "/splat.frag"),
                               "splat.frag");
    splatProg = (svs && sfs) ? linkProgram(svs, sfs) : 0;
    if (svs) glDeleteShader(svs);
    if (sfs) glDeleteShader(sfs);
    const float corners[8] = {-1, -1, 1, -1, -1, 1, 1, 1};
    glGenVertexArrays(1, &splatVao);
    glBindVertexArray(splatVao);
    glGenBuffers(1, &splatQuad);
    glBindBuffer(GL_ARRAY_BUFFER, splatQuad);
    glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glGenBuffers(1, &splatInstances);
    glBindBuffer(GL_ARRAY_BUFFER, splatInstances);
    for (GLuint a = 1; a <= 3; ++a) {
      glEnableVertexAttribArray(a);
      glVertexAttribPointer(a, 4, GL_FLOAT, GL_FALSE, 12 * sizeof(float),
                            reinterpret_cast<const void *>((a - 1) * 4 * sizeof(float)));
      glVertexAttribDivisor(a, 1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
  }

  // §41 volume rendering: a full-viewport ray march per volume (volume.frag),
  // stopped at the scene depth copied into volumeDepthTex.
  GLuint volumeProg = 0, volumeVao = 0, volumeDepthTex = 0;
  {
    GLuint vvs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/volume.vert"),
                               "volume.vert");
    GLuint vfs = compileShader(GL_FRAGMENT_SHADER, readTextFile(shaderDir + "/volume.frag"),
                               "volume.frag");
    volumeProg = (vvs && vfs) ? linkProgram(vvs, vfs) : 0;
    if (vvs) glDeleteShader(vvs);
    if (vfs) glDeleteShader(vfs);
    glGenVertexArrays(1, &volumeVao);
    glGenTextures(1, &volumeDepthTex);
    glBindTexture(GL_TEXTURE_2D, volumeDepthTex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
  }
  // Decoded volume textures per VolumeDesc (a refreshed descriptor is a new
  // entry; entries whose descriptor is gone are dropped each frame).
  struct GpuVolume {
    std::shared_ptr<const ex::VolumeDesc> desc;
    std::vector<GLuint> textures;
    std::vector<std::array<int, 3>> sizes;
    std::uint32_t voxelComponents = 0;
    int gradients = -1;
    x3d::poc::VolumeGl flat;
  };
  std::unordered_map<const ex::VolumeDesc *, GpuVolume> gpuVolumes;
  auto gpuVolumeFor = [&](const std::shared_ptr<const ex::VolumeDesc> &desc) -> GpuVolume * {
    auto found = gpuVolumes.find(desc.get());
    if (found != gpuVolumes.end()) return &found->second;
    const ex::PreparedVolume prep = ex::prepareVolume(*desc);
    if (!prep.ready()) return nullptr; // still loading: retry next frame
    GpuVolume g;
    g.desc = desc;
    g.flat = x3d::poc::flattenVolume(*desc);
    for (auto &style : g.flat.entries)
      if (!prep.vectorTexture(style.tex[0])) style.tex[0] = -1;
    if (desc->gradients < x3d::poc::VolumeGl::kMaxTextures && prep.vectorTexture(desc->gradients))
      g.gradients = desc->gradients;
    if (g.flat.truncated)
      std::fprintf(stderr, "[poc] volume exceeds the GL style/texture limits; extra styles dropped\n");
    g.voxelComponents = prep.texture(desc->voxels)->components;
    for (std::size_t i = 0; i < prep.textures.size() &&
                            i < static_cast<std::size_t>(x3d::poc::VolumeGl::kMaxTextures); ++i) {
      const ex::Volume3D *v = prep.texture(static_cast<int>(i));
      GLuint tex = 0;
      std::array<int, 3> size{0, 0, 0};
      if (v) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_3D, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, static_cast<GLsizei>(v->width),
                     static_cast<GLsizei>(v->height), static_cast<GLsizei>(v->depth), 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, v->rgba.data());
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
          glTexParameteri(GL_TEXTURE_3D, w, GL_CLAMP_TO_EDGE);
        size = {static_cast<int>(v->width), static_cast<int>(v->height), static_cast<int>(v->depth)};
      }
      g.textures.push_back(tex);
      g.sizes.push_back(size);
    }
    glBindTexture(GL_TEXTURE_3D, 0);
    return &gpuVolumes.emplace(desc.get(), std::move(g)).first->second;
  };
  auto pruneGpuVolumes = [&] {
    for (auto it = gpuVolumes.begin(); it != gpuVolumes.end();) {
      if (it->second.desc.use_count() == 1) {
        for (GLuint t : it->second.textures)
          if (t) glDeleteTextures(1, &t);
        it = gpuVolumes.erase(it);
      } else {
        ++it;
      }
    }
  };

  // unlit program — lines/points/normal-less meshes
  GLuint uvs = compileShader(GL_VERTEX_SHADER,
                             readTextFile(shaderDir + "/unlit.vert"), "unlit.vert");
  GLuint ufs = compileShader(GL_FRAGMENT_SHADER,
                             readTextFile(shaderDir + "/unlit.frag"), "unlit.frag");
  GLuint unlitProg = (uvs && ufs) ? linkProgram(uvs, ufs) : 0;
  if (uvs) glDeleteShader(uvs);
  if (ufs) glDeleteShader(ufs);
  const GLint uUnlitModel = unlitProg ? glGetUniformLocation(unlitProg, "uModel") : -1;
  const GLint uUnlitView = unlitProg ? glGetUniformLocation(unlitProg, "uView") : -1;
  const GLint uUnlitProj = unlitProg ? glGetUniformLocation(unlitProg, "uProjection") : -1;
  const GLint uUnlitBaseColor = unlitProg ? glGetUniformLocation(unlitProg, "uBaseColor") : -1;
  const GLint uUnlitHasColors = unlitProg ? glGetUniformLocation(unlitProg, "uHasColors") : -1;
  const GLint uUnlitAlphaMode = unlitProg ? glGetUniformLocation(unlitProg, "uAlphaMode") : -1;
  const GLint uUnlitAlphaCutoff = unlitProg ? glGetUniformLocation(unlitProg, "uAlphaCutoff") : -1;
  const GLint uUnlitTexture = unlitProg ? glGetUniformLocation(unlitProg, "uTexture") : -1;
  const GLint uUnlitHasTexture = unlitProg ? glGetUniformLocation(unlitProg, "uHasTexture") : -1;
  // Fog (§24.4.2) for the unlit path.
  const GLint uUnlitFogColor = unlitProg ? glGetUniformLocation(unlitProg, "uFogColor") : -1;
  const GLint uUnlitFogType  = unlitProg ? glGetUniformLocation(unlitProg, "uFogType") : -1;
  const GLint uUnlitFogRange = unlitProg ? glGetUniformLocation(unlitProg, "uFogVisibilityRange") : -1;
  const GLint uUnlitFogFrame = unlitProg ? glGetUniformLocation(unlitProg, "uEyeToFogDistance") : -1;
  // §12.4.8 PointProperties → gl_PointSize (unlit.vert).

  // PBR program (lit.vert / pbr.frag)
  // Swap-test seam: --pbr-shader / X3D_POC_PBR_SHADER selects an alternate
  // fragment source: the SDK's portable usd_preview_surface.frag
  // (runtime/import/shaders) or one from the sibling cpu_raster shaders dir;
  // empty/"pbr.frag" resolves to the native path below, unchanged.
  const bool usePortablePbrShader = !options.pbrShaderName.empty() && options.pbrShaderName != "pbr.frag";
  std::string pbrFragPath = shaderDir + "/pbr.frag";
  if (usePortablePbrShader) {
    pbrFragPath = std::string(X3D_POC_IMPORT_SHADER_DIR) + "/" + options.pbrShaderName;
    if (!std::ifstream(pbrFragPath))
      pbrFragPath = std::string(X3D_POC_PORTABLE_SHADER_DIR) + "/" + options.pbrShaderName;
  }
  if (usePortablePbrShader)
    std::fprintf(stderr, "[poc] PBR fragment shader override: %s\n", pbrFragPath.c_str());
  GLuint pvs = compileShader(GL_VERTEX_SHADER,
                             readTextFile(shaderDir + "/lit.vert"), "lit.vert(pbr)");
  const std::string pbrFragLabel = options.pbrShaderName.empty() ? "pbr.frag" : options.pbrShaderName;
  GLuint pfs = compileShader(GL_FRAGMENT_SHADER,
                             readTextFile(pbrFragPath), pbrFragLabel.c_str());
  GLuint pbrProg = (pvs && pfs) ? linkProgram(pvs, pfs) : 0;
  if (pvs) glDeleteShader(pvs);
  if (pfs) glDeleteShader(pfs);
  if (!pbrProg) {
    std::fprintf(stderr, "[poc] PBR shader unavailable; PhysicalMaterial will "
                         "fall back to Phong\n");
  }

  // §17.3.1 shadows (shadow.glsl): the light depth pass reuses unlit.vert
  // (skinning, model/view/projection) with a depth-only fragment stage. The
  // depth array texture grows on demand. The lit programs sample it on unit 5,
  // set once so the sampler never aliases unit 0's sampler2D.
  GLuint shadowProg = 0;
  {
    GLuint svs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/unlit.vert"),
                               "unlit.vert(shadow)");
    GLuint sfs = compileShader(GL_FRAGMENT_SHADER,
                               readTextFile(shaderDir + "/shadow_depth.frag"),
                               "shadow_depth.frag");
    shadowProg = (svs && sfs) ? linkProgram(svs, sfs) : 0;
    if (svs) glDeleteShader(svs);
    if (sfs) glDeleteShader(sfs);
  }
  for (GLuint p : {phongProg, pbrProg}) {
    const GLint loc = p ? glGetUniformLocation(p, "uShadowMaps") : -1;
    if (loc < 0) continue;
    glUseProgram(p);
    glUniform1i(loc, 5);
  }
  for (GLuint p : {unlitProg, phongProg, pbrProg}) {
    if (!p) continue;
    glUseProgram(p);
    for (int i = 0; i < 4; ++i) // multitexture.glsl's cube bank.
      glUniform1i(glGetUniformLocation(p, ("uCube" + std::to_string(i)).c_str()),
                  kCubeUnits[i < gMaxCubes ? i : 0]);
  }
  if (gMaxStages == 8)
    for (GLuint p : {unlitProg, phongProg, pbrProg}) {
      const GLint loc = p ? glGetUniformLocation(p, "uStageVolume") : -1;
      if (loc < 0) continue;
      glUseProgram(p);
      glUniform1i(loc, kVolumeUnit); // multitexture.glsl's 3D-texture stage.
    }
  if (gMaxStages == 8)
    for (GLuint p : {phongProg, pbrProg})
      for (int e = 0; e < kMaxEnvLights; ++e) {
        const std::string name = "uEnvSpecular" + std::to_string(e);
        const GLint loc = p ? glGetUniformLocation(p, name.c_str()) : -1;
        if (loc < 0) continue;
        glUseProgram(p);
        glUniform1i(loc, kEnvSpecularUnit + e); // env.glsl's specular cubes.
      }
  glUseProgram(0);
  constexpr int kShadowSize = 1024;
  constexpr int kMaxShadowLayers = 24; // shadow.glsl
  GLuint shadowTex = 0, shadowFbo = 0;
  int shadowLayersAllocated = 0;
  const GLint uPbrModel        = pbrProg ? glGetUniformLocation(pbrProg, "uModel") : -1;
  const GLint uPbrView         = pbrProg ? glGetUniformLocation(pbrProg, "uView") : -1;
  const GLint uPbrProj         = pbrProg ? glGetUniformLocation(pbrProg, "uProjection") : -1;
  const GLint uPbrNormalMat    = pbrProg ? glGetUniformLocation(pbrProg, "uNormalMatrix") : -1;
  const GLint uPbrBaseColor    = pbrProg ? glGetUniformLocation(pbrProg, "uBaseColor") : -1;
  const GLint uPbrMetallic     = pbrProg ? glGetUniformLocation(pbrProg, "uMetallic") : -1;
  const GLint uPbrRoughness    = pbrProg ? glGetUniformLocation(pbrProg, "uRoughness") : -1;
  const GLint uPbrEmissive     = pbrProg ? glGetUniformLocation(pbrProg, "uEmissive") : -1;
  const GLint uPbrAlphaMode    = pbrProg ? glGetUniformLocation(pbrProg, "uAlphaMode") : -1;
  const GLint uPbrAlphaCutoff  = pbrProg ? glGetUniformLocation(pbrProg, "uAlphaCutoff") : -1;
  const GLint uPbrNumLights    = pbrProg ? glGetUniformLocation(pbrProg, "uNumLights") : -1;
  const GLint uPbrLightDirEye  = pbrProg ? glGetUniformLocation(pbrProg, "uLightDirEye") : -1;
  const GLint uPbrLightColor   = pbrProg ? glGetUniformLocation(pbrProg, "uLightColor") : -1;
  const GLint uPbrLightAmbient = pbrProg ? glGetUniformLocation(pbrProg, "uLightAmbient") : -1;
  const GLint uPbrHasColors    = pbrProg ? glGetUniformLocation(pbrProg, "uHasColors") : -1;
  // Fog (§24.4.2) for the PBR path.
  const GLint uPbrFogColor     = pbrProg ? glGetUniformLocation(pbrProg, "uFogColor") : -1;
  const GLint uPbrFogType      = pbrProg ? glGetUniformLocation(pbrProg, "uFogType") : -1;
  const GLint uPbrFogRange     = pbrProg ? glGetUniformLocation(pbrProg, "uFogVisibilityRange") : -1;
  const GLint uPbrFogFrame = pbrProg ? glGetUniformLocation(pbrProg, "uEyeToFogDistance") : -1;
  // PBR texture slots (unit 0=baseColor, 1=normal, 2=emissive, 3=metallicRoughness, 4=occlusion).
  const GLint uPbrBaseColorTex = pbrProg ? glGetUniformLocation(pbrProg, "uBaseColorTex") : -1;
  const GLint uPbrNormalTex    = pbrProg ? glGetUniformLocation(pbrProg, "uNormalTex") : -1;
  const GLint uPbrEmissiveTex  = pbrProg ? glGetUniformLocation(pbrProg, "uEmissiveTex") : -1;
  const GLint uPbrMRTex        = pbrProg ? glGetUniformLocation(pbrProg, "uMetallicRoughnessTex") : -1;
  const GLint uPbrOcclusionTex = pbrProg ? glGetUniformLocation(pbrProg, "uOcclusionTex") : -1;
  const GLint uPbrHasBaseColorTex = pbrProg ? glGetUniformLocation(pbrProg, "uHasBaseColorTex") : -1;
  const GLint uPbrHasNormalTex    = pbrProg ? glGetUniformLocation(pbrProg, "uHasNormalTex") : -1;
  const GLint uPbrHasEmissiveTex  = pbrProg ? glGetUniformLocation(pbrProg, "uHasEmissiveTex") : -1;
  const GLint uPbrHasMRTex        = pbrProg ? glGetUniformLocation(pbrProg, "uHasMetallicRoughnessTex") : -1;
  const GLint uPbrHasOcclusionTex = pbrProg ? glGetUniformLocation(pbrProg, "uHasOcclusionTex") : -1;
  const GLint uPbrNormalScale     = pbrProg ? glGetUniformLocation(pbrProg, "uNormalScale") : -1;
  const GLint uPbrOcclusionStrength = pbrProg ? glGetUniformLocation(pbrProg, "uOcclusionStrength") : -1;
  // UsdPreviewSurface fidelity uniforms (swap-test seam host contract): pbr.frag
  // doesn't declare these, so the locations resolve to -1 there and every
  // glUniform* call below is a no-op guarded by `>= 0`. When the portable
  // usd_preview_surface.frag is active, binding these to the spec defaults is
  // what keeps it bit-parity with the native metallic-roughness path (an
  // unbound sampler/uniform on real GL defaults to 0, which would otherwise
  // e.g. turn uIor=0 into a mirror F0 of 1.0 — see uUsdIor default below).
  const GLint uUsdUseSpecularWorkflow = pbrProg ? glGetUniformLocation(pbrProg, "uUseSpecularWorkflow") : -1;
  const GLint uUsdSpecularColor       = pbrProg ? glGetUniformLocation(pbrProg, "uSpecularColor") : -1;
  const GLint uUsdIor                 = pbrProg ? glGetUniformLocation(pbrProg, "uIor") : -1;
  const GLint uUsdClearcoat           = pbrProg ? glGetUniformLocation(pbrProg, "uClearcoat") : -1;
  const GLint uUsdClearcoatRoughness  = pbrProg ? glGetUniformLocation(pbrProg, "uClearcoatRoughness") : -1;
  const GLint uUsdOpacityMode         = pbrProg ? glGetUniformLocation(pbrProg, "uOpacityMode") : -1;
  const GLint uUsdOpacityThreshold    = pbrProg ? glGetUniformLocation(pbrProg, "uOpacityThreshold") : -1;

  // Background program (bg.vert/bg.frag)
  // Paints the bound background's gradient and panorama as a fullscreen
  // dome before scene geometry (see the render loop below). No VBO — the
  // vertex shader synthesizes a covering triangle from gl_VertexID, so a bare
  // VAO is enough to issue the draw call.
  GLuint bvs = compileShader(GL_VERTEX_SHADER, readTextFile(shaderDir + "/bg.vert"), "bg.vert");
  GLuint bfs = compileShader(GL_FRAGMENT_SHADER, readTextFile(shaderDir + "/bg.frag"), "bg.frag");
  GLuint bgProg = (bvs && bfs) ? linkProgram(bvs, bfs) : 0;
  if (bvs) glDeleteShader(bvs);
  if (bfs) glDeleteShader(bfs);
  if (!bgProg) {
    std::fprintf(stderr, "[poc] Background shader unavailable; "
                         "flat first-skyColor clear only\n");
  }
  const GLint uBgOpacity = bgProg ? glGetUniformLocation(bgProg, "uOpacity") : -1;
  const GLint uBgInvView         = bgProg ? glGetUniformLocation(bgProg, "uInvView") : -1;
  const GLint uBgInvP0           = bgProg ? glGetUniformLocation(bgProg, "uInvP0") : -1;
  const GLint uBgInvP5           = bgProg ? glGetUniformLocation(bgProg, "uInvP5") : -1;
  const GLint uBgSkyColor        = bgProg ? glGetUniformLocation(bgProg, "uSkyColor") : -1;
  const GLint uBgSkyAngle        = bgProg ? glGetUniformLocation(bgProg, "uSkyAngle") : -1;
  const GLint uBgSkyColorCount   = bgProg ? glGetUniformLocation(bgProg, "uSkyColorCount") : -1;
  const GLint uBgSkyAngleCount   = bgProg ? glGetUniformLocation(bgProg, "uSkyAngleCount") : -1;
  const GLint uBgGroundColor      = bgProg ? glGetUniformLocation(bgProg, "uGroundColor") : -1;
  const GLint uBgGroundAngle      = bgProg ? glGetUniformLocation(bgProg, "uGroundAngle") : -1;
  const GLint uBgGroundColorCount = bgProg ? glGetUniformLocation(bgProg, "uGroundColorCount") : -1;
  const GLint uBgGroundAngleCount = bgProg ? glGetUniformLocation(bgProg, "uGroundAngleCount") : -1;
  const GLint uBgHasPanorama = bgProg ? glGetUniformLocation(bgProg, "uHasPanorama") : -1;
  constexpr int kPanoramaFaces = 6;
  if (bgProg) {
    const GLint units[kPanoramaFaces] = {0, 1, 2, 3, 4, 5};
    glUseProgram(bgProg);
    glUniform1iv(glGetUniformLocation(bgProg, "uPanorama"), kPanoramaFaces, units);
    glUseProgram(0);
  }
  GLuint bgVao = 0;
  glGenVertexArrays(1, &bgVao);

  // author-shader cache (ComposedShader, compiled on demand)
  // Key: combined VS+FS source string. Value: linked GL program (or 0 = failed).
  std::unordered_map<std::string, GLuint> authorProgCache;

  // 4. Extract once (frame-0 full snapshot) and upload each GeomId once.
  //
  // The GpuMesh cache is keyed by GeomId (node* + contentVersion). Several
  // RenderItems (e.g. a DEF'd Shape USE'd under two Transforms) legitimately
  // share one GeomId — they upload once and instance N times, each with its own
  // per-path model uniform. We refcount by GeomId so a GpuMesh is GC'd only when
  // the last item referencing it leaves the scene (delta.removed), and a geometry
  // content change (delta.updatedGeometry bumps contentVersion -> a new GeomId
  // key) re-extracts + re-uploads under the new key while the stale key is GC'd.
  std::unordered_map<ex::GeomId, GpuMesh, ex::GeomIdHash> gpuMeshes;
  std::unordered_map<ex::GeomId, int, ex::GeomIdHash> meshRefs;
  std::unordered_map<ex::RenderItemId, GpuSkin> gpuSkins;

  auto acquireMesh = [&](const ex::RenderItem &it) {
    if (gpuMeshes.find(it.geometry) == gpuMeshes.end())
      gpuMeshes.emplace(it.geometry, uploadMesh(*it.mesh));
    ++meshRefs[it.geometry];
  };
  // §40 particles: a per-item CPU mesh like a skin's reference fallback,
  // re-expanded every frame (refreshParticles), sprites facing `view`'s camera.
  auto particleSkin = [&](ex::RenderItemId id, const Mat4 &view) {
    const Mat4 cameraToWorld = view.inverse();
    return uploadSkin(extractor.item(id),
                      extractor.particleMesh(id, cameraToWorld.transformDirection({1, 0, 0}),
                                             cameraToWorld.transformDirection({0, 1, 0})),
                      true);
  };
  auto acquireSkin = [&](ex::RenderItemId id) {
    const auto &it = extractor.item(id);
    if (it.particles) {
      gpuSkins.emplace(id, particleSkin(id, Mat4::identity()));
      return;
    }
    if (!it.skin) return;
    // Joint displacers add offsets after skinning; those skins use the
    // reference CPU mesh. Everything else skins on the GPU.
    bool fallback = !it.skin->binding->displacers.empty() ||
                    it.mesh->sourceCoordIndex.size() != it.mesh->positions.size();
    ex::MeshData bindMesh = *it.mesh;
    if (!fallback) {
      const auto &binding = *it.skin->binding;
      for (std::size_t i = 0; i < bindMesh.positions.size(); ++i) {
        auto source = it.mesh->sourceCoordIndex[i];
        if (source < binding.bindPositions.size())
          bindMesh.positions[i] = binding.bindPositions[source];
        // Authored bind normal when present; otherwise keep the normal the
        // mesh builder generated for the bind pose.
        if (i < it.mesh->sourceNormalIndex.size() && i < bindMesh.normals.size()) {
          auto normal = it.mesh->sourceNormalIndex[i];
          if (normal < binding.bindNormals.size())
            bindMesh.normals[i] = binding.bindNormals[normal];
        }
      }
    }
    GpuSkin skin = uploadSkin(it, fallback ? extractor.deformedMesh(id) : bindMesh, fallback);
    if (!fallback) updateSkinPose(skin, it, ctx.geoProjection());
    gpuSkins.emplace(id, skin);
    std::fprintf(stderr, "[poc] skin item %u: %s, %zu influences\n",
                 static_cast<unsigned>(id), fallback ? "CPU reference" : "GPU palette",
                 it.skin->binding->influences.size());
  };
  // Drop one reference to a GeomId; delete the GpuMesh when it hits zero.
  auto releaseMesh = [&](const ex::GeomId &gid) {
    auto rit = meshRefs.find(gid);
    if (rit == meshRefs.end()) return;
    if (--rit->second <= 0) {
      meshRefs.erase(rit);
      auto mit = gpuMeshes.find(gid);
      if (mit != gpuMeshes.end()) {
        glDeleteVertexArrays(1, &mit->second.vao);
        glDeleteBuffers(1, &mit->second.vbo);
        glDeleteBuffers(1, &mit->second.ebo);
        gpuMeshes.erase(mit);
      }
    }
  };

  // Per-item GeomId shadow: the GeomId each RenderItemId currently references on
  // the GPU. delta() reports changed ids, not their previous GeomId, so we track
  // it consumer-side to know which GpuMesh to release on a content bump / removal.
  std::unordered_map<ex::RenderItemId, ex::GeomId> itemGeom;

  ex::RenderDelta snapshot = extractor.fullSnapshot();
  for (ex::RenderItemId id : snapshot.added) {
    const ex::RenderItem &it = extractor.item(id);
    acquireMesh(it);
    acquireSkin(id);
    itemGeom[id] = it.geometry;
  }
  std::fprintf(stderr, "[poc] extracted %zu render item(s), %zu unique mesh(es)\n",
               extractor.itemCount(), gpuMeshes.size());

  auto boundsRevision = ctx.sceneTopologyRevision();
  Aabb sceneBounds = ctx.layerIndex().layerSet() ? Aabb{} : extractor.sceneWorldBounds();
  auto fitCamera = [&](ex::CameraDesc &camera) {
    // Straight-on front for --front (matches NIST front view); otherwise a 3/4
    // angle that reveals depth for the default "no Viewpoint" framing.
    const SFVec3f dir = options.frontView ? SFVec3f{0.0f, 0.0f, 1.0f} : SFVec3f{0.45f, 0.35f, 1.0f};
    camera.viewMatrix = ex::fitCamera(sceneBounds, camera.fieldOfView, dir, 1.25f).viewMatrix;
  };


  // A 1x1 opaque-white texture bound to unit 0 whenever a draw has no real
  // texture. The lit shader statically samples uTexture (guarded at runtime by
  // uHasTexture), and GL's debug validation flags a sampler whose bound texture
  // is incomplete/zero even when that branch is skipped — so keep unit 0 always
  // complete to silence the "no defined base level" warning flood. White means a
  // stray sample (shouldn't happen) is a no-op multiply.
  GLuint whiteTex = 0;
  glGenTextures(1, &whiteTex);
  glBindTexture(GL_TEXTURE_2D, whiteTex);
  const unsigned char kWhitePixel[4] = {255, 255, 255, 255};
  glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, kWhitePixel);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  glBindTexture(GL_TEXTURE_2D, 0);

  glEnable(GL_DEPTH_TEST);
  // let the unlit vertex shader size GL_POINTS (PointSet) via gl_PointSize.
  glEnable(GL_PROGRAM_POINT_SIZE);
  // Culling is per-draw, driven by MeshData.ccw/solid (set in the draw
  // loop). Leave it disabled here as the default state; each draw enables/disables
  // and picks the front-face winding for its own mesh.
  glDisable(GL_CULL_FACE);

  // the consumer's asset resolver (local-file, relative to the scene dir)
  // and a URL/inline-keyed GL texture cache. Both live outside the SDK; the SDK
  // surfaced only URLs/inline-pixels. A future async/http backend would swap in
  // a resolver that returns Pending without blocking the frame.
  ex::AssetResolver assetResolver = makeLocalFileResolver(dirOf(scenePath));
  TextureCache texCache;
  const unsigned char kTransparentPixel[4] = {0, 0, 0, 0};
  const GLuint transparentTex = bgProg ? uploadGlTexture(kTransparentPixel, 1, 1, {}, false) : 0;
  // Key decoded faces by their actual pixels, including fallback and refreshed
  // images, and allow the extractor to release superseded pixel buffers.
  std::map<std::weak_ptr<const ex::TexturePixels>,
           std::unordered_map<std::string, GLuint>, std::owner_less<>> panoramaTextures;
  auto resolvePanoramaFace = [&](const ex::TextureRef &face) -> GLuint {
    using Src = ex::TextureRef::Source;
    if (face.source == Src::Inline)
      return resolveTexRef(&face, texCache, assetResolver);
    if (face.source != Src::Url || !face.resolvedPixels.ready()) return 0;
    const auto &pixels = face.resolvedPixels.pixels;
    if (!pixels->width || !pixels->height ||
        pixels->rgba.size() / 4 / pixels->width < pixels->height)
      return 0;
    auto &textures = panoramaTextures[pixels];
    const auto [it, inserted] = textures.try_emplace(
        samplerKey(face.extSampler, face.sampler.generateMipmaps), 0);
    if (inserted) {
      it->second = uploadGlTexture(pixels->rgba.data(), static_cast<int>(pixels->width),
                                   static_cast<int>(pixels->height), face.extSampler,
                                   face.sampler.generateMipmaps);
    }
    return it->second;
  };
  MovieState movieState;
  movieState.rootBase = sceneDir;
  movieState.context = &ctx;
  movieState.timing = ctx.findSystem<x3d::runtime::MediaTimeSystem>();

  // 5. Render loop.
  double t0 = glfwGetTime();
  double lastFrameClock = t0;
  int frameNo = 0;
  int animFrame = 0;
  const int animTotal = static_cast<int>(options.animDuration * options.animFps + 0.5);
  bool showDiagnostics = true;
  bool showImGuiDemo = false;
  bool wireframe = false;
  // §34.4.2 GeneratedCubeMapTexture: one six-layer render target per cube
  // node (layers front, back, left, right, top, bottom, as resolveCubeTex),
  // kept across frames so a cube whose update is NONE keeps its last faces.
  // A cube never rendered has no texture and samples white.
  struct GeneratedCube {
    GLuint tex = 0;
    int size = 0;
    bool srgb = false;
  };
  std::unordered_map<const void *, GeneratedCube> generatedCubes;
  CubeMapConverter cubeMaps; // author samplerCube fields
  GLuint generatedFbo = 0, generatedDepth = 0;
  int generatedDepthSize = 0;
  auto generatedCubeTex = [&](const void *node) -> GLuint {
    auto found = generatedCubes.find(node);
    return found == generatedCubes.end() ? 0 : found->second.tex;
  };
  // X3D 4.1 EnvironmentLight: irradiance coefficients of each generated
  // diffuse cube, read back after it is drawn, and of each other diffuse cube
  // by its GL texture (env.glsl uEnvSH).
  std::unordered_map<const void *, std::array<SFVec3f, 9>> generatedIrradiance;
  std::unordered_map<GLuint, std::array<SFVec3f, 9>> irradianceByTex;
  // Draw one cube: six size x size views with a pi/2 field of view from its
  // world origin along the world axes (ADR-0108), without the Shapes that use
  // the cube.
  auto renderCube = [&](auto &renderView, const render::LayerPass &pass,
                        const ex::GeneratedCubeMapDesc &gen, bool srgb) {
    GeneratedCube &cube = generatedCubes[gen.node];
    const int size = render::renderTargetSide(gen.size);
    if (!cube.tex || cube.size != size || cube.srgb != srgb) {
      if (cube.tex) glDeleteTextures(1, &cube.tex);
      glGenTextures(1, &cube.tex);
      glBindTexture(GL_TEXTURE_2D_ARRAY, cube.tex);
      glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8,
                   size, size, 6, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
      glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
      cube.size = size;
      cube.srgb = srgb;
    }
    if (!generatedFbo) glGenFramebuffers(1, &generatedFbo);
    if (!generatedDepth) glGenRenderbuffers(1, &generatedDepth);
    glBindFramebuffer(GL_FRAMEBUFFER, generatedFbo);
    if (generatedDepthSize != size) { // match the colour layer exactly
      glBindRenderbuffer(GL_RENDERBUFFER, generatedDepth);
      glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, size, size);
      glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                generatedDepth);
      generatedDepthSize = size;
    }
    // Never leave the target bound where a draw could sample it.
    for (int unit : kCubeUnits) {
      glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
      glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    }
    if (gMaxStages == 8)
      for (int e = 0; e < kMaxEnvLights; ++e) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + kEnvSpecularUnit + e));
        glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
      }
    glActiveTexture(GL_TEXTURE0);
    const SFVec3f origin = gen.worldOrigin;
    auto axis = [](float x, float y, float z) { return SFVec3f{x, y, z}; };
    const std::array<std::array<SFVec3f, 2>, 6> faces{{
        {axis(0, 0, -1), axis(0, 1, 0)}, // front
        {axis(0, 0, 1), axis(0, 1, 0)},  // back
        {axis(-1, 0, 0), axis(0, 1, 0)}, // left
        {axis(1, 0, 0), axis(0, 1, 0)},  // right
        {axis(0, 1, 0), axis(0, 0, 1)},  // top
        {axis(0, -1, 0), axis(0, 0, -1)}, // bottom
    }};
    auto faceCamera = pass.layer.camera;
    faceCamera.ortho = false;
    faceCamera.fieldOfView = 1.57079632679f;
    const ex::ViewportRegion region{0, 0, size, size, 1.0f};
    for (int layer = 0; layer < 6; ++layer) {
      const SFVec3f look = faces[layer][0];
      glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, cube.tex, 0,
                                layer);
      setRegion(region);
      glClearColor(0.10f, 0.12f, 0.18f, 1.0f);
      glClear(GL_COLOR_BUFFER_BIT);
      faceCamera.viewMatrix = lookAt(origin,
          {origin.x + look.x, origin.y + look.y, origin.z + look.z}, faces[layer][1]);
      renderView(pass, faceCamera, region, size, size, gen.node);
    }
  };
  // Re-render each cube whose update is not NONE (generatedCubeMaps), with
  // the pass generatedCubePass picks. The faces are stored sRGB-decodable for
  // an EnvironmentLight's cube when the PBR program exists, else when the
  // first Shape using it is PBR-shaded. A generated diffuse cube of an
  // EnvironmentLight is read back and projected to irradiance coefficients.
  auto renderGeneratedCubes = [&](auto &renderView) {
    for (const ex::GeneratedCubeMapDesc &d : extractor.generatedCubeMaps()) {
      const render::LayerPass *pass = render::generatedCubePass(passes, d);
      if (!d.render || !pass) continue;
      bool lights = false, diffuse = false;
      for (const auto &p : passes)
        for (const ex::EnvironmentLightDesc &L : p.environmentLights) {
          diffuse = diffuse || L.diffuseTexture.generatedCube.node == d.node;
          lights = lights || diffuse || L.specularTexture.generatedCube.node == d.node;
        }
      const bool srgb =
          pbrProg && (lights || (!d.users.empty() && extractor.item(d.users.front()).material.model ==
                                                         ex::MaterialModel::Physical));
      renderCube(renderView, *pass, d, srgb);
      if (!diffuse) continue;
      const GeneratedCube &cube = generatedCubes[d.node];
      const std::size_t face = static_cast<std::size_t>(cube.size) * cube.size * 4;
      std::vector<unsigned char> rgba(face * 6);
      glBindTexture(GL_TEXTURE_2D_ARRAY, cube.tex);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glGetTexImage(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
      glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
      std::array<ex::TexturePixels, 6> faces;
      for (std::size_t f = 0; f < 6; ++f) {
        faces[f].width = faces[f].height = static_cast<std::uint32_t>(cube.size);
        faces[f].components = 3;
        faces[f].rgba.assign(rgba.begin() + static_cast<std::ptrdiff_t>(f * face),
                             rgba.begin() + static_cast<std::ptrdiff_t>((f + 1) * face));
      }
      generatedIrradiance[d.node] = ex::projectIrradiance(faces);
    }
  };

  // §18.4.7 RenderedTexture: a width x height colour target per texture node
  // (gRenderedTextures, sampled by resolveTexRef) with its own depth texture,
  // drawn from the texture's camera when renderedTextures() says so. colorDepth
  // selects the channels sampled (1: R as grey, 2: R as grey + A, 3: RGB,
  // 4: RGBA); depthMap samples the depth texture as grey instead.
  struct RenderedTarget {
    GLuint color = 0, depth = 0;
    int width = 0, height = 0;
  };
  std::unordered_map<const void *, RenderedTarget> renderedTargets;
  GLuint renderedFbo = 0;
  auto renderRenderedTextures = [&](auto &renderView) {
    for (const ex::RenderedTextureDesc &d : extractor.renderedTextures()) {
      if (!d.render) continue;
      RenderedTarget &target = renderedTargets[d.node];
      const int w = render::renderTargetSide(d.width), h = render::renderTargetSide(d.height);
      if (!target.color || target.width != w || target.height != h) {
        if (target.color) glDeleteTextures(1, &target.color);
        if (target.depth) glDeleteTextures(1, &target.depth);
        glGenTextures(1, &target.color);
        glBindTexture(GL_TEXTURE_2D, target.color);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, nullptr);
        glGenTextures(1, &target.depth);
        glBindTexture(GL_TEXTURE_2D, target.depth);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, h, 0,
                     GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, nullptr);
        for (GLuint tex : {target.color, target.depth}) {
          glBindTexture(GL_TEXTURE_2D, tex);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        }
        glBindTexture(GL_TEXTURE_2D, 0);
        target.width = w;
        target.height = h;
      }
      const GLint grey = GL_RED, one = GL_ONE, alpha = GL_ALPHA;
      const GLint swizzle[4] = {
          d.depthMap || d.colorDepth <= 2 ? grey : GL_RED,
          d.depthMap || d.colorDepth <= 2 ? grey : GL_GREEN,
          d.depthMap || d.colorDepth <= 2 ? grey : GL_BLUE,
          d.depthMap || d.colorDepth == 1 || d.colorDepth == 3 ? one : alpha};
      const GLuint sampled = d.depthMap ? target.depth : target.color;
      glBindTexture(GL_TEXTURE_2D, sampled);
      glTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_SWIZZLE_RGBA, swizzle);
      glBindTexture(GL_TEXTURE_2D, 0);
      // Never leave the target bound where this pass could sample it.
      gRenderedTextures.erase(d.node);
      if (!renderedFbo) glGenFramebuffers(1, &renderedFbo);
      glBindFramebuffer(GL_FRAMEBUFFER, renderedFbo);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                             target.color, 0);
      glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                             target.depth, 0);
      const auto pass = render::renderedTexturePass(
          extractor, d, [&](ex::RenderItemId id) { return itemGeom.contains(id); });
      setRegion(pass.region);
      // A scene without a Background clears to transparent black.
      const auto &bg = pass.layer.background;
      const SFColor clear = bg.node && !bg.skyColor.empty() ? bg.skyColor.front() : SFColor{0, 0, 0};
      glClearColor(clear.r, clear.g, clear.b, bg.node ? 1.0f : 0.0f);
      glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
      renderView(pass, pass.layer.camera, pass.region, d.width, d.height, nullptr,
                 /*fixedRegion=*/true);
      gRenderedTextures[d.node] = sampled;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
  };

  while (!glfwWindowShouldClose(win)) {
    // Draw one layer, generated cube face or RenderedTexture scene into the
    // bound framebuffer. Items whose material uses the GeneratedCubeMapTexture
    // `exclude` are skipped (§34.4.2: a generated cube does not see the
    // geometry it is applied to). A cube face or RenderedTexture pass
    // (`fixedRegion`) draws every item into `region`.
    auto renderView = [&](const render::LayerPass &pass, const ex::CameraDesc &camera,
                          const ex::ViewportRegion &region, int w, int h,
                          const void *exclude, bool fixedRegion = false) {
      const Mat4 &view = camera.viewMatrix;
      setRegion(region);
      glClear(GL_DEPTH_BUFFER_BIT);

      const auto &bg = pass.layer.background;
      if (bg.node) {
        const bool hasRamp = bg.skyColor.size() > 1 || !bg.groundColor.empty();
        std::array<GLuint, kPanoramaFaces> faces{};
        bool hasPanorama = false;
        if (bgProg) {
          // Order matches uPanorama in bg.frag.
          const ex::TextureRef *const refs[] = {
              &bg.front, &bg.back, &bg.right, &bg.left, &bg.top, &bg.bottom};
          glActiveTexture(GL_TEXTURE0);
          for (int i = 0; i < kPanoramaFaces; ++i) {
            faces[i] = resolvePanoramaFace(*refs[i]);
            hasPanorama = hasPanorama || faces[i] != 0;
          }
        }
        if (bgProg && (hasPanorama ||
                       (bg.transparency < 1.0f && (hasRamp || bg.transparency > 0.0f)))) {
          glDisable(GL_DEPTH_TEST);
          glEnable(GL_BLEND);
          // Panorama RGB is premultiplied. The second output carries the
          // fraction of the layer below that shows through the gradient and face.
          if (hasPanorama)
            glBlendFuncSeparate(GL_ONE, GL_SRC1_ALPHA, GL_ONE, GL_ZERO);
          else
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          glUseProgram(bgProg);
          glUniform1i(uBgHasPanorama, hasPanorama);
          for (int i = 0; i < kPanoramaFaces; ++i) {
            glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + i));
            glBindTexture(GL_TEXTURE_2D, faces[i] ? faces[i] : transparentTex);
          }
          const Mat4 eyeToBackground = bg.orientation.inverse() * view.inverse();
          const Mat4 proj = ex::projection(camera, region.aspect);
          glUniformMatrix4fv(uBgInvView, 1, GL_FALSE, eyeToBackground.m.data());
          glUniform1f(uBgInvP0, camera.ortho ? 0.0f : 1.0f / proj.m[0]);
          glUniform1f(uBgInvP5, camera.ortho ? 0.0f : 1.0f / proj.m[5]);
          glUniform1f(uBgOpacity, 1.0f - bg.transparency);
          auto uploadBand = [&](GLint locColor, GLint locAngle,
                                GLint locColorCount, GLint locAngleCount,
                                const std::vector<SFColor> &cols,
                                const std::vector<float> &angs) {
            float colBuf[kMaxBgBands * 3] = {0};
            float angBuf[kMaxBgBands - 1] = {0};
            const int cn = (std::min)(static_cast<int>(cols.size()), kMaxBgBands);
            const int an = (std::min)(static_cast<int>(angs.size()), kMaxBgBands - 1);
            for (int i = 0; i < cn; ++i) {
              colBuf[i * 3 + 0] = cols[i].r;
              colBuf[i * 3 + 1] = cols[i].g;
              colBuf[i * 3 + 2] = cols[i].b;
            }
            for (int i = 0; i < an; ++i) angBuf[i] = angs[i];
            glUniform3fv(locColor, kMaxBgBands, colBuf);
            glUniform1fv(locAngle, kMaxBgBands - 1, angBuf);
            glUniform1i(locColorCount, cn);
            glUniform1i(locAngleCount, an);
          };
          uploadBand(uBgSkyColor, uBgSkyAngle, uBgSkyColorCount,
                     uBgSkyAngleCount, bg.skyColor, bg.skyAngle);
          uploadBand(uBgGroundColor, uBgGroundAngle, uBgGroundColorCount,
                     uBgGroundAngleCount, bg.groundColor, bg.groundAngle);
          glBindVertexArray(bgVao);
          glDrawArrays(GL_TRIANGLES, 0, 3);
          glBindVertexArray(0);
          for (int i = 0; i < kPanoramaFaces; ++i) {
            glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + i));
            glBindTexture(GL_TEXTURE_2D, 0);
          }
          glActiveTexture(GL_TEXTURE0);
          glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          glDisable(GL_BLEND);
          glEnable(GL_DEPTH_TEST);
        } else if (bg.transparency <= 0.0f) {
          const SFColor clear = bg.skyColor.empty() ? SFColor{0, 0, 0} : bg.skyColor.front();
          glClearColor(clear.r, clear.g, clear.b, 1.0f);
          glClear(GL_COLOR_BUFFER_BIT);
        }
      }

      if ((phongProg || unlitProg || pbrProg) && !pass.items.empty()) {
        // Resolve the active lights to eye space (world-resolved LightDescs from
        // the extractor + the §23.4.4 NavigationInfo headlight when headlight is on).
        const auto &lights = pass.lights;
        const bool headlightOn = pass.layer.headlight;
        std::vector<EyeLight> eyeLights = buildEyeLights(lights, view, headlightOn);
        const int litLightCount = static_cast<int>(eyeLights.size());
        // §42 texture projectors (ADR-0061, projector.glsl): each joins the
        // light arrays as a positional (perspective) or directional (parallel)
        // light with no attenuation; uLightProjector names its projector slot,
        // whose matrices gate the volume and whose texture (units 13-15) filters
        // the light colour. Scope is a per-draw mask (uProjectorMask).
        constexpr int kMaxProjectors = 3;
        const auto &projectors = pass.projectors;
        std::vector<int> projectorSlot(projectors.size(), -1);
        int lightProjector[kMaxLights] = {0};
        float projectorMatrix[kMaxProjectors * 16] = {0};
        float projectorProjection[kMaxProjectors * 16] = {0};
        float projectorRange[kMaxProjectors * 2] = {0};
        int projectorParallel[kMaxProjectors] = {0};
        int projectorHasTex[kMaxProjectors] = {0};
        {
          const Mat4 invView = view.inverse();
          int slot = 0;
          for (std::size_t p = 0; p < projectors.size() && slot < kMaxProjectors &&
                                  eyeLights.size() < static_cast<std::size_t>(kMaxLights);
               ++p) {
            const ex::ProjectorDesc &P = projectors[p];
            EyeLight e;
            if (P.type == ex::ProjectorDesc::Type::Perspective) {
              e.positional = true;
              e.posEye = view.transformPoint(P.worldLocation);
              e.radius = 1e30f;
            } else {
              e.dirEye = toEyeDir(view, P.worldDirection);
            }
            e.color = P.color;
            e.intensity = P.intensity;
            e.ambientIntensity = P.ambientIntensity;
            lightProjector[eyeLights.size()] = slot + 1;
            eyeLights.push_back(e);
            const Mat4 eyeToProjector = P.view * invView;
            std::copy(eyeToProjector.m.begin(), eyeToProjector.m.end(),
                      projectorMatrix + slot * 16);
            std::copy(P.projection.m.begin(), P.projection.m.end(),
                      projectorProjection + slot * 16);
            projectorRange[slot * 2] = P.nearDistance;
            projectorRange[slot * 2 + 1] = P.farDistance;
            projectorParallel[slot] = P.type == ex::ProjectorDesc::Type::Parallel ? 1 : 0;
            const GLuint tex = resolveTexRef(&P.texture, texCache, assetResolver,
                                             /*srgb=*/false, &movieState);
            projectorHasTex[slot] = tex ? 1 : 0;
            glActiveTexture(static_cast<GLenum>(GL_TEXTURE13 + slot));
            glBindTexture(GL_TEXTURE_2D, tex ? tex : whiteTex);
            projectorSlot[p] = slot++;
          }
          glActiveTexture(GL_TEXTURE0);
        }
        // X3D 4.1 EnvironmentLight (env.glsl): per light, its irradiance
        // coefficients (authored, projected from the diffuse cube, or read back
        // from a generated one), the eye -> environment rotation, and the
        // specular cube (none while drawing that cube's own faces).
        struct EnvGl {
          std::array<float, 27> sh{};
          std::array<float, 9> eyeToEnv{};
          std::array<float, 9> eyeToEnvSpecular{};
          GLuint specular = 0;
          bool specularLinear = false;
        };
        std::vector<EnvGl> envGl;
        {
          const Mat4 invView = view.inverse();
          for (const ex::EnvironmentLightDesc &L : pass.environmentLights) {
            EnvGl e;
            std::optional<std::array<SFVec3f, 9>> c;
            if (L.hasDiffuseCoefficients()) {
              c = ex::irradianceCoefficients(L);
            } else if (const void *gen = L.diffuseTexture.generatedCube.node) {
              if (auto f = generatedIrradiance.find(gen); f != generatedIrradiance.end())
                c = f->second;
            } else if (const GLuint t = resolveCubeTex(L.diffuseTexture, texCache, assetResolver,
                                                       /*srgb=*/true)) {
              if (auto f = irradianceByTex.find(t); f != irradianceByTex.end()) {
                c = f->second;
              } else if ((c = ex::irradianceCoefficients(L))) {
                irradianceByTex[t] = *c;
              }
            }
            if (c)
              for (int k = 0; k < 9; ++k) {
                e.sh[k * 3] = (*c)[k].x;
                e.sh[k * 3 + 1] = (*c)[k].y;
                e.sh[k * 3 + 2] = (*c)[k].z;
              }
            // eye -> frame = frameToWorld^T * (view^-1 rotation), column-major. The
            // coefficients and each cube use the environment frame, except a
            // generated cube, which is drawn along the world axes (ADR-0108):
            // ex::irradianceDirection and ex::environmentDirection.
            auto eyeToFrame = [&](bool worldAxes, std::array<float, 9> &out) {
              const Mat4 frame = worldAxes ? Mat4::identity() : L.environmentToWorld;
              const auto &m = frame.m;
              const auto &iv = invView.m;
              for (int col = 0; col < 3; ++col)
                for (int row = 0; row < 3; ++row) {
                  float sum = 0.0f;
                  for (int k = 0; k < 3; ++k) sum += m[row * 4 + k] * iv[col * 4 + k];
                  out[col * 3 + row] = sum;
                }
            };
            eyeToFrame(!L.hasDiffuseCoefficients() && L.diffuseTexture.generatedCube.node,
                       e.eyeToEnv);
            eyeToFrame(L.specularTexture.generatedCube.node != nullptr, e.eyeToEnvSpecular);
            const ex::TextureRef &spec = L.specularTexture;
            if (gMaxStages == 8) {
              if (const void *gen = spec.generatedCube.node) {
                if (gen != exclude)
                  if (auto f = generatedCubes.find(gen); f != generatedCubes.end()) {
                    e.specular = f->second.tex;
                    e.specularLinear = f->second.srgb;
                  }
              } else {
                e.specular = resolveCubeTex(spec, texCache, assetResolver, /*srgb=*/true);
                e.specularLinear = true;
              }
            }
            envGl.push_back(e);
          }
        }
        const int numLights = static_cast<int>(eyeLights.size());
        // Flatten into contiguous arrays for the uniform array upload.
        float lightDir[kMaxLights * 3] = {0};
        float lightCol[kMaxLights * 3] = {0};
        float lightAmb[kMaxLights * 3] = {0};
        int lightType[kMaxLights] = {0}; // 0 directional, 1 point, 2 spot.
        float lightPos[kMaxLights * 3] = {0};
        float lightAtt[kMaxLights * 3] = {0};
        float lightEyeToFalloff[kMaxLights * 9] = {0};
        float lightRadius[kMaxLights] = {0};
        float lightCone[kMaxLights * 2] = {0};
        for (int i = 0; i < numLights && i < kMaxLights; ++i) {
          lightDir[i * 3 + 0] = eyeLights[i].dirEye.x;
          lightDir[i * 3 + 1] = eyeLights[i].dirEye.y;
          lightDir[i * 3 + 2] = eyeLights[i].dirEye.z;
          // §17.2.2.5: the diffuse and specular terms take colour x intensity,
          // the ambient term colour x ambientIntensity.
          const float rgb[3] = {eyeLights[i].color.r, eyeLights[i].color.g, eyeLights[i].color.b};
          for (int c = 0; c < 3; ++c) {
            lightCol[i * 3 + c] = rgb[c] * eyeLights[i].intensity;
            lightAmb[i * 3 + c] = rgb[c] * eyeLights[i].ambientIntensity;
          }
          lightType[i] = eyeLights[i].positional ? (eyeLights[i].spot ? 2 : 1) : 0;
          lightPos[i * 3 + 0] = eyeLights[i].posEye.x;
          lightPos[i * 3 + 1] = eyeLights[i].posEye.y;
          lightPos[i * 3 + 2] = eyeLights[i].posEye.z;
          lightAtt[i * 3 + 0] = eyeLights[i].attenuation.x;
          lightAtt[i * 3 + 1] = eyeLights[i].attenuation.y;
          lightAtt[i * 3 + 2] = eyeLights[i].attenuation.z;
          for (int col = 0; col < 3; ++col)
            for (int row = 0; row < 3; ++row)
              lightEyeToFalloff[9 * i + 3 * col + row] = eyeLights[i].eyeToFalloff.m[4 * col + row];
          lightRadius[i] = eyeLights[i].radius;
          lightCone[i * 2 + 0] = eyeLights[i].beamWidth;
          lightCone[i * 2 + 1] = eyeLights[i].cutOffAngle;
        }

        // §17.3.1 shadows: render each shadow-enabled scene light's and
        // projector's depth layers (shadowLayers) before the scene pass. Shapes with castShadow
        // TRUE occlude, as in the CPU host; the headlight casts none.
        int shadowBase[kMaxLights], shadowCount[kMaxLights];
        float shadowIntensity[kMaxLights];
        std::fill(std::begin(shadowBase), std::end(shadowBase), -1);
        std::fill(std::begin(shadowCount), std::end(shadowCount), 0);
        std::fill(std::begin(shadowIntensity), std::end(shadowIntensity), 0.0f);
        std::vector<float> shadowMatrices; // 16 per layer: eye -> light clip.
        const auto shadowing = [](const auto &l) { return l.shadows; };
        const bool castsShadows =
            shadowProg && (std::any_of(lights.begin(), lights.end(), shadowing) ||
                           std::any_of(projectors.begin(), projectors.end(), shadowing));
        const Aabb shadowBounds = castsShadows ? render::layerBounds(extractor, pass) : Aabb{};
        if (!shadowBounds.empty) {
          const SFVec3f c{(shadowBounds.min.x + shadowBounds.max.x) * 0.5f,
                          (shadowBounds.min.y + shadowBounds.max.y) * 0.5f,
                          (shadowBounds.min.z + shadowBounds.max.z) * 0.5f};
          const SFVec3f sz = shadowBounds.size();
          const float radius =
              (std::max)(0.5f * std::sqrt(v3dot(sz, sz)), 1e-3f) * 1.01f;
          const int sceneLights = litLightCount - (headlightOn ? 1 : 0);
          std::vector<Mat4> layers;
          for (int i = 0; i < sceneLights && i < static_cast<int>(lights.size()); ++i) {
            if (!lights[i].shadows) continue;
            std::vector<Mat4> mine = shadowLayers(lights[i], c, radius);
            if (layers.size() + mine.size() > kMaxShadowLayers) break;
            shadowBase[i] = static_cast<int>(layers.size());
            shadowCount[i] = static_cast<int>(mine.size());
            shadowIntensity[i] = std::clamp(lights[i].shadowIntensity, 0.0f, 1.0f);
            layers.insert(layers.end(), mine.begin(), mine.end());
          }
          // Projector shadows (§42.3.1 shadows/shadowIntensity) apply as a
          // light's: one layer through the projector's own projection, with a
          // depth range fitted to the scene bounds (occluders anywhere between
          // a fragment and the projector count, as in the CPU host).
          for (std::size_t p = 0; p < projectors.size(); ++p) {
            const ex::ProjectorDesc &P = projectors[p];
            if (!P.shadows || projectorSlot[p] < 0 || layers.size() >= kMaxShadowLayers) continue;
            const int i = litLightCount + projectorSlot[p];
            const float d = v3dot(v3sub(c, P.worldLocation), v3norm(P.worldDirection));
            Mat4 depth = P.projection;
            if (P.type == ex::ProjectorDesc::Type::Perspective) {
              const float zFar = std::sqrt(v3dot(v3sub(P.worldLocation, c),
                                                 v3sub(P.worldLocation, c))) + radius;
              const float zNear = (std::max)(zFar * 1e-3f, 1e-4f);
              depth.m[10] = -(zFar + zNear) / (zFar - zNear);
              depth.m[14] = -2.0f * zFar * zNear / (zFar - zNear);
            } else {
              const float zNear = d - radius, zFar = d + radius;
              depth.m[10] = -2.0f / (zFar - zNear);
              depth.m[14] = -(zFar + zNear) / (zFar - zNear);
            }
            shadowBase[i] = static_cast<int>(layers.size());
            shadowCount[i] = 1;
            shadowIntensity[i] = std::clamp(P.shadowIntensity, 0.0f, 1.0f);
            layers.push_back(depth * P.view);
          }
          if (!layers.empty()) {
            const int n = static_cast<int>(layers.size());
            if (n > shadowLayersAllocated) {
              if (shadowTex) glDeleteTextures(1, &shadowTex);
              glGenTextures(1, &shadowTex);
              glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTex);
              glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT24, kShadowSize,
                           kShadowSize, n, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
              glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
              glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
              glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
              glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
              glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE,
                              GL_COMPARE_REF_TO_TEXTURE);
              glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
              shadowLayersAllocated = n;
            }
            if (!shadowFbo) glGenFramebuffers(1, &shadowFbo);
            GLint previousFbo = 0;
            glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFbo);
            glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo);
            glDrawBuffer(GL_NONE);
            glReadBuffer(GL_NONE);
            setRegion({0, 0, kShadowSize, kShadowSize});
            glUseProgram(shadowProg);
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glDisable(GL_BLEND);
            glDisable(GL_CULL_FACE);
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(2.0f, 4.0f);
            for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci)
              glDisable(GL_CLIP_DISTANCE0 + ci);
            glUniform1i(glGetUniformLocation(shadowProg, "uNumClipPlanes"), 0);
            glUniform1i(glGetUniformLocation(shadowProg, "uInfluences"), 6);
            glUniform1i(glGetUniformLocation(shadowProg, "uPalette"), 7);
            glUniform1i(glGetUniformLocation(shadowProg, "uTexture"), 0);
            const GLint locModel = glGetUniformLocation(shadowProg, "uModel");
            const GLint locView = glGetUniformLocation(shadowProg, "uView");
            const GLint locProj = glGetUniformLocation(shadowProg, "uProjection");
            const GLint locSkin = glGetUniformLocation(shadowProg, "uSkinEnabled");
            const Mat4 identity = Mat4::identity();
            const Mat4 invView = view.inverse();
            for (int layer = 0; layer < n; ++layer) {
              glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTex, 0,
                                        layer);
              glClear(GL_DEPTH_BUFFER_BIT);
              glUniformMatrix4fv(locView, 1, GL_FALSE, identity.m.data());
              glUniformMatrix4fv(locProj, 1, GL_FALSE, layers[layer].m.data());
              const Mat4 eyeToLight = layers[layer] * invView;
              shadowMatrices.insert(shadowMatrices.end(), eyeToLight.m.begin(),
                                    eyeToLight.m.end());
              for (ex::RenderItemId id : pass.items) {
                const ex::RenderItem &item = extractor.item(id);
                if (!item.castShadow || usesGeneratedCube(item, exclude)) continue;
                auto mit = gpuMeshes.find(item.geometry);
                if (mit == gpuMeshes.end()) continue;
                auto sit = gpuSkins.find(id);
                const GpuMesh &mesh = sit == gpuSkins.end() ? mit->second : sit->second.mesh;
                if (mesh.topology != ex::Topology::Triangles) continue;
                const bool skinned = sit != gpuSkins.end() && !sit->second.cpuFallback;
                if (locSkin >= 0) glUniform1i(locSkin, skinned ? 1 : 0);
                if (skinned) {
                  glActiveTexture(GL_TEXTURE6);
                  glBindTexture(GL_TEXTURE_BUFFER, sit->second.influences);
                  glActiveTexture(GL_TEXTURE7);
                  glBindTexture(GL_TEXTURE_BUFFER, sit->second.palette);
                  glActiveTexture(GL_TEXTURE0);
                }
                glUniformMatrix4fv(locModel, 1, GL_FALSE, item.worldTransform.m.data());
                glBindVertexArray(mesh.vao);
                glDrawElements(GL_TRIANGLES, mesh.indexCount, GL_UNSIGNED_INT, nullptr);
              }
            }
            glDisable(GL_POLYGON_OFFSET_FILL);
            glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFbo));
            setRegion(region);
            glUseProgram(0);
            glActiveTexture(GL_TEXTURE5);
            glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTex);
            glActiveTexture(GL_TEXTURE0);
          }
        }

        // §34 cube maps of the current draw (multitexture.glsl uCube0-3): each
        // distinct cube texture gets the next of kCubeUnits. cubeIndex returns
        // its bank index, or -1 (sample white) while it is unresolved, for a
        // generated cube being drawn, or past the context's gMaxCubes.
        std::vector<GLuint> drawCubes;
        auto cubeIndex = [&](const ex::TextureRef &t, bool srgb) -> int {
          const void *gen = t.generatedCube.node;
          const GLuint tex = gen ? (gen == exclude ? 0 : generatedCubeTex(gen))
                                 : resolveCubeTex(t, texCache, assetResolver, srgb);
          if (!tex) return -1;
          for (std::size_t i = 0; i < drawCubes.size(); ++i)
            if (drawCubes[i] == tex) return static_cast<int>(i);
          if (static_cast<int>(drawCubes.size()) >= gMaxCubes) return -1;
          glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + kCubeUnits[drawCubes.size()]));
          glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
          glActiveTexture(GL_TEXTURE0);
          drawCubes.push_back(tex);
          return static_cast<int>(drawCubes.size()) - 1;
        };

        // Helper: bind a texture on the given unit; fall back to whiteTex if tex==0.
        // Keeps every sampler unit complete (no "no base level" GL warnings).
        auto bindTex = [&](int unit, GLint samplerLoc, GLint hasLoc, GLuint tex) {
          glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
          glBindTexture(GL_TEXTURE_2D, tex ? tex : whiteTex);
          if (samplerLoc >= 0) glUniform1i(samplerLoc, unit);
          if (hasLoc >= 0) glUniform1i(hasLoc, tex ? 1 : 0);
        };

        // lit.frag's ambient and shininess textures, where the context has
        // the units for them.
        auto bindAmbientShininess = [&](GLuint ambient, GLuint shininess) {
          if (!gAmbientShininessUnits) {
            glUniform1i(uHasAmbientTex, 0);
            glUniform1i(uHasShininessTex, 0);
            return;
          }
          bindTex(kAmbientUnit, uAmbientTex, uHasAmbientTex, ambient);
          bindTex(kShininessUnit, uShininessTex, uHasShininessTex, shininess);
        };

        // §18.4.3/§18.4.8 (texgen.glsl): mapping k samples texture t's UV set
        // (its channel) or, when t carries a TextureCoordinateGenerator, the
        // generated coordinates with their TextureTransform. Null t is UV set 0.
        auto uploadMapping = [&](GLuint program, int k, const ex::TextureRef *t, bool pointSprite) {
          auto loc = [&](const char *name) {
            return glGetUniformLocation(
                program, (std::string(name) + "[" + std::to_string(k) + "]").c_str());
          };
          const GLint locInfo = loc("uMapInfo");
          if (locInfo < 0) return;
          // §34 / §33.4.4: the 3D texture transform of a cube map's direction.
          float cubeMatrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
          if (t && t->source == ex::TextureRef::Source::Cube)
            for (int r = 0; r < 4; ++r)
              for (int c = 0; c < 4; ++c) cubeMatrix[c * 4 + r] = t->texture3DMatrix.matrix[r][c];
          glUniformMatrix4fv(loc("uMapCubeMatrix"), 1, GL_FALSE, cubeMatrix);
          // CLAMP under an averaging filter: hold the coordinate in [0, 1].
          glUniform2i(loc("uMapClamp"),
                      t && clampsCoordinate(t->extSampler, t->extSampler.boundaryModeS) ? 1 : 0,
                      t && clampsCoordinate(t->extSampler, t->extSampler.boundaryModeT) ? 1 : 0);
          const bool generated = t && t->hasTexCoordGen;
          const auto *param = generated ? &t->texCoordGen.parameter : nullptr;
          const int count =
              param ? static_cast<int>(std::min<std::size_t>(param->size(), 6)) : 0;
          glUniform3i(locInfo, t ? std::max(t->channel, 0) : 0,
                      generated ? static_cast<int>(t->texCoordGen.mode) + 1 : 0, count);
          if (generated || pointSprite) {
            const auto transform = t ? t->generatedTransform : ex::TextureTransform2DParams{};
            const auto tt = ex::makeTextureTransform3x3(transform);
            glUniformMatrix3fv(loc("uMapTransform"), 1, GL_TRUE, tt.data()); // row-major
          }
          if (!generated) return;
          std::array<float, 6> p{};
          std::copy_n(param->begin(), count, p.begin());
          glUniform3f(loc("uMapParamA"), p[0], p[1], p[2]);
          glUniform3f(loc("uMapParamB"), p[3], p[4], p[5]);
        };

        // §18.4.3 MultiTexture (multitexture.glsl): bind each base-colour stage
        // on stageUnit(i) (6/7 hold the skin buffers) with its mode/source/
        // function/factor and its own coordinate mapping (5+i). Sets
        // uNumStages 0 (the plain single-texture path) when no combiner is
        // needed, the mesh has no UVs, or the program lacks the combiner.
        auto uploadStages = [&](GLuint program, const ex::RenderItem &item,
                                const GpuMesh &mesh, bool srgb) {
          const GLint locNum = glGetUniformLocation(program, "uNumStages");
          if (locNum < 0) return;
          const ex::MaterialDesc &m = item.material;
          std::vector<const ex::TextureRef *> stages = baseStageRefs(m);
          // Cube and 3D stages need no 2D texture coordinates.
          const bool anyCube = std::any_of(stages.begin(), stages.end(), [](auto *t) {
            return t->source == ex::TextureRef::Source::Cube ||
                   t->source == ex::TextureRef::Source::Tex3D;
          });
          if ((!mesh.hasTexcoords && !m.point.sprite && !anyCube) || mesh.isGlyphMesh ||
              !needsStageCombiner(stages))
            stages.clear();
          // Stages past gMaxStages are ignored.
          const int n = std::min(static_cast<int>(stages.size()), gMaxStages);
          glUniform1i(locNum, n);
          bool volumeBound = false;
          for (int i = 0; i < n; ++i) {
            const ex::TextureRef &t = *stages[i];
            auto loc = [&](const char *name) {
              return glGetUniformLocation(
                  program, (std::string(name) + "[" + std::to_string(i) + "]").c_str());
            };
            const bool isCube = t.source == ex::TextureRef::Source::Cube;
            bindTex(stageUnit(i), loc("uStageTex"), loc("uStageHasTex"),
                    isCube ? 0 : resolveTexRef(&t, texCache, assetResolver, srgb, &movieState));
            // A pending cube, or one past the draw's cube units, samples
            // white like any unresolved stage.
            glUniform1i(loc("uStageIsCube"), isCube ? cubeIndex(t, srgb) + 1 : 0);
            // §33: one 3D texture per material (kVolumeUnit), with its
            // TextureTransform3D; none in a four-stage context.
            GLuint volumeTex = 0;
            if (t.source == ex::TextureRef::Source::Tex3D && gMaxStages == 8 && !volumeBound) {
              volumeTex = resolveVolumeTex(t, texCache, srgb);
              bindVolumeTex(volumeTex, t);
              float vm[16];
              for (int r = 0; r < 4; ++r)
                for (int c = 0; c < 4; ++c) vm[c * 4 + r] = t.texture3DMatrix.matrix[r][c];
              glUniformMatrix4fv(glGetUniformLocation(program, "uStageVolumeMatrix"), 1,
                                 GL_FALSE, vm);
              volumeBound = true;
            }
            glUniform1i(loc("uStageIsVolume"), volumeTex ? 1 : 0);
            // §33.2.4: without authored 3D coordinates, the bounding-box
            // default (aVolumeCoord) applies only to an Appearance.texture 3D
            // texture or a first MultiTexture stage there; otherwise the
            // stage's 2D coordinates with r = 0.
            if (volumeTex)
              glUniform1i(glGetUniformLocation(program, "uVolumeFromUv"),
                          !mesh.hasTexcoords3 && !ex::texture3DBoxDefault(m.textures) ? 1
                                                                                      : 0);
            const auto comma = t.multiMode.find(',');
            const int rgbMode = multiTextureModeCode(t.multiMode.substr(0, comma));
            const int alphaMode = comma == std::string::npos
                                      ? rgbMode
                                      : multiTextureModeCode(t.multiMode.substr(comma + 1));
            glUniform2i(loc("uStageMode"), rgbMode, alphaMode);
            glUniform1i(loc("uStageSource"), t.multiSource == "DIFFUSE"    ? 1
                                              : t.multiSource == "SPECULAR" ? 2
                                              : t.multiSource == "FACTOR"   ? 3
                                                                            : 0);
            glUniform1i(loc("uStageFunction"), t.multiFunction == "COMPLEMENT"       ? 1
                                                : t.multiFunction == "ALPHAREPLICATE" ? 2
                                                                                      : 0);
            glUniform4f(loc("uStageFactor"), t.multiColor.r, t.multiColor.g,
                        t.multiColor.b, t.multiAlpha);
            uploadMapping(program, kSlotMappings + i, &t, m.point.sprite);
          }
          glActiveTexture(GL_TEXTURE0);
        };

        // (texgen.glsl): the vertex shaders' first-generator fallback,
        // the eye-to-world rotation cube lookups use, whether the mesh has
        // authored 3D coordinates, the mappings of the material slots (`slots`,
        // null where nothing is bound; texgen.glsl lists them) and the cube
        // maps of slots 1-4 (the base colour slot's cube is a stage,
        // uploadStages).
        auto uploadTexGen = [&](GLuint program, const ex::RenderItem &item,
                                const std::array<const ex::TextureRef *, kSlotMappings> &slots) {
          const ex::MaterialDesc &m = item.material;
          glUniform1i(glGetUniformLocation(program, "uPointSprite"), m.point.sprite);
          const GLint locMode = glGetUniformLocation(program, "uTexCoordGenMode");
          if (locMode >= 0) glUniform1i(locMode, texCoordGenModeUniform(m));
          const std::array<float, 9> eyeToWorld = poc::eyeToWorld3(view);
          glUniformMatrix3fv(glGetUniformLocation(program, "uEyeToWorld"), 1, GL_FALSE,
                             eyeToWorld.data());
          const auto gpu = gpuMeshes.find(item.geometry);
          glUniform1i(glGetUniformLocation(program, "uTexcoords3Authored"),
                      gpu != gpuMeshes.end() && gpu->second.hasTexcoords3 ? 1 : 0);
          // §34: this draw's cube maps start empty; slots fill the bank first,
          // then uploadStages (multitexture.glsl uSlotCube, uStageIsCube).
          drawCubes.clear();
          int slotCube[5] = {0};
          for (int k = 0; k < kSlotMappings; ++k) {
            uploadMapping(program, k, slots[k], m.point.sprite);
            if (k > 0 && k < 5 && slots[k] && slots[k]->source == ex::TextureRef::Source::Cube)
              slotCube[k] = cubeIndex(*slots[k], program == pbrProg && k == 2) + 1;
          }
          glUniform1iv(glGetUniformLocation(program, "uSlotCube"), 5, slotCube);
        };

        // Helper: upload standard eye-space lights to a program (already bound).
        auto uploadLights = [&](GLuint program, GLint locNum, GLint locDir, GLint locCol,
                                GLint locAmb) {
          if (locNum >= 0) glUniform1i(locNum, numLights);
          if (numLights > 0) {
            if (locDir >= 0) glUniform3fv(locDir, numLights, lightDir);
            if (locCol >= 0) glUniform3fv(locCol, numLights, lightCol);
            if (locAmb >= 0) glUniform3fv(locAmb, numLights, lightAmb);
            glUniform1iv(glGetUniformLocation(program, "uLightType"), numLights, lightType);
            glUniform3fv(glGetUniformLocation(program, "uLightPosEye"), numLights, lightPos);
            glUniform3fv(glGetUniformLocation(program, "uLightAttenuation"), numLights, lightAtt);
            glUniform1fv(glGetUniformLocation(program, "uLightRadius"), numLights, lightRadius);
            glUniformMatrix3fv(glGetUniformLocation(program, "uLightEyeToFalloff"),
                               numLights, GL_FALSE, lightEyeToFalloff);
            glUniform2fv(glGetUniformLocation(program, "uLightCone"), numLights, lightCone);
          }
          // projector.glsl: every slot is written, so ordinary lights read 0.
          if (const GLint locProjector = glGetUniformLocation(program, "uLightProjector");
              locProjector >= 0) {
            glUniform1iv(locProjector, kMaxLights, lightProjector);
            glUniformMatrix4fv(glGetUniformLocation(program, "uProjectorMatrix"),
                               kMaxProjectors, GL_FALSE, projectorMatrix);
            glUniformMatrix4fv(glGetUniformLocation(program, "uProjectorProjection"),
                               kMaxProjectors, GL_FALSE, projectorProjection);
            glUniform2fv(glGetUniformLocation(program, "uProjectorRange"), kMaxProjectors,
                         projectorRange);
            glUniform1iv(glGetUniformLocation(program, "uProjectorParallel"),
                         kMaxProjectors, projectorParallel);
            glUniform1iv(glGetUniformLocation(program, "uProjectorHasTex"), kMaxProjectors,
                         projectorHasTex);
            for (int slot = 0; slot < kMaxProjectors; ++slot)
              glUniform1i(glGetUniformLocation(
                              program, ("uProjectorTex" + std::to_string(slot)).c_str()),
                          13 + slot);
          }
          // shadow.glsl: every slot is written, so unused ones read base -1.
          const GLint locBase = glGetUniformLocation(program, "uLightShadowBase");
          if (locBase < 0) return;
          glUniform1iv(locBase, kMaxLights, shadowBase);
          glUniform1iv(glGetUniformLocation(program, "uLightShadowCount"), kMaxLights, shadowCount);
          glUniform1fv(glGetUniformLocation(program, "uLightShadowIntensity"), kMaxLights,
                       shadowIntensity);
          if (!shadowMatrices.empty())
            glUniformMatrix4fv(glGetUniformLocation(program, "uShadowMatrix"),
                               static_cast<GLsizei>(shadowMatrices.size() / 16), GL_FALSE,
                               shadowMatrices.data());
        };

        // §17.2.1.2 scope: authored lights fill the first light slots in
        // pass.lights order, and a light with global FALSE lights only the
        // descendants of its parent group (ex::lightApplies). The headlight and
        // projector slots follow; the headlight is not scoped and a projector
        // has its own mask.
        const int authoredLightSlots = litLightCount - (headlightOn ? 1 : 0);
        auto lightSlotInScope = [&](int slot, const ex::RenderItem &item) {
          return slot >= authoredLightSlots ||
                 ex::lightApplies(lights[static_cast<std::size_t>(slot)], item);
        };

        // The lights (§17.2.1.2) and projectors (§42) that light this draw, as
        // slot bit masks.
        auto uploadLightScope = [&](GLuint program, const ex::RenderItem &item) {
          if (const GLint locLights = glGetUniformLocation(program, "uLightMask");
              locLights >= 0) {
            int lightMask = 0;
            for (int i = 0; i < numLights && i < kMaxLights; ++i)
              if (lightSlotInScope(i, item)) lightMask |= 1 << i;
            glUniform1i(locLights, lightMask);
          }
          const GLint loc = glGetUniformLocation(program, "uProjectorMask");
          if (loc < 0) return;
          int mask = 0;
          for (std::size_t p = 0; p < projectors.size(); ++p)
            if (projectorSlot[p] >= 0 && ex::projectorApplies(projectors[p], item))
              mask |= 1 << projectorSlot[p];
          glUniform1i(loc, mask);
        };

        // X3D 4.1 EnvironmentLight scope: the first kMaxEnvLights lights that
        // apply to this draw (env.glsl).
        auto uploadEnvironment = [&](GLuint program, const ex::RenderItem &item) {
          const GLint locNum = glGetUniformLocation(program, "uNumEnv");
          if (locNum < 0) return;
          float sh[kMaxEnvLights * 27] = {0}, color[kMaxEnvLights * 3] = {0},
                ambient[kMaxEnvLights * 3] = {0}, rotation[kMaxEnvLights * 9] = {0},
                rotationSpecular[kMaxEnvLights * 9] = {0};
          int hasSpecular[kMaxEnvLights] = {0}, specularLinear[kMaxEnvLights] = {0};
          int n = 0;
          for (std::size_t i = 0; i < pass.environmentLights.size() && n < kMaxEnvLights; ++i) {
            const ex::EnvironmentLightDesc &L = pass.environmentLights[i];
            if (!ex::environmentLightApplies(L, item)) continue;
            const EnvGl &e = envGl[i];
            std::copy(e.sh.begin(), e.sh.end(), sh + n * 27);
            std::copy(e.eyeToEnv.begin(), e.eyeToEnv.end(), rotation + n * 9);
            std::copy(e.eyeToEnvSpecular.begin(), e.eyeToEnvSpecular.end(),
                      rotationSpecular + n * 9);
            const float rgb[3] = {L.color.r, L.color.g, L.color.b};
            for (int k = 0; k < 3; ++k) {
              color[n * 3 + k] = rgb[k] * L.intensity;
              ambient[n * 3 + k] = rgb[k] * L.ambientIntensity;
            }
            hasSpecular[n] = e.specular ? 1 : 0;
            specularLinear[n] = e.specularLinear ? 1 : 0;
            if (gMaxStages == 8) {
              glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + kEnvSpecularUnit + n));
              glBindTexture(GL_TEXTURE_2D_ARRAY, e.specular);
            }
            ++n;
          }
          glActiveTexture(GL_TEXTURE0);
          glUniform1i(locNum, n);
          glUniform3fv(glGetUniformLocation(program, "uEnvSH"), kMaxEnvLights * 9, sh);
          glUniform3fv(glGetUniformLocation(program, "uEnvColor"), kMaxEnvLights, color);
          glUniform3fv(glGetUniformLocation(program, "uEnvAmbient"), kMaxEnvLights, ambient);
          glUniformMatrix3fv(glGetUniformLocation(program, "uEyeToEnv"), kMaxEnvLights, GL_FALSE,
                             rotation);
          glUniformMatrix3fv(glGetUniformLocation(program, "uEyeToEnvSpecular"), kMaxEnvLights,
                             GL_FALSE, rotationSpecular);
          glUniform1iv(glGetUniformLocation(program, "uEnvHasSpecular"), kMaxEnvLights,
                       hasSpecular);
          glUniform1iv(glGetUniformLocation(program, "uEnvSpecularLinear"), kMaxEnvLights,
                       specularLinear);
        };

        // §24.4.2: the selected range and fragment distance use the same fog
        // frame. §24.4.4: an item inside a
        // LocalFog's grouping scope is fogged by that LocalFog instead (the
        // extractor tags the nearest enabled one), so fog is uploaded per draw.
        const ex::FogDesc &fogDesc = pass.layer.fog;
        const Mat4 eyeToWorldForFog = view.inverse();
        auto uploadFog = [&](const ex::RenderItem &item, GLint locColor, GLint locType,
                             GLint locRange, GLint locFrame) {
          SFColor color = fogDesc.color;
          ex::FogDesc::Type type = fogDesc.fogType;
          float range = fogDesc.visibilityRange;
          const Mat4 *frame = &fogDesc.worldToFogDistance;
          const auto &locals = extractor.snapshotLocalFogs();
          if (item.localFog >= 0 && item.localFog < static_cast<int>(locals.size())) {
            const ex::LocalFogDesc &lf = locals[item.localFog];
            color = lf.color;
            type = lf.fogType;
            range = lf.visibilityRange;
            frame = &lf.worldToFogDistance;
          }
          if (locColor >= 0) glUniform3f(locColor, color.r, color.g, color.b);
          if (locType >= 0)
            glUniform1i(locType, type == ex::FogDesc::Type::Exponential ? 1 : 0);
          if (locRange >= 0) glUniform1f(locRange, range);
          if (locFrame >= 0) {
            const Mat4 eyeToFog = *frame * eyeToWorldForFog;
            const auto &m = eyeToFog.m;
            const float linear[] = {m[0], m[1], m[2], m[4], m[5], m[6], m[8], m[9], m[10]};
            glUniformMatrix3fv(locFrame, 1, GL_FALSE, linear);
          }
        };

        // Helper: per-draw culling from mesh winding/solidity.
        auto applyCull = [&](const GpuMesh &g, const x3d::runtime::Mat4 &model) {
          // The front face is set for every draw: with solid FALSE the
          // shaders light a back face with its normal inverted (§12.2.3,
          // gl_FrontFacing), so the winding matters without culling too.
          glFrontFace(poc::frontFaceCCW(g.ccw, model) ? GL_CCW : GL_CW);
          if (g.solid) {
            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
          } else {
            glDisable(GL_CULL_FACE);
          }
        };

        // Track which program is currently bound so we only re-upload the shared
        // view/proj uniforms (and re-glUseProgram) when the path actually changes.
        GLuint boundProg = 0;
        ex::ViewportRegion currentRegion = region;
        ex::ViewportRegion currentClip = region;
        Mat4 proj = ex::projection(camera, region.aspect);

        // Per-program dispatch selector.
        //   unlit  — topology!=Triangles or !hasNormals OR model==Unlit.
        //   PHONG  — model == Phong (or Physical fallback if pbrProg unavailable).
        //   PBR    — model == Physical and pbrProg compiled.
        //   AUTHOR — it.shaderProgram.has_value() (overrides material model).

        // Draw one render item under the current GL/pass state. Factored out of the
        // loop so the opaque pass and the back-to-front BLEND pass share exactly
        // one code path; the only per-pass difference is GL_BLEND + depth-mask state
        // set by the caller around each pass.
        auto drawItem = [&](ex::RenderItemId id) {
          const ex::RenderItem &it = extractor.item(id);
          if (usesGeneratedCube(it, exclude)) return;
          const auto itemRegion = exclude || fixedRegion ? region
                                                         : ex::viewportRegion(it.viewport, w, h);
          if (itemRegion.empty()) return;
          // §36.4.3: a LayoutLayer's content is drawn only inside its rectangle.
          const auto itemClip = exclude || fixedRegion ? itemRegion
                                                       : ex::clipRegion(it.clip, w, h);
          if (currentRegion != itemRegion || currentClip != itemClip) {
            if (currentRegion != itemRegion) {
              proj = ex::projection(camera, itemRegion.aspect);
              boundProg = 0; // re-upload the projection even when the shader stays the same.
            }
            currentRegion = itemRegion;
            currentClip = itemClip;
            setRegion(currentRegion, currentClip);
          }
          auto mit = gpuMeshes.find(it.geometry);
          if (mit == gpuMeshes.end()) return;
          auto skinIt = gpuSkins.find(id);
          const GpuMesh &g = skinIt == gpuSkins.end() ? mit->second : skinIt->second.mesh;
          const ex::MaterialDesc &mat = it.material;
          // §11.4.1: the extractor carries world planes; the shaders
          // and the vocabulary's `clipPlane` uniform take them in eye space.
          const int numClips = static_cast<int>(it.clipPlanes.size);
          std::array<float, 4 * ex::ClipPlaneList::kMaxClipPlanes> clipEye{};
          for (int ci = 0; ci < numClips; ++ci) {
            const SFVec4f q = x3d::runtime::transformPlane(view, it.clipPlanes.items[ci].planeWorld);
            clipEye[4 * ci] = q.x; clipEye[4 * ci + 1] = q.y;
            clipEye[4 * ci + 2] = q.z; clipEye[4 * ci + 3] = q.w;
          }
          // FillProperties covers polygonal areas. With neither component enabled,
          // issue no draw so neither color nor depth is written, including on the
          // author-shader path.
          if (g.topology == ex::Topology::Triangles &&
              !mat.fill.filled && !mat.fill.hatched) return;
          SFColorRGBA c = mat.toRGBA();
          if (g.topology != ex::Topology::Triangles && !g.hasNormals)
            c = mat.unlitGeometryRGBA();

          // Determine which shader path to take.
          const bool forceUnlit = !g.hasNormals
                                   || (mat.model == ex::MaterialModel::Unlit);
          const bool hasAuthor = it.shaderProgram.has_value();
          const bool wantPbr   = !forceUnlit && !hasAuthor
                                  && (mat.model == ex::MaterialModel::Physical)
                                  && pbrProg;
          const bool wantPhong = !forceUnlit && !hasAuthor && !wantPbr && phongProg;
          const auto uploadPointSize = [&](GLuint program) {
            const bool isPoint = g.topology == ex::Topology::Points;
            glUniform1i(glGetUniformLocation(program, "uIsPoint"), isPoint);
            if (!isPoint) return;
            const auto set1 = [&](const char *name, float value) {
              const GLint loc = glGetUniformLocation(program, name);
              if (loc >= 0) glUniform1f(loc, value);
            };
            set1("uPointSizeScale", mat.point.pointSizeScaleFactor);
            set1("uPointSizeMin", mat.point.pointSizeMinValue);
            set1("uPointSizeMax", mat.point.pointSizeMaxValue);
            const GLint loc = glGetUniformLocation(program, "uPointAttenuation");
            if (loc >= 0)
              glUniform3f(loc, mat.point.attenuation.x, mat.point.attenuation.y,
                          mat.point.attenuation.z);
          };

          // Every path below binds its own program; with the unlit program
          // missing, the unlit path would draw with whatever was bound last.
          if ((forceUnlit || (!wantPbr && !wantPhong && !hasAuthor)) && !unlitProg) return;

          // Unlit — normal-less geometry / UnlitMaterial.
          if ((forceUnlit || (!wantPbr && !wantPhong && !hasAuthor)) && unlitProg) {
            if (boundProg != unlitProg) {
              glUseProgram(unlitProg);
              glUniformMatrix4fv(uUnlitView, 1, GL_FALSE, view.m.data());
              glUniformMatrix4fv(uUnlitProj, 1, GL_FALSE, proj.m.data());
              boundProg = unlitProg;
            }
            glUniformMatrix4fv(uUnlitModel, 1, GL_FALSE, it.worldTransform.m.data());
            uploadFog(it, uUnlitFogColor, uUnlitFogType, uUnlitFogRange, uUnlitFogFrame);
            glUniform4f(uUnlitBaseColor, c.r, c.g, c.b, c.a);
            glUniform1i(uUnlitHasColors, vertexColorMode(g));
            if (uUnlitAlphaMode >= 0) glUniform1i(uUnlitAlphaMode, static_cast<int>(mat.alphaMode));
            if (uUnlitAlphaCutoff >= 0) glUniform1f(uUnlitAlphaCutoff, mat.alphaCutoff);
            uploadPointSize(unlitProg);
            // A textured Appearance with no Material is Unlit with the image on the
            // Emissive slot (§12.2.5); also covers UnlitMaterial.emissiveTexture and
            // any Diffuse/BaseColor texture that lands on the unlit path. srgb=false:
            // raw passthrough to match unlit's no-gamma direct color output.
            if ((g.hasTexcoords || mat.point.sprite) && !g.isGlyphMesh) {
              GLuint ut = resolveTexRef(
                  findTexSlot(mat, {ex::TextureRef::Slot::Emissive,
                                    ex::TextureRef::Slot::BaseColor,
                                    ex::TextureRef::Slot::Diffuse}),
                  texCache, assetResolver, /*srgb=*/false, &movieState);
              bindTex(0, uUnlitTexture, uUnlitHasTexture, ut);
            } else {
              bindTex(0, uUnlitTexture, uUnlitHasTexture, 0);
            }
            uploadTexGen(unlitProg, it,
                         {g.isGlyphMesh ? nullptr
                                        : findTexSlot(mat, {ex::TextureRef::Slot::Emissive,
                                                            ex::TextureRef::Slot::BaseColor,
                                                            ex::TextureRef::Slot::Diffuse}),
                          nullptr, nullptr, nullptr, nullptr});
            uploadStages(unlitProg, it, g, /*srgb=*/false);
            // §11.2.3: solid culls an unlit face as it does a lit one; lines and
            // points have no back.
            if (g.topology == ex::Topology::Triangles)
              applyCull(g, it.worldTransform);
            else
              glDisable(GL_CULL_FACE);

          // Phong (Blinn-Phong + textures + normal-map).
          } else if (wantPhong) {
            if (boundProg != phongProg) {
              glUseProgram(phongProg);
              glUniformMatrix4fv(uView, 1, GL_FALSE, view.m.data());
              glUniformMatrix4fv(uProj, 1, GL_FALSE, proj.m.data());
              uploadLights(phongProg, uNumLights, uLightDirEye, uLightColor, uLightAmbient);
              boundProg = phongProg;
            }
            // Per-path model + eye-space normal matrix.
            glUniformMatrix4fv(uModel, 1, GL_FALSE, it.worldTransform.m.data());
            uploadFog(it, uFogColor, uFogType, uFogRange, uFogFrame);
            uploadLightScope(phongProg, it);
            uploadEnvironment(phongProg, it);
            std::array<float, 9> nrm = poc::normalMatrix3(view, it.worldTransform);
            glUniformMatrix3fv(uNormalMat, 1, GL_FALSE, nrm.data());
            uploadPointSize(phongProg);

            // Material: diffuse(rgb)+alpha, emissive, ambient.
            glUniform4f(uDiffuse, c.r, c.g, c.b, c.a);
            glUniform3f(uEmissive, mat.emissive.r, mat.emissive.g, mat.emissive.b);
            const float ai = mat.phong.ambientIntensity;
            // §17: ambientParameter = ambientIntensity × diffuseParameter; the
            // shader multiplies by the textured/vertex-coloured base itself.
            glUniform3f(uAmbientColor, ai, ai, ai);
            glUniform1i(uHasColors, vertexColorMode(g));
            // §18.4.8 TextureCoordinateGenerator (texgen.glsl).
            if (g.isGlyphMesh)
              uploadTexGen(phongProg, it, {});
            else
              uploadTexGen(phongProg, it,
                           {findTexSlot(mat, {ex::TextureRef::Slot::Diffuse,
                                              ex::TextureRef::Slot::BaseColor}),
                            findTexSlot(mat, {ex::TextureRef::Slot::Normal}),
                            findTexSlot(mat, {ex::TextureRef::Slot::Emissive}),
                            findTexSlot(mat, {ex::TextureRef::Slot::Specular}),
                            findTexSlot(mat, {ex::TextureRef::Slot::Occlusion}),
                            findTexSlot(mat, {ex::TextureRef::Slot::Ambient}),
                            findTexSlot(mat, {ex::TextureRef::Slot::Shininess})});
            glUniform1f(uOcclusionStrength, mat.phong.occlusionStrength);

            // Blinn-Phong specular + alpha-mask.
            glUniform3f(uSpecular, mat.phong.specular.r, mat.phong.specular.g,
                        mat.phong.specular.b);
            glUniform1f(uShininess, mat.phong.shininess);
            glUniform1i(uAlphaMode, static_cast<int>(mat.alphaMode));
            glUniform1f(uAlphaCutoff, mat.alphaCutoff);
            // ADR-0027: Phong shades in display space — no sRGB output encode.
            if (uGammaOutput >= 0) glUniform1i(uGammaOutput, 0);
            // Normal scale.
            if (uNormalScale >= 0) glUniform1f(uNormalScale, mat.normalScale);

            if (g.isGlyphMesh && glyphAtlasTex) {
              // texcoords index the font coverage atlas; bind it on unit 0
              // and flag the shader to read .r as alpha-tested glyph coverage with
              // the material color. No material texture slots apply to glyph meshes.
              bindTex(0, uTexture, uHasTexture, glyphAtlasTex);
              if (uGlyphAtlas >= 0) glUniform1i(uGlyphAtlas, 1);
              bindTex(1, uNormalTex,   uHasNormalTex,   0);
              bindTex(2, uEmissiveTex, uHasEmissiveTex, 0);
              bindTex(3, uSpecularTex, uHasSpecularTex, 0);
              bindTex(4, uOcclusionTex, uHasOcclusionTex, 0);
              bindAmbientShininess(0, 0);
            } else if (g.hasTexcoords || mat.point.sprite) {
              if (uGlyphAtlas >= 0) glUniform1i(uGlyphAtlas, 0);
              // Unit 0: diffuse/base color — display space for Phong (ADR-0027):
              // uploaded as GL_RGBA so the driver does not decode it.
              GLuint t0 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Diffuse,
                                                           ex::TextureRef::Slot::BaseColor}),
                                        texCache, assetResolver, /*srgb=*/false, &movieState);
              bindTex(0, uTexture, uHasTexture, t0);
              // Unit 1: normal map (linear — data texture, no sRGB decode).
              GLuint t1 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Normal}),
                                        texCache, assetResolver, /*srgb=*/false);
              bindTex(1, uNormalTex, uHasNormalTex, t1);
              // Unit 2: emissive texture (display space for Phong).
              GLuint t2 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Emissive}),
                                        texCache, assetResolver, /*srgb=*/false, &movieState);
              bindTex(2, uEmissiveTex, uHasEmissiveTex, t2);
              // Unit 3: specular texture (display space for Phong).
              GLuint t3 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Specular}),
                                        texCache, assetResolver, /*srgb=*/false);
              bindTex(3, uSpecularTex, uHasSpecularTex, t3);
              // Occlusion, ambient and shininess: data, as authored.
              bindTex(4, uOcclusionTex, uHasOcclusionTex,
                      resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Occlusion}), texCache,
                                    assetResolver, /*srgb=*/false));
              bindAmbientShininess(
                  resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Ambient}), texCache,
                                assetResolver, /*srgb=*/false),
                  resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Shininess}), texCache,
                                assetResolver, /*srgb=*/false));
            } else {
              if (uGlyphAtlas >= 0) glUniform1i(uGlyphAtlas, 0);
              bindTex(0, uTexture,     uHasTexture,     0);
              bindTex(1, uNormalTex,   uHasNormalTex,   0);
              bindTex(2, uEmissiveTex, uHasEmissiveTex, 0);
              bindTex(3, uSpecularTex, uHasSpecularTex, 0);
              bindTex(4, uOcclusionTex, uHasOcclusionTex, 0);
              bindAmbientShininess(0, 0);
            }
            uploadStages(phongProg, it, g, /*srgb=*/false);
            applyCull(g, it.worldTransform);

          // PBR: an analytic metallic-roughness BRDF, plus image-based light
          // from EnvironmentLights (env.glsl).
          } else if (wantPbr) {
            if (boundProg != pbrProg) {
              glUseProgram(pbrProg);
              glUniformMatrix4fv(uPbrView, 1, GL_FALSE, view.m.data());
              glUniformMatrix4fv(uPbrProj, 1, GL_FALSE, proj.m.data());
              uploadLights(pbrProg, uPbrNumLights, uPbrLightDirEye, uPbrLightColor, uPbrLightAmbient);
              boundProg = pbrProg;
            }
            glUniformMatrix4fv(uPbrModel, 1, GL_FALSE, it.worldTransform.m.data());
            uploadFog(it, uPbrFogColor, uPbrFogType, uPbrFogRange, uPbrFogFrame);
            uploadLightScope(pbrProg, it);
            uploadEnvironment(pbrProg, it);
            std::array<float, 9> nrm = poc::normalMatrix3(view, it.worldTransform);
            glUniformMatrix3fv(uPbrNormalMat, 1, GL_FALSE, nrm.data());
            uploadPointSize(pbrProg);

            // PBR material params.
            const auto &ph = mat.physical;
            if (uPbrBaseColor >= 0)
              glUniform4f(uPbrBaseColor, ph.baseColor.r, ph.baseColor.g,
                          ph.baseColor.b, 1.0f - mat.transparency);
            if (uPbrMetallic  >= 0) glUniform1f(uPbrMetallic,  ph.metallic);
            if (uPbrRoughness >= 0) glUniform1f(uPbrRoughness, ph.roughness);
            if (uPbrEmissive  >= 0)
              glUniform3f(uPbrEmissive,
                          mat.emissive.r, mat.emissive.g, mat.emissive.b);
            if (uPbrAlphaMode   >= 0) glUniform1i(uPbrAlphaMode, static_cast<int>(mat.alphaMode));
            if (uPbrAlphaCutoff >= 0) glUniform1f(uPbrAlphaCutoff, mat.alphaCutoff);
            if (uPbrHasColors   >= 0) glUniform1i(uPbrHasColors, vertexColorMode(g));
            uploadTexGen(pbrProg, it,
                         {findTexSlot(mat, {ex::TextureRef::Slot::BaseColor}),
                          findTexSlot(mat, {ex::TextureRef::Slot::Normal}),
                          findTexSlot(mat, {ex::TextureRef::Slot::Emissive}),
                          findTexSlot(mat, {ex::TextureRef::Slot::MetallicRoughness}),
                          findTexSlot(mat, {ex::TextureRef::Slot::Occlusion})});
            if (uPbrNormalScale >= 0) glUniform1f(uPbrNormalScale, mat.normalScale);
            if (uPbrOcclusionStrength >= 0)
              glUniform1f(uPbrOcclusionStrength, ph.occlusionStrength);

            // UsdPreviewSurface fidelity defaults (host contract — see uUsdIor
            // comment above). X3D PhysicalMaterial carries none of these, so we
            // always bind the spec fallbacks: metallic workflow, ior=1.5 (->
            // dielectric F0=0.04, matching pbr.frag's hardcoded 0.04), no
            // clearcoat, opacityMode "transparent" (matches pbr.frag's plain
            // alpha-out behavior). No-ops on pbr.frag (locations are -1).
            if (uUsdUseSpecularWorkflow >= 0) glUniform1i(uUsdUseSpecularWorkflow, 0);
            if (uUsdSpecularColor       >= 0) glUniform3f(uUsdSpecularColor, 0.0f, 0.0f, 0.0f);
            if (uUsdIor                 >= 0) glUniform1f(uUsdIor, 1.5f);
            if (uUsdClearcoat           >= 0) glUniform1f(uUsdClearcoat, 0.0f);
            if (uUsdClearcoatRoughness  >= 0) glUniform1f(uUsdClearcoatRoughness, 0.01f);
            if (uUsdOpacityMode         >= 0) glUniform1i(uUsdOpacityMode, 0);
            if (uUsdOpacityThreshold    >= 0) glUniform1f(uUsdOpacityThreshold, mat.alphaCutoff);

            if (g.hasTexcoords || mat.point.sprite) {
              // Unit 0: base color (sRGB; uploaded as GL_SRGB8_ALPHA8 so the
              // driver linearises on sample; pbr.frag reads the linearised value
              // directly — no double-decode).
              GLuint t0 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::BaseColor}),
                                        texCache, assetResolver, /*srgb=*/true, &movieState);
              bindTex(0, uPbrBaseColorTex, uPbrHasBaseColorTex, t0);
              // Unit 1: normal map (linear — data texture, no sRGB decode).
              GLuint t1 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Normal}),
                                        texCache, assetResolver, /*srgb=*/false);
              bindTex(1, uPbrNormalTex, uPbrHasNormalTex, t1);
              // Unit 2: emissive (sRGB).
              GLuint t2 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Emissive}),
                                        texCache, assetResolver, /*srgb=*/true, &movieState);
              bindTex(2, uPbrEmissiveTex, uPbrHasEmissiveTex, t2);
              // Unit 3: ORM metallic-roughness (linear — no sRGB decode).
              GLuint t3 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::MetallicRoughness}),
                                        texCache, assetResolver, /*srgb=*/false);
              bindTex(3, uPbrMRTex, uPbrHasMRTex, t3);
              // Unit 4: occlusion (linear).
              GLuint t4 = resolveTexRef(findTexSlot(mat, {ex::TextureRef::Slot::Occlusion}),
                                        texCache, assetResolver, /*srgb=*/false);
              bindTex(4, uPbrOcclusionTex, uPbrHasOcclusionTex, t4);
            } else {
              bindTex(0, uPbrBaseColorTex,   uPbrHasBaseColorTex,   0);
              bindTex(1, uPbrNormalTex,      uPbrHasNormalTex,      0);
              bindTex(2, uPbrEmissiveTex,    uPbrHasEmissiveTex,    0);
              bindTex(3, uPbrMRTex,          uPbrHasMRTex,          0);
              bindTex(4, uPbrOcclusionTex,   uPbrHasOcclusionTex,   0);
            }
            uploadStages(pbrProg, it, g, /*srgb=*/true);
            applyCull(g, it.worldTransform);

          // Author shader (ComposedShader/ProgramShader via
          // ShaderBindingPlan). The SDK selects each Appearance's shader
          // (§31.2.2.3) against makeGlShaderValidator, so a program reaching here
          // compiled in this context; an invalid one was skipped for the next
          // shader or the material. A 0 entry in authorProgCache (a link that
          // still failed) skips the draw.
          } else if (hasAuthor) {
            // Build a cache key from the combined stage sources.
            std::string cacheKey;
            for (const auto &stage : it.shaderProgram->stages)
              cacheKey += std::to_string(static_cast<int>(stage.stage)) + ':' +
                          stage.source + "\n---\n";

            auto ait = authorProgCache.find(cacheKey);
            if (ait == authorProgCache.end()) {
              std::string error;
              const GLuint linked = linkAuthorProgram(*it.shaderProgram, error);
              if (!linked)
                std::fprintf(stderr, "[poc] author program link failed:\n%s\n", error.c_str());
              ait = authorProgCache.emplace(cacheKey, linked).first;
            }

            GLuint ap = ait->second;
            if (!ap) {
              // Author shader failed to link; draw nothing for this item.
              return;
            }

            if (boundProg != ap) {
              glUseProgram(ap);
              boundProg = ap;
            }

            // Collect declared uniforms via glGetActiveUniform + buildBindingPlan.
            GLint numUniforms = 0;
            glGetProgramiv(ap, GL_ACTIVE_UNIFORMS, &numUniforms);
            std::vector<std::pair<std::string, int>> declaredUniforms;
            std::unordered_map<int, GLenum> uniformTypes; // by location
            for (GLint ui = 0; ui < numUniforms; ++ui) {
              char nameBuf[256] = {};
              GLsizei len = 0; GLint usize = 0; GLenum utype = 0;
              glGetActiveUniform(ap, static_cast<GLuint>(ui), sizeof(nameBuf),
                                 &len, &usize, &utype, nameBuf);
              int loc = glGetUniformLocation(ap, nameBuf);
              if (loc >= 0) {
                declaredUniforms.emplace_back(std::string(nameBuf), loc);
                uniformTypes[loc] = utype;
              }
            }

            ex::ShaderBindingPlan plan = ex::buildBindingPlan(
                declaredUniforms, *it.shaderProgram);

            // Log diagnostics (once, on first use — keyed by ap).
            static std::unordered_map<GLuint, bool> diagLogged;
            if (!diagLogged[ap]) {
              diagLogged[ap] = true;
              for (const std::string &d : plan.diagnostics)
                std::fprintf(stderr, "[poc] author-shader diag: %s\n", d.c_str());
            }

            // Texture units for author sampler fields: the material and
            // multitexture units, which every built-in draw rebinds.
            static constexpr std::array<int, 9> kAuthorUnits{0, 1, 2, 3, 4, 8, 9, 10, 11};
            int authorUnit = 0;
            Mat4 viewModel = view * it.worldTransform;
            std::array<float, 9> nrm = poc::normalMatrix3(view, it.worldTransform);
            // §17.2.1.2: the light uniforms hold the lights in scope of this shape.
            float scopedDir[kMaxLights * 3] = {0};
            float scopedCol[kMaxLights * 3] = {0};
            int scopedCount = 0;
            for (int i = 0; i < numLights && i < kMaxLights; ++i) {
              if (!lightSlotInScope(i, it)) continue;
              std::copy(lightDir + i * 3, lightDir + i * 3 + 3, scopedDir + scopedCount * 3);
              std::copy(lightCol + i * 3, lightCol + i * 3 + 3, scopedCol + scopedCount * 3);
              ++scopedCount;
            }
            for (const auto &e : plan.entries) {
              if (e.unrecognized) continue; // already diagnosed above
              const int loc = e.location;
              using S = ex::vocab::UniformSource;
              switch (e.source) {
                case S::ModelViewMatrix: {
                  Mat4 mv = viewModel;
                  glUniformMatrix4fv(loc, 1, GL_FALSE, mv.m.data()); break; }
                case S::ProjectionMatrix:
                  glUniformMatrix4fv(loc, 1, GL_FALSE, proj.m.data()); break;
                case S::NormalMatrix:
                  glUniformMatrix3fv(loc, 1, GL_FALSE, nrm.data()); break;
                case S::ModelMatrix:
                  glUniformMatrix4fv(loc, 1, GL_FALSE,
                                     it.worldTransform.m.data()); break;
                case S::ViewMatrix:
                  glUniformMatrix4fv(loc, 1, GL_FALSE, view.m.data()); break;
                case S::NumLights:
                  glUniform1i(loc, scopedCount); break;
                case S::LightDirection:
                  if (scopedCount > 0) glUniform3fv(loc, scopedCount, scopedDir);
                  break;
                case S::LightColor:
                  if (scopedCount > 0) glUniform3fv(loc, scopedCount, scopedCol);
                  break;
                case S::DiffuseColor:
                  glUniform3f(loc, mat.phong.diffuse.r, mat.phong.diffuse.g,
                               mat.phong.diffuse.b); break;
                case S::EmissiveColor:
                  glUniform3f(loc, mat.emissive.r, mat.emissive.g,
                               mat.emissive.b); break;
                case S::BaseColor:
                  glUniform3f(loc, mat.physical.baseColor.r,
                               mat.physical.baseColor.g,
                               mat.physical.baseColor.b); break;
                case S::Metallic:
                  glUniform1f(loc, mat.physical.metallic); break;
                case S::Roughness:
                  glUniform1f(loc, mat.physical.roughness); break;
                case S::Shininess:
                  glUniform1f(loc, mat.phong.shininess); break;
                case S::AmbientIntensity:
                  glUniform1f(loc, mat.phong.ambientIntensity); break;
                case S::Transparency:
                  glUniform1f(loc, mat.transparency); break;
                case S::AlphaMode:
                  glUniform1i(loc, static_cast<int>(mat.alphaMode)); break;
                case S::AlphaCutoff:
                  glUniform1f(loc, mat.alphaCutoff); break;
                case S::NumClipPlanes:
                  glUniform1i(loc, numClips); break;
                case S::ClipPlane:
                  if (numClips > 0) glUniform4fv(loc, numClips, clipEye.data());
                  break;
                default: break; // Environment lighting uniforms remain unbound.
              }
              // Author <field> values.
              if (e.isAuthorField) {
                for (const auto &f : it.shaderProgram->fields) {
                  if (f.name != e.declaredName) continue;
                  if (!f.textures.empty()) {
                    // Annex I Table I.2: an X3DTexture2DNode binds to sampler2D,
                    // an X3DTexture3DNode to sampler3D and an
                    // X3DEnvironmentTextureNode to samplerCube; SFNode gives one
                    // sampler, MFNode an array. One texture unit each
                    // (sRGB-decoded, like the CPU host), white while a texture
                    // is unresolved or of another kind than the sampler. Units
                    // left over are skipped.
                    const auto ut = uniformTypes.find(loc);
                    const GLenum samplerType = ut == uniformTypes.end() ? GL_SAMPLER_2D : ut->second;
                    std::vector<GLint> units;
                    for (const auto &ref : f.textures) {
                      if (authorUnit >= static_cast<int>(kAuthorUnits.size())) break;
                      const int unit = kAuthorUnits[authorUnit++];
                      glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
                      if (samplerType == GL_SAMPLER_CUBE) {
                        GLuint layers = 0;
                        if (ref.source == ex::TextureRef::Source::Cube)
                          layers = ref.generatedCube.node
                                       ? generatedCubeTex(ref.generatedCube.node)
                                       : resolveCubeTex(ref, texCache, assetResolver,
                                                        /*srgb=*/true);
                        const GLuint tex = cubeMaps.fromLayers(
                            layers, ref.generatedCube.node != nullptr, frameNo);
                        glBindTexture(GL_TEXTURE_CUBE_MAP, tex ? tex : cubeMaps.white());
                      } else if (samplerType == GL_SAMPLER_3D) {
                        const GLuint tex =
                            ref.source == ex::TextureRef::Source::Tex3D
                                ? resolveVolumeTex(ref, texCache, /*srgb=*/true) : 0;
                        if (tex) bindVolumeTex(tex, ref, unit);
                        else glBindTexture(GL_TEXTURE_3D, whiteVolumeTex());
                      } else {
                        const GLuint tex =
                            ref.source == ex::TextureRef::Source::Cube ||
                                    ref.source == ex::TextureRef::Source::Tex3D
                                ? 0
                                : resolveTexRef(&ref, texCache, assetResolver,
                                                /*srgb=*/true, &movieState);
                        glBindTexture(GL_TEXTURE_2D, tex ? tex : whiteTex);
                      }
                      units.push_back(unit);
                    }
                    glActiveTexture(GL_TEXTURE0);
                    if (!units.empty())
                      glUniform1iv(loc, static_cast<GLsizei>(units.size()), units.data());
                    break;
                  }
                  if (!f.elements.empty()) {
                    uploadAuthorArray(loc, f.elements);
                    break;
                  }
                  // Every SF value the descriptor carries.
                  std::visit([&](const auto &x) {
                    using T = std::decay_t<decltype(x)>;
                    if constexpr (std::is_same_v<T, float>) glUniform1f(loc, x);
                    else if constexpr (std::is_same_v<T, int>) glUniform1i(loc, x);
                    else if constexpr (std::is_same_v<T, bool>) glUniform1i(loc, x ? 1 : 0);
                    else if constexpr (std::is_same_v<T, SFColor>) glUniform3f(loc, x.r, x.g, x.b);
                    else if constexpr (std::is_same_v<T, SFColorRGBA>) glUniform4f(loc, x.r, x.g, x.b, x.a);
                    else if constexpr (std::is_same_v<T, SFVec2f>) glUniform2f(loc, x.x, x.y);
                    else if constexpr (std::is_same_v<T, SFVec3f>) glUniform3f(loc, x.x, x.y, x.z);
                    else if constexpr (std::is_same_v<T, SFVec4f>) glUniform4f(loc, x.x, x.y, x.z, x.w);
                    else if constexpr (std::is_same_v<T, SFMatrix3f>) glUniformMatrix3fv(loc, 1, GL_TRUE, &x.matrix[0][0]);
                    else if constexpr (std::is_same_v<T, SFMatrix4f>) glUniformMatrix4fv(loc, 1, GL_TRUE, &x.matrix[0][0]);
                  }, f.value.value);
                  break;
                }
              }
            }
            applyCull(g, it.worldTransform);
          }

          // The built-in fragment programs share the same FillProperties uniform
          // contract. Always upload per draw: adjacent items can use different
          // appearances while sharing a program. Lines and points stay filled.
          if (boundProg != 0 &&
              (boundProg == unlitProg || boundProg == phongProg || boundProg == pbrProg)) {
            const int mode = g.topology == ex::Topology::Triangles
                ? (mat.fill.filled ? 1 : 0) | (mat.fill.hatched ? 2 : 0)
                : 1;
            glUniform1i(glGetUniformLocation(boundProg, "uFillMode"), mode);
            glUniform1i(glGetUniformLocation(boundProg, "uHatchStyle"), mat.fill.hatchStyle);
            glUniform3f(glGetUniformLocation(boundProg, "uHatchColor"),
                        mat.fill.hatchColor.r, mat.fill.hatchColor.g,
                        mat.fill.hatchColor.b);
          }

          // §12.4.6: line width applies on both lit and unlit paths.
          const float lineWidth = g.topology == ex::Topology::Lines &&
                                          mat.line.applied &&
                                          mat.line.linewidthScaleFactor > 0.0f
                                      ? mat.line.linewidthScaleFactor : 1.0f;
          glLineWidth(lineWidth);
          // branch the draw-call primitive on topology.
          GLenum mode = (g.topology == ex::Topology::Lines)    ? GL_LINES
                        : (g.topology == ex::Topology::Points) ? GL_POINTS
                                                               : GL_TRIANGLES;
          // A program with a tessellation stage draws patches of the
          // primitive's vertex count.
          if (hasAuthor && hasTessellation(*it.shaderProgram)) {
            glPatchParameteri(GL_PATCH_VERTICES,
                              mode == GL_LINES ? 2 : mode == GL_POINTS ? 1 : 3);
            mode = GL_PATCHES;
          }
          GLint activeProgram = 0;
          glGetIntegerv(GL_CURRENT_PROGRAM, &activeProgram);
          GLint skinLoc = glGetUniformLocation(static_cast<GLuint>(activeProgram), "uSkinEnabled");
          if (skinLoc >= 0) {
            bool enabled = skinIt != gpuSkins.end() && !skinIt->second.cpuFallback;
            glUniform1i(skinLoc, enabled ? 1 : 0);
            // Active sampler types must not alias the same texture unit, even
            // when this draw takes the unskinned shader branch.
            glUniform1i(glGetUniformLocation(static_cast<GLuint>(activeProgram), "uInfluences"), 6);
            glUniform1i(glGetUniformLocation(static_cast<GLuint>(activeProgram), "uPalette"), 7);
            if (enabled) {
              glActiveTexture(GL_TEXTURE6);
              glBindTexture(GL_TEXTURE_BUFFER, skinIt->second.influences);
              glActiveTexture(GL_TEXTURE7);
              glBindTexture(GL_TEXTURE_BUFFER, skinIt->second.palette);
            }
          }
          // the built-in vertex shaders write gl_ClipDistance; an
          // author program receives the planes as `clipPlane`/`numClipPlanes`
          // and clips itself, so its clip distances stay disabled.
          const bool builtinProgram =
              activeProgram != 0 &&
              (static_cast<GLuint>(activeProgram) == unlitProg ||
               static_cast<GLuint>(activeProgram) == phongProg ||
               static_cast<GLuint>(activeProgram) == pbrProg);
          if (builtinProgram) {
            const GLuint prog = static_cast<GLuint>(activeProgram);
            glUniform1i(glGetUniformLocation(prog, "uNumClipPlanes"), numClips);
            if (numClips > 0)
              glUniform4fv(glGetUniformLocation(prog, "uClipPlane"), numClips, clipEye.data());
          }
          for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci) {
            if (builtinProgram && ci < numClips) glEnable(GL_CLIP_DISTANCE0 + ci);
            else glDisable(GL_CLIP_DISTANCE0 + ci);
          }
          glBindVertexArray(g.vao);
          glDrawElements(mode, g.indexCount, GL_UNSIGNED_INT, nullptr);
        };

        // Draw opaque and masked items first, then blended items back-to-front.
        // Blended items keep depth testing but disable depth writes.
        // Centroid sorting can produce artifacts for intersecting or concave meshes.
        std::vector<ex::RenderItemId> opaqueItems;
        std::vector<std::pair<float, ex::RenderItemId>> blendedItems; // (depthEye, id)
        std::vector<const ex::RenderItem *> splatItems; // X3D 4.1 GaussianSplats
        std::vector<std::pair<float, const ex::RenderItem *>> volumeItems; // §41 (eye z)
        for (ex::RenderItemId id : pass.items) {
          const ex::RenderItem &it = extractor.item(id);
          if (it.mesh->splats) {
            splatItems.push_back(&it);
            continue;
          }
          if (it.volume) {
            if (!it.volume->volumeStyleEnabled()) continue;
            volumeItems.emplace_back(
                view.transformPoint(it.worldTransform.transformPoint({0, 0, 0})).z, &it);
            continue;
          }
          auto mit = gpuMeshes.find(it.geometry);
          if (mit == gpuMeshes.end()) continue;
          const ex::MaterialDesc &mat = it.material;
          const bool blended = mat.blended(it.mesh && it.mesh->colorsHaveAlpha);
          if (!blended) {
            opaqueItems.push_back(id);
          } else {
            // World-space centroid -> eye space; sort key is its eye-space Z
            // (more negative = farther down -Z in eye space). Back-to-front means
            // farthest first => ascending Z (most negative first).
            SFVec3f wc = it.worldTransform.transformPoint(mit->second.localCentroid);
            SFVec3f ec = view.transformPoint(wc);
            blendedItems.emplace_back(ec.z, id);
          }
        }
        // Farthest (most negative eye Z) first.
        std::sort(blendedItems.begin(), blendedItems.end(),
                  [](const auto &a, const auto &b) { return a.first < b.first; });

        // opaque pass: depth writes on, blending off.
        glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
        for (ex::RenderItemId id : opaqueItems) drawItem(id);

        // blended pass: back-to-front, GL_BLEND on, depth-MASK off (test still on).
        if (!blendedItems.empty()) {
          glEnable(GL_BLEND);
          glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          glDepthMask(GL_FALSE);
          for (const auto &kv : blendedItems) drawItem(kv.second);
          glDepthMask(GL_TRUE);   // restore for the next frame's depth clear+opaque.
          glDisable(GL_BLEND);
        }

        // §41 volumes, back to front: each ray stops at the depth of the
        // geometry drawn so far (copied once into volumeDepthTex) and blends
        // over the frame without writing depth.
        if (!volumeItems.empty() && volumeProg) {
          std::sort(volumeItems.begin(), volumeItems.end(),
                    [](const auto &a, const auto &b) { return a.first < b.first; });
          setRegion(region);
          glActiveTexture(GL_TEXTURE0 + x3d::poc::VolumeGl::kMaxTextures);
          glBindTexture(GL_TEXTURE_2D, volumeDepthTex);
          glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, 0, 0, w, h, 0);
          const Mat4 volumeProj = ex::projection(camera, region.aspect);
          const Mat4 invViewProj = (volumeProj * view).inverse();
          glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
          glDisable(GL_CULL_FACE);
          glDisable(GL_DEPTH_TEST);
          for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci)
            glDisable(GL_CLIP_DISTANCE0 + ci);
          glEnable(GL_BLEND);
          glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          glDepthMask(GL_FALSE);
          glUseProgram(volumeProg);
          const GLuint vp = volumeProg;
          auto loc = [vp](const char *name) { return glGetUniformLocation(vp, name); };
          glUniform1i(loc("uSceneDepth"), x3d::poc::VolumeGl::kMaxTextures);
          glUniform4f(loc("uViewport"), static_cast<float>(region.x), static_cast<float>(region.y),
                      static_cast<float>(region.width), static_cast<float>(region.height));
          glUniformMatrix4fv(loc("uInvViewProj"), 1, GL_FALSE, invViewProj.m.data());
          glUniform1f(loc("uStepScale"), 1.0f);
          // Lights (world frame; the shader moves them into the volume's
          // frame): for each volume, the lights in its scope (§17.2.1.2) and
          // the headlight.
          auto uploadVolumeLights = [&](const ex::RenderItem &item) {
            std::vector<ex::LightDesc> lights;
            for (const ex::LightDesc &L : pass.lights)
              if (ex::lightApplies(L, item)) lights.push_back(L);
            if (pass.layer.headlight) {
              ex::LightDesc head;
              head.worldDirection = view.inverse().transformDirection({0, 0, -1});
              lights.push_back(head);
            }
            if (lights.size() > 8) lights.resize(8);
            glUniform1i(loc("uNumLights"), static_cast<int>(lights.size()));
            for (std::size_t i = 0; i < lights.size(); ++i) {
              const ex::LightDesc &L = lights[i];
              const std::string k = "[" + std::to_string(i) + "]";
              glUniform1i(loc(("uLType" + k).c_str()),
                          L.type == ex::LightDesc::Type::Directional ? 0
                          : L.type == ex::LightDesc::Type::Point     ? 1
                                                                     : 2);
              glUniform3f(loc(("uLColor" + k).c_str()), L.color.r, L.color.g, L.color.b);
              glUniform2f(loc(("uLIntensity" + k).c_str()), L.intensity, L.ambientIntensity);
              glUniform3f(loc(("uLDir" + k).c_str()), L.worldDirection.x, L.worldDirection.y,
                          L.worldDirection.z);
              glUniform3f(loc(("uLPos" + k).c_str()), L.worldLocation.x, L.worldLocation.y,
                          L.worldLocation.z);
              glUniform3f(loc(("uLAtten" + k).c_str()), L.attenuation.x, L.attenuation.y,
                          L.attenuation.z);
              glUniform3f(loc(("uLCone" + k).c_str()), L.radius, L.beamWidth, L.cutOffAngle);
            }
          };
          for (int t = 0; t < x3d::poc::VolumeGl::kMaxTextures; ++t)
            glUniform1i(loc(("uTex" + std::to_string(t)).c_str()), t);
          glBindVertexArray(volumeVao);
          for (const auto &[eyeZ, it] : volumeItems) {
            (void)eyeZ;
            GpuVolume *g = gpuVolumeFor(it->volume);
            if (!g) continue;
            const auto invWorld = it->worldTransform.tryInverse();
            if (!invWorld) continue;
            uploadVolumeLights(*it);
            const ex::VolumeDesc &d = *g->desc;
            const x3d::poc::VolumeGl &f = g->flat;
            for (int t = 0; t < x3d::poc::VolumeGl::kMaxTextures; ++t) {
              glActiveTexture(GL_TEXTURE0 + t);
              glBindTexture(GL_TEXTURE_3D,
                            t < static_cast<int>(g->textures.size()) ? g->textures[t] : 0);
              const std::array<int, 3> size =
                  t < static_cast<int>(g->sizes.size()) ? g->sizes[t] : std::array<int, 3>{0, 0, 0};
              glUniform3i(loc(("uTexSize[" + std::to_string(t) + "]").c_str()), size[0], size[1],
                          size[2]);
            }
            glUniformMatrix4fv(loc("uWorld"), 1, GL_FALSE, it->worldTransform.m.data());
            glUniformMatrix4fv(loc("uInvWorld"), 1, GL_FALSE, invWorld->m.data());
            glUniform1i(loc("uKind"), static_cast<int>(d.kind));
            glUniform3f(loc("uDims"), d.dimensions.x, d.dimensions.y, d.dimensions.z);
            glUniform1i(loc("uVoxels"), d.voxels);
            glUniform1i(loc("uVoxComponents"), static_cast<int>(g->voxelComponents));
            glUniform1i(loc("uGradients"), g->gradients);
            glUniform1i(loc("uSegIds"),
                        d.segmentIdentifiers < x3d::poc::VolumeGl::kMaxTextures ? d.segmentIdentifiers : -1);
            for (std::size_t e = 0; e < f.entries.size(); ++e) {
              const auto &en = f.entries[e];
              const std::string k = "[" + std::to_string(e) + "]";
              glUniform1i(loc(("uSKind" + k).c_str()), en.kind);
              glUniform4fv(loc(("uSP0" + k).c_str()), 1, en.p0.data());
              glUniform4fv(loc(("uSP1" + k).c_str()), 1, en.p1.data());
              glUniform4fv(loc(("uSP2" + k).c_str()), 1, en.p2.data());
              glUniform4fv(loc(("uSP3" + k).c_str()), 1, en.p3.data());
              glUniform4iv(loc(("uST" + k).c_str()), 1, en.tex.data());
              glUniform4iv(loc(("uSR" + k).c_str()), 1, en.range.data());
            }
            glUniform1i(loc("uNumChains"), static_cast<int>(f.chains.size()));
            for (std::size_t c = 0; c < f.chains.size(); ++c) {
              const std::string k = "[" + std::to_string(c) + "]";
              glUniform1i(loc(("uChainStart" + k).c_str()), f.chains[c][0]);
              glUniform1i(loc(("uChainCount" + k).c_str()), f.chains[c][1]);
            }
            glUniform1iv(loc("uSegEnabled"), x3d::poc::VolumeGl::kMaxChains, f.segmentEnabled.data());
            glUniform1i(loc("uNumIso"), static_cast<int>(f.iso.size()));
            if (!f.iso.empty()) {
              glUniform1fv(loc("uIso"), static_cast<GLsizei>(f.iso.size()), f.iso.data());
              glUniform1iv(loc("uIsoChain"), static_cast<GLsizei>(f.isoChain.size()), f.isoChain.data());
            }
            glUniform1f(loc("uSurfaceTolerance"), d.surfaceTolerance);
            glDrawArrays(GL_TRIANGLES, 0, 3);
          }
          for (int t = 0; t <= x3d::poc::VolumeGl::kMaxTextures; ++t) {
            glActiveTexture(GL_TEXTURE0 + t);
            glBindTexture(GL_TEXTURE_3D, 0);
            glBindTexture(GL_TEXTURE_2D, 0);
          }
          glActiveTexture(GL_TEXTURE0);
          glDepthMask(GL_TRUE);
          glDisable(GL_BLEND);
          glEnable(GL_DEPTH_TEST);
          glUseProgram(0);
        }

        // GaussianSplats last, back to front across all items: depth-tested,
        // no depth writes, alpha-blended (SplatProjection.hpp).
        if (!splatItems.empty() && splatProg) {
          // Splats project onto the pass's region (the layer viewport).
          setRegion(region);
          const Mat4 splatProj = ex::projection(camera, region.aspect);
          const auto splats =
              ex::projectSplats(splatItems, view, splatProj, region.width, region.height);
          std::vector<float> data;
          data.reserve(splats.size() * 12);
          for (const ex::ProjectedSplat &sp : splats)
            data.insert(data.end(), {sp.x, sp.y, sp.depth, sp.radius, sp.conicA, sp.conicB,
                                     sp.conicC, sp.linearColor ? 1.0f : 0.0f, sp.color.r,
                                     sp.color.g, sp.color.b, sp.color.a});
          glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
          glDisable(GL_CULL_FACE);
          for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci)
            glDisable(GL_CLIP_DISTANCE0 + ci);
          glEnable(GL_BLEND);
          glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
          glDepthMask(GL_FALSE);
          glUseProgram(splatProg);
          glUniform2f(glGetUniformLocation(splatProg, "uViewport"),
                      static_cast<float>(region.width), static_cast<float>(region.height));
          glBindBuffer(GL_ARRAY_BUFFER, splatInstances);
          glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(data.size() * sizeof(float)),
                       data.data(), GL_STREAM_DRAW);
          glBindBuffer(GL_ARRAY_BUFFER, 0);
          glBindVertexArray(splatVao);
          glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(splats.size()));
          glDepthMask(GL_TRUE);
          glDisable(GL_BLEND);
          glUseProgram(0);
        }

        glBindVertexArray(0);
        glDisable(GL_CULL_FACE); // leave a clean default for the next frame.
        for (int ci = 0; ci < static_cast<int>(ex::ClipPlaneList::kMaxClipPlanes); ++ci)
          glDisable(GL_CLIP_DISTANCE0 + ci); // background/ImGui draw unclipped.
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL); // keep ImGui/textured quads solid.
      }
    };

    // --animate advances time at a fixed dt so the capture is deterministic and
    // loop-seamless (independent of the software-GL frame rate under Xvfb). Start
    // at +dt (not 0): the bring-up tick(0.0) already consumed t=0, and delta()
    // enforces a strictly-increasing time per tick (as the interactive path gets
    // for free from glfwGetTime()).
    double now = options.animate ? static_cast<double>(animFrame + 1) / options.animFps
                         : glfwGetTime() - t0;
    const double frameClock = glfwGetTime();
    const double frameDt = options.animate ? (1.0 / static_cast<double>(options.animFps))
                                   : (frameClock - lastFrameClock);
    lastFrameClock = frameClock;
    // Use the previous frame's layers for input, then extract at the current size.
    input.feedPointerRays(passes, lastWidth, lastHeight);
    updateSurface();
    ctx.tick(now); // exactly one tick per frame (seam contract).

    // Call delta() exactly once per tick (the seam contract —
    // tick() clears the dirty set at its end, so delta() reads it once). Apply
    // the buckets to the GPU caches before drawing:
    //   * updatedGeometry: the GeomId.contentVersion changed, so the item
    //       references a new GeomId. Release the stale GeomId, acquire the new
    //       one (re-extract+re-upload via uploadMesh; glBufferData orphans the
    //       old buffer store implicitly under the new VBO).
    //   * updatedTransform: the per-path worldTransform changed — no GPU upload,
    //       the model uniform is re-read from extractor.item() at draw time, so
    //       nothing to do here beyond the (free) re-read in the draw loop.
    //   * added: a new placement — acquire its mesh, shadow its GeomId.
    //   * removed: a placement left — release its mesh, drop the shadow.
    ex::RenderDelta d = extractor.delta();
    std::erase_if(panoramaTextures, [](const auto &entry) {
      if (!entry.first.expired()) return false;
      for (const auto &[sampler, texture] : entry.second) glDeleteTextures(1, &texture);
      return true;
    });
    pruneGpuVolumes();
    // FontLibrary fonts that arrived (or changed) re-lay Text on the next
    // delta and rebake the atlas, whose glyph UVs that layout uses.
    if (loadFonts(fonts, extractor) && fonts.atlasRevision() != glyphAtlasRevision) uploadGlyphAtlas();

    for (ex::RenderItemId id : d.removed) {
      auto skin = gpuSkins.find(id);
      if (skin != gpuSkins.end()) { destroySkin(skin->second); gpuSkins.erase(skin); }
      auto sit = itemGeom.find(id);
      if (sit != itemGeom.end()) { releaseMesh(sit->second); itemGeom.erase(sit); }
    }
    for (ex::RenderItemId id : d.added) {
      const ex::RenderItem &it = extractor.item(id);
      acquireMesh(it);
      acquireSkin(id);
      itemGeom[id] = it.geometry;
    }
    for (ex::RenderItemId id : d.updatedGeometry) {
      const ex::RenderItem &it = extractor.item(id);
      auto sit = itemGeom.find(id);
      if (sit != itemGeom.end() && sit->second != it.geometry)
        releaseMesh(sit->second);  // drop the stale-contentVersion GeomId.
      acquireMesh(it);             // re-extract + re-upload under the new GeomId.
      auto skin = gpuSkins.find(id);
      if (skin != gpuSkins.end()) { destroySkin(skin->second); gpuSkins.erase(skin); }
      acquireSkin(id);
      itemGeom[id] = it.geometry;
    }
    for (ex::RenderItemId id : d.updatedSkinPose) {
      auto skin = gpuSkins.find(id);
      if (skin == gpuSkins.end()) continue;
      if (skin->second.cpuFallback) {
        GpuSkin next = uploadSkin(extractor.item(id), extractor.deformedMesh(id), true);
        destroySkin(skin->second);
        skin->second = next;
      } else {
        updateSkinPose(skin->second, extractor.item(id), ctx.geoProjection());
      }
    }
    // updatedTransform needs no GPU work: the model uniform is sourced from
    // extractor.item(id).worldTransform in the draw loop every frame.

    const int w = ctx.surface().width, h = ctx.surface().height;
    passes = render::planLayers(extractor, w, h, [&](ex::RenderItemId id) {
      return itemGeom.contains(id);
    });
    lastWidth = w;
    lastHeight = h;
    const bool layered = ctx.layerIndex().layerSet() != nullptr;
    if (boundsRevision != ctx.sceneTopologyRevision()) {
      boundsRevision = ctx.sceneTopologyRevision();
      sceneBounds = layered ? Aabb{} : extractor.sceneWorldBounds();
    }
    for (auto &pass : passes) {
      auto &camera = pass.layer.camera;
      if (layered) {
        render::applyClipDistances(pass, ctx, extractor);
      } else if (!sceneBounds.empty) {
        if (options.frontView || !ctx.boundViewpoint(nullptr)) {
          fitCamera(camera);
          if (options.frontView) camera.ortho = false;
        }
        ex::fitClipPlanes(camera, sceneBounds);
      }
    }

    // §40: the particles moved this tick; sprites face the first pass's camera.
    if (!passes.empty())
      for (auto &[id, skin] : gpuSkins)
        if (extractor.item(id).particles) {
          GpuSkin next = particleSkin(id, passes.front().layer.camera.viewMatrix);
          destroySkin(skin);
          skin = next;
        }

    // §18.4.7 RenderedTexture: draw each texture due this frame (nested ones
    // first), then §34.4.2 GeneratedCubeMapTexture: refresh every cube whose
    // update is not NONE (renderGeneratedCubes), then draw the frame.
    glEnable(GL_SCISSOR_TEST);
    renderRenderedTextures(renderView);
    renderGeneratedCubes(renderView);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.10f, 0.12f, 0.18f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_SCISSOR_TEST);
    for (const auto &pass : passes)
      renderView(pass, pass.layer.camera, pass.region, w, h, nullptr);
    glDisable(GL_SCISSOR_TEST);
    glViewport(0, 0, w, h);

    if (uiEnabled) {
      // F1 toggles the diagnostics panel (edge-triggered). F1 is not a nav key,
      // so polling it here never collides with the InputBridge key mapping.
      static bool f1Prev = false;
      const bool f1Now = glfwGetKey(win, GLFW_KEY_F1) == GLFW_PRESS;
      if (f1Now && !f1Prev) showDiagnostics = !showDiagnostics;
      f1Prev = f1Now;

      ImGui_ImplOpenGL3_NewFrame();
      ImGui_ImplGlfw_NewFrame();
      ImGui::NewFrame();

      if (showDiagnostics) {
        ImGui::SetNextWindowPos(ImVec2(12.0f, 12.0f), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(360.0f, 0.0f), ImGuiCond_FirstUseEver);
        if (ImGui::Begin("x3d-cpp PoC", &showDiagnostics,
                         ImGuiWindowFlags_AlwaysAutoResize)) {
          ImGui::TextUnformatted(scenePath.c_str());
          ImGui::Separator();
          ImGui::Text("frame %.2f ms (%.1f fps)", frameDt * 1000.0,
                      frameDt > 0.0 ? 1.0 / frameDt : 0.0);
          ImGui::Text("render items %zu", extractor.itemCount());
          ImGui::Text("gpu meshes %zu", gpuMeshes.size());
          ImGui::Text("textures %zu",
                      texCache.linear.byUrl.size() + texCache.linear.byInlineNode.size() +
                          texCache.srgb.byUrl.size() + texCache.srgb.byInlineNode.size());
          ImGui::Text("time %.3f", now);
          ImGui::Separator();
          ImGui::Checkbox("Wireframe", &wireframe);
          ImGui::Checkbox("ImGui demo", &showImGuiDemo);
          ImGui::Text("TAB cycles navigation mode");
          ImGui::Text("F1 toggles this panel");
        }
        ImGui::End();
      }
      if (showImGuiDemo) ImGui::ShowDemoWindow(&showImGuiDemo);

      ImGui::Render();
      ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

      // Hand this frame's capture intent to the input bridge so the camera/nav
      // and the overlay don't both consume the same mouse/keyboard event. The
      // callbacks fire in glfwPollEvents below (after this), so they see it.
      const ImGuiIO &io = ImGui::GetIO();
      input.setUiCapture(io.WantCaptureMouse, io.WantCaptureKeyboard);
    }

    // --animate: dump every frame as <dir>/frame_NNNN.ppm at the fixed dt, then
    // exit after duration*fps frames. The realtime GL loop (interpolators,
    // sequencers, ROUTEs) captured headlessly into a demo reel.
    if (options.animate) {
      int sw = 0, sh = 0;
      glfwGetFramebufferSize(win, &sw, &sh);
      char tail[24];
      std::snprintf(tail, sizeof tail, "/frame_%04d.ppm", animFrame + 1);
      writeFramebufferPPM(options.framesDir + tail, sw, sh);
      glfwSwapBuffers(win);
      glfwPollEvents();
      if (++animFrame >= animTotal) break;
      continue;
    }

    // --screenshot: render a few warm-up frames (so a Pending texture/atlas has
    // resolved on a later frame, contract A), capture the GL framebuffer via
    // glReadPixels, then exit. Captures the real driver output regardless of the
    // window system (a GPU swap chain under Xvfb is invisible to root readback).
    if (!options.screenshotPath.empty() && ++frameNo >= 3) {
      int sw = 0, sh = 0;
      glfwGetFramebufferSize(win, &sw, &sh);
      if (writeFramebufferPPM(options.screenshotPath, sw, sh))
        std::fprintf(stderr, "[poc] wrote screenshot %s (%dx%d)\n",
                     options.screenshotPath.c_str(), sw, sh);
      else
        std::fprintf(stderr, "[poc] screenshot write FAILED: %s\n",
                     options.screenshotPath.c_str());
      glfwSwapBuffers(win);
      break;
    }

    glfwSwapBuffers(win);
    glfwPollEvents();
  }

  // 6. Teardown.
  if (uiEnabled) {
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
  }
  for (auto &kv : gpuMeshes) {
    glDeleteVertexArrays(1, &kv.second.vao);
    glDeleteBuffers(1, &kv.second.vbo);
    glDeleteBuffers(1, &kv.second.ebo);
  }
  for (auto &kv : gpuSkins) destroySkin(kv.second);
  if (phongProg) glDeleteProgram(phongProg);
  if (unlitProg) glDeleteProgram(unlitProg);
  if (pbrProg)   glDeleteProgram(pbrProg);
  if (splatProg) glDeleteProgram(splatProg);
  if (volumeProg) glDeleteProgram(volumeProg);
  if (bgProg) glDeleteProgram(bgProg);
  glDeleteVertexArrays(1, &bgVao);
  glDeleteTextures(1, &transparentTex);
  for (const auto &[pixels, textures] : panoramaTextures)
    for (const auto &[sampler, texture] : textures) glDeleteTextures(1, &texture);
  for (auto &[key, g] : gpuVolumes)
    for (GLuint t : g.textures)
      if (t) glDeleteTextures(1, &t);
  if (volumeDepthTex) glDeleteTextures(1, &volumeDepthTex);
  if (volumeVao) glDeleteVertexArrays(1, &volumeVao);
  glDeleteVertexArrays(1, &splatVao);
  glDeleteBuffers(1, &splatQuad);
  glDeleteBuffers(1, &splatInstances);
  for (auto &kv : authorProgCache) if (kv.second) glDeleteProgram(kv.second);
  cubeMaps.release();
  glfwDestroyWindow(win);
  glfwTerminate();
  return 0;
}

} // namespace poc::detail
