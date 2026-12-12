// Renderer-facing descriptors. Placement identity is per path; geometry and
// material content may be shared. RenderDelta is the authoritative change channel.
#ifndef X3D_RUNTIME_EXTRACT_RENDERITEM_HPP
#define X3D_RUNTIME_EXTRACT_RENDERITEM_HPP

#include "Aabb.hpp"
#include "FontMetrics.hpp"
#include "Mat4.hpp"
#include "PackedMesh.hpp"
#include "Ray.hpp"
#include "Splats.hpp"
#include "TextureResolver.hpp"
#include "TextureTransform2D.hpp"
#include "Topology.hpp"
#include "Vec3.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "X3DFieldValue.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes { class X3DNode; } // forward decl; descriptors key side-table identity by raw ptr.

namespace x3d::runtime::extract {

using x3d::nodes::X3DNode;

// PathKey — the per-path identity of a renderable placement.
//
// A PathKey is the full root..leaf chain of node pointers leading to a
// geometry-bearing Shape. Identity is the entire vector compared element-wise:
// two PathKeys are equal iff they are the same length and every node pointer
// matches. The hash below is a hashmap bucket key only — it is intentionally
// lossy and must never be used as identity (a hash collision must fall through
// to full-vector equality, never alias two distinct placements). This closes
// the hash-collision-aliasing flaw from the design review.
using PathKey = std::vector<const X3DNode *>;

// Full-vector equality functor for use as an unordered_map KeyEqual.
struct PathKeyEqual {
  bool operator()(const PathKey &a, const PathKey &b) const {
    return a == b; // std::vector::operator== is element-wise, length-checked.
  }
};

// Bucket-only hash. not identity — combines the pointer chain into a bucket
// index; collisions are resolved by PathKeyEqual.
struct PathKeyHash {
  std::size_t operator()(const PathKey &p) const {
    std::size_t h = 1469598103934665603ull; // FNV-ish seed
    for (const X3DNode *n : p) {
      std::size_t x = std::hash<const X3DNode *>{}(n);
      h ^= x + 0x9e3779b97f4a7c15ull + (h << 6) + (h >> 2);
    }
    return h;
  }
};

// RenderItemId — a dense uint32 handle into the extractor's path-interning
// table. Stable across frames while topology is stable. not a raw hash and not
// a pointer: it is an opaque dense index the consumer can use as an array key.
// Structural replacement/fullSnapshot resets the baseline and may reuse IDs.
using RenderItemId = std::uint32_t;
inline constexpr RenderItemId kInvalidRenderItemId = 0xFFFFFFFFu;

// GeomId — content identity of a mesh. Two placements with an equal GeomId
// reference identical geometry content (upload-once / instance-N). contentVersion
// is opaque: it distinguishes TextureTransform-baked / HAnimSegment-deformed
// variants of one node as well as later content revisions. Do not interpret it
// as a field-write count or require +1 arithmetic. A full baseline resets it.
struct GeomId {
  const X3DNode *node = nullptr;
  std::uint32_t contentVersion = 0;

  bool operator==(const GeomId &o) const {
    return node == o.node && contentVersion == o.contentVersion;
  }
  bool operator!=(const GeomId &o) const { return !(*this == o); }
};

// Bucket-only hash for GeomId (consumer GpuMesh caches key on this).
struct GeomIdHash {
  std::size_t operator()(const GeomId &g) const {
    std::size_t h = std::hash<const X3DNode *>{}(g.node);
    h ^= static_cast<std::size_t>(g.contentVersion) + 0x9e3779b97f4a7c15ull +
         (h << 6) + (h >> 2);
    return h;
  }
};

// Geometry stays in its local frame; RenderItem supplies the per-path transform.
// Indices are always populated, including the trivial run for expanded meshes.
// UVs use a bottom-left origin without a V flip.
// Lines use consecutive index pairs; points use one index per vertex.
// Without normals, use an unlit shader and omit normal-matrix/light uniforms.
// Lines and points with authored normals can be lit (§11.2.2.5); all line/point
// meshes disable culling with solid=false.
struct MeshData {
  std::vector<SFVec3f> positions;
  std::vector<std::uint32_t> indices; // always populated (0..N-1 when expanded).
  std::vector<SFVec3f> normals;
  // X3D 4.1 Tangent: the authored tangent of each emitted position, xyz plus
  // the bitangent sign in w (the glTF TANGENT layout). Parallel to `positions`
  // when the geometry's tangent node resolved for every corner; empty
  // otherwise (never generated).
  std::vector<SFVec4f> tangents;
  // Primary surface coordinates, or atlas coordinates for Text glyphs.
  std::vector<SFVec2f> texcoords;
  // Appearance texture coordinates, including the independent Text mapping.
  std::vector<std::vector<SFVec2f>> texcoordSets;
  // §33 TextureCoordinate3D / TextureCoordinate4D (divided by w): the authored
  // 3D texture coordinate of each emitted position, parallel to `positions`;
  // empty when the geometry has none. texCoords3Of() (Texture3D.hpp) supplies
  // the §33.2.4 default otherwise. `texcoords` keeps their (s, t).
  std::vector<SFVec3f> texcoords3;
  // Authored 3D channels in MultiTextureCoordinate order. Empty entries
  // preserve the positions of 2D and generated channels.
  std::vector<std::vector<SFVec3f>> texcoordSets3;
  std::vector<SFColorRGBA> colors;
  // §24.4.3 FogCoordinate: the authored fog depth of each emitted position, in
  // [0,1] (0 = unfogged, 1 = the fog colour), replacing the depth derived from
  // the viewer distance and visibilityRange. Parallel to `positions` when the
  // geometry's fogCoord holds depths; empty otherwise. A short list repeats
  // its last value; extra values are ignored.
  std::vector<float> fogDepths;

  // X3D §31.4.2 custom per-vertex streams. Values are vertex-major, with
  // `components` floats per emitted position; `name` is the shader attribute
  // name authored on the X3DVertexAttributeNode.
  struct VertexAttribute {
    std::string name;
    std::uint32_t components = 0;
    std::vector<float> values;
  };
  std::vector<VertexAttribute> vertexAttributes;

  // Source lattice id per expanded corner, e.g. row*xDim+col for height grids.
  // Smoothing uses these ids to recover adjacency without merging distinct
  // coincident vertices. Empty when the geometry has no shared lattice.
  std::vector<std::uint32_t> latticeIndex;
  // Source Coordinate and Normal indices for each expanded corner (§26.3.2).
  std::vector<std::uint32_t> sourceCoordIndex;
  std::vector<std::uint32_t> sourceNormalIndex;

  Topology topology = Topology::Triangles;
  bool ccw = true;        // winding: X3D default true (CCW front).
  bool solid = true;      // solid=true => back-face cullable.
  bool hasNormals = false;
  bool hasTangents = false; // `tangents` is parallel to `positions`.
  bool hasColors = false; // per-vertex Color present => OVERRIDES Material diffuse.
  // The colours come from a ColorRGBA node (or carry their own opacity, as
  // splats and particles do): their alpha replaces the material's
  // 1 - transparency. A Color node replaces only the colour and the alpha in
  // `colors` is a filler 1 (§17.2.2.3 applyColorPerVertex).
  bool colorsHaveAlpha = false;

  // set to true for meshes produced by the Text extraction
  // path (TextExtract.hpp). Each glyph is a quad: 4 positions in the XY plane
  // (Z=0, in the Text node's local frame), 4 atlas texcoords from
  // GlyphMetrics::{u0,v0,u1,v1}, 6 indices (two CCW triangles). Text consumers
  // bind the host atlas named by atlas; texcoords here are glyph-atlas UVs.
  bool isGlyphMesh = false;
  std::optional<GlyphAtlasId> atlas; // Present only for textured glyph meshes.
  std::uint64_t atlasRevision = 0;  // Revision within the SceneExtractor.

  // X3D 4.1 GaussianSplats (Splats.hpp): present only on the point mesh of a
  // GaussianSplats placement, parallel to `positions` (the splat centres).
  std::optional<SplatData> splats;

  // The geometry would exceed MeshBuildOptions::maxMeshVertices, so nothing
  // was built. SceneExtractor counts it in droppedForSize() and marks the
  // delta truncated.
  bool droppedForSize = false;
};

// MeshRef — shared, immutable handle to one MeshData (ADR-0045).
//
// A RenderItem is per-placement; a MeshData is per-content. N placements of one
// DEF'd geometry (the DEF/USE instancing shape, and the whole point of GeomId)
// share one MeshData allocation, so host RAM stays O(distinct content) rather
// than O(placements). Before this was a handle, 200 USEs of one 19,602-triangle
// IndexedFaceSet retained 493 MiB of duplicated vertex/index buffers and burned
// ~1.08 s re-tessellating identical content.
//
// immutable by contract (shared_ptr<const MeshData>): a mesh is never edited in
// place once emitted, because a co-owning placement would see the edit. The
// delta() geometry-change path therefore builds a NEW MeshData and bumps
// GeomId::contentVersion — which is exactly the signal a consumer's GeomId-keyed
// GPU cache already uses to orphan the stale buffer.
//
// never null on an emitted RenderItem: a Packed-geometry item (emitPacked) and a
// default-constructed RenderItem both point at the shared empty mesh, so
// `item.mesh->positions` is always safe to dereference without a null check.
using MeshRef = std::shared_ptr<const MeshData>;

// The single shared empty mesh. Used as the never-null default so consumers can
// dereference MeshRef unconditionally.
inline const MeshRef &emptyMeshRef() {
  static const MeshRef kEmpty = std::make_shared<const MeshData>();
  return kEmpty;
}

// An immutable packed payload, shared by every placement of one geometry node
// like MeshRef.
using PackedMeshRef = std::shared_ptr<const PackedMesh>;

// Use RenderItem::geometry_ext.is_packed() to select the packed payload here
// or the shared RenderItem::mesh AoS payload.
struct Geometry {
  enum class Kind { AoS, Packed };
  Kind kind = Kind::AoS;
  // Non-null when kind == Packed (binary geometry resolver); null otherwise.
  PackedMeshRef packed;
  bool is_packed() const { return kind == Kind::Packed; }
};

// Texture descriptor. URLs are surfaced verbatim; asset resolution (loading the
// bytes) is outside the SDK. descriptor-only for the first PoC (textures are M4).
struct SamplerParams {
  bool repeatS = true;
  bool repeatT = true;
  bool generateMipmaps = true;
  float anisotropicDegree = 1.0f;
  bool operator==(const SamplerParams &) const = default;
};

// §33 3D-texture descriptor. Carried by a TextureRef with
// source == Source::Tex3D. PixelTexture3D materialises the voxel bytes inline
// (same ownership/immutability rules as SFImage for the 2D PixelTexture):
// texels is width*height*depth*numComponents row-major component bytes.
// ComposedTexture3D leaves texels empty and carries one 2D ref per depth slice
// in TextureRef::tex3dSlices instead. ImageTexture3D (file-backed NRRD/DDS)
// carries its url and, once decoded, a volume in TextureRef::resolvedPixels
// (TexturePixels::depth slices). volumeOf() (Texture3D.hpp) gives any of the
// three as one RGBA8 volume.
struct Texture3DDesc {
  uint32_t width = 0;
  uint32_t height = 0;
  uint32_t depth = 0;
  uint32_t numComponents = 0;
  std::vector<uint8_t> texels; // populated for Source::Tex3D inline (PixelTexture3D)
  bool operator==(const Texture3DDesc &) const = default;
};

struct TextureRef {
  // Slot identifies the semantic role of a texture within a material.
  //
  // Color spaces for ORM channel packing:
  //   Slot          | Expected color space  | Notes
  // --------------|----------------------|
  //   BaseColor     | sRGB                 | Gamma-encoded; GPU samples & converts
  //   Emissive      | sRGB                 | Gamma-encoded
  //   Diffuse       | sRGB                 | Phong diffuse (sRGB)
  //   Normal        | Linear               | Tangent-space normal map (RGB linear)
  //   Occlusion     | Linear               | R channel only; G/B ignored
  //   MetallicRoughness | Linear           | ORM pack: R=occlusion, G=roughness,
  //                                        |   B=metallic (glTF §3.9.4 / X3D §17)
  //                                        |   One slot for the packed ORM texture;
  //                                        |   not split into separate R/G/B slots.
  //   Specular      | sRGB                 | Phong specular
  //   Shininess     | Linear               | Alpha modulates shininess
  //   Ambient       | Linear               | RGB modulates ambient
  //
  // Consumers must treat MetallicRoughness as a single packed ORM texture and
  // not request separate Metallic / Roughness / Occlusion textures from the same
  // image. The SDK emits exactly one MetallicRoughness TextureRef per packed map.
  enum class Slot {
    BaseColor,
    Normal,
    Emissive,
    Occlusion,
    MetallicRoughness,
    Specular,
    Diffuse,
    Shininess, // Material.shininessTexture (alpha modulates shininess)
    Ambient    // Material.ambientTexture (RGB modulates ambient)
  };
  enum class Source {
    Url,    // ImageTexture / url list — resolve outside the SDK.
    Inline, // PixelTexture — pixels carried inline below.
    Movie,  // MovieTexture — descriptor-only, not exercised by PoC.
    Multi,  // MultiTexture — stages in multiStages.
    Cube,   // ComposedCubeMapTexture (§34.4.1): six face refs in cubeFaces;
            // ImageCubeMapTexture (§34.4.3): url, no cubeFaces, and
            // resolvedPixels with layers = 6 once decoded;
            // GeneratedCubeMapTexture (§34.4.2): generatedCube, rendered by
            // the consumer.
    Buffer, // Reserved source value retained for existing consumers.
    Tex3D,  // §33 X3DTexture3DNode family: PixelTexture3D -> tex3d (inline
            //  voxel bytes); ComposedTexture3D -> tex3dSlices (2D refs per slice);
            //  ImageTexture3D -> url and resolvedPixels with depth slices.
            //  Appended so no existing enumerator value shifts.
    Rendered // RenderedTexture (§18.4.7, X3D 4.1): `rendered`, drawn by the
             // consumer from SceneExtractor::renderedTextures(). Appended last.
  };

  Slot slot = Slot::BaseColor;
  Source source = Source::Url;
  MFString url;            // verbatim; ordered fallback. Empty for Inline.
  bool repeatS = true;
  bool repeatT = true;
  SamplerParams sampler;
  SFImage inlinePixels{};  // PixelTexture content when source == Inline (zeroed:
                           // SFImage leaves width/height uninitialized).
  int channel = 0; // UV channel; initially the MultiTexture stage index.
  // True when the ref comes from Appearance.texture (itself or a MultiTexture
  // stage there), false for a material texture field. §33.2.4 generates the
  // bounding-box 3D default only for an Appearance.texture 3D texture (or the
  // first stage of a MultiTexture there): see texture3DBoxDefault().
  bool appearanceTexture = false;
  // True for a stage of a MultiTexture (§18.4.3), the only refs whose
  // multiMode .. multiAlpha were authored; other refs keep the defaults.
  bool multiStage = false;
  SFString multiMode = "MODULATE";
  SFString multiSource;
  SFString multiFunction;
  SFColor multiColor{1.0f, 1.0f, 1.0f};
  float multiAlpha = 1.0f;
  std::vector<TextureRef> multiStages;
  SFString texCoordMapping; // X3D v4 xxxTextureMapping label; empty = UV set 0.
  // Source::Cube only: the six face refs in the order front, back, left,
  // right, top, bottom (an unauthored face is a default Url ref, empty url).
  std::vector<TextureRef> cubeFaces;
  // Source::Cube from a GeneratedCubeMapTexture (§34.4.2): the consumer
  // renders the scene into the six faces (Figure 34.1 order) as the matching
  // SceneExtractor::generatedCubeMaps() entry describes (origin, users left
  // out, when to draw). `update` is the current none / NEXT_FRAME_ONLY /
  // always: re-render when it is not none, else keep the last faces.
  // GeneratedCubeMapSystem resets NEXT_FRAME_ONLY to none at the start of the
  // next frame. `node` identifies the texture across frames (the consumer's
  // render-target cache key); null when this is not a generated cube.
  //
  // Every Source::Cube ref is a world-fixed environment (ADR-0108): its
  // Figure 34.1 axes are the world axes (an EnvironmentLight's image cubes
  // use its environment frame instead). The (s, t, r) lookup direction is
  //   * the ref's TextureCoordinateGenerator vector (hasTexCoordGen):
  //     eye-space modes (CAMERASPACENORMAL, CAMERASPACEPOSITION,
  //     CAMERASPACEREFLECTIONVECTOR, COORD-EYE, NOISE-EYE, SPHERE-REFLECT)
  //     carried to world space by the inverse view rotation, object-space
  //     modes used as is;
  //   * else the mesh's TextureCoordinate3D / TextureCoordinate4D coordinates
  //     (MeshData::texcoords3) when authored, used as is;
  //   * else the camera-space reflection vector carried to world space.
  // texture3DMatrix (TextureTransform3D / TextureTransformMatrix3D) then maps
  // the direction (applyTexture3DMatrix). cubeLookupDirection() implements it.
  struct GeneratedCube {
    const X3DNode *node = nullptr;
    SFString update = "NONE";
    int size = 128;
    bool operator==(const GeneratedCube &) const = default;
  } generatedCube;

  // Source::Rendered: the RenderedTexture whose image this ref samples. The
  // consumer draws the matching SceneExtractor::renderedTextures() entry into
  // a width x height target (a depth image when depthMap) and samples it here;
  // until the first draw it samples the white fallback. `node` is the
  // render-target cache key; null when this is not a RenderedTexture.
  struct Rendered {
    const X3DNode *node = nullptr;
    int width = 128;
    int height = 128;
    bool depthMap = false;
    bool operator==(const Rendered &) const = default;
  } rendered;

  // §33 3D textures. repeatR is the third wrap axis (repeatS/T already
  // above; absent on 2D nodes, default true). Source::Tex3D carries either the
  // inline PixelTexture3D voxel descriptor (tex3d) or the ComposedTexture3D
  // depth-slice refs (tex3dSlices, one 2D TextureRef per slice in texture order).
  bool repeatR = true;
  Texture3DDesc tex3d;
  std::vector<TextureRef> tex3dSlices;
  // §33.4.4 TextureTransform3D / §33.4.5 TextureTransformMatrix3D of the
  // appearance, as the matrix applied to the column vector (s, t, r, 1), for
  // Source::Tex3D and Source::Cube refs; identity when there is none
  // (applyTexture3DMatrix in Texture3D.hpp).
  SFMatrix4f texture3DMatrix{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};

  // resolved decoded pixels, threaded by TextureExtract.hpp
  // after the embedder's TextureResolver callback returns. Starts as makeFailed()
  // (= PoC white-fallback behaviour when no resolver is wired).
  //
  // consumer contract:
  //   - If resolvedPixels.ready()  → upload resolvedPixels.pixels as the GPU
  //     texture (width/height/rgba are valid RGBA8 data).
  //   - If resolvedPixels.pending() → atlas not yet ready; render flat baseColor
  //     and retry next frame.
  //   - If resolvedPixels.failed()  → no decoded data; use white fallback or
  //     inlinePixels (for Source::Inline) as appropriate.
  //
  // Source::Inline textures are decoded directly from inlinePixels; the resolver
  // is never called for them and resolvedPixels remains makeFailed() for inline
  // sources — consumers must check source == Source::Inline first.
  TexturePixelResult resolvedPixels;
  // URL of this successful decode, empty while recycling a previous surface.
  std::string resolvedUrl;
  // A refresh can still be waiting for new pixels while the last surface is
  // available for drawing. The extractor retries it on later frames.
  bool refreshPending = false;

  // the full §18.4.9 sampler descriptor. Populated by
  // MaterialSystem::refOf() from the source texture node's
  // repeatS/T + TextureProperties (boundary/filter/mipmap/anisotropy). The legacy
  // SamplerParams `sampler` + repeatS/T bools above stay populated for existing
  // consumers; extSampler is the superset for a consumer that reads
  // TextureProperties. When no TextureProperties is present, extSampler's boundary
  // modes derive from repeatS/T (Repeat / ClampToEdge per §18.2.3).
  ExtendedSamplerParams extSampler;

  // §18.4.8 TextureCoordinateGenerator descriptor. When the
  // geometry's texCoord field was a TextureCoordinateGenerator (rather than an
  // explicit TextureCoordinate), hasTexCoordGen is true and texCoordGen carries
  // the mode+parameter so the renderer computes per-vertex UVs from view state.
  // Otherwise ordinary draws use MeshData::texcoords. Point sprites supply
  // their own footprint UVs.
  bool hasTexCoordGen = false;
  TexCoordGenDesc texCoordGen;
  // Applied by the consumer to generated coordinates and point sprite UVs.
  TextureTransform2DParams generatedTransform;

  // URL provenance. SceneExtractor fills baseUrl from the originating node,
  // falling back to its configured base. Movie consumers use it too. Neither
  // field changes the authored url list; sourceNode does not retain the scene.
  std::weak_ptr<X3DNode> sourceNode;
  std::string baseUrl;
  // §9.3.2 autoRefresh: how many times the source node's content has been
  // refreshed (UrlRefreshSystem::generation; 0 = never). The SDK re-resolves a
  // url texture itself; a host that decodes a MovieTexture, or caches a
  // texture by url, loads the url again when this changes.
  std::uint64_t refreshGeneration = 0;

  // Every member, with sourceNode compared by ownership and resolvedPixels by
  // status plus shared surface. Detects a record whose re-emitted descriptor
  // differs from the published one.
  bool operator==(const TextureRef &o) const;
};

// MaterialDesc — one tagged superset descriptor read reflection-generic by spec
// field name. Shared by value across RenderItems; not part of identity.
//
//   * MaterialModel selects how a consumer should interpret the fields: a Phong
//     (X3D Material) path, a Physical (PhysicalMaterial / glTF-style) path, or
//     Unlit (emissive-only debug / UnlitMaterial).
//   * baseColor composes the diffuse/base RGB with alpha. toRGBA() documents the
//     X3D convention alpha = 1.0 - transparency (Material default transparency=0
//     => alpha=1; a naive alpha=transparency would make spec-default materials
//     fully invisible).
//   * Null material under a present Appearance => Phong diffuse=0.8 grey (the
//     spec default Material). Null Appearance entirely => Unlit white emissive,
//     an absolute always-draws debug fallback (flagged non-spec).
enum class MaterialModel : uint8_t { Phong, Physical, Unlit };

// Transparency/alpha handling mode read off the Appearance.
// The integer values are a wire contract: consumers upload `int(alphaMode)` to a
// `uAlphaMode` shader uniform and gate the MASK cutout discard on `== 1`
// (examples/poc_renderer/shaders/{lit,pbr}.frag). Do not reorder without updating
// every shader that reads uAlphaMode; the static_asserts below pin the mapping.
//
// Auto is the X3D default (§12.4.2): the host picks one of the other three.
// MaterialDesc::blended() gives the X3D 3 choice the clause names.
enum class AlphaMode { Opaque, Mask, Blend, Auto };
static_assert(static_cast<int>(AlphaMode::Opaque) == 0, "uAlphaMode wire contract");
static_assert(static_cast<int>(AlphaMode::Mask)   == 1, "uAlphaMode wire contract: shaders discard on == 1");
static_assert(static_cast<int>(AlphaMode::Blend)  == 2, "uAlphaMode wire contract");
static_assert(static_cast<int>(AlphaMode::Auto)   == 3, "uAlphaMode wire contract");

struct PhongParams {
  SFColor  diffuse           {0.8f, 0.8f, 0.8f};
  SFColor  specular          {0.0f, 0.0f, 0.0f};
  float    ambientIntensity  = 0.2f;
  float    shininess         = 0.2f;
  float    occlusionStrength = 1.0f;
  bool operator==(const PhongParams &) const = default;
};
struct PhysicalParams {
  SFColor  baseColor         {1.0f, 1.0f, 1.0f};
  float    metallic          = 1.0f;
  float    roughness         = 1.0f;
  float    occlusionStrength = 1.0f;
  bool operator==(const PhysicalParams &) const = default;
};

// §12.4.4 LineProperties and §12.4.7 PointProperties are Appearance
// children. Without them the reference renderers draw one-pixel primitives.
struct LinePropertiesDesc {
  bool applied = true;              // LineProperties.applied
  int linetype = 1;                 // LineProperties.linetype (Table 12.3; renderers draw 1-5)
  float linewidthScaleFactor = 0.0f; // LineProperties.linewidthScaleFactor (0 = default width)
  bool operator==(const LinePropertiesDesc &) const = default;
};

struct PointPropertiesDesc {
  SFVec3f attenuation{1.0f, 0.0f, 0.0f}; // (A, B, C): nominal size / (A + B*d + C*d^2)
  float pointSizeScaleFactor = 1.0f;
  float pointSizeMinValue = 1.0f;
  float pointSizeMaxValue = 1.0f;
  bool sprite = false; // PointSet with PointProperties and an Appearance texture.
  bool operator==(const PointPropertiesDesc &) const = default;
};

struct FillPropertiesDesc {
  bool filled = true;
  bool hatched = false; // No FillProperties node leaves the appearance unchanged.
  SFColor hatchColor{1.0f, 1.0f, 1.0f};
  int hatchStyle = 1;
  bool operator==(const FillPropertiesDesc &) const = default;
};

// §12.4.1 AcousticProperties (Appearance.acousticProperties): the surface's
// sound-propagation coefficients, each in [0, 1], for a host's acoustic
// engine. Carried, not interpreted: the built-in mixer has no reflection model.
struct AcousticDesc {
  bool enabled = true;
  float absorption = 0.0f; // share of incident intensity absorbed
  float diffuse = 0.0f;    // diffuse (scattered) reflection
  float refraction = 0.0f; // transmission into the next medium (Snell's law)
  float specular = 0.0f;   // mirror reflection
  std::string description;
  bool operator==(const AcousticDesc &) const = default;
};

struct MaterialDesc {
  MaterialModel model = MaterialModel::Phong;

  // X3DOneSidedMaterialNode (shared):
  SFColor  emissive      {0.0f, 0.0f, 0.0f};
  float    normalScale   = 1.0f;
  float    transparency  = 0.0f;

  // X3DMaterialNode + Appearance (shared):
  AlphaMode alphaMode   = AlphaMode::Auto;
  float     alphaCutoff = 0.5f;
  bool      doubleSided = false;

  // §12.4.2: whether the shape is mixed over what lies behind it. BLEND always
  // is; OPAQUE and MASK never are, whatever the transparency. AUTO is when the
  // final alpha (§17.2.2) can be below 1: the material's transparency is above
  // 0, a colour texture has an alpha channel (alphaTexture()), or the mesh has
  // RGBA vertex colours (`vertexAlpha`, MeshData::colorsHaveAlpha).
  bool blended(bool vertexAlpha = false) const {
    return alphaMode == AlphaMode::Blend ||
           (alphaMode == AlphaMode::Auto &&
            (transparency > 0.0f || vertexAlpha || alphaTexture()));
  }

  // A texture that feeds the colour and alpha of the lighting equation (the
  // Appearance texture, diffuseTexture, baseTexture, or an UnlitMaterial's
  // emissiveTexture) has an alpha channel: an inline image of 2 or 4
  // components (§5.3.6), or a decoded image whose components say so, or, when
  // the decoder did not say, any pixel alpha below 255 (§18.2.2). A URL texture
  // not yet decoded has none yet.
  bool alphaTexture() const {
    for (const TextureRef &t : textures)
      if ((t.slot == TextureRef::Slot::BaseColor || t.slot == TextureRef::Slot::Diffuse ||
           (t.slot == TextureRef::Slot::Emissive && model == MaterialModel::Unlit)) &&
          carriesAlpha(t))
        return true;
    return false;
  }

  static bool carriesAlpha(const TextureRef &t) {
    using Src = TextureRef::Source;
    switch (t.source) {
    case Src::Inline:
      return t.inlinePixels.numComponents == 2 || t.inlinePixels.numComponents == 4;
    case Src::Multi:
      for (const TextureRef &stage : t.multiStages)
        if (carriesAlpha(stage)) return true;
      return false;
    case Src::Url:
    case Src::Rendered: {
      if (!t.resolvedPixels.ready() || !t.resolvedPixels.pixels) return false;
      const TexturePixels &p = *t.resolvedPixels.pixels;
      if (p.components >= 1 && p.components <= 4) return p.components == 2 || p.components == 4;
      for (std::size_t i = 3; i < p.rgba.size(); i += 4)
        if (p.rgba[i] != 255) return true;
      return false;
    }
    default:
      return false;
    }
  }

  // per-variant (only the block for `model` is valid):
  PhongParams     phong;
  PhysicalParams  physical;

  std::vector<TextureRef> textures;
  // backMaterial: X3D v4 Appearance.backMaterial. Uses unique_ptr to
  // avoid incomplete-type issue with self-referential optional<MaterialDesc>.
  std::unique_ptr<MaterialDesc> backMaterial;
  // An explicit backMaterial is valid when both sides use the same one-sided
  // material class and each authored texture reference and mapping agrees.
  bool backMaterialConstraintMet = true;

  // §12.4.6 / §12.4.8 line + point styling, read from the
  // Appearance's LineProperties / PointProperties children.
  LinePropertiesDesc line;
  PointPropertiesDesc point;
  FillPropertiesDesc fill;
  // §12.4.1: absent when the Appearance has no acousticProperties.
  std::optional<AcousticDesc> acoustic;

  // Copy/move ops — unique_ptr<MaterialDesc> suppresses defaults; restore them.
  MaterialDesc() = default;
  MaterialDesc(const MaterialDesc &o)
      : model(o.model), emissive(o.emissive), normalScale(o.normalScale),
        transparency(o.transparency), alphaMode(o.alphaMode),
        alphaCutoff(o.alphaCutoff), doubleSided(o.doubleSided),
        phong(o.phong), physical(o.physical), textures(o.textures),
        backMaterial(o.backMaterial
                         ? std::make_unique<MaterialDesc>(*o.backMaterial)
                         : nullptr),
        backMaterialConstraintMet(o.backMaterialConstraintMet),
        line(o.line), point(o.point), fill(o.fill),
        acoustic(o.acoustic) {}
  MaterialDesc &operator=(const MaterialDesc &o) {
    if (this != &o) {
      model = o.model; emissive = o.emissive; normalScale = o.normalScale;
      transparency = o.transparency; alphaMode = o.alphaMode;
      alphaCutoff = o.alphaCutoff; doubleSided = o.doubleSided;
      phong = o.phong; physical = o.physical; textures = o.textures;
      backMaterial = o.backMaterial
                         ? std::make_unique<MaterialDesc>(*o.backMaterial)
                         : nullptr;
      backMaterialConstraintMet = o.backMaterialConstraintMet;
      line = o.line;
      point = o.point;
      fill = o.fill;
      acoustic = o.acoustic;
    }
    return *this;
  }
  MaterialDesc(MaterialDesc &&) noexcept = default;
  MaterialDesc &operator=(MaterialDesc &&) noexcept = default;

  // Composes the per-model RGB surface with alpha = 1 - transparency.
  SFColorRGBA toRGBA() const;
  // Descriptor equality over every member (backMaterial compared by value).
  bool operator==(const MaterialDesc &o) const;
  // §11.2.2.5: fallback color for unlit line/point geometry without Color.
  SFColorRGBA unlitGeometryRGBA() const;
};

inline SFColorRGBA MaterialDesc::toRGBA() const {
  float a = 1.0f - transparency;
  switch (model) {
    case MaterialModel::Phong:
      return SFColorRGBA{phong.diffuse.r, phong.diffuse.g, phong.diffuse.b, a};
    case MaterialModel::Physical:
      return SFColorRGBA{physical.baseColor.r, physical.baseColor.g, physical.baseColor.b, a};
    case MaterialModel::Unlit:
      return SFColorRGBA{emissive.r, emissive.g, emissive.b, a};
  }
  return SFColorRGBA{0.8f, 0.8f, 0.8f, a};
}

inline SFColorRGBA MaterialDesc::unlitGeometryRGBA() const {
  const float a = 1.0f - transparency;
  return SFColorRGBA{emissive.r, emissive.g, emissive.b, a};
}

// A newly added TextureRef member must be added here too: this comparison is
// what lets a selection refresh publish a changed record as updatedMaterial.
inline bool TextureRef::operator==(const TextureRef &o) const {
  const bool sameSource = !sourceNode.owner_before(o.sourceNode) &&
                          !o.sourceNode.owner_before(sourceNode);
  return sameSource && slot == o.slot && source == o.source && url == o.url &&
         repeatS == o.repeatS && repeatT == o.repeatT && sampler == o.sampler &&
         inlinePixels == o.inlinePixels && channel == o.channel &&
         appearanceTexture == o.appearanceTexture && multiStage == o.multiStage &&
         multiMode == o.multiMode && multiSource == o.multiSource &&
         multiFunction == o.multiFunction && multiColor == o.multiColor &&
         multiAlpha == o.multiAlpha && multiStages == o.multiStages &&
         texCoordMapping == o.texCoordMapping && cubeFaces == o.cubeFaces &&
         generatedCube == o.generatedCube && rendered == o.rendered && repeatR == o.repeatR &&
         tex3d == o.tex3d && tex3dSlices == o.tex3dSlices &&
         texture3DMatrix == o.texture3DMatrix &&
         resolvedPixels.status == o.resolvedPixels.status &&
         resolvedPixels.pixels == o.resolvedPixels.pixels &&
         resolvedUrl == o.resolvedUrl && refreshPending == o.refreshPending && extSampler == o.extSampler && hasTexCoordGen == o.hasTexCoordGen &&
         texCoordGen == o.texCoordGen && generatedTransform == o.generatedTransform &&
         baseUrl == o.baseUrl && refreshGeneration == o.refreshGeneration;
}

// A newly added MaterialDesc member must be added here too (see TextureRef).
inline bool MaterialDesc::operator==(const MaterialDesc &o) const {
  const bool sameBack = backMaterial && o.backMaterial
                            ? *backMaterial == *o.backMaterial
                            : !backMaterial && !o.backMaterial;
  return sameBack && model == o.model && emissive == o.emissive &&
         normalScale == o.normalScale && transparency == o.transparency &&
         alphaMode == o.alphaMode && alphaCutoff == o.alphaCutoff &&
         doubleSided == o.doubleSided && phong == o.phong && physical == o.physical &&
         textures == o.textures &&
         backMaterialConstraintMet == o.backMaterialConstraintMet &&
         line == o.line && point == o.point &&
         fill == o.fill && acoustic == o.acoustic;
}

// ---------------------------------------------------------------------------
// Shader descriptors — ComposedShader / ShaderProgram introspection surface.
// ShaderProgramDesc is assembled from the Appearance's selected ComposedShader
// or ProgramShader (ShaderExtract.hpp, §31.2.2.3); each stage carries its
// resolved GLSL source. ShaderFieldBinding describes one author-declared
// <field> on the shader with its current value. ShaderProgramDesc on a
// RenderItem means the renderer should bind this program instead of the
// fixed-function material path.
struct ShaderStageDesc {
  enum class Stage { Vertex, Fragment, Geometry, TessControl, TessEval };
  Stage stage = Stage::Fragment;
  std::string source;
  std::string entryPoint = "main";
  bool operator==(const ShaderStageDesc &) const = default;
};

struct ShaderFieldBinding {
  std::string name;
  X3DFieldType type = X3DFieldType::SFString;
  X3DFieldValue value; // SF fields; empty for MF and node fields.
  AccessType access = AccessType::InputOutput;
  // MF fields with a GLSL array form (MFFloat, MFInt32, MFBool, MFVec*, MFColor*,
  // MFRotation, MFMatrix*, MFDouble, MFTime): one SF value per element, in the
  // same form `value` uses. Empty for an empty MF field. SFImage and MFImage:
  // the Annex I Table I.3 int[] (width, height, components, then one packed
  // int per pixel; MFImage images one after another). MFString has no GLSL
  // form and stays empty.
  std::vector<X3DFieldValue> elements;
  // SFNode/MFNode fields: one TextureRef per X3DTextureNode in the field, in
  // order (an SFNode texture gives one), resolved like material textures, for
  // a host to bind to a sampler uniform or sampler array (Annex I Table I.2:
  // Source::Tex3D to sampler3D, Source::Cube to samplerCube, others to
  // sampler2D). Non-texture nodes are skipped.
  std::vector<TextureRef> textures;
  bool operator==(const ShaderFieldBinding &) const = default;
};

struct ShaderProgramDesc {
  std::vector<ShaderStageDesc> stages;
  std::vector<ShaderFieldBinding> fields;
  std::string language; // the selected shader's language ("GLSL")
  bool operator==(const ShaderProgramDesc &) const = default;
};

// LightDesc — a light resolved to world space at collection time (sidesteps the
// first-path  issue: each light is accumulated fresh down its placement).
//
//   * `global` is the authored flag, carried not promoted. Verified spec
//     defaults: DirectionalLight global=false, PointLight/SpotLight global=true.
//     A consumer must not silently promote a global=false light to scene-wide.
//   * scopeRoot identifies the enclosing grouping node; scopePath identifies
//     its placement, so local lights stay separate across USE instances.
struct LightDesc {
  enum class Type { Directional, Point, Spot };

  Type type = Type::Directional;
  SFColor color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;
  float ambientIntensity = 0.0f;

  SFVec3f worldDirection{0.0f, 0.0f, -1.0f}; // normalized, world frame.
  SFVec3f worldLocation{0.0f, 0.0f, 0.0f};   // world frame (Point/Spot).
  // Point/Spot: map world displacements into the light's frame scaled by
  // the largest axis scale s. The radius is in these scaled units and the
  // authored linear and quadratic coefficients arrive divided by s and s².
  // Use worldLocation and worldDirection for the shading vectors.
  Mat4 worldToFalloff = Mat4::identity();
  SFVec3f attenuation{1.0f, 0.0f, 0.0f};

  float radius = 100.0f;     // Point/Spot, world units (authored radius x s).
  float beamWidth = 1.5708f; // Spot.
  float cutOffAngle = 0.7854f; // Spot.

  // X3D 4.0 §17.3.1 X3DLightNode shadow controls (all three light types).
  bool shadows = false;          // authored: does this light cast shadows?
  float shadowIntensity = 1.0f;  // [0,1]: 0 = no visible shadow, 1 = full-dark.

  bool global = false;                 // authored; carried not promoted.
  const X3DNode *scopeRoot = nullptr;  // enclosing grouping node for scoping.
  PathKey scopePath; // full placement of scopeRoot; empty means scene-wide.

  // The light node and its ancestors, roots first (the node itself is not in
  // `path`). Null/empty for a light the host made up (a headlight).
  const X3DNode *node = nullptr;
  PathKey path;

  bool operator==(const LightDesc &) const = default;
};

// §17.2.2.3: radius, distance attenuation and spot angle use the same
// light frame. The caller supplies the spot axis only for a spotlight.
inline float positionalLightFalloff(const SFVec3f &fromLight, float radius,
                                    const SFVec3f &attenuation, const SFVec3f *spotAxis,
                                    float beamWidth, float cutOffAngle) {
  const float d = vec3::length(fromLight);
  if (d > radius) return 0.0f;
  const float denom = attenuation.x + attenuation.y * d + attenuation.z * d * d;
  float factor = 1.0f / std::max(denom, 1.0f);
  if (spotAxis && d > 0.0f) {
    const float cosAngle = vec3::dot(fromLight, vec3::normalize(*spotAxis)) / d;
    const float angle = std::acos(std::clamp(cosAngle, -1.0f, 1.0f));
    if (angle >= cutOffAngle) return 0.0f;
    if (angle > beamWidth && cutOffAngle > beamWidth)
      factor *= (angle - cutOffAngle) / (beamWidth - cutOffAngle);
  }
  return factor;
}

// Scope is applied separately by LightFrame set membership.
inline float lightFalloff(const LightDesc &light, const SFVec3f &pointWorld) {
  if (light.type == LightDesc::Type::Directional) return 1.0f;
  const SFVec3f fromLight = light.worldToFalloff.transformDirection(
      vec3::sub(pointWorld, light.worldLocation));
  const SFVec3f axis = light.worldToFalloff.transformDirection(light.worldDirection);
  return positionalLightFalloff(fromLight, light.radius, light.attenuation,
                                light.type == LightDesc::Type::Spot ? &axis : nullptr,
                                light.beamWidth, light.cutOffAngle);
}

// LightFrame — one coherent, immutable view of the lights and which of them
// reach each placement (SceneExtractor::lightFrame()).
//   * `lights` is the light list; every index below points into it.
//   * `sets` holds each distinct set of light indices once, so equal sets can
//     share one GPU buffer; `setOf[id]` is a RenderItemId's set index, or
//     kNoSet for a slot that is not live.
//   * A placement's set holds the global lights and the scoped lights whose
//     scopePath (the full root-to-group placement) prefixes the item's path,
//     so USE instances of one group are scoped independently; a root-level
//     scoped light is scene-wide. Switch/LOD reselection retags as part of
//     the same frame.
//   * `revision` advances exactly when lights, sets or setOf change. Equal
//     revisions from one extractor are the same object. A frame never
//     changes after publication: keep the shared_ptr for as long as a worker
//     reads it; a newer revision supersedes it.
struct LightFrame {
  static constexpr std::uint32_t kNoSet = 0xFFFFFFFFu;
  std::uint64_t revision = 0;
  std::vector<LightDesc> lights;
  std::vector<std::vector<std::uint32_t>> sets;
  std::vector<std::uint32_t> setOf; // indexed by RenderItemId

  // The set of light indices for `id`; empty for a non-live or unknown id.
  const std::vector<std::uint32_t> &lightsOf(std::size_t id) const {
    static const std::vector<std::uint32_t> none;
    return id < setOf.size() && setOf[id] != kNoSet ? sets[setOf[id]] : none;
  }
};

// ProjectorDesc — one active §42 texture projector (TextureProjector or
// TextureProjectorParallel), world-resolved like a LightDesc (ADR-0061).
//
// A projector is a light whose colour is filtered by its texture: inside the
// projection volume it contributes like a light of colour
// color x texel.rgb x texel.a with the authored intensity and ambientIntensity
// and no attenuation; outside it contributes nothing. A perspective projector
// lights from worldLocation (L = toward it); a parallel one along
// worldDirection (L = -worldDirection).
//
// The volume and the texture coordinate come from view/projection: p_eye =
// view * p_world, d = -p_eye.z (distance along the projection direction); the
// point is inside when d > 0 (d >= 0 for parallel), nearDistance <= d when
// nearDistance > 0, d <= farDistance when farDistance > 0, and the clip-space
// x, y of projection * p_eye fall within [-w, w]. (s, t) = ndc * 0.5 + 0.5,
// t up along the projector's up vector. project() implements exactly that.
struct ProjectorDesc {
  enum class Type { Perspective, Parallel };

  Type type = Type::Perspective;
  SFColor color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;
  float ambientIntensity = 0.0f;
  bool shadows = false;          // §42.3.1: occluders shadow it as a light.
  float shadowIntensity = 1.0f;

  SFVec3f worldLocation{0.0f, 0.0f, 0.0f};
  SFVec3f worldDirection{0.0f, 0.0f, 1.0f}; // normalized, world frame.
  SFVec3f worldUp{0.0f, 1.0f, 0.0f};        // orthonormal to worldDirection.
  float nearDistance = -1.0f;               // world units; <= 0: no near bound.
  float farDistance = -1.0f;                // world units; <= 0: no far bound.
  // Image width / height of the resolved texture (1 when not known yet); the
  // perspective fieldOfView spans the shorter side, as for a Viewpoint.
  float aspectRatio = 1.0f;

  // TextureProjector: the fieldOfView (radians) of the shorter image side.
  float fieldOfView = 0.7854f;
  // TextureProjectorParallel: fieldOfView (minX, minY, maxX, maxY), world units
  // across the projector's right and up axes.
  SFVec4f parallelFieldOfView{-1.0f, -1.0f, 1.0f, 1.0f};

  Mat4 view = Mat4::identity();       // world -> projector eye (looks down -Z).
  Mat4 projection = Mat4::identity(); // projector eye -> clip (x, y and w only).

  // Rebuild `projection` from the field of view and aspectRatio.
  void updateProjection() {
    Mat4 p{};
    if (type == Type::Parallel) {
      const SFVec4f &e = parallelFieldOfView;
      const float w = e.z - e.x, h = e.w - e.y;
      p.m[0] = w != 0.0f ? 2.0f / w : 0.0f;
      p.m[5] = h != 0.0f ? 2.0f / h : 0.0f;
      p.m[12] = w != 0.0f ? -(e.z + e.x) / w : 0.0f;
      p.m[13] = h != 0.0f ? -(e.w + e.y) / h : 0.0f;
      p.m[10] = -1.0f;
      p.m[15] = 1.0f;
    } else {
      const float aspect = aspectRatio > 0.0f ? aspectRatio : 1.0f;
      const float half = std::tan(fieldOfView * 0.5f);
      // The shorter side spans fieldOfView: half-extents at unit distance.
      const float halfX = aspect >= 1.0f ? half * aspect : half;
      const float halfY = aspect >= 1.0f ? half : half / aspect;
      p.m[0] = 1.0f / halfX;
      p.m[5] = 1.0f / halfY;
      p.m[10] = -1.0f;
      p.m[11] = -1.0f;
    }
    projection = p;
  }

  TextureRef texture;                 // resolved like a material texture.

  bool global = true;                 // authored (default TRUE for projectors).
  const X3DNode *scopeRoot = nullptr; // enclosing grouping node (scoping).
  PathKey scopePath; // full placement of scopeRoot; empty means scene-wide.
  // §18.4.7: the RenderedTexture whose scene holds the projector (null: the
  // main scene). It lights only placements of that scene.
  const X3DNode *renderedScene = nullptr;

  // (s, t) of a world point, false outside the projection volume.
  bool project(const SFVec3f &world, float &s, float &t) const {
    const SFVec3f e = view.transformPoint(world);
    const float d = -e.z;
    if (type == Type::Perspective ? d <= 0.0f : d < 0.0f) return false;
    if (nearDistance > 0.0f && d < nearDistance) return false;
    if (farDistance > 0.0f && d > farDistance) return false;
    const auto &m = projection.m;
    const float x = m[0] * e.x + m[4] * e.y + m[8] * e.z + m[12];
    const float y = m[1] * e.x + m[5] * e.y + m[9] * e.z + m[13];
    const float w = m[3] * e.x + m[7] * e.y + m[11] * e.z + m[15];
    if (w <= 0.0f || x < -w || x > w || y < -w || y > w) return false;
    s = x / w * 0.5f + 0.5f;
    t = y / w * 0.5f + 0.5f;
    return true;
  }
};

// ViewportFractions — a render-surface sub-region in fractions of the full
// surface, lower-left origin (§35.4.3 Viewport.clipBoundary order: left, right,
// bottom, top). Nested viewports compose: an inner clipBoundary is a fraction of
// its enclosing region (a Layer.viewport, a Viewport grouping node, a
// LayoutGroup.viewport). Components are clamped to [0,1]; a reversed pair
// (left > right or bottom > top) is a zero-area region that shows nothing.
struct ViewportFractions {
  float left = 0.0f, right = 1.0f, bottom = 0.0f, top = 1.0f;

  bool full() const { return left <= 0.0f && right >= 1.0f && bottom <= 0.0f && top >= 1.0f; }
  bool empty() const { return !(right > left) || !(top > bottom); }

  // The region `inner` (fractions of this region) occupies, as surface fractions.
  ViewportFractions nested(const ViewportFractions &inner) const {
    if (empty()) return *this;
    const float w = right - left, h = top - bottom;
    return {left + w * inner.left, left + w * inner.right,
            bottom + h * inner.bottom, bottom + h * inner.top};
  }

  // From an authored clipBoundary MFFloat (missing entries take the defaults).
  static ViewportFractions fromClipBoundary(const std::vector<float> &cb) {
    auto at = [&](std::size_t i, float fallback) {
      const float v = i < cb.size() && std::isfinite(cb[i]) ? cb[i] : fallback;
      return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
    };
    return {at(0, 0.0f), at(1, 1.0f), at(2, 0.0f), at(3, 1.0f)};
  }

  bool operator==(const ViewportFractions &) const = default;
};

// ViewportRegion — ADR-0035's renderer contract: the pixel rectangle a layer or
// clipped subtree renders into (lower-left origin, like glViewport), and the
// aspect ratio its viewpoint projection uses. Remap semantics: the renderer sets
// its device viewport to {x, y, width, height}, scissors to the same rectangle,
// and builds the projection with `aspect` (the sub-rectangle's, not the
// surface's). A zero-area region draws nothing.
struct ViewportRegion {
  int x = 0, y = 0, width = 0, height = 0;
  float aspect = 1.0f;

  bool empty() const { return width <= 0 || height <= 0; }
  bool operator==(const ViewportRegion &) const = default;
};

// Map surface fractions onto a surfaceWidth x surfaceHeight pixel surface:
// x = l*W, y = b*H, w = (r-l)*W, h = (t-b)*H (edges floored, as glViewport
// consumers expect integer pixels).
inline ViewportRegion viewportRegion(const ViewportFractions &f, int surfaceWidth,
                                     int surfaceHeight) {
  ViewportRegion r;
  if (surfaceWidth <= 0 || surfaceHeight <= 0 || f.empty()) return r;
  const auto edge = [](float fraction, int size) {
    return static_cast<int>(std::clamp(static_cast<double>(fraction), 0.0, 1.0) * size);
  };
  const int l = edge(f.left, surfaceWidth), rt = edge(f.right, surfaceWidth);
  const int b = edge(f.bottom, surfaceHeight), t = edge(f.top, surfaceHeight);
  r.x = l;
  r.y = b;
  r.width = rt > l ? rt - l : 0;
  r.height = t > b ? t - b : 0;
  r.aspect = r.height > 0 ? static_cast<float>(r.width) / static_cast<float>(r.height) : 1.0f;
  return r;
}

// Map clip fractions (RenderItem::clip) onto a surfaceWidth x surfaceHeight
// pixel surface: each edge rounds to the nearest pixel boundary, so a pixel is
// inside when its centre is (lower-left origin, like viewportRegion()).
inline ViewportRegion clipRegion(const ViewportFractions &f, int surfaceWidth,
                                 int surfaceHeight) {
  ViewportRegion r;
  if (surfaceWidth <= 0 || surfaceHeight <= 0 || f.empty()) return r;
  const auto edge = [](float fraction, int size) {
    return static_cast<int>(
        std::lround(std::clamp(static_cast<double>(fraction), 0.0, 1.0) * size));
  };
  const int l = edge(f.left, surfaceWidth), rt = edge(f.right, surfaceWidth);
  const int b = edge(f.bottom, surfaceHeight), t = edge(f.top, surfaceHeight);
  r.x = l;
  r.y = b;
  r.width = rt > l ? rt - l : 0;
  r.height = t > b ? t - b : 0;
  r.aspect = r.height > 0 ? static_cast<float>(r.width) / static_cast<float>(r.height) : 1.0f;
  return r;
}

// The pixels both regions cover; empty when they do not overlap.
inline ViewportRegion intersect(const ViewportRegion &a, const ViewportRegion &b) {
  ViewportRegion r;
  const int l = std::max(a.x, b.x), rt = std::min(a.x + a.width, b.x + b.width);
  const int bt = std::max(a.y, b.y), t = std::min(a.y + a.height, b.y + b.height);
  if (rt <= l || t <= bt) return r;
  r.x = l;
  r.y = bt;
  r.width = rt - l;
  r.height = t - bt;
  r.aspect = static_cast<float>(r.width) / static_cast<float>(r.height);
  return r;
}

// CameraDesc — the bound viewpoint resolved for the frame.
//
//   * fieldOfView is X3D's MIN-dimension FOV (default 0.7854). A consumer maps
//     it to the shorter window dimension and derives the other axis by aspect;
//     treating it naively as vertical FOV makes wide windows look wrong.
//   * viewMatrix is first-path-resolved (documented caveat — the bound Viewpoint
//     is realistically never USE'd under two distinct frames).
//   * ortho selects the OrthoViewpoint projection in both example renderers.
struct CameraDesc {
  Mat4 viewMatrix = Mat4::identity();
  float fieldOfView = 0.7854f; // X3D min-dimension FOV.
  // §23.3.1 nearDistance / farDistance, else §23.4.4 NavigationInfo
  // (avatarSize[0] / 2, visibilityLimit), else these defaults.
  float nearPlane = 0.1f;
  float farPlane = 10000.0f;
  // farPlane came from farDistance or a non-zero visibilityLimit. False means
  // the scene sets no far limit: a host may push farPlane out to its content.
  bool farLimited = false;

  bool ortho = false;
  // OrthoViewpoint fieldOfView is an MFFloat {l,b,r,t}; surfaced here when ortho.
  std::vector<float> orthoFieldOfView;

  // True when the camera differs from the previous one handed out for the
  // same layer (camera(layer), or the previous delta() for RenderDelta).
  bool cameraChanged = false;

  // Value equality over everything above except cameraChanged.
  bool sameValue(const CameraDesc &o) const {
    return viewMatrix.m == o.viewMatrix.m && fieldOfView == o.fieldOfView &&
           nearPlane == o.nearPlane && farPlane == o.farPlane && farLimited == o.farLimited &&
           ortho == o.ortho && orthoFieldOfView == o.orthoFieldOfView;
  }
};

// §23.4.5: center the authored rectangle and expand it to the viewport aspect.
struct OrthoExtents {
  double centerX, centerY, halfWidth, halfHeight;
};

inline OrthoExtents orthoExtents(const CameraDesc &camera, double aspect) {
  const auto &f = camera.orthoFieldOfView;
  const double left = f.size() > 0 ? f[0] : -1, bottom = f.size() > 1 ? f[1] : -1;
  const double right = f.size() > 2 ? f[2] : 1, top = f.size() > 3 ? f[3] : 1;
  if (!(right > left && top > bottom) ||
      !std::isfinite(right - left) || !std::isfinite(top - bottom))
    return {0, 0, std::max(1.0, aspect), std::max(1.0, 1.0 / aspect)};
  const double halfW = 0.5 * std::max(right - left, (top - bottom) * aspect);
  return {0.5 * (left + right), 0.5 * (bottom + top), halfW, halfW / aspect};
}

// cameraRay — the world-space ray through pixel (px, py) of `region` (pixel
// coordinates on the surface, lower-left origin, as viewportRegion() returns)
// for `camera`. A layered host builds one per layer under the cursor for
// X3DExecutionContext::setPointerLayerRays. Perspective: fieldOfView spans the
// region's shorter side. Ortho: orthoFieldOfView {l, b, r, t} (default
// -1 -1 1 1), widened along the longer side to keep the region's aspect.
inline Ray cameraRay(const CameraDesc &camera, const ViewportRegion &region, float px,
                     float py) {
  const float w = region.width > 0 ? static_cast<float>(region.width) : 1.0f;
  const float h = region.height > 0 ? static_cast<float>(region.height) : 1.0f;
  const float nx = (px - static_cast<float>(region.x)) / w * 2.0f - 1.0f;
  const float ny = (py - static_cast<float>(region.y)) / h * 2.0f - 1.0f;
  const float aspect = w / h;
  const Mat4 camToWorld = camera.viewMatrix.inverse();
  Ray ray;
  if (camera.ortho) {
    const auto e = orthoExtents(camera, aspect);
    ray.origin = camToWorld.transformPoint({static_cast<float>(e.centerX + nx * e.halfWidth),
                                           static_cast<float>(e.centerY + ny * e.halfHeight), 0});
    ray.direction = camToWorld.transformDirection(SFVec3f{0.0f, 0.0f, -1.0f});
    return ray;
  }
  const float tanHalf = std::tan(camera.fieldOfView * 0.5f);
  const float tanH = aspect >= 1.0f ? tanHalf * aspect : tanHalf;
  const float tanV = aspect >= 1.0f ? tanHalf : tanHalf / aspect;
  ray.origin = camToWorld.transformPoint(SFVec3f{0.0f, 0.0f, 0.0f});
  SFVec3f d = camToWorld.transformDirection(SFVec3f{nx * tanH, ny * tanV, -1.0f});
  const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
  if (len > 0.0f) d = SFVec3f{d.x / len, d.y / len, d.z / len};
  ray.direction = d;
  return ray;
}

// BackgroundDesc — the bound Background's sky/ground gradient.
struct BackgroundDesc {
  std::vector<SFColor> skyColor;
  std::vector<float> skyAngle;
  std::vector<SFColor> groundColor;
  std::vector<float> groundAngle;

  // Panorama cube (§24.4.1/§24.4.5): one TextureRef per face, populated for both
  // Background (from the six *Url MFString fields, Source::Url) and
  // TextureBackground (from the six *Texture SFNodes). Order is
  // front, back, left, right, top, bottom. A face is an empty (default) ref
  // when unauthored; `hasPanorama` is true when any face carries content
  // (a url entry, inline pixels, or a resolved cube ref). Faces are displayed
  // as authored (no sRGB decode) per ADR-0027.
  TextureRef front, back, left, right, top, bottom;
  // Whether one face carries content (see above).
  static bool authoredFace(const TextureRef &r) {
    if (r.source == TextureRef::Source::Multi) {
      for (const auto &stage : r.multiStages)
        if (!stage.url.empty() || stage.source == TextureRef::Source::Inline ||
            !stage.cubeFaces.empty()) return true;
    }
    return !r.url.empty() || r.source == TextureRef::Source::Inline ||
           !r.cubeFaces.empty();
  }
  bool hasPanorama() const {
    return authoredFace(front) || authoredFace(back) || authoredFace(left) ||
           authoredFace(right) || authoredFace(top) || authoredFace(bottom);
  }

  // X3DBackgroundNode gradient transparency: 0 = opaque, 1 = transparent.
  // Panorama faces carry their own image alpha.
  float transparency = 0.0f;

  // The bound Background/TextureBackground (null when none is bound) and its
  // world orientation: the rotation of its world transform with translation,
  // scale and shear removed (§24.2.1: ancestor rotations apply, translations
  // and scales do not). A shared (USE'd) bindable node resolves through its
  // first scene-graph path, as the bound Viewpoint does.
  const X3DNode *node = nullptr;
  Mat4 orientation = Mat4::identity();

  // Advances whenever anything above changes: binding, orientation, colours,
  // angles, transparency, face URLs or base, and each face's resolution
  // status/pixels (Pending -> Ready). Equal revisions mean equal values.
  // Starts at 1 for the first background() of an extractor.
  std::uint64_t revision = 0;

  // True when `revision` differs from the one the previous background() call
  // returned (true on the first call).
  bool backgroundChanged = false;

  // Value equality over everything `revision` tracks.
  bool sameValue(const BackgroundDesc &o) const {
    return node == o.node && orientation.m == o.orientation.m &&
           skyColor == o.skyColor && skyAngle == o.skyAngle &&
           groundColor == o.groundColor && groundAngle == o.groundAngle &&
           transparency == o.transparency && front == o.front && back == o.back &&
           left == o.left && right == o.right && top == o.top && bottom == o.bottom;
  }
};

// FogDesc — the bound Fog's colour/type/range (§24.4.2), read reflection-
// generic. `visibilityRange` is surfaced already scaled into world units: the
// spec defines it in the Fog node's local frame, so the extractor multiplies it
// by the mean ancestor scale. Apply worldToFogDistance to the displacement
// from viewer to fragment before comparing with this scaled range.
struct FogDesc {
  // §24.4.2 fogType: LINEAR=0, EXPONENTIAL=1 (matches ShaderUniformVocabulary
  // "FogDesc.fogType enum (LINEAR=0, EXPONENTIAL=1)").
  enum class Type { Linear = 0, Exponential = 1 };

  SFColor color{1.0f, 1.0f, 1.0f};
  Type fogType = Type::Linear;
  float visibilityRange = 0.0f; // world units; 0 disables fog.

  // True when the fog differs from the previous one handed out for the same
  // layer (fog(layer), or the previous delta() for RenderDelta).
  bool fogChanged = false;
  Mat4 worldToFogDistance = Mat4::identity();

  // Value equality omits the change notification flag.
  bool sameValue(const FogDesc &o) const {
    return color == o.color && fogType == o.fogType && visibilityRange == o.visibilityRange &&
           worldToFogDistance == o.worldToFogDistance;
  }
};

// LayerDesc — one entry of the layer render list (§35). SceneExtractor::layers()
// returns these in LayerSet.order: draw each entry's items (RenderItem.layer ==
// ordinal) into its viewport with its camera, background and fog, first entry
// at the bottom and later entries on top (clear depth between entries). An
// ordinal listed twice in order appears twice, and its items are drawn again.
// Ordinal 0 is the content outside the LayerSet; ordinal k >= 1 is the k-th entry
// of LayerSet.layers. A scene without a LayerSet has one entry, ordinal 0.
// Each layer binds its own Viewpoint, NavigationInfo, Background and Fog
// (§35.2.3); only the active (navigation) layer's camera follows navigation,
// head tracking and the host viewer pose.
struct LayerDesc {
  const X3DNode *node = nullptr; // the X3DLayerNode; null for layer 0.
  int ordinal = 0;
  ViewportFractions viewport;    // Layer.viewport (full surface when unset).
  bool pickable = true;          // X3DLayerNode.pickable (layer 0: TRUE).
  bool active = false;           // LayerSet.activeLayer: the navigation layer.
  CameraDesc camera;             // the layer's bound viewpoint
  BackgroundDesc background;     // the layer's bound Background (empty: none)
  FogDesc fog;                   // the layer's bound Fog (range 0: none)
  // The layer's bound NavigationInfo (null: none, defaults apply) and its
  // headlight flag (TRUE without one). avatarSize/visibilityLimit set the
  // layer's near/far planes as for the single-camera feed.
  const X3DNode *navigationInfo = nullptr;
  bool headlight = true;
};

// RenderedTextureDesc — one RenderedTexture (§18.4.7, X3D 4.1) for the
// consumer to draw, from SceneExtractor::renderedTextures(). Its scene is the
// node's `children`: the RenderItems whose `renderedTexture` is `node`, drawn
// with their own lights and LocalFogs into a width x height target that every
// TextureRef with `rendered.node == node` samples. The main pass never draws
// those items.
//
//   * camera: the first X3DViewpointNode among the children (in the frame of
//     the children, where the RenderedTexture is the origin); without one, the
//     bound Viewpoint of the navigation layer.
//   * background, fog, headlight: the first X3DBackgroundNode, Fog and
//     NavigationInfo among the children. Without them: no background (clear to
//     transparent black), no fog, headlight on.
//   * colorDepth 1..4 channels; depthMap stores depth instead of colour.
//   * render: draw the texture for this frame. FALSE keeps the last image.
//     enabled FALSE never draws; singleFrame TRUE draws once (again after any
//     field of the node is written); otherwise one draw per updateInterval
//     seconds (0: every frame).
//   * output: when `write`, the consumer may save this frame's image to the
//     first of `urls` it can write (relative to baseUrl), subject to the
//     host's file permission policy. With replaceImage FALSE each url has the
//     frame number inserted before its extension. A series ends after
//     maxNumberFrames files (0: unlimited); isActive follows the series.
struct RenderedTextureDesc {
  const X3DNode *node = nullptr;
  int width = 128;
  int height = 128;
  int colorDepth = 4;
  bool depthMap = false;
  CameraDesc camera;
  BackgroundDesc background;
  FogDesc fog;
  bool headlight = true;
  bool render = false;
  struct Output {
    bool write = false;
    std::vector<std::string> urls;
    std::string baseUrl;
    int frame = 0; // 1-based file number within the series
  } output;
};

// GeneratedCubeMapDesc — one GeneratedCubeMapTexture (§34.4.2) for the
// consumer to draw, from SceneExtractor::generatedCubeMaps(). The consumer
// draws six size x size views with a pi/2 field of view from worldOrigin
// along the world axes, in Figure 34.1 face order (front -Z, back +Z, left -X,
// right +X, top +Y, bottom -Y, each upright seen from the centre), leaving out
// the placements in `users`, and stores them for every TextureRef whose
// generatedCube.node is `node`. Faces persist: a cube not drawn this frame
// keeps its last faces, and one never drawn samples white.
//
//   * worldOrigin: the origin of the first EnvironmentLight using the cube,
//     else the local origin of its first user placement (lowest RenderItemId).
//   * users: every live placement whose material, back material or shader
//     fields sample the cube, ascending. §34.4.2 forbids drawing them into it.
//     The layer of the EnvironmentLight using the cube, else that of
//     users.front(), supplies the lights, background and fog of the views; with
//     neither, the main scene.
//   * render: update is not NONE, so draw the faces before this frame.
struct GeneratedCubeMapDesc {
  const X3DNode *node = nullptr;
  SFString update = "NONE";
  int size = 128;
  bool render = false;
  SFVec3f worldOrigin{0.0f, 0.0f, 0.0f};
  std::vector<RenderItemId> users;
};

// LocalFogDesc — the LocalFog's colour/type/range (§24.4.4), read
// reflection-generic, scoped to its parent grouping node. Unlike global Fog,
// which binds scene-wide, a LocalFog is bound-independent and applies only to
// geometry within its enclosing grouping node's subtree. Same color/fogType/
// visibilityRange semantics as FogDesc; visibilityRange is surfaced already
// world-scaled (the spec defines it in the node's local frame). enabled==false
// LocalFogs are skipped entirely, leaving an outer enabled LocalFog or global
// Fog in scope. A consumer resolves the nearest
// enabled LocalFog whose scopePath is a prefix of the item's path. The full
// root-to-group path distinguishes USE placements of the same enclosing group.
struct LocalFogDesc {
  SFColor color{1.0f, 1.0f, 1.0f};
  FogDesc::Type fogType = FogDesc::Type::Linear;
  float visibilityRange = 0.0f; // world units; 0 disables fog.
  const X3DNode *scopeRoot = nullptr; // enclosing grouping node; not placement identity.
  PathKey scopePath{}; // full root..enclosing-group chain; empty = scene-wide.
  Mat4 worldToFogDistance = Mat4::identity(); // same distance units as FogDesc

  bool operator==(const LocalFogDesc &) const = default;
};

// ClipPlaneDesc / ClipPlaneList — the enabled ClipPlanes in scope for a
// placement (§11.4.1). Like LightDesc, each plane is resolved to world space at
// collection time: the authored plane is in the ClipPlane's local frame (its
// parent grouping node's frame), so extraction maps it through that frame's
// world matrix as a plane (n' = M^-T n). A point x is visible when
// a*x.x + b*x.y + c*x.z + d >= 0; the opposite half-space is clipped. The
// descriptor is world-space (view-independent, so RenderItem identity/caching is
// unaffected); a GL-style consumer expecting the eye-space
// ShaderUniformVocabulary `clipPlane` uniform maps it with the view matrix.
//
// Annex F.5 requires a host to support at least six simultaneously enabled
// clip planes, so the carried list is fixed capacity kMaxClipPlanes (= 6);
// extraction ignores planes beyond the sixth.
struct ClipPlaneDesc {
  SFVec4f planeWorld{0.0f, 1.0f, 0.0f, 0.0f}; // (a,b,c,d), world frame.
  const X3DNode *node = nullptr;              // the source ClipPlane (identity).
};

struct ClipPlaneList {
  static constexpr std::size_t kMaxClipPlanes = 6; // Annex F.5 minimum.

  std::array<ClipPlaneDesc, kMaxClipPlanes> items{};
  std::size_t size = 0;

  void push(const ClipPlaneDesc &c) {
    if (size < kMaxClipPlanes) items[size++] = c;
  }
  bool empty() const { return size == 0; }
  const ClipPlaneDesc *begin() const { return items.data(); }
  const ClipPlaneDesc *end() const { return items.data() + size; }
};

// RenderDelta — the single authoritative change channel.
//
// fullSnapshot() returns a RenderDelta with every item in `added` (so frame 0
// and frame N share one upload path). delta() partitions changed RenderItemIds
// into the buckets below; the scalar bits flag the full-recomputed camera/
// background/lights surfaces for a caching consumer.
//
// RenderItem carries no changeBits: this struct is the only encoding of change.
// A verified Inline mount, unload or swap and a verified addChildren publish
// only the edited placements. Other structural changes, visibility changes and
// cached Shape/ClipPlane/LocalFog state changes remove all previously live IDs
// and add the current snapshot. Indexed scoped ancestor
// frame changes take the same conservative replacement path; unrelated TRS is
// incremental. Switch/LOD selection retains path IDs and mesh caches, publishing
// membership changes, records whose scoped indices change (remove-before-add),
// and surviving records whose material/texture/shader (updatedMaterial) or skin
// binding (updatedSkinPose) changed. A deselected level's unedited mesh keeps
// its GeomId when reselected. There is no implicit clip/shadow/local-fog-index
// update attached to updatedTransform or updatedMaterial.
// Apply removed before added; the same dense ID may occur in both. Content-cache
// entries whose last live placement is removed may be dropped (defer actual GPU
// destruction according to host fences) or kept for reselection under the same
// GeomId. A rebuild moves every geometry to a new content version; a GeomId
// never names two different payloads during one extractor's lifetime.
struct RenderDelta {
  std::vector<RenderItemId> added;
  std::vector<RenderItemId> removed;
  std::vector<RenderItemId> updatedTransform;
  std::vector<RenderItemId> updatedGeometry;
  std::vector<RenderItemId> updatedSkinPose;
  std::vector<RenderItemId> updatedMaterial;

  bool cameraChanged = false;
  bool backgroundChanged = false; // exact: BackgroundDesc::revision moved
  bool fogChanged = false; // the bound Fog, or snapshotLocalFogs(), changed
  bool lightsChanged = false; // actual rendered light-list change; snapshots initialize
  // The walk stopped at MeshBuildOptions::maxWalkVisits or dropped geometry
  // over maxMeshVertices: this delta is a partial view (ADR-0099).
  bool truncated = false;
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_RENDERITEM_HPP
