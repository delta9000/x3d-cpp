// ImportScene.hpp
// The engine-independent intermediate scene every mesh-import backend fills.
//
// A backend (BVH, glTF via cgltf, Assimp, USD via tinyusdz) converts its source
// format into these plain values and indices; emitDocument() turns them into
// X3D nodes. No third-party type crosses this boundary, so a backend can be
// swapped without touching the emitter.
//
// Conventions every backend must follow:
//   - Right-handed, Y-up, metres: the X3D convention. Backends convert
//     Z-up or other units before filling the scene.
//   - Mat4 is column-major with column vectors (translation in m[12..14]).
//   - Quaternions are (x, y, z, w).
//   - Texture coordinates use X3D's origin (0,0 = bottom-left of the image).
//     glTF's top-left coordinates are flipped by its backend.
//   - Cameras look down -Z with +Y up in their node's frame; lights shine down
//     -Z. Both sit at their node's origin unless `local` / `position` say
//     otherwise.
#ifndef X3D_RUNTIME_IMPORT_IMPORT_SCENE_HPP
#define X3D_RUNTIME_IMPORT_IMPORT_SCENE_HPP

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes { class MetadataSet; }

namespace x3d::runtime::importer {

struct Vec2 {
  float x = 0, y = 0;
};
struct Vec3 {
  float x = 0, y = 0, z = 0;
};
struct Vec4 {
  float x = 0, y = 0, z = 0, w = 0;
};
/// Column-major 4x4, identity by default.
struct Mat4 {
  std::array<float, 16> m{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

/// A node transform as separate parts: M = T * R * S.
struct Trs {
  Vec3 translation{0, 0, 0};
  Vec4 rotation{0, 0, 0, 1}; ///< unit quaternion (x, y, z, w)
  Vec3 scale{1, 1, 1};
};

enum class AlphaMode { Opaque, Mask, Blend };

/// UsdPreviewSurface opacityMode: Transparent attenuates only the diffuse term;
/// Presence scales the whole lit result (the glTF BLEND equivalent).
enum class OpacityMode { Transparent, Presence };

enum class TextureWrap { Repeat, ClampToEdge, MirroredRepeat };
/// Sampler filters. Default leaves the X3D browser default in place.
enum class TextureFilter {
  Default,
  Nearest,
  Linear,
  NearestMipmapNearest,
  LinearMipmapNearest,
  NearestMipmapLinear,
  LinearMipmapLinear
};

/// A texture image: an external path (relative to the model's directory), an
/// index into ImportScene::embedded, or an index into ImportScene::packed.
/// Exactly one is set.
struct TextureRef {
  std::optional<std::string> externalPath; ///< percent-encoded, as in a url
  std::optional<int> embeddedIndex;
  std::optional<int> packedIndex;
  /// Index into ImportMesh::uvSets of every mesh using this material. A
  /// backend that applies a texture transform bakes it into a uv set of its
  /// own and points here.
  int uvSet = 0;
  TextureWrap wrapS = TextureWrap::Repeat;
  TextureWrap wrapT = TextureWrap::Repeat;
  TextureFilter minFilter = TextureFilter::Default;
  TextureFilter magFilter = TextureFilter::Default;
};

/// A file name as TextureRef::externalPath.
inline std::string encodedPath(const std::string &file) {
  std::string out;
  for (const char c : file) {
    if (c == '%') out += "%25";
    else out += c;
  }
  return out;
}

inline bool sameImage(const TextureRef &a, const TextureRef &b) {
  return a.externalPath == b.externalPath && a.embeddedIndex == b.embeddedIndex && a.packedIndex == b.packedIndex;
}

/// One channel of a PackedTexture: `value * scale + bias`, where `value` in
/// [0,1] is a channel of `image`, or 0 without an image.
struct PackedChannel {
  /// Alpha when the image has any, red otherwise (an opacity map).
  static constexpr int kCoverage = 4;
  std::optional<TextureRef> image; ///< external or embedded
  int channel = 0;                 ///< 0-3: red, green, blue, alpha; or kCoverage
  float scale = 1.0f;
  float bias = 0.0f;
  static PackedChannel constant(float v) { return {std::nullopt, 0, 1.0f, v}; }
};

/// An image assembled from channels of others, for a format that keeps in
/// separate images what an X3D material reads from one: roughness and metallic
/// (green and blue), or base colour and opacity (alpha).
struct PackedTexture {
  std::array<PackedChannel, 4> channels;
  /// Used as it is when the images cannot be decoded.
  std::optional<TextureRef> fallback;
};

struct TextureSlots {
  std::optional<TextureRef> baseColor; ///< diffuse / base colour
  std::optional<TextureRef> normal;
  std::optional<TextureRef> emissive;
  std::optional<TextureRef> occlusion;
  std::optional<TextureRef> metallicRoughness; ///< glTF packing: G roughness, B metallic
  std::optional<TextureRef> specular;          ///< Phong specular colour
  std::optional<TextureRef> shininess;         ///< Phong shininess
  std::optional<TextureRef> ambient;           ///< Phong ambient (occlusion-like)
};

struct PbrParams {
  Vec4 baseColor{1, 1, 1, 1};
  float metallic = 1.0f;
  float roughness = 1.0f;
};

struct ImportMaterial {
  std::string name;
  // Phong values (used when `pbr` is empty and `unlit` is false).
  Vec3 diffuse{0.8f, 0.8f, 0.8f};
  Vec3 specular{0, 0, 0};
  Vec3 emissive{0, 0, 0};
  float ambientIntensity = 0.2f;
  /// X3D shininess, already in [0,1] (Assimp's 0..~1000 exponent is scaled by
  /// its backend).
  float shininess = 0.2f;
  float opacity = 1.0f;
  /// Metallic-roughness parameters; when set, the material is PhysicalMaterial.
  std::optional<PbrParams> pbr;
  /// Unlit (KHR_materials_unlit): emitted as UnlitMaterial with the base or
  /// diffuse colour as its emissive colour.
  bool unlit = false;
  AlphaMode alpha = AlphaMode::Opaque;
  float alphaCutoff = 0.5f;
  bool doubleSided = false;
  float normalScale = 1.0f;
  float occlusionStrength = 1.0f;
  TextureSlots textures;

  // UsdPreviewSurface / glTF extension values that the X3D material nodes
  // cannot hold. They reach a renderer only through materialGlsl().
  bool useSpecularWorkflow = false; ///< true: `specular` is F0, metallic ignored
  float ior = 1.5f;
  float clearcoat = 0.0f;
  float clearcoatRoughness = 0.01f;
  std::vector<std::string> clearcoatImages; ///< names of its images, which are not read
  float specularWeight = 1.0f;       ///< KHR_materials_specular: scales the reflection of what is not metal
  Vec3 specularTint{1, 1, 1};        ///< KHR_materials_specular: its colour, seen head on
  std::vector<std::string> specularImages; ///< names of its images, which are not read
  float opacityThreshold = 0.0f; ///< >0: alpha-test cutout
  /// KHR_materials_transmission factor; emitted as a tinted, blended
  /// PhysicalMaterial (X3D has no transmission field).
  float transmission = 0.0f;
  /// KHR_materials_volume: light keeps `attenuationColor` of itself over
  /// `attenuationDistance` (0: no absorption) inside a body `thickness` world
  /// metres deep.
  Vec3 attenuationColor{1, 1, 1};
  float attenuationDistance = 0;
  float thickness = 0;
  OpacityMode opacityMode = OpacityMode::Transparent;
};

/// One morph target: per-vertex differences from the base mesh.
struct MorphTarget {
  std::vector<Vec3> positions; ///< same length as ImportMesh::positions
  std::vector<Vec3> normals;   ///< empty, or the length of ImportMesh::normals
  std::string name{};          ///< empty: unnamed
};

/// One vertex's joint influences: (index into ImportSkin::joints, weight).
using JointInfluences = std::vector<std::pair<int, float>>;

/// KHR_gaussian_splatting data of a point mesh (X3D 4.1 GaussianSplats).
struct ImportSplats {
  std::vector<Vec3> scales;    ///< one per position, linear
  std::vector<Vec4> rotations; ///< one per position, unit quaternions (x, y, z, w)
  std::vector<float> opacities;
  /// sh[l*l + n]: the SH_DEGREE_l_COEF_n values, one per position, for every
  /// complete degree from 0.
  std::vector<std::vector<Vec3>> sh;
  bool linearColor = false; ///< colorSpace "lin_rec709_display"
};

struct ImportMesh {
  enum class Topology { Triangles, Lines, Points };
  std::string name;
  Topology topology = Topology::Triangles;
  std::vector<Vec3> positions;
  std::vector<Vec3> normals;             ///< empty or one per position
  std::vector<std::vector<Vec2>> uvSets; ///< each empty or one per position
  std::vector<Vec4> colors;              ///< empty or one per position
  /// Triangles without `normals` are faceted (glTF); otherwise X3D's default,
  /// smooth generated normals, applies.
  bool flatNormals = false;
  bool colorsHaveAlpha = false;
  /// Triangles: 3 per face, counter-clockwise front faces. Lines: 2 per
  /// segment. Points: unused (every position is a point).
  std::vector<std::uint32_t> indices;
  int materialIndex = -1;

  std::vector<MorphTarget> morphTargets;
  /// Default morph weights (one per target). The emitted coordinates are the
  /// base plus these weighted targets, unless the placing node overrides them.
  std::vector<float> morphWeights;

  /// Skin influences, empty or one entry per position. Meaningful only on a
  /// node that names a skin.
  std::vector<JointInfluences> influences;

  /// Points only: the splats of a KHR_gaussian_splatting primitive, emitted
  /// as a GaussianSplats node instead of a Shape.
  std::optional<ImportSplats> splats;
  /// Feature ID sets and their shared structural property tables.
  std::shared_ptr<nodes::MetadataSet> featureMetadata;
  /// Optional base tangent per vertex, with the bitangent sign in w.
  std::vector<Vec4> tangents;
};

struct ImportCamera {
  enum class Kind { Perspective, Orthographic };
  std::string name;
  Kind kind = Kind::Perspective;
  float yfov = 0.785398f; ///< perspective: vertical field of view, radians
  float aspectRatio = 0;  ///< width / height; 0 when the source does not say
  float xmag = 1, ymag = 1; ///< orthographic half extents
  float znear = 0.1f;
  float zfar = 0; ///< 0 = infinite
  /// Camera frame within its node (identity: at the origin looking down -Z).
  Mat4 local;
};

struct ImportLight {
  /// Environment: a uniform sky of radiance `color` x `intensity` all round.
  enum class Kind { Directional, Point, Spot, Environment };
  std::string name;
  Kind kind = Kind::Directional;
  Vec3 color{1, 1, 1};
  float intensity = 1.0f;
  float range = 0; ///< 0 = unlimited
  float innerConeAngle = 0;          ///< spot: full-intensity half angle
  float outerConeAngle = 0.785398f;  ///< spot: cut-off half angle
  /// Point and spot falloff (constant, linear, quadratic). glTF lights fall
  /// off with the inverse square.
  Vec3 attenuation{0, 0, 1};
  Vec3 position{0, 0, 0};   ///< within the node
  Vec3 direction{0, 0, -1}; ///< within the node
  bool shadows = false;
};

struct ImportBackground {
  std::vector<Vec3> skyColor{{0, 0, 0}};
  std::vector<float> skyAngle;
  std::vector<Vec3> groundColor;
  std::vector<float> groundAngle;
  float transparency = 0;
  bool textureBackground = false;
  /// Front, back, left, right, top, bottom.
  std::array<std::optional<TextureRef>, 6> faces;
  Vec4 rotation{0, 0, 0, 1}; ///< world orientation of the sky and panorama
};

struct ImportFog {
  Vec3 color{1, 1, 1};
  bool exponential = false;
  float visibilityRange = 0; ///< world metres
};

struct EmbeddedTexture {
  std::string key;     ///< a stable name for diagnostics
  std::string hintExt; ///< "png", "jpg", ... (lower case, no dot)
  /// The encoded file. When `width` and `height` are set instead, raw RGBA8
  /// texels with the top row first (Assimp's uncompressed textures).
  std::vector<std::uint8_t> bytes;
  std::uint32_t width = 0, height = 0;
};

struct HAnimIdentity {
  std::string name;
  std::string version;
  std::int32_t loa = -1;
  std::vector<std::string> info;
  std::string skeletalConfiguration = "BASIC";
  std::map<int, std::string> jointNames; ///< palette node index to HAnim name
};

struct ImportSkin {
  std::string name;
  std::vector<int> joints;          ///< node indices
  std::vector<Mat4> inverseBind;    ///< one per joint; mesh space -> joint space
  int skeleton = -1;                ///< optional common root node
  /// With HAnim identity, joints[0] is the skeleton frame for unweighted
  /// vertices. jointNames identifies the remaining palette entries.
  std::optional<HAnimIdentity> hanim;
};

struct ImportNode {
  std::string name;
  Mat4 localTransform;
  /// The same transform as separate parts, when the source stores it that way
  /// (glTF TRS nodes, every animated node). Emit decomposes `localTransform`
  /// when this is empty.
  std::optional<Trs> trs;
  std::vector<int> meshIndices;
  std::vector<int> childIndices;
  int camera = -1; ///< index into ImportScene::cameras
  int light = -1;  ///< index into ImportScene::lights
  int skin = -1;   ///< index into ImportScene::skins; skins every mesh here
  /// Morph weight override for this node's meshes (empty: the mesh defaults).
  std::vector<float> morphWeights;
  std::vector<ImportFog> localFogs; ///< scoped to this node and its descendants
  /// FALSE hides the node's subtree and turns its lights off (KHR_node_visibility).
  bool visible = true;
};

struct AnimationChannel {
  enum class Path {
    Translation,
    Rotation,
    Scale,
    Weights,
    Visibility,              ///< SCALAR, 0 or not; node path, always stepped
    MaterialBaseColor,       ///< VEC4; diffuse for Phong, emissive for unlit
    MaterialEmissive,        ///< VEC3
    MaterialMetallic,        ///< SCALAR
    MaterialRoughness,       ///< SCALAR
    MaterialAlphaCutoff,     ///< SCALAR
    LightColor,              ///< VEC3
    LightIntensity,          ///< SCALAR
    LightRange,              ///< SCALAR
    LightInnerCone,          ///< SCALAR
    LightOuterCone,          ///< SCALAR
    CameraYfov,              ///< SCALAR
  };
  enum class Interpolation { Linear, Step, CubicSpline };
  Path path = Path::Translation;
  Interpolation interpolation = Interpolation::Linear;
  /// Node index for node paths; material, light or camera index for the
  /// property paths.
  int target = -1;
  std::vector<float> times; ///< seconds, strictly increasing
  /// Flattened output values. CubicSpline stores (in-tangent, value,
  /// out-tangent) per key, as glTF does. Weights store one value per morph
  /// target per key.
  std::vector<float> values;
};

struct ImportAnimation {
  std::string name;
  std::vector<AnimationChannel> channels;
};

struct ImportBvhJoint {
  std::string name;
  int parent = -1;
  Vec3 center;                ///< cumulative offset in the rest frame
  std::vector<Vec3> endSites; ///< cumulative offsets in the same frame
  std::vector<std::string> channels; ///< HAnimMotion position/rotation tokens in BVH order
};

struct ImportBvh {
  std::string name;
  std::vector<ImportBvhJoint> joints; ///< hierarchy in frame-column order
  double frameDuration = 0;
  std::vector<float> values; ///< frame-major; metres for positions, degrees for rotations
};

/// Something an import did not carry over as the model has it.
struct ImportWarning {
  /// What it is about. contentName() gives the names used in loss reports.
  enum class Content {
    File,        ///< a file that the model refers to
    Extension,   ///< a format extension with no more specific entry here
    Hierarchy,   ///< nodes, transforms, variants, scenes
    Geometry,
    Material,
    Texture,
    Light,
    Camera,
    Environment, ///< background and fog
    Animation,
    Skin,        ///< joints, weights and humanoid names
  };
  enum class Effect {
    Dropped,      ///< it is not in the document
    Approximated, ///< the document has something close to it
  };
  Content content = Content::File;
  Effect effect = Effect::Dropped;
  std::string message;
  std::size_t count = 1; ///< how many times it happened
};
using ImportWarnings = std::vector<ImportWarning>;

/// "file", "extension", "hierarchy", ...
const char *contentName(ImportWarning::Content content);
/// "dropped" or "approximated".
const char *effectName(ImportWarning::Effect effect);

struct ImportScene {
  std::vector<ImportNode> nodes;
  std::vector<int> roots; ///< top-level nodes of the scene, in order
  std::vector<ImportMesh> meshes;
  std::vector<ImportMaterial> materials;
  std::vector<ImportCamera> cameras;
  std::vector<ImportLight> lights;
  std::vector<EmbeddedTexture> embedded;
  std::vector<PackedTexture> packed;
  std::vector<ImportSkin> skins;
  std::vector<ImportAnimation> animations;
  std::string copyright; ///< the notice the file carries; the document's `rights` meta
  /// Things the backend read but could not carry.
  ImportWarnings warnings;
  std::optional<ImportBackground> background;
  std::optional<ImportFog> fog;
  std::vector<ImportFog> localFogs; ///< scene-wide LocalFog nodes
  std::optional<ImportBvh> bvh;
};

/// A reference to `pack`, added to the scene unless an equal one is there,
/// with the uv set, wrap and filters of `sampling`.
inline TextureRef addPacked(ImportScene &scene, const PackedTexture &pack, const TextureRef &sampling) {
  const auto sameChannel = [](const PackedChannel &a, const PackedChannel &b) {
    return a.image.has_value() == b.image.has_value() && (!a.image || sameImage(*a.image, *b.image)) &&
           a.channel == b.channel && a.scale == b.scale && a.bias == b.bias;
  };
  const auto same = std::find_if(scene.packed.begin(), scene.packed.end(), [&](const PackedTexture &p) {
    return std::equal(p.channels.begin(), p.channels.end(), pack.channels.begin(), sameChannel);
  });
  TextureRef ref = sampling;
  ref.externalPath.reset();
  ref.embeddedIndex.reset();
  ref.packedIndex = static_cast<int>(same - scene.packed.begin());
  if (same == scene.packed.end()) scene.packed.push_back(pack);
  return ref;
}

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_IMPORT_SCENE_HPP
