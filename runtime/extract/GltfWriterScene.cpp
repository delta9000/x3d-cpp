#include "gltf/GltfWriterDetail.hpp"
#include "GeoFrame.hpp"
#include "GeometryFields.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/GeoViewpoint.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/TextureBackground.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>

namespace x3d::runtime::extract::gltf_detail {

namespace {

std::string colorJson(const SFColor &c) {
  return array({c.r, c.g, c.b});
}

std::string anglesJson(const std::vector<float> &angles) {
  std::vector<std::string> parts;
  parts.reserve(angles.size());
  for (float angle : angles) parts.push_back(num(angle));
  return "[" + join(parts) + "]";
}

std::string colorsJson(const std::vector<SFColor> &colors) {
  std::vector<std::string> parts;
  parts.reserve(colors.size());
  for (const SFColor &color : colors) parts.push_back(colorJson(color));
  return "[" + join(parts) + "]";
}

std::string fogJson(FogDesc::Type type, const SFColor &color, float range) {
  range = std::clamp(range, 0.0f, std::numeric_limits<float>::max());
  return std::string("{\"fogType\":") +
         (type == FogDesc::Type::Exponential ? "\"EXPONENTIAL\"" : "\"LINEAR\"") +
         ",\"color\":" + colorJson(color) + ",\"visibilityRange\":" + num(range) + "}";
}

} // namespace

float perspectiveFov(float radians) {
  if (!std::isfinite(radians)) return std::numbers::pi_v<float> / 4;
  if (radians <= 0) return 1e-3f;
  if (radians >= std::numbers::pi_v<float>) return 3.14f;
  return radians;
}

// The rotation taking -Z (where a glTF light or camera points) to `dir`.
std::array<double, 4> aimQuaternion(const SFVec3f &dir) {
  double x = dir.x, y = dir.y, z = dir.z;
  const double len = std::sqrt(x * x + y * y + z * z);
  if (!(len > 1e-12)) return {0, 0, 0, 1};
  x /= len; y /= len; z /= len;
  // from = (0,0,-1): axis = from x dir = (y, -x, 0), cos = -z.
  if (z > 0.999999) return {0, 1, 0, 0}; // opposite: half turn about Y
  const double w = 1.0 - z;              // 1 + cos
  const double n = std::sqrt(y * y + x * x + w * w);
  return {y / n, -x / n, 0.0, w / n};
}

// Axis-angle to a unit quaternion (x, y, z, w); a zero axis is no rotation.
std::array<double, 4> quaternion(const SFRotation &r) {
  const double len = std::sqrt(double(r.x) * r.x + double(r.y) * r.y +
                               double(r.z) * r.z);
  if (!(len > 1e-12) || !std::isfinite(len) || !std::isfinite(r.angle))
    return {0, 0, 0, 1};
  const double s = std::sin(r.angle * 0.5) / len;
  return {r.x * s, r.y * s, r.z * s, std::cos(r.angle * 0.5)};
}

bool isIdentity(const Mat4 &m) { return m.m == Mat4::identity().m; }

// glTF requires a node matrix that decomposes into TRS: finite cells and an
// affine bottom row. The row is written as 0 0 0 1 (column-major cells 3, 7,
// 11, 15), and a matrix with a non-finite cell is written as the identity.
std::string matrixJson(const Mat4 &m) {
  const bool finite = std::all_of(m.m.begin(), m.m.end(), [](float v) { return std::isfinite(v); });
  Mat4 written = finite ? m : Mat4::identity();
  written.m[3] = written.m[7] = written.m[11] = 0.0f;
  written.m[15] = 1.0f;
  std::vector<std::string> cells;
  cells.reserve(written.m.size());
  for (float v : written.m) cells.push_back(num(v));
  return "\"matrix\":[" + join(cells) + "]";
}

void Writer::setEnvironment(const GltfSceneExtras &extras) {
  if (extras.background) {
    const BackgroundDesc &bg = *extras.background;
    const bool textured = dynamic_cast<const x3d::nodes::TextureBackground *>(bg.node);
    std::string json = std::string("{\"type\":") +
        (textured ? "\"TextureBackground\"" : "\"Background\"") +
        ",\"skyColor\":" + colorsJson(bg.skyColor) +
        ",\"skyAngle\":" + anglesJson(bg.skyAngle) +
        ",\"groundColor\":" + colorsJson(bg.groundColor) +
        ",\"groundAngle\":" + anglesJson(bg.groundAngle) +
        ",\"transparency\":" + num(bg.transparency);
    if (!isIdentity(bg.orientation)) {
      const auto q = quaternion(rotationFromMatrix(bg.orientation));
      json += ",\"rotation\":" + array({q[0], q[1], q[2], q[3]});
    }
    const std::pair<const char *, const TextureRef *> faces[] = {
        {"front", &bg.front}, {"back", &bg.back}, {"left", &bg.left},
        {"right", &bg.right}, {"top", &bg.top}, {"bottom", &bg.bottom}};
    std::vector<std::string> images;
    for (const auto &[name, ref] : faces) {
      if (ref->source == TextureRef::Source::Url && ref->url.empty() &&
          !ref->resolvedPixels.ready()) continue;
      const int image = imageFor(*ref);
      if (image >= 0) images.push_back(quote(name) + ":" + std::to_string(image));
      else ++report_.droppedTextures;
    }
    if (!images.empty()) json += ",\"faces\":{" + join(images) + "}";
    sceneExtras_.push_back("\"background\":" + json + "}");
    if (!bg.skyColor.empty())
      sceneExtras_.push_back("\"clearColor\":" + colorJson(bg.skyColor.front()));
  }
  if (extras.fog) {
    const FogDesc &fog = *extras.fog;
    sceneExtras_.push_back("\"fog\":" +
                           fogJson(fog.fogType, fog.color, fog.visibilityRange));
  }

  std::vector<std::string> roots;
  for (const LocalFogDesc &fog : extras.localFogs) {
    std::string json = fogJson(fog.fogType, fog.color, fog.visibilityRange);
    if (fog.scopePath.empty()) roots.push_back(std::move(json));
    else fogScopes_[fog.scopePath].fogs.push_back(std::move(json));
  }
  if (!roots.empty())
    sceneExtras_.push_back("\"localFogs\":[" + join(roots) + "]");
}

void Writer::addFogScopes(const std::vector<LocalFogDesc> &fogs) {
  for (const LocalFogDesc &fog : fogs) {
    if (!fog.scopePath.empty() && fogScopes_.at(fog.scopePath).node < 0) {
      Mat4 below;
      contentParent(fog.scopePath, below);
    }
  }
}

void Writer::add(const LightDesc &light) {
  std::string l = "{\"type\":";
  l += light.type == LightDesc::Type::Directional ? "\"directional\""
       : light.type == LightDesc::Type::Point ? "\"point\"" : "\"spot\"";
  l += ",\"color\":" + array({std::clamp(light.color.r, 0.0f, 1.0f),
                             std::clamp(light.color.g, 0.0f, 1.0f),
                             std::clamp(light.color.b, 0.0f, 1.0f)});
  l += ",\"intensity\":" + num(std::max(0.0f, light.intensity));
  // An animated radius needs a range to animate, even a non-positive one.
  if (light.type != LightDesc::Type::Directional &&
      (light.radius > 0.0f || fieldAnimated(light.node, "radius")))
    l += ",\"range\":" + num(std::max(light.radius, kMinRange));
  if (light.type == LightDesc::Type::Spot) {
    // glTF: 0 <= inner < outer <= pi/2. X3D allows beamWidth > cutOffAngle
    // (full intensity out to the cutoff).
    const double outer =
        std::clamp(double(light.cutOffAngle), 1e-4, 1.5707963267948966);
    const double inner =
        std::clamp(double(light.beamWidth), 0.0, outer - 1e-5);
    l += ",\"spot\":{\"innerConeAngle\":" + num(inner) +
         ",\"outerConeAngle\":" + num(outer) + "}";
  }
  lights_.push_back(l + "}");
  if (light.node) {
    lightsByNode_[light.node].push_back(static_cast<int>(lights_.size()) - 1);
    LightStatic st;
    st.type = light.type;
    st.color = light.color;
    st.intensity = light.intensity;
    st.radius = light.radius;
    st.beamWidth = light.beamWidth;
    st.cutOffAngle = light.cutOffAngle;
    lightStatics_.push_back(st);
  } else {
    lightStatics_.emplace_back();
  }

  std::string node = "{\"extensions\":{\"KHR_lights_punctual\":{\"light\":" +
                     std::to_string(lights_.size() - 1) + "}}";
  if (light.type != LightDesc::Type::Directional) {
    const SFVec3f &p = light.worldLocation;
    if (p.x != 0 || p.y != 0 || p.z != 0)
      node += ",\"translation\":" + array({p.x, p.y, p.z});
  }
  if (light.type != LightDesc::Type::Point) {
    const auto q = aimQuaternion(light.worldDirection);
    if (q[3] < 1.0)
      node += ",\"rotation\":" + array({q[0], q[1], q[2], q[3]});
  }
  // Under an animated Transform, or with an animated location, the light
  // is placed in its own frame so it moves with what drives it.
  const bool moving = light.node && animatedTargets_.count(light.node);
  Mat4 below = Mat4::identity();
  bool retainedFrame = false;
  const int parent = light.node ? contentParent(light.path, below, &retainedFrame) : -1;
  if (!retainedFrame && !moving) {
    attach(parent, node);
    return;
  }
  node = "{\"extensions\":{\"KHR_lights_punctual\":{\"light\":" +
         std::to_string(lights_.size() - 1) + "}}";
  if (!light.node->getDEF().empty())
    node += ",\"name\":" + quote(light.node->getDEF());
  if (light.type != LightDesc::Type::Directional) {
    const SFVec3f p =
        geombounds::getVec3fLenient(*light.node, "location", {0, 0, 0});
    node += ",\"translation\":" + array({p.x, p.y, p.z});
  }
  if (light.type != LightDesc::Type::Point) {
    const auto q = aimQuaternion(
        geombounds::getVec3fLenient(*light.node, "direction", {0, 0, -1}));
    node += ",\"rotation\":" + array({q[0], q[1], q[2], q[3]});
  }
  const int index = attach(frameNode(parent, below, light.path), node);
  if (moving) registerTarget(light.node, index);
}

void Writer::add(const GltfCamera &camera) {
  std::string c;
  if (camera.ortho) {
    const double znear = std::max(0.0f, camera.znear);
    const double zfar =
        camera.zfar > znear ? double(camera.zfar) : std::max(10000.0, znear * 2 + 1);
    c = "{\"type\":\"orthographic\",\"orthographic\":{\"xmag\":" +
        num(camera.xmag != 0 ? std::fabs(camera.xmag) : 1.0) + ",\"ymag\":" +
        num(camera.ymag != 0 ? std::fabs(camera.ymag) : 1.0) + ",\"znear\":" +
        num(znear) + ",\"zfar\":" + num(zfar) + "}";
  } else {
    const double znear = std::isfinite(camera.znear) && camera.znear > 0 ? double(camera.znear) : 0.1;
    const double yfov = perspectiveFov(camera.yfov);
    c = "{\"type\":\"perspective\",\"perspective\":{\"yfov\":" + num(yfov) +
        ",\"znear\":" + num(znear);
    if (std::isfinite(camera.zfar) && camera.zfar > znear) c += ",\"zfar\":" + num(camera.zfar);
    c += "}";
  }
  if (!camera.name.empty()) c += ",\"name\":" + quote(camera.name);
  cameras_.push_back(c + "}");
  if (camera.node && !camera.ortho)
    camerasByNode_[camera.node].push_back(static_cast<int>(cameras_.size()) - 1);

  std::string node =
      "{\"camera\":" + std::to_string(cameras_.size() - 1);
  if (!camera.name.empty()) node += ",\"name\":" + quote(camera.name);
  const bool moving = camera.node && animatedTargets_.count(camera.node);
  Mat4 below = Mat4::identity();
  int parent = camera.node ? contentParent(camera.path, below) : -1;
  const Mat4 local = parent < 0 ? camera.cameraToWorld
                                : below.inverse() * camera.cameraToWorld;
  if (moving) {
    const SFRotation r = geombounds::getField<SFRotation>(
        *camera.node, "orientation", {0, 0, 1, 0});
    if (dynamic_cast<const x3d::nodes::GeoViewpoint *>(camera.node)) {
      // The keys rotate from an already projected geographic tangent frame.
      const Mat4 frame = local * Mat4::rotation({r.x, r.y, r.z, -r.angle});
      if (!isIdentity(frame)) parent = attach(parent, "{" + matrixJson(frame));
    } else {
      const SFVec3f p =
          geombounds::getVec3fLenient(*camera.node, "position", {0, 0, 10});
      node += ",\"translation\":" + array({p.x, p.y, p.z});
      parent = frameNode(parent, below, camera.path);
    }
    const auto q = quaternion(r);
    node += ",\"rotation\":" + array({q[0], q[1], q[2], q[3]});
  } else if (!isIdentity(local)) {
    node += "," + matrixJson(local);
  }
  const int index = attach(parent, node);
  if (moving) registerTarget(camera.node, index);
  if (cameras_.size() == 1) firstCameraNode_ = index;
}

// Add a node under `parent` (-1: a scene root) and return its index.
int Writer::attach(int parent, const std::string &body) {
  nodes_.push_back(Node{body, {}, parent});
  const int index = static_cast<int>(nodes_.size()) - 1;
  if (parent < 0) roots_.push_back(index);
  else nodes_[static_cast<std::size_t>(parent)].children.push_back(index);
  return index;
}

// The importer binds in scene traversal order. Keep camera zero first
// even when an earlier item's fog scope or animation frame placed its parent.
void Writer::prioritizeCamera() {
  for (int node = firstCameraNode_; node >= 0;) {
    const int parent = nodes_[static_cast<std::size_t>(node)].parent;
    auto &siblings = parent < 0 ? roots_ : nodes_[static_cast<std::size_t>(parent)].children;
    const auto first = std::find(siblings.begin(), siblings.end(), node);
    std::rotate(siblings.begin(), first, first + 1);
    node = parent;
  }
}

// The parent for a leaf (light, camera) that keeps its own local
// translation/rotation: `parent`, plus a matrix node for whatever plain
// Transforms lie between it and the leaf.
int Writer::frameNode(int parent, const Mat4 &below, const PathKey &path) {
  const geo::GeoProjection &projection = *geo::builtinProjectionOwner();
  Mat4 world = Mat4::identity();
  for (const X3DNode *n : path)
    if (TransformSystem::isTransform(n))
      world = world * TransformSystem::localMatrix(n, projection);
  const Mat4 frame = parent < 0 ? world : below.inverse() * world;
  // The inverse leaves float noise on an identity remainder.
  bool identity = true;
  for (std::size_t i = 0; i < 16; ++i)
    identity = identity && std::fabs(frame.m[i] - Mat4::identity().m[i]) < 1e-6f;
  return identity ? parent : attach(parent, "{" + matrixJson(frame));
}

// A leaf node that is itself an animation target.
void Writer::registerTarget(const X3DNode *target, int node) {
  TransformInstance inst;
  inst.trs = inst.scale = inst.tail = node;
  inst.after = Mat4::identity();
  targetInstances_[target].push_back(inst);
}

// An identity node keeps a LocalFog scope in the flattened hierarchy.
int Writer::fogParent(const PathKey &path, int parent) {
  const auto found = fogScopes_.find(path);
  if (found == fogScopes_.end()) return parent;
  FogScope &scope = found->second;
  if (scope.node < 0) {
    std::string body = "{";
    const std::string &name = path.back()->getDEF();
    if (!name.empty()) body += "\"name\":" + quote(name) + ",";
    body += "\"extras\":{\"x3d\":{\"localFogs\":[" + join(scope.fogs) + "]}}";
    scope.node = attach(parent, body);
  }
  return scope.node;
}

// Keep animated Transforms, skin joints, and LocalFog scopes along `path`.
// Return the parent for content and its estimated world matrix in `below`.
//
// X3D: M = T * C * R * SR * S * SR^-1 * C^-1. glTF nodes are T*R*S, so:
//   trs   { translation T+C, rotation R, scale S }   and, if C != 0,
//   tail  { translation -C }
// or, with a scaleOrientation,
//   trs   { translation T+C, rotation R }
//   scale { rotation SR, scale S }
//   tail  { translation SR^-1(-C), rotation SR^-1 }
int Writer::contentParent(const PathKey &path, Mat4 &below, bool *retainedFrame) {
  if (animatedTargets_.empty() && keptTransforms_.empty() && fogScopes_.empty())
    return -1;
  const geo::GeoProjection &projection = *geo::builtinProjectionOwner();
  int parent = -1;
  Mat4 world = Mat4::identity(); // estimate at the current path node
  Mat4 since = Mat4::identity(); // accumulated since the last animated node
  Mat4 anchor = Mat4::identity(); // world just below the last animated node
  PathKey prefix;
  for (const X3DNode *n : path) {
    prefix.push_back(n);
    if (!TransformSystem::isTransform(n)) {
      parent = fogParent(prefix, parent);
      continue;
    }
    if (!animatedTargets_.count(n) && !keptTransforms_.count(n)) {
      const Mat4 local = TransformSystem::localMatrix(n, projection);
      world = world * local;
      since = since * local;
      parent = fogParent(prefix, parent);
      continue;
    }
    auto found = instances_.find(prefix);
    // A retained geographic skin frame includes the tangent-frame transform,
    // which its translation/rotation/scale fields alone cannot reconstruct.
    if (found == instances_.end() && !animatedTargets_.count(n) &&
        (n->nodeTypeName() == "GeoLocation" || n->nodeTypeName() == "GeoTransform")) {
      const Mat4 local = TransformSystem::localMatrix(n, projection);
      TransformInstance instance;
      instance.tail = attach(parent, "{" + matrixJson(since * local));
      instance.after = world * local;
      found = instances_.emplace(prefix, instance).first;
    }
    if (found == instances_.end()) {
      if (!isIdentity(since)) parent = attach(parent, "{" + matrixJson(since));
      const SFVec3f t = geombounds::getVec3fLenient(*n, "translation", {0, 0, 0});
      const SFVec3f c = geombounds::getVec3fLenient(*n, "center", {0, 0, 0});
      const SFVec3f sc = geombounds::getVec3fLenient(*n, "scale", {1, 1, 1});
      const SFRotation r =
          geombounds::getField<SFRotation>(*n, "rotation", {0, 0, 1, 0});
      const SFRotation so =
          geombounds::getField<SFRotation>(*n, "scaleOrientation", {0, 0, 1, 0});
      const SFRotation soInverse{so.x, so.y, so.z, -so.angle};
      // An animated centre or scaleOrientation needs its helper nodes even
      // when it is zero at export time.
      const bool oriented = quaternion(so)[3] < 1.0 - 1e-12 ||
                            fieldAnimated(n, "scaleOrientation");
      const bool centred = c.x != 0 || c.y != 0 || c.z != 0 ||
                           fieldAnimated(n, "center");
      const auto q = quaternion(r);

      std::string trs = "{";
      const auto *joint = dynamic_cast<const HAnimJoint *>(n);
      if (!joint && !n->getDEF().empty()) trs += "\"name\":" + quote(n->getDEF()) + ",";
      trs += "\"translation\":" + array({double(t.x) + c.x, double(t.y) + c.y,
                                         double(t.z) + c.z}) +
             ",\"rotation\":" + array({q[0], q[1], q[2], q[3]});
      const std::string scale = "\"scale\":" + array({sc.x, sc.y, sc.z});
      TransformInstance inst;
      if (!oriented) {
        inst.trs = inst.scale = inst.tail = attach(parent, trs + "," + scale);
        if (centred)
          inst.tail = attach(inst.trs, "{\"translation\":" +
                                           array({-double(c.x), -double(c.y),
                                                  -double(c.z)}));
      } else {
        inst.oriented = true;
        inst.trs = attach(parent, trs);
        const auto qs = quaternion(so), qi = quaternion(soInverse);
        inst.scale = attach(inst.trs, "{\"rotation\":" +
                                          array({qs[0], qs[1], qs[2], qs[3]}) +
                                          "," + scale);
        const SFVec3f back = Mat4::rotation(soInverse)
                                 .transformDirection({-c.x, -c.y, -c.z});
        inst.tail = attach(inst.scale,
                           "{\"translation\":" + array({back.x, back.y, back.z}) +
                               ",\"rotation\":" +
                               array({qi[0], qi[1], qi[2], qi[3]}));
      }
      if (joint && !jointName(*joint).empty())
        nodes_[static_cast<std::size_t>(inst.tail)].body +=
            ",\"name\":" + quote(jointName(*joint));
      // Exactly what those nodes compose to.
      inst.after = world * Mat4::translation(t) * Mat4::translation(c) *
                   Mat4::rotation(r) * Mat4::rotation(so) * Mat4::scale(sc) *
                   Mat4::rotation(soInverse) *
                   Mat4::translation({-c.x, -c.y, -c.z});
      found = instances_.emplace(prefix, inst).first;
      targetInstances_[n].push_back(inst);
    }
    parent = fogParent(prefix, found->second.tail);
    if (retainedFrame) *retainedFrame = true;
    world = anchor = found->second.after;
    since = Mat4::identity();
  }
  // Plain Transforms after the last retained frame stay folded into the
  // item's matrix. Fog scope nodes themselves are identity transforms.
  below = anchor;
  return parent;
}

} // namespace x3d::runtime::extract::gltf_detail
