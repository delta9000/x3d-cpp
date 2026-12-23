#include "detail/RendererDetail.hpp"

#include "stb_image.h"

#include "DdsDecode.hpp"
#include "DicomDecode.hpp"
#include "MediaTimeSystem.hpp"
#include "NrrdDecode.hpp"
#include "PlMpegMovieDecoder.hpp"
#include "RenderPlacement.hpp"
#include "Texture3D.hpp"
#include "VolDecode.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/MovieTexture.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace poc::detail {

using namespace x3d::core;

// Resolve URL or inline textures; pending/failed textures use the material fallback.

// Directory portion of the scene path (so a relative texture URL resolves next
// to the scene file, like a browser resolves relative to the document).
std::string dirOf(const std::string &path) {
  auto slash = path.find_last_of("/\\");
  return (slash == std::string::npos) ? std::string(".") : path.substr(0, slash);
}

// Missing files fail resolution so the draw uses the material fallback.
ex::AssetResolver makeLocalFileResolver(const std::string &sceneDir) {
  return [sceneDir](const std::string &url, ex::AssetKind /*kind*/) -> ex::AssetResult {
    // data: URIs and absolute http(s) are out of PoC scope -> Failed (flat color).
    if (url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 ||
        url.rfind("data:", 0) == 0)
      return ex::AssetResult::makeFailed();
    // Resolve relative to the scene dir unless the URL is already absolute.
    const std::string path =
        (!url.empty() && (url[0] == '/' )) ? url : (sceneDir + "/" + url);
    std::ifstream in(path, std::ios::binary);
    if (!in) return ex::AssetResult::makeFailed();
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    if (bytes.empty()) return ex::AssetResult::makeFailed();
    return ex::AssetResult::makeReady(std::move(bytes));
  };
}

// Resolve scene-relative files to tightly packed RGBA8 pixels with bottom-left origin.
// stb_image decodes top-first, so flip rows to match the TextureResolver contract.
// Unsupported URLs and missing files fail resolution; the draw falls back to white.
ex::TextureResolver makeLocalTextureResolver(const std::string &sceneDir) {
  return [sceneDir](const std::string &url) -> ex::TexturePixelResult {
    if (url.empty() || url.rfind("http://", 0) == 0 ||
        url.rfind("https://", 0) == 0 || url.rfind("data:", 0) == 0)
      return ex::TexturePixelResult::makeFailed();
    const std::string path =
        (url[0] == '/') ? url : (sceneDir + "/" + url);
    std::ifstream in(path, std::ios::binary);
    if (!in) return ex::TexturePixelResult::makeFailed();
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(in)),
                                    std::istreambuf_iterator<char>());
    if (bytes.empty()) return ex::TexturePixelResult::makeFailed();
    if (x3d::runtime::io::dds::isDds(bytes.data(), bytes.size())) {
      auto px = x3d::runtime::io::dds::decodeDds(bytes.data(), bytes.size());
      return px ? ex::TexturePixelResult::makeReady(std::move(*px))
                : ex::TexturePixelResult::makeFailed();
    }
    if (x3d::runtime::io::nrrd::isNrrd(bytes.data(), bytes.size())) {
      auto px = x3d::runtime::io::nrrd::decodeNrrd(bytes.data(), bytes.size());
      return px ? ex::TexturePixelResult::makeReady(std::move(*px))
                : ex::TexturePixelResult::makeFailed();
    }
    if (x3d::runtime::io::dicom::isDicom(bytes.data(), bytes.size())) {
      auto px = x3d::runtime::io::dicom::decodeDicom(bytes.data(), bytes.size());
      return px ? ex::TexturePixelResult::makeReady(std::move(*px))
                : ex::TexturePixelResult::makeFailed();
    }
    if (x3d::runtime::io::vol::isVol(bytes.data(), bytes.size())) {
      auto px = x3d::runtime::io::vol::decodeVol(bytes.data(), bytes.size());
      return px ? ex::TexturePixelResult::makeReady(std::move(*px))
                : ex::TexturePixelResult::makeFailed();
    }

    int w = 0, h = 0, comp = 0;
    stbi_set_flip_vertically_on_load(1); // top-first decode -> GL bottom-up rows.
    unsigned char *px = stbi_load_from_memory(
        bytes.data(), static_cast<int>(bytes.size()), &w, &h, &comp, 4);
    if (!px || w <= 0 || h <= 0) {
      if (px) stbi_image_free(px);
      return ex::TexturePixelResult::makeFailed();
    }
    ex::TexturePixels out;
    out.width = static_cast<std::uint32_t>(w);
    out.height = static_cast<std::uint32_t>(h);
    out.rgba.assign(px, px + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(px);
    return ex::TexturePixelResult::makeReady(std::move(out));
  };
}

namespace {

// §18.4.9 magnificationFilter NEAREST_PIXEL (and FASTEST) reads one texel.
bool nearestMagnification(const ex::ExtendedSamplerParams &s) {
  return s.magnificationFilter == ex::MagFilter::NearestPixel ||
         s.magnificationFilter == ex::MagFilter::Fastest;
}

} // namespace

// CLAMP holds the coordinate in [0, 1] (Table 18.7), and an average there
// reaches half a texel into the border colour. Core GL has no such mode, so
// the shader clamps the coordinate (texgen.glsl uMapClamp) and the texture
// wraps CLAMP_TO_BORDER. A nearest sample never reaches the border: s = 1 is
// the last texel (§18.2.3), which CLAMP_TO_EDGE gives without the clamp.
bool clampsCoordinate(const ex::ExtendedSamplerParams &s, ex::BoundaryMode mode) {
  return mode == ex::BoundaryMode::Clamp && !nearestMagnification(s);
}

namespace {

GLint glWrap(const ex::ExtendedSamplerParams &s, ex::BoundaryMode mode) {
  switch (mode) {
    case ex::BoundaryMode::Repeat: return GL_REPEAT;
    case ex::BoundaryMode::MirroredRepeat: return GL_MIRRORED_REPEAT;
    case ex::BoundaryMode::ClampToEdge: return GL_CLAMP_TO_EDGE;
    case ex::BoundaryMode::ClampToBoundary: return GL_CLAMP_TO_BORDER;
    case ex::BoundaryMode::Clamp:
      return clampsCoordinate(s, mode) ? GL_CLAMP_TO_BORDER : GL_CLAMP_TO_EDGE;
  }
  return GL_REPEAT;
}

// The sampler state of a 2D texture from its TextureProperties (§18.4.9), or
// from repeatS/repeatT, which the extractor folds into the boundary modes.
// `mipmap` is the image's own generateMipMaps; a mipmap minification filter
// builds the chain too.
void applySampler2D(const ex::ExtendedSamplerParams &s, bool mipmap) {
  using Min = ex::MinFilter;
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, glWrap(s, s.boundaryModeS));
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, glWrap(s, s.boundaryModeT));
  const float border[4] = {s.borderColor.r, s.borderColor.g, s.borderColor.b, s.borderColor.a};
  glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
  GLint min = GL_LINEAR;
  switch (s.minificationFilter) {
    case Min::NearestPixel:
    case Min::Fastest: min = GL_NEAREST; break;
    case Min::AvgPixel: min = GL_LINEAR; break;
    case Min::AvgPixelAvgMipmap: min = GL_LINEAR_MIPMAP_LINEAR; break;
    case Min::AvgPixelNearestMipmap: min = GL_LINEAR_MIPMAP_NEAREST; break;
    case Min::NearestPixelAvgMipmap: min = GL_NEAREST_MIPMAP_LINEAR; break;
    case Min::NearestPixelNearestMipmap: min = GL_NEAREST_MIPMAP_NEAREST; break;
    case Min::Default:
    case Min::Nicest: min = mipmap ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR; break;
  }
  if (min != GL_NEAREST && min != GL_LINEAR) glGenerateMipmap(GL_TEXTURE_2D);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, min);
  glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER,
                  nearestMagnification(s) ? GL_NEAREST : GL_LINEAR);
}

} // namespace

// Sampler state is part of the GL texture object, so the same image under
// two TextureProperties is two textures: the caches key on this too.
std::string samplerKey(const ex::ExtendedSamplerParams &s, bool mipmap) {
  char text[160];
  std::snprintf(text, sizeof text, "|%d,%d,%d,%d,%d,%a,%a,%a,%a",
                static_cast<int>(s.boundaryModeS), static_cast<int>(s.boundaryModeT),
                static_cast<int>(s.magnificationFilter), static_cast<int>(s.minificationFilter),
                mipmap ? 1 : 0, s.borderColor.r, s.borderColor.g, s.borderColor.b,
                s.borderColor.a);
  return text;
}

// Upload one decoded RGBA8 image to a GL texture; wrap + mipmap from sampler.
// srgb=true → GL_SRGB8_ALPHA8 internal format so the driver
// linearises the texels on sample (correct for BaseColor/Diffuse/Emissive).
// srgb=false → GL_RGBA (data textures: Normal, MetallicRoughness, Occlusion,
// Specular — stored in linear space already; must not be decoded again).
GLuint uploadGlTexture(const unsigned char *rgba, int w, int h,
                       const ex::ExtendedSamplerParams &sampler, bool mipmap,
                       bool srgb) {
  GLuint tex = 0;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D, tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  GLint internalFmt = srgb ? GL_SRGB8_ALPHA8 : GL_RGBA;
  glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
  applySampler2D(sampler, mipmap);
  glBindTexture(GL_TEXTURE_2D, 0);
  return tex;
}

namespace {

// A cache key from texel content: the extractor's items may move when its item
// vector grows, so an address does not identify an inline image across frames.
std::string contentKey(const std::vector<unsigned char> &bytes, std::uint64_t a,
                       std::uint64_t b, std::uint64_t c) {
  std::uint64_t h = 1469598103934665603ull; // FNV-1a
  for (unsigned char byte : bytes) h = (h ^ byte) * 1099511628211ull;
  return std::to_string(a) + "x" + std::to_string(b) + "x" + std::to_string(c) + ":" +
         std::to_string(h);
}
std::string contentKey(const SFImage &img) {
  return contentKey(img.data, static_cast<std::uint64_t>(img.width),
                    static_cast<std::uint64_t>(img.height),
                    static_cast<std::uint64_t>(img.numComponents));
}

// Decode an inline X3D SFImage (1..4 components, row-major, bottom-up per the
// X3D convention so it matches GL with no flip) into a GL texture. Returns 0 on
// a malformed image.
std::vector<unsigned char> sfImageRGBA(const SFImage &img) {
  const int w = img.width, h = img.height, nc = img.numComponents;
  if (w <= 0 || h <= 0 || nc < 1 || nc > 4) return {};
  if (img.data.size() / static_cast<std::size_t>(nc) / static_cast<std::size_t>(w) <
      static_cast<std::size_t>(h))
    return {};
  const std::size_t texels = static_cast<std::size_t>(w) * static_cast<std::size_t>(h);
  std::vector<unsigned char> rgba(texels * 4);
  for (std::size_t i = 0; i < texels; ++i) { // w * h may overflow int
    const unsigned char *p = img.data.data() + i * static_cast<std::size_t>(nc);
    unsigned char r = 0, g = 0, b = 0, a = 255;
    switch (nc) {
      case 1: r = g = b = p[0]; break;                 // intensity
      case 2: r = g = b = p[0]; a = p[1]; break;        // intensity + alpha
      case 3: r = p[0]; g = p[1]; b = p[2]; break;      // RGB
      case 4: r = p[0]; g = p[1]; b = p[2]; a = p[3]; break; // RGBA
    }
    rgba[i * 4 + 0] = r; rgba[i * 4 + 1] = g;
    rgba[i * 4 + 2] = b; rgba[i * 4 + 3] = a;
  }
  return rgba;
}

GLuint uploadInlineSFImage(const SFImage &img, const ex::ExtendedSamplerParams &sampler,
                           bool mipmap, bool srgb) {
  const std::vector<unsigned char> rgba = sfImageRGBA(img);
  if (rgba.empty()) return 0;
  return uploadGlTexture(rgba.data(), img.width, img.height, sampler, mipmap, srgb);
}

} // namespace

// Find the first TextureRef matching any of the given slots; returns nullptr if
// none. Used by the per-program bind helpers to locate a specific map.
const ex::TextureRef *findTexSlot(const ex::MaterialDesc &mat,
                                  std::initializer_list<ex::TextureRef::Slot> slots) {
  for (const ex::TextureRef &t : mat.textures)
    for (ex::TextureRef::Slot s : slots)
      if (t.slot == s) return &t;
  return nullptr;
}

namespace {

// The material's first §18.4.8 TextureCoordinateGenerator, or null.
// Only the vertex shaders' per-vertex vTexCoord fallback uses it; texgen.glsl
// gives each texture its own mapping.
const ex::TextureRef *texCoordGenRef(const ex::MaterialDesc &mat) {
  for (const ex::TextureRef &t : mat.textures)
    if (t.hasTexCoordGen) return &t;
  return nullptr;
}

} // namespace

// The shaders' uTexCoordGenMode: TexCoordGenMode + 1 (Table 18.6 order, see
// texgen.glsl), 0 when no generator applies.
int texCoordGenModeUniform(const ex::MaterialDesc &mat) {
  const ex::TextureRef *t = texCoordGenRef(mat);
  return t ? static_cast<int>(t->texCoordGen.mode) + 1 : 0;
}

// §18.4.3 MultiTexture: the base-colour stages in authored order. The SDK
// expands a MultiTexture into one TextureRef per stage (channel = stage UV
// set); a plain texture is one stage. Same rule as cpu_raster buildTextures.
std::vector<const ex::TextureRef *> baseStageRefs(const ex::MaterialDesc &mat) {
  std::vector<const ex::TextureRef *> out;
  for (const ex::TextureRef &t : mat.textures)
    if (t.slot == ex::TextureRef::Slot::BaseColor ||
        t.slot == ex::TextureRef::Slot::Diffuse ||
        (mat.model == ex::MaterialModel::Unlit && t.slot == ex::TextureRef::Slot::Emissive))
      out.push_back(&t);
  return out;
}

// True when the stages need multitexture.glsl's combiner. A single default
// MODULATE stage on UV set 0 is the shaders' plain texture multiply.
bool needsStageCombiner(const std::vector<const ex::TextureRef *> &stages) {
  if (stages.size() > 1) return true;
  if (stages.empty()) return false;
  const ex::TextureRef &t = *stages.front();
  return t.multiMode != "MODULATE" || !t.multiSource.empty() ||
         !t.multiFunction.empty() || t.channel != 0 ||
         t.source == ex::TextureRef::Source::Cube || // §34: cube stages sample there,
         t.source == ex::TextureRef::Source::Tex3D;  // as do §33 3D textures.
}

// multitexture.glsl mode code for one §18.4.3 mode token (Table 18.3).
int multiTextureModeCode(std::string token) {
  const auto b = token.find_first_not_of(' ');
  token = b == std::string::npos ? "" : token.substr(b, token.find_last_not_of(' ') - b + 1);
  static const char *const names[] = {
      "MODULATE", "REPLACE", "SELECTARG2", "MODULATE2X", "MODULATE4X", "ADD",
      "ADDSIGNED", "ADDSIGNED2X", "SUBTRACT", "ADDSMOOTH", "BLENDDIFFUSEALPHA",
      "BLENDTEXTUREALPHA", "BLENDFACTORALPHA", "BLENDCURRENTALPHA",
      "MODULATEALPHA_ADDCOLOR", "MODULATEINVALPHA_ADDCOLOR",
      "MODULATEINVCOLOR_ADDALPHA", "DOTPRODUCT3", "OFF"};
  if (token == "SELECTARG1") return 1;
  for (int i = 0; i < static_cast<int>(std::size(names)); ++i)
    if (token == names[i]) return i;
  return 0; // MODULATE, the default (and any unknown token).
}

namespace {

// Create-or-update a GL texture from a decoded movie frame (bottom-left RGBA8 per
// the seam contract, so no flip). Allocate on the first frame (and when the
// size changes), then glTexSubImage2D-update. A frame whose buffer does not hold
// width x height RGBA8 texels, or whose size is out of range, is not uploaded.
GLuint uploadMovieFrame(GLuint tex, const ex::VideoFrame &f, bool repeatS,
                        bool repeatT, bool srgb) {
  if (f.width == 0 || f.height == 0 ||
      f.width > MovieState::kMaxSide || f.height > MovieState::kMaxSide ||
      f.rgba.size() / 4 / f.width < f.height)
    return tex;
  const GLint internalFmt = srgb ? GL_SRGB8_ALPHA8 : GL_RGBA;
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  if (tex != 0) {
    GLint w = 0, h = 0;
    glBindTexture(GL_TEXTURE_2D, tex);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &w);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &h);
    if (static_cast<std::uint32_t>(w) != f.width || static_cast<std::uint32_t>(h) != f.height) {
      glDeleteTextures(1, &tex);
      tex = 0;
    }
  }
  if (tex == 0) {
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFmt, static_cast<GLsizei>(f.width),
                 static_cast<GLsizei>(f.height), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                 f.rgba.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                    repeatS ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                    repeatT ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  } else {
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, static_cast<GLsizei>(f.width),
                    static_cast<GLsizei>(f.height), GL_RGBA, GL_UNSIGNED_BYTE,
                    f.rgba.data());
  }
  glBindTexture(GL_TEXTURE_2D, 0);
  return tex;
}

} // namespace

// Resolve+upload (or fetch cached) a single TextureRef. Returns a GL texture id,
// or 0 when there is no usable texture this frame (Pending / Failed / no slot).
// This is the shared resolution core; per-program bind helpers call it with a
// specific TextureRef they already located (via findTexSlot).
// srgb=true → GL_SRGB8_ALPHA8 (color textures: BaseColor/Diffuse/
// Emissive); srgb=false → GL_RGBA (data textures: Normal/MetallicRoughness/
// Occlusion/Specular — linear space, no driver decode).
// `movie` (when non-null) routes Source::Movie refs through the MovieDecoder seam.
// §18.4.7 RenderedTexture targets, keyed by TextureRef::rendered.node: the
// image last drawn (kept across frames), or none before the first draw.
std::unordered_map<const void *, GLuint> gRenderedTextures;

GLuint resolveTexRef(const ex::TextureRef *pick, TextureCache &caches,
                     const ex::AssetResolver &resolver, bool srgb,
                     MovieState *movie) {
  if (!pick) return 0;
  if (pick->source == ex::TextureRef::Source::Rendered) {
    auto found = gRenderedTextures.find(pick->rendered.node);
    return found == gRenderedTextures.end() ? 0 : found->second;
  }
  TextureCacheFormat &cache = caches.format(srgb);

  // §33 3D textures sample through the stage combiner's sampler3D
  // (resolveVolumeTex), not a 2D texture.
  if (pick->source == ex::TextureRef::Source::Tex3D) return 0;

  // MovieTexture (ADR-0041): decode this frame's image via the MovieDecoder seam
  // and upload it. Pending holds the cached frame; Failed falls
  // through the url fallback list (and ultimately to the white fallback).
  if (pick->source == ex::TextureRef::Source::Movie) {
    if (!movie || pick->url.empty()) return 0;
    const auto &base = pick->baseUrl.empty() ? movie->rootBase : pick->baseUrl;
    auto [entry, inserted] = movie->directories.try_emplace(base);
    auto &directory = entry->second;
    if (inserted)
      directory.decoder = x3d::runtime::io::plmpeg::makePlMpegMovieDecoder(makeLocalFileResolver(base));
    const auto owner = pick->sourceNode.lock();
    auto *node = dynamic_cast<x3d::nodes::MovieTexture *>(owner.get());
    const double time = node && movie->timing ? movie->timing->movieFrameTime(*node) : 0.0;
    std::size_t chosen;
    const auto result = ex::decodeMovieCandidates(directory.decoder, pick->url, time,
                                                   &chosen, MovieState::kMaxSide);
    if (result.failed()) return 0;
    const auto &url = pick->url[chosen];
    const std::size_t format = srgb ? 1 : 0;
    if (result.pending()) {
      const auto cached = directory.textures.find(url);
      return cached == directory.textures.end() ? 0 : cached->second[format];
    }
    if (node && movie->context && std::isfinite(result.durationSeconds) &&
        result.durationSeconds > 0.0 && result.durationSeconds != node->getDuration_changed())
      x3d::runtime::reportMovieDuration(*movie->context, *node, result.durationSeconds);
    GLuint &texture = directory.textures[url][format];
    texture = uploadMovieFrame(texture, result.frame, pick->repeatS, pick->repeatT, srgb);
    return texture;
  }

  if (pick->source == ex::TextureRef::Source::Inline) {
    const std::string key = contentKey(pick->inlinePixels) +
                            samplerKey(pick->extSampler, pick->sampler.generateMipmaps);
    auto it = cache.byInlineNode.find(key);
    if (it != cache.byInlineNode.end()) return it->second;
    GLuint tex = uploadInlineSFImage(pick->inlinePixels, pick->extSampler,
                                     pick->sampler.generateMipmaps, srgb);
    cache.byInlineNode[key] = tex; // cache even 0 (a bad inline image won't fix).
    return tex;
  }

  if (pick->source != ex::TextureRef::Source::Url || pick->url.empty()) return 0;
  const std::string sampling = samplerKey(pick->extSampler, pick->sampler.generateMipmaps);
  // The same url in two documents can name two files.
  const std::string document = pick->baseUrl + "\n";

  // Use resolved pixels first, sharing the upload by URL. Pending URLs retry
  // next frame; unresolved pixels fall through to the encoded-byte path.
  if (pick->resolvedPixels.ready() && !pick->resolvedPixels.pixels->rgba.empty()) {
    const std::string key = document + pick->url.front() + sampling;
    auto it = cache.byUrl.find(key);
    if (it != cache.byUrl.end()) return it->second;
    const ex::TexturePixels &p = *pick->resolvedPixels.pixels;
    GLuint tex = uploadGlTexture(p.rgba.data(), static_cast<int>(p.width),
                                 static_cast<int>(p.height), pick->extSampler,
                                 pick->sampler.generateMipmaps, srgb);
    cache.byUrl[key] = tex;
    return tex;
  }
  if (pick->resolvedPixels.pending())
    return 0; // not ready this frame: leave it uncached and retry on the next.

  // Source::Url: try each url in the list as an ordered fallback.
  for (const std::string &url : pick->url) {
    if (url.empty()) continue;
    const std::string key = document + url + sampling;
    auto it = cache.byUrl.find(key);
    if (it != cache.byUrl.end()) return it->second; // hit (incl. cached-failed 0).

    if (!resolver) { cache.byUrl[key] = 0; continue; }
    ex::AssetResult res = resolver(url, ex::AssetKind::Texture);
    if (res.pending()) return 0; // leave it uncached and retry on the next frame.
    if (res.failed() || res.bytes.empty()) { cache.byUrl[key] = 0; continue; }

    int w = 0, h = 0, comp = 0;
    // No vertical flip: X3D texcoords are bottom-left = GL; a reflexive flip
    // would flip the texture a second time.
    stbi_set_flip_vertically_on_load(0);
    unsigned char *px = stbi_load_from_memory(res.bytes.data(),
                                              static_cast<int>(res.bytes.size()),
                                              &w, &h, &comp, 4);
    if (!px) { cache.byUrl[key] = 0; continue; }
    GLuint tex = uploadGlTexture(px, w, h, pick->extSampler,
                                 pick->sampler.generateMipmaps, srgb);
    stbi_image_free(px);
    cache.byUrl[key] = tex;
    return tex;
  }
  return 0;
}

namespace {

// Decoded RGBA8 for one 2D face of a cube map: inline pixels, the SDK's
// resolved pixels, or the asset resolver plus stb_image. Sets `pending` when
// the resolver has not delivered yet.
bool decodeFacePixels(const ex::TextureRef &ref, const ex::AssetResolver &resolver,
                      int &w, int &h, std::vector<unsigned char> &rgba, bool &pending) {
  if (ref.source == ex::TextureRef::Source::Inline) {
    rgba = sfImageRGBA(ref.inlinePixels);
    w = ref.inlinePixels.width;
    h = ref.inlinePixels.height;
    return !rgba.empty();
  }
  if (ref.source != ex::TextureRef::Source::Url) return false;
  if (ref.resolvedPixels.ready() && !ref.resolvedPixels.pixels->rgba.empty()) {
    const ex::TexturePixels &p = *ref.resolvedPixels.pixels;
    w = static_cast<int>(p.width);
    h = static_cast<int>(p.height);
    rgba.assign(p.rgba.begin(), p.rgba.end());
    return true;
  }
  if (ref.resolvedPixels.pending()) { pending = true; return false; }
  for (const std::string &url : ref.url) {
    if (url.empty() || !resolver) continue;
    ex::AssetResult res = resolver(url, ex::AssetKind::Texture);
    if (res.pending()) { pending = true; return false; }
    if (res.failed() || res.bytes.empty()) continue;
    int comp = 0;
    stbi_set_flip_vertically_on_load(0);
    unsigned char *px = stbi_load_from_memory(res.bytes.data(),
                                              static_cast<int>(res.bytes.size()),
                                              &w, &h, &comp, 4);
    if (!px) continue;
    rgba.assign(px, px + static_cast<std::size_t>(w) * h * 4);
    stbi_image_free(px);
    return true;
  }
  return false;
}

// Upload six equal RGBA8 layers as a clamped, linear-filtered 2D array.
GLuint uploadCubeLayers(const unsigned char *layers, int w, int h, bool srgb) {
  GLuint tex = 0;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_2D_ARRAY, tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, w, h, 6, 0,
               GL_RGBA, GL_UNSIGNED_BYTE, layers);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
  return tex;
}

// Each TextureRef reachable from a material (MultiTexture stages and cube
// faces included).
template <typename F>
void forEachTextureRef(const std::vector<ex::TextureRef> &refs, F &&f) {
  for (const ex::TextureRef &r : refs) {
    f(r);
    forEachTextureRef(r.multiStages, f);
    forEachTextureRef(r.cubeFaces, f);
  }
}
template <typename F> void forEachTextureRef(const ex::MaterialDesc &m, F &&f) {
  forEachTextureRef(m.textures, f);
  if (m.backMaterial) forEachTextureRef(m.backMaterial->textures, f);
}

// Each TextureRef an item draws with: its material's and its author shader
// fields'.
template <typename F> void forEachTextureRef(const ex::RenderItem &it, F &&f) {
  forEachTextureRef(it.material, f);
  if (it.shaderProgram)
    for (const ex::ShaderFieldBinding &field : it.shaderProgram->fields)
      forEachTextureRef(field.textures, f);
}

} // namespace

// §34.4.2: whether an item uses the GeneratedCubeMapTexture `node`.
bool usesGeneratedCube(const ex::RenderItem &it, const void *node) {
  if (!node) return false;
  bool uses = false;
  forEachTextureRef(it, [&](const ex::TextureRef &r) {
    uses = uses || r.generatedCube.node == node;
  });
  return uses;
}

// A §34 cube map as a six-layer GL_TEXTURE_2D_ARRAY in TextureRef::cubeFaces
// order (front, back, left, right, top, bottom), which multitexture.glsl
// sampleCubeFaces indexes by direction. ImageCubeMapTexture (no cubeFaces):
// the SDK-resolved six-layer image (TexturePixels::layers). Composed
// (§34.4.1): each face decoded; §34.2.2 requires equal square faces, so a face
// of another size is resampled (nearest) to the largest, and a missing or
// undecodable face is white. Faces are clamped (§34.4.1 ignores repeatS/T).
// Returns 0 while anything is pending or when an image is not a cube.
GLuint resolveCubeTex(const ex::TextureRef &cube, TextureCache &caches,
                      const ex::AssetResolver &resolver, bool srgb) {
  if (cube.source != ex::TextureRef::Source::Cube) return 0;
  TextureCacheFormat &cache = caches.format(srgb);
  if (cube.cubeFaces.empty()) {
    if (cube.url.empty() || !cube.resolvedPixels.ready()) return 0;
    const ex::TexturePixels &p = *cube.resolvedPixels.pixels;
    const std::string key = "image:" + cube.baseUrl + "\n" + cube.url.front();
    if (auto it = cache.byCube.find(key); it != cache.byCube.end()) return it->second;
    GLuint tex = 0;
    if (p.layers == 6 && p.rgba.size() >= static_cast<std::size_t>(p.width) * p.height * 24)
      tex = uploadCubeLayers(p.rgba.data(), static_cast<int>(p.width),
                             static_cast<int>(p.height), srgb);
    cache.byCube[key] = tex;
    return tex;
  }
  std::string key;
  for (const ex::TextureRef &face : cube.cubeFaces) {
    if (face.source == ex::TextureRef::Source::Inline)
      key += std::to_string(reinterpret_cast<std::uintptr_t>(&face.inlinePixels));
    else if (!face.url.empty())
      key += face.baseUrl + "\n" + face.url.front();
    key += '|';
  }
  if (auto it = cache.byCube.find(key); it != cache.byCube.end()) return it->second;
  struct Face { int w = 0, h = 0; std::vector<unsigned char> rgba; };
  Face faces[6];
  int size = 1;
  for (std::size_t i = 0; i < 6 && i < cube.cubeFaces.size(); ++i) {
    bool pending = false;
    if (!decodeFacePixels(cube.cubeFaces[i], resolver, faces[i].w, faces[i].h,
                          faces[i].rgba, pending)) {
      if (pending) return 0; // retry next frame, uncached.
      faces[i] = {};
    }
    size = std::max({size, faces[i].w, faces[i].h});
  }
  std::vector<unsigned char> layers(static_cast<std::size_t>(size) * size * 4 * 6, 255);
  for (int f = 0; f < 6; ++f) {
    if (faces[f].rgba.empty()) continue;
    for (int y = 0; y < size; ++y)
      for (int x = 0; x < size; ++x) {
        const int sx = x * faces[f].w / size, sy = y * faces[f].h / size;
        std::copy_n(&faces[f].rgba[(static_cast<std::size_t>(sy) * faces[f].w + sx) * 4], 4,
                    &layers[((static_cast<std::size_t>(f) * size + y) * size + x) * 4]);
      }
  }
  GLuint tex = uploadCubeLayers(layers.data(), size, size, srgb);
  cache.byCube[key] = tex;
  return tex;
}

GLuint CubeMapConverter::fromLayers(GLuint layers, bool dynamic, int frame) {
  if (!layers) return 0;
  auto it = cubes_.find(layers);
  if (it != cubes_.end() && (!dynamic || it->second.frame == frame)) return it->second.tex;
  GLint size = 0, format = 0;
  glBindTexture(GL_TEXTURE_2D_ARRAY, layers);
  glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_WIDTH, &size);
  glGetTexLevelParameteriv(GL_TEXTURE_2D_ARRAY, 0, GL_TEXTURE_INTERNAL_FORMAT, &format);
  if (size <= 0 || !program()) return 0;
  Entry &e = cubes_[layers];
  if (!e.tex || e.size != size || e.format != format) {
    if (e.tex) glDeleteTextures(1, &e.tex);
    glGenTextures(1, &e.tex);
    glBindTexture(GL_TEXTURE_CUBE_MAP, e.tex);
    for (int f = 0; f < 6; ++f)
      glTexImage2D(static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f), 0, format, size,
                   size, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    for (GLenum w : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
      glTexParameteri(GL_TEXTURE_CUBE_MAP, w, GL_CLAMP_TO_EDGE);
    e.size = size;
    e.format = format;
  }
  e.frame = frame;
  convert(layers, e.tex, size, format == GL_SRGB8_ALPHA8);
  return e.tex;
}

// An opaque white cube map, for a samplerCube with no usable cube.
GLuint CubeMapConverter::white() {
  if (!white_) {
    const unsigned char px[4] = {255, 255, 255, 255};
    glGenTextures(1, &white_);
    glBindTexture(GL_TEXTURE_CUBE_MAP, white_);
    for (int f = 0; f < 6; ++f)
      glTexImage2D(static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f), 0, GL_RGBA8, 1, 1,
                   0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  return white_;
}

void CubeMapConverter::release() {
  for (auto &kv : cubes_) glDeleteTextures(1, &kv.second.tex);
  cubes_.clear();
  if (white_) glDeleteTextures(1, &white_);
  if (program_) glDeleteProgram(program_);
  if (fbo_) glDeleteFramebuffers(1, &fbo_);
  if (vao_) glDeleteVertexArrays(1, &vao_);
  white_ = program_ = fbo_ = vao_ = 0;
}

GLuint CubeMapConverter::program() {
  if (program_ || failed_) return program_;
  static const char *kVert = R"(#version 330 core
void main() {
  vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
  gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
})";
  // GL face directions follow the cube-map selection table (+X, -X, +Y,
  // -Y, +Z, -Z); the X3D face lookup is multitexture.glsl cubeFaceCoord.
  static const char *kFrag = R"(#version 330 core
uniform sampler2DArray uLayers;
uniform int uFace;
uniform int uSize;
out vec4 FragColor;
void main() {
  vec2 st = gl_FragCoord.xy / float(uSize) * 2.0 - 1.0;
  float sc = st.x, tc = st.y;
  vec3 d = uFace == 0 ? vec3(1.0, -tc, -sc) : uFace == 1 ? vec3(-1.0, -tc, sc)
         : uFace == 2 ? vec3(sc, 1.0, tc)   : uFace == 3 ? vec3(sc, -1.0, -tc)
         : uFace == 4 ? vec3(sc, -tc, 1.0)  : vec3(-sc, -tc, -1.0);
  vec3 a = abs(d);
  vec2 uv;
  float layer;
  if (a.z >= a.x && a.z >= a.y) {
    uv = d.z < 0.0 ? vec2(d.x, d.y) / a.z : vec2(-d.x, d.y) / a.z;
    layer = d.z < 0.0 ? 0.0 : 1.0;
  } else if (a.x >= a.y) {
    uv = d.x > 0.0 ? vec2(d.z, d.y) / a.x : vec2(-d.z, d.y) / a.x;
    layer = d.x > 0.0 ? 3.0 : 2.0;
  } else {
    uv = d.y > 0.0 ? vec2(d.x, d.z) / a.y : vec2(d.x, -d.z) / a.y;
    layer = d.y > 0.0 ? 4.0 : 5.0;
  }
  ivec2 texel = clamp(ivec2((uv * 0.5 + 0.5) * float(uSize)), ivec2(0), ivec2(uSize - 1));
  FragColor = texelFetch(uLayers, ivec3(texel, int(layer)), 0);
})";
  const GLuint vs = compileShader(GL_VERTEX_SHADER, kVert, "cube-convert.vert");
  const GLuint fs = compileShader(GL_FRAGMENT_SHADER, kFrag, "cube-convert.frag");
  if (vs && fs) program_ = linkProgram(vs, fs);
  if (vs) glDeleteShader(vs);
  if (fs) glDeleteShader(fs);
  failed_ = program_ == 0;
  if (program_) {
    glGenFramebuffers(1, &fbo_);
    glGenVertexArrays(1, &vao_);
  }
  return program_;
}

void CubeMapConverter::convert(GLuint layers, GLuint cube, int size, bool srgb) {
  GLint prevFbo = 0, prevProg = 0, prevVao = 0, prevUnit = 0, vp[4] = {};
  glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
  glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
  glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
  glGetIntegerv(GL_ACTIVE_TEXTURE, &prevUnit);
  glGetIntegerv(GL_VIEWPORT, vp);
  const GLenum caps[] = {GL_DEPTH_TEST, GL_BLEND, GL_CULL_FACE, GL_SCISSOR_TEST,
                         GL_FRAMEBUFFER_SRGB};
  GLboolean enabled[5];
  for (int i = 0; i < 5; ++i) {
    enabled[i] = glIsEnabled(caps[i]);
    glDisable(caps[i]);
  }
  if (srgb) glEnable(GL_FRAMEBUFFER_SRGB); // re-encode the decoded fetch
  glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
  glViewport(0, 0, size, size);
  glUseProgram(program_);
  glBindVertexArray(vao_);
  glActiveTexture(GL_TEXTURE0);
  GLint prevArray = 0;
  glGetIntegerv(GL_TEXTURE_BINDING_2D_ARRAY, &prevArray);
  glBindTexture(GL_TEXTURE_2D_ARRAY, layers);
  glUniform1i(glGetUniformLocation(program_, "uLayers"), 0);
  glUniform1i(glGetUniformLocation(program_, "uSize"), size);
  for (int f = 0; f < 6; ++f) {
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           static_cast<GLenum>(GL_TEXTURE_CUBE_MAP_POSITIVE_X + f), cube, 0);
    glUniform1i(glGetUniformLocation(program_, "uFace"), f);
    glDrawArrays(GL_TRIANGLES, 0, 3);
  }
  glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X,
                         0, 0);
  glBindTexture(GL_TEXTURE_2D_ARRAY, static_cast<GLuint>(prevArray));
  glActiveTexture(static_cast<GLenum>(prevUnit));
  glBindVertexArray(static_cast<GLuint>(prevVao));
  glUseProgram(static_cast<GLuint>(prevProg));
  glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(prevFbo));
  glViewport(vp[0], vp[1], vp[2], vp[3]);
  for (int i = 0; i < 5; ++i)
    if (enabled[i]) glEnable(caps[i]);
    else glDisable(caps[i]);
}

// An opaque white 1x1x1 GL_TEXTURE_3D, for a sampler3D with no usable volume.
GLuint whiteVolumeTex() {
  static GLuint tex = 0;
  if (!tex) {
    const unsigned char px[4] = {255, 255, 255, 255};
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_3D, tex);
    glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, 1, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
  }
  return tex;
}

// A §33 3D texture (PixelTexture3D, ImageTexture3D, ComposedTexture3D) as a
// GL_TEXTURE_3D built from ex::volumeOf. Cached by url, slice keys or the
// ref's voxel buffer; 0 while an ImageTexture3D or a slice is still pending
// (retried, uncached) or when the ref holds no volume. The wrap modes follow
// boundary modes and are set at each bind (bindVolumeTex).
GLuint resolveVolumeTex(const ex::TextureRef &ref, TextureCache &caches, bool srgb) {
  if (ref.source != ex::TextureRef::Source::Tex3D) return 0;
  TextureCacheFormat &cache = caches.format(srgb);
  std::string key;
  if (!ref.tex3dSlices.empty()) {
    key = "slices:";
    for (const ex::TextureRef &s : ref.tex3dSlices) {
      if (s.source == ex::TextureRef::Source::Inline)
        key += contentKey(s.inlinePixels);
      else if (!s.url.empty())
        key += s.baseUrl + "\n" + s.url.front();
      key += '|';
    }
  } else if (!ref.url.empty()) {
    key = "url:" + ref.baseUrl + "\n" + ref.url.front();
  } else {
    key = "voxels:" + contentKey(ref.tex3d.texels, ref.tex3d.width, ref.tex3d.height,
                                 ref.tex3d.depth * 16 + ref.tex3d.numComponents);
  }
  if (auto it = cache.byVolume.find(key); it != cache.byVolume.end()) return it->second;
  const auto volume = ex::volumeOf(ref);
  if (!volume) {
    const bool pending = !ref.url.empty() ? ref.resolvedPixels.pending()
                                          : std::any_of(ref.tex3dSlices.begin(),
                                                        ref.tex3dSlices.end(),
                                                        [](const ex::TextureRef &s) {
                                                          return s.resolvedPixels.pending();
                                                        });
    if (!pending) cache.byVolume[key] = 0;
    return 0;
  }
  GLuint tex = 0;
  glGenTextures(1, &tex);
  glBindTexture(GL_TEXTURE_3D, tex);
  glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
  glTexImage3D(GL_TEXTURE_3D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8,
               static_cast<GLsizei>(volume->width), static_cast<GLsizei>(volume->height),
               static_cast<GLsizei>(volume->depth), 0, GL_RGBA, GL_UNSIGNED_BYTE,
               volume->rgba.data());
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
  glBindTexture(GL_TEXTURE_3D, 0);
  cache.byVolume[key] = tex;
  return tex;
}

// Bind `tex` on `unit` (the 3D-texture unit by default) with `ref`'s per-axis
// wrap modes.
void bindVolumeTex(GLuint tex, const ex::TextureRef &ref, int unit) {
  glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + unit));
  glBindTexture(GL_TEXTURE_3D, tex);
  if (!tex) return;
  const ex::ExtendedSamplerParams &s = ref.extSampler;
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_S, glWrap(s, s.boundaryModeS));
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_T, glWrap(s, s.boundaryModeT));
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_WRAP_R, glWrap(s, s.boundaryModeR));
  const float border[4] = {s.borderColor.r, s.borderColor.g, s.borderColor.b, s.borderColor.a};
  glTexParameterfv(GL_TEXTURE_3D, GL_TEXTURE_BORDER_COLOR, border);
  const ex::MagFilter f = ref.extSampler.magnificationFilter;
  const GLint mag =
      f == ex::MagFilter::NearestPixel || f == ex::MagFilter::Fastest ? GL_NEAREST : GL_LINEAR;
  glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, mag);
}

} // namespace poc::detail
