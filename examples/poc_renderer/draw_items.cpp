#include "detail/FrameDetail.hpp"
#include "../UvFrame.hpp"

#include "../LayerRender.hpp"
#include "../LinePattern.hpp"
#include "ShaderBindingPlan.hpp"
#include "Texture3D.hpp"
#include "draw_math.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <string_view>
#include <type_traits>
#include <variant>

namespace poc::detail {

namespace {

using x3d::runtime::Mat4;
using namespace x3d::core;
using namespace x3d::nodes;

// The viewport region, then a scissor narrowed to `clip` (§36.4.3).
void setRegion(const ex::ViewportRegion &region, const ex::ViewportRegion &clip) {
  glViewport(region.x, region.y, region.width, region.height);
  const auto s = ex::intersect(region, clip);
  glScissor(s.x, s.y, s.width, s.height);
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

} // namespace

void DrawPrograms::initPhong(const std::string &shaderDir, GlyphAtlas &atlas,
                             const x3d::runtime::io::stbtt::StbttFontLibrary &fonts) {
  // Phong program
  GLuint vs = compileShader(GL_VERTEX_SHADER,
                            readTextFile(shaderDir + "/lit.vert"), "lit.vert");
  GLuint fs = compileShader(GL_FRAGMENT_SHADER,
                            readTextFile(shaderDir + "/lit.frag"), "lit.frag");
  phongProg = (vs && fs) ? linkProgram(vs, fs) : 0;
  if (vs) glDeleteShader(vs);
  if (fs) glDeleteShader(fs);
  if (!phongProg) {
    std::fprintf(stderr, "[poc] Phong shader program unavailable; clear-only mode\n");
  }
  uModel = phongProg ? glGetUniformLocation(phongProg, "uModel") : -1;
  uView = phongProg ? glGetUniformLocation(phongProg, "uView") : -1;
  uProj = phongProg ? glGetUniformLocation(phongProg, "uProjection") : -1;
  uNormalMat = phongProg ? glGetUniformLocation(phongProg, "uNormalMatrix") : -1;
  uDiffuse = phongProg ? glGetUniformLocation(phongProg, "uDiffuse") : -1;
  uEmissive = phongProg ? glGetUniformLocation(phongProg, "uEmissive") : -1;
  uAmbientColor = phongProg ? glGetUniformLocation(phongProg, "uAmbientColor") : -1;
  uHasColors = phongProg ? glGetUniformLocation(phongProg, "uHasColors") : -1;
  uNumLights = phongProg ? glGetUniformLocation(phongProg, "uNumLights") : -1;
  uLightDirEye = phongProg ? glGetUniformLocation(phongProg, "uLightDirEye") : -1;
  uLightColor = phongProg ? glGetUniformLocation(phongProg, "uLightColor") : -1;
  uLightAmbient = phongProg ? glGetUniformLocation(phongProg, "uLightAmbient") : -1;
  // Blinn-Phong specular + alpha-mask uniforms.
  uSpecular = phongProg ? glGetUniformLocation(phongProg, "uSpecular") : -1;
  uShininess = phongProg ? glGetUniformLocation(phongProg, "uShininess") : -1;
  uAlphaMode = phongProg ? glGetUniformLocation(phongProg, "uAlphaMode") : -1;
  uAlphaCutoff = phongProg ? glGetUniformLocation(phongProg, "uAlphaCutoff") : -1;
  // Material texture uniforms (diffuse/normal/emissive/specular).
  uHasTexture = phongProg ? glGetUniformLocation(phongProg, "uHasTexture") : -1;
  uTexture = phongProg ? glGetUniformLocation(phongProg, "uTexture") : -1;
  // when set, uTexture is the font coverage atlas (sample .r as alpha).
  uGlyphAtlas = phongProg ? glGetUniformLocation(phongProg, "uGlyphAtlas") : -1;

  atlas.upload(fonts);
  // extended texture slots.
  uHasNormalTex   = phongProg ? glGetUniformLocation(phongProg, "uHasNormalTex") : -1;
  uNormalTex      = phongProg ? glGetUniformLocation(phongProg, "uNormalTex") : -1;
  uNormalScale    = phongProg ? glGetUniformLocation(phongProg, "uNormalScale") : -1;
  uHasEmissiveTex = phongProg ? glGetUniformLocation(phongProg, "uHasEmissiveTex") : -1;
  uEmissiveTex    = phongProg ? glGetUniformLocation(phongProg, "uEmissiveTex") : -1;
  uHasSpecularTex = phongProg ? glGetUniformLocation(phongProg, "uHasSpecularTex") : -1;
  uSpecularTex    = phongProg ? glGetUniformLocation(phongProg, "uSpecularTex") : -1;
  // §17.2.2.3 Material occlusion (unit 4), ambient and shininess (kAmbientUnit, kShininessUnit) textures.
  uHasOcclusionTex = phongProg ? glGetUniformLocation(phongProg, "uHasOcclusionTex") : -1;
  uOcclusionTex    = phongProg ? glGetUniformLocation(phongProg, "uOcclusionTex") : -1;
  uOcclusionStrength = phongProg ? glGetUniformLocation(phongProg, "uOcclusionStrength") : -1;
  uHasAmbientTex   = phongProg ? glGetUniformLocation(phongProg, "uHasAmbientTex") : -1;
  uAmbientTex      = phongProg ? glGetUniformLocation(phongProg, "uAmbientTex") : -1;
  uHasShininessTex = phongProg ? glGetUniformLocation(phongProg, "uHasShininessTex") : -1;
  uShininessTex    = phongProg ? glGetUniformLocation(phongProg, "uShininessTex") : -1;
  // gamma toggle for Phong.
  uGammaOutput    = phongProg ? glGetUniformLocation(phongProg, "uGammaOutput") : -1;
  // Fog (§24.4.2): the bound Fog's colour/type/world-scaled visibilityRange.
  uFogColor       = phongProg ? glGetUniformLocation(phongProg, "uFogColor") : -1;
  uFogType        = phongProg ? glGetUniformLocation(phongProg, "uFogType") : -1;
  uFogRange       = phongProg ? glGetUniformLocation(phongProg, "uFogVisibilityRange") : -1;
  uFogFrame = phongProg ? glGetUniformLocation(phongProg, "uEyeToFogDistance") : -1;
}

void DrawPrograms::initUnlitAndPbr(const std::string &shaderDir, const RenderOptions &options,
                                  ShadowMaps &shadows) {
  // unlit program — lines/points/normal-less meshes
  GLuint uvs = compileShader(GL_VERTEX_SHADER,
                             readTextFile(shaderDir + "/unlit.vert"), "unlit.vert");
  GLuint ufs = compileShader(GL_FRAGMENT_SHADER,
                             readTextFile(shaderDir + "/unlit.frag"), "unlit.frag");
  unlitProg = (uvs && ufs) ? linkProgram(uvs, ufs) : 0;
  if (uvs) glDeleteShader(uvs);
  if (ufs) glDeleteShader(ufs);
  uUnlitModel = unlitProg ? glGetUniformLocation(unlitProg, "uModel") : -1;
  uUnlitView = unlitProg ? glGetUniformLocation(unlitProg, "uView") : -1;
  uUnlitProj = unlitProg ? glGetUniformLocation(unlitProg, "uProjection") : -1;
  uUnlitBaseColor = unlitProg ? glGetUniformLocation(unlitProg, "uBaseColor") : -1;
  uUnlitHasColors = unlitProg ? glGetUniformLocation(unlitProg, "uHasColors") : -1;
  uUnlitAlphaMode = unlitProg ? glGetUniformLocation(unlitProg, "uAlphaMode") : -1;
  uUnlitAlphaCutoff = unlitProg ? glGetUniformLocation(unlitProg, "uAlphaCutoff") : -1;
  uUnlitTexture = unlitProg ? glGetUniformLocation(unlitProg, "uTexture") : -1;
  uUnlitHasTexture = unlitProg ? glGetUniformLocation(unlitProg, "uHasTexture") : -1;
  // Fog (§24.4.2) for the unlit path.
  uUnlitFogColor = unlitProg ? glGetUniformLocation(unlitProg, "uFogColor") : -1;
  uUnlitFogType  = unlitProg ? glGetUniformLocation(unlitProg, "uFogType") : -1;
  uUnlitFogRange = unlitProg ? glGetUniformLocation(unlitProg, "uFogVisibilityRange") : -1;
  uUnlitFogFrame = unlitProg ? glGetUniformLocation(unlitProg, "uEyeToFogDistance") : -1;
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
  pbrProg = (pvs && pfs) ? linkProgram(pvs, pfs) : 0;
  if (pvs) glDeleteShader(pvs);
  if (pfs) glDeleteShader(pfs);
  if (!pbrProg) {
    std::fprintf(stderr, "[poc] PBR shader unavailable; PhysicalMaterial will "
                         "fall back to Phong\n");
  }

  shadows.init(shaderDir, phongProg, pbrProg);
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
  uPbrModel        = pbrProg ? glGetUniformLocation(pbrProg, "uModel") : -1;
  uPbrView         = pbrProg ? glGetUniformLocation(pbrProg, "uView") : -1;
  uPbrProj         = pbrProg ? glGetUniformLocation(pbrProg, "uProjection") : -1;
  uPbrNormalMat    = pbrProg ? glGetUniformLocation(pbrProg, "uNormalMatrix") : -1;
  uPbrBaseColor    = pbrProg ? glGetUniformLocation(pbrProg, "uBaseColor") : -1;
  uPbrMetallic     = pbrProg ? glGetUniformLocation(pbrProg, "uMetallic") : -1;
  uPbrRoughness    = pbrProg ? glGetUniformLocation(pbrProg, "uRoughness") : -1;
  uPbrEmissive     = pbrProg ? glGetUniformLocation(pbrProg, "uEmissive") : -1;
  uPbrAlphaMode    = pbrProg ? glGetUniformLocation(pbrProg, "uAlphaMode") : -1;
  uPbrAlphaCutoff  = pbrProg ? glGetUniformLocation(pbrProg, "uAlphaCutoff") : -1;
  uPbrNumLights    = pbrProg ? glGetUniformLocation(pbrProg, "uNumLights") : -1;
  uPbrLightDirEye  = pbrProg ? glGetUniformLocation(pbrProg, "uLightDirEye") : -1;
  uPbrLightColor   = pbrProg ? glGetUniformLocation(pbrProg, "uLightColor") : -1;
  uPbrLightAmbient = pbrProg ? glGetUniformLocation(pbrProg, "uLightAmbient") : -1;
  uPbrHasColors    = pbrProg ? glGetUniformLocation(pbrProg, "uHasColors") : -1;
  // Fog (§24.4.2) for the PBR path.
  uPbrFogColor     = pbrProg ? glGetUniformLocation(pbrProg, "uFogColor") : -1;
  uPbrFogType      = pbrProg ? glGetUniformLocation(pbrProg, "uFogType") : -1;
  uPbrFogRange     = pbrProg ? glGetUniformLocation(pbrProg, "uFogVisibilityRange") : -1;
  uPbrFogFrame = pbrProg ? glGetUniformLocation(pbrProg, "uEyeToFogDistance") : -1;
  // PBR texture slots (unit 0=baseColor, 1=normal, 2=emissive, 3=metallicRoughness, 4=occlusion).
  uPbrBaseColorTex = pbrProg ? glGetUniformLocation(pbrProg, "uBaseColorTex") : -1;
  uPbrNormalTex    = pbrProg ? glGetUniformLocation(pbrProg, "uNormalTex") : -1;
  uPbrEmissiveTex  = pbrProg ? glGetUniformLocation(pbrProg, "uEmissiveTex") : -1;
  uPbrMRTex        = pbrProg ? glGetUniformLocation(pbrProg, "uMetallicRoughnessTex") : -1;
  uPbrOcclusionTex = pbrProg ? glGetUniformLocation(pbrProg, "uOcclusionTex") : -1;
  uPbrHasBaseColorTex = pbrProg ? glGetUniformLocation(pbrProg, "uHasBaseColorTex") : -1;
  uPbrHasNormalTex    = pbrProg ? glGetUniformLocation(pbrProg, "uHasNormalTex") : -1;
  uPbrHasEmissiveTex  = pbrProg ? glGetUniformLocation(pbrProg, "uHasEmissiveTex") : -1;
  uPbrHasMRTex        = pbrProg ? glGetUniformLocation(pbrProg, "uHasMetallicRoughnessTex") : -1;
  uPbrHasOcclusionTex = pbrProg ? glGetUniformLocation(pbrProg, "uHasOcclusionTex") : -1;
  uPbrNormalScale     = pbrProg ? glGetUniformLocation(pbrProg, "uNormalScale") : -1;
  uPbrOcclusionStrength = pbrProg ? glGetUniformLocation(pbrProg, "uOcclusionStrength") : -1;
  // UsdPreviewSurface fidelity uniforms (swap-test seam host contract): pbr.frag
  // doesn't declare these, so the locations resolve to -1 there and every
  // glUniform* call below is a no-op guarded by `>= 0`. When the portable
  // usd_preview_surface.frag is active, binding these to the spec defaults is
  // what keeps it bit-parity with the native metallic-roughness path (an
  // unbound sampler/uniform on real GL defaults to 0, which would otherwise
  // e.g. turn uIor=0 into a mirror F0 of 1.0 — see uUsdIor default below).
  uUsdUseSpecularWorkflow = pbrProg ? glGetUniformLocation(pbrProg, "uUseSpecularWorkflow") : -1;
  uUsdSpecularColor       = pbrProg ? glGetUniformLocation(pbrProg, "uSpecularColor") : -1;
  uUsdIor                 = pbrProg ? glGetUniformLocation(pbrProg, "uIor") : -1;
  uUsdClearcoat           = pbrProg ? glGetUniformLocation(pbrProg, "uClearcoat") : -1;
  uUsdClearcoatRoughness  = pbrProg ? glGetUniformLocation(pbrProg, "uClearcoatRoughness") : -1;
  uUsdSpecularWeight      = pbrProg ? glGetUniformLocation(pbrProg, "uSpecularWeight") : -1;
  uUsdSpecularTint        = pbrProg ? glGetUniformLocation(pbrProg, "uSpecularTint") : -1;
  uUsdOpacityMode         = pbrProg ? glGetUniformLocation(pbrProg, "uOpacityMode") : -1;
  uUsdOpacityThreshold    = pbrProg ? glGetUniformLocation(pbrProg, "uOpacityThreshold") : -1;
}

void DrawPrograms::drawItems(const View &viewParams, ex::SceneExtractor &extractor,
                             const GpuMeshes &gpuMeshes, const GpuSkins &gpuSkins,
                             MaterialTextures &textures, CubeTextures &cubes,
                             const ViewLights &lighting, const BoxPass &boxes,
                             GLuint glyphAtlasTex, int frameNo,
                             bool wireframe, VolumeItems &volumeItems,
                             std::vector<const ex::RenderItem *> &splatItems) {
  const auto &pass = viewParams.pass;
  const auto &camera = viewParams.camera;
  const auto &region = viewParams.region;
  const int w = viewParams.w, h = viewParams.h;
  const void *const exclude = viewParams.exclude;
  const bool fixedRegion = viewParams.fixedRegion;
  auto &assetResolver = textures.assetResolver;
  auto &texCache = textures.texCache;
  auto &movieState = textures.movieState;
  auto &cubeMaps = textures.cubeMaps;
  const GLuint whiteTex = textures.whiteTex;
  const Mat4 &view = camera.viewMatrix;

  // §34 cube maps of the current draw (multitexture.glsl uCube0-3): each
  // distinct cube texture gets the next of kCubeUnits. cubeIndex returns
  // its bank index, or -1 (sample white) while it is unresolved, for a
  // generated cube being drawn, or past the context's gMaxCubes.
  std::vector<GLuint> drawCubes;
  auto cubeIndex = [&](const ex::TextureRef &t, bool srgb) -> int {
    const void *gen = t.generatedCube.node;
    const GLuint tex = gen ? (gen == exclude ? 0 : cubes.generatedCubeTex(gen))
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
        const auto &sm = t.extSampler;
        glUniform3i(glGetUniformLocation(program, "uStageVolumeClamp"),
                    clampsCoordinate(sm, sm.boundaryModeS), clampsCoordinate(sm, sm.boundaryModeT),
                    clampsCoordinate(sm, sm.boundaryModeR));
        volumeBound = true;
      }
      glUniform1i(loc("uStageIsVolume"), volumeTex ? 1 : 0);
      // §33.2.4: without authored 3D coordinates, the bounding-box
      // default applies only to an Appearance.texture 3D texture or a
      // first MultiTexture stage there; otherwise the stage's 2D
      // coordinates with r = 0.
      if (volumeTex)
        glUniform1i(glGetUniformLocation(program, "uVolumeBoxCoords"),
                    std::ranges::all_of(mesh.volumeSets, [](int s) { return s < 0; }) &&
                        ex::texture3DBoxDefault(m.textures));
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
  // the eye-to-world rotation cube lookups use, the mesh's authored
  // 3D coordinates, the mappings of the material slots (`slots`,
  // null where nothing is bound; texgen.glsl lists them) and the cube
  // maps of slots 1-4 (the base colour slot's cube is a stage,
  // uploadStages).
  auto uploadTexGen = [&](GLuint program, const ex::RenderItem &item, const GpuMesh &mesh,
                          const std::array<const ex::TextureRef *, kSlotMappings> &slots) {
    const ex::MaterialDesc &m = item.material;
    glUniform1i(glGetUniformLocation(program, "uPointSprite"), m.point.sprite);
    const GLint locMode = glGetUniformLocation(program, "uTexCoordGenMode");
    if (locMode >= 0) glUniform1i(locMode, texCoordGenModeUniform(m));
    const std::array<float, 9> eyeToWorld = poc::eyeToWorld3(view);
    glUniformMatrix3fv(glGetUniformLocation(program, "uEyeToWorld"), 1, GL_FALSE,
                       eyeToWorld.data());
    glUniform1iv(glGetUniformLocation(program, "uVolumeSets"), kMaxUvSets,
                 mesh.volumeSets.data());
    glUniform1i(glGetUniformLocation(program, "uWeightedUv"), mesh.weightedUv);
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

  // §24.4.2: the selected range and fragment distance use the same fog
  // frame. §24.4.4: an item inside a
  // LocalFog's grouping scope is fogged by that LocalFog instead (the
  // extractor tags the nearest enabled one), so fog is uploaded per draw.
  const Mat4 eyeToWorldForFog = view.inverse();
  auto uploadFog = [&](const ex::RenderItem &item, GLint locColor, GLint locType,
                       GLint locRange, GLint locFrame) {
    const ex::FogDesc fog = ex::fogOfItem(item, pass.layer.fog, extractor.snapshotLocalFogs());
    if (locColor >= 0) glUniform3f(locColor, fog.color.r, fog.color.g, fog.color.b);
    if (locType >= 0)
      glUniform1i(locType, fog.fogType == ex::FogDesc::Type::Exponential ? 1 : 0);
    if (locRange >= 0) glUniform1f(locRange, fog.visibilityRange);
    if (locFrame >= 0) {
      const Mat4 eyeToFog = fog.worldToFogDistance * eyeToWorldForFog;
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
    const ex::MaterialDesc &mat = it.material;
    // §12.4.4: a line pattern is cut for each view from the line as it is posed.
    // As in the other renderers, an author's program draws the whole line.
    struct Dashes {
      std::optional<GpuMesh> mesh;
      ~Dashes() { if (mesh) destroyMesh(*mesh); }
    } dashes;
    if (it.mesh->topology == ex::Topology::Lines && mat.line.applied && !it.shaderProgram &&
        !x3d::examples::linePattern(mat.line.linetype).empty()) {
      const ex::MeshData posed = it.particles ? extractor.particleMesh(id)
                                 : it.skin    ? extractor.deformedMesh(id)
                                              : ex::MeshData{};
      dashes.mesh = uploadDashes(it.particles || it.skin ? posed : *it.mesh, mat.line.linetype,
                                 mat.line.linewidthScaleFactor, proj * view * it.worldTransform,
                                 itemRegion);
    }
    const GpuMesh &g = dashes.mesh ? *dashes.mesh
                       : skinIt == gpuSkins.end() ? mit->second : skinIt->second.mesh;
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
      uploadTexGen(unlitProg, it, g,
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
        lighting.uploadLights(phongProg, uNumLights, uLightDirEye, uLightColor, uLightAmbient);
        boundProg = phongProg;
      }
      // Per-path model + eye-space normal matrix.
      glUniformMatrix4fv(uModel, 1, GL_FALSE, it.worldTransform.m.data());
      uploadFog(it, uFogColor, uFogType, uFogRange, uFogFrame);
      lighting.uploadLightScope(phongProg, it);
      lighting.uploadEnvironment(phongProg, it);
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
        uploadTexGen(phongProg, it, g, {});
      else
        uploadTexGen(phongProg, it, g,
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
        lighting.uploadLights(pbrProg, uPbrNumLights, uPbrLightDirEye, uPbrLightColor, uPbrLightAmbient);
        boundProg = pbrProg;
      }
      glUniformMatrix4fv(uPbrModel, 1, GL_FALSE, it.worldTransform.m.data());
      uploadFog(it, uPbrFogColor, uPbrFogType, uPbrFogRange, uPbrFogFrame);
      lighting.uploadLightScope(pbrProg, it);
      lighting.uploadEnvironment(pbrProg, it);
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
      uploadTexGen(pbrProg, it, g,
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
      if (uUsdSpecularWeight      >= 0) glUniform1f(uUsdSpecularWeight, 1.0f);
      if (uUsdSpecularTint        >= 0) glUniform3f(uUsdSpecularTint, 1.0f, 1.0f, 1.0f);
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
      const int scopedCount = lighting.copyScopedLights(it, scopedDir, scopedCol);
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
              // (sampled as stored, like the CPU host), white while a texture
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
                                 ? cubes.generatedCubeTex(ref.generatedCube.node)
                                 : resolveCubeTex(ref, texCache, assetResolver,
                                                  /*srgb=*/false);
                  const GLuint tex = cubeMaps.fromLayers(
                      layers, ref.generatedCube.node != nullptr, frameNo);
                  glBindTexture(GL_TEXTURE_CUBE_MAP, tex ? tex : cubeMaps.white());
                } else if (samplerType == GL_SAMPLER_3D) {
                  const GLuint tex =
                      ref.source == ex::TextureRef::Source::Tex3D
                          ? resolveVolumeTex(ref, texCache, /*srgb=*/false) : 0;
                  if (tex) bindVolumeTex(tex, ref, unit);
                  else glBindTexture(GL_TEXTURE_3D, whiteVolumeTex());
                } else {
                  const GLuint tex =
                      ref.source == ex::TextureRef::Source::Cube ||
                              ref.source == ex::TextureRef::Source::Tex3D
                          ? 0
                          : resolveTexRef(&ref, texCache, assetResolver,
                                          /*srgb=*/false, &movieState);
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
              else if constexpr (std::is_same_v<T, SFMatrix3f>) glUniformMatrix3fv(loc, 1, GL_FALSE, &x.matrix[0][0]);
              else if constexpr (std::is_same_v<T, SFMatrix4f>) glUniformMatrix4fv(loc, 1, GL_FALSE, &x.matrix[0][0]);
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
      bool enabled = !dashes.mesh && skinIt != gpuSkins.end() && !skinIt->second.cpuFallback;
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
    if (wantPhong || wantPbr) {
      const auto prog = wantPhong ? phongProg : pbrProg;
      glUniform1i(glGetUniformLocation(prog, "uFlatFrame"), 28);
      glUniform1i(glGetUniformLocation(prog, "uHaveFrame"), 0);
      if (auto stream = extractor.normalFrameStream(id); stream.count && mode == GL_TRIANGLES) {
        const auto &coeff = stream.cached;
        auto &cache = g.normalBases;
        std::erase_if(cache, [](const auto &entry) {
          if (!entry.coefficients.expired()) return false;
          glDeleteTextures(1, &entry.texture);
          glDeleteBuffers(1, &entry.buffer);
          return true;
        });
        auto entry = std::find_if(cache.begin(), cache.end(),
                                  [&](const auto &v) { return v.coefficients.lock() == coeff; });
        if (entry == cache.end()) {
          cache.emplace_back();
          entry = std::prev(cache.end());
          entry->coefficients = coeff;
        }
        glActiveTexture(GL_TEXTURE0 + 28);
        const auto pose = it.skin ? it.skin->poseVersion : 0;
        if (!entry->texture || entry->pose != pose) {
          GLint limit = 0;
          glGetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &limit);
          // gl_PrimitiveID restarts at zero on each draw. Stream a bounded
          // range on cache pressure or when the full TBO exceeds the device.
          const auto capacity = static_cast<std::size_t>(limit / 2);
          if (!capacity) throw std::runtime_error("normal frame buffer unavailable");
          const bool split = !coeff || stream.count > capacity;
          const auto batch = split ? std::min<std::size_t>(capacity, 16384) : stream.count;
          std::optional<ex::MeshData> posed;
          if (it.skin) posed = extractor.deformedMesh(id);
          const auto &mesh = posed ? *posed : *it.mesh;
          std::vector<normalmap::Frame> frames;
          frames.reserve(batch);
          static_assert(sizeof(normalmap::Frame) == 24);
          if (!entry->buffer) glGenBuffers(1, &entry->buffer);
          if (!entry->texture) glGenTextures(1, &entry->texture);
          glBindBuffer(GL_TEXTURE_BUFFER, entry->buffer);
          glBindTexture(GL_TEXTURE_BUFFER, entry->texture);
          for (std::size_t first = 0; first < stream.count; first += batch) {
            const auto count = std::min(batch, stream.count - first);
            frames.clear();
            for (std::size_t i = first; i < first + count; ++i)
              frames.push_back(normalmap::frame(mesh, i, stream[i]));
            glBufferData(GL_TEXTURE_BUFFER, frames.size() * sizeof(normalmap::Frame),
                         frames.data(), split || it.skin ? GL_STREAM_DRAW : GL_STATIC_DRAW);
            glTexBuffer(GL_TEXTURE_BUFFER, GL_RGB32F, entry->buffer);
            if (split) {
              glUniform1i(glGetUniformLocation(prog, "uHaveFrame"), 1);
              glBindVertexArray(g.vao);
              glDrawElements(mode, static_cast<GLsizei>(count * 3), GL_UNSIGNED_INT,
                             reinterpret_cast<const void *>(first * 3 * sizeof(GLuint)));
            }
          }
          if (split) {
            entry->coefficients.reset();
            glActiveTexture(GL_TEXTURE0);
            return;
          }
          entry->pose = pose;
        }
        if (entry->texture && entry->pose == pose) {
          glBindTexture(GL_TEXTURE_BUFFER, entry->texture);
          glUniform1i(glGetUniformLocation(prog, "uHaveFrame"), 1);
        }
        glActiveTexture(GL_TEXTURE0);
      }
    }
    glBindVertexArray(g.vao);
    glDrawElements(mode, g.indexCount, GL_UNSIGNED_INT, nullptr);

  };

  // Draw opaque and masked items first, then blended items back-to-front.
  // Blended items keep depth testing but disable depth writes.
  // Centroid sorting can produce artifacts for intersecting or concave meshes.
  std::vector<ex::RenderItemId> opaqueItems;
  std::vector<std::pair<float, ex::RenderItemId>> blendedItems; // (depthEye, id)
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
  std::stable_sort(blendedItems.begin(), blendedItems.end(),
                   [](const auto &a, const auto &b) { return a.first < b.first; });

  // opaque pass: depth writes on, blending off.
  glPolygonMode(GL_FRONT_AND_BACK, wireframe ? GL_LINE : GL_FILL);
  glDisable(GL_BLEND);
  glDepthMask(GL_TRUE);
  for (ex::RenderItemId id : opaqueItems) drawItem(id);
  boxes.draw(viewParams);

  // blended pass: back-to-front, GL_BLEND on, depth-MASK off (test still on).
  if (!blendedItems.empty()) {
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (const auto &kv : blendedItems) drawItem(kv.second);
    glDepthMask(GL_TRUE);   // restore for the next frame's depth clear+opaque.
    glDisable(GL_BLEND);
  }
}

} // namespace poc::detail
