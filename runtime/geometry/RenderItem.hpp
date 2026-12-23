// Renderer-facing descriptors. Placement identity is per path; geometry and
// material content may be shared. RenderDelta is the authoritative change channel.
#ifndef X3D_RUNTIME_EXTRACT_RENDERITEM_HPP
#define X3D_RUNTIME_EXTRACT_RENDERITEM_HPP

#include "CoreTypes.hpp"
#include "Mat4.hpp"
#include "RenderItemMesh.hpp"
#include "RenderItemRefs.hpp"
#include "RenderItemShader.hpp"
#include "RenderItemView.hpp"
#include "TextureResolver.hpp"
#include "TextureTransform2D.hpp"
#include "X3DFieldValue.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace x3d::runtime::extract {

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
  // 0, a colour texture is not fully opaque (alphaTexture()), or the mesh has
  // RGBA vertex colours (`vertexAlpha`, MeshData::colorsHaveAlpha).
  bool blended(bool vertexAlpha = false) const;

  // A texture that feeds the colour and alpha of the lighting equation (the
  // Appearance texture, diffuseTexture, baseTexture, or an UnlitMaterial's
  // emissiveTexture) can lower it: an image with an alpha channel (2 or 4
  // components, §5.3.6, §18.2.2) and a pixel alpha below 255. An alpha channel
  // is enough for a MultiTexture stage, whose mode can lower the alpha, and
  // under CLAMP_TO_BOUNDARY with a translucent border. A URL texture not yet
  // decoded counts as opaque.
  bool alphaTexture() const;

  static bool carriesAlpha(const TextureRef &t);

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
  MaterialDesc(const MaterialDesc &o);
  MaterialDesc &operator=(const MaterialDesc &o);
  MaterialDesc(MaterialDesc &&) noexcept = default;
  MaterialDesc &operator=(MaterialDesc &&) noexcept = default;

  // Composes the per-model RGB surface with alpha = 1 - transparency.
  SFColorRGBA toRGBA() const;
  // Descriptor equality over every member (backMaterial compared by value).
  bool operator==(const MaterialDesc &o) const;
  // §11.2.2.5: fallback color for unlit line/point geometry without Color.
  SFColorRGBA unlitGeometryRGBA() const;
};

/// Texture coordinate sets of `m` with one coordinate per position. A glyph
/// mesh's atlas coordinates are not a set.
std::size_t texcoordSetCount(const MeshData &m);

/// Texture coordinate sets of a packed mesh: TexCoord0, then TexCoord1 when
/// set 0 is present too.
std::size_t texcoordSetCount(const PackedMesh &m);

/// A packed external mesh as MeshData: positions, normals, tangents, the
/// texture coordinate sets texcoordSetCount counts, RGBA colours and explicit
/// indices. Integer views decode as PackedMeshView does. A three-component
/// Color view gets alpha 1 and colorsHaveAlpha false. Joints and Weights are
/// not carried. A layout PackedMeshView rejects gives an empty mesh.
MeshData unpackMesh(const PackedMesh &packed);

/// §18.4.3: a texture whose channel is past the last of `sets` coordinate sets
/// uses the last one. Applies to MultiTexture stages, cube faces, 3D slices
/// and the back material.
void clampTextureChannels(MaterialDesc &material, std::size_t sets);

// Current value and texture bindings of an author-declared shader field.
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

/// The type whose value form a shader field takes as a GLSL uniform (Annex I
/// Table I.3): double precision and time as single precision, rotations and
/// quaternions as four floats, images as MFInt32. Empty for a type without a
/// uniform form (MFString, node and enumeration fields).
std::optional<X3DFieldType> uniformFieldType(X3DFieldType type);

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
float positionalLightFalloff(const SFVec3f &fromLight, float radius,
                             const SFVec3f &attenuation, const SFVec3f *spotAxis,
                             float beamWidth, float cutOffAngle);

// Scope is applied separately by LightFrame set membership.
float lightFalloff(const LightDesc &light, const SFVec3f &pointWorld);

// §17.2.2.3 Table 17.5: the share of a surface's own colour that fog leaves at
// `distance` in the fog's frame. 1 without fog (visibilityRange 0).
float fogInterpolant(bool exponential, float visibilityRange, float distance);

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
  const std::vector<std::uint32_t> &lightsOf(std::size_t id) const;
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
  void updateProjection();

  TextureRef texture;                 // resolved like a material texture.

  bool global = true;                 // authored (default TRUE for projectors).
  const X3DNode *scopeRoot = nullptr; // enclosing grouping node (scoping).
  PathKey scopePath; // full placement of scopeRoot; empty means scene-wide.
  // §18.4.7: the RenderedTexture whose scene holds the projector (null: the
  // main scene). It lights only placements of that scene.
  const X3DNode *renderedScene = nullptr;

  // (s, t) of a world point, false outside the projection volume.
  bool project(const SFVec3f &world, float &s, float &t) const;

  bool operator==(const ProjectorDesc &) const = default;
};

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
  static bool authoredFace(const TextureRef &r);
  bool hasPanorama() const;

  // X3DBackgroundNode gradient transparency: 0 = opaque, 1 = transparent.
  // Panorama faces carry their own image alpha.
  float transparency = 0.0f;

  // The bound Background/TextureBackground (null when none is bound) and its
  // world orientation: its ancestors' rotations, one after the other
  // (§24.2.1: ancestor rotations apply, translations and scales do not). A
  // shared (USE'd) bindable node resolves through its first scene-graph path,
  // as the bound Viewpoint does.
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
  bool sameValue(const BackgroundDesc &o) const;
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
  bool sameValue(const FogDesc &o) const;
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
// membership changes, records whose LocalFog index changes (remove-before-add),
// and surviving records whose material/texture/shader (updatedMaterial) or skin
// binding (updatedSkinPose) changed. A deselected level's unedited mesh keeps
// its GeomId when reselected. There is no implicit clip/shadow/local-fog-index
// update attached to updatedTransform or updatedMaterial. lightsChanged covers
// the light indices of every live record; an arriving or leaving light adds and
// removes none.
// Apply removed before added; the same dense ID may occur in both. Content-cache
// entries whose last live placement is removed may be dropped (defer actual GPU
// destruction according to host fences) or kept for reselection under the same
// GeomId. A rebuild moves every geometry to a new content version; a GeomId
// never names two different payloads during one extractor's lifetime.
// Why delta() replaced the whole live set instead of publishing the change.
enum class ReplacementReason : std::uint8_t {
  ViewChange,          // delta() was asked for another view
  MissedTick,          // a tick with changes was never read
  NodeEdit,            // an SFNode/MFNode, visible or layer order write
  StructureEdit,       // an arriving or leaving subtree failed a scoped check
  DescriptorSource,    // a source of a clip plane, LocalFog or other item state
  ZeroScale,           // a scale became zero or stopped being zero
  SelectionWithEdit,   // a Switch or LOD choice changed with the structure
  ViewScopedFrame,     // a clip plane or LocalFog frame followed the viewer
  LayoutClip,          // a LayoutLayer's rectangle changed
  VisibilityHint,      // a placement's visibility limit changed
};
inline constexpr std::size_t kReplacementReasonCount = 10;
const char *replacementReasonName(ReplacementReason reason);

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
  // Set when this delta() is a replacement: `removed` is the whole previous
  // live set and `added` the whole current one.
  std::optional<ReplacementReason> replacement;
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_RENDERITEM_HPP
