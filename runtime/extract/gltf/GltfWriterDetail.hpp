#ifndef X3D_RUNTIME_EXTRACT_GLTF_WRITER_DETAIL_HPP
#define X3D_RUNTIME_EXTRACT_GLTF_WRITER_DETAIL_HPP

#include "GltfWriter.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <map>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::nodes {
class HAnimHumanoid;
class HAnimJoint;
}
namespace x3d::runtime::hanim { struct SkinBinding; }

namespace x3d::runtime::extract::gltf_detail {

using nodes::HAnimHumanoid;
using nodes::HAnimJoint;

constexpr int kArrayBuffer = 34962;
constexpr float kMinRange = 1e-6f; // glTF light range must be positive

// Steps per key interval when glTF's LINEAR between keys is not what the
// interpolator does (HSV colours, splines, squad) or the value is mapped
// non-linearly on the way to glTF.
constexpr int kSubsteps = 8;

std::string num(double v);
std::string quote(const std::string &text);
std::string join(const std::vector<std::string> &parts);
/// The `extras` member with an extras.x3d object that holds `members`, and the
/// text it starts with, up to them.
std::string x3dExtras(const std::string &members);
const std::string &x3dExtrasHead();
std::string array(std::initializer_list<double> values);
// ",\"name\":..." for a node with a DEF name, else "".
std::string nameMember(const X3DNode *node);

float perspectiveFov(float radians);
std::array<double, 4> aimQuaternion(const SFVec3f &dir);
std::array<double, 4> quaternion(const SFRotation &r);
bool isIdentity(const Mat4 &m);
std::shared_ptr<X3DNode> sfNode(const X3DNode &n, const char *name);
std::string matrixJson(const Mat4 &m);

// The largest outer spot cone, a float at or below pi/2 in the nine digits
// written: glTF allows no more, and pi/2 itself rounds up past it.
constexpr float kMaxConeAngle = 1.57079625f;

// A glTF node under construction: `body` is the object's members without the
// closing brace, so children can be appended when everything is known.
struct Node {
  std::string body;
  std::vector<int> children;
  int parent;
};

struct FogScope {
  std::vector<std::string> fogs;
  int node = -1;
};

// One placement of an animated Transform, as the glTF nodes that realise it.
struct TransformInstance {
  int trs = -1;    // translation and rotation live here
  int scale = -1;  // the node carrying scale (trs unless scaleOrientation is used)
  int tail = -1;   // parent for content below the Transform
  bool oriented = false; // scale and tail are helper nodes (scaleOrientation)
  Mat4 after;      // estimated world matrix below this Transform
};

// Static glTF values of a material made from an animated X3D material, for
// the components a channel does not drive.
struct MaterialStatic {
  bool unlit = false;       // KHR_materials_unlit: base colour = emissive
  bool vertexColor = false; // COLOR_0 replaces the base colour's RGB
  MaterialModel model = MaterialModel::Phong;
  std::array<float, 4> base{1, 1, 1, 1};
  std::array<float, 3> emissive{0, 0, 0};
  float metallic = 0, roughness = 1;
};

struct LightStatic {
  LightDesc::Type type = LightDesc::Type::Point;
  SFColor color{1, 1, 1};
  float intensity = 1, radius = 0, beamWidth = 0, cutOffAngle = 0;
};

/// sRGB to linear. UnlitMaterial colours are display-space (ADR-0027); glTF's
/// factors and COLOR_0 are linear. The importer applies the inverse.
float decodeSrgb(float v);
/// §11.2.2.5: lines and points without normals are unlit and take the emissive colour.
bool unlitSurface(const MaterialDesc &m, const MeshData &mesh);

struct MeshAccessors {
  int position = -1, normal = -1, tangent = -1, color = -1, indices = -1;
  std::vector<int> texcoords;
  std::size_t triangles = 0;
};

class Writer {
public:
  Writer(const GltfWriteOptions &options, GltfWriteReport &report);
  void add(const RenderItem &item);
  void setMorphs(const std::vector<GltfMorph> &morphs);
  void setEnvironment(const GltfSceneExtras &extras);
  void addFogScopes(const std::vector<LocalFogDesc> &fogs);
  void prepareSkins(const std::vector<const RenderItem *> &items);
  void setAnimations(const std::vector<GltfAnimation> &animations);
  void add(const LightDesc &light);
  void add(const GltfCamera &camera);
  std::size_t binaryBytes() const;
  std::string finish();

private:
  std::size_t appendBinary(const void *data, std::size_t bytes);
  int view(const void *data, std::size_t bytes, int target);

  int attach(int parent, const std::string &body);
  std::string placement(int &parent, const Mat4 &m);
  int attachFrame(int parent, const Mat4 &m);
  void prioritizeCamera();
  int frameNode(int parent, const Mat4 &below, const PathKey &path);
  void registerTarget(const X3DNode *target, int node);
  int fogParent(const PathKey &path, int parent);
  int contentParent(const PathKey &path, Mat4 &below, bool *retainedFrame = nullptr);

  static const X3DNode *materialNodeOf(const RenderItem &item);
  static const X3DNode *geometryNodeOf(const RenderItem &item);
  const std::vector<std::string> &splatAttributes(const MeshRef &mesh);
  static std::shared_ptr<X3DNode>
  textureAppearanceAt(const std::shared_ptr<X3DNode> &appearance,
                      const std::vector<GltfTextureFieldValue> &fields);
  const std::vector<std::string> &targetsFor(const RenderItem &item,
                                             const GltfMorph &morph,
                                             const MeshAccessors &acc);
  int floatAccessor(std::span<const float> data, int components,
                    const char *type, bool bounds, int target = kArrayBuffer);
  /// `unlit`: the vertex colours are display-space and are decoded to linear.
  const MeshAccessors &accessorsFor(const MeshRef &ref, bool unlit = false);

  const std::unordered_map<const X3DNode *, PathKey> &
  skeletonOf(const X3DNode *humanoid);
  static const std::string &jointName(const HAnimJoint &joint);
  int skinFor(const hanim::SkinBinding &b, const PathKey &frame);
  bool addSkinned(const RenderItem &item);
  std::vector<std::string> skinAttributes(const hanim::SkinBinding &b,
                                          const std::vector<std::uint32_t> &sources);
  std::vector<std::string> displacerTargets(const hanim::SkinBinding &b,
                                            const std::vector<std::uint32_t> &sources);

  int imageFor(const TextureRef &ref);
  std::string textureInfo(const TextureRef &ref, const MeshAccessors &acc,
                          const std::string &extra = {});
  int embedFile(const std::string &url, const std::string &baseUrl);
  int embed(const std::string &png, const char *mime = "image/png");
  int materialFor(const MaterialDesc &m, const MeshData &mesh,
                  const MeshAccessors &acc, const X3DNode *source);

  // One output sampler's keyframes: times may repeat (an X3D jump).
  struct Keys {
    std::vector<float> times;
    std::vector<float> values;
    std::size_t width = 0;
    bool rotation = false; // unit quaternions, kept in one hemisphere
    bool step = false;     // glTF STEP: each key holds until the next
  };

  // The channels of one target in one animation, by X3D field (node paths
  // by their glTF name).
  using FieldChannels = std::map<std::string, const GltfAnimationChannel *>;

  bool fieldAnimated(const X3DNode *node, const char *field) const;
  static std::vector<std::pair<float, bool>>
  timeline(const std::vector<const GltfAnimationChannel *> &channels,
           bool densify);
  static void valueAt(const GltfAnimationChannel &ch, std::size_t width,
                      bool rotation, float time, bool right, float *out);
  template <typename Fn>
  static Keys resample(const std::vector<const GltfAnimationChannel *> &channels,
                       std::size_t width, bool rotation, bool densify, Fn fn);
  int sampler(Keys keys, std::vector<std::string> &samplers);
  void nodeChannel(std::vector<std::string> &channels, int sampler, int node,
                   const char *path);
  void pointerChannel(std::vector<std::string> &channels, int sampler,
                      const std::string &pointer);
  static std::string fieldKey(const GltfAnimationChannel &ch);
  void writeNodeChannels(const X3DNode &target, const FieldChannels &f,
                         std::vector<std::string> &samplers,
                         std::vector<std::string> &channels);
  bool writePointerChannels(const X3DNode &target, const FieldChannels &f,
                            std::vector<std::string> &samplers,
                            std::vector<std::string> &channels);
  void writeAnimations();

  const GltfWriteOptions &options_;
  GltfWriteReport &report_;
  std::vector<std::string> binChunks_;
  std::size_t binBytes_ = 0;
  std::vector<Node> nodes_;
  std::vector<int> roots_;
  std::vector<std::string> sceneExtras_;
  std::map<PathKey, FogScope> fogScopes_;
  int firstCameraNode_ = -1;
  std::size_t itemNodes_ = 0;
  std::vector<std::string> meshes_, materials_, textures_, images_, samplers_,
      accessors_, views_, lights_, cameras_, animationJson_;
  const std::vector<GltfAnimation> *animations_ = nullptr;
  std::unordered_set<const X3DNode *> animatedTargets_;
  std::map<PathKey, TransformInstance> instances_;
  std::unordered_map<const X3DNode *, std::vector<TransformInstance>>
      targetInstances_;
  std::unordered_map<std::string, int> embedded_, fileImages_;
  std::unordered_map<const TexturePixels *, int> decodedImages_;
  std::map<std::pair<const MeshData *, bool>, MeshAccessors> meshAccessors_;
  std::map<std::tuple<const MeshData *, int, const X3DNode *, const GltfMorph *>, int>
      meshIndex_;
  std::map<std::pair<std::string, const X3DNode *>, int> materialIndex_;
  // Animation targets: every field driven on a node, over all animations.
  std::unordered_map<const X3DNode *, std::set<std::string>> animatedFields_;
  std::unordered_map<const X3DNode *, std::vector<int>> materialsBySource_,
      lightsByNode_, camerasByNode_;
  std::unordered_map<int, MaterialStatic> materialStatics_;
  std::vector<LightStatic> lightStatics_; // one per glTF light
  std::unordered_map<const X3DNode *, const GltfMorph *> morphs_;
  // Skins: kept joint nodes, skeleton chains, the skins and bind meshes.
  struct SkinMesh {
    MeshRef mesh;                        // bind-pose copy of the item mesh
    std::vector<std::string> attributes; // JOINTS_n / WEIGHTS_n
    std::vector<std::string> targets;    // Joint displacer morph targets
  };
  std::unordered_set<const X3DNode *> keptTransforms_;
  std::unordered_map<const X3DNode *, std::unordered_map<const X3DNode *, PathKey>>
      skeletons_;
  struct SkinMarker {
    const HAnimHumanoid *humanoid = nullptr;
    std::map<int, std::string> jointNames;
  };
  std::map<int, SkinMarker> skinMarkers_;
  std::map<std::pair<const hanim::SkinBinding *, PathKey>, int> skinIndex_;
  std::vector<std::string> skins_;
  std::map<std::pair<const MeshData *, const hanim::SkinBinding *>, SkinMesh> skinMeshes_;
  std::map<std::tuple<const MeshData *, int>, int> skinMeshIndex_;
  // Mesh nodes of each humanoid's skins with displacer targets, and each
  // Joint displacer's binding and target index.
  std::unordered_map<const X3DNode *, std::vector<int>> skinMeshNodes_;
  std::unordered_map<const X3DNode *, std::pair<const hanim::SkinBinding *, std::size_t>>
      skinDisplacers_;
  std::unordered_map<const X3DNode *, std::vector<int>> morphNodes_;
  std::map<std::tuple<const MeshData *, const X3DNode *, const GltfMorph *>,
           std::vector<std::string>>
      morphTargets_;
  std::unordered_map<const MeshData *, std::vector<std::string>> splatAttributes_;
  bool usesPointer_ = false;
  bool usesUnlit_ = false;
  bool usesSplats_ = false;
};

} // namespace x3d::runtime::extract::gltf_detail

#endif // X3D_RUNTIME_EXTRACT_GLTF_WRITER_DETAIL_HPP
