// Extract §18 texture transforms, sampler descriptors and coordinate generators.
// Authored TextureCoordinate values take precedence over default projections;
// TextureTransform is baked into mesh UVs.
#ifndef X3D_RUNTIME_EXTRACT_TEXTURE_EXTRACT_HPP
#define X3D_RUNTIME_EXTRACT_TEXTURE_EXTRACT_HPP

#include "RenderItem.hpp"
#include "Texture3D.hpp"
#include "TextureResolver.hpp"
#include "TextureTransform2D.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime { class UrlRefreshSystem; }

namespace x3d::runtime::extract {

namespace texextract {

// Read an SFEnum field as its X3D token string (FieldRead.hpp enumToken).
std::string enumToken(const x3d::nodes::X3DNode &n, const char *name,
                      const std::string &dflt);

// §18.4.9 Table 18.7 — TextureProperties boundary-mode token -> BoundaryMode.
BoundaryMode boundaryModeFromToken(const std::string &t);

// §18.4.9 Table 18.8 — magnification filter token -> MagFilter.
MagFilter magFilterFromToken(const std::string &t);

// §18.4.9 Table 18.9 — minification filter token -> MinFilter.
MinFilter minFilterFromToken(const std::string &t);

// §18.4.9 Table 18.9 — textureCompression token -> TextureCompression.
TextureCompression compressionFromToken(const std::string &t);

// §18.4.8 Table 18.6 — TextureCoordinateGenerator mode token -> TexCoordGenMode.
TexCoordGenMode genModeFromToken(const std::string &t);

} // namespace texextract

TextureTransform2DParams textureTransformParamsOfNode(const x3d::nodes::X3DNode &tt);

std::vector<TextureTransform2DParams>
textureTransformParamsListOfNode(const x3d::nodes::X3DNode &tt);

std::vector<TextureTransform2DParams>
textureTransformParamsListOf(const x3d::nodes::X3DNode *appearance);

// Appearance transforms apply to surface-map coordinates. Glyph UVs locate
// rectangles in a host atlas and must survive the bake verbatim.
void applyTextureTransformsToMesh(
    MeshData &mesh, const std::vector<TextureTransform2DParams> &params);

// Each row identifies the authored coordinate set and its transform. The
// first rows retain positional channels; a named material slot can reuse one
// or select an additional row when its coordinate and transform differ.
struct TextureCoordinateBake {
  std::size_t source;
  TextureTransform2DParams transform;
};

MFNode textureTransformNodes(const X3DNode *appearance);

std::size_t textureTransformIndex(const MFNode &transforms, bool positional,
                                  int channel, std::string_view mapping);

std::vector<TextureCoordinateBake>
planTextureCoordinateBake(const MeshData &mesh, MaterialDesc &material,
                          const X3DNode *appearance);

void bakeTextureCoordinates(MeshData &mesh,
                            const std::vector<TextureCoordinateBake> &plan);

// pixelTexture3DDesc — decode a PixelTexture3D.image MFInt32 (§33.4.3) into a
// Texture3DDesc. Wire form: numComponents, width, height, depth, then
// width*height*depth pixel values; each pixel packs numComponents bytes as one
// integer, unpacked MSB-first into component bytes (identical to SFImage /
// parseImageFrom). numComponents is clamped to [0,4]; the pixel loop is bounded
// by both the claimed count and the token stream, so a hostile image cannot
// over-allocate. A short/empty image yields a zero-size descriptor.
Texture3DDesc pixelTexture3DDesc(const std::vector<int> &image);

// extendedSamplerOf — resolve a texture node's §18.4.9 sampler state.
//
//   * No TextureProperties: repeatS/T read off the texture node; boundary modes
//     DERIVE from them (Repeat <-> repeat==TRUE, ClampToEdge otherwise, §18.2.3);
//     filters Default; no mipmaps; isotropic.
//   * With TextureProperties (non-null): boundaryModeS/T + filters + generate
//     MipMaps + anisotropicDegree GOVERN; repeatS/T are kept for legacy consumers
//     but the boundary enums are authoritative (§18.4.9). repeatS/T are also
//     back-derived from the boundary modes so a legacy bool-only consumer still
//     sees a sensible REPEAT vs non-REPEAT value.
ExtendedSamplerParams extendedSamplerOf(const std::shared_ptr<x3d::nodes::X3DNode> &texNode);

// texCoordGenOf — when a geometry node's texCoord field is a
// TextureCoordinateGenerator, surface the mode+parameter as a TexCoordGenDesc
// (§18.4.8). The renderer computes the actual per-vertex UVs from view state.
// Sets *has=true only when a generator is present; otherwise *has=false and the
// returned (default-Sphere) descriptor must be ignored.
TexCoordGenDesc texCoordGenOf(const x3d::nodes::X3DNode *geom, bool *has,
                              int channel = 0);

// resolveTextureRefs — thread the embedder's TextureResolver onto each ref's
// resolvedPixels. The caller applies the MFString fallback order: try each URL
// in order and keep the `FIRST` Ready (or Pending) result; only when every URL
// Fails does the ref stay Failed. Source::Inline (PixelTexture) and Source::Movie
// never go through the resolver (Inline is decoded from inlinePixels; Movie is
// descriptor-only) — their resolvedPixels stays makeFailed().
//
// At least one callback must be valid; resolverWithBase takes precedence.
// The default makeNullTextureResolver() supplies the white-fallback PoC path.
//
// `memo` (optional, ADR-0045) de-duplicates resolves by URL, plus baseUrl
// when resolverWithBase is supplied. Decoding is the most expensive thing at
// this seam and one URL is routinely shared by many
// placements, so the extractor threads a per-snapshot memo through and N
// placements of one textured DEF'd Shape cost one embedder call and one shared
// buffer instead of N of each.
//
// `stale` (optional) holds Ready surfaces a §9.3.2 autoRefresh has retired
// from `memo`: the refreshed url is asked again, and while it answers Pending
// or Failed the previous surface stays on the ref, so a refresh never blanks a
// texture. A Ready answer replaces the stale entry.
//
// only Ready results are memoized, deliberately. Pending means "not decoded yet,
// retry on a later frame" — caching it would freeze the retry and the texture
// would never appear. Failed is likewise re-offered, so a resolver that recovers
// (a late mount, a warmed cache) is not permanently written off. Neither carries
// pixel payload, so re-offering them costs nothing that matters.
// Volume refs require a single 3D payload. Separate their cache entries from
// surface refs so both can interpret a resolver result for the same URL.
std::string textureMemoKey(const std::string &url, const TextureRef &ref,
                           bool withBase);

void resolveTextureRefs(
    std::vector<TextureRef> &refs, const TextureResolver &resolver,
    std::unordered_map<std::string, TexturePixelResult> *memo = nullptr,
    const TextureResolverWithBase &resolverWithBase = {},
    std::unordered_map<std::string, TexturePixelResult> *stale = nullptr,
    const UrlRefreshSystem *refresh = nullptr);

// §33.4.6/§33.4.7: transform the column vector (s, t, r, 1).
// TextureTransform3D follows the numbered order in §33.4.6 and extends the
// §18.4.10 equation, Tc' = -C x S x R x C x T x Tc, to three dimensions.
// TextureTransformMatrix3D supplies the matrix directly.
SFMatrix4f texture3DMatrixOf(const x3d::nodes::X3DNode &tt);

// Select a named material transform (§12.2.4.2) or a positional Appearance
// stage (§18.4.5). A sole child acts like a standalone transform.
SFMatrix4f texture3DMatrixForAppearance(const X3DNode *appearance,
                                        int stage,
                                        std::string_view mapping = {});

// Attach coordinate mapping, generators, and their transforms to material refs.
void enrichTextureRefs(
    std::vector<TextureRef> &refs,
    const x3d::nodes::X3DNode *geom,
    const x3d::nodes::X3DNode *appearance = nullptr, bool pointSprite = false);

} // namespace x3d::runtime::extract
#endif // X3D_RUNTIME_EXTRACT_TEXTURE_EXTRACT_HPP
