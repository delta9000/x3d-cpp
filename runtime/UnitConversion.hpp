#ifndef X3D_RUNTIME_UNIT_CONVERSION_HPP
#define X3D_RUNTIME_UNIT_CONVERSION_HPP

#include "FieldRead.hpp"
#include "RecursionLimits.hpp"
#include "X3DScene.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <any>
#include <cctype>
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <type_traits>
#include <string_view>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {
namespace unit_detail {

struct Dimension { int length = 0, angle = 0, mass = 0, force = 0; };

inline bool includes(std::string_view words, std::string_view word) {
  while (!words.empty()) {
    const auto end = words.find(' ');
    if (words.substr(0, end) == word) return true;
    if (end == std::string_view::npos) break;
    words.remove_prefix(end + 1);
  }
  return false;
}

// Explicit dimensions of fields consumed by the existing scene, extraction,
// animation, navigation and physics systems. Numeric types alone imply no unit
// (e.g. normals, colors, scale, fractions, texture coordinates, generic scalars).
inline Dimension dimension(std::string_view node, std::string_view field) {
  // X3DBoundedObject hints (grouping nodes, Shape, Inline,...) are lengths on
  // every node that has them. bboxSize's -1 -1 -1 sentinel is kept by normalize.
  if (field == "bboxCenter" || field == "bboxSize") return {1};
  struct Entry { std::string_view nodes, fields; Dimension units; };
  static constexpr Entry entries[] = {
    {"Transform CADPart HAnimHumanoid HAnimJoint HAnimSite", "translation center", {1}},
    {"Transform CADPart HAnimHumanoid HAnimJoint HAnimSite", "rotation scaleOrientation", {0,1}},
    {"TextureTransform", "rotation", {0,1}},
    {"HAnimHumanoid", "jointBindingPositions", {1}},
    {"HAnimHumanoid", "jointBindingRotations", {0,1}},
    {"HAnimJoint", "llimit ulimit limitOrientation", {0,1}},
    {"HAnimDisplacer", "displacements", {1}},
    {"Box", "size", {1}},
    {"Sphere", "radius", {1}},
    {"Cylinder", "height radius", {1}},
    {"Cone", "height bottomRadius", {1}},
    {"Coordinate CoordinateDouble", "point", {1}},
    {"ElevationGrid", "height xSpacing zSpacing", {1}},
    {"Extrusion", "crossSection spine", {1}},
    {"Extrusion", "orientation", {0,1}},
    {"IndexedFaceSet ElevationGrid Extrusion", "creaseAngle", {0,1}},
    {"Circle2D Disk2D Arc2D ArcClose2D", "radius innerRadius outerRadius", {1}},
    {"Arc2D ArcClose2D", "startAngle endAngle", {0,1}},
    {"Rectangle2D", "size", {1}},
    {"Polyline2D", "lineSegments", {1}},
    {"Polypoint2D", "point", {1}},
    {"TriangleSet2D", "vertices", {1}},
    {"PointLight SpotLight", "location radius", {1}},
    {"SpotLight", "beamWidth cutOffAngle", {0,1}},
    {"Viewpoint OrthoViewpoint", "position centerOfRotation nearDistance farDistance", {1}},
    {"Viewpoint OrthoViewpoint", "orientation", {0,1}},
    {"Viewpoint", "fieldOfView", {0,1}},
    {"OrthoViewpoint", "fieldOfView", {1}},
    {"NavigationInfo", "avatarSize speed visibilityLimit", {1}},
    {"Fog LocalFog", "visibilityRange", {1}},
    {"Background TextureBackground", "skyAngle groundAngle", {0,1}},
    {"PositionInterpolator PositionInterpolator2D CoordinateInterpolator CoordinateInterpolator2D SplinePositionInterpolator SplinePositionInterpolator2D", "keyValue", {1}},
    {"OrientationInterpolator SquadOrientationInterpolator", "keyValue", {0,1}},
    {"SplinePositionInterpolator SplinePositionInterpolator2D", "keyVelocity", {1}},
    {"PositionChaser PositionDamper PositionChaser2D PositionDamper2D CoordinateChaser CoordinateDamper", "initialDestination initialValue", {1}},
    {"OrientationChaser OrientationDamper", "initialDestination initialValue", {0,1}},
    {"PositionDamper PositionDamper2D CoordinateDamper", "tolerance", {1}},
    {"OrientationDamper", "tolerance", {0,1}},
    {"ProximitySensor VisibilitySensor TransformSensor", "center size", {1}},
    {"LOD", "center range", {1}},
    {"PlaneSensor", "minPosition maxPosition offset", {1}},
    {"PlaneSensor", "axisRotation", {0,1}},
    {"CylinderSensor SphereSensor", "offset axisRotation", {0,1}},
    {"CylinderSensor", "diskAngle minAngle maxAngle", {0,1}},
    {"CollisionSpace", "bboxCenter bboxSize", {1}},
    {"CollidableShape CollidableOffset", "translation", {1}},
    {"CollidableShape CollidableOffset", "rotation", {0,1}},
    {"RigidBody", "position centerOfMass linearVelocity", {1}},
    {"RigidBody", "orientation angularVelocity", {0,1}},
    {"RigidBody", "mass", {0,0,1}},
    {"RigidBody", "inertia", {2,0,1}},
    {"RigidBody", "forces", {0,0,0,1}},
    {"RigidBody", "torques", {1,0,0,1}},
    {"RigidBodyCollection", "gravity contactSurfaceThickness", {1}},
    {"BallJoint SingleAxisHingeJoint DoubleAxisHingeJoint UniversalJoint", "anchorPoint", {1}},
    {"SingleAxisHingeJoint", "minAngle maxAngle", {0,1}},
    {"SliderJoint", "minSeparation maxSeparation", {1}},
    {"SliderJoint", "sliderForce", {0,0,0,1}},
    {"DoubleAxisHingeJoint", "minAngle1 maxAngle1 desiredAngularVelocity1 desiredAngularVelocity2", {0,1}},
    {"DoubleAxisHingeJoint", "maxTorque1 maxTorque2", {1,0,0,1}},
    {"DoubleAxisHingeJoint", "suspensionForce", {0,0,0,1}},
    {"MotorJoint", "axis1Angle axis2Angle axis3Angle", {0,1}},
    {"MotorJoint", "axis1Torque axis2Torque axis3Torque", {1,0,0,1}},
    {"RigidBody RigidBodyCollection", "disableLinearSpeed", {1}},
    {"RigidBody RigidBodyCollection", "disableAngularSpeed", {0,1}},
    {"RigidBodyCollection", "maxCorrectionSpeed", {1}},
    {"CollisionCollection Contact", "minBounceSpeed surfaceSpeed", {1}},
    {"Contact", "position depth", {1}},
    {"ForcePhysicsModel", "force", {0,0,0,1}},
    {"WindPhysicsModel", "speed", {1}},
    {"ConeEmitter ExplosionEmitter PointEmitter PolylineEmitter SurfaceEmitter VolumeEmitter", "speed", {1}},
    {"ConeEmitter ExplosionEmitter PointEmitter", "position", {1}},
    {"ConeEmitter", "angle", {0,1}},
    {"ConeEmitter ExplosionEmitter PointEmitter PolylineEmitter SurfaceEmitter VolumeEmitter", "mass", {0,0,1}},
    {"ConeEmitter ExplosionEmitter PointEmitter PolylineEmitter SurfaceEmitter VolumeEmitter", "surfaceArea", {2}},
    {"ParticleSystem", "particleSize", {1}},
    {"HAnimSegment", "centerOfMass", {1}},
    {"HAnimSegment", "mass", {0,0,1}},
    {"HAnimSegment", "momentsOfInertia", {2,0,1}},
    {"EnvironmentLight", "origin", {1}},
    {"EnvironmentLight", "rotation", {0,1}},
    {"TextureProjector TextureProjectorParallel", "location nearDistance farDistance", {1}},
    {"TextureProjector", "fieldOfView", {0,1}},
    {"TextureProjectorParallel", "fieldOfView", {1}},
    {"TextureTransform3D", "rotation", {0,1}},
    {"FontStyle", "size", {1}},
    {"Text", "length maxExtent", {1}},
    {"Sound", "location minBack minFront maxBack maxFront", {1}},
    {"SpatialSound", "location maxDistance referenceDistance", {1}},
    {"SpatialSound", "coneInnerAngle coneOuterAngle", {0,1}},
    {"ListenerPointSource", "position interauralDistance", {1}},
    {"ListenerPointSource", "orientation", {0,1}},
    {"ViewpointGroup", "center size", {1}},
    {"VolumeData IsoSurfaceVolumeData SegmentedVolumeData", "dimensions", {1}},
    {"GaussianSplats", "positions scales", {1}},
    {"EspduTransform", "translation center linearVelocity linearAcceleration firingRange", {1}},
    {"EspduTransform", "detonationLocation detonationRelativeLocation munitionStartPoint munitionEndPoint", {1}},
    {"EspduTransform", "rotation scaleOrientation", {0,1}},
    {"TransmitterPdu", "antennaLocation relativeAntennaLocation", {1}},
    // Geospatial coordinates (geoCoords, geoCenter, GeoCoordinate.point, the
    // GeoElevationGrid grid) are in their geoSystem's units, not UNIT's.
    {"GeoTransform", "translation", {1}},
    {"GeoTransform GeoViewpoint", "rotation scaleOrientation orientation", {0,1}},
    {"GeoViewpoint", "nearDistance farDistance", {1}},
    {"GeoViewpoint", "fieldOfView", {0,1}},
    {"GeoProximitySensor", "size", {1}},
    {"GeoLOD", "range", {1}},
    {"GeoElevationGrid", "creaseAngle", {0,1}},
  };
  for (const auto &entry : entries)
    if (includes(entry.nodes, node) && includes(entry.fields, field))
      return entry.units;
  return {};
}

// Light attenuation mixes dimensions per component (constant, 1/length,
// 1/length^2), so it is converted by its own rule rather than one factor.
inline bool isAttenuation(std::string_view node, std::string_view field) {
  return field == "attenuation" &&
         (node == "PointLight" || node == "SpotLight" || node == "PointProperties");
}

// A plane (a, b, c, d) with a unit normal: only the offset d is a length.
inline bool isPlane(std::string_view node, std::string_view field) {
  return node == "ClipPlane" && field == "plane";
}

// Float lists where only some elements are lengths, chosen by another field.
// `lengths[i]` marks element i; a periodic mask repeats every lengths.size().
struct LengthMask {
  std::vector<bool> lengths;
  bool periodic = false;
};

inline std::vector<std::string> words(std::string_view text) {
  std::vector<std::string> out;
  std::string word;
  for (char c : text) {
    if (c == ',' || std::isspace(static_cast<unsigned char>(c))) {
      if (!word.empty()) out.push_back(std::move(word));
      word.clear();
    } else {
      word += c;
    }
  }
  if (!word.empty()) out.push_back(std::move(word));
  return out;
}

inline std::optional<LengthMask> lengthMask(const X3DNode &node, const FieldInfo &field) {
  const auto type = node.nodeTypeName();
  // TextureCoordinateGenerator.parameter in SPHERE-REFLECT-LOCAL mode: an
  // index of refraction then an eye point in local coordinates.
  if (type == "TextureCoordinateGenerator" && field.x3dName == "parameter") {
    const auto *mode = findField(node, "mode");
    if (!mode || !mode->getEnumString) return std::nullopt;
    const auto token = mode->getEnumString(node); // 4.x spelling; 3.x uses '-'
    if (token != "SPHERE_REFLECT_LOCAL" && token != "SPHERE-REFLECT-LOCAL") return std::nullopt;
    return LengthMask{{false, true, true, true}};
  }
  // Layout.offset/size: a component is a length when its unit is WORLD; one
  // unit value applies to both components (ISO/IEC 19775-1, 36.4.1).
  if (type == "Layout" && (field.x3dName == "offset" || field.x3dName == "size")) {
    const auto *unitsField = findField(node, field.x3dName == "offset" ? "offsetUnits" : "sizeUnits");
    if (!unitsField || !unitsField->getEnumString) return std::nullopt;
    const auto units = words(unitsField->getEnumString(node)); // MFEnum tokens
    if (units.empty()) return std::nullopt;
    LengthMask mask{{units[0] == "WORLD", units[units.size() > 1 ? 1 : 0] == "WORLD"}};
    if (!mask.lengths[0] && !mask.lengths[1]) return std::nullopt;
    return mask;
  }
  // HAnimMotion.values: each frame holds one value per channel; position
  // channels are lengths, rotation channels are HAnim degrees, not UNIT angles.
  if (type == "HAnimMotion" && field.x3dName == "values") {
    const auto *channels = findField(node, "channels");
    if (!channels || !channels->get) return std::nullopt;
    const std::any held = channels->get(node);
    const auto *text = std::any_cast<std::string>(&held);
    if (!text) return std::nullopt;
    LengthMask mask{{}, true};
    bool any = false;
    for (const auto &word : words(*text)) {
      if (!word.empty() && (std::isdigit(static_cast<unsigned char>(word[0])) || word[0] == '+'))
        continue; // a group's channel count
      const bool length = word.size() == 9 && word.ends_with("position");
      mask.lengths.push_back(length);
      any = any || length;
    }
    if (!any) return std::nullopt;
    return mask;
  }
  return std::nullopt;
}

inline double factor(const std::vector<Unit> &units, Dimension d) {
  double result = 1;
  for (const auto &unit : units) {
    int power = unit.category == "length" ? d.length :
                unit.category == "angle" ? d.angle :
                unit.category == "mass" ? d.mass :
                unit.category == "force" ? d.force : 0;
    result *= std::pow(unit.conversionFactor, power);
  }
  return result;
}

template<class T> inline void scale(T &v, double f) {
  if constexpr (std::is_arithmetic_v<T>) v = static_cast<T>(v * f);
  else if constexpr (std::is_same_v<T, SFRotation>)
    v.angle = static_cast<float>(v.angle * f); // rotation axis is dimensionless
  else if constexpr (std::is_same_v<T, SFMatrix3f>) {
    for (auto &row : v.matrix) for (auto &element : row)
      element = static_cast<float>(element * f);
  } else {
    v.x = static_cast<decltype(v.x)>(v.x * f);
    v.y = static_cast<decltype(v.y)>(v.y * f);
    if constexpr (requires { v.z; }) v.z = static_cast<decltype(v.z)>(v.z * f);
    if constexpr (requires { v.w; }) v.w = static_cast<decltype(v.w)>(v.w * f);
  }
}

template<class T> inline bool convert(std::any &value, double f) {
  if (auto *v = std::any_cast<T>(&value)) { scale(*v, f); return true; }
  if (auto *v = std::any_cast<std::vector<T>>(&value)) {
    for (auto &element : *v) scale(element, f);
    return true;
  }
  return false;
}

/// Scale `value` (field `field` of `node`) from authoring to runtime units
/// under `units`, or back with `inverse`. Returns false and leaves `value`
/// alone when the field has no dimension, the factor is 1, or the value is the
/// bboxSize "not specified" sentinel.
inline bool rescale(const X3DNode &node, const FieldInfo &field, std::any &value,
                    const std::vector<Unit> &units, bool inverse) {
  const auto type = node.nodeTypeName();
  const bool attenuation = isAttenuation(type, field.x3dName);
  const bool plane = isPlane(type, field.x3dName);
  const auto mask = lengthMask(node, field);
  const auto d = attenuation || plane || mask ? Dimension{1} : dimension(type, field.x3dName);
  if (d.length == 0 && d.angle == 0 && d.mass == 0 && d.force == 0) return false;
  double f = factor(units, d);
  if (f == 1) return false;
  if (inverse) f = 1 / f;
  if (attenuation) {
    // 1 / (a0 + a1 r + a2 r^2): a1 is per length, a2 per length squared.
    auto *v = std::any_cast<SFVec3f>(&value);
    if (!v) return false;
    v->y = static_cast<float>(v->y / f);
    v->z = static_cast<float>(v->z / (f * f));
    return true;
  }
  if (plane) {
    auto *v = std::any_cast<SFVec4f>(&value);
    if (!v) return false;
    v->w = static_cast<float>(v->w * f);
    return true;
  }
  if (mask) {
    auto *v = std::any_cast<std::vector<float>>(&value);
    const auto n = mask->lengths.size();
    if (!v || n == 0) return false;
    for (std::size_t i = 0; i < v->size() && (mask->periodic || i < n); ++i)
      if (mask->lengths[i % n]) (*v)[i] = static_cast<float>((*v)[i] * f);
    return true;
  }
  if (auto *tolerance = std::any_cast<float>(&value);
      tolerance && field.x3dName == "tolerance" && *tolerance < 0)
    return false; // damper "browser chooses" sentinel
  if (auto *box = std::any_cast<SFVec3f>(&value);
      box && (field.x3dName == "bboxSize" || field.x3dName == "size") &&
      box->x == -1 && box->y == -1 && box->z == -1)
    return false; // "not specified" bounds or an unbounded sensor, not a length
  return convert<float>(value, f) || convert<double>(value, f) ||
         convert<SFVec2f>(value, f) || convert<SFVec2d>(value, f) ||
         convert<SFVec3f>(value, f) || convert<SFVec3d>(value, f) ||
         convert<SFVec4f>(value, f) || convert<SFVec4d>(value, f) ||
         convert<SFRotation>(value, f) || convert<SFMatrix3f>(value, f);
}

inline void normalize(Scene &scene, std::unordered_set<const X3DNode *> &seen) {
  // Child nodes are also spliced into the parent. Visit their own source first
  // so the shared-node guard prevents applying the parent's factor afterwards.
  for (auto &[node, child] : scene.expandedInlineScenes)
    if (child) normalize(*child, seen);
  std::function<void(const std::shared_ptr<X3DNode>&, std::size_t)> walk;
  walk = [&](const std::shared_ptr<X3DNode> &node, std::size_t depth) {
    if (!node || depth >= kMaxNestingDepth || !seen.insert(node.get()).second) return;
    for (const auto &field : node->fields()) {
      if (!field.isNode() && field.get && field.set &&
          scene.authoredScalarFields.contains(node, field.x3dName) &&
          !scene.normalizedUnitFields.contains(node, field.x3dName)) {
        auto source = scene.unitFieldSources.find(node);
        const auto *units = &scene.sourceUnits;
        if (source != scene.unitFieldSources.end()) {
          auto entry = source->second.find(field.x3dName);
          if (entry != source->second.end()) units = &entry->second;
        }
        auto value = field.get(*node);
        if (rescale(*node, field, value, *units, false)) {
          field.set(*node, value);
          *scene.hasNormalizedUnitValues = true;
        }
        scene.normalizedUnitFields.record(node, field.x3dName);
      }
    }
    forEachChildNode(*node, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) { walk(child, depth + 1); });
  };
  for (const auto &root : scene.rootNodes) walk(root, 0);
  for (const auto &peer : scene.protoPeerNodes) walk(peer, 0);
}
} // namespace unit_detail

// Entering runtime mutates explicitly authored dimensional fields to initial
// units. Built-in defaults remain unchanged. Custom PROTO interfaces are
// converted at known dimensional IS targets, independently for each target.
// Subsequent field writes/event payloads are already runtime units. Writers
// convert dimensional values back to the document's UNITs (UnitSerialization.hpp).
inline void normalizeRuntimeUnits(Scene &scene) {
  std::unordered_set<const X3DNode *> seen;
  unit_detail::normalize(scene, seen);
}
} // namespace x3d::runtime
#endif
