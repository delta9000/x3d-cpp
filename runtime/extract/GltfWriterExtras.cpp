// Collect cameras, environment, animation and morph targets from an X3D scene.
#include "gltf/GltfWriterDetail.hpp"
#include "FieldRead.hpp"
#include "GeoNodes.hpp"
#include "GeometryBounds.hpp"
#include "GeometryFields.hpp"
#include "HAnimMotionLayout.hpp"
#include "HAnimMotionSystem.hpp"
#include "Interpolation.hpp"
#include "NurbsInterpolatorSystem.hpp"
#include "PlacementTraversal.hpp"
#include "SceneExtractor.hpp"
#include "SplineInterpolation.hpp"
#include "X3DProtoClone.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/GeoViewpoint.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>

namespace x3d::runtime::extract {

using gltf_detail::aimQuaternion;
using gltf_detail::kSubsteps;
using gltf_detail::quaternion;
using gltf_detail::sfNode;

namespace {

// What an interpolator emits, as glTF sees it: a rotation is a quaternion.
enum class SampleKind { None, Scalar, Color, Vec3, Rotation };

// Samples of one interpolator: fractions (the X3D key domain) and values.
struct Samples {
  SampleKind kind = SampleKind::None;
  std::vector<float> fractions;
  std::vector<float> values;
};

void push(Samples &out, float fraction, float v) {
  out.fractions.push_back(fraction);
  out.values.push_back(v);
}
void push(Samples &out, float fraction, const SFColor &c) {
  out.fractions.push_back(fraction);
  out.values.insert(out.values.end(), {c.r, c.g, c.b});
}
void push(Samples &out, float fraction, const SFVec3f &v) {
  out.fractions.push_back(fraction);
  out.values.insert(out.values.end(), {v.x, v.y, v.z});
}
void push(Samples &out, float fraction, const SFRotation &r) {
  const auto q = quaternion(r);
  out.fractions.push_back(fraction);
  out.values.insert(out.values.end(),
                    {float(q[0]), float(q[1]), float(q[2]), float(q[3])});
}

// Every key with its value; with `densify`, also kSubsteps - 1 evenly spaced
// fractions inside each key interval, valued by `eval`. Keys are taken as
// authored, so a repeated key (a jump) stays a pair of samples.
template <typename T, typename Eval>
bool sampleKeys(const std::vector<float> &key, const std::vector<T> &keyValue,
                bool densify, Eval eval, Samples &out) {
  if (key.empty() || keyValue.size() != key.size()) return false;
  for (std::size_t i = 0; i < key.size(); ++i) {
    push(out, key[i], keyValue[i]);
    if (!densify || i + 1 == key.size() || !(key[i + 1] > key[i])) continue;
    for (int k = 1; k < kSubsteps; ++k) {
      const float f = key[i] + (key[i + 1] - key[i]) * float(k) / kSubsteps;
      push(out, f, eval(f));
    }
  }
  return true;
}

// Sample the interpolators whose output glTF can carry. LINEAR keys are
// exact for the linear ones (and for OrientationInterpolator, since glTF
// slerps rotations); the others are densified.
bool sampleInterpolator(const X3DNode &n, bool densify,
                        const geo::GeoProjection &projection, Samples &out) {
  using geombounds::getField;
  const std::string type = n.nodeTypeName();
  const auto key = getField<std::vector<float>>(n, "key", {});
  const bool closed = getField<bool>(n, "closed", false);
  const bool normalize = getField<bool>(n, "normalizeVelocity", false);
  if (type == "ScalarInterpolator" || type == "SplineScalarInterpolator") {
    out.kind = SampleKind::Scalar;
    const auto kv = getField<std::vector<float>>(n, "keyValue", {});
    if (type == "ScalarInterpolator")
      return sampleKeys(key, kv, densify, [&](float f) {
        return interpolateValue(key, kv, f, lerpf);
      }, out);
    const auto vel = getField<std::vector<float>>(n, "keyVelocity", {});
    return sampleKeys(key, kv, true, [&](float f) {
      return hermiteSpline<float>(key, kv, vel, closed, normalize, f);
    }, out);
  }
  if (type == "ColorInterpolator") {
    // X3D interpolates colours in HSV.
    out.kind = SampleKind::Color;
    const auto kv = getField<std::vector<SFColor>>(n, "keyValue", {});
    return sampleKeys(key, kv, true, [&](float f) {
      return interpolateValue(key, kv, f, lerpColorHsv);
    }, out);
  }
  if (type == "PositionInterpolator" || type == "SplinePositionInterpolator") {
    out.kind = SampleKind::Vec3;
    const auto kv = getField<std::vector<SFVec3f>>(n, "keyValue", {});
    if (type == "PositionInterpolator")
      return sampleKeys(key, kv, densify, [&](float f) {
        return interpolateValue(key, kv, f, lerpVec3);
      }, out);
    const auto vel = getField<std::vector<SFVec3f>>(n, "keyVelocity", {});
    return sampleKeys(key, kv, true, [&](float f) {
      return hermiteSpline<SFVec3f>(key, kv, vel, closed, normalize, f);
    }, out);
  }
  if (type == "OrientationInterpolator" ||
      type == "SquadOrientationInterpolator") {
    out.kind = SampleKind::Rotation;
    const auto kv = getField<std::vector<SFRotation>>(n, "keyValue", {});
    const bool squad = type == "SquadOrientationInterpolator";
    return sampleKeys(key, kv, squad || densify, [&](float f) {
      return squad ? squadOrientation(key, kv, f)
                   : interpolateValue(key, kv, f, slerpRotation);
    }, out);
  }
  if (type == "GeoPositionInterpolator") {
    // Interpolated in geographic coordinates, then projected (§25.3.7): not
    // linear in the local frame, so densified.
    out.kind = SampleKind::Vec3;
    const auto kv = getField<std::vector<SFVec3d>>(n, "keyValue", {});
    if (key.empty() || kv.size() != key.size()) return false;
    auto local = [&](float f, SFVec3f &world) {
      const SFVec3d g = interpolateValue(key, kv, f, [](const SFVec3d &a,
                                                        const SFVec3d &b, float t) {
        return SFVec3d{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t,
                       a.z + (b.z - a.z) * t};
      });
      return geo::toWorld(n, g, world, projection);
    };
    for (std::size_t i = 0; i < key.size(); ++i) {
      SFVec3f world;
      if (!geo::toWorld(n, kv[i], world, projection)) return false;
      push(out, key[i], world);
      if (i + 1 == key.size() || !(key[i + 1] > key[i])) continue;
      for (int k = 1; k < kSubsteps; ++k) {
        const float f = key[i] + (key[i + 1] - key[i]) * float(k) / kSubsteps;
        if (!local(f, world)) return false;
        push(out, f, world);
      }
    }
    return true;
  }
  if (type == "NurbsPositionInterpolator" ||
      type == "NurbsOrientationInterpolator") {
    // No keys: the fraction runs over the whole curve. Sample it evenly.
    const auto *pos = dynamic_cast<const x3d::nodes::NurbsPositionInterpolator *>(&n);
    const auto *ori = dynamic_cast<const x3d::nodes::NurbsOrientationInterpolator *>(&n);
    nurbs::CurveDef c;
    if (pos) {
      c.cp = nurbsPoints(pos->getControlPoint());
      c.w = pos->getWeight();
      c.knot = pos->getKnot();
      c.order = pos->getOrder();
    } else if (ori) {
      c.cp = nurbsPoints(ori->getControlPoint());
      c.w = ori->getWeight();
      c.knot = ori->getKnot();
      c.order = ori->getOrder();
    } else {
      return false;
    }
    out.kind = pos ? SampleKind::Vec3 : SampleKind::Rotation;
    constexpr int kCurveSamples = 64;
    for (int i = 0; i <= kCurveSamples; ++i) {
      const double f = double(i) / kCurveSamples;
      if (pos) {
        SFVec3f p;
        if (nurbs::evalCurveAt(c, f, p)) push(out, float(f), p);
      } else {
        // The orientation turns +Z onto the curve's tangent.
        SFVec3f t;
        if (nurbsTangent(c, f, t)) push(out, float(f), rotationFromPositiveZ(t));
      }
    }
    return !out.fractions.empty();
  }
  return false;
}

// An interpolator writing an MF field inside a geometry (Coordinate.point,
// Normal.vector, TextureCoordinate.point, Extrusion.spine, ...).
struct GeometrySource {
  std::shared_ptr<X3DNode> interpolator;
  const X3DNode *target;
  std::string field;
  // The target is a TextureTransform on the shape's appearance, not a node
  // in the geometry: its values go to GltfMorph::textureFields.
  bool texture = false;
};

// The value of a single-value interpolator at a key fraction `f` (`right`:
// after a jump at exactly that key), or `eval(f)` between keys.
template <typename T, typename Eval>
T valueAtKey(const std::vector<float> &key, const std::vector<T> &kv, float f,
             bool right, Eval eval) {
  std::size_t first = key.size(), last = key.size();
  for (std::size_t i = 0; i < key.size(); ++i)
    if (key[i] == f) {
      if (first == key.size()) first = i;
      last = i;
    }
  if (first < key.size()) return kv[right ? last : first];
  return eval(f);
}

// What can drive a TextureTransform field: the field's X3D type and whether
// the interpolator emits it.
bool drivesTextureTransform(const std::string &interpolator,
                            const std::string &field) {
  const bool vec2 = interpolator == "PositionInterpolator2D" ||
                    interpolator == "SplinePositionInterpolator2D";
  const bool scalar = interpolator == "ScalarInterpolator" ||
                      interpolator == "SplineScalarInterpolator";
  if (field == "rotation") return scalar;
  return vec2 && (field == "translation" || field == "center" ||
                  field == "scale");
}

// The keyValue row of a multi-value interpolator at `fraction` (`right`:
// after a jump at exactly that key).
template <typename T, typename Lerp>
std::vector<T> rowAt(const std::vector<float> &key, const std::vector<T> &kv,
                     std::size_t m, float fraction, bool right, Lerp lerp) {
  auto row = [&](std::size_t i) {
    return std::vector<T>(kv.begin() + std::ptrdiff_t(i * m),
                          kv.begin() + std::ptrdiff_t((i + 1) * m));
  };
  std::size_t first = key.size(), last = key.size();
  for (std::size_t i = 0; i < key.size(); ++i)
    if (key[i] == fraction) {
      if (first == key.size()) first = i;
      last = i;
    }
  if (first < key.size()) return row(right ? last : first);
  return interpolateMulti(key, kv, fraction, lerp);
}

// Re-tessellate `geometry` at every key of `sources` (the union of their
// keys, a jump giving two targets). Fills `morph` and the fraction of each
// target; false if a source is malformed or the vertex count changes.
bool morphTargets(const std::shared_ptr<X3DNode> &geometry,
                  const std::vector<GeometrySource> &sources,
                  const MeshBuildOptions &options,
                  const geo::GeoProjection &projection, GltfMorph &morph,
                  std::vector<float> &fractions) {
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> cloneMap;
  const auto clone = deepClone(geometry, cloneMap);
  if (!clone) return false;
  struct Source {
    X3DNode *node = nullptr;
    const FieldInfo *field = nullptr;
    std::vector<float> key;
    std::vector<SFVec3f> kv3;
    std::vector<SFVec2f> kv2;
    std::size_t m = 0;
    bool normal = false, twoD = false;
  };
  // A TextureTransform field: one value per key, from a linear or spline
  // interpolator.
  struct TextureSource {
    const X3DNode *node = nullptr;
    std::string field;
    std::vector<float> key, kv1, vel1;
    std::vector<SFVec2f> kv2, vel2;
    bool vec2 = false, spline = false, closed = false, normalize = false;
    std::any at(float f, bool right) const {
      if (vec2)
        return std::any(valueAtKey(key, kv2, f, right, [&](float x) {
          return spline ? hermiteSpline<SFVec2f>(key, kv2, vel2, closed, normalize, x)
                        : interpolateValue(key, kv2, x, lerpVec2);
        }));
      return std::any(valueAtKey(key, kv1, f, right, [&](float x) {
        return spline ? hermiteSpline<float>(key, kv1, vel1, closed, normalize, x)
                      : interpolateValue(key, kv1, x, lerpf);
      }));
    }
  };
  std::vector<Source> in;
  std::vector<TextureSource> textures;
  std::set<float> keys, jumps;
  auto addKeys = [&](const std::vector<float> &key, bool densify) {
    for (std::size_t i = 0; i < key.size(); ++i) {
      if (i && key[i] < key[i - 1]) return false;
      if (i && key[i] == key[i - 1]) jumps.insert(key[i]);
      keys.insert(key[i]);
      // texture coordinates are not linear in a TextureTransform's fields
      // taken together (rotation, and products of scale with the others), and
      // splines are not linear at all: sample inside each interval too.
      if (densify && i + 1 < key.size() && key[i + 1] > key[i])
        for (int k = 1; k < kSubsteps; ++k)
          keys.insert(key[i] + (key[i + 1] - key[i]) * float(k) / kSubsteps);
    }
    return true;
  };
  for (const GeometrySource &g : sources) {
    const std::string type = g.interpolator->nodeTypeName();
    if (g.texture) {
      using geombounds::getField;
      TextureSource t;
      t.node = g.target;
      t.field = g.field;
      t.vec2 = g.field != "rotation";
      t.spline = type.rfind("Spline", 0) == 0;
      t.closed = getField<bool>(*g.interpolator, "closed", false);
      t.normalize = getField<bool>(*g.interpolator, "normalizeVelocity", false);
      t.key = getField<std::vector<float>>(*g.interpolator, "key", {});
      if (t.vec2) {
        t.kv2 = getField<std::vector<SFVec2f>>(*g.interpolator, "keyValue", {});
        t.vel2 = getField<std::vector<SFVec2f>>(*g.interpolator, "keyVelocity", {});
      } else {
        t.kv1 = getField<std::vector<float>>(*g.interpolator, "keyValue", {});
        t.vel1 = getField<std::vector<float>>(*g.interpolator, "keyVelocity", {});
      }
      const std::size_t total = t.vec2 ? t.kv2.size() : t.kv1.size();
      if (t.key.empty() || total != t.key.size() || !addKeys(t.key, true))
        return false;
      textures.push_back(std::move(t));
      continue;
    }
    Source src;
    const auto found = cloneMap.find(g.target);
    if (found == cloneMap.end() || !found->second) return false;
    src.node = found->second.get();
    for (const FieldInfo &f : src.node->fields())
      if (f.x3dName == g.field && f.set) src.field = &f;
    src.twoD = type == "CoordinateInterpolator2D";
    src.normal = type == "NormalInterpolator";
    if (!src.field || src.field->type != (src.twoD ? X3DFieldType::MFVec2f
                                                    : X3DFieldType::MFVec3f))
      return false;
    src.key = geombounds::getField<std::vector<float>>(*g.interpolator, "key", {});
    if (src.twoD)
      src.kv2 = geombounds::getField<std::vector<SFVec2f>>(*g.interpolator, "keyValue", {});
    else
      src.kv3 = geombounds::getField<std::vector<SFVec3f>>(*g.interpolator, "keyValue", {});
    const std::size_t total = src.twoD ? src.kv2.size() : src.kv3.size();
    if (src.key.empty() || total == 0 || total % src.key.size() != 0) return false;
    src.m = total / src.key.size();
    if (!addKeys(src.key, false)) return false;
    in.push_back(std::move(src));
  }
  // With only TextureTransform sources the geometry does not change: one
  // tessellation serves every target.
  std::optional<MeshData> still;
  for (float f : keys) {
    for (bool right : {false, true}) {
      if (right && !jumps.count(f)) continue;
      for (Source &src : in) {
        if (src.twoD)
          src.field->set(*src.node, std::any(rowAt(src.key, src.kv2, src.m, f, right,
                                                   lerpVec2)));
        else if (src.normal)
          src.field->set(*src.node, std::any(rowAt(src.key, src.kv3, src.m, f, right,
                                                   slerpNormal)));
        else
          src.field->set(*src.node, std::any(rowAt(src.key, src.kv3, src.m, f, right,
                                                   lerpVec3)));
      }
      MeshData mesh;
      if (in.empty()) {
        if (!still) still = buildLocalMesh(clone.get(), projection, options);
        mesh = *still;
      } else {
        mesh = buildLocalMesh(clone.get(), projection, options);
      }
      if (mesh.positions.empty() ||
          (!morph.targets.empty() &&
           mesh.positions.size() != morph.targets.front().positions.size()))
        return false;
      std::vector<GltfTextureFieldValue> fields;
      fields.reserve(textures.size());
      for (const TextureSource &t : textures)
        fields.push_back({t.node, t.field, t.at(f, right)});
      morph.targets.push_back(std::move(mesh));
      morph.textureFields.push_back(std::move(fields));
      fractions.push_back(f);
    }
  }
  morph.geometry = geometry.get();
  return !morph.targets.empty();
}

// Where an interpolator's value goes in glTF.
struct Destination {
  SampleKind kind = SampleKind::None; // what the field takes; None: nowhere
  GltfAnimationChannel::Path path = GltfAnimationChannel::Path::Property;
  std::string field;    // Path::Property: the X3D field
  bool densify = false; // the glTF value is not linear in the X3D value
  bool aim = false;     // a direction, written as the rotation aiming -Z
};

Destination destinationOf(const X3DNode &to, const std::string &field) {
  using Path = GltfAnimationChannel::Path;
  const std::string type = to.nodeTypeName();
  Destination d;
  auto property = [&](SampleKind kind, bool densify = false) {
    d.kind = kind;
    d.path = Path::Property;
    d.field = field;
    d.densify = densify;
  };
  auto node = [&](SampleKind kind, Path path) {
    d.kind = kind;
    d.path = path;
  };
  // Nodes with the Transform fields and composition (HAnim 19774-1 §6.3,
  // §6.5; CAD §32.4.2).
  if (type == "Transform" || type == "HAnimHumanoid" || type == "HAnimJoint" ||
      type == "HAnimSite" || type == "CADPart") {
    if (field == "translation") node(SampleKind::Vec3, Path::Translation);
    else if (field == "scale") node(SampleKind::Vec3, Path::Scale);
    else if (field == "rotation") node(SampleKind::Rotation, Path::Rotation);
    else if (field == "center") property(SampleKind::Vec3);
    else if (field == "scaleOrientation") property(SampleKind::Rotation);
  } else if (type == "Viewpoint" || type == "OrthoViewpoint" ||
             type == "GeoViewpoint") {
    if (field == "position" && type != "GeoViewpoint")
      node(SampleKind::Vec3, Path::Translation);
    else if (field == "orientation") node(SampleKind::Rotation, Path::Rotation);
    else if (field == "fieldOfView" && type != "OrthoViewpoint")
      property(SampleKind::Scalar);
  } else if (type == "DirectionalLight" || type == "PointLight" ||
             type == "SpotLight") {
    if (field == "color") property(SampleKind::Color);
    else if (field == "intensity") property(SampleKind::Scalar);
    else if (field == "location" && type != "DirectionalLight")
      node(SampleKind::Vec3, Path::Translation);
    else if (field == "radius" && type != "DirectionalLight")
      property(SampleKind::Scalar);
    else if ((field == "beamWidth" || field == "cutOffAngle") &&
             type == "SpotLight")
      property(SampleKind::Scalar);
    else if (field == "direction" && type != "PointLight") {
      node(SampleKind::Vec3, Path::Rotation);
      d.densify = d.aim = true;
    }
  } else if (type == "Material") {
    if (field == "diffuseColor" || field == "emissiveColor")
      property(SampleKind::Color);
    else if (field == "transparency") property(SampleKind::Scalar);
    else if (field == "shininess") property(SampleKind::Scalar, true);
  } else if (type == "PhysicalMaterial") {
    if (field == "baseColor" || field == "emissiveColor")
      property(SampleKind::Color);
    else if (field == "transparency" || field == "metallic" ||
             field == "roughness")
      property(SampleKind::Scalar);
  } else if (type == "UnlitMaterial") {
    if (field == "emissiveColor") property(SampleKind::Color);
    else if (field == "transparency") property(SampleKind::Scalar);
  }
  return d;
}

} // namespace

namespace {

// Every ROUTE of the scene between the nodes that run: the scene's own, with
// a PROTO instance's interface field replaced by the fields its IS connections
// name, and those inside PROTO instances and Inlines.
std::vector<ResolvedProtoRoute> physicalRoutes(const Scene &scene,
                                               const X3DExecutionContext &ctx) {
  std::vector<ResolvedProtoRoute> out;
  for (const auto *resolved : {&scene.resolvedProtoRoutes, &scene.resolvedInlineRoutes})
    for (const ResolvedProtoRoute &route : *resolved)
      if (route.from && route.to) out.push_back(route);
  // The scene owns the nodes, so a target needs no owner of its own.
  const auto targets = [&](const std::shared_ptr<X3DNode> &node, const std::string &field,
                           bool asSource) {
    std::vector<std::pair<std::shared_ptr<X3DNode>, std::string>> ends;
    if (const auto end = ctx.routeEndpoint(*node, field, asSource))
      for (const FieldAddress &at : end->targets)
        if (at.node) ends.emplace_back(std::shared_ptr<X3DNode>(node, at.node), at.field);
    return ends;
  };
  for (const Route &route : scene.routes) {
    auto from = route.from.lock(), to = route.to.lock();
    if (!from) from = scene.resolve(route.fromNode);
    if (!to) to = scene.resolve(route.toNode);
    if (!from || !to) continue;
    const auto sinks = targets(to, route.toField, false);
    for (const auto &source : targets(from, route.fromField, true))
      for (const auto &sink : sinks)
        out.push_back({source.first, source.second, sink.first, sink.second});
  }
  return out;
}

} // namespace

GltfSceneExtras gltfExtrasFrom(const SceneExtractor &extractor,
                               GltfWriteReport *report) {
  GltfSceneExtras extras;
  extras.lights = extractor.lights();
  extras.localFogs = extractor.snapshotLocalFogs();

  const X3DExecutionContext &ctx = extractor.context();
  if (auto background = extractor.currentBackground(); background.node)
    extras.background = std::move(background);
  const X3DNode *layer = ctx.activeLayer();
  if (ctx.boundFog(layer)) extras.fog = extractor.fog(layer);
  const X3DNode *bound = ctx.boundViewpoint();
  if (report) report->skippedViewpoints = 0;
  // First placement of every node, as its ancestors (roots first).
  std::unordered_map<const X3DNode *, PathKey> ancestors;
  {
    PathKey stack;
    std::function<void(const X3DNode *)> rec = [&](const X3DNode *n) {
      if (!n || stack.size() >= kMaxNestingDepth ||
          !ancestors.emplace(n, stack).second)
        return;
      stack.push_back(n);
      forEachChildNode(*n, [&](const FieldInfo &,
                               const std::shared_ptr<X3DNode> &c) {
        rec(c.get());
      });
      stack.pop_back();
    };
    for (const auto &root : extractor.scene().rootNodes) rec(root.get());
  }
  x3d::runtime::detail::forEachNode(extractor.scene(), [&](X3DNode *n) {
    const bool ortho = dynamic_cast<const x3d::nodes::OrthoViewpoint *>(n);
    if (!ortho && !dynamic_cast<const x3d::nodes::Viewpoint *>(n) &&
        !dynamic_cast<const x3d::nodes::GeoViewpoint *>(n))
      return;

    GltfCamera cam;
    cam.name = geombounds::getField<std::string>(*n, "description", {});
    if (cam.name.empty()) cam.name = n->getDEF();
    cam.cameraToWorld = ctx.worldOf(n) * ctx.viewpointLocalPose(*n);
    const float nearDistance = geombounds::getField<float>(*n, "nearDistance", -1.0f);
    const float farDistance = geombounds::getField<float>(*n, "farDistance", -1.0f);
    cam.znear = nearDistance > 0 ? nearDistance : (ortho ? 0.0f : 0.1f);
    cam.zfar = farDistance > 0 ? farDistance : 0.0f;
    cam.ortho = ortho;
    if (const auto placed = ancestors.find(n); placed != ancestors.end()) {
      cam.node = n;
      cam.path = placed->second;
    }
    if (ortho) {
      const auto fov = geombounds::getField<std::vector<float>>(
          *n, "fieldOfView", {-1, -1, 1, 1});
      if (fov.size() >= 4) {
        cam.xmag = (fov[2] - fov[0]) * 0.5f;
        cam.ymag = (fov[3] - fov[1]) * 0.5f;
      }
    } else {
      cam.yfov = geombounds::getField<float>(*n, "fieldOfView", 0.7854f);
    }
    if (n == bound)
      extras.cameras.insert(extras.cameras.begin(), std::move(cam));
    else
      extras.cameras.push_back(std::move(cam));
  });

  // ---- animations: TimeSensor -> interpolator -> Transform/viewpoint/light ----
  const Scene &scene = extractor.scene();
  // "set_x" and "x_changed" both name field x.
  auto fieldName = [](std::string f) {
    if (f.rfind("set_", 0) == 0) f.erase(0, 4);
    const std::string suffix = "_changed";
    if (f.size() > suffix.size() &&
        f.compare(f.size() - suffix.size(), suffix.size(), suffix) == 0)
      f.erase(f.size() - suffix.size());
    return f;
  };
  auto isInterpolator = [](const X3DNode &n) {
    const std::string type = n.nodeTypeName();
    // PositionInterpolator2D and CoordinateInterpolator2D end in "2D".
    for (const std::string tail : {"Interpolator", "Interpolator2D"})
      if (type.size() > tail.size() &&
          type.compare(type.size() - tail.size(), tail.size(), tail) == 0)
        return true;
    return false;
  };

  const std::vector<ResolvedProtoRoute> routes = physicalRoutes(scene, ctx);
  // The TimeSensor driving an interpolator sets its time scale. An
  // interpolator nothing drives plays over one second (a null clock). One
  // driven only by another kind of node (a Script, a sensor, an
  // EaseInEaseOut) has no timeline to export.
  auto clockOf = [&](const std::shared_ptr<X3DNode> &interpolator)
      -> std::optional<const X3DNode *> {
    bool driven = false;
    for (const ResolvedProtoRoute &drive : routes) {
      if (drive.to != interpolator || fieldName(drive.toField) != "fraction") continue;
      if (drive.from->nodeTypeName() == "TimeSensor" &&
          fieldName(drive.fromField) == "fraction")
        return drive.from.get();
      driven = true;
    }
    if (driven) return std::nullopt;
    return nullptr;
  };
  auto durationOf = [](const X3DNode *clock) {
    double duration = 1.0;
    if (clock) {
      duration = geombounds::getField<double>(*clock, "cycleInterval", 1.0);
      if (!(duration > 0) || !std::isfinite(duration)) duration = 1.0;
    }
    return duration;
  };

  // Every node inside a shape's geometry, mapped to the geometry nodes it
  // is part of: an interpolator driving one of them changes those meshes.
  std::unordered_map<const X3DNode *, std::vector<std::shared_ptr<X3DNode>>>
      geometriesOf;
  x3d::runtime::detail::forEachNode(scene, [&](X3DNode *n) {
    auto geometry = sfNode(*n, "geometry");
    if (!geometry) return;
    std::unordered_set<const X3DNode *> seen;
    std::function<void(const X3DNode *, std::size_t)> rec =
        [&](const X3DNode *m, std::size_t depth) {
          if (!m || depth > kMaxNestingDepth || !seen.insert(m).second) return;
          auto &list = geometriesOf[m];
          if (std::find(list.begin(), list.end(), geometry) == list.end())
            list.push_back(geometry);
          forEachChildNode(*m, [&](const FieldInfo &,
                                   const std::shared_ptr<X3DNode> &c) {
            rec(c.get(), depth + 1);
          });
        };
    rec(geometry.get(), 0);
  });
  // Every TextureTransform on a shape's appearance (directly, or inside a
  // MultiTextureTransform), mapped to the geometry nodes of those shapes: it
  // is baked into their texture coordinates.
  std::unordered_map<const X3DNode *, std::vector<std::shared_ptr<X3DNode>>>
      texturedGeometriesOf;
  x3d::runtime::detail::forEachNode(scene, [&](X3DNode *n) {
    auto geometry = sfNode(*n, "geometry");
    auto appearance = sfNode(*n, "appearance");
    if (!geometry || !appearance) return;
    auto transform = sfNode(*appearance, "textureTransform");
    if (!transform) return;
    std::vector<std::shared_ptr<X3DNode>> transforms{transform};
    if (transform->nodeTypeName() == "MultiTextureTransform")
      for (const auto &child :
           geombounds::getField<MFNode>(*transform, "textureTransform", {}))
        if (child) transforms.push_back(child);
    for (const auto &t : transforms) {
      auto &list = texturedGeometriesOf[t.get()];
      if (std::find(list.begin(), list.end(), geometry) == list.end())
        list.push_back(geometry);
    }
  });

  std::map<std::pair<const X3DNode *, const X3DNode *>,
           std::vector<GeometrySource>> bySurface; // (geometry, clock)
  std::vector<std::pair<const X3DNode *, const X3DNode *>> surfaceOrder;
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> geometryNode;

  // Shared handles of every node (a Segment is cloned for its morph
  // targets) and the Joint or Segment owning each HAnimDisplacer.
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> shared;
  std::unordered_map<const X3DNode *, const X3DNode *> displacerOwner;
  for (const auto &root : scene.rootNodes)
    if (root) shared.emplace(root.get(), root);
  x3d::runtime::detail::forEachNode(scene, [&](X3DNode *n) {
    forEachChildNode(*n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
      shared.emplace(c.get(), c);
      if (f.x3dName == "displacers") displacerOwner.emplace(c.get(), n);
    });
  });
  struct DisplacerSource {
    const X3DNode *displacer;
    Samples samples;
  };
  std::map<std::pair<const X3DNode *, const X3DNode *>, std::vector<DisplacerSource>>
      bySegment; // (Segment, clock)
  std::vector<std::pair<const X3DNode *, const X3DNode *>> segmentOrder;

  std::vector<const X3DNode *> skippedRoutes; // see GltfWriteReport::skippedRouteNodes
  std::vector<const X3DNode *> clocks; // animation order: first use
  std::unordered_map<const X3DNode *, GltfAnimation> byClock;
  auto animationFor = [&](const X3DNode *clock) -> GltfAnimation & {
    auto found = byClock.find(clock);
    if (found == byClock.end()) {
      clocks.push_back(clock);
      found = byClock.emplace(clock, GltfAnimation{}).first;
      if (clock) found->second.name = clock->getDEF();
    }
    return found->second;
  };
  for (const ResolvedProtoRoute &route : routes) {
    const auto &from = route.from, &to = route.to;
    if (!isInterpolator(*from)) continue;
    const std::string output = fieldName(route.fromField);
    if (output != "value") {
      if (output == "geovalue" && to->nodeTypeName() == "GeoViewpoint" &&
          fieldName(route.toField) == "position") skippedRoutes.push_back(from.get());
      continue;
    }

    const auto driver = clockOf(from);
    if (!driver) {
      skippedRoutes.push_back(from.get());
      continue;
    }
    const X3DNode *clock = *driver;
    const std::string type = from->nodeTypeName();
    const std::string toType = to->nodeTypeName();
    if (toType == "TextureTransform" || toType == "TextureTransform2D") {
      // A TextureTransform is baked into the texture coordinates of every
      // shape using it, so it animates as morph targets of their geometry.
      const std::string field = fieldName(route.toField);
      const auto geometries = texturedGeometriesOf.find(to.get());
      if (!drivesTextureTransform(type, field) ||
          geometries == texturedGeometriesOf.end()) {
        skippedRoutes.push_back(from.get());
        continue;
      }
      for (const auto &geometry : geometries->second) {
        const auto key = std::make_pair(static_cast<const X3DNode *>(geometry.get()), clock);
        auto &sources = bySurface[key];
        if (sources.empty()) surfaceOrder.push_back(key);
        sources.push_back({from, to.get(), field, true});
        geometryNode[geometry.get()] = geometry;
      }
      continue;
    }
    if (type == "CoordinateInterpolator" || type == "CoordinateInterpolator2D" ||
        type == "NormalInterpolator") {
      const auto geometries = geometriesOf.find(to.get());
      if (geometries == geometriesOf.end()) {
        skippedRoutes.push_back(from.get());
        continue;
      }
      for (const auto &geometry : geometries->second) {
        const auto key = std::make_pair(static_cast<const X3DNode *>(geometry.get()), clock);
        auto &sources = bySurface[key];
        if (sources.empty()) surfaceOrder.push_back(key);
        sources.push_back({from, to.get(), fieldName(route.toField)});
        geometryNode[geometry.get()] = geometry;
      }
      continue;
    }

    if (type == "ScalarInterpolator" || type == "SplineScalarInterpolator") {
      if (to->nodeTypeName() == "HAnimDisplacer" && fieldName(route.toField) == "weight") {
        const auto owner = displacerOwner.find(to.get());
        Samples samples;
        if (owner == displacerOwner.end() ||
            !sampleInterpolator(*from, false, ctx.geoProjection(), samples) ||
            samples.kind != SampleKind::Scalar) {
          skippedRoutes.push_back(from.get());
          continue;
        }
        if (owner->second->nodeTypeName() == "HAnimSegment" ||
            owner->second->nodeTypeName() == "HAnimSite") {
          // Segment and Site displacers move their own coord's meshes: morph targets.
          const auto key = std::make_pair(owner->second, clock);
          auto &sources = bySegment[key];
          if (sources.empty()) segmentOrder.push_back(key);
          sources.push_back({to.get(), std::move(samples)});
          continue;
        }
        // Joint displacers: the humanoid's skin morph weights (the writer).
        GltfAnimationChannel channel;
        channel.target = to.get();
        channel.path = GltfAnimationChannel::Path::Property;
        channel.field = "weight";
        channel.values = std::move(samples.values);
        const double duration = durationOf(clock);
        for (float key : samples.fractions) channel.times.push_back(float(key * duration));
        animationFor(clock).channels.push_back(std::move(channel));
        continue;
      }
    }

    const Destination dest = destinationOf(*to, fieldName(route.toField));
    Samples samples;
    if (dest.kind == SampleKind::None ||
        !sampleInterpolator(*from, dest.densify, ctx.geoProjection(), samples) ||
        samples.kind != dest.kind) {
      skippedRoutes.push_back(from.get());
      continue;
    }
    GltfAnimationChannel channel;
    channel.target = to.get();
    channel.path = dest.path;
    channel.field = dest.field;
    if (dest.aim) {
      // A light's direction becomes the rotation aiming -Z along it.
      for (std::size_t i = 0; i + 3 <= samples.values.size(); i += 3) {
        const auto q = aimQuaternion(
            {samples.values[i], samples.values[i + 1], samples.values[i + 2]});
        channel.values.insert(channel.values.end(),
                              {float(q[0]), float(q[1]), float(q[2]), float(q[3])});
      }
    } else {
      channel.values = std::move(samples.values);
    }
    const double duration = durationOf(clock);
    for (float key : samples.fractions)
      channel.times.push_back(float(key * duration));
    animationFor(clock).channels.push_back(std::move(channel));
  }

  // Morph targets: re-tessellate each driven geometry at every key of its
  // interpolators (the union, when several drive it), on a clone so the
  // scene is untouched. glTF gives a mesh one set of targets, so only the
  // first TimeSensor driving a geometry is exported.
  std::unordered_set<const X3DNode *> morphed;
  for (const auto &surface : surfaceOrder) {
    const auto &sources = bySurface[surface];
    if (!morphed.insert(surface.first).second) {
      for (const auto &source : sources) skippedRoutes.push_back(source.interpolator.get());
      continue;
    }
    GltfMorph morph;
    std::vector<float> fractions;
    if (!morphTargets(geometryNode[surface.first], sources,
                      extractor.meshOptions(), ctx.geoProjection(), morph,
                      fractions)) {
      for (const auto &source : sources) skippedRoutes.push_back(source.interpolator.get());
      continue;
    }
    GltfAnimationChannel channel;
    channel.target = surface.first;
    channel.path = GltfAnimationChannel::Path::Weights;
    const double duration = durationOf(surface.second);
    const std::size_t n = morph.targets.size();
    for (std::size_t i = 0; i < n; ++i) {
      channel.times.push_back(float(fractions[i] * duration));
      for (std::size_t k = 0; k < n; ++k) channel.values.push_back(k == i ? 1.0f : 0.0f);
    }
    extras.morphs.push_back(std::move(morph));
    animationFor(surface.second).channels.push_back(std::move(channel));
  }
  // Segment and Site displacers: per Segment or Site, the meshes it displaces
  // (a geometry whose coord is its coord) get targets [no displacement, each
  // displacer at weight 1] on a clone of it. Positions are linear
  // in the weights, so weights [1 - sum(w), w...] give the X3D mesh exactly.
  auto lerpFloat = [](float a, float b, float t) { return a + (b - a) * t; };
  std::unordered_set<const X3DNode *> displacedSegments;
  for (const auto &segmentKey : segmentOrder) {
    const auto &sources = bySegment[segmentKey];
    const X3DNode *segment = segmentKey.first;
    const auto segmentPtr = shared.find(segment);
    const auto coord = sfNode(*segment, "coord");
    if (!displacedSegments.insert(segment).second || segmentPtr == shared.end() || !coord) {
      for (const auto &source : sources) skippedRoutes.push_back(source.displacer);
      continue;
    }
    std::vector<const X3DNode *> displacers;
    forEachChildNode(*segment, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
      if (f.x3dName == "displacers" && c) displacers.push_back(c.get());
    });
    std::vector<std::shared_ptr<X3DNode>> geometries;
    {
      std::unordered_set<const X3DNode *> seen;
      std::function<void(const X3DNode *, std::size_t)> rec = [&](const X3DNode *n,
                                                                  std::size_t depth) {
        if (!n || depth > kMaxNestingDepth || !seen.insert(n).second) return;
        if (const auto geometry = sfNode(*n, "geometry")) {
          if (sfNode(*geometry, "coord") == coord &&
              std::find(geometries.begin(), geometries.end(), geometry) == geometries.end())
            geometries.push_back(geometry);
          return;
        }
        const std::string t = n->nodeTypeName();
        if (depth > 0 && (t == "HAnimJoint" || t == "HAnimSegment" || t == "HAnimSite")) return;
        forEachChildNode(*n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
          if (f.x3dName == "children") rec(c.get(), depth + 1);
        });
      };
      rec(segment, 0);
    }
    // The union of the driven displacers' keys, both sides of a jump.
    std::set<float> keys, jumps;
    for (const DisplacerSource &src : sources)
      for (std::size_t i = 0; i < src.samples.fractions.size(); ++i) {
        keys.insert(src.samples.fractions[i]);
        if (i && src.samples.fractions[i] == src.samples.fractions[i - 1])
          jumps.insert(src.samples.fractions[i]);
      }
    std::vector<float> rest;
    rest.reserve(displacers.size());
    for (const X3DNode *d : displacers)
      rest.push_back(geombounds::getField<float>(*d, "weight", 0.0f));
    auto weightsAt = [&](float f, bool right) {
      std::vector<float> w = rest;
      for (const DisplacerSource &src : sources) {
        const auto at = std::find(displacers.begin(), displacers.end(), src.displacer);
        if (at == displacers.end()) continue;
        const auto row = rowAt(src.samples.fractions, src.samples.values, 1, f, right, lerpFloat);
        if (!row.empty()) w[std::size_t(at - displacers.begin())] = row.front();
      }
      return w;
    };
    auto withRest = [](const std::vector<float> &w) {
      float sum = 0;
      for (float v : w) sum += v;
      std::vector<float> out{1.0f - sum};
      out.insert(out.end(), w.begin(), w.end());
      return out;
    };
    bool any = false;
    for (const auto &geometry : geometries) {
      if (morphed.count(geometry.get())) continue;
      std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> cloneMap;
      const auto clone = deepClone(segmentPtr->second, cloneMap);
      const auto geometryClone = cloneMap.find(geometry.get());
      if (!clone || geometryClone == cloneMap.end()) continue;
      std::vector<X3DNode *> weightClones;
      for (const X3DNode *d : displacers) {
        const auto c = cloneMap.find(d);
        weightClones.push_back(c == cloneMap.end() ? nullptr : c->second.get());
      }
      auto build = [&](std::ptrdiff_t only) {
        for (std::size_t k = 0; k < weightClones.size(); ++k)
          if (weightClones[k])
            for (const FieldInfo &f : weightClones[k]->fields())
              if (f.x3dName == "weight" && f.set)
                f.set(*weightClones[k], std::any(float(std::ptrdiff_t(k) == only ? 1 : 0)));
        MeshBuildOptions options = extractor.meshOptions();
        options.hanimCoordOwner = clone.get();
        return buildLocalMesh(geometryClone->second.get(), ctx.geoProjection(), options);
      };
      GltfMorph morph;
      morph.geometry = geometry.get();
      morph.segment = segment;
      morph.targets.push_back(build(-1));
      bool ok = !morph.targets.back().positions.empty();
      for (std::size_t k = 0; ok && k < displacers.size(); ++k) {
        morph.targets.push_back(build(std::ptrdiff_t(k)));
        ok = morph.targets.back().positions.size() == morph.targets.front().positions.size();
      }
      if (!ok) continue;
      morph.weights = withRest(rest);
      GltfAnimationChannel channel;
      channel.target = geometry.get();
      channel.path = GltfAnimationChannel::Path::Weights;
      const double duration = durationOf(segmentKey.second);
      for (float f : keys)
        for (bool right : {false, true}) {
          if (right && !jumps.count(f)) continue;
          const auto w = withRest(weightsAt(f, right));
          channel.times.push_back(float(f * duration));
          channel.values.insert(channel.values.end(), w.begin(), w.end());
        }
      morphed.insert(geometry.get());
      extras.morphs.push_back(std::move(morph));
      animationFor(segmentKey.second).channels.push_back(std::move(channel));
      any = true;
    }
    if (!any) for (const auto &source : sources) skippedRoutes.push_back(source.displacer);
  }

  // HAnimMotion: one animation per enabled motion, its frames as STEP keys
  // frameDuration apart, from the playback start (frameIndex) through one
  // pass of [startFrame, endFrame] by frameIncrement (one cycle when it
  // loops). A last key holds the final frame for its full duration.
  using Motion = hanim::HAnimMotionSystem;
  std::size_t skippedMotions = 0;
  x3d::runtime::detail::forEachNode(scene, [&](X3DNode *n) {
    auto *humanoid = dynamic_cast<x3d::nodes::HAnimHumanoid *>(n);
    if (!humanoid) return;
    const auto &motions = humanoid->getMotions();
    for (std::size_t slot = 0; slot < motions.size(); ++slot) {
      const auto *motion = dynamic_cast<const x3d::nodes::HAnimMotion *>(motions[slot].get());
      if (!motion) continue;
      if (!Motion::motionEnabled(*humanoid, *motion, slot)) {
        ++skippedMotions;
        continue;
      }
      std::size_t width = 0;
      const auto groups = Motion::decode(*humanoid, *motion, width);
      const int count = hanim::motionFrameCount(*motion, width);
      if (count == 0) {
        ++skippedMotions;
        continue;
      }
      const auto [lo, hi] = Motion::frameRange(*motion, count);
      int index = Motion::initialFrame(*motion, count);
      const int increment = motion->getFrameIncrement();
      const double duration = motion->getFrameDuration();
      std::vector<int> frames{index};
      if (increment != 0 && duration > 0) {
        const int span = hi - lo + 1;
        for (int guard = 0; guard < span; ++guard) {
          std::int64_t next = static_cast<std::int64_t>(index) + increment;
          if (next > hi || next < lo) {
            if (!motion->getLoop()) {
              const int end = increment > 0 ? hi : lo;
              if (index != end) frames.push_back(end);
              break;
            }
            next = lo + ((next - lo) % span + span) % span;
          }
          if (next == frames.front()) break;
          index = static_cast<int>(next);
          frames.push_back(index);
        }
      }
      GltfAnimation animation;
      animation.name = motion->getDEF();
      if (animation.name.empty())
        animation.name = geombounds::getField<std::string>(*motion, "name", {});
      std::vector<std::pair<GltfAnimationChannel, GltfAnimationChannel>> perJoint;
      const double step = duration > 0 ? duration : 0.0;
      for (std::size_t k = 0; k <= frames.size(); ++k) {
        if (k == frames.size() && (step <= 0 || frames.empty())) break;
        const int frame = frames[std::min(k, frames.size() - 1)];
        const auto poses = Motion::poseAt(groups, *motion, width, frame);
        if (perJoint.empty()) perJoint.resize(poses.size());
        for (std::size_t j = 0; j < poses.size() && j < perJoint.size(); ++j) {
          auto &[t, r] = perJoint[j];
          const float time = float(double(k) * step);
          if (poses[j].translated) {
            t.target = poses[j].joint;
            t.path = GltfAnimationChannel::Path::Translation;
            t.step = true;
            t.times.push_back(time);
            t.values.insert(t.values.end(), {poses[j].translation.x, poses[j].translation.y,
                                             poses[j].translation.z});
          }
          if (poses[j].rotated) {
            const auto q = quaternion(poses[j].rotation);
            r.target = poses[j].joint;
            r.path = GltfAnimationChannel::Path::Rotation;
            r.step = true;
            r.times.push_back(time);
            r.values.insert(r.values.end(),
                            {float(q[0]), float(q[1]), float(q[2]), float(q[3])});
          }
        }
      }
      for (auto &[t, r] : perJoint) {
        if (t.target) animation.channels.push_back(std::move(t));
        if (r.target) animation.channels.push_back(std::move(r));
      }
      if (animation.channels.empty()) ++skippedMotions;
      else extras.animations.push_back(std::move(animation));
    }
  });
  for (const X3DNode *clock : clocks)
    extras.animations.push_back(std::move(byClock[clock]));
  // A shape that an animation grows from nothing is not in the snapshot.
  std::unordered_set<const X3DNode *> growing;
  for (const GltfAnimation &animation : extras.animations)
    for (const GltfAnimationChannel &channel : animation.channels)
      if (channel.path == GltfAnimationChannel::Path::Scale && zeroScale(channel.target))
        growing.insert(channel.target);
  if (!growing.empty()) extras.zeroScaleItems = extractor.zeroScaleItems(growing);
  if (report) {
    report->skippedAnimationRoutes = skippedRoutes.size();
    report->skippedRouteNodes = std::move(skippedRoutes);
    report->skippedMotions = skippedMotions;
  }
  return extras;
}

} // namespace x3d::runtime::extract
