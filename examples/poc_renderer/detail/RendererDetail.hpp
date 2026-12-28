#pragma once

#include <glad/gl.h>

#include "MovieDecoder.hpp"
#include "RenderItem.hpp"
#include "ShaderOptions.hpp"

#include <array>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

struct GLFWwindow;

namespace x3d::runtime {
class MediaTimeSystem;
class Scene;
class X3DExecutionContext;
namespace extract {
struct MeshBuildOptions;
struct RenderItem;
class SceneExtractor;
} // namespace extract
namespace geo { class GeoProjection; }
namespace io::stbtt { class StbttFontLibrary; }
} // namespace x3d::runtime

namespace poc::detail {

namespace ex = x3d::runtime::extract;

struct RenderOptions {
  std::string screenshotPath;
  bool animate = false;
  int animFps = 30;
  double animDuration = 4.0;
  std::string framesDir;
  bool frontView = false;
  std::string pbrShaderName;
};

int runRenderer(GLFWwindow *win, x3d::runtime::Scene &scene,
                x3d::runtime::X3DExecutionContext &ctx, ex::SceneExtractor &extractor,
                ex::MeshBuildOptions &meshOptions, x3d::runtime::io::stbtt::StbttFontLibrary &fonts,
                const std::string &scenePath, const std::string &sceneDir,
                const RenderOptions &options);

bool loadFonts(x3d::runtime::io::stbtt::StbttFontLibrary &fonts,
               ex::SceneExtractor &extractor);

// §18.4.3 MultiTexture stages the programs combine (texgen.glsl
// POC_MAX_STAGES): eight on units 8-11 and 16-19 with a §33 3D texture on unit
// 20 and EnvironmentLight specular cubes on units 21-22, or four and neither
// when the context has fewer than 23 fragment texture image units. Set once
// the context exists.
extern int gMaxStages;
inline constexpr int kVolumeUnit = 20;      // multitexture.glsl uStageVolume.
inline constexpr int kEnvSpecularUnit = 21; // env.glsl uEnvSpecular0 (and 1 on 22).
inline constexpr int kMaxEnvLights = 2;     // env.glsl
// §34 cube maps of one draw (multitexture.glsl uCube0-3): four units, or only
// the first when the context has fewer than 26 fragment texture image units.
inline constexpr int kCubeUnits[4] = {12, 23, 24, 25};
// lit.frag uAmbientTex and uShininessTex (§17.2.2.3). A context with fewer
// than 28 fragment texture image units draws a Material without them.
inline constexpr int kAmbientUnit = 26;
inline constexpr int kShininessUnit = 27;
extern bool gAmbientShininessUnits;
extern int gMaxCubes;

inline constexpr int kMaxLights = 8;

std::string readTextFile(const std::string &path);
GLuint compileShader(GLenum stage, const std::string &src, const char *label,
                     std::string *error = nullptr);
GLuint linkProgram(GLuint vs, GLuint fs);
bool hasTessellation(const ex::ShaderProgramDesc &p);
GLuint linkAuthorProgram(const ex::ShaderProgramDesc &p, std::string &error);
ex::ShaderValidator makeGlShaderValidator(std::shared_ptr<bool> glReady);
ex::ShaderValidation compileAuthorStage(const ex::ShaderStageDesc &stage);
void uploadAuthorArray(GLint loc, const std::vector<ex::X3DFieldValue> &elements);

inline constexpr int kMaxUvSets = 8;     // texgen.glsl
inline constexpr int kMaxVolumeSets = 4; // distinct sets of 3D coordinates per mesh

// GPU buffers are shared by all instances with the same GeomId.
struct GpuMesh {
  struct NormalBasis {
    GLuint texture=0, buffer=0;
    std::uint64_t pose=0;
    std::weak_ptr<const std::vector<x3d::core::SFVec4f>> coefficients;
  };
  mutable std::vector<NormalBasis> normalBases;
  GLuint vao = 0;
  GLuint vbo = 0;
  GLuint ebo = 0;
  GLsizei indexCount = 0;
  ex::Topology topology = ex::Topology::Triangles; // Draw-call primitive.
  bool ccw = true;       // winding: front face is CCW when true.
  bool solid = true;     // solid => back-face cullable; false => double-sided.
  bool hasNormals = false; // false => route to the unlit program.
  bool hasColors = false; // per-vertex Color present => overrides Material diffuse.
  bool colorsHaveAlpha = false; // ColorRGBA: the colours' alpha replaces the material's.
  bool hasTexcoords = false; // Authored TextureCoordinate present => sampleable.
  // The authored TextureCoordinate3D/4D of each UV set: which of the vertex's
  // aVolumeCoords it is, or -1 without one.
  std::array<int, kMaxUvSets> volumeSets{};
  bool weightedUv = false; // the coordinates carry weights other than 1 (§33.4.5).
  bool isGlyphMesh = false;  // Texcoords index the font atlas, not a material slot.
  // the mesh's local-frame centroid (mean of positions). Transformed by the
  // per-path worldTransform at draw time to get a world-space sort key for the
  // back-to-front transparency pass. Cheap to keep here (computed once on upload).
  x3d::core::SFVec3f localCentroid{0.0f, 0.0f, 0.0f};
};

// A skin is placement-specific: its source-index remap need not match another
// placement of the same geometry. The influence TBO is immutable; only the
// palette TBO is replaced on pose deltas.
struct GpuSkin {
  GpuMesh mesh;
  GLuint ranges = 0, influences = 0, palette = 0;
  GLuint influenceBuffer = 0, paletteBuffer = 0;
  bool cpuFallback = false;
};

GpuMesh uploadMesh(const ex::MeshData &m);
// The dashes of a line mesh under the pattern `linetype` (§12.4.4), cut to the
// view volume of `clip` (mesh space to clip space). They hold for this view.
GpuMesh uploadDashes(const ex::MeshData &m, int linetype, float width,
                     const x3d::runtime::Mat4 &clip, const ex::ViewportRegion &region);
void destroyMesh(GpuMesh &g);
void destroySkin(GpuSkin &s);
GpuSkin uploadSkin(const ex::RenderItem &item, const ex::MeshData &mesh,
                   bool cpuFallback);
void updateSkinPose(GpuSkin &s, const ex::RenderItem &item,
                    const x3d::runtime::geo::GeoProjection &projection);

std::string dirOf(const std::string &path);
ex::AssetResolver makeLocalFileResolver(const std::string &sceneDir, const std::string &base);
ex::TextureResolver makeLocalTextureResolver(const std::string &sceneDir, const std::string &base);

// A GL texture cache. Source::Url entries key on the URL string (upload-once
// across every material that references it); Source::Inline entries key on the
// PixelTexture node pointer (no URL). A value of 0 means "tried and failed"
// (cached so we do not retry a missing file every frame); a missing key on the
// Url path means "not yet attempted" (a Pending resolver leaves it absent so a
// later frame retries).
// One upload per image *and* format: Phong samples colour textures in display
// space (GL_RGBA) while PhysicalMaterial samples them sRGB-decoded
// (GL_SRGB8_ALPHA8), so the same url can need both (ADR-0027).
struct TextureCacheFormat {
  std::unordered_map<std::string, GLuint> byUrl;          // 0 = failed (no retry).
  std::unordered_map<std::string, GLuint> byInlineNode;   // keyed by content (contentKey).
  std::unordered_map<std::string, GLuint> byCube;         // keyed by face keys.
  std::unordered_map<std::string, GLuint> byVolume;       // keyed by volumeKey().
};
struct TextureCache {
  TextureCacheFormat linear, srgb;
  TextureCacheFormat &format(bool isSrgb) { return isSrgb ? srgb : linear; }
};

// Keep decoder and GL texture caches separate for each document directory.
struct MovieState {
  struct Directory {
    ex::MovieDecoder decoder;
    std::unordered_map<std::string, std::array<GLuint, 2>> textures;
  };
  static constexpr std::uint32_t kMaxSide = 16384;
  std::string rootBase;
  x3d::runtime::X3DExecutionContext *context = nullptr;
  const x3d::runtime::MediaTimeSystem *timing = nullptr;
  std::unordered_map<std::string, Directory> directories;
};

extern std::unordered_map<const void *, GLuint> gRenderedTextures;

GLuint uploadGlTexture(const unsigned char *rgba, int w, int h,
                       const ex::ExtendedSamplerParams &sampler, bool mipmap,
                       bool srgb = false);
std::string samplerKey(const ex::ExtendedSamplerParams &s, bool mipmap);
bool clampsCoordinate(const ex::ExtendedSamplerParams &s, ex::BoundaryMode mode);
const ex::TextureRef *findTexSlot(const ex::MaterialDesc &mat,
                                  std::initializer_list<ex::TextureRef::Slot> slots);
int texCoordGenModeUniform(const ex::MaterialDesc &mat);
std::vector<const ex::TextureRef *> baseStageRefs(const ex::MaterialDesc &mat);
bool needsStageCombiner(const std::vector<const ex::TextureRef *> &stages);
int multiTextureModeCode(std::string token);
GLuint resolveTexRef(const ex::TextureRef *pick, TextureCache &caches,
                     const ex::AssetResolver &resolver, bool srgb = false,
                     MovieState *movie = nullptr);
GLuint resolveCubeTex(const ex::TextureRef &cube, TextureCache &caches,
                      const ex::AssetResolver &resolver, bool srgb);
bool usesGeneratedCube(const ex::RenderItem &it, const void *node);
GLuint whiteVolumeTex();
GLuint resolveVolumeTex(const ex::TextureRef &ref, TextureCache &caches, bool srgb);
void bindVolumeTex(GLuint tex, const ex::TextureRef &ref, int unit = kVolumeUnit);

// Author samplerCube fields (Annex I Table I.2) need a GL_TEXTURE_CUBE_MAP,
// while the PoC keeps cube maps as six-layer arrays (resolveCubeTex, the
// generated cube targets). fromLayers converts an array on the GPU: each GL
// face texel looks up the X3D face and texel that its direction pierces
// (cubeFaceCoord, nearest), so texture(samplerCube, d) returns what
// sampleCubeFaces(d) does. A static array converts once; a generated cube's
// array converts again each frame it is used.
class CubeMapConverter {
public:
  GLuint fromLayers(GLuint layers, bool dynamic, int frame);
  GLuint white();
  void release();

private:
  struct Entry {
    GLuint tex = 0;
    int size = 0, format = 0, frame = -1;
  };

  GLuint program();
  void convert(GLuint layers, GLuint cube, int size, bool srgb);

  std::unordered_map<GLuint, Entry> cubes_;
  GLuint program_ = 0, fbo_ = 0, vao_ = 0, white_ = 0;
  bool failed_ = false;
};

} // namespace poc::detail
