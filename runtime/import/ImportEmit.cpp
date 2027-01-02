// ImportEmit.cpp — ImportScene -> X3DDocument.
#include "ImportEmit.hpp"

#include "HAnimNames.hpp"
#include "Interpolation.hpp" // quatFromRotation
#include "LocalFogSystem.hpp"
#include "Mat4.hpp"
#include "RecursionLimits.hpp"
#include "SceneBuilder.hpp"
#include "Utf8.hpp"

#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Background.hpp"
#include "x3d/nodes/BooleanSequencer.hpp"
#include "x3d/nodes/Color.hpp"
#include "x3d/nodes/ColorInterpolator.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateInterpolator.hpp"
#include "x3d/nodes/DirectionalLight.hpp"
#include "x3d/nodes/ComposedCubeMapTexture.hpp"
#include "x3d/nodes/EnvironmentLight.hpp"
#include "x3d/nodes/Fog.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/HAnimSite.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/IndexedLineSet.hpp"
#include "x3d/nodes/IndexedTriangleSet.hpp"
#include "x3d/nodes/LocalFog.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/nodes/MultiTextureCoordinate.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/NormalInterpolator.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/PhysicalMaterial.hpp"
#include "x3d/nodes/PixelTexture.hpp"
#include "x3d/nodes/PointLight.hpp"
#include "x3d/nodes/PointSet.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/SpotLight.hpp"
#include "x3d/nodes/Tangent.hpp"
#include "x3d/nodes/TextureBackground.hpp"
#include "x3d/nodes/TextureCoordinate.hpp"
#include "x3d/nodes/TextureProperties.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/UnlitMaterial.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime::importer {

namespace {
using Content = ImportWarning::Content;
using Effect = ImportWarning::Effect;

using namespace x3d::core;
using namespace x3d::nodes;
using RtMat4 = x3d::runtime::Mat4;
using NodePtr = std::shared_ptr<X3DNode>;

constexpr float kPi = 3.14159265358979f;

// ---------------------------------------------------------------- math

RtMat4 toRt(const Mat4 &m) {
  RtMat4 r;
  r.m = m.m;
  return r;
}

Mat4 fromRt(const RtMat4 &m) {
  Mat4 r;
  r.m = m.m;
  return r;
}

Vec4 multiplyQuat(const Vec4 &a, const Vec4 &b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

Vec4 normalizeQuat(Vec4 q) {
  const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
  if (l < 1e-12f) return {0, 0, 0, 1};
  return {q.x / l, q.y / l, q.z / l, q.w / l};
}

SFRotation rotationOf(const Vec4 &q) {
  // atan2 retains small rotations even when a float quaternion's w
  // has rounded to 1. The angle is independent of quaternion magnitude.
  const double axis = std::hypot(static_cast<double>(q.x), q.y, q.z);
  if (axis == 0 || std::hypot(axis, q.w) < 1e-12) return {0, 0, 1, 0};
  return {static_cast<float>(q.x / axis), static_cast<float>(q.y / axis),
          static_cast<float>(q.z / axis), static_cast<float>(2 * std::atan2(axis, q.w))};
}

RtMat4 matFromTrs(const Trs &t) {
  return x3d::runtime::transformMatrix(
      SFVec3f{t.translation.x, t.translation.y, t.translation.z}, rotationOf(t.rotation),
      SFVec3f{t.scale.x, t.scale.y, t.scale.z}, SFVec3f{0, 0, 0}, SFRotation{0, 0, 1, 0});
}

/// Decomposes M = T*R*S. `shear` receives the largest deviation of the
/// rebuilt basis from the original, so callers can report a matrix TRS cannot
/// hold.
Trs decompose(const Mat4 &mat, float *shear = nullptr) {
  const auto &m = mat.m;
  Trs t;
  t.translation = {m[12], m[13], m[14]};
  Vec3 c0{m[0], m[1], m[2]}, c1{m[4], m[5], m[6]}, c2{m[8], m[9], m[10]};
  auto len = [](const Vec3 &v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); };
  float sx = len(c0), sy = len(c1), sz = len(c2);
  // A reflection: put it into the x scale so the rotation stays proper.
  const float det = c0.x * (c1.y * c2.z - c1.z * c2.y) - c0.y * (c1.x * c2.z - c1.z * c2.x) +
                    c0.z * (c1.x * c2.y - c1.y * c2.x);
  if (det < 0) sx = -sx;
  t.scale = {sx, sy, sz};
  auto div = [](Vec3 v, float s, Vec3 fb) {
    if (std::fabs(s) < 1e-12f) return fb;
    return Vec3{v.x / s, v.y / s, v.z / s};
  };
  const Vec3 r0 = div(c0, sx, {1, 0, 0}), r1 = div(c1, sy, {0, 1, 0}), r2 = div(c2, sz, {0, 0, 1});
  RtMat4 rot = RtMat4::identity();
  rot.m[0] = r0.x; rot.m[1] = r0.y; rot.m[2] = r0.z;
  rot.m[4] = r1.x; rot.m[5] = r1.y; rot.m[6] = r1.z;
  rot.m[8] = r2.x; rot.m[9] = r2.y; rot.m[10] = r2.z;
  const SFRotation r = x3d::runtime::rotationFromMatrix(rot);
  const auto q = x3d::runtime::quatFromRotation(r);
  t.rotation = normalizeQuat({static_cast<float>(q.x), static_cast<float>(q.y),
                              static_cast<float>(q.z), static_cast<float>(q.w)});
  if (shear) {
    const RtMat4 back = matFromTrs(t);
    float worst = 0;
    for (int i = 0; i < 12; ++i)
      if (i % 4 != 3) worst = std::max(worst, std::fabs(back.m[i] - m[i]));
    *shear = worst;
  }
  return t;
}

// Finds the axes of a sheared matrix's stretch. One-sided Jacobi
// rotations make the columns of M*axes orthogonal, so ordinary TRS
// decomposition applies in that basis: M = R * axes * S * inverse(axes).
SFRotation scaleAxes(const RtMat4 &local) {
  RtMat4 basis = RtMat4::identity();
  RtMat4 columns = local;
  for (int sweep = 0; sweep < 12; ++sweep) {
    bool changed = false;
    for (int p = 0; p < 2; ++p) {
      for (int q = p + 1; q < 3; ++q) {
        double pp = 0, pq = 0, qq = 0;
        for (int r = 0; r < 3; ++r) {
          const double a = columns.m[4 * p + r], b = columns.m[4 * q + r];
          pp += a * a;
          pq += a * b;
          qq += b * b;
        }
        if (std::abs(pq) <= 1e-7 * std::sqrt(pp * qq)) continue;
        const double angle = 0.5 * std::atan2(2 * pq, qq - pp);
        const double c = std::cos(angle), sn = std::sin(angle);
        for (RtMat4 *m : {&columns, &basis}) {
          for (int r = 0; r < 3; ++r) {
            const double a = m->m[4 * p + r], b = m->m[4 * q + r];
            m->m[4 * p + r] = static_cast<float>(c * a - sn * b);
            m->m[4 * q + r] = static_cast<float>(sn * a + c * b);
          }
        }
        changed = true;
      }
    }
    if (!changed) break;
  }
  return rotationFromMatrix(basis);
}

// X3D transforms, sites and joints can express any affine matrix with oriented scale.
template <class Node>
void setAffineTransform(Node &node, const RtMat4 &matrix) {
  float shear = 0;
  Trs trs = decompose(fromRt(matrix), &shear);
  SFRotation rotation = rotationOf(trs.rotation);
  if (shear > 1e-5f) {
    const SFRotation axes = scaleAxes(matrix);
    trs = decompose(fromRt(matrix * RtMat4::rotation(axes)));
    const SFRotation inverseAxes{axes.x, axes.y, axes.z, -axes.angle};
    rotation = rotationFromMatrix(RtMat4::rotation(rotationOf(trs.rotation)) *
                                  RtMat4::rotation(inverseAxes));
    node.setScaleOrientation(axes);
  }
  node.setRotation(rotation);
  // H-Anim scale is (0,inf); a mirrored source bind keeps its negative axis
  // as authored data (a range warning on validation), not an import failure.
  const SFVec3f scale{trs.scale.x, trs.scale.y, trs.scale.z};
  if constexpr (requires { node.setScaleUnchecked(scale); })
    node.setScaleUnchecked(scale);
  else
    node.setScale(scale);
  node.setTranslation({trs.translation.x, trs.translation.y, trs.translation.z});
}

} // namespace

void setAffine(x3d::nodes::Transform &node, const RtMat4 &matrix) { setAffineTransform(node, matrix); }

namespace {

float clamp01(float v) { return std::clamp(std::isfinite(v) ? v : 0.0f, 0.0f, 1.0f); }
SFColor color3(const Vec3 &c) { return SFColor{clamp01(c.x), clamp01(c.y), clamp01(c.z)}; }

/// Linear to sRGB. PhysicalMaterial takes linear colours like glTF, but
/// UnlitMaterial colours are shown as they are (ADR-0027).
float encodeSrgb(float v) {
  v = clamp01(v);
  return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1.0f / 2.4f) - 0.055f;
}
SFVec3f vec3(const Vec3 &v) { return SFVec3f{v.x, v.y, v.z}; }

SFVec3f unitNormal(const Vec3 &n) {
  const double l = std::hypot(static_cast<double>(n.x), n.y, n.z);
  if (!(l > 0) || !std::isfinite(l)) return SFVec3f{0, 0, 1};
  return SFVec3f{static_cast<float>(n.x / l), static_cast<float>(n.y / l), static_cast<float>(n.z / l)};
}

// ---------------------------------------------------------------- names

std::string boneKey(std::string_view name) {
  if (const auto colon = name.rfind(':'); colon != std::string_view::npos)
    name.remove_prefix(colon + 1);
  std::string key(name);
  std::ranges::transform(key, key.begin(),
                         [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
  return key;
}

// Mixamo and CMU BVH node names, and VRM humanoid bone identifiers.
std::string hanimJointName(std::string_view key, const std::unordered_set<std::string> &sourceKeys) {
  if (std::ranges::find(hanim::standardJointNames(), key, &hanim::HAnimName::name) !=
      hanim::standardJointNames().end())
    return std::string(key);

  // CMU has a LowerBack bone below Spine. Mixamo and VRM start with Spine.
  if (key == "spine") return sourceKeys.contains("lowerback") ? "vt10" : "vl5";
  constexpr std::pair<std::string_view, std::string_view> midline[] = {
      {"hips", "humanoid_root"}, {"lowerback", "vl5"}, {"pelvis", "sacroiliac"},
      {"spine1", "vt6"}, {"chest", "vt6"}, {"spine2", "vt1"}, {"upperchest", "vt1"},
      {"neck", "vc7"}, {"neck1", "vc2"}, {"head", "skullbase"},
      {"jaw", "temporomandibular"}, {"lthumb", "l_carpometacarpal_1"}, {"rthumb", "r_carpometacarpal_1"},
  };
  for (const auto &[source, target] : midline)
    if (source == key) return std::string(target);

  std::string_view side;
  if (key.starts_with("left")) {
    key.remove_prefix(4);
    side = "l_";
  } else if (key.starts_with("right")) {
    key.remove_prefix(5);
    side = "r_";
  } else {
    return {};
  }

  const bool left = side == "l_";
  if (key == "shoulder" && sourceKeys.contains(left ? "leftcollar" : "rightcollar"))
    return std::string(side) + "shoulder";
  constexpr std::pair<std::string_view, std::string_view> limbs[] = {
      {"hip", "hip"}, {"upleg", "hip"}, {"upperleg", "hip"},
      {"leg", "knee"}, {"lowerleg", "knee"}, {"lowleg", "knee"}, {"knee", "knee"},
      {"ankle", "talocrural"},
      {"foot", "talocrural"}, {"toebase", "metatarsophalangeal_2"}, {"toes", "metatarsophalangeal_2"},
      {"collar", "sternoclavicular"}, {"shoulder", "sternoclavicular"},
      {"arm", "shoulder"}, {"uparm", "shoulder"}, {"upperarm", "shoulder"},
      {"elbow", "elbow"}, {"forearm", "elbow"}, {"lowarm", "elbow"}, {"lowerarm", "elbow"},
      {"hand", "radiocarpal"}, {"wrist", "radiocarpal"},
      {"eye", "eyeball_joint"},
  };
  for (const auto &[source, target] : limbs)
    if (source == key) return std::string(side) + std::string(target);

  const bool numbered = key.starts_with("hand");
  if (numbered) key.remove_prefix(4);
  constexpr std::string_view fingers[] = {"thumb", "index", "middle", "ring", "little"};
  for (std::size_t digit = 0; digit < std::size(fingers); ++digit) {
    const auto finger = digit == 4 && key.starts_with("pinky") ? std::string_view("pinky") : fingers[digit];
    if (!key.starts_with(finger)) continue;
    const auto part = key.substr(finger.size());
    std::string_view target;
    if (digit == 0) {
      if (part == "metacarpal" || (numbered && part == "1")) target = "carpometacarpal_";
      if (part == "proximal") {
        // VRM 0.x calls the thumb segments proximal/intermediate/distal.
        // VRM 1.0 calls them metacarpal/proximal/distal.
        const bool legacy = sourceKeys.contains(left ? "leftthumbintermediate" : "rightthumbintermediate");
        target = legacy ? "carpometacarpal_" : "metacarpophalangeal_";
      }
      if (part == "intermediate" || (numbered && part == "2")) target = "metacarpophalangeal_";
      if (part == "distal" || (numbered && part == "3")) target = "carpal_interphalangeal_";
    } else {
      if (part == "proximal" || (numbered && part == "1")) target = "metacarpophalangeal_";
      if (part == "intermediate" || (numbered && part == "2")) target = "carpal_proximal_interphalangeal_";
      if (part == "distal" || (numbered && part == "3")) target = "carpal_distal_interphalangeal_";
    }
    if (!target.empty()) return std::string(side) + std::string(target) + std::to_string(digit + 1);
  }
  return {};
}

// ---------------------------------------------------------------- tracks

/// An X3D interpolator track: fraction keys and one value tuple per key.
struct Track {
  MFFloat keys;
  std::vector<std::vector<float>> values;
};

float hermite(float v0, float b0, float v1, float a1, float dt, float u) {
  const float u2 = u * u, u3 = u2 * u;
  return (2 * u3 - 3 * u2 + 1) * v0 + (u3 - 2 * u2 + u) * dt * b0 + (-2 * u3 + 3 * u2) * v1 +
         (u3 - u2) * dt * a1;
}

/// Converts a glTF-style channel into X3D keys. `comp` floats per value.
/// STEP becomes repeated keys (an X3D jump); CUBICSPLINE and `sampleLinear`
/// channels are sampled `steps` times per interval.
Track buildTrack(const AnimationChannel &ch, std::size_t comp, double duration, bool isQuat,
                 bool sampleLinear, int steps) {
  Track tr;
  const std::size_t n = ch.times.size();
  if (n == 0 || comp == 0) return tr;
  const bool cubic = ch.interpolation == AnimationChannel::Interpolation::CubicSpline;
  const std::size_t stride = cubic ? 3 * comp : comp;
  if (ch.values.size() < n * stride) return tr;
  auto value = [&](std::size_t k) {
    const std::size_t base = k * stride + (cubic ? comp : 0);
    return std::vector<float>(ch.values.begin() + static_cast<std::ptrdiff_t>(base),
                              ch.values.begin() + static_cast<std::ptrdiff_t>(base + comp));
  };
  auto frac = [&](float t) {
    return duration > 0 ? static_cast<float>(std::clamp(t / duration, 0.0, 1.0)) : 0.0f;
  };
  auto push = [&](float t, std::vector<float> v) {
    if (isQuat && v.size() == 4) {
      const Vec4 q = normalizeQuat({v[0], v[1], v[2], v[3]});
      v = {q.x, q.y, q.z, q.w};
    }
    tr.keys.push_back(frac(t));
    tr.values.push_back(std::move(v));
  };
  steps = std::max(1, steps);
  for (std::size_t k = 0; k < n; ++k) {
    const float t0 = ch.times[k];
    push(t0, value(k));
    if (k + 1 == n) break;
    const float t1 = ch.times[k + 1];
    const float dt = t1 - t0;
    if (ch.interpolation == AnimationChannel::Interpolation::Step) {
      push(t1, value(k)); // held to the next key, which then jumps
    } else if (cubic) {
      const std::size_t b0 = k * stride + 2 * comp, a1 = (k + 1) * stride;
      const std::vector<float> v0 = value(k), v1 = value(k + 1);
      for (int s = 1; s < steps; ++s) {
        const float u = static_cast<float>(s) / static_cast<float>(steps);
        std::vector<float> v(comp);
        for (std::size_t c = 0; c < comp; ++c)
          v[c] = hermite(v0[c], ch.values[b0 + c], v1[c], ch.values[a1 + c], dt, u);
        push(t0 + u * dt, std::move(v));
      }
    } else if (sampleLinear) {
      const std::vector<float> v0 = value(k), v1 = value(k + 1);
      for (int s = 1; s < steps; ++s) {
        const float u = static_cast<float>(s) / static_cast<float>(steps);
        std::vector<float> v(comp);
        for (std::size_t c = 0; c < comp; ++c) v[c] = v0[c] + (v1[c] - v0[c]) * u;
        push(t0 + u * dt, std::move(v));
      }
    }
  }
  return tr;
}

// ---------------------------------------------------------------- emitter

struct MaterialOut {
  NodePtr appearance;
  NodePtr material;
};

/// One skinned mesh placed in a humanoid: its range in the shared skinCoord.
struct SkinPart {
  int node = -1;
  int mesh = -1;
  std::size_t offset = 0;
};

struct SkinGroup {
  std::vector<int> skins;
  std::set<int> joints;      ///< node indices named by the skins
  std::set<int> skeleton;    ///< joints plus nodes on the way to them
  int root = -1;             ///< common ancestor; -1: the scene root
  bool rootIsJoint = false;
  const HAnimIdentity *hanim = nullptr;
  std::map<int, std::string> jointNames;
  std::map<int, RtMat4> inverseBind;
  std::vector<int> jointNodes; ///< source indices in emitted joint-list order; -1: no source joint
  MFVec3f bindT, bindS;
  MFRotation bindR;
  std::vector<SkinPart> parts;
  std::shared_ptr<HAnimHumanoid> humanoid;
  NodePtr skinCoord, skinNormal;
  RtMat4 basis = RtMat4::identity(), inverseBasis = RtMat4::identity();
  bool rebased = false, reflected = false;
  /// `basis` without its reflection: `basis` * mirror(). A joint's scale is
  /// positive, so a reflected skeleton is posed as its mirror image.
  RtMat4 jointBasis = RtMat4::identity();
  std::optional<Trs> similarity; ///< `jointBasis`, when it is a rotation and one scale
  bool emitted = false;
};

class Emitter {
public:
  Emitter(const ImportScene &s, const EmitOptions &o, EmitReport &r) : s_(s), o_(o), rep_(r) {}

  x3d::runtime::X3DDocument run() {
    doc_.version = "4.0";
    doc_.profile = x3d::runtime::Profile::Full;
    if (!s_.copyright.empty()) doc_.head.meta.push_back({"rights", s_.copyright, {}, {}, {}, {}});
    const std::size_t nn = s_.nodes.size();
    parent_.assign(nn, -1);
    for (std::size_t i = 0; i < nn; ++i)
      for (int c : s_.nodes[i].childIndices)
        if (validNode(c) && parent_[static_cast<std::size_t>(c)] < 0)
          parent_[static_cast<std::size_t>(c)] = static_cast<int>(i);
    // Only ancestors in the selected scene contribute to the emitted frame.
    for (int r : s_.roots)
      if (validNode(r)) parent_[r] = -1;
    // ImportScene is also a public input. Break cycles before LCA and frame
    // walks follow the parent links. Each node is visited at most twice.
    std::vector<char> state(nn);
    for (std::size_t i = 0; i < nn; ++i) {
      int n = static_cast<int>(i);
      while (n >= 0 && state[n] == 0) {
        state[n] = 1;
        const int parent = parent_[n];
        if (parent >= 0 && state[parent] == 1) {
          parent_[n] = -1;
          rep_.warnings.push_back({Content::Hierarchy, Effect::Dropped, "cycle in import hierarchy; removed parent of node " + std::to_string(n)});
          break;
        }
        n = parent;
      }
      for (n = static_cast<int>(i); n >= 0 && state[n] == 1; n = parent_[n]) state[n] = 2;
    }
    roots_ = s_.roots;
    if (roots_.empty())
      for (std::size_t i = 0; i < nn; ++i)
        if (parent_[i] < 0) roots_.push_back(static_cast<int>(i));
    nodeOut_.assign(nn, nullptr);
    for (const auto &mesh : s_.meshes) left_ += sizeOf(mesh) * 2;
    for (const auto &animation : s_.animations)
      for (const auto &c : animation.channels) left_ += c.values.size() * 32 * sizeof(float);
    scanAnimatedWeights();
    buildSkinGroups();

    if (s_.background) doc_.scene.addRootNode(buildBackground(*s_.background));
    if (s_.fog) doc_.scene.addRootNode(buildFog<Fog>(*s_.fog, 1));
    for (const ImportFog &fog : s_.localFogs)
      doc_.scene.addRootNode(buildFog<LocalFog>(fog, 1));

    for (int r : roots_) {
      if (!validNode(r)) continue;
      const bool inSpanningSkin = std::ranges::any_of(groups_, [r](const SkinGroup &g) {
        return g.root < 0 && g.skeleton.contains(r);
      });
      if (!inSpanningSkin)
        if (NodePtr n = emitNode(r)) doc_.scene.addRootNode(n);
    }
    // Each spanning skin emits its own skeleton at scene level.
    for (std::size_t gi = 0; gi < groups_.size(); ++gi)
      if (groups_[gi].root < 0)
        doc_.scene.addRootNode(emitHumanoid(static_cast<int>(gi)));
    // Cameras and lights no node places.
    for (std::size_t c = 0; c < s_.cameras.size(); ++c)
      if (!placedCameras_.count(static_cast<int>(c)))
        doc_.scene.addRootNode(buildCamera(static_cast<int>(c)));
    for (std::size_t l = 0; l < s_.lights.size(); ++l)
      if (!placedLights_.count(static_cast<int>(l)))
        doc_.scene.addRootNode(buildLight(static_cast<int>(l)));

    applyVisibility();
    if (s_.bvh) emitBvh(*s_.bvh);
    emitAnimations();
    addRoutes();
    flushWarnings();
    return std::move(doc_);
  }

private:
  const ImportScene &s_;
  const EmitOptions &o_;
  EmitReport &rep_;
  x3d::runtime::X3DDocument doc_;
  x3d::runtime::NameAllocator names_;
  struct PendingRoute {
    NodePtr from, to;
    const char *fromField, *toField;
  };
  std::vector<PendingRoute> routes_;
  std::size_t left_ = std::size_t{1} << 30; ///< bytes emit may still write, plus the scene's own
  std::vector<int> parent_, roots_;
  std::vector<NodePtr> nodeOut_;
  std::map<std::pair<int, bool>, MaterialOut> materials_;
  std::map<std::string, NodePtr> textures_;
  std::map<std::pair<int, int>, NodePtr> shapes_; ///< (mesh, node or -1)
  std::map<int, NodePtr> splats_;                  ///< mesh -> GaussianSplats
  /// node -> (mesh, Coordinate, Normal) of shapes whose weights it animates
  std::map<int, std::vector<std::tuple<int, NodePtr, NodePtr>>> morphShapes_;
  /// EmitOptions::liveMorphs: the displacers of each node, by morph target.
  std::map<int, std::vector<MFNode>> displacers_;
  std::map<int, std::vector<NodePtr>> lightNodes_, cameraNodes_;
  std::set<int> placedCameras_, placedLights_;
  NodePtr whiteCube_;
  std::set<int> animatedWeightNodes_, animatedVisibilityNodes_;
  std::set<int> movedNodes_, turnedNodes_, scaledNodes_; ///< targets of translation, rotation, scale channels
  /// How a channel on a source node becomes values of the joint it was folded
  /// into: the mirror image, the humanoid's basis, then the joint's center.
  struct PoseFrame {
    bool mirrored = false;
    std::optional<Trs> basis;
    SFVec3f center{0, 0, 0};
  };
  std::map<int, PoseFrame> poseFrames_;
  /// Nodes X3D does not hide with the glTF node that holds them: lights, and
  /// skinned meshes, which move to HAnimHumanoid.skin.
  struct Gated {
    int node;
    NodePtr target;
    const char *field;
  };
  std::vector<Gated> gated_;
  std::vector<SkinGroup> groups_;
  std::vector<int> skinGroupOf_;   ///< skin -> group
  std::vector<int> groupAtNode_;   ///< node -> group whose humanoid sits there
  std::map<std::string, ImportWarning> counts_;
  std::set<int> morphReported_;       ///< meshes whose morph targets are counted
  std::set<std::string> morphNames_;  ///< of those meshes

  bool validNode(int i) const { return i >= 0 && static_cast<std::size_t>(i) < s_.nodes.size(); }
  // Reported once with a count, however many nodes it happens to.
  void counted(Content content, Effect effect, const std::string &what, std::size_t count = 1) {
    const auto it = counts_.try_emplace(what, ImportWarning{content, effect, what, 0}).first;
    it->second.count += count;
  }
  void dropped(Content content, const std::string &what) { counted(content, Effect::Dropped, what); }
  void approximated(Content content, const std::string &what) { counted(content, Effect::Approximated, what); }

  // ImportScene is public input: a hierarchy deeper than kMaxNestingDepth is
  // cut there (reported) instead of recursing until the stack runs out.
  std::size_t depth_ = 0;
  struct DepthScope {
    std::size_t &depth;
    explicit DepthScope(std::size_t &d) : depth(d) { ++depth; }
    ~DepthScope() { --depth; }
    DepthScope(const DepthScope &) = delete;
    DepthScope &operator=(const DepthScope &) = delete;
  };
  bool tooDeep() {
    if (depth_ < x3d::kMaxNestingDepth) return false;
    dropped(Content::Hierarchy, "hierarchy levels past " + std::to_string(x3d::kMaxNestingDepth) + " dropped");
    return true;
  }

  void flushWarnings() {
    reportMorphNames();
    for (auto &[what, warning] : counts_) {
      warning.message += " (" + std::to_string(warning.count) + ")";
      rep_.warnings.push_back(warning);
    }
  }

  std::string defFor(int node, const std::string &fallbackPrefix) {
    const std::string &nm = s_.nodes[static_cast<std::size_t>(node)].name;
    return names_.make(nm, fallbackPrefix + std::to_string(node));
  }

  void define(const NodePtr &n, const std::string &name) {
    n->setDEF(name);
    doc_.scene.define(name, n);
  }

  void emitBvh(const ImportBvh &bvh) {
    auto humanoid = std::make_shared<HAnimHumanoid>();
    humanoid->setName(bvh.name);
    define(humanoid, names_.make(bvh.name, "Humanoid"));

    MFNode joints, skeleton, segments, sites;
    std::vector<MFNode> children(bvh.joints.size());
    std::string channels;
    for (std::size_t i = 0; i < bvh.joints.size(); ++i) {
      const ImportBvhJoint &source = bvh.joints[i];
      auto joint = std::make_shared<HAnimJoint>();
      joint->setName(source.name);
      if (o_.hanim) joint->setDescription(source.name);
      joint->setCenter(vec3(source.center));
      define(joint, names_.make(source.name, "Joint" + std::to_string(i)));
      joints.push_back(joint);
      if (source.parent >= 0 && static_cast<std::size_t>(source.parent) < i)
        children[static_cast<std::size_t>(source.parent)].push_back(joint);
      else
        skeleton.push_back(joint);
      MFNode endpoints;
      for (Vec3 center : source.endSites) {
        auto site = std::make_shared<HAnimSite>();
        const std::string def = names_.make(source.name + "_end", "EndSite");
        site->setName(def);
        site->setTranslation(vec3(center));
        define(site, def);
        endpoints.push_back(site);
        sites.push_back(site);
      }
      if (!endpoints.empty()) {
        // A segment carries the end sites without changing their joint-space
        // placement. HAnimJoint only accepts joints and segments as children.
        auto segment = std::make_shared<HAnimSegment>();
        const auto name = names_.make(source.name + "_segment", "EndSegment");
        segment->setName(name);
        segment->setChildren(std::move(endpoints));
        define(segment, name);
        children[i].push_back(segment);
        segments.push_back(segment);
      }
      if (i) channels += ' ';
      channels += std::to_string(source.channels.size());
      for (const auto &channel : source.channels) channels += " " + channel;
    }
    for (std::size_t i = 0; i < joints.size(); ++i)
      dynamic_cast<HAnimJoint &>(*joints[i]).setChildren(std::move(children[i]));
    humanoid->setSkeleton(skeleton);
    humanoid->setJoints(joints);
    humanoid->setSegments(std::move(segments));
    if (o_.hanim) mapJoints(*humanoid, joints);
    // The motion addresses joints by their emitted (possibly mapped) names.
    std::string jointNames;
    for (std::size_t i = 0; i < joints.size(); ++i) {
      if (i) jointNames += ' ';
      jointNames += dynamic_cast<const HAnimJoint &>(*joints[i]).getName();
    }

    auto motion = std::make_shared<HAnimMotion>();
    motion->setName(bvh.name);
    motion->setJoints(std::move(jointNames));
    motion->setChannels(std::move(channels));
    motion->setFrameDuration(bvh.frameDuration);
    motion->setValues(bvh.values);
    motion->setEnabled(o_.autoplay != Autoplay::None);
    define(motion, names_.make(bvh.name + "_motion", "Motion"));
    humanoid->setMotions(MFNode{motion});
    humanoid->setSites(std::move(sites));
    doc_.scene.addRootNode(humanoid);
    ++rep_.humanoids;
    rep_.joints += bvh.joints.size();
  }

  // ---------------------------------------------------------- materials

  std::string mappingName(int uvSet) const { return "uv" + std::to_string(uvSet); }

  /// The uv sets a material samples, in slot order.
  std::vector<int> uvSetsOf(int materialIndex) const {
    std::vector<int> out;
    if (materialIndex < 0 || static_cast<std::size_t>(materialIndex) >= s_.materials.size())
      return out;
    const TextureSlots &t = s_.materials[static_cast<std::size_t>(materialIndex)].textures;
    for (const auto *slot : {&t.baseColor, &t.normal, &t.emissive, &t.occlusion,
                             &t.metallicRoughness, &t.specular, &t.shininess, &t.ambient})
      if (slot->has_value() && std::find(out.begin(), out.end(), (*slot)->uvSet) == out.end())
        out.push_back((*slot)->uvSet);
    return out;
  }

  static x3d::core::TextureMinificationModeChoices minFilter(TextureFilter f) {
    using M = x3d::core::TextureMinificationModeChoices;
    switch (f) {
      case TextureFilter::Default: return M::DEFAULT;
      case TextureFilter::Nearest: return M::NEAREST_PIXEL;
      case TextureFilter::Linear: return M::AVG_PIXEL;
      case TextureFilter::NearestMipmapNearest: return M::NEAREST_PIXEL_NEAREST_MIPMAP;
      case TextureFilter::LinearMipmapNearest: return M::AVG_PIXEL_NEAREST_MIPMAP;
      case TextureFilter::NearestMipmapLinear: return M::NEAREST_PIXEL_AVG_MIPMAP;
      case TextureFilter::LinearMipmapLinear: return M::AVG_PIXEL_AVG_MIPMAP;
    }
    return M::DEFAULT;
  }

  static x3d::core::TextureMagnificationModeChoices magFilter(TextureFilter f) {
    using M = x3d::core::TextureMagnificationModeChoices;
    switch (f) {
      case TextureFilter::Default: return M::DEFAULT;
      case TextureFilter::Nearest:
      case TextureFilter::NearestMipmapNearest:
      case TextureFilter::NearestMipmapLinear: return M::NEAREST_PIXEL;
      case TextureFilter::Linear:
      case TextureFilter::LinearMipmapNearest:
      case TextureFilter::LinearMipmapLinear: return M::AVG_PIXEL;
    }
    return M::DEFAULT;
  }

  static x3d::core::TextureBoundaryModeChoices boundary(TextureWrap w) {
    using B = x3d::core::TextureBoundaryModeChoices;
    switch (w) {
      case TextureWrap::Repeat: return B::REPEAT;
      case TextureWrap::ClampToEdge: return B::CLAMP_TO_EDGE;
      case TextureWrap::MirroredRepeat: return B::MIRRORED_REPEAT;
    }
    return B::REPEAT;
  }

  void dropLayer(const std::string &what, const std::string &part, const std::string &material,
                 const std::vector<std::string> &images) {
    dropped(Content::Material, what);
    if (images.empty()) return;
    std::string text = "material " + material + ": " + part + " image" + (images.size() > 1 ? "s " : " ");
    for (std::size_t i = 0; i < images.size(); ++i) text += (i ? ", " : "") + images[i];
    dropped(Content::Texture, text + " dropped");
  }

  NodePtr texture(const TextureRef &ref) {
    if (!o_.textures) return nullptr;
    const std::string url = urlForRef(*o_.textures, ref);
    if (url.empty()) return nullptr;
    const std::string key = url + "|" + std::to_string(static_cast<int>(ref.wrapS)) + "," +
                            std::to_string(static_cast<int>(ref.wrapT)) + "," +
                            std::to_string(static_cast<int>(ref.minFilter)) + "," +
                            std::to_string(static_cast<int>(ref.magFilter));
    if (auto it = textures_.find(key); it != textures_.end()) return it->second;
    auto tex = std::make_shared<ImageTexture>();
    tex->setUrl(MFString{url});
    tex->setRepeatSUnchecked(ref.wrapS != TextureWrap::ClampToEdge);
    tex->setRepeatTUnchecked(ref.wrapT != TextureWrap::ClampToEdge);
    const bool needsProperties = ref.wrapS == TextureWrap::MirroredRepeat ||
                                 ref.wrapT == TextureWrap::MirroredRepeat ||
                                 ref.minFilter != TextureFilter::Default ||
                                 ref.magFilter != TextureFilter::Default;
    if (needsProperties) {
      auto props = std::make_shared<TextureProperties>();
      props->setBoundaryModeS(boundary(ref.wrapS));
      props->setBoundaryModeT(boundary(ref.wrapT));
      props->setMinificationFilter(minFilter(ref.minFilter));
      props->setMagnificationFilter(magFilter(ref.magFilter));
      const bool mip = ref.minFilter == TextureFilter::Default ||
                       ref.minFilter == TextureFilter::NearestMipmapNearest ||
                       ref.minFilter == TextureFilter::LinearMipmapNearest ||
                       ref.minFilter == TextureFilter::NearestMipmapLinear ||
                       ref.minFilter == TextureFilter::LinearMipmapLinear;
      props->setGenerateMipMapsUnchecked(mip);
      tex->setTexturePropertiesUnchecked(props);
    }
    define(tex, names_.make("Tex", "Tex"));
    textures_.emplace(key, tex);
    ++rep_.textures;
    return tex;
  }

  /// One shared Appearance per material (and a separate unlit one for line
  /// and point geometry, which X3D does not light).
  MaterialOut appearance(int materialIndex, bool linesOrPoints) {
    const auto key = std::make_pair(materialIndex, linesOrPoints);
    if (auto it = materials_.find(key); it != materials_.end()) return it->second;
    MaterialOut out;
    auto app = std::make_shared<Appearance>();
    const bool valid =
        materialIndex >= 0 && static_cast<std::size_t>(materialIndex) < s_.materials.size();
    const ImportMaterial def;
    const ImportMaterial &m = valid ? s_.materials[static_cast<std::size_t>(materialIndex)] : def;
    const std::vector<int> sets = uvSetsOf(materialIndex);
    const bool mapped = sets.size() > 1;
    auto mapping = [&](const std::optional<TextureRef> &r) {
      return (mapped && r) ? mappingName(r->uvSet) : std::string();
    };
    Vec4 base = m.pbr ? m.pbr->baseColor : Vec4{m.diffuse.x, m.diffuse.y, m.diffuse.z, m.opacity};
    // A cut-out material keeps its alpha test, so it stays opaque.
    const float transmission =
        m.pbr && !m.unlit && !linesOrPoints && m.alpha != AlphaMode::Mask ? clamp01(m.transmission) : 0.0f;
    if (transmission > 0) {
      if (m.alpha == AlphaMode::Opaque) base.w = 1; // glTF ignores an opaque material's alpha
      base = transmissive(m, base, transmission);
      approximated(Content::Material, "transmission approximated as PhysicalMaterial transparency");
    }
    const float transparency = 1.0f - clamp01(base.w);
    if (m.pbr && !m.unlit && !linesOrPoints) {
      if (m.clearcoat > 0)
        dropLayer("clearcoat dropped; X3D materials have no coat layer", "clearcoat", m.name, m.clearcoatImages);
      // Metal does not use it.
      const bool plain = m.specularWeight == 1 && m.specularTint.x == 1 && m.specularTint.y == 1 && m.specularTint.z == 1;
      if ((!plain || !m.specularImages.empty()) && m.pbr->metallic < 1)
        dropLayer("specular strength and colour dropped; what is not metal reflects 4% of white light in X3D",
                  "specular", m.name, m.specularImages);
      if (m.ior != 1.5f) dropped(Content::Material, "index of refraction dropped; X3D materials reflect as 1.5");
    }

    if (m.unlit || linesOrPoints) {
      auto mat = std::make_shared<UnlitMaterial>();
      mat->setEmissiveColor(m.pbr ? displayColor({base.x, base.y, base.z}) : color3({base.x, base.y, base.z}));
      mat->setTransparency(transparency);
      if (m.textures.baseColor)
        if (auto t = texture(*m.textures.baseColor)) {
          mat->setEmissiveTexture(t);
          mat->setEmissiveTextureMapping(mapping(m.textures.baseColor));
        }
      out.material = mat;
    } else if (m.pbr) {
      auto mat = std::make_shared<PhysicalMaterial>();
      mat->setBaseColor(color3({base.x, base.y, base.z}));
      mat->setMetallic(clamp01(m.pbr->metallic));
      mat->setRoughness(clamp01(m.pbr->roughness));
      mat->setEmissiveColor(color3(m.emissive));
      if (m.emissive.x > 1 || m.emissive.y > 1 || m.emissive.z > 1)
        approximated(Content::Material, "emissive colours clamped to [0,1]");
      mat->setTransparency(transparency);
      mat->setNormalScaleUnchecked(std::max(0.0f, m.normalScale));
      mat->setOcclusionStrength(clamp01(m.occlusionStrength));
      const TextureSlots &t = m.textures;
      if (t.baseColor)
        if (auto x = texture(*t.baseColor)) {
          mat->setBaseTexture(x);
          mat->setBaseTextureMapping(mapping(t.baseColor));
        }
      if (t.normal)
        if (auto x = texture(*t.normal)) {
          mat->setNormalTexture(x);
          mat->setNormalTextureMapping(mapping(t.normal));
        }
      if (t.emissive)
        if (auto x = texture(*t.emissive)) {
          mat->setEmissiveTexture(x);
          mat->setEmissiveTextureMapping(mapping(t.emissive));
        }
      if (t.occlusion)
        if (auto x = texture(*t.occlusion)) {
          mat->setOcclusionTexture(x);
          mat->setOcclusionTextureMapping(mapping(t.occlusion));
        }
      if (t.metallicRoughness)
        if (auto x = texture(*t.metallicRoughness)) {
          mat->setMetallicRoughnessTexture(x);
          mat->setMetallicRoughnessTextureMapping(mapping(t.metallicRoughness));
        }
      if (t.specular || t.shininess || t.ambient)
        dropped(Content::Texture, "Phong-only texture slots on a metallic-roughness material dropped");
      out.material = mat;
    } else {
      auto mat = std::make_shared<Material>();
      mat->setDiffuseColor(color3({base.x, base.y, base.z}));
      mat->setSpecularColor(color3(m.specular));
      mat->setEmissiveColor(color3(m.emissive));
      mat->setAmbientIntensity(clamp01(m.ambientIntensity));
      mat->setShininess(clamp01(m.shininess));
      mat->setTransparency(transparency);
      mat->setNormalScaleUnchecked(std::max(0.0f, m.normalScale));
      mat->setOcclusionStrength(clamp01(m.occlusionStrength));
      const TextureSlots &t = m.textures;
      if (t.baseColor)
        if (auto x = texture(*t.baseColor)) {
          mat->setDiffuseTexture(x);
          mat->setDiffuseTextureMapping(mapping(t.baseColor));
        }
      if (t.normal)
        if (auto x = texture(*t.normal)) {
          mat->setNormalTexture(x);
          mat->setNormalTextureMapping(mapping(t.normal));
        }
      if (t.emissive)
        if (auto x = texture(*t.emissive)) {
          mat->setEmissiveTexture(x);
          mat->setEmissiveTextureMapping(mapping(t.emissive));
        }
      if (t.occlusion)
        if (auto x = texture(*t.occlusion)) {
          mat->setOcclusionTexture(x);
          mat->setOcclusionTextureMapping(mapping(t.occlusion));
        }
      if (t.specular)
        if (auto x = texture(*t.specular)) {
          mat->setSpecularTexture(x);
          mat->setSpecularTextureMapping(mapping(t.specular));
        }
      if (t.shininess)
        if (auto x = texture(*t.shininess)) {
          mat->setShininessTexture(x);
          mat->setShininessTextureMapping(mapping(t.shininess));
        }
      if (t.ambient)
        if (auto x = texture(*t.ambient)) {
          mat->setAmbientTexture(x);
          mat->setAmbientTextureMapping(mapping(t.ambient));
        }
      if (t.metallicRoughness)
        dropped(Content::Texture, "metallic-roughness textures on a Phong material dropped");
      out.material = mat;
    }
    switch (transmission > 0 && m.alpha == AlphaMode::Opaque ? AlphaMode::Blend : m.alpha) {
      case AlphaMode::Opaque: app->setAlphaMode(x3d::core::AlphaModeChoices::OPAQUE); break;
      case AlphaMode::Mask:
        app->setAlphaMode(x3d::core::AlphaModeChoices::MASK);
        app->setAlphaCutoff(clamp01(m.alphaCutoff));
        break;
      case AlphaMode::Blend: app->setAlphaMode(x3d::core::AlphaModeChoices::BLEND); break;
    }
    app->setMaterial(out.material);
    out.appearance = app;
    if (valid) {
      const std::string base = names_.make(m.name, "Material" + std::to_string(materialIndex));
      define(out.material, linesOrPoints ? names_.make(base + "_unlit", base) : base);
      define(app, names_.make(base + "_appearance", base));
    }
    ++rep_.materials;
    materials_.emplace(key, out);
    return out;
  }

  /// Glass as alpha blending: the share of light a transmissive surface lets
  /// through is what the alpha leaves of the background. That is what neither
  /// face reflects, dimmed by the base colour and the volume's absorption,
  /// which also tint the surface colour.
  static Vec4 transmissive(const ImportMaterial &m, const Vec4 &base, float transmission) {
    auto through = [&](float color, float attenuation) {
      const float kept = m.attenuationDistance > 0 && m.thickness > 0
          ? std::pow(clamp01(attenuation), m.thickness / m.attenuationDistance) : 1.0f;
      return clamp01(color) * (1.0f + (kept - 1.0f) * transmission);
    };
    const Vec3 tint{through(base.x, m.attenuationColor.x), through(base.y, m.attenuationColor.y),
                    through(base.z, m.attenuationColor.z)};
    // At normal incidence; an ior of 0 (the specular-glossiness fallback) reflects all.
    const float r = m.ior > 0 ? (m.ior - 1.0f) / (m.ior + 1.0f) : 1.0f;
    const float pass = (1.0f - r * r) * (1.0f - r * r);
    const float luminance = 0.2126f * tint.x + 0.7152f * tint.y + 0.0722f * tint.z;
    return {tint.x, tint.y, tint.z, clamp01(base.w) * (1.0f - transmission * pass * luminance)};
  }

  static SFColor displayColor(const Vec3 &c) {
    return SFColor{encodeSrgb(c.x), encodeSrgb(c.y), encodeSrgb(c.z)};
  }

  /// Whether X3D shows this mesh with an UnlitMaterial made from linear colours.
  bool unlitFromLinear(const ImportMesh &mesh) const {
    const int i = mesh.materialIndex;
    if (i < 0 || static_cast<std::size_t>(i) >= s_.materials.size()) return false;
    const ImportMaterial &m = s_.materials[static_cast<std::size_t>(i)];
    return m.pbr && (m.unlit || mesh.topology != ImportMesh::Topology::Triangles);
  }

  bool doubleSided(int materialIndex) const {
    if (materialIndex < 0 || static_cast<std::size_t>(materialIndex) >= s_.materials.size())
      return false;
    return s_.materials[static_cast<std::size_t>(materialIndex)].doubleSided;
  }

  /// glTF multiplies vertex colours by the base colour; X3D replaces it.
  Vec4 colorFactor(int materialIndex) const {
    if (materialIndex < 0 || static_cast<std::size_t>(materialIndex) >= s_.materials.size())
      return {1, 1, 1, 1};
    const ImportMaterial &m = s_.materials[static_cast<std::size_t>(materialIndex)];
    return m.pbr ? m.pbr->baseColor : Vec4{1, 1, 1, 1};
  }

  // ---------------------------------------------------------- geometry

  /// The document repeats scene data: one mesh in several skins, a morphed
  /// mesh per key, a track per light. Bound what one emit may write.
  void charge(std::size_t n, std::size_t bytes) {
    if (bytes && n > left_ / bytes)
      throw std::runtime_error("import: the document exceeds the import budget");
    left_ -= n * bytes;
  }

  static std::size_t sizeOf(const ImportMesh &m) {
    std::size_t n = (m.positions.size() + m.normals.size()) * sizeof(SFVec3f) +
                    m.tangents.size() * sizeof(SFVec4f) +
                    m.colors.size() * sizeof(SFColorRGBA) + m.indices.size() * 2 * sizeof(int);
    for (const auto &uv : m.uvSets) n += uv.size() * sizeof(SFVec2f);
    for (const auto &v : m.influences) n += v.size() * (sizeof(int) + sizeof(float));
    return n;
  }

  std::vector<Vec3> morphed(const std::vector<Vec3> &base,
                            const std::vector<MorphTarget> &targets,
                            const std::vector<float> &weights, bool normals) {
    // Blending costs time rather than space; eight vertices weigh one byte.
    charge(1, base.size() / 8 * std::min(targets.size(), weights.size()));
    std::vector<Vec3> out = base;
    for (std::size_t t = 0; t < targets.size() && t < weights.size(); ++t) {
      const auto &d = normals ? targets[t].normals : targets[t].positions;
      if (d.size() != out.size() || weights[t] == 0) continue;
      for (std::size_t i = 0; i < out.size(); ++i) {
        out[i].x += weights[t] * d[i].x;
        out[i].y += weights[t] * d[i].y;
        out[i].z += weights[t] * d[i].z;
      }
    }
    return out;
  }

  // X3D shapes have no morph weights: the weights and their animation are baked
  // into points and normals, unless the targets stay as displacers.
  void reportMorphs(int meshIndex) {
    const auto &targets = s_.meshes[static_cast<std::size_t>(meshIndex)].morphTargets;
    if (targets.empty() || !morphReported_.insert(meshIndex).second) return;
    if (o_.liveMorphs) {
      const auto n = std::ranges::count_if(targets, [](const MorphTarget &t) { return !t.normals.empty(); });
      if (n) counted(Content::Geometry, Effect::Approximated,
                     "morph target normals dropped; HAnimDisplacer moves points and the normals stay those of the base mesh",
                     static_cast<std::size_t>(n));
      return;
    }
    counted(Content::Geometry, Effect::Approximated,
            "morph targets baked into the points with their weights and animation; the weights cannot be changed afterwards",
            targets.size());
    for (const MorphTarget &t : targets)
      if (!t.name.empty()) morphNames_.insert(t.name);
  }

  void reportMorphNames() {
    if (morphNames_.empty()) return;
    // Text of the file, so bounded.
    constexpr std::size_t kMaxNames = 20, kMaxNameBytes = 80;
    std::string text = "morph target names dropped: ";
    std::size_t listed = 0;
    for (const std::string &name : morphNames_) {
      if (listed == kMaxNames) {
        text += ", ...";
        break;
      }
      if (listed++) text += ", ";
      text += x3d::codec::utf8::sanitize(std::string_view(name).substr(0, kMaxNameBytes));
      if (name.size() > kMaxNameBytes) text += "...";
    }
    counted(Content::Geometry, Effect::Dropped, text, morphNames_.size());
  }

  const std::vector<float> &weightsFor(int node, const ImportMesh &mesh) const {
    if (validNode(node) && !s_.nodes[static_cast<std::size_t>(node)].morphWeights.empty())
      return s_.nodes[static_cast<std::size_t>(node)].morphWeights;
    return mesh.morphWeights;
  }

  /// The weights to bake into the points: none when they stay live.
  std::vector<float> bakedWeights(int node, const ImportMesh &mesh) const {
    return o_.liveMorphs ? std::vector<float>{} : weightsFor(node, mesh);
  }

  /// One HAnimDisplacer for each morph target of `mesh` as `node` places it, with
  /// the live weight. `owner` starts their names, `offset` is the mesh's first
  /// point in the coord they move and `move` takes a displacement to its frame.
  template <class Move>
  MFNode displacersOf(const ImportMesh &mesh, int node, const std::string &owner, std::size_t offset,
                      Move move) {
    MFNode out;
    const auto &weights = weightsFor(node, mesh);
    auto &byTarget = displacers_[node];
    byTarget.resize(std::max(byTarget.size(), mesh.morphTargets.size()));
    for (std::size_t t = 0; t < mesh.morphTargets.size(); ++t) {
      const MorphTarget &target = mesh.morphTargets[t];
      MFInt32 index;
      MFVec3f moves;
      if (target.positions.size() == mesh.positions.size()) {
        charge(1, target.positions.size() * (sizeof(int) + sizeof(SFVec3f)));
        for (std::size_t i = 0; i < target.positions.size(); ++i) {
          const Vec3 &d = target.positions[i];
          if (d.x == 0 && d.y == 0 && d.z == 0) continue;
          index.push_back(static_cast<int>(offset + i));
          moves.push_back(move(d));
        }
      }
      constexpr std::size_t kMaxNameBytes = 80;
      std::string name = x3d::codec::utf8::sanitize(std::string_view(target.name).substr(0, kMaxNameBytes));
      if (name.empty()) name = "Target" + std::to_string(t);
      auto displacer = std::make_shared<HAnimDisplacer>();
      define(displacer, names_.make(owner + "_" + name, "Displacer"));
      displacer->setName(std::move(name));
      displacer->setCoordIndex(std::move(index));
      displacer->setDisplacements(std::move(moves));
      displacer->setWeight(t < weights.size() ? weights[t] : 0.0f);
      byTarget[t].push_back(displacer);
      out.push_back(displacer);
    }
    return out;
  }

  static MFVec3f toMF(const std::vector<Vec3> &v) {
    MFVec3f out;
    out.reserve(v.size());
    for (const auto &p : v) out.push_back(vec3(p));
    return out;
  }

  static MFVec3f toNormals(const std::vector<Vec3> &v) {
    MFVec3f out;
    out.reserve(v.size());
    for (const auto &n : v) out.push_back(unitNormal(n));
    return out;
  }

  /// TextureCoordinate or MultiTextureCoordinate for the sets the material
  /// samples (set 0 when it samples none).
  NodePtr texCoordFor(const ImportMesh &mesh, int materialIndex) {
    std::vector<int> sets = uvSetsOf(materialIndex);
    if (sets.empty()) sets.push_back(0);
    auto one = [&](int set) -> std::shared_ptr<TextureCoordinate> {
      if (set < 0 || static_cast<std::size_t>(set) >= mesh.uvSets.size()) return nullptr;
      const auto &uv = mesh.uvSets[static_cast<std::size_t>(set)];
      if (uv.size() != mesh.positions.size()) return nullptr;
      auto tc = std::make_shared<TextureCoordinate>();
      MFVec2f pts;
      pts.reserve(uv.size());
      for (const auto &t : uv) pts.push_back(SFVec2f{t.x, t.y});
      tc->setPoint(pts);
      return tc;
    };
    if (sets.size() == 1) {
      auto tc = one(sets[0]);
      if (!tc && !(sets[0] == 0 && mesh.uvSets.empty()))
        dropped(Content::Texture, "textures on a missing texture coordinate set dropped");
      return tc;
    }
    auto multi = std::make_shared<MultiTextureCoordinate>();
    MFNode list;
    for (int set : sets) {
      if (auto tc = one(set)) {
        tc->setMapping(mappingName(set));
        list.push_back(tc);
      } else {
        dropped(Content::Texture, "textures on a missing texture coordinate set dropped");
      }
    }
    if (list.empty()) return nullptr;
    multi->setTexCoord(list);
    return multi;
  }

  NodePtr tangentNode(const ImportMesh &mesh) {
    if (mesh.tangents.empty()) return nullptr;
    if (mesh.tangents.size() != mesh.positions.size()) {
      dropped(Content::Geometry, "incomplete tangent vectors dropped");
      return nullptr;
    }
    // The glTF validator allows this much error in a unit vector's length.
    // X3D limits each component to [-1, 1], so clamp the excess.
    constexpr float kLimit = 1.0005f;
    const auto unit = [](float v) { return std::abs(v) <= kLimit ? std::clamp(v, -1.0f, 1.0f) : v; };
    MFVec4f vectors;
    vectors.reserve(mesh.tangents.size());
    for (auto t : mesh.tangents) {
      t.x = unit(t.x);
      t.y = unit(t.y);
      t.z = unit(t.z);
      // A partial stream would associate the remaining vectors with the
      // wrong vertices. Check before calling the range-checked X3D setter.
      if (!(std::abs(t.x) <= 1 && std::abs(t.y) <= 1 && std::abs(t.z) <= 1 && std::abs(t.w) == 1) ||
          (t.x == 0 && t.y == 0 && t.z == 0)) {
        dropped(Content::Geometry, "invalid tangent vectors dropped");
        return nullptr;
      }
      vectors.push_back({t.x, t.y, t.z, t.w});
    }
    auto tangent = std::make_shared<Tangent>();
    tangent->setVector(std::move(vectors));
    doc_.version = "4.1";
    return tangent;
  }

  NodePtr colorNode(const ImportMesh &mesh) {
    if (mesh.colors.size() != mesh.positions.size() || mesh.colors.empty()) return nullptr;
    const Vec4 f = colorFactor(mesh.materialIndex);
    const bool encode = unlitFromLinear(mesh);
    auto rgb = [&](const Vec4 &x) {
      const Vec3 c{x.x * f.x, x.y * f.y, x.z * f.z};
      return encode ? displayColor(c) : color3(c);
    };
    if (mesh.colorsHaveAlpha) {
      auto c = std::make_shared<ColorRGBA>();
      MFColorRGBA v;
      v.reserve(mesh.colors.size());
      for (const auto &x : mesh.colors) {
        const SFColor c = rgb(x);
        v.push_back(SFColorRGBA{c.r, c.g, c.b, clamp01(x.w * f.w)});
      }
      c->setColor(v);
      return c;
    }
    auto c = std::make_shared<Color>();
    MFColor v;
    v.reserve(mesh.colors.size());
    for (const auto &x : mesh.colors) v.push_back(rgb(x));
    c->setColor(v);
    return c;
  }

  /// Builds a Shape for `meshIndex` as placed by `node` (whose morph weights
  /// apply). Returns the Coordinate and Normal it used.
  std::shared_ptr<Shape> buildShape(int meshIndex, int node, NodePtr *coordOut,
                                    NodePtr *normalOut) {
    const ImportMesh &mesh = s_.meshes[static_cast<std::size_t>(meshIndex)];
    charge(1, sizeOf(mesh));
    reportMorphs(meshIndex);
    const auto w = bakedWeights(node, mesh);
    auto coord = std::make_shared<Coordinate>();
    coord->setPoint(toMF(morphed(mesh.positions, mesh.morphTargets, w, false)));
    std::shared_ptr<Normal> normal;
    if (mesh.normals.size() == mesh.positions.size() && !mesh.normals.empty() &&
        mesh.topology == ImportMesh::Topology::Triangles) {
      normal = std::make_shared<Normal>();
      normal->setVector(toNormals(morphed(mesh.normals, mesh.morphTargets, w, true)));
    }
    auto shape = std::make_shared<Shape>();
    if (mesh.featureMetadata) shape->setMetadata(mesh.featureMetadata);
    const bool linear = mesh.topology != ImportMesh::Topology::Triangles;
    shape->setAppearance(appearance(mesh.materialIndex, linear).appearance);
    const std::size_t nv = mesh.positions.size();
    switch (mesh.topology) {
      case ImportMesh::Topology::Triangles: {
        auto its = std::make_shared<IndexedTriangleSet>();
        MFInt32 idx;
        idx.reserve(mesh.indices.size());
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
          if (mesh.indices[i] >= nv || mesh.indices[i + 1] >= nv || mesh.indices[i + 2] >= nv) {
            dropped(Content::Geometry, "triangles with out-of-range indices dropped");
            continue;
          }
          for (int k = 0; k < 3; ++k) idx.push_back(static_cast<int>(mesh.indices[i + k]));
        }
        its->setIndexUnchecked(idx);
        its->setCoord(coord);
        if (normal) {
          its->setNormal(normal);
          if (auto tangent = tangentNode(mesh)) its->setTangent(tangent);
        } else if (mesh.flatNormals) its->setNormalPerVertexUnchecked(false);
        if (auto tc = texCoordFor(mesh, mesh.materialIndex)) its->setTexCoord(tc);
        if (auto c = colorNode(mesh)) its->setColor(c);
        its->setSolidUnchecked(!doubleSided(mesh.materialIndex));
        its->setCcwUnchecked(true);
        shape->setGeometry(its);
        break;
      }
      case ImportMesh::Topology::Lines: {
        auto ils = std::make_shared<IndexedLineSet>();
        MFInt32 idx;
        for (std::size_t i = 0; i + 1 < mesh.indices.size(); i += 2) {
          if (mesh.indices[i] >= nv || mesh.indices[i + 1] >= nv) continue;
          idx.push_back(static_cast<int>(mesh.indices[i]));
          idx.push_back(static_cast<int>(mesh.indices[i + 1]));
          idx.push_back(-1);
        }
        ils->setCoordIndexUnchecked(idx);
        ils->setCoord(coord);
        if (auto c = colorNode(mesh)) ils->setColor(c);
        shape->setGeometry(ils);
        break;
      }
      case ImportMesh::Topology::Points: {
        auto ps = std::make_shared<PointSet>();
        ps->setCoord(coord);
        if (auto c = colorNode(mesh)) ps->setColor(c);
        shape->setGeometry(ps);
        break;
      }
    }
    if (coordOut) *coordOut = coord;
    if (normalOut) *normalOut = normal;
    ++rep_.shapes;
    return shape;
  }

  /// The Shape for one mesh placement. Shapes are shared (DEF/USE) unless the
  /// node's own morph weights differ or are animated.
  NodePtr shapeFor(int meshIndex, int node) {
    const ImportMesh &mesh = s_.meshes[static_cast<std::size_t>(meshIndex)];
    const bool own = !mesh.morphTargets.empty() &&
                     (animatedWeightNodes_.count(node) ||
                      !s_.nodes[static_cast<std::size_t>(node)].morphWeights.empty());
    const auto key = std::make_pair(meshIndex, own ? node : -1);
    if (auto it = shapes_.find(key); it != shapes_.end()) return it->second;
    NodePtr coord, normal;
    auto shape = buildShape(meshIndex, node, &coord, &normal);
    const std::string base = names_.make(mesh.name, "Mesh" + std::to_string(meshIndex));
    define(shape, base);
    if (o_.liveMorphs && !mesh.morphTargets.empty()) {
      auto segment = std::make_shared<HAnimSegment>();
      define(segment, names_.make(base + "_segment", base));
      segment->setName(segment->getDEF());
      define(coord, names_.make(base + "_coord", base)); // the Shape's too, by USE
      segment->setCoord(coord);
      segment->setDisplacers(displacersOf(mesh, node, base, 0, [](const Vec3 &d) { return vec3(d); }));
      segment->setChildren({shape});
      shapes_.emplace(key, segment);
      return segment;
    }
    if (own && animatedWeightNodes_.count(node)) {
      define(coord, names_.make(base + "_coord", base));
      if (normal) define(normal, names_.make(base + "_normal", base));
      morphShapes_[node].emplace_back(meshIndex, coord, normal);
    }
    shapes_.emplace(key, shape);
    return shape;
  }

  // ----------------------------------------------------------- environment

  NodePtr buildBackground(const ImportBackground &bg) {
    const auto &[front, back, left, right, top, bottom] = bg.faces;
    std::shared_ptr<X3DBackgroundNode> out;
    if (bg.textureBackground) {
      auto node = std::make_shared<TextureBackground>();
      auto face = [&](const std::optional<TextureRef> &ref) -> NodePtr {
        return ref ? texture(*ref) : nullptr;
      };
      node->setFrontTexture(face(front));
      node->setBackTexture(face(back));
      node->setLeftTexture(face(left));
      node->setRightTexture(face(right));
      node->setTopTexture(face(top));
      node->setBottomTexture(face(bottom));
      out = std::move(node);
    } else {
      auto node = std::make_shared<Background>();
      auto urls = [&](const std::optional<TextureRef> &ref) -> MFString {
        if (!ref || !o_.textures) return {};
        const std::string url = urlForRef(*o_.textures, *ref);
        return url.empty() ? MFString{} : MFString{url};
      };
      node->setFrontUrl(urls(front));
      node->setBackUrl(urls(back));
      node->setLeftUrl(urls(left));
      node->setRightUrl(urls(right));
      node->setTopUrl(urls(top));
      node->setBottomUrl(urls(bottom));
      out = std::move(node);
    }
    auto gradient = [&](const std::vector<Vec3> &colors, const MFFloat &angles,
                        float maxAngle) -> std::optional<MFColor> {
      if (colors.empty() && angles.empty()) return std::nullopt;
      if (colors.size() != angles.size() + 1 ||
          !std::is_sorted(angles.begin(), angles.end()) ||
          !std::all_of(angles.begin(), angles.end(),
                       [maxAngle](float v) { return v >= 0 && v <= maxAngle; })) {
        approximated(Content::Environment, "invalid background gradients replaced by their X3D defaults");
        return std::nullopt;
      }
      MFColor stops;
      for (const Vec3 &color : colors) stops.push_back(color3(color));
      return stops;
    };
    if (auto colors = gradient(bg.skyColor, bg.skyAngle, kPi)) {
      out->setSkyColor(std::move(*colors));
      out->setSkyAngle(bg.skyAngle);
    }
    if (auto colors = gradient(bg.groundColor, bg.groundAngle, kPi / 2)) {
      out->setGroundColor(std::move(*colors));
      out->setGroundAngle(bg.groundAngle);
    }
    out->setTransparency(clamp01(bg.transparency));
    const SFRotation rotation = rotationOf(bg.rotation);
    if (rotation.angle == 0) return out;
    auto frame = std::make_shared<Transform>();
    frame->setRotation(rotation);
    frame->setChildren({out});
    ++rep_.transforms;
    return frame;
  }

  template <class FogNode>
  NodePtr buildFog(const ImportFog &fog, float scale) {
    auto node = std::make_shared<FogNode>();
    node->setColor(color3(fog.color));
    node->setFogType(fog.exponential ? FogTypeChoices::EXPONENTIAL : FogTypeChoices::LINEAR);
    const double range = scale > 0 ? double(fog.visibilityRange) / scale : 0;
    const double bounded = std::clamp(range, 0.0, double(std::numeric_limits<float>::max()));
    if (range != bounded || (scale == 0 && fog.visibilityRange > 0))
      approximated(Content::Environment, "fog ranges outside the local coordinate range clamped");
    node->setVisibilityRange(std::isfinite(bounded) ? static_cast<float>(bounded) : 0.0f);
    return node;
  }

  RtMat4 restLocal(int node) { return matFromTrs(trsOf(node)); }

  float scopeScale(int node) {
    RtMat4 world = RtMat4::identity();
    for (int n = node; n >= 0; n = parent_[static_cast<std::size_t>(n)])
      world = restLocal(n) * world;
    return extract::LocalFogSystem::worldScale(world);
  }

  int nearestFogScope(int node) const {
    for (int n = node; n >= 0; n = parent_[static_cast<std::size_t>(n)])
      if (!s_.nodes[static_cast<std::size_t>(n)].localFogs.empty()) return n;
    return -1;
  }

  void appendScopedFogs(MFNode &children, int scope, int frame) {
    const float scale = scopeScale(frame);
    if (scope >= 0) {
      charge(s_.nodes[static_cast<std::size_t>(scope)].localFogs.size(), sizeof(LocalFog));
      for (const auto &fog : s_.nodes[static_cast<std::size_t>(scope)].localFogs)
        children.push_back(buildFog<LocalFog>(fog, scale));
    } else {
      // A mesh moved under a foggy skeleton originally saw only scene fog.
      const ImportFog fallback = s_.localFogs.empty() ? s_.fog.value_or(ImportFog{})
                                                      : s_.localFogs.front();
      children.push_back(buildFog<LocalFog>(fallback, scale));
    }
  }

  /// The X3D 4.1 GaussianSplats node of a KHR_gaussian_splatting mesh,
  /// shared (DEF/USE) by every node that places it.
  NodePtr splatsFor(int meshIndex) {
    if (auto it = splats_.find(meshIndex); it != splats_.end()) return it->second;
    const ImportMesh &mesh = s_.meshes[static_cast<std::size_t>(meshIndex)];
    const ImportSplats &in = *mesh.splats;
    auto g = std::make_shared<GaussianSplats>();
    if (mesh.featureMetadata) g->setMetadata(mesh.featureMetadata);
    g->setPositions(toMF(mesh.positions));
    g->setScales(toMF(in.scales));
    MFQuaternion q;
    q.reserve(in.rotations.size());
    for (const Vec4 &r : in.rotations) q.push_back({r.x, r.y, r.z, r.w});
    g->setOrientations(q);
    g->setOpacities(in.opacities);
    if (in.linearColor) g->setColorSpace(ColorSpaceChoices::LIN_REC709_DISPLAY);
    using Setter = void (GaussianSplats::*)(const MFVec3f &);
    static const Setter setters[16] = {
        &GaussianSplats::setSphericalHarmonicsDegree0Coef0,
        &GaussianSplats::setSphericalHarmonicsDegree1Coef0,
        &GaussianSplats::setSphericalHarmonicsDegree1Coef1,
        &GaussianSplats::setSphericalHarmonicsDegree1Coef2,
        &GaussianSplats::setSphericalHarmonicsDegree2Coef0,
        &GaussianSplats::setSphericalHarmonicsDegree2Coef1,
        &GaussianSplats::setSphericalHarmonicsDegree2Coef2,
        &GaussianSplats::setSphericalHarmonicsDegree2Coef3,
        &GaussianSplats::setSphericalHarmonicsDegree2Coef4,
        &GaussianSplats::setSphericalHarmonicsDegree3Coef0,
        &GaussianSplats::setSphericalHarmonicsDegree3Coef1,
        &GaussianSplats::setSphericalHarmonicsDegree3Coef2,
        &GaussianSplats::setSphericalHarmonicsDegree3Coef3,
        &GaussianSplats::setSphericalHarmonicsDegree3Coef4,
        &GaussianSplats::setSphericalHarmonicsDegree3Coef5,
        &GaussianSplats::setSphericalHarmonicsDegree3Coef6};
    for (std::size_t k = 0; k < in.sh.size() && k < 16; ++k) (g.get()->*setters[k])(toMF(in.sh[k]));
    define(g, names_.make(mesh.name, "Splats" + std::to_string(meshIndex)));
    doc_.version = "4.1"; // GaussianSplats is new in X3D 4.1
    ++rep_.splats;
    return splats_.emplace(meshIndex, g).first->second;
  }

  // ---------------------------------------------------------- cameras, lights

  static bool portrait(const ImportCamera &c) { return c.aspectRatio > 0 && c.aspectRatio < 1; }

  // X3D fieldOfView spans the smaller viewport side; glTF yfov the height.
  static float smallerSideFov(const ImportCamera &c, float yfov) {
    return portrait(c) ? 2.0f * std::atan(std::tan(yfov * 0.5f) * c.aspectRatio) : yfov;
  }

  NodePtr buildCamera(int index) {
    const ImportCamera &c = s_.cameras[static_cast<std::size_t>(index)];
    const Trs t = decompose(c.local);
    NodePtr out;
    if (c.kind == ImportCamera::Kind::Orthographic) {
      auto vp = std::make_shared<OrthoViewpoint>();
      vp->setPosition(vec3(t.translation));
      vp->setOrientation(rotationOf(t.rotation));
      vp->setFieldOfView(MFFloat{-c.xmag, -c.ymag, c.xmag, c.ymag});
      if (!c.name.empty()) vp->setDescription(c.name);
      if (c.znear > 0) vp->setNearDistance(c.znear);
      if (c.zfar > 0) vp->setFarDistance(c.zfar);
      out = vp;
    } else {
      auto vp = std::make_shared<Viewpoint>();
      vp->setPosition(vec3(t.translation));
      vp->setOrientation(rotationOf(t.rotation));
      float fov = smallerSideFov(c, c.yfov);
      if (!(fov > 0) || fov >= kPi) {
        approximated(Content::Camera, "camera fields of view outside (0, pi) replaced by pi/4");
        fov = kPi / 4;
      }
      vp->setFieldOfView(fov);
      if (!c.name.empty()) vp->setDescription(c.name);
      if (c.znear > 0) vp->setNearDistance(c.znear);
      if (c.zfar > 0) vp->setFarDistance(c.zfar);
      out = vp;
    }
    define(out, names_.make(c.name.empty() ? "" : c.name + "_view", "Camera" + std::to_string(index)));
    cameraNodes_[index].push_back(out);
    ++rep_.viewpoints;
    return out;
  }

  // X3D 4.0 light intensity is [0, inf) (X3DLightNode); glTF intensity is
  // written through unchanged, as the exporter writes it. Only a negative
  // value is out of range.
  float lightIntensity(float v) {
    if (v < 0) approximated(Content::Light, "negative light intensities clamped to 0");
    if (!std::isfinite(v)) approximated(Content::Light, "light intensities beyond the range of a float clamped to it");
    return v > 0 ? std::min(v, std::numeric_limits<float>::max()) : 0.0f;
  }

  /// A cube of one white pixel per face, which every uniform environment reflects.
  const NodePtr &whiteCube() {
    if (whiteCube_) return whiteCube_;
    auto pixel = std::make_shared<PixelTexture>();
    pixel->setImage(SFImage{1, 1, 1, {255}});
    define(pixel, names_.make("WhitePixel", ""));
    auto cube = std::make_shared<ComposedCubeMapTexture>();
    cube->setFrontTexture(pixel);
    cube->setBackTexture(pixel);
    cube->setLeftTexture(pixel);
    cube->setRightTexture(pixel);
    cube->setTopTexture(pixel);
    cube->setBottomTexture(pixel);
    define(cube, names_.make("WhiteCube", ""));
    return whiteCube_ = cube;
  }

  NodePtr buildLight(int index) {
    const ImportLight &l = s_.lights[static_cast<std::size_t>(index)];
    const float radius = l.range > 0 ? l.range : std::numeric_limits<float>::max();
    NodePtr out;
    if (l.color.x > 1 || l.color.y > 1 || l.color.z > 1) approximated(Content::Light, "light colours clamped to [0,1]");
    switch (l.kind) {
      case ImportLight::Kind::Directional: {
        auto n = std::make_shared<DirectionalLight>();
        n->setDirection(vec3(l.direction));
        n->setColor(color3(l.color));
        n->setIntensity(lightIntensity(l.intensity));
        n->setGlobal(true);
        out = n;
        break;
      }
      case ImportLight::Kind::Point: {
        auto n = std::make_shared<PointLight>();
        n->setLocation(vec3(l.position));
        n->setColor(color3(l.color));
        n->setIntensity(lightIntensity(l.intensity));
        n->setAttenuationUnchecked(vec3(l.attenuation));
        n->setRadiusUnchecked(radius);
        n->setGlobal(true);
        out = n;
        break;
      }
      case ImportLight::Kind::Spot: {
        auto n = std::make_shared<SpotLight>();
        n->setLocation(vec3(l.position));
        n->setDirection(vec3(l.direction));
        n->setColor(color3(l.color));
        n->setIntensity(lightIntensity(l.intensity));
        n->setAttenuationUnchecked(vec3(l.attenuation));
        n->setRadiusUnchecked(radius);
        const float outer = std::clamp(l.outerConeAngle, 1e-4f, kPi / 2);
        const float inner = std::clamp(l.innerConeAngle, 1e-4f, outer);
        n->setCutOffAngleUnchecked(outer);
        n->setBeamWidthUnchecked(inner);
        n->setGlobal(true);
        out = n;
        break;
      }
      case ImportLight::Kind::Environment: {
        auto n = std::make_shared<EnvironmentLight>();
        n->setColor(color3(l.color));
        n->setIntensity(lightIntensity(l.intensity));
        // Irradiance pi, that of a radiance of 1 all round, over the constant
        // basis function; every other term is 0.
        MFFloat uniform(27, 0.0f);
        std::fill_n(uniform.begin(), 3, kPi / 0.282095f);
        n->setDiffuseCoefficients(std::move(uniform));
        n->setSpecularTexture(whiteCube());
        n->setGlobal(true);
        doc_.version = "4.1"; // EnvironmentLight is new in X3D 4.1
        out = n;
        break;
      }
    }
    if (l.shadows)
      if (auto *light = dynamic_cast<X3DLightNode *>(out.get())) light->setShadows(true);
    define(out, names_.make(l.name.empty() ? "" : l.name + "_light", "Light" + std::to_string(index)));
    lightNodes_[index].push_back(out);
    ++rep_.lights;
    return out;
  }

  // ---------------------------------------------------------- hierarchy

  bool skinnedHere(int node) const {
    const int skin = s_.nodes[static_cast<std::size_t>(node)].skin;
    return skin >= 0 && static_cast<std::size_t>(skin) < skinGroupOf_.size() &&
           skinGroupOf_[static_cast<std::size_t>(skin)] >= 0;
  }

  /// The node's own content (meshes not skinned elsewhere, fog, camera, light).
  void ownContent(int node, MFNode &children) {
    const ImportNode &n = s_.nodes[static_cast<std::size_t>(node)];
    if (!n.localFogs.empty()) appendScopedFogs(children, node, node);
    if (!skinnedHere(node))
      for (int m : n.meshIndices)
        if (m >= 0 && static_cast<std::size_t>(m) < s_.meshes.size())
          children.push_back(s_.meshes[static_cast<std::size_t>(m)].splats ? splatsFor(m)
                                                                           : shapeFor(m, node));
    if (n.camera >= 0 && static_cast<std::size_t>(n.camera) < s_.cameras.size()) {
      children.push_back(buildCamera(n.camera));
      placedCameras_.insert(n.camera);
    }
    if (n.light >= 0 && static_cast<std::size_t>(n.light) < s_.lights.size()) {
      const NodePtr light = buildLight(n.light);
      gated_.push_back({node, light, "on"});
      children.push_back(light);
      placedLights_.insert(n.light);
    }
  }

  Trs trsOf(int node) {
    const ImportNode &n = s_.nodes[static_cast<std::size_t>(node)];
    if (n.trs) return *n.trs;
    float shear = 0;
    Trs t = decompose(n.localTransform, &shear);
    if (shear > 1e-4f) approximated(Content::Hierarchy, "node matrices with shear approximated by translation/rotation/scale");
    return t;
  }

  NodePtr emitNode(int node) {
    if (tooDeep()) return nullptr;
    const DepthScope scope(depth_);
    if (static_cast<std::size_t>(node) < groupAtNode_.size() &&
        groupAtNode_[static_cast<std::size_t>(node)] >= 0)
      return emitHumanoid(groupAtNode_[static_cast<std::size_t>(node)]);
    auto tr = std::make_shared<Transform>();
    if (const ImportNode &n = s_.nodes[static_cast<std::size_t>(node)]; n.trs) {
      tr->setTranslation(vec3(n.trs->translation));
      tr->setRotation(rotationOf(n.trs->rotation));
      tr->setScale(vec3(n.trs->scale));
    } else {
      setAffineTransform(*tr, toRt(n.localTransform));
    }
    MFNode children;
    ownContent(node, children);
    for (int c : s_.nodes[static_cast<std::size_t>(node)].childIndices)
      if (validNode(c) && parent_[static_cast<std::size_t>(c)] == node)
        if (NodePtr n = emitNode(c)) children.push_back(n);
    tr->setChildren(children);
    define(tr, defFor(node, "Node"));
    nodeOut_[static_cast<std::size_t>(node)] = tr;
    ++rep_.transforms;
    return tr;
  }

  // ---------------------------------------------------------- skins

  int lca(int a, int b) const {
    auto up = [&](int n) { return parent_[static_cast<std::size_t>(n)]; };
    auto depth = [&](int n) {
      int d = 0;
      for (; n >= 0; n = up(n)) ++d;
      return d;
    };
    int da = depth(a), db = depth(b);
    for (; da > db; --da) a = up(a);
    for (; db > da; --db) b = up(b);
    while (a != b) {
      a = up(a);
      b = up(b);
    }
    return a;
  }

  void buildSkinGroups() {
    const std::size_t ns = s_.skins.size();
    skinGroupOf_.assign(ns, -1);
    groupAtNode_.assign(s_.nodes.size(), -1);
    // Union skins that share a joint.
    std::vector<int> uf(ns);
    for (std::size_t i = 0; i < ns; ++i) uf[i] = static_cast<int>(i);
    std::function<int(int)> find = [&](int x) {
      return uf[static_cast<std::size_t>(x)] == x ? x
                                                   : uf[static_cast<std::size_t>(x)] =
                                                         find(uf[static_cast<std::size_t>(x)]);
    };
    std::map<int, int> jointOwner;
    for (std::size_t i = 0; i < ns; ++i) {
      const auto &joints = s_.skins[i].joints;
      bool ok = !joints.empty();
      for (int j : joints) ok = ok && validNode(j);
      if (!ok) {
        rep_.warnings.push_back({Content::Skin, Effect::Dropped,
                                 "skin " + std::to_string(i) +
                                     " has no valid joints; its meshes are emitted unskinned"});
        uf[i] = -1;
        continue;
      }
      for (int j : joints) {
        auto [it, fresh] = jointOwner.emplace(j, static_cast<int>(i));
        if (!fresh) uf[static_cast<std::size_t>(find(static_cast<int>(i)))] = find(it->second);
      }
    }
    // A humanoid is emitted at its joints' common ancestor, and one node holds
    // one humanoid: union sets whose ancestors coincide (both skins then share
    // one HAnimHumanoid) rather than drop one of them.
    {
      std::map<int, int> ancestor; // union-find root -> common ancestor of its joints
      for (std::size_t i = 0; i < ns; ++i) {
        if (uf[i] < 0) continue;
        const int r = find(static_cast<int>(i));
        auto [it, fresh] = ancestor.emplace(r, s_.skins[i].joints.front());
        for (int j : s_.skins[i].joints)
          if (it->second >= 0) it->second = lca(it->second, j);
      }
      std::map<int, int> setAt; // ancestor node -> first union-find root there
      for (const auto &[r, node] : ancestor) {
        if (node < 0) continue;
        auto [it, fresh] = setAt.emplace(node, r);
        if (!fresh) {
          uf[static_cast<std::size_t>(find(r))] = find(it->second);
          rep_.warnings.push_back({Content::Skin, Effect::Approximated,
                                   "skins with no shared joint have the same common ancestor (node " +
                                       std::to_string(node) + "); they are emitted as one humanoid"});
        }
      }
    }
    std::map<int, int> groupOfRoot;
    for (std::size_t i = 0; i < ns; ++i) {
      if (uf[i] < 0) continue;
      const int r = find(static_cast<int>(i));
      auto [it, fresh] = groupOfRoot.emplace(r, static_cast<int>(groups_.size()));
      if (fresh) groups_.emplace_back();
      SkinGroup &g = groups_[static_cast<std::size_t>(it->second)];
      g.skins.push_back(static_cast<int>(i));
      const ImportSkin &skin = s_.skins[i];
      g.joints.insert(skin.joints.begin(), skin.joints.end());
      skinGroupOf_[i] = it->second;
    }
    for (std::size_t n = 0; n < s_.nodes.size(); ++n) {
      const int skin = s_.nodes[n].skin;
      if (skin < 0 || static_cast<std::size_t>(skin) >= ns || skinGroupOf_[static_cast<std::size_t>(skin)] < 0)
        continue;
      for (int m : s_.nodes[n].meshIndices)
        if (m >= 0 && static_cast<std::size_t>(m) < s_.meshes.size())
          groups_[static_cast<std::size_t>(skinGroupOf_[static_cast<std::size_t>(skin)])]
              .parts.push_back({static_cast<int>(n), m, 0});
    }
    for (std::size_t gi = 0; gi < groups_.size(); ++gi) {
      SkinGroup &g = groups_[gi];
      int root = *g.joints.begin();
      for (int j : g.joints) {
        root = lca(root, j);
        if (root < 0) break;
      }
      // Remove the synthetic frame only when every skin in this group uses
      // it as such. A shared palette entry in an ordinary skin is a real joint.
      const bool marked = std::all_of(g.skins.begin(), g.skins.end(), [&](int index) {
        const auto &skin = s_.skins[static_cast<std::size_t>(index)];
        return skin.hanim && skin.hanim->loa >= -1 && skin.hanim->loa <= 5 &&
               root >= 0 && skin.skeleton == root && skin.joints.front() == root &&
               (skin.inverseBind.empty() || skin.inverseBind.front().m == Mat4{}.m);
      });
      if (marked) {
        g.hanim = &*s_.skins[static_cast<std::size_t>(g.skins.front())].hanim;
        g.joints.erase(root);
        for (int index : g.skins) {
          const auto &names = s_.skins[static_cast<std::size_t>(index)].hanim->jointNames;
          g.jointNames.insert(names.begin(), names.end());
        }
      }
      g.root = root;
      g.rootIsJoint = root >= 0 && g.joints.count(root);
      for (int j : g.joints)
        for (int x = j; x >= 0 && x != root; x = parent_[static_cast<std::size_t>(x)])
          g.skeleton.insert(x);
      if (g.rootIsJoint) g.skeleton.insert(root);
      if (root >= 0) groupAtNode_[static_cast<std::size_t>(root)] = static_cast<int>(gi);
    }
  }

  void readInverseBinds(SkinGroup &g) {
    // Bind matrices: the inverse of each skin joint's inverse bind matrix;
    // other skeleton nodes keep their rest transform.
    for (int s : g.skins) {
      const ImportSkin &skin = s_.skins[static_cast<std::size_t>(s)];
      for (std::size_t k = g.hanim ? 1 : 0; k < skin.joints.size(); ++k) {
        const RtMat4 ibm = k < skin.inverseBind.size() ? toRt(skin.inverseBind[k]) : RtMat4::identity();
        auto [it, fresh] = g.inverseBind.emplace(skin.joints[k], ibm);
        if (!fresh) {
          float d = 0;
          for (int i = 0; i < 16; ++i) d = std::max(d, std::fabs(it->second.m[i] - ibm.m[i]));
          if (d > 1e-4f) approximated(Content::Skin, "joints bound differently by two skins use the first binding");
        }
      }
    }
  }

  void mapJoints(HAnimHumanoid &humanoid, const MFNode &jointList) {
    std::unordered_set<std::string> sourceKeys;
    for (const auto &ref : jointList)
      sourceKeys.insert(boneKey(dynamic_cast<const HAnimJoint &>(*ref).getDescription()));
    std::unordered_set<std::string_view> names;
    for (const auto &ref : jointList) {
      auto &joint = dynamic_cast<HAnimJoint &>(*ref);
      const auto &source = joint.getDescription();
      auto standard = hanimJointName(boneKey(source), sourceKeys);
      if (standard.empty()) {
        rep_.warnings.push_back({Content::Skin, Effect::Approximated, "HAnim: unmapped joint '" + source + "' (DEF " + joint.getDEF() + ")"});
        joint.setName(source);
      } else {
        joint.setName(std::move(standard));
      }
      if (!names.insert(joint.getName()).second)
        rep_.warnings.push_back({Content::Skin, Effect::Approximated, "HAnim: duplicate joint name '" + joint.getName() + "'"});
    }
    int loa = 4;
    for (const auto &entry : hanim::standardJointNames())
      if (!names.contains(entry.name)) loa = std::min(loa, entry.loa - 1);
    // A set of names alone cannot establish an articulation level. Optional
    // bones may have diagnostics of their own without reducing the base LOA.
    const auto table = hanim::standardJointNames();
    for (const auto &d : hanim::validateHAnim(humanoid)) {
      using Kind = hanim::HAnimDiagnostic::Kind;
      if (d.kind != Kind::UnexpectedJointParent && d.kind != Kind::DuplicateJointName) continue;
      const auto joint = std::ranges::find(table, d.name, &hanim::HAnimName::name);
      if (joint != table.end()) loa = std::min(loa, joint->loa - 1);
    }
    humanoid.setLoa(loa);
  }

  /// The source humanoid's scene-space basis, factored into TRS from nearest
  /// ancestor to farthest. Keep the factors so shear from nested TRS can be
  /// represented without decomposing the combined affine matrix.
  std::vector<Trs> skinFrame(SkinGroup &g) {
    std::vector<Trs> factors;
    int anchor = g.rootIsJoint ? parent_[static_cast<std::size_t>(g.root)] : g.root;
    RtMat4 basis = RtMat4::identity();
    bool reflected = false;
    for (int node = anchor; node >= 0; node = parent_[static_cast<std::size_t>(node)]) {
      Trs t = trsOf(node);
      const auto rotation = rotationOf(t.rotation);
      if (rotation.angle == 0 && t.scale.x == 1 && t.scale.y == 1 && t.scale.z == 1)
        continue;
      t.translation = {};
      reflected ^= std::signbit(t.scale.x) ^ std::signbit(t.scale.y) ^ std::signbit(t.scale.z);
      basis = matFromTrs(t) * basis;
      factors.push_back(t);
    }
    const auto identity = RtMat4::identity();
    if (basis.m == identity.m) return {};
    const auto inverse = basis.tryInverse();
    if (!inverse || !std::ranges::all_of(inverse->m, [](float v) { return std::isfinite(v); })) {
      rep_.warnings.push_back({Content::Skin, Effect::Approximated, "HAnim: singular rig frame; retained source basis"});
      return {};
    }
    g.basis = basis;
    g.inverseBasis = *inverse;
    g.rebased = true;
    g.reflected = reflected;
    g.jointBasis = reflected ? basis * mirror() : basis;
    const auto &m = g.jointBasis.m;
    const auto dot = [&](int a, int b) {
      return static_cast<double>(m[a]) * m[b] + static_cast<double>(m[a + 1]) * m[b + 1] +
             static_cast<double>(m[a + 2]) * m[b + 2];
    };
    const double size = dot(0, 0), slack = 1e-5 * size;
    if (std::abs(dot(4, 4) - size) <= slack && std::abs(dot(8, 8) - size) <= slack &&
        std::abs(dot(0, 4)) <= slack && std::abs(dot(0, 8)) <= slack && std::abs(dot(4, 8)) <= slack)
      g.similarity = decompose(fromRt(g.jointBasis));
    return factors;
  }

  static SFVec3f skinPoint(const SkinGroup &g, const Vec3 &p) {
    return g.rebased ? g.basis.transformPoint(vec3(p)) : vec3(p);
  }

  static SFVec3f skinNormal(const SkinGroup &g, const Vec3 &n) {
    if (!g.rebased) return unitNormal(n);
    // Transform by the inverse transpose of the basis.
    const auto &m = g.inverseBasis.m;
    return unitNormal({m[0]*n.x + m[1]*n.y + m[2]*n.z,
                       m[4]*n.x + m[5]*n.y + m[6]*n.z,
                       m[8]*n.x + m[9]*n.y + m[10]*n.z});
  }

  static RtMat4 mirror() { return RtMat4::scale({-1, 1, 1}); }

  /// mirror() * `t` * mirror()
  static Trs mirrorImage(Trs t) {
    t.translation.x = 0 - t.translation.x;
    t.rotation = {t.rotation.x, 0 - t.rotation.y, 0 - t.rotation.z, t.rotation.w};
    return t;
  }

  /// `basis` * `t`, for a rotation and one scale.
  static Trs rebase(const Trs &basis, const Trs &t) {
    const auto p = matFromTrs(basis).transformDirection(vec3(t.translation));
    const float k = basis.scale.x;
    return {{p.x, p.y, p.z}, multiplyQuat(basis.rotation, t.rotation),
            {k * t.scale.x, k * t.scale.y, k * t.scale.z}};
  }

  /// The frame's factors as rotations with positive scales, for joints that
  /// multiply to SkinGroup::jointBasis.
  static std::vector<Trs> positiveScales(std::vector<Trs> factors) {
    // Signs commute with a scale. Move them past each factor, from the
    // farthest to the nearest, turning its rotation into the signed image.
    float x = 1, y = 1, z = 1;
    for (auto it = factors.rbegin(); it != factors.rend(); ++it) {
      const float det = x * y * z;
      it->rotation = {det * x * it->rotation.x, det * y * it->rotation.y, det * z * it->rotation.z, it->rotation.w};
      if (it->scale.x < 0) x = -x;
      if (it->scale.y < 0) y = -y;
      if (it->scale.z < 0) z = -z;
      it->scale = {std::fabs(it->scale.x), std::fabs(it->scale.y), std::fabs(it->scale.z)};
    }
    // What is left is a mirror(), which jointBasis leaves out, and half turns.
    if (x * y * z < 0) x = -x;
    if (!factors.empty() && (x < 0 || y < 0))
      factors.front().rotation = multiplyQuat(
          factors.front().rotation, x > 0 ? Vec4{1, 0, 0, 0} : y > 0 ? Vec4{0, 1, 0, 0} : Vec4{0, 0, 1, 0});
    return factors;
  }

  /// Rigid content below a joint of a mirrored skeleton, as it was.
  MFNode unmirrored(const SkinGroup &g, MFNode content) {
    if (!g.reflected || content.empty()) return content;
    auto out = std::make_shared<Transform>();
    out->setScale({-1, 1, 1});
    out->setChildren(std::move(content));
    ++rep_.transforms;
    return {out};
  }

  /// Adds the joint's entries to the binding fields, so that its bind matrix
  /// below `parentBind` is `worldBind`. The fields go through the joint's own
  /// center and scaleOrientation. Returns false, adding nothing, when they
  /// cannot hold it: a sheared bind under a joint that uses scaleOrientation
  /// for an uneven scale of its own.
  bool appendJointBind(SkinGroup &g, HAnimJoint &joint, bool scaleAnimated,
                       const RtMat4 &parentBind, const RtMat4 &worldBind) {
    const auto parentInv = parentBind.tryInverse();
    const RtMat4 local = parentBind.m == worldBind.m ? RtMat4::identity()
                         : parentInv ? *parentInv * worldBind : worldBind;
    if (local.m == RtMat4::identity().m) {
      g.bindT.push_back({0, 0, 0});
      g.bindR.push_back({0, 0, 1, 0});
      g.bindS.push_back({1, 1, 1});
      return true;
    }
    const auto split = [&](const SFRotation &axes, float &shear) {
      if (axes.angle == 0) {
        const Trs t = decompose(fromRt(local), &shear);
        return std::pair{rotationOf(t.rotation), vec3(t.scale)};
      }
      const Trs t = decompose(fromRt(local * RtMat4::rotation(axes)), &shear);
      return std::pair{rotationFromMatrix(RtMat4::rotation(rotationOf(t.rotation)) *
                                          RtMat4::rotation({axes.x, axes.y, axes.z, -axes.angle})),
                       vec3(t.scale)};
    };
    float shear = 0;
    auto [rotation, scale] = split(joint.getScaleOrientation(), shear);
    const SFVec3f &live = joint.getScale();
    // The error of a matrix entry grows with the size of the bind.
    float size = 0;
    for (int i = 0; i < 12; ++i)
      if (i % 4 != 3) size = std::max(size, std::fabs(local.m[i]));
    const bool free = !scaleAnimated && live.x == live.y && live.y == live.z;
    if (!free && shear > 1e-4f * size) return false;
    if (free && shear > 1e-5f * size) {
      // One scale on every axis has no orientation, which leaves the field to
      // the binding pose.
      joint.setScaleOrientation(scaleAxes(local));
      std::tie(rotation, scale) = split(joint.getScaleOrientation(), shear);
    }
    if (shear > 1e-3f * size) approximated(Content::Skin, "joint binding matrices with shear approximated");
    const SFVec3f &c = joint.getCenter();
    const SFVec3f turned = local.transformDirection(c);
    g.bindT.push_back({local.m[12] - c.x + turned.x, local.m[13] - c.y + turned.y,
                       local.m[14] - c.z + turned.z});
    g.bindR.push_back(rotation);
    g.bindS.push_back(scale);
    return true;
  }

  /// One HAnimJoint's transform, spread over up to three glTF nodes.
  struct JointParts {
    int pivot = -1; ///< translation (plus center) and rotation
    int size = -1;  ///< scale
    int tail = -1;  ///< the skin's joint; its content and children hang here
    SFVec3f center{0, 0, 0};
    SFRotation scaleOrientation{0, 0, 1, 0};
  };

  /// The exporter writes a joint with a center or a scaleOrientation as a chain
  /// of nodes (GltfWriterScene.cpp, contentParent). Finds the chain that starts
  /// at `node`, or gives `node` alone.
  JointParts jointParts(const SkinGroup &g, int node) {
    JointParts parts{node, node, node, {0, 0, 0}, {0, 0, 1, 0}};
    if (!g.hanim || g.joints.count(node)) return parts;
    // The node below `n`, when nothing but the transform of `n` would be lost.
    const auto only = [&](int n) {
      const ImportNode &source = s_.nodes[static_cast<std::size_t>(n)];
      if (!source.meshIndices.empty() || source.camera >= 0 || source.light >= 0 ||
          !source.localFogs.empty() || !source.visible || animatedVisibilityNodes_.count(n))
        return -1;
      int child = -1;
      for (int c : source.childIndices) {
        if (!validNode(c) || parent_[static_cast<std::size_t>(c)] != n || c == child) continue;
        if (child >= 0) return -1;
        child = c;
      }
      return child;
    };
    const auto still = [&](int n) {
      return !movedNodes_.count(n) && !turnedNodes_.count(n) && !scaledNodes_.count(n);
    };
    const auto isOne = [](const Vec3 &v) { return v.x == 1 && v.y == 1 && v.z == 1; };
    const int second = only(node);
    if (second < 0) return parts;
    if (g.joints.count(second)) {
      const Trs t = trsOf(second);
      if (!still(second) || !isOne(t.scale) || rotationOf(t.rotation).angle != 0) return parts;
      parts.tail = second;
      parts.center = {0 - t.translation.x, 0 - t.translation.y, 0 - t.translation.z};
      return parts;
    }
    const int third = only(second);
    if (third < 0 || !g.joints.count(third) || !still(third) || movedNodes_.count(second) ||
        turnedNodes_.count(second) || scaledNodes_.count(node))
      return parts;
    const Trs first = trsOf(node), size = trsOf(second), tail = trsOf(third);
    const Vec4 rest = normalizeQuat(multiplyQuat(size.rotation, tail.rotation));
    if (!isOne(first.scale) || !isOne(tail.scale) || size.translation.x != 0 ||
        size.translation.y != 0 || size.translation.z != 0 ||
        std::hypot(rest.x, rest.y, rest.z) > 1e-6f)
      return parts;
    parts.size = second;
    parts.tail = third;
    parts.scaleOrientation = rotationOf(size.rotation);
    const SFVec3f back = RtMat4::rotation(parts.scaleOrientation).transformDirection(vec3(tail.translation));
    parts.center = {0 - back.x, 0 - back.y, 0 - back.z};
    return parts;
  }

  /// `basis`: the humanoid's basis, which a joint at the top of the skeleton
  /// carries. X3D has no place for a node between joints that is not a joint.
  NodePtr emitSkeletonNode(SkinGroup &g, int node, MFNode &jointList, MFNode &segments,
                           const std::optional<Trs> &basis, RtMat4 parentBind = RtMat4::identity()) {
    if (tooDeep()) return nullptr;
    const DepthScope scope(depth_);
    JointParts parts = jointParts(g, node);
    Trs t = trsOf(parts.pivot);
    if (parts.size != parts.pivot) t.scale = trsOf(parts.size).scale;
    if (g.reflected) {
      t = mirrorImage(t);
      parts.center.x = 0 - parts.center.x;
      auto &axes = parts.scaleOrientation;
      axes = {axes.x, 0 - axes.y, 0 - axes.z, axes.angle};
    }
    if (basis) t = rebase(*basis, t);
    for (int part : {parts.pivot, parts.size}) poseFrames_[part] = {g.reflected, basis, parts.center};
    node = parts.tail;
    const bool isJoint = !g.hanim || g.joints.count(node);
    const std::string def = defFor(node, "Joint");
    auto joint = std::make_shared<HAnimJoint>();
    const auto name = g.jointNames.find(node);
    joint->setName(name != g.jointNames.end() ? name->second : def);
    if (o_.hanim) joint->setDescription(s_.nodes[static_cast<std::size_t>(node)].name);
    joint->setCenter(parts.center);
    joint->setTranslation({t.translation.x - parts.center.x, t.translation.y - parts.center.y,
                           t.translation.z - parts.center.z});
    joint->setRotation(rotationOf(t.rotation));
    joint->setScaleUnchecked(vec3(t.scale));
    joint->setScaleOrientation(parts.scaleOrientation);
    define(joint, def);
    for (int part : {parts.pivot, parts.size, parts.tail}) nodeOut_[static_cast<std::size_t>(part)] = joint;

    // A node that no skin names is bound with its parent.
    RtMat4 worldBind = parentBind;
    if (isJoint) {
      worldBind = parentBind * transformMatrix(joint->getTranslation(), joint->getRotation(), joint->getScale(),
                                               joint->getCenter(), joint->getScaleOrientation());
      if (const auto ibm = g.inverseBind.find(node); ibm != g.inverseBind.end()) {
        if (const auto bind = ibm->second.tryInverse()) {
          worldBind = g.reflected ? mirror() * *bind * mirror() : *bind;
          if (g.similarity) worldBind = g.jointBasis * worldBind;
        }
        else approximated(Content::Skin, "singular inverse bind matrices replaced by the rest pose");
      }
    }
    NodePtr top = joint;
    if (!appendJointBind(g, *joint, scaledNodes_.count(parts.size) > 0, parentBind, worldBind)) {
      // A joint above that stays at rest takes the whole bind.
      auto holder = std::make_shared<HAnimJoint>();
      const std::string holderName = names_.make(def + "_bind", "BindJoint");
      holder->setName(holderName);
      define(holder, holderName);
      appendJointBind(g, *holder, false, parentBind, worldBind);
      appendJointBind(g, *joint, true, worldBind, worldBind);
      g.jointNodes.push_back(-1);
      jointList.push_back(holder);
      ++rep_.joints;
      holder->setChildren({joint});
      top = holder;
    }
    g.jointNodes.push_back(isJoint ? node : -1);
    jointList.push_back(joint);
    ++rep_.joints;

    MFNode children, rigid;
    ownContent(node, rigid);
    for (int c : s_.nodes[static_cast<std::size_t>(node)].childIndices) {
      if (!validNode(c) || parent_[static_cast<std::size_t>(c)] != node) continue;
      if (g.skeleton.count(c)) {
        if (NodePtr n = emitSkeletonNode(g, c, jointList, segments, std::nullopt, worldBind)) children.push_back(n);
      } else if (NodePtr n = emitNode(c))
        rigid.push_back(n);
    }
    if (!rigid.empty()) {
      // A joint's rigid children move to a Segment. The parent joint's
      // Segment is its sibling, so fog inside that Segment is out of scope.
      const int scope = nearestFogScope(node);
      const int parent = g.root >= 0 ? parent_[static_cast<std::size_t>(g.root)] : -1;
      if (scope >= 0 && scope != node && scope != nearestFogScope(parent))
        appendScopedFogs(rigid, scope, node);
      auto seg = std::make_shared<HAnimSegment>();
      seg->setName(def + "_segment");
      seg->setChildren(unmirrored(g, std::move(rigid)));
      define(seg, names_.make(def + "_segment", def));
      children.push_back(seg);
      segments.push_back(seg);
    }
    joint->setChildren(std::move(children));
    return top;
  }

  NodePtr emitHumanoid(int gi) {
    SkinGroup &g = groups_[static_cast<std::size_t>(gi)];
    if (g.emitted) return nullptr;
    g.emitted = true;
    auto h = std::make_shared<HAnimHumanoid>();
    g.humanoid = h;
    h->setVersion(x3d::core::HanimVersionChoices::_2_0);
    readInverseBinds(g);
    const auto frame = o_.hanim ? skinFrame(g) : std::vector<Trs>{};
    MFNode skeleton, jointList, segments, sites;
    std::string hname;
    std::shared_ptr<Transform> sourcePlacement;
    NodePtr rigidSite;
    if (g.rootIsJoint || g.root < 0) {
      std::string skinName;
      for (int s : g.skins)
        if (!s_.skins[static_cast<std::size_t>(s)].name.empty()) {
          skinName = s_.skins[static_cast<std::size_t>(s)].name;
          break;
        }
      hname = names_.make(skinName, "Humanoid");
      if (g.rootIsJoint) {
        if (NodePtr n = emitSkeletonNode(g, g.root, jointList, segments, g.similarity)) skeleton.push_back(n);
      } else {
        // Joints in several top-level trees: each tree holding joints joins
        // the skeleton.
        for (int r : roots_)
          if (validNode(r) && g.skeleton.count(r))
            if (NodePtr n = emitSkeletonNode(g, r, jointList, segments, g.similarity)) skeleton.push_back(n);
      }
    } else {
      const Trs t = trsOf(g.root);
      hname = defFor(g.root, "Humanoid");
      if (frame.empty()) {
        h->setTranslation(vec3(t.translation));
        h->setRotation(rotationOf(t.rotation));
        h->setScaleUnchecked(vec3(t.scale));
        nodeOut_[static_cast<std::size_t>(g.root)] = h;
      } else {
        sourcePlacement = std::make_shared<Transform>();
        sourcePlacement->setTranslation(vec3(t.translation));
        sourcePlacement->setRotation(rotationOf(t.rotation));
        sourcePlacement->setScale(vec3(t.scale));
        define(sourcePlacement, hname);
        hname = names_.make(hname + "_Humanoid", "Humanoid");
        nodeOut_[static_cast<std::size_t>(g.root)] = sourcePlacement;
        ++rep_.transforms;
      }
      MFNode rigid;
      ownContent(g.root, rigid);
      for (int c : s_.nodes[static_cast<std::size_t>(g.root)].childIndices) {
        if (!validNode(c) || parent_[static_cast<std::size_t>(c)] != g.root) continue;
        if (g.skeleton.count(c)) {
          if (NodePtr n = emitSkeletonNode(g, c, jointList, segments, g.similarity)) skeleton.push_back(n);
        } else if (NodePtr n = emitNode(c))
          rigid.push_back(n);
      }
      if (!rigid.empty()) {
        auto site = std::make_shared<HAnimSite>();
        site->setName(hname + "_site");
        site->setChildren(unmirrored(g, std::move(rigid)));
        define(site, names_.make(hname + "_site", hname));
        if (g.rebased) setAffineTransform(*site, g.jointBasis);
        rigidSite = site;
        sites.push_back(site);
      }
    }
    // The source basis moves into the skeleton and skin data. The inverse
    // factors outside the humanoid preserve placement and all source routes.
    // The top joints carry a basis that is a rotation and one scale. No joint
    // can carry another one while it turns, so that takes joints of its own.
    if (!frame.empty() && !g.similarity && !skeleton.empty()) {
      rep_.warnings.push_back({Content::Skin, Effect::Approximated,
                               "HAnim: uneven rig scale held by an extra joint above the skeleton"});
      for (const auto &t : positiveScales(frame)) {
        auto joint = std::make_shared<HAnimJoint>();
        joint->setRotation(rotationOf(t.rotation));
        joint->setScaleUnchecked(vec3(t.scale));
        joint->setChildren(std::move(skeleton));
        const auto name = names_.make(hname + "_Basis", "Basis");
        joint->setName(name);
        define(joint, name);
        skeleton = {joint};
        jointList.push_back(joint);
        g.jointNodes.push_back(-1);
        g.bindT.push_back({0, 0, 0});
        g.bindR.push_back(joint->getRotation());
        g.bindS.push_back(joint->getScale());
        ++rep_.joints;
      }
    }
    if (rigidSite) skeleton.push_back(rigidSite);
    if (g.hanim) {
      const HAnimIdentity &identity = *g.hanim;
      h->setName(identity.name);
      h->setLoa(identity.loa);
      h->setInfo(identity.info);
      h->setSkeletalConfiguration(identity.skeletalConfiguration);
      HanimVersionChoices version;
      if (from_string(identity.version, version)) h->setVersion(version);
      // X3D 4.0 ends at LOA 4 of HAnim 2.0.
      if (identity.loa == 5 || h->getVersion() != HanimVersionChoices::_2_0) doc_.version = "4.1";
    } else {
      h->setName(hname);
    }
    define(h, hname);
    h->setSkeleton(skeleton);
    h->setJoints(jointList);
    h->setSegments(segments);
    h->setSites(sites);
    // Joints that are all bound without a transform need no binding fields,
    // unless the configuration has a name, which asks for one.
    const auto identity = [](const auto &values, const auto &isIdentity) {
      return std::ranges::all_of(values, isIdentity);
    };
    if (g.hanim && h->getSkeletalConfiguration() == "BASIC" &&
        identity(g.bindT, [](const SFVec3f &v) { return v.x == 0 && v.y == 0 && v.z == 0; }) &&
        identity(g.bindR, [](const SFRotation &r) { return r.angle == 0; }) &&
        identity(g.bindS, [](const SFVec3f &v) { return v.x == 1 && v.y == 1 && v.z == 1; })) {
      g.bindT.clear();
      g.bindR.clear();
      g.bindS.clear();
    }
    // Without a joint, one value still has to back up a named configuration.
    if (jointList.empty() && h->getSkeletalConfiguration() != "BASIC") g.bindT.push_back({0, 0, 0});
    // §26.3.2: BASIC, the default, means that there are no binding fields.
    if (!(g.bindT.empty() && g.bindR.empty() && g.bindS.empty()) && h->getSkeletalConfiguration() == "BASIC")
      h->setSkeletalConfiguration("CUSTOM");
    h->setJointBindingPositions(std::move(g.bindT));
    h->setJointBindingRotations(std::move(g.bindR));
    h->setJointBindingScales(std::move(g.bindS));
    if (o_.hanim) {
      MFNode named;
      for (std::size_t k = 0; k < jointList.size(); ++k)
        if (g.jointNodes[k] >= 0) named.push_back(jointList[k]);
      mapJoints(*h, named);
    }
    bindHumanoid(g, jointList);
    ++rep_.humanoids;
    NodePtr placement = h;
    for (auto it = frame.rbegin(); it != frame.rend(); ++it) {
      const auto rotation = rotationOf(it->rotation);
      auto inverse = std::make_shared<Transform>();
      inverse->setRotation({rotation.x, rotation.y, rotation.z, -rotation.angle});
      inverse->setScaleOrientation(rotation);
      inverse->setScale({1.0f / it->scale.x, 1.0f / it->scale.y, 1.0f / it->scale.z});
      inverse->setChildren({placement});
      placement = inverse;
      ++rep_.transforms;
    }
    if (!sourcePlacement) return placement;
    sourcePlacement->setChildren({placement});
    return sourcePlacement;
  }

  /// Binding pose, skin coordinates and weights for one humanoid.
  void bindHumanoid(SkinGroup &g, const MFNode &jointList) {
    // Skin coordinates: every skinned mesh placement, concatenated.
    MFVec3f points, normals;
    bool anyNormals = false;
    for (auto &part : g.parts) {
      const ImportMesh &m = s_.meshes[static_cast<std::size_t>(part.mesh)];
      charge(1, sizeOf(m));
      reportMorphs(part.mesh);
      part.offset = points.size();
      const auto w = bakedWeights(part.node, m);
      const auto p = morphed(m.positions, m.morphTargets, w, false);
      for (const auto &v : p) points.push_back(skinPoint(g, v));
      if (m.normals.size() == m.positions.size() && !m.normals.empty()) {
        anyNormals = true;
        const auto n = morphed(m.normals, m.morphTargets, w, true);
        normals.resize(part.offset, SFVec3f{0, 0, 1});
        for (const auto &v : n) normals.push_back(skinNormal(g, v));
      }
    }
    normals.resize(points.size(), SFVec3f{0, 0, 1});
    auto coord = std::make_shared<Coordinate>();
    coord->setPoint(std::move(points));
    define(coord, names_.make(g.humanoid->getDEF() + "_skinCoord", "SkinCoord"));
    g.humanoid->setSkinCoord(coord);
    g.skinCoord = coord;
    if (o_.liveMorphs) {
      // X3D 4.1 moves skin points before the joints do, as glTF applies morph targets.
      MFNode displacers;
      for (const auto &part : g.parts)
        for (auto &d : displacersOf(s_.meshes[static_cast<std::size_t>(part.mesh)], part.node,
                                    g.humanoid->getDEF(), part.offset, [&](const Vec3 &move) {
                                      return g.rebased ? g.basis.transformDirection(vec3(move)) : vec3(move);
                                    }))
          displacers.push_back(std::move(d));
      if (!displacers.empty()) doc_.version = "4.1";
      g.humanoid->setDisplacers(std::move(displacers));
    }
    std::shared_ptr<Normal> normal;
    if (anyNormals) {
      normal = std::make_shared<Normal>();
      normal->setVector(std::move(normals));
      define(normal, names_.make(g.humanoid->getDEF() + "_skinNormal", "SkinNormal"));
      g.humanoid->setSkinNormal(normal);
      g.skinNormal = normal;
    }

    // Weights per joint.
    std::map<int, std::pair<MFInt32, MFFloat>> weights;
    MFNode skinShapes;
    const int parent = g.root >= 0 ? parent_[static_cast<std::size_t>(g.root)] : -1;
    const int inheritedFog = nearestFogScope(parent);
    const int skinPlacement = g.rootIsJoint ? parent : g.root;
    for (const auto &part : g.parts) {
      const ImportMesh &m = s_.meshes[static_cast<std::size_t>(part.mesh)];
      const ImportSkin &skin =
          s_.skins[static_cast<std::size_t>(s_.nodes[static_cast<std::size_t>(part.node)].skin)];
      if (m.influences.size() != m.positions.size())
        dropped(Content::Skin, "skinned meshes without per-vertex weights left in the bind pose");
      for (std::size_t v = 0; v < m.influences.size() && v < m.positions.size(); ++v) {
        const auto valid = [&](int ji, float wt) {
          return ji >= 0 && static_cast<std::size_t>(ji) < skin.joints.size() && wt > 0;
        };
        // The source formats blend by weights that add to 1. In X3D a smaller
        // sum leaves the rest of the vertex at its bind position, which is
        // also what a weight of the synthetic frame means.
        float sum = 0;
        for (const auto &[ji, wt] : m.influences[v])
          if (valid(ji, wt)) sum += wt;
        const bool rescale = sum > 0 && std::isfinite(sum) && std::fabs(sum - 1) > 1e-5f;
        for (const auto &[ji, wt] : m.influences[v]) {
          if (!valid(ji, wt) || (ji == 0 && g.hanim)) continue;
          auto &e = weights[skin.joints[static_cast<std::size_t>(ji)]];
          e.first.push_back(static_cast<int>(part.offset + v));
          e.second.push_back(rescale ? wt / sum : wt);
        }
      }
      NodePtr shape = buildSkinShape(g, m, part, coord, normal);
      gated_.push_back({part.node, shape, "visible"});
      const int scope = nearestFogScope(part.node);
      if (scope != inheritedFog) {
        // The emitter moves this mesh into HAnimHumanoid.skin. Restore any
        // fog it no longer inherits from the original glTF node placement.
        auto group = std::make_shared<Group>();
        MFNode children;
        appendScopedFogs(children, scope, skinPlacement);
        children.push_back(std::move(shape));
        group->setChildren(std::move(children));
        shape = std::move(group);
      }
      skinShapes.push_back(std::move(shape));
    }
    for (std::size_t k = 0; k < jointList.size(); ++k) {
      auto it = weights.find(g.jointNodes[k]);
      if (it == weights.end()) continue;
      auto *joint = dynamic_cast<HAnimJoint *>(jointList[k].get());
      joint->setSkinCoordIndexUnchecked(it->second.first);
      joint->setSkinCoordWeight(it->second.second);
    }
    g.humanoid->setSkin(skinShapes);
  }

  NodePtr buildSkinShape(const SkinGroup &g, const ImportMesh &m, const SkinPart &part,
                         const std::shared_ptr<Coordinate> &coord,
                         const std::shared_ptr<Normal> &normal) {
    auto shape = std::make_shared<Shape>();
    if (const auto &meta=m.featureMetadata) {
      if (part.offset && m.topology!=ImportMesh::Topology::Points) {
        auto base=std::make_shared<MetadataInteger>();
        base->setName("vertexOffset");
        base->setValue({static_cast<int>(part.offset)});
        auto fields=meta->getValue();
        fields.push_back(base);
        auto placed=std::make_shared<MetadataSet>();
        placed->setName(meta->getName());
        placed->setValue(std::move(fields));
        shape->setMetadata(placed);
      } else shape->setMetadata(meta);
    }
    const bool linear = m.topology != ImportMesh::Topology::Triangles;
    shape->setAppearance(appearance(m.materialIndex, linear).appearance);
    const int off = static_cast<int>(part.offset);
    const std::size_t nv = m.positions.size();
    if (m.topology == ImportMesh::Topology::Triangles) {
      auto ifs = std::make_shared<IndexedFaceSet>();
      MFInt32 ci, li;
      for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
        if (m.indices[i] >= nv || m.indices[i + 1] >= nv || m.indices[i + 2] >= nv) continue;
        for (int k = 0; k < 3; ++k) {
          ci.push_back(off + static_cast<int>(m.indices[i + k]));
          li.push_back(static_cast<int>(m.indices[i + k]));
        }
        ci.push_back(-1);
        li.push_back(-1);
      }
      ifs->setCoordIndexUnchecked(ci);
      ifs->setCoord(coord);
      if (normal && m.normals.size() == nv && nv > 0) {
        ifs->setNormal(normal);
        ifs->setNormalIndexUnchecked(ci);
      }
      if (!m.tangents.empty()) dropped(Content::Geometry, "tangents on skinned meshes dropped");
      if (auto tc = texCoordFor(m, m.materialIndex)) {
        ifs->setTexCoord(tc);
        ifs->setTexCoordIndexUnchecked(li);
      }
      if (auto c = colorNode(m)) {
        ifs->setColor(c);
        ifs->setColorIndexUnchecked(li);
      }
      ifs->setSolidUnchecked(!doubleSided(m.materialIndex));
      ifs->setCcwUnchecked(!g.reflected);
      ifs->setConvexUnchecked(true);
      shape->setGeometry(ifs);
    } else if (m.topology == ImportMesh::Topology::Lines) {
      auto ils = std::make_shared<IndexedLineSet>();
      MFInt32 ci;
      for (std::size_t i = 0; i + 1 < m.indices.size(); i += 2) {
        if (m.indices[i] >= nv || m.indices[i + 1] >= nv) continue;
        ci.push_back(off + static_cast<int>(m.indices[i]));
        ci.push_back(off + static_cast<int>(m.indices[i + 1]));
        ci.push_back(-1);
      }
      ils->setCoordIndexUnchecked(ci);
      ils->setCoord(coord);
      shape->setGeometry(ils);
    } else {
      dropped(Content::Skin, "skinned point meshes emitted in the bind pose only");
      auto ps = std::make_shared<PointSet>();
      auto own = std::make_shared<Coordinate>();
      const auto first = coord->getPoint().begin() + static_cast<std::ptrdiff_t>(part.offset);
      own->setPoint(MFVec3f(first, first + static_cast<std::ptrdiff_t>(nv)));
      ps->setCoord(own);
      shape->setGeometry(ps);
    }
    define(shape, names_.make(m.name, "SkinMesh" + std::to_string(part.mesh)));
    ++rep_.shapes;
    return shape;
  }

  // ---------------------------------------------------------- animation

  void scanAnimatedWeights() {
    for (const auto &a : s_.animations)
      for (const auto &c : a.channels)
        if (validNode(c.target)) {
          if (c.path == AnimationChannel::Path::Weights) animatedWeightNodes_.insert(c.target);
          if (c.path == AnimationChannel::Path::Visibility) animatedVisibilityNodes_.insert(c.target);
          if (c.path == AnimationChannel::Path::Translation) movedNodes_.insert(c.target);
          if (c.path == AnimationChannel::Path::Rotation) turnedNodes_.insert(c.target);
          if (c.path == AnimationChannel::Path::Scale) scaledNodes_.insert(c.target);
        }
  }

  void applyVisibility() {
    for (std::size_t i = 0; i < s_.nodes.size(); ++i)
      if (!s_.nodes[i].visible)
        if (auto *group = dynamic_cast<X3DGroupingNode *>(nodeOut_[i].get())) group->setVisible(false);
    for (const Gated &g : gated_) {
      bool shown = true;
      for (int n = g.node; n >= 0; n = parent_[static_cast<std::size_t>(n)])
        shown = shown && s_.nodes[static_cast<std::size_t>(n)].visible;
      if (shown) continue;
      if (auto *light = dynamic_cast<X3DLightNode *>(g.target.get())) light->setOn(false);
      else if (auto *shape = dynamic_cast<X3DShapeNode *>(g.target.get())) shape->setVisible(false);
    }
  }

  struct AnimCtx {
    NodePtr timer;
    double duration = 0;
  };

  void route(const NodePtr &from, const char *ff, const NodePtr &to, const char *tf) {
    routes_.push_back({from, to, ff, tf});
  }

  /// Adds the routes through one SceneBuilder: it walks the whole scene to find
  /// a node it has not seen, so a builder per route would walk it each time.
  void addRoutes() {
    x3d::authoring::SceneBuilder b(std::move(doc_));
    for (const auto &r : routes_) {
      try {
        b.route(r.from, r.fromField, r.to, r.toField);
        ++rep_.routes;
      } catch (const std::exception &e) {
        rep_.warnings.push_back({Content::Animation, Effect::Dropped, std::string("route dropped: ") + e.what()});
      }
    }
    doc_ = b.take();
  }

  template <class Interp> std::shared_ptr<Interp> addInterpolator(AnimCtx &ctx, const MFFloat &keys,
                                                                   const std::string &name) {
    charge(keys.size(), 2 * sizeof(SFRotation));
    charge(4, name.size());
    auto in = std::make_shared<Interp>();
    in->setKey(keys);
    define(in, names_.make(name, "Interpolator"));
    doc_.scene.addRootNode(in);
    route(ctx.timer, "fraction_changed", in, "set_fraction");
    ++rep_.interpolators;
    return in;
  }

  /// buildTrack, charged for its keys.
  Track track(const AnimationChannel &ch, std::size_t comp, double duration, bool isQuat,
              bool sampleLinear, int steps) {
    const bool sampled = sampleLinear || ch.interpolation == AnimationChannel::Interpolation::CubicSpline;
    const std::size_t perKey = sampled ? static_cast<std::size_t>(std::max(1, steps)) : 2;
    if (comp && ch.values.size() / comp >= ch.times.size())
      charge(ch.times.size(), perKey * (sizeof(std::vector<float>) + (comp + 1) * sizeof(float)));
    return buildTrack(ch, comp, duration, isQuat, sampleLinear, steps);
  }

  std::string channelName(const NodePtr &target, const char *what) const {
    return (target && !target->getDEF().empty() ? target->getDEF() : std::string("target")) + "_" + what;
  }

  void animateVec3(AnimCtx &ctx, const Track &tr, const NodePtr &target, const char *field,
                   const char *label) {
    auto in = addInterpolator<PositionInterpolator>(ctx, tr.keys, channelName(target, label));
    MFVec3f kv;
    for (const auto &v : tr.values) kv.push_back(SFVec3f{v[0], v[1], v[2]});
    in->setKeyValue(kv);
    route(in, "value_changed", target, field);
  }

  void animateRotation(AnimCtx &ctx, const Track &tr, const NodePtr &target) {
    auto in = addInterpolator<OrientationInterpolator>(ctx, tr.keys, channelName(target, "rotation"));
    MFRotation kv;
    for (const auto &v : tr.values) kv.push_back(rotationOf({v[0], v[1], v[2], v[3]}));
    in->setKeyValue(kv);
    route(in, "value_changed", target, "rotation");
  }

  void animateScalar(AnimCtx &ctx, const Track &tr, const NodePtr &target, const char *field,
                     float lo, float hi, std::size_t comp = 0, bool invert = false) {
    auto in = addInterpolator<ScalarInterpolator>(ctx, tr.keys, channelName(target, field));
    MFFloat kv;
    bool clampedAny = false;
    for (const auto &v : tr.values) {
      float x = v[comp];
      if (invert) x = 1.0f - x;
      if (x < lo || x > hi) clampedAny = true;
      kv.push_back(std::clamp(x, lo, hi));
    }
    if (clampedAny) approximated(Content::Animation, "animated values outside their X3D range clamped");
    in->setKeyValue(kv);
    route(in, "value_changed", target, field);
  }

  void animateColor(AnimCtx &ctx, const Track &tr, const NodePtr &target, const char *field,
                    bool encode = false) {
    auto in = addInterpolator<ColorInterpolator>(ctx, tr.keys, channelName(target, field));
    MFColor kv;
    for (const auto &v : tr.values)
      kv.push_back(encode ? displayColor({v[0], v[1], v[2]}) : color3({v[0], v[1], v[2]}));
    in->setKeyValueUnchecked(kv);
    route(in, "value_changed", target, field);
  }

  /// Morph weights -> CoordinateInterpolator (and NormalInterpolator) on each
  /// shape the node places, or on its humanoid's skinCoord. With liveMorphs,
  /// one ScalarInterpolator for each target's displacer weights.
  void animateWeights(AnimCtx &ctx, const AnimationChannel &ch) {
    const int node = ch.target;
    const ImportNode &n = s_.nodes[static_cast<std::size_t>(node)];
    std::size_t targets = 0;
    for (int m : n.meshIndices)
      if (m >= 0 && static_cast<std::size_t>(m) < s_.meshes.size())
        targets = std::max(targets, s_.meshes[static_cast<std::size_t>(m)].morphTargets.size());
    if (targets == 0) {
      dropped(Content::Animation, "weight channels on nodes without morph targets dropped");
      return;
    }
    const Track tr = track(ch, targets, ctx.duration, false, false, o_.samplesPerInterval);
    if (tr.keys.empty()) return;
    auto keyWeights = [&](std::size_t k) { return tr.values[k]; };
    if (o_.liveMorphs) {
      const auto &byTarget = displacers_[node];
      for (std::size_t t = 0; t < byTarget.size() && t < targets; ++t) {
        if (byTarget[t].empty()) continue;
        auto in = addInterpolator<ScalarInterpolator>(ctx, tr.keys, channelName(byTarget[t].front(), "weight"));
        MFFloat values;
        values.reserve(tr.keys.size());
        for (const auto &v : tr.values) values.push_back(v[t]);
        in->setKeyValue(std::move(values));
        for (const auto &displacer : byTarget[t]) route(in, "value_changed", displacer, "weight");
      }
      return;
    }

    if (skinnedHere(node)) {
      SkinGroup &g = groups_[static_cast<std::size_t>(
          skinGroupOf_[static_cast<std::size_t>(n.skin)])];
      if (!g.skinCoord) return;
      auto ci = addInterpolator<CoordinateInterpolator>(ctx, tr.keys, channelName(g.skinCoord, "morph"));
      auto *base = dynamic_cast<Coordinate *>(g.skinCoord.get());
      MFVec3f kv;
      MFVec3f nkv;
      auto *baseN = g.skinNormal ? dynamic_cast<Normal *>(g.skinNormal.get()) : nullptr;
      charge(tr.keys.size(), base->getPoint().size() * (baseN ? 2 : 1) * sizeof(SFVec3f));
      for (std::size_t k = 0; k < tr.keys.size(); ++k) {
        MFVec3f pts = base->getPoint();
        MFVec3f nrm = baseN ? baseN->getVector() : MFVec3f{};
        for (const auto &part : g.parts) {
          if (part.node != node) continue;
          const ImportMesh &m = s_.meshes[static_cast<std::size_t>(part.mesh)];
          const auto p = morphed(m.positions, m.morphTargets, keyWeights(k), false);
          for (std::size_t i = 0; i < p.size(); ++i) pts[part.offset + i] = skinPoint(g, p[i]);
          if (baseN && m.normals.size() == m.positions.size() && !m.normals.empty()) {
            const auto q = morphed(m.normals, m.morphTargets, keyWeights(k), true);
            for (std::size_t i = 0; i < q.size(); ++i) nrm[part.offset + i] = skinNormal(g, q[i]);
          }
        }
        kv.insert(kv.end(), pts.begin(), pts.end());
        nkv.insert(nkv.end(), nrm.begin(), nrm.end());
      }
      ci->setKeyValue(kv);
      route(ci, "value_changed", g.skinCoord, "point");
      if (baseN) {
        auto ni = addInterpolator<NormalInterpolator>(ctx, tr.keys, channelName(g.skinNormal, "morph"));
        ni->setKeyValue(nkv);
        route(ni, "value_changed", g.skinNormal, "vector");
      }
      return;
    }

    for (const auto &[meshIndex, coord, normal] : morphShapes_[node]) {
      const ImportMesh &m = s_.meshes[static_cast<std::size_t>(meshIndex)];
      auto ci = addInterpolator<CoordinateInterpolator>(ctx, tr.keys, channelName(coord, "morph"));
      charge(tr.keys.size(), m.positions.size() * (normal ? 2 : 1) * sizeof(SFVec3f));
      MFVec3f kv, nkv;
      for (std::size_t k = 0; k < tr.keys.size(); ++k) {
        const auto p = toMF(morphed(m.positions, m.morphTargets, keyWeights(k), false));
        kv.insert(kv.end(), p.begin(), p.end());
        if (normal) {
          const auto q = toNormals(morphed(m.normals, m.morphTargets, keyWeights(k), true));
          nkv.insert(nkv.end(), q.begin(), q.end());
        }
      }
      ci->setKeyValue(kv);
      route(ci, "value_changed", coord, "point");
      if (normal) {
        auto ni = addInterpolator<NormalInterpolator>(ctx, tr.keys, channelName(normal, "morph"));
        ni->setKeyValue(nkv);
        route(ni, "value_changed", normal, "vector");
      }
    }
  }

  /// Steps a node's `visible`, and the fields that stand in for it on the
  /// lights and skinned meshes below. One of those under a second animated or
  /// hidden node would need both values combined, so it keeps its static state.
  void animateVisibility(AnimCtx &ctx, const AnimationChannel &ch, const NodePtr &target) {
    if (ch.values.size() < ch.times.size()) return;
    MFFloat keys;
    MFBool values;
    for (std::size_t k = 0; k < ch.times.size(); ++k) {
      keys.push_back(static_cast<float>(std::clamp(ch.times[k] / ctx.duration, 0.0, 1.0)));
      values.push_back(ch.values[k] != 0);
    }
    auto in = addInterpolator<BooleanSequencer>(ctx, keys, channelName(target, "visible"));
    in->setKeyValue(std::move(values));
    route(in, "value_changed", target, "visible");
    for (const Gated &g : gated_) {
      bool below = false, alone = true;
      for (int n = g.node; n >= 0; n = parent_[static_cast<std::size_t>(n)]) {
        if (n == ch.target) below = true;
        else alone = alone && s_.nodes[static_cast<std::size_t>(n)].visible && !animatedVisibilityNodes_.count(n);
      }
      if (!below) continue;
      if (alone) route(in, "value_changed", g.target, g.field);
      else dropped(Content::Animation, "animated visibility of lights and skinned meshes under several switched nodes dropped");
    }
  }

  std::vector<NodePtr> materialTargets(int materialIndex) {
    std::vector<NodePtr> out;
    for (const auto &[key, m] : materials_)
      if (key.first == materialIndex) out.push_back(m.material);
    return out;
  }

  /// Rewrites the values of a translation, rotation or scale channel for the
  /// joint that its node was folded into.
  void toJoint(const AnimationChannel &ch, Track &tr) const {
    const auto found = poseFrames_.find(ch.target);
    if (found == poseFrames_.end()) return;
    const auto &[mirrored, basis, center] = found->second;
    for (auto &v : tr.values) {
      Trs t;
      if (ch.path == AnimationChannel::Path::Translation) t.translation = {v[0], v[1], v[2]};
      if (ch.path == AnimationChannel::Path::Rotation) t.rotation = {v[0], v[1], v[2], v[3]};
      if (ch.path == AnimationChannel::Path::Scale) t.scale = {v[0], v[1], v[2]};
      if (mirrored) t = mirrorImage(t);
      if (basis) t = rebase(*basis, t);
      if (ch.path == AnimationChannel::Path::Translation)
        v = {t.translation.x - center.x, t.translation.y - center.y, t.translation.z - center.z};
      if (ch.path == AnimationChannel::Path::Rotation)
        v = {t.rotation.x, t.rotation.y, t.rotation.z, t.rotation.w};
      if (ch.path == AnimationChannel::Path::Scale) v = {t.scale.x, t.scale.y, t.scale.z};
    }
  }

  void emitChannel(AnimCtx &ctx, const AnimationChannel &ch) {
    using P = AnimationChannel::Path;
    const int steps = o_.samplesPerInterval;
    auto nodeTarget = [&]() -> NodePtr {
      return validNode(ch.target) ? nodeOut_[static_cast<std::size_t>(ch.target)] : nullptr;
    };
    switch (ch.path) {
      case P::Translation:
      case P::Scale: {
        NodePtr t = nodeTarget();
        if (!t) break;
        Track tr = track(ch, 3, ctx.duration, false, false, steps);
        toJoint(ch, tr);
        if (!tr.keys.empty())
          animateVec3(ctx, tr, t, ch.path == P::Translation ? "translation" : "scale",
                      ch.path == P::Translation ? "translation" : "scale");
        return;
      }
      case P::Rotation: {
        NodePtr t = nodeTarget();
        if (!t) break;
        Track tr = track(ch, 4, ctx.duration, true, false, steps);
        toJoint(ch, tr);
        if (!tr.keys.empty()) animateRotation(ctx, tr, t);
        return;
      }
      case P::Visibility: {
        NodePtr t = nodeTarget();
        if (!t) break;
        animateVisibility(ctx, ch, t);
        return;
      }
      case P::Weights:
        if (!validNode(ch.target)) break;
        animateWeights(ctx, ch);
        return;
      case P::MaterialBaseColor:
      case P::MaterialEmissive: {
        const auto targets = materialTargets(ch.target);
        if (targets.empty()) break;
        const bool base = ch.path == P::MaterialBaseColor;
        const std::size_t comp = base ? 4 : 3;
        const Track tr = track(ch, comp, ctx.duration, false, true, steps);
        if (tr.keys.empty()) return;
        bool alphaMoves = false;
        if (base)
          for (const auto &v : tr.values) alphaMoves = alphaMoves || v[3] != tr.values[0][3];
        for (const NodePtr &mat : targets) {
          const bool unlit = dynamic_cast<UnlitMaterial *>(mat.get()) != nullptr;
          const bool phong = dynamic_cast<Material *>(mat.get()) != nullptr;
          if (base) {
            const bool encode = unlit && s_.materials[static_cast<std::size_t>(ch.target)].pbr;
            animateColor(ctx, tr, mat, unlit ? "emissiveColor" : phong ? "diffuseColor" : "baseColor", encode);
            if (alphaMoves) animateScalar(ctx, tr, mat, "transparency", 0, 1, 3, true);
          } else if (!unlit) {
            animateColor(ctx, tr, mat, "emissiveColor");
          }
        }
        return;
      }
      case P::MaterialMetallic:
      case P::MaterialRoughness: {
        bool any = false;
        const Track tr = track(ch, 1, ctx.duration, false, false, steps);
        for (const NodePtr &mat : materialTargets(ch.target))
          if (dynamic_cast<PhysicalMaterial *>(mat.get())) {
            animateScalar(ctx, tr, mat, ch.path == P::MaterialMetallic ? "metallic" : "roughness", 0, 1);
            any = true;
          }
        if (any) return;
        break;
      }
      case P::MaterialAlphaCutoff: {
        const Track tr = track(ch, 1, ctx.duration, false, false, steps);
        bool any = false;
        for (const auto &[key, m] : materials_)
          if (key.first == ch.target) {
            animateScalar(ctx, tr, m.appearance, "alphaCutoff", 0, 1);
            any = true;
          }
        if (any) return;
        break;
      }
      case P::LightColor:
      case P::LightIntensity:
      case P::LightRange:
      case P::LightInnerCone:
      case P::LightOuterCone: {
        auto it = lightNodes_.find(ch.target);
        if (it == lightNodes_.end()) break;
        const bool color = ch.path == P::LightColor;
        const Track tr = track(ch, color ? 3 : 1, ctx.duration, false, color, steps);
        if (tr.keys.empty()) return;
        bool any = false;
        for (const NodePtr &l : it->second) {
          const bool spot = dynamic_cast<SpotLight *>(l.get()) != nullptr;
          const bool directional = dynamic_cast<DirectionalLight *>(l.get()) || dynamic_cast<EnvironmentLight *>(l.get());
          switch (ch.path) {
            case P::LightColor: animateColor(ctx, tr, l, "color"); any = true; break;
            case P::LightIntensity: animateScalar(ctx, tr, l, "intensity", 0, std::numeric_limits<float>::max()); any = true; break;
            case P::LightRange:
              if (!directional) {
                animateScalar(ctx, tr, l, "radius", 0, std::numeric_limits<float>::max());
                any = true;
              }
              break;
            case P::LightInnerCone:
              if (spot) { animateScalar(ctx, tr, l, "beamWidth", 1e-4f, kPi / 2); any = true; }
              break;
            case P::LightOuterCone:
              if (spot) { animateScalar(ctx, tr, l, "cutOffAngle", 1e-4f, kPi / 2); any = true; }
              break;
            default: break;
          }
        }
        if (any) return;
        break;
      }
      case P::CameraYfov: {
        auto it = cameraNodes_.find(ch.target);
        if (it == cameraNodes_.end()) break;
        const ImportCamera &camera = s_.cameras[static_cast<std::size_t>(ch.target)];
        // The conversion is not linear in yfov, so sample between the keys.
        Track tr = track(ch, 1, ctx.duration, false, portrait(camera), steps);
        for (auto &value : tr.values) value[0] = smallerSideFov(camera, value[0]);
        bool any = false;
        for (const NodePtr &v : it->second)
          if (dynamic_cast<Viewpoint *>(v.get())) {
            animateScalar(ctx, tr, v, "fieldOfView", std::numeric_limits<float>::denorm_min(),
                          std::nextafter(kPi, 0.0f));
            any = true;
          }
        if (any) return;
        break;
      }
    }
    dropped(Content::Animation, "animation channels with no X3D target dropped");
  }

  void emitAnimations() {
    for (std::size_t a = 0; a < s_.animations.size(); ++a) {
      const ImportAnimation &anim = s_.animations[a];
      double duration = 0;
      for (const auto &c : anim.channels)
        if (!c.times.empty()) duration = std::max(duration, static_cast<double>(c.times.back()));
      if (!(duration > 0)) {
        // A single-key animation is a pose; hold it over a nominal second.
        bool any = false;
        for (const auto &c : anim.channels) any = any || !c.times.empty();
        if (!any) continue;
        duration = 1;
      }
      auto ts = std::make_shared<TimeSensor>();
      ts->setCycleInterval(duration);
      ts->setLoop(true);
      const bool enabled = o_.autoplay == Autoplay::All || (o_.autoplay == Autoplay::First && a == 0);
      ts->setEnabled(enabled);
      if (!anim.name.empty()) ts->X3DTimeDependentNode::setDescription(anim.name);
      define(ts, names_.make(anim.name, "Animation" + std::to_string(a)));
      doc_.scene.addRootNode(ts);
      ++rep_.timeSensors;
      AnimCtx ctx{ts, duration};
      for (const auto &c : anim.channels) emitChannel(ctx, c);
    }
  }
};

} // namespace

x3d::runtime::X3DDocument emitDocument(const ImportScene &scene, const EmitOptions &opts,
                                       EmitReport *report) {
  EmitReport local;
  EmitReport &rep = report ? *report : local;
  Emitter e(scene, opts, rep);
  return e.run();
}

} // namespace x3d::runtime::importer
