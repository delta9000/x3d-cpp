#pragma once

#include "RendererDetail.hpp"
#include "../volume_gl.hpp"

#include "Mat4.hpp"
#include "RenderItem.hpp"

#include <map>
#include <utility>

namespace x3d::examples { struct LayerPass; }

class InputBridge;

namespace poc::detail {

using GpuMeshes = std::unordered_map<ex::GeomId, GpuMesh, ex::GeomIdHash>;
using GpuSkins = std::unordered_map<ex::RenderItemId, GpuSkin>;
using VolumeItems = std::vector<std::pair<float, const ex::RenderItem *>>;

struct View {
  const x3d::examples::LayerPass &pass;
  const ex::CameraDesc &camera;
  const ex::ViewportRegion &region;
  int w, h;
  const void *exclude;
  bool fixedRegion;
};

void setRegion(const ex::ViewportRegion &region);

struct MaterialTextures {
  ex::AssetResolver assetResolver;
  TextureCache texCache;
  MovieState movieState;
  CubeMapConverter cubeMaps; // author samplerCube fields
  GLuint whiteTex;
};

// §34.4.2 GeneratedCubeMapTexture: one six-layer render target per cube
// node (layers front, back, left, right, top, bottom, as resolveCubeTex),
// kept across frames so a cube whose update is NONE keeps its last faces.
// A cube never rendered has no texture and samples white.
struct CubeTextures {
  struct GeneratedCube {
    GLuint tex = 0;
    int size = 0;
    bool srgb = false;
  };
  std::unordered_map<const void *, GeneratedCube> generatedCubes;
  // X3D 4.1 EnvironmentLight: irradiance coefficients of each generated
  // diffuse cube, read back after it is drawn, and of each other diffuse cube
  // by its GL texture (env.glsl uEnvSH).
  std::unordered_map<const void *, std::array<x3d::core::SFVec3f, 9>> generatedIrradiance;
  std::unordered_map<GLuint, std::array<x3d::core::SFVec3f, 9>> irradianceByTex;

  GLuint generatedCubeTex(const void *node) const;
};

struct GlyphAtlas {
  GLuint glyphAtlasTex = 0;
  std::uint64_t glyphAtlasRevision = 0;
  void upload(const x3d::runtime::io::stbtt::StbttFontLibrary &fonts);
  void refresh(x3d::runtime::io::stbtt::StbttFontLibrary &fonts,
               ex::SceneExtractor &extractor);
};

struct Background {
  explicit Background(const std::string &shaderDir);
  void uploadTransparentTexture();
  void draw(const ex::BackgroundDesc &bg, const ex::CameraDesc &camera,
            const ex::ViewportRegion &region, MaterialTextures &textures);
  void prune();
  void release();

private:
  GLuint bgProg = 0;
  GLuint bgVao = 0;
  GLuint transparentTex = 0;
  static constexpr int kPanoramaFaces = 6;
  // Key decoded faces by their actual pixels, including fallback and refreshed
  // images, and allow the extractor to release superseded pixel buffers.
  std::map<std::weak_ptr<const ex::TexturePixels>,
           std::unordered_map<std::string, GLuint>, std::owner_less<>> panoramaTextures;
  GLuint resolvePanoramaFace(const ex::TextureRef &face, MaterialTextures &textures);
  GLint uBgOpacity = -1;
  GLint uBgInvView = -1;
  GLint uBgInvP0 = -1;
  GLint uBgInvP5 = -1;
  GLint uBgSkyColor = -1;
  GLint uBgSkyAngle = -1;
  GLint uBgSkyColorCount = -1;
  GLint uBgSkyAngleCount = -1;
  GLint uBgGroundColor = -1;
  GLint uBgGroundAngle = -1;
  GLint uBgGroundColorCount = -1;
  GLint uBgGroundAngleCount = -1;
  GLint uBgHasPanorama = -1;
};

// The lines of bboxDisplay (§10.3.1).
struct BoxPass {
  explicit BoxPass(const std::string &shaderDir);
  void draw(const View &viewParams) const;
  void release();

private:
  GLuint prog = 0, vao = 0, corners = 0, edges = 0;
  GLint uModel = -1, uView = -1, uProjection = -1;
};

struct VolumePass {
  explicit VolumePass(const std::string &shaderDir);
  void draw(const View &viewParams, const std::vector<ex::LocalFogDesc> &localFogs,
            VolumeItems &volumeItems);
  void prune();
  void releaseTexturesAndVao();

  GLuint volumeProg = 0;

private:
  GLuint volumeVao = 0, volumeDepthTex = 0;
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

  GpuVolume *gpuVolumeFor(const std::shared_ptr<const ex::VolumeDesc> &desc);
};

struct SplatPass {
  explicit SplatPass(const std::string &shaderDir);
  void draw(const View &viewParams, const std::vector<const ex::RenderItem *> &splatItems) const;
  void releaseBuffers() const;

  GLuint splatProg = 0;

private:
  GLuint splatVao = 0, splatQuad = 0, splatInstances = 0;
};

struct Diagnostics {
  void init(GLFWwindow *win);
  void draw(GLFWwindow *win, InputBridge &input, const std::string &scenePath,
            double frameDt, double now, const ex::SceneExtractor &extractor,
            const GpuMeshes &gpuMeshes, const TextureCache &texCache);
  void shutdown();

  bool wireframe = false;

private:
  bool showDiagnostics = true;
  bool showImGuiDemo = false;
};

struct ShadowUniforms {
  int shadowBase[kMaxLights], shadowCount[kMaxLights];
  float shadowIntensity[kMaxLights];
  std::vector<float> shadowMatrices; // 16 per layer: eye -> light clip.

  void upload(GLuint program) const;
};

struct ShadowMaps {
  void init(const std::string &shaderDir, GLuint phongProg, GLuint pbrProg);
  void draw(const View &viewParams, ex::SceneExtractor &extractor,
            const GpuMeshes &gpuMeshes, const GpuSkins &gpuSkins,
            int litLightCount, const std::vector<int> &projectorSlot,
            ShadowUniforms &uniforms);

private:
  GLuint shadowProg = 0;
  static constexpr int kShadowSize = 1024;
  static constexpr int kMaxShadowLayers = 24; // shadow.glsl
  GLuint shadowTex = 0, shadowFbo = 0;
  int shadowLayersAllocated = 0;
};

struct ViewLights {
  ViewLights(const View &viewParams, ex::SceneExtractor &extractor,
             const GpuMeshes &gpuMeshes, const GpuSkins &gpuSkins,
             MaterialTextures &textures, CubeTextures &cubes, ShadowMaps &shadows);

  void uploadLights(GLuint program, GLint locNum, GLint locDir, GLint locCol, GLint locAmb) const;
  void uploadLightScope(GLuint program, const ex::RenderItem &item) const;
  int copyScopedLights(const ex::RenderItem &item, float (&scopedDir)[kMaxLights * 3],
                       float (&scopedCol)[kMaxLights * 3]) const;
  void uploadEnvironment(GLuint program, const ex::RenderItem &item) const;

private:
  bool lightSlotInScope(int slot, const ex::RenderItem &item) const;

  const x3d::examples::LayerPass &pass;
  int authoredLightSlots = 0;
  int numLights = 0;
  static constexpr int kMaxProjectors = 3;
  std::vector<int> projectorSlot;
  int lightProjector[kMaxLights] = {0};
  float projectorMatrix[kMaxProjectors * 16] = {0};
  float projectorProjection[kMaxProjectors * 16] = {0};
  float projectorRange[kMaxProjectors * 2] = {0};
  int projectorParallel[kMaxProjectors] = {0};
  int projectorHasTex[kMaxProjectors] = {0};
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

  ShadowUniforms shadow;
};

struct DrawPrograms {
  void initPhong(const std::string &shaderDir, GlyphAtlas &atlas,
                 const x3d::runtime::io::stbtt::StbttFontLibrary &fonts);
  void initUnlitAndPbr(const std::string &shaderDir, const RenderOptions &options,
                       ShadowMaps &shadows);

  void drawItems(const View &viewParams, ex::SceneExtractor &extractor,
                 const GpuMeshes &gpuMeshes, const GpuSkins &gpuSkins,
                 MaterialTextures &textures, CubeTextures &cubes, const ViewLights &lighting,
                 const BoxPass &boxes, GLuint glyphAtlasTex, int frameNo, bool wireframe,
                 VolumeItems &volumeItems, std::vector<const ex::RenderItem *> &splatItems);

  GLuint phongProg = 0, unlitProg = 0, pbrProg = 0;
  // author-shader cache (ComposedShader, compiled on demand)
  // Key: combined VS+FS source string. Value: linked GL program (or 0 = failed).
  std::unordered_map<std::string, GLuint> authorProgCache;

private:
  GLint uModel = -1;
  GLint uView = -1;
  GLint uProj = -1;
  GLint uNormalMat = -1;
  GLint uDiffuse = -1;
  GLint uEmissive = -1;
  GLint uAmbientColor = -1;
  GLint uHasColors = -1;
  GLint uNumLights = -1;
  GLint uLightDirEye = -1;
  GLint uLightColor = -1;
  GLint uLightAmbient = -1;
  // Blinn-Phong specular + alpha-mask uniforms.
  GLint uSpecular = -1;
  GLint uShininess = -1;
  GLint uAlphaMode = -1;
  GLint uAlphaCutoff = -1;
  // Material texture uniforms (diffuse/normal/emissive/specular).
  GLint uHasTexture = -1;
  GLint uTexture = -1;
  // when set, uTexture is the font coverage atlas (sample .r as alpha).
  GLint uGlyphAtlas = -1;
  // extended texture slots.
  GLint uHasNormalTex = -1;
  GLint uNormalTex = -1;
  GLint uNormalScale = -1;
  GLint uHasEmissiveTex = -1;
  GLint uEmissiveTex = -1;
  GLint uHasSpecularTex = -1;
  GLint uSpecularTex = -1;
  // §17.2.2.3 Material occlusion (unit 4), ambient and shininess (kAmbientUnit, kShininessUnit) textures.
  GLint uHasOcclusionTex = -1;
  GLint uOcclusionTex = -1;
  GLint uOcclusionStrength = -1;
  GLint uHasAmbientTex = -1;
  GLint uAmbientTex = -1;
  GLint uHasShininessTex = -1;
  GLint uShininessTex = -1;
  // gamma toggle for Phong.
  GLint uGammaOutput = -1;
  // Fog (§24.4.2): the bound Fog's colour/type/world-scaled visibilityRange.
  GLint uFogColor = -1;
  GLint uFogType = -1;
  GLint uFogRange = -1;
  GLint uFogFrame = -1;
  GLint uUnlitModel = -1;
  GLint uUnlitView = -1;
  GLint uUnlitProj = -1;
  GLint uUnlitBaseColor = -1;
  GLint uUnlitHasColors = -1;
  GLint uUnlitAlphaMode = -1;
  GLint uUnlitAlphaCutoff = -1;
  GLint uUnlitTexture = -1;
  GLint uUnlitHasTexture = -1;
  // Fog (§24.4.2) for the unlit path.
  GLint uUnlitFogColor = -1;
  GLint uUnlitFogType = -1;
  GLint uUnlitFogRange = -1;
  GLint uUnlitFogFrame = -1;
  // §12.4.8 PointProperties → gl_PointSize (unlit.vert).
  GLint uPbrModel = -1;
  GLint uPbrView = -1;
  GLint uPbrProj = -1;
  GLint uPbrNormalMat = -1;
  GLint uPbrBaseColor = -1;
  GLint uPbrMetallic = -1;
  GLint uPbrRoughness = -1;
  GLint uPbrEmissive = -1;
  GLint uPbrAlphaMode = -1;
  GLint uPbrAlphaCutoff = -1;
  GLint uPbrNumLights = -1;
  GLint uPbrLightDirEye = -1;
  GLint uPbrLightColor = -1;
  GLint uPbrLightAmbient = -1;
  GLint uPbrHasColors = -1;
  // Fog (§24.4.2) for the PBR path.
  GLint uPbrFogColor = -1;
  GLint uPbrFogType = -1;
  GLint uPbrFogRange = -1;
  GLint uPbrFogFrame = -1;
  // PBR texture slots (unit 0=baseColor, 1=normal, 2=emissive, 3=metallicRoughness, 4=occlusion).
  GLint uPbrBaseColorTex = -1;
  GLint uPbrNormalTex = -1;
  GLint uPbrEmissiveTex = -1;
  GLint uPbrMRTex = -1;
  GLint uPbrOcclusionTex = -1;
  GLint uPbrHasBaseColorTex = -1;
  GLint uPbrHasNormalTex = -1;
  GLint uPbrHasEmissiveTex = -1;
  GLint uPbrHasMRTex = -1;
  GLint uPbrHasOcclusionTex = -1;
  GLint uPbrNormalScale = -1;
  GLint uPbrOcclusionStrength = -1;
  // UsdPreviewSurface fidelity uniforms (swap-test seam host contract): pbr.frag
  // doesn't declare these, so the locations resolve to -1 there and every
  // glUniform* call below is a no-op guarded by `>= 0`. When the portable
  // usd_preview_surface.frag is active, binding these to the spec defaults is
  // what keeps it bit-parity with the native metallic-roughness path (an
  // unbound sampler/uniform on real GL defaults to 0, which would otherwise
  // e.g. turn uIor=0 into a mirror F0 of 1.0 — see uUsdIor default below).
  GLint uUsdUseSpecularWorkflow = -1;
  GLint uUsdSpecularColor = -1;
  GLint uUsdIor = -1;
  GLint uUsdClearcoat = -1;
  GLint uUsdClearcoatRoughness = -1;
  GLint uUsdSpecularWeight = -1;
  GLint uUsdSpecularTint = -1;
  GLint uUsdOpacityMode = -1;
  GLint uUsdOpacityThreshold = -1;
};

} // namespace poc::detail
