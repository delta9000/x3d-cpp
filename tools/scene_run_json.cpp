#include "scene_run_detail.hpp"

#include "RuntimeSessionDecl.hpp"
#include "sim_tracer.hpp"
#include "x3d/nodes/Shape.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <initializer_list>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace x3d::core;
namespace extract = x3d::runtime::extract;

namespace x3d::scene_run::detail {

std::string jstr(const std::string &s) {
  std::string out = "\"";
  for (unsigned char c : s) {
    switch (c) {
    case '"': out += "\\\""; break;
    case '\\': out += "\\\\"; break;
    case '\n': out += "\\n"; break;
    case '\r': out += "\\r"; break;
    case '\t': out += "\\t"; break;
    default:
      if (c < 0x20) {
        char buf[8];
        std::snprintf(buf, sizeof buf, "\\u%04x", c);
        out += buf;
      } else {
        out += static_cast<char>(c);
      }
    }
  }
  return out + "\"";
}

std::string num(double v) {
  if (!std::isfinite(v)) return "null";
  char buf[40];
  std::snprintf(buf, sizeof buf, "%.6g", v);
  // Negative zero and positive zero are the same feed value.
  return std::string(buf) == "-0" ? "0" : buf;
}

namespace {

template <class... T> std::string arr(T... v) {
  std::string out = "[";
  bool first = true;
  for (double x : {static_cast<double>(v)...}) {
    out += (first ? "" : ", ") + num(x);
    first = false;
  }
  return out + "]";
}

std::string colors(const std::vector<SFColor> &v) {
  std::string out = "[";
  for (std::size_t i = 0; i < v.size(); ++i)
    out += (i ? ", " : "") + arr(v[i].r, v[i].g, v[i].b);
  return out + "]";
}

std::string floats(const std::vector<float> &v) {
  std::string out = "[";
  for (std::size_t i = 0; i < v.size(); ++i) out += (i ? ", " : "") + num(v[i]);
  return out + "]";
}

SFVec3f transformPoint(const x3d::runtime::Mat4 &m, const SFVec3f &p) {
  return {m.m[0] * p.x + m.m[4] * p.y + m.m[8] * p.z + m.m[12],
          m.m[1] * p.x + m.m[5] * p.y + m.m[9] * p.z + m.m[13],
          m.m[2] * p.x + m.m[6] * p.y + m.m[10] * p.z + m.m[14]};
}

struct Bounds {
  SFVec3f lo{0, 0, 0}, hi{0, 0, 0};
  bool any = false;
  void add(const SFVec3f &p) {
    if (!any) {
      lo = hi = p;
      any = true;
      return;
    }
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
};

const char *topologyName(extract::Topology t) {
  switch (t) {
  case extract::Topology::Triangles: return "TRIANGLES";
  case extract::Topology::Lines: return "LINES";
  case extract::Topology::Points: return "POINTS";
  }
  return "";
}

const char *particleTypeName(extract::ParticleGeometry t) {
  switch (t) {
  case extract::ParticleGeometry::Line: return "LINE";
  case extract::ParticleGeometry::Point: return "POINT";
  case extract::ParticleGeometry::Quad: return "QUAD";
  case extract::ParticleGeometry::Sprite: return "SPRITE";
  case extract::ParticleGeometry::Triangle: return "TRIANGLE";
  case extract::ParticleGeometry::Geometry: return "GEOMETRY";
  }
  return "";
}

// Nine significant digits read back as the same float, for mesh streams.
std::string full(double v) {
  if (!std::isfinite(v)) return "null";
  char buf[40];
  std::snprintf(buf, sizeof buf, "%.9g", v);
  return std::string(buf) == "-0" ? "0" : buf;
}

std::string nums(std::initializer_list<double> xs) {
  std::string out = "[";
  for (double x : xs) out += (out.size() > 1 ? ", " : "") + full(x);
  return out + "]";
}

template <class Seq, class Fn> std::string flat(const Seq &seq, Fn each) {
  std::string out = "[";
  bool first = true;
  for (const auto &v : seq)
    for (double x : each(v)) {
      out += (first ? "" : ", ") + full(x);
      first = false;
    }
  return out + "]";
}

const char *slotName(extract::TextureRef::Slot s) {
  using S = extract::TextureRef::Slot;
  switch (s) {
  case S::BaseColor: return "BASECOLOR";
  case S::Normal: return "NORMAL";
  case S::Emissive: return "EMISSIVE";
  case S::Occlusion: return "OCCLUSION";
  case S::MetallicRoughness: return "METALLICROUGHNESS";
  case S::Specular: return "SPECULAR";
  case S::Diffuse: return "DIFFUSE";
  case S::Shininess: return "SHININESS";
  case S::Ambient: return "AMBIENT";
  }
  return "";
}

const char *sourceName(extract::TextureRef::Source s) {
  using S = extract::TextureRef::Source;
  switch (s) {
  case S::Url: return "URL";
  case S::Inline: return "INLINE";
  case S::Movie: return "MOVIE";
  case S::Multi: return "MULTI";
  case S::Cube: return "CUBE";
  case S::Buffer: return "BUFFER";
  case S::Tex3D: return "TEX3D";
  case S::Rendered: return "RENDERED";
  }
  return "";
}

// §18.4.8 Table 18.6 mode names.
const char *genModeName(extract::TexCoordGenMode m) {
  using M = extract::TexCoordGenMode;
  switch (m) {
  case M::Sphere: return "SPHERE";
  case M::CameraSpaceNormal: return "CAMERASPACENORMAL";
  case M::CameraSpacePosition: return "CAMERASPACEPOSITION";
  case M::CameraSpaceReflectionVector: return "CAMERASPACEREFLECTIONVECTOR";
  case M::SphereLocal: return "SPHERE-LOCAL";
  case M::Coord: return "COORD";
  case M::CoordEye: return "COORD-EYE";
  case M::Noise: return "NOISE";
  case M::NoiseEye: return "NOISE-EYE";
  case M::SphereReflect: return "SPHERE-REFLECT";
  case M::SphereReflectLocal: return "SPHERE-REFLECT-LOCAL";
  }
  return "";
}

std::string textureJson(const extract::TextureRef &t) {
  std::string out = "{\"slot\": " + jstr(slotName(t.slot));
  out += ", \"source\": " + jstr(sourceName(t.source));
  out += ", \"channel\": " + std::to_string(t.channel);
  out += ", \"mapping\": " + jstr(t.texCoordMapping);
  out += std::string(", \"repeatS\": ") + (t.repeatS ? "true" : "false");
  out += std::string(", \"repeatT\": ") + (t.repeatT ? "true" : "false");
  out += std::string(", \"repeatR\": ") + (t.repeatR ? "true" : "false");
  if (t.multiStage)
    out += ", \"multi\": {\"mode\": " + jstr(t.multiMode) + ", \"source\": " +
           jstr(t.multiSource) + ", \"function\": " + jstr(t.multiFunction) +
           ", \"color\": " + nums({t.multiColor.r, t.multiColor.g, t.multiColor.b}) +
           ", \"alpha\": " + full(t.multiAlpha) + "}";
  if (t.hasTexCoordGen)
    out += ", \"generator\": {\"mode\": " + jstr(genModeName(t.texCoordGen.mode)) +
           ", \"parameter\": " +
           flat(t.texCoordGen.parameter, [](float f) { return std::vector<double>{f}; }) + "}";
  const auto &g = t.generatedTransform;
  out += ", \"generatedTransform\": {\"center\": " + nums({g.centerS, g.centerT}) +
         ", \"rotation\": " + full(g.rotation) + ", \"scale\": " +
         nums({g.scaleS, g.scaleT}) + ", \"translation\": " +
         nums({g.translationS, g.translationT});
  if (g.hasMatrix)
    out += ", \"matrix\": " + flat(g.matrix, [](float f) { return std::vector<double>{f}; });
  out += "}, \"matrix3d\": " + flat(t.texture3DMatrix.matrix, [](const auto &row) {
           return std::vector<double>(std::begin(row), std::end(row));
         });
  if (!t.multiStages.empty()) {
    out += ", \"stages\": [";
    for (std::size_t i = 0; i < t.multiStages.size(); ++i)
      out += (i ? ", " : "") + textureJson(t.multiStages[i]);
    out += "]";
  }
  return out + "}";
}

// The name a scene author gives a placement: the DEF nearest the leaf of its
// path, where an unnamed Shape counts its geometry's DEF. A repeat (a USE'd subtree) gets "@2", "@3", ... in item order.
using InlineDefs = std::map<const x3d::nodes::X3DNode *, std::string>;

// DEF names inside the scenes that Inline nodes loaded. They are scoped to the
// Inline, so the main scene's DEF table does not hold them.
InlineDefs inlineDefNames(const x3d::runtime::Scene &scene) {
  InlineDefs out;
  for (const auto &entry : scene.expandedInlineScenes) {
    if (!entry.second) continue;
    std::vector<std::string> names;
    for (const auto &def : entry.second->defs) names.push_back(def.first);
    std::sort(names.begin(), names.end());
    for (const auto &name : names)
      if (const auto &node = entry.second->defs.at(name)) out.emplace(node.get(), name);
  }
  return out;
}

std::string placementName(const extract::PathKey &path,
                          const x3d::sim::FieldTracer &tracer,
                          const std::set<std::string> &defs,
                          const InlineDefs &inlineDefs) {
  for (auto it = path.rbegin(); it != path.rend(); ++it) {
    const std::string name = tracer.nameOf(*it);
    if (defs.count(name)) return name;
    if (auto found = inlineDefs.find(*it); found != inlineDefs.end()) return found->second;
    if (it != path.rbegin()) continue;
    // An unnamed Shape takes the DEF of its geometry before an ancestor's.
    if (const auto *shape = dynamic_cast<const x3d::nodes::Shape *>(*it)) {
      const std::string geom = tracer.nameOf(shape->getGeometry().get());
      if (defs.count(geom)) return geom;
    }
  }
  if (path.empty()) return "?";
  const std::string name = tracer.nameOf(path.back());
  return name.empty() ? path.back()->nodeTypeName() : name;
}

} // namespace

// Every live item's full streams, for spec models of extracted geometry.
std::string meshJson(runtime::RuntimeSession &session,
                     const std::set<extract::RenderItemId> &live,
                     const x3d::sim::FieldTracer &tracer,
                     const std::set<std::string> &defs) {
  const auto &ex = session.extractor();
  const InlineDefs inlineDefs = inlineDefNames(session.document().scene);
  std::string out = "{";
  std::map<std::string, int> used;
  bool first = true;
  const auto v2 = [](const SFVec2f &v) { return std::vector<double>{v.x, v.y}; };
  const auto v3 = [](const SFVec3f &v) { return std::vector<double>{v.x, v.y, v.z}; };
  const auto v4 = [](const SFVec4f &v) { return std::vector<double>{v.x, v.y, v.z, v.w}; };
  const auto rgba = [](const SFColorRGBA &c) { return std::vector<double>{c.r, c.g, c.b, c.a}; };
  const auto one = [](float f) { return std::vector<double>{f}; };
  const auto index = [](std::uint32_t i) { return std::vector<double>{double(i)}; };
  for (extract::RenderItemId id : live) {
    const auto &item = ex.item(id);
    std::string name = placementName(item.path, tracer, defs, inlineDefs);
    if (const int n = ++used[name]; n > 1) name += "@" + std::to_string(n);
    out += (first ? "" : ", ") + jstr(name) + ": {";
    first = false;
    out += "\"world\": " + flat(item.worldTransform.m, one);
    if (item.geometry_ext.is_packed()) {
      out += ", \"packed\": true}";
      continue;
    }
    const auto &mesh = *item.mesh;
    out += ", \"topology\": " + jstr(topologyName(mesh.topology));
    out += std::string(", \"solid\": ") + (mesh.solid ? "true" : "false");
    out += std::string(", \"ccw\": ") + (mesh.ccw ? "true" : "false");
    out += std::string(", \"glyph\": ") + (mesh.isGlyphMesh ? "true" : "false");
    out += std::string(", \"dropped\": ") + (mesh.droppedForSize ? "true" : "false");
    out += ", \"positions\": " + flat(mesh.positions, v3);
    out += ", \"indices\": " + flat(mesh.indices, index);
    out += ", \"normals\": " + (mesh.hasNormals ? flat(mesh.normals, v3) : std::string("null"));
    out += ", \"colors\": " + (mesh.hasColors ? flat(mesh.colors, rgba) : std::string("null"));
    out += ", \"tangents\": " + (mesh.hasTangents ? flat(mesh.tangents, v4) : std::string("null"));
    out += ", \"texcoords\": " + flat(mesh.texcoords, v2);
    out += ", \"texcoordSets\": [";
    for (std::size_t i = 0; i < mesh.texcoordSets.size(); ++i)
      out += (i ? ", " : "") + flat(mesh.texcoordSets[i], v2);
    out += "], \"texcoords3\": " + flat(mesh.texcoords3, v3);
    out += ", \"fogDepths\": " + flat(mesh.fogDepths, one);
    out += ", \"attributes\": [";
    for (std::size_t i = 0; i < mesh.vertexAttributes.size(); ++i) {
      const auto &a = mesh.vertexAttributes[i];
      out += std::string(i ? ", " : "") + "{\"name\": " + jstr(a.name) +
             ", \"components\": " + std::to_string(a.components) +
             ", \"values\": " + flat(a.values, one) + "}";
    }
    out += "]";
    if (item.particles) {
      if (const auto *frame = ex.particleFrame(id)) {
        out += ", \"particles\": {\"ages\": " + flat(frame->ages, one);
        out += ", \"lifetimes\": " + flat(frame->lifetimes, one);
        out += ", \"positions\": " + flat(frame->positions, v3);
        out += ", \"velocities\": " + flat(frame->velocities, v3);
        out += ", \"colors\": " + flat(frame->colors, rgba) + "}";
      }
    }
    out += ", \"textures\": [";
    for (std::size_t i = 0; i < item.material.textures.size(); ++i)
      out += (i ? ", " : "") + textureJson(item.material.textures[i]);
    out += "]}";
  }
  return out + "}";
}

std::string feedJson(runtime::RuntimeSession &session,
                     const std::set<extract::RenderItemId> &live,
                     const x3d::sim::FieldTracer &tracer,
                     const std::set<std::string> &defs) {
  const auto &ex = session.extractor();
  const InlineDefs inlineDefs = inlineDefNames(session.document().scene);
  std::string out = "{\"items\": {";
  std::map<std::string, int> used;
  bool first = true;
  for (extract::RenderItemId id : live) {
    const auto &item = ex.item(id);
    std::string name = placementName(item.path, tracer, defs, inlineDefs);
    if (const int n = ++used[name]; n > 1) name += "@" + std::to_string(n);
    out += (first ? "" : ", ") + jstr(name) + ": {";
    first = false;

    const auto &w = item.worldTransform;
    out += "\"origin\": " + arr(w.m[12], w.m[13], w.m[14]);
    out += ", \"world\": [";
    for (int i = 0; i < 16; ++i) out += (i ? ", " : "") + num(w.m[i]);
    out += "]";
    out += ", \"layer\": " + std::to_string(item.layer);

    if (item.geometry_ext.is_packed()) {
      out += ", \"packed\": true";
    } else {
      const auto &mesh = *item.mesh;
      Bounds local, world;
      for (const auto &p : mesh.positions) {
        local.add(p);
        world.add(transformPoint(w, p));
      }
      out += ", \"topology\": " + jstr(topologyName(mesh.topology));
      out += ", \"vertices\": " + std::to_string(mesh.positions.size());
      out += ", \"indices\": " + std::to_string(mesh.indices.size());
      out += std::string(", \"hasNormals\": ") + (mesh.hasNormals ? "true" : "false");
      out += std::string(", \"hasColors\": ") + (mesh.hasColors ? "true" : "false");
      out += ", \"texcoords\": " + std::to_string(mesh.texcoords.size());
      out += ", \"texcoordSets\": " +
             std::to_string(mesh.texcoordSets.empty() ? (mesh.texcoords.empty() ? 0 : 1)
                                                      : mesh.texcoordSets.size());
      out += std::string(", \"solid\": ") + (mesh.solid ? "true" : "false");
      out += std::string(", \"ccw\": ") + (mesh.ccw ? "true" : "false");
      if (local.any) {
        out += ", \"boundsMin\": " + arr(local.lo.x, local.lo.y, local.lo.z);
        out += ", \"boundsMax\": " + arr(local.hi.x, local.hi.y, local.hi.z);
        out += ", \"worldMin\": " + arr(world.lo.x, world.lo.y, world.lo.z);
        out += ", \"worldMax\": " + arr(world.hi.x, world.hi.y, world.hi.z);
      }
    }

    const auto &mat = item.material;
    const char *model = mat.model == extract::MaterialModel::Phong      ? "PHONG"
                        : mat.model == extract::MaterialModel::Physical ? "PHYSICAL"
                                                                        : "UNLIT";
    out += ", \"material\": {\"model\": " + jstr(model);
    out += ", \"emissive\": " + arr(mat.emissive.r, mat.emissive.g, mat.emissive.b);
    out += ", \"transparency\": " + num(mat.transparency);
    out += ", \"diffuse\": " +
           arr(mat.phong.diffuse.r, mat.phong.diffuse.g, mat.phong.diffuse.b);
    out += ", \"specular\": " +
           arr(mat.phong.specular.r, mat.phong.specular.g, mat.phong.specular.b);
    out += ", \"ambientIntensity\": " + num(mat.phong.ambientIntensity);
    out += ", \"shininess\": " + num(mat.phong.shininess);
    out += ", \"baseColor\": " + arr(mat.physical.baseColor.r, mat.physical.baseColor.g,
                                     mat.physical.baseColor.b);
    out += ", \"metallic\": " + num(mat.physical.metallic);
    out += ", \"roughness\": " + num(mat.physical.roughness);
    out += ", \"textures\": " + std::to_string(mat.textures.size());
    out += "}";

    out += ", \"lights\": " + std::to_string(item.lights.size());
    out += std::string(", \"castShadow\": ") + (item.castShadow ? "true" : "false");
    out += std::string(", \"shader\": ") + (item.shaderProgram ? "true" : "false");
    out += std::string(", \"volume\": ") + (item.volume ? "true" : "false");

    if (item.particles) {
      out += ", \"particles\": {\"type\": " + jstr(particleTypeName(item.particles->type));
      if (const auto *frame = ex.particleFrame(id)) {
        Bounds b;
        float maxAge = 0, maxSpeed = 0;
        for (std::size_t i = 0; i < frame->size(); ++i) {
          b.add(frame->positions[i]);
          maxAge = std::max(maxAge, frame->ages[i]);
          const auto &v = frame->velocities[i];
          maxSpeed = std::max(maxSpeed, std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z));
        }
        out += ", \"count\": " + std::to_string(frame->size());
        out += ", \"maxAge\": " + num(maxAge);
        out += ", \"maxSpeed\": " + num(maxSpeed);
        if (b.any) {
          out += ", \"boundsMin\": " + arr(b.lo.x, b.lo.y, b.lo.z);
          out += ", \"boundsMax\": " + arr(b.hi.x, b.hi.y, b.hi.z);
        }
      }
      out += "}";
    }
    out += "}";
  }
  out += "}";

  out += ", \"lights\": [";
  const auto lights = ex.lights();
  for (std::size_t i = 0; i < lights.size(); ++i) {
    const auto &l = lights[i];
    const char *type = l.type == extract::LightDesc::Type::Directional ? "DIRECTIONAL"
                       : l.type == extract::LightDesc::Type::Point     ? "POINT"
                                                                       : "SPOT";
    out += std::string(i ? ", " : "") + "{\"node\": " + jstr(tracer.nameOf(l.node));
    out += ", \"type\": " + jstr(type);
    out += ", \"color\": " + arr(l.color.r, l.color.g, l.color.b);
    out += ", \"intensity\": " + num(l.intensity);
    out += ", \"ambientIntensity\": " + num(l.ambientIntensity);
    out += ", \"direction\": " +
           arr(l.worldDirection.x, l.worldDirection.y, l.worldDirection.z);
    out += ", \"location\": " +
           arr(l.worldLocation.x, l.worldLocation.y, l.worldLocation.z);
    out += ", \"attenuation\": " + arr(l.attenuation.x, l.attenuation.y, l.attenuation.z);
    out += ", \"radius\": " + num(l.radius);
    out += ", \"beamWidth\": " + num(l.beamWidth);
    out += ", \"cutOffAngle\": " + num(l.cutOffAngle);
    out += std::string(", \"global\": ") + (l.global ? "true" : "false");
    out += std::string(", \"shadows\": ") + (l.shadows ? "true" : "false");
    out += "}";
  }
  out += "]";

  const auto cam = ex.camera();
  const auto camWorld = cam.viewMatrix.inverse();
  out += ", \"camera\": {\"position\": " +
         arr(camWorld.m[12], camWorld.m[13], camWorld.m[14]);
  // The view direction is the camera's local -Z axis in world space.
  out += ", \"direction\": " + arr(-camWorld.m[8], -camWorld.m[9], -camWorld.m[10]);
  out += ", \"up\": " + arr(camWorld.m[4], camWorld.m[5], camWorld.m[6]);
  out += ", \"fieldOfView\": " + num(cam.fieldOfView);
  out += ", \"nearPlane\": " + num(cam.nearPlane);
  out += ", \"farPlane\": " + num(cam.farPlane);
  out += std::string(", \"ortho\": ") + (cam.ortho ? "true" : "false");
  out += ", \"orthoFieldOfView\": " + floats(cam.orthoFieldOfView);
  out += "}";

  const auto bg = ex.background();
  out += ", \"background\": {\"node\": " + jstr(tracer.nameOf(bg.node));
  out += ", \"skyColor\": " + colors(bg.skyColor);
  out += ", \"skyAngle\": " + floats(bg.skyAngle);
  out += ", \"groundColor\": " + colors(bg.groundColor);
  out += ", \"groundAngle\": " + floats(bg.groundAngle);
  out += ", \"transparency\": " + num(bg.transparency);
  out += std::string(", \"panorama\": ") + (bg.hasPanorama() ? "true" : "false");
  out += "}";

  const auto fog = ex.fog();
  out += ", \"fog\": {\"color\": " + arr(fog.color.r, fog.color.g, fog.color.b);
  out += ", \"type\": " +
         jstr(fog.fogType == extract::FogDesc::Type::Linear ? "LINEAR" : "EXPONENTIAL");
  out += ", \"visibilityRange\": " + num(fog.visibilityRange);
  out += "}";

  out += ", \"layers\": " + std::to_string(ex.layers().size());
  return out + "}";
}

} // namespace x3d::scene_run::detail
