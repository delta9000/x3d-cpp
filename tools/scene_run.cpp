// Run one scene under a timed input scenario and print what a host observes:
// every cascade delivery, the watched fields that changed each tick, the
// render delta each tick, and render-feed snapshots at requested times.
// scripts/scene_suite.py writes the scenario and checks the result.
//
// `x3d run` and x3d_scene_run. kUsage below gives the command line and the
// scenario grammar. Batch input is one path pair per line. Double-quote paths
// containing spaces, and escape double quotes and backslashes within quoted
// paths with a backslash. Each output line is JSON with either a "result" or a
// "status" and "error".
#include "x3d/sdk.hpp"
#include "x3d/nodes/Shape.hpp"

#include "BuiltinDspBackend.hpp"
#include "FieldValueIO.hpp"
#include "NavigationSystem.hpp"
#include "SoundSystem.hpp"
#include "WavDecoder.hpp"
#include "sim_runtime.hpp"
#include "sim_tracer.hpp"
#include "scene_run.hpp"
#ifdef X3D_SCENE_RUN_HAVE_SCRIPT_HOST
#include "x3drc/script_host.hpp"
#endif

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iomanip>
#include <initializer_list>
#include <iostream>
#include <iterator>
#include <optional>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace sdk = x3d::sdk;
using namespace x3d::core;
using x3d::nodes::X3DNode;
namespace extract = x3d::runtime::extract;

namespace {

struct Action {
  double t = 0;
  std::vector<std::string> words; // verb and arguments
  std::string rest;               // text after "send Node.field "
  int line = 0;
};

struct Scenario {
  double fps = 30;
  long ticks = 61;
  double t0 = 0;
  bool frozen = false;
  bool navigation = false;
  bool audio = false;
  std::optional<std::size_t> audioVoices;
  std::vector<std::string> watch;
  std::vector<Action> actions;
};

struct ScenarioError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

[[noreturn]] void scenarioError(int line, const std::string &what) {
  throw ScenarioError("error: scenario line " + std::to_string(line) + ": " + what);
}

Scenario readScenario(const std::string &path) {
  std::ifstream in(path);
  if (!in) throw ScenarioError("error: cannot read scenario: " + path);
  Scenario sc;
  std::string text;
  for (int line = 1; std::getline(in, text); ++line) {
    std::istringstream ls(text);
    std::string verb;
    if (!(ls >> verb) || verb[0] == '#') continue;
    try {
      if (verb == "fps") {
        ls >> sc.fps;
        // 1/fps must be finite too: a subnormal fps makes every tick time inf.
        if (!ls || !(sc.fps > 0) || !std::isfinite(1.0 / sc.fps))
          scenarioError(line, "fps must be a finite number > 0");
      } else if (verb == "ticks") {
        ls >> sc.ticks;
        if (!ls || sc.ticks < 0) scenarioError(line, "ticks must be >= 0");
      } else if (verb == "t0") {
        ls >> sc.t0;
        if (!ls || !std::isfinite(sc.t0)) scenarioError(line, "t0 must be a finite number");
      } else if (verb == "frozen") {
        sc.frozen = true;
      } else if (verb == "navigation") {
        sc.navigation = true;
      } else if (verb == "audio") {
        sc.audio = true;
        std::string limit;
        if (ls >> limit) {
          std::size_t parsed = 0;
          const long long count = std::stoll(limit, &parsed);
          if (parsed != limit.size() || count < 0)
            scenarioError(line, "audio voice limit must be a nonnegative integer");
          sc.audioVoices = static_cast<std::size_t>(count);
        }
      } else if (verb == "watch") {
        std::string spec;
        ls >> spec;
        if (spec.find('.') == std::string::npos)
          scenarioError(line, "watch needs Node.field");
        sc.watch.push_back(spec);
      } else if (verb == "at") {
        Action a;
        a.line = line;
        ls >> a.t;
        if (!ls || !std::isfinite(a.t)) scenarioError(line, "at needs a finite time");
        std::string word;
        while (ls >> word) {
          a.words.push_back(word);
          if (a.words.size() == 2 && a.words[0] == "send") {
            std::getline(ls, a.rest);
            const auto first = a.rest.find_first_not_of(" \t");
            a.rest = first == std::string::npos ? "" : a.rest.substr(first);
            break;
          }
        }
        if (a.words.empty()) scenarioError(line, "at needs an action");
        sc.actions.push_back(std::move(a));
      } else {
        scenarioError(line, "unknown directive '" + verb + "'");
      }
    } catch (const ScenarioError &) {
      throw;
    } catch (const std::exception &e) {
      scenarioError(line, e.what());
    }
  }
  // Every tick time t0 + k/fps must be finite, so the trace stays valid JSON.
  const double last = sc.t0 + static_cast<double>(sc.ticks > 0 ? sc.ticks - 1 : 0) / sc.fps;
  if (!std::isfinite(last))
    throw ScenarioError("error: scenario: the last tick time is not finite");
  std::stable_sort(sc.actions.begin(), sc.actions.end(),
                   [](const Action &a, const Action &b) { return a.t < b.t; });
  return sc;
}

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

// Every live item's full streams, for spec models of extracted geometry.
std::string meshJson(sdk::RuntimeSession &session,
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

std::string feedJson(sdk::RuntimeSession &session,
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

bool onOff(const Action &a, std::size_t index) {
  if (a.words.size() <= index) scenarioError(a.line, "missing down|up");
  if (a.words[index] == "down" || a.words[index] == "1") return true;
  if (a.words[index] == "up" || a.words[index] == "0") return false;
  scenarioError(a.line, "expected down|up, got '" + a.words[index] + "'");
}

std::vector<float> numbers(const Action &a, std::size_t count) {
  if (a.words.size() != count + 1)
    scenarioError(a.line, a.words[0] + " needs " + std::to_string(count) + " numbers");
  std::vector<float> out;
  for (std::size_t i = 1; i <= count; ++i) {
    float v = 0;
    try {
      v = std::stof(a.words[i]);
    } catch (const std::exception &) {
      scenarioError(a.line, "not a number: '" + a.words[i] + "'");
    }
    if (!std::isfinite(v)) scenarioError(a.line, "not a finite number: '" + a.words[i] + "'");
    out.push_back(v);
  }
  return out;
}

int runScene(const std::string &scenePath, const std::string &scenarioPath,
             std::string &out, std::ostream &errors) {
  const Scenario sc = readScenario(scenarioPath);

  std::shared_ptr<x3d::runtime::SoundSystem> sound;
  std::unique_ptr<sdk::RuntimeSession> session;
  std::size_t scripts = 0;
  bool scriptEngine = false, physics = false;
  try {
    sdk::SessionOptions options;
    options.interaction.pointingSensors = true;
    options.interaction.anchors = true;
    options.interaction.navigation = sc.navigation;
    // Deferred Inline loads and LoadSensor read local files beside the scene.
    {
      const auto slash = scenePath.find_last_of('/');
      options.baseUrl = slash == std::string::npos ? "." : scenePath.substr(0, slash);
      options.inlineResolver = x3d::codec::localFileInlineResolver;
      options.assetResolver = x3d::runtime::io::file::makeFileResolver(options.baseUrl);
    }
#ifdef X3D_HAVE_PHYSICS
    options.physics.backend = std::make_shared<x3d::runtime::JoltBackend>();
#endif
#ifdef X3D_SIM_HAVE_SCRIPT
#ifdef X3D_SCENE_RUN_HAVE_SCRIPT_HOST
    // X3D_SCENE_RUN_SCRIPT_HOST="node .../node_host.js" runs the Scripts in
    // that ECMAScript host over the X3DRC wire instead of Duktape (the V8
    // parity runs of the scene suite and the spec models).
    if (const char *host = std::getenv("X3D_SCENE_RUN_SCRIPT_HOST"); host && *host) {
      x3d::x3drc::ScriptHostOptions o;
      o.language = "ecmascript";
      std::istringstream words(host);
      for (std::string w; words >> w;) o.command.push_back(w);
      o.log = [](const std::string &line) { std::cerr << "note: script host: " << line << "\n"; };
      options.scripts.engines.push_back(std::make_shared<x3d::x3drc::ProxyScriptEngine>(std::move(o)));
    } else
#endif
    options.scripts.engines.push_back(
        std::make_shared<x3d::runtime::EcmaScriptBackend>());
    options.scripts.browserName = "x3d-scene-run";
    options.scripts.browserVersion = "4.0";
    options.scripts.resolver = x3d::runtime::io::file::makeFileResolver();
    options.scripts.sceneFactory = x3d::codec::makeStringSceneFactory();
#endif
    if (sc.audio) {
      sound = std::make_shared<x3d::runtime::SoundSystem>(
          std::make_shared<x3d::runtime::BuiltinDspBackend>());
      sound->setAssetResolver(options.assetResolver);
      sound->setAudioDecoder(x3d::runtime::io::wav::makeWavDecoder());
      if (sc.audioVoices) sound->setMaxVoices(*sc.audioVoices);
      options.systems.push_back(sound);
    }
    session = sdk::RuntimeSession::create(x3d::codec::parseFile(scenePath),
                                          std::move(options));
#ifdef X3D_SIM_HAVE_SCRIPT
    scriptEngine = true;
    sdk::forEachNode(session->scene(), [&](x3d::nodes::X3DNode *n) {
      if (dynamic_cast<const x3d::nodes::Script *>(n))
        ++scripts;
    });
#endif
#ifdef X3D_HAVE_PHYSICS
    physics = true;
#endif
  } catch (const std::exception &e) {
    errors << "error: cannot load '" << scenePath << "': " << e.what() << "\n";
    return 2;
  }

  auto &ctx = session->context();
  const auto &scene = session->document().scene;
  std::set<std::string> defs;
  for (const auto &[name, node] : scene.defs)
    if (node) defs.insert(name);

  x3d::sim::FieldTracer tracer(scene, sc.watch, &ctx.authorFields());
  tracer.traceNodeFields(true);
  for (const auto &spec : sc.watch) {
    const std::string node = spec.substr(0, spec.find('.'));
    if (!tracer.nodeNamed(node)) {
      errors << "error: watch names no node: " << spec << "\n";
      return 1;
    }
  }

  // Every admitted delivery this tick, in order: "Node.field" and its value.
  std::vector<std::pair<std::string, std::string>> events;
  // Events whose payload formats as nothing (an enumeration posted as its C++
  // type). Each takes the value the field changed to in the tick, if it did.
  std::set<std::string> unformatted;
  // A system that re-posts an output during the tick's quiescence loop is one
  // event; a second arrival at an inputOnly field (fan-in) is a second event.
  ctx.addDeliveryTap([&](const x3d::runtime::FieldAddress &addr, const std::any &value,
                         bool first) {
    if (!addr.node) return;
    std::string name = tracer.nameOf(addr.node);
    if (name.empty()) name = addr.node->nodeTypeName() + "#?";
    std::string text;
    bool inputOnly = false;
    for (const auto &info : x3d::runtime::effectiveFields(*addr.node, ctx.authorFields()))
      if (info.x3dName == addr.field) {
        inputOnly = info.access == AccessType::InputOnly;
        if (const auto *token = std::any_cast<std::string>(&value)) {
          text = *token;
        } else {
          try {
            text = x3d::codec::formatValue(info.type, value);
          } catch (const std::exception &) {
          }
        }
        if (text.empty()) unformatted.insert(name + "." + addr.field);
        else unformatted.erase(name + "." + addr.field);
        break;
      }
    const std::string key = name + "." + addr.field;
    if (first || inputOnly) {
      events.emplace_back(key, std::move(text));
    } else {
      // A re-post in the same timestamp stays one event; its value is the last.
      for (auto it = events.rbegin(); it != events.rend(); ++it)
        if (it->first == key) {
          it->second = std::move(text);
          break;
        }
    }
  });

  auto apply = [&](const Action &a) {
    const std::string &verb = a.words[0];
    if (verb == "viewer") {
      const auto v = numbers(a, 7);
      ctx.setHeadPose({v[0], v[1], v[2]}, SFRotation{v[3], v[4], v[5], v[6]});
    } else if (verb == "pointer") {
      const auto v = numbers(a, 6);
      ctx.setPointerPresent(true);
      ctx.setPointer(x3d::runtime::Ray{{v[0], v[1], v[2]}, {v[3], v[4], v[5]}});
    } else if (verb == "pointer-away") {
      ctx.setPointerPresent(false);
    } else if (verb == "button") {
      ctx.setPointerButton(onOff(a, 1));
    } else if (verb == "key-char") {
      if (a.words.size() != 3) scenarioError(a.line, "key-char needs C down|up");
      ctx.pushKeyCharacter(a.words[1] == "SPACE" ? " " : a.words[1], onOff(a, 2));
    } else if (verb == "key-action") {
      if (a.words.size() != 3) scenarioError(a.line, "key-action needs N down|up");
      ctx.pushActionKey(std::stoi(a.words[1]), onOff(a, 2));
    } else if (verb == "key-modifier") {
      if (a.words.size() != 3) scenarioError(a.line, "key-modifier needs N down|up");
      ctx.pushModifierKey(std::stoi(a.words[1]), onOff(a, 2));
    } else if (verb == "key-enter") {
      ctx.pushStringTerminator();
    } else if (verb == "key-delete") {
      ctx.pushStringDeletion();
    } else if (verb == "nav-key" || verb == "nav-move") {
      if (!session->navigation()) scenarioError(a.line, verb + " needs the navigation directive");
      if (verb == "nav-key") {
        if (a.words.size() != 3) scenarioError(a.line, "nav-key needs N down|up");
        ctx.setKey(std::stoi(a.words[1]), onOff(a, 2));
      } else {
        const auto v = numbers(a, 3);
        session->navigation()->setMove(static_cast<float>(v[0]), static_cast<float>(v[1]),
                                       static_cast<float>(v[2]));
      }
    } else if (verb == "send") {
      const std::string &spec = a.words.size() > 1 ? a.words[1] : std::string();
      const auto dot = spec.find('.');
      if (dot == std::string::npos) scenarioError(a.line, "send needs Node.field VALUE");
      auto *node = const_cast<X3DNode *>(tracer.nodeNamed(spec.substr(0, dot)));
      if (!node) scenarioError(a.line, "send names no node: " + spec);
      std::string field = spec.substr(dot + 1);
      const X3DFieldType *type = nullptr;
      const auto fields = x3d::runtime::effectiveFields(*node, ctx.authorFields());
      // The declared name, or an inputOutput field's set_ / _changed alias
      // (§4.4.2.2). An initializeOnly field takes no event.
      field = x3d::runtime::resolveFieldAlias(fields, field);
      for (const auto &info : fields) {
        if (info.x3dName != field) continue;
        if (info.access == AccessType::InitializeOnly)
          scenarioError(a.line, "send to an initializeOnly field: " + spec);
        type = &info.type;
        break;
      }
      if (!type) scenarioError(a.line, "send names no field: " + spec);
      // An enumerated field takes its token string.
      std::any value;
      if (*type == X3DFieldType::SFEnum || *type == X3DFieldType::MFEnum) {
        value = x3d::codec::stripEnumQuotes(a.rest);
      } else if (*type == X3DFieldType::SFNode || *type == X3DFieldType::MFNode) {
        // A node value is written as DEF names; NULL is the empty SFNode.
        std::vector<std::shared_ptr<X3DNode>> nodes;
        std::istringstream names(a.rest);
        for (std::string name; names >> name;) {
          if (name == "NULL") continue;
          const auto def = scene.defs.find(name);
          if (def == scene.defs.end() || !def->second)
            scenarioError(a.line, "send names no DEF: " + name);
          nodes.push_back(def->second);
        }
        if (*type == X3DFieldType::MFNode) {
          value = std::move(nodes);
        } else {
          if (nodes.size() > 1) scenarioError(a.line, "an SFNode takes one DEF name: " + spec);
          value = nodes.empty() ? std::shared_ptr<X3DNode>() : nodes.front();
        }
      } else {
        value = x3d::codec::parseValue(*type, a.rest);
      }
      if (ctx.postEvent(node, field, std::move(value)) != sdk::FieldWriteResult::Ok)
        scenarioError(a.line, "send was refused: " + spec);
    } else if (verb != "feed" && verb != "mesh") {
      scenarioError(a.line, "unknown action '" + verb + "'");
    }
  };

  out = "{\n";
  out += std::string("  \"scriptEngine\": ") + (scriptEngine ? "true" : "false");
  out += ", \"scripts\": " + std::to_string(scripts);
  out += std::string(", \"physics\": ") + (physics ? "true" : "false") + ",\n";
  out += "  \"routes\": {\"bound\": " + std::to_string(session->routes().routesAdded);
  out += ", \"rejected\": " + std::to_string(session->routes().rejected.size()) + "},\n";

  std::string feeds, meshes;
  std::vector<float> audioBlock;
  std::set<extract::RenderItemId> live;
  try {
    tracer.baseline();
    out += "  \"initial\": {";
    {
      bool first = true;
      // An unwatched trace would list every field of every node here.
      if (!sc.watch.empty())
        for (const auto &v : tracer.values()) {
          out += (first ? "" : ", ") + jstr(v.node + "." + v.field) + ": " + jstr(v.value);
          first = false;
        }
    }
    out += "},\n  \"ticks\": [\n";

    std::size_t next = 0;
    const double dt = 1.0 / sc.fps;
    for (long k = 0; k < sc.ticks; ++k) {
      const double rel = static_cast<double>(k) * dt;
      bool wantFeed = false, wantMesh = false;
      for (; next < sc.actions.size() && sc.actions[next].t <= rel + 1e-9; ++next) {
        apply(sc.actions[next]);
        wantFeed = wantFeed || sc.actions[next].words[0] == "feed";
        wantMesh = wantMesh || sc.actions[next].words[0] == "mesh";
      }
      events.clear();
      unformatted.clear();
      session->tick(sc.frozen ? sc.t0 : sc.t0 + rel);
      std::string audioFeed;
      if (sound) {
        for (std::size_t i = 0; i < sound->destinationCount(); ++i) {
          sound->renderStereo(64, 8000, audioBlock, i);
          if (i != 0 || !wantFeed) continue;
          double left = 0, right = 0;
          const auto frames = audioBlock.size() / 2;
          for (std::size_t frame = 0; frame < frames; ++frame) {
            const double l = audioBlock[2 * frame], r = audioBlock[2 * frame + 1];
            left += l * l;
            right += r * r;
          }
          if (frames > 0) {
            left = std::sqrt(left / static_cast<double>(frames));
            right = std::sqrt(right / static_cast<double>(frames));
          }
          audioFeed = ", \"audio\": {\"leftRms\": " + num(left) +
                      ", \"rightRms\": " + num(right) +
                      ", \"rms\": " + num(std::hypot(left, right)) + "}";
        }
        if (wantFeed && audioFeed.empty())
          audioFeed = ", \"audio\": {\"leftRms\": 0, \"rightRms\": 0, \"rms\": 0}";
      }
      const auto delta = session->delta();
      // Removals first: an id can be in both lists of one delta.
      for (auto id : delta.removed) live.erase(id);
      for (auto id : delta.added) live.insert(id);
      const auto trace = tracer.diff(static_cast<int>(k), rel);
      for (auto &event : events)
        if (event.second.empty() && unformatted.count(event.first))
          for (const auto &c : trace.changes)
            if (c.node + "." + c.field == event.first) event.second = c.value;

      char tbuf[32];
      std::snprintf(tbuf, sizeof tbuf, "%.6f", rel);
      out += "    {\"tick\": " + std::to_string(k) + ", \"t\": " + tbuf + ", \"events\": [";
      for (std::size_t i = 0; i < events.size(); ++i)
        out += std::string(i ? ", " : "") + "[" + jstr(events[i].first) + ", " +
               jstr(events[i].second) + "]";
      out += "], \"changes\": [";
      for (std::size_t i = 0; i < trace.changes.size(); ++i) {
        const auto &c = trace.changes[i];
        out += std::string(i ? ", " : "") + "[" + jstr(c.node + "." + c.field) + ", " +
               jstr(c.value) + "]";
      }
      out += "], \"delta\": [" + std::to_string(delta.added.size()) + ", " +
             std::to_string(delta.removed.size()) + ", " +
             std::to_string(delta.updatedTransform.size()) + ", " +
             std::to_string(delta.updatedGeometry.size()) + ", " +
             std::to_string(delta.updatedMaterial.size()) + ", " +
             std::to_string(delta.updatedSkinPose.size()) + "]}";
      out += k + 1 < sc.ticks ? ",\n" : "\n";

      if (wantFeed) {
        auto snapshot = feedJson(*session, live, tracer, defs);
        snapshot.pop_back();
        feeds += std::string(feeds.empty() ? "" : ",\n") + "    {\"tick\": " +
                 std::to_string(k) + ", \"t\": " + tbuf + ", \"feed\": " +
                 snapshot + audioFeed + "}}";
      }
      if (wantMesh) {
        meshes += std::string(meshes.empty() ? "" : ",\n") + "    {\"tick\": " +
                  std::to_string(k) + ", \"t\": " + tbuf + ", \"items\": " +
                  meshJson(*session, live, tracer, defs) + "}";
      }
    }
    if (next < sc.actions.size())
      scenarioError(sc.actions[next].line, "action is after the last tick");
  } catch (const ScenarioError &) {
    throw;
  } catch (const std::exception &e) {
    errors << "error: run failed: " << e.what() << "\n";
    return 2;
  }
  out += "  ],\n  \"feeds\": [\n" + feeds + (feeds.empty() ? "" : "\n") + "  ]";
  // Only a scenario that asks for meshes gets the key.
  if (!meshes.empty()) out += ",\n  \"meshes\": [\n" + meshes + "\n  ]";
  out += "\n}\n";
  return 0;
}

int runRequest(const std::string &scene, const std::string &scenario,
               std::string &result, std::ostream &errors) {
  try {
    return runScene(scene, scenario, result, errors);
  } catch (const ScenarioError &e) {
    errors << e.what() << '\n';
    return 1;
  }
}

int runBatch() {
  for (std::string line; std::getline(std::cin, line);) {
    std::istringstream request(line);
    std::string scene, scenario, extra;
    if (!(request >> std::quoted(scene) >> std::quoted(scenario)) || request >> extra) {
      std::cout << "{\"status\":1,\"error\":\"expected a scene and a scenario path\"}"
                << std::endl;
      continue;
    }
    std::string result;
    std::ostringstream errors;
    const int status = runRequest(scene, scenario, result, errors);
    if (status) {
      std::cout << "{\"status\":" << status << ",\"error\":" << jstr(errors.str())
                << '}' << std::endl;
    } else {
      std::erase(result, '\n');
      std::cout << "{\"result\":" << result << '}' << std::endl;
    }
  }
  return std::cin.bad() ? 1 : 0;
}

const char *const kUsage =
    "usage: x3d run <scene> <scenario>\n"
    "       x3d run --batch\n"
    "\n"
    "  Run a scene under a timed input scenario and print what a host observes,\n"
    "  as JSON: every event the cascade delivers, the watched fields that changed\n"
    "  each tick, and the render delta. --batch reads '<scene> <scenario>' pairs\n"
    "  from stdin and writes one JSON line each.\n"
    "\n"
    "  Scenario lines (blank lines and #-comments are skipped):\n"
    "    fps F                      ticks per second (default 30)\n"
    "    ticks N                    number of ticks (default 61)\n"
    "    t0 T                       time of tick 0 in seconds (default 0)\n"
    "    frozen                     every tick runs at t0 (the clock never advances)\n"
    "    navigation                 install navigation (NavigationInfo.type drives it)\n"
    "    audio [voices]             render PCM and sample stereo RMS in feeds\n"
    "    watch Node.field           trace only these fields (default: every field)\n"
    "    at T viewer x y z ax ay az angle\n"
    "    at T pointer ox oy oz dx dy dz      pointer on this world ray\n"
    "    at T pointer-away                   pointer leaves the view\n"
    "    at T button 0|1\n"
    "    at T key-char C down|up\n"
    "    at T key-action N down|up           ISO/IEC 19775-1 Table 21.2 value\n"
    "    at T key-modifier N down|up         1 shift, 2 control, 3 alt\n"
    "    at T key-enter\n"
    "    at T key-delete\n"
    "    at T send Node.field VALUE          post an event (XML attribute syntax)\n"
    "    at T nav-key N down|up              1 forward, 2 back, 3 left, 4 right\n"
    "    at T nav-move F R U                 held travel, each in [-1, 1]\n"
    "    at T feed                           snapshot the render feed\n"
    "    at T mesh                           dump every item's mesh streams and\n"
    "                                        texture descriptors\n"
    "  T counts from tick 0. An action runs before the first tick at or after T.\n"
    "\n"
    "  Exit codes: 0 ok, 1 usage or scenario error, 2 parse or runtime failure.\n";

} // namespace

int x3d::scene_run::run(const std::vector<std::string> &args) {
  const bool help = std::any_of(args.begin(), args.end(),
                                [](const std::string &a) { return a == "--help" || a == "-h"; });
  if (!help && args.size() == 1 && args[0] == "--batch") return runBatch();
  if (help || args.size() != 2) {
    (help ? std::cout : std::cerr) << kUsage;
    return help ? 0 : 1;
  }
  std::string result;
  const int status = runRequest(args[0], args[1], result, std::cerr);
  if (!status) std::cout << result;
  return status;
}
