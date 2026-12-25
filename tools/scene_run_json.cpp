#include "scene_run_detail.hpp"

#include "InlineRuntimeSystem.hpp"
#include "ProtoNameMaps.hpp"
#include "RuntimeSession.hpp"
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
#include <utility>
#include <variant>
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

const char *yes(bool v) { return v ? "true" : "false"; }

template <class T, std::size_t N>
const char *token(const std::pair<T, const char *> (&names)[N], T value) {
  for (const auto &[key, name] : names)
    if (key == value) return name;
  return "";
}

// §18.4.9 Tables 18.7 to 18.10.
std::string samplerJson(const extract::ExtendedSamplerParams &s) {
  using B = extract::BoundaryMode;
  using G = extract::MagFilter;
  using N = extract::MinFilter;
  using C = extract::TextureCompression;
  static constexpr std::pair<B, const char *> kBoundary[] = {
      {B::Repeat, "REPEAT"}, {B::Clamp, "CLAMP"}, {B::ClampToEdge, "CLAMP_TO_EDGE"},
      {B::ClampToBoundary, "CLAMP_TO_BOUNDARY"}, {B::MirroredRepeat, "MIRRORED_REPEAT"}};
  static constexpr std::pair<G, const char *> kMag[] = {
      {G::Default, "DEFAULT"}, {G::AvgPixel, "AVG_PIXEL"}, {G::NearestPixel, "NEAREST_PIXEL"},
      {G::Fastest, "FASTEST"}, {G::Nicest, "NICEST"}};
  static constexpr std::pair<N, const char *> kMin[] = {
      {N::Default, "DEFAULT"}, {N::AvgPixel, "AVG_PIXEL"},
      {N::AvgPixelAvgMipmap, "AVG_PIXEL_AVG_MIPMAP"},
      {N::AvgPixelNearestMipmap, "AVG_PIXEL_NEAREST_MIPMAP"},
      {N::NearestPixel, "NEAREST_PIXEL"},
      {N::NearestPixelAvgMipmap, "NEAREST_PIXEL_AVG_MIPMAP"},
      {N::NearestPixelNearestMipmap, "NEAREST_PIXEL_NEAREST_MIPMAP"},
      {N::Fastest, "FASTEST"}, {N::Nicest, "NICEST"}};
  static constexpr std::pair<C, const char *> kCompression[] = {
      {C::Default, "DEFAULT"}, {C::Fastest, "FASTEST"}, {C::High, "HIGH"},
      {C::Low, "LOW"}, {C::Medium, "MEDIUM"}, {C::Nicest, "NICEST"}};
  return "{\"boundaryModeS\": " + jstr(token(kBoundary, s.boundaryModeS)) +
         ", \"boundaryModeT\": " + jstr(token(kBoundary, s.boundaryModeT)) +
         ", \"boundaryModeR\": " + jstr(token(kBoundary, s.boundaryModeR)) +
         ", \"magnificationFilter\": " + jstr(token(kMag, s.magnificationFilter)) +
         ", \"minificationFilter\": " + jstr(token(kMin, s.minificationFilter)) +
         ", \"generateMipMaps\": " + yes(s.generateMipmaps) +
         ", \"anisotropicDegree\": " + full(s.anisotropicDegree) +
         ", \"borderColor\": " +
         nums({s.borderColor.r, s.borderColor.g, s.borderColor.b, s.borderColor.a}) +
         ", \"borderWidth\": " + std::to_string(s.borderWidth) +
         ", \"texturePriority\": " + full(s.texturePriority) +
         ", \"textureCompression\": " + jstr(token(kCompression, s.textureCompression)) + "}";
}

std::string strings(const std::vector<std::string> &v) {
  std::string out = "[";
  for (std::size_t i = 0; i < v.size(); ++i) out += (i ? ", " : "") + jstr(v[i]);
  return out + "]";
}

std::string textureJson(const extract::TextureRef &t) {
  std::string out = "{\"slot\": " + jstr(slotName(t.slot));
  out += ", \"source\": " + jstr(sourceName(t.source));
  out += ", \"channel\": " + std::to_string(t.channel);
  out += ", \"mapping\": " + jstr(t.texCoordMapping);
  out += std::string(", \"repeatS\": ") + (t.repeatS ? "true" : "false");
  out += std::string(", \"repeatT\": ") + (t.repeatT ? "true" : "false");
  out += std::string(", \"repeatR\": ") + (t.repeatR ? "true" : "false");
  out += ", \"url\": " + strings(t.url);
  out += ", \"sampler\": " + samplerJson(t.extSampler);
  out += ", \"simpleSampler\": {\"generateMipMaps\": " + std::string(yes(t.sampler.generateMipmaps)) +
         ", \"anisotropicDegree\": " + full(t.sampler.anisotropicDegree) + "}";
  if (t.source == extract::TextureRef::Source::Rendered)
    out += ", \"rendered\": {\"width\": " + std::to_string(t.rendered.width) +
           ", \"height\": " + std::to_string(t.rendered.height) +
           ", \"depthMap\": " + yes(t.rendered.depthMap) + "}";
  if (t.generatedCube.node)
    out += ", \"generatedCube\": {\"update\": " + jstr(t.generatedCube.update) +
           ", \"size\": " + std::to_string(t.generatedCube.size) + "}";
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
  const auto list = [&](const char *key, const std::vector<extract::TextureRef> &refs) {
    if (refs.empty()) return;
    out += std::string(", \"") + key + "\": [";
    for (std::size_t i = 0; i < refs.size(); ++i) out += (i ? ", " : "") + textureJson(refs[i]);
    out += "]";
  };
  list("faces", t.cubeFaces);
  list("slices", t.tex3dSlices);
  if (!t.multiStages.empty()) {
    out += ", \"stages\": [";
    for (std::size_t i = 0; i < t.multiStages.size(); ++i)
      out += (i ? ", " : "") + textureJson(t.multiStages[i]);
    out += "]";
  }
  return out + "}";
}

// Appearance fields a host reads beside the material colours: §12.4.1 to
// §12.4.7. With `changed`, only those that differ from an Appearance without
// them, each with a leading comma.
std::string appearanceJson(const extract::MaterialDesc &m, bool changed) {
  using A = extract::AlphaMode;
  static constexpr std::pair<A, const char *> kAlpha[] = {
      {A::Opaque, "OPAQUE"}, {A::Mask, "MASK"}, {A::Blend, "BLEND"}, {A::Auto, "AUTO"}};
  const extract::MaterialDesc plain;
  std::string out;
  const auto put = [&](bool differs, const char *key, const std::string &value) {
    if (differs || !changed) out += std::string(", \"") + key + "\": " + value;
  };
  put(m.alphaMode != plain.alphaMode, "alphaMode", jstr(token(kAlpha, m.alphaMode)));
  put(m.alphaCutoff != plain.alphaCutoff, "alphaCutoff", full(m.alphaCutoff));
  put(m.normalScale != plain.normalScale, "normalScale", full(m.normalScale));
  const float occlusion = m.model == extract::MaterialModel::Physical
                              ? m.physical.occlusionStrength : m.phong.occlusionStrength;
  put(occlusion != 1.0f, "occlusionStrength", full(occlusion));
  put(!(m.line == plain.line), "line",
      std::string("{\"applied\": ") + yes(m.line.applied) + ", \"linetype\": " +
          std::to_string(m.line.linetype) + ", \"linewidthScaleFactor\": " +
          full(m.line.linewidthScaleFactor) + "}");
  put(!(m.point == plain.point), "point",
      "{\"attenuation\": " +
          nums({m.point.attenuation.x, m.point.attenuation.y, m.point.attenuation.z}) +
          ", \"pointSizeScaleFactor\": " + full(m.point.pointSizeScaleFactor) +
          ", \"pointSizeMinValue\": " + full(m.point.pointSizeMinValue) +
          ", \"pointSizeMaxValue\": " + full(m.point.pointSizeMaxValue) +
          ", \"sprite\": " + yes(m.point.sprite) + "}");
  put(!(m.fill == plain.fill), "fill",
      std::string("{\"filled\": ") + yes(m.fill.filled) + ", \"hatched\": " +
          yes(m.fill.hatched) + ", \"hatchColor\": " +
          nums({m.fill.hatchColor.r, m.fill.hatchColor.g, m.fill.hatchColor.b}) +
          ", \"hatchStyle\": " + std::to_string(m.fill.hatchStyle) + "}");
  if (const auto &a = m.acoustic)
    out += std::string(", \"acoustic\": {\"enabled\": ") + yes(a->enabled) +
           ", \"absorption\": " + full(a->absorption) + ", \"diffuse\": " + full(a->diffuse) +
           ", \"refraction\": " + full(a->refraction) + ", \"specular\": " + full(a->specular) +
           ", \"description\": " + jstr(a->description) + "}";
  return out;
}

const char *modelName(extract::MaterialModel m) {
  return m == extract::MaterialModel::Phong      ? "PHONG"
         : m == extract::MaterialModel::Physical ? "PHYSICAL"
                                                 : "UNLIT";
}

std::string materialJson(const extract::MaterialDesc &m) {
  const auto rgb = [](const SFColor &c) { return nums({c.r, c.g, c.b}); };
  std::string out = "{\"model\": " + jstr(modelName(m.model));
  out += ", \"emissive\": " + rgb(m.emissive) + ", \"transparency\": " + full(m.transparency);
  if (m.model == extract::MaterialModel::Phong)
    out += ", \"diffuse\": " + rgb(m.phong.diffuse) + ", \"specular\": " + rgb(m.phong.specular) +
           ", \"ambientIntensity\": " + full(m.phong.ambientIntensity) +
           ", \"shininess\": " + full(m.phong.shininess);
  if (m.model == extract::MaterialModel::Physical)
    out += ", \"baseColor\": " + rgb(m.physical.baseColor) + ", \"metallic\": " +
           full(m.physical.metallic) + ", \"roughness\": " + full(m.physical.roughness);
  out += appearanceJson(m, false);
  out += ", \"back\": " + (m.backMaterial ? materialJson(*m.backMaterial) : std::string("null"));
  return out + "}";
}

// A shader field's value as numbers, a matrix row by row as authored.
std::string uniformJson(const extract::X3DFieldValue &v) {
  struct Visitor {
    std::string operator()(std::monostate) const { return "null"; }
    std::string operator()(float x) const { return full(x); }
    std::string operator()(int x) const { return std::to_string(x); }
    std::string operator()(bool x) const { return yes(x); }
    std::string operator()(const SFColor &c) const { return nums({c.r, c.g, c.b}); }
    std::string operator()(const SFColorRGBA &c) const { return nums({c.r, c.g, c.b, c.a}); }
    std::string operator()(const SFVec2f &p) const { return nums({p.x, p.y}); }
    std::string operator()(const SFVec3f &p) const { return nums({p.x, p.y, p.z}); }
    std::string operator()(const SFVec4f &p) const { return nums({p.x, p.y, p.z, p.w}); }
    std::string operator()(const SFMatrix3f &m) const {
      return flat(m.matrix, [](const auto &r) { return std::vector<double>(std::begin(r), std::end(r)); });
    }
    std::string operator()(const SFMatrix4f &m) const {
      return flat(m.matrix, [](const auto &r) { return std::vector<double>(std::begin(r), std::end(r)); });
    }
    std::string operator()(const SFString &s) const { return jstr(s); }
  };
  return std::visit(Visitor{}, v.value);
}

std::string programJson(const extract::ShaderProgramDesc &p) {
  using S = extract::ShaderStageDesc::Stage;
  static constexpr std::pair<S, const char *> kStage[] = {
      {S::Vertex, "VERTEX"}, {S::Fragment, "FRAGMENT"}, {S::Geometry, "GEOMETRY"},
      {S::TessControl, "TESS_CONTROL"}, {S::TessEval, "TESS_EVALUATION"}};
  std::string out = "{\"language\": " + jstr(p.language) + ", \"stages\": {";
  for (std::size_t i = 0; i < p.stages.size(); ++i)
    out += (i ? ", " : "") + jstr(token(kStage, p.stages[i].stage)) + ": " + jstr(p.stages[i].source);
  out += "}, \"fields\": {";
  for (std::size_t i = 0; i < p.fields.size(); ++i) {
    const auto &f = p.fields[i];
    out += (i ? ", " : "") + jstr(f.name) + ": {\"type\": " +
           jstr(x3d::codec::fieldTypeName(f.type)) + ", \"value\": " + uniformJson(f.value);
    out += ", \"elements\": [";
    for (std::size_t k = 0; k < f.elements.size(); ++k)
      out += (k ? ", " : "") + uniformJson(f.elements[k]);
    out += "], \"textures\": [";
    for (std::size_t k = 0; k < f.textures.size(); ++k)
      out += (k ? ", " : "") + jstr(sourceName(f.textures[k].source));
    out += "]}";
  }
  return out + "}}";
}

std::string cameraJson(const extract::CameraDesc &cam) {
  const auto camWorld = cam.viewMatrix.inverse();
  std::string out = "{\"position\": " + arr(camWorld.m[12], camWorld.m[13], camWorld.m[14]);
  // The view direction is the camera's local -Z axis in world space.
  out += ", \"direction\": " + arr(-camWorld.m[8], -camWorld.m[9], -camWorld.m[10]);
  out += ", \"up\": " + arr(camWorld.m[4], camWorld.m[5], camWorld.m[6]);
  out += ", \"fieldOfView\": " + num(cam.fieldOfView);
  out += ", \"nearPlane\": " + num(cam.nearPlane);
  out += ", \"farPlane\": " + num(cam.farPlane);
  out += std::string(", \"ortho\": ") + yes(cam.ortho);
  out += ", \"orthoFieldOfView\": " + floats(cam.orthoFieldOfView);
  return out + "}";
}

template <class Fog> std::string fogJson(const Fog &fog) {
  return "{\"color\": " + arr(fog.color.r, fog.color.g, fog.color.b) + ", \"type\": " +
         jstr(fog.fogType == extract::FogDesc::Type::Linear ? "LINEAR" : "EXPONENTIAL") +
         ", \"visibilityRange\": " + num(fog.visibilityRange) + "}";
}

bool isPrefix(const extract::PathKey &head, const extract::PathKey &path) {
  return head.size() <= path.size() && std::equal(head.begin(), head.end(), path.begin());
}

std::string boxJson(const extract::BoundingBoxDisplayDesc &box,
                    const x3d::sim::FieldTracer &tracer) {
  std::string out = "{\"node\": " + jstr(tracer.nameOf(box.node));
  out += ", \"center\": " + arr(box.center.x, box.center.y, box.center.z);
  out += ", \"size\": " + arr(box.size.x, box.size.y, box.size.z);
  Bounds world;
  for (int i = 0; i < 8; ++i)
    world.add(transformPoint(box.world, {box.center.x + (i & 1 ? 0.5f : -0.5f) * box.size.x,
                                         box.center.y + (i & 2 ? 0.5f : -0.5f) * box.size.y,
                                         box.center.z + (i & 4 ? 0.5f : -0.5f) * box.size.z}));
  out += ", \"worldMin\": " + arr(world.lo.x, world.lo.y, world.lo.z);
  return out + ", \"worldMax\": " + arr(world.hi.x, world.hi.y, world.hi.z) + "}";
}

// The name a scene author gives a placement: the DEF nearest the leaf of its
// path, where an unnamed Shape counts its geometry's DEF. A repeat (a USE'd subtree) gets "@2", "@3", ... in item order.
using InlineDefs = std::map<const x3d::nodes::X3DNode *, std::string>;

// DEF names inside the scenes that Inline and GeoLOD nodes loaded. They are
// scoped to that node, so the main scene's DEF table does not hold them.
InlineDefs inlineDefNames(const runtime::RuntimeSession &session) {
  InlineDefs out;
  const auto addNames = [&out](const x3d::runtime::Scene &loaded) {
    std::vector<std::string> names;
    for (const auto &def : loaded.defs) names.push_back(def.first);
    std::sort(names.begin(), names.end());
    for (const auto &name : names)
      if (const auto &node = loaded.defs.at(name)) out.emplace(node.get(), name);
  };
  for (const auto &entry : session.document().scene.expandedInlineScenes)
    if (entry.second) addNames(*entry.second);
  if (const auto *loader = session.context().findSystem<runtime::InlineRuntimeSystem>())
    loader->visitActiveGeoLodTiles([&](const auto *, const runtime::Scene &tile) { addNames(tile); });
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
  const InlineDefs inlineDefs = inlineDefNames(session);
  const auto boxes = ex.boundingBoxDisplays();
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
    // The streams above hold a skin's bind pose; these follow the skeleton.
    if (item.skin) {
      const auto posed = ex.deformedMesh(id);
      out += ", \"skinned\": {\"positions\": " + flat(posed.positions, v3);
      out += ", \"normals\": " +
             (posed.hasNormals ? flat(posed.normals, v3) : std::string("null"));
      out += ", \"tangents\": " +
             (posed.hasTangents ? flat(posed.tangents, v4) : std::string("null")) + "}";
    }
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
        out += ", \"particles\": {\"type\": " + jstr(particleTypeName(frame->type));
        out += ", \"ages\": " + flat(frame->ages, one);
        out += ", \"lifetimes\": " + flat(frame->lifetimes, one);
        out += ", \"positions\": " + flat(frame->positions, v3);
        out += ", \"velocities\": " + flat(frame->velocities, v3);
        out += ", \"colors\": " + flat(frame->colors, rgba);
        out += ", \"texCoords\": [";
        for (std::size_t i = 0; i < frame->texCoords.size(); ++i)
          out += (i ? ", " : "") + flat(frame->texCoords[i], v2);
        out += "]}";
      }
    }
    out += ", \"textures\": [";
    for (std::size_t i = 0; i < item.material.textures.size(); ++i)
      out += (i ? ", " : "") + textureJson(item.material.textures[i]);
    out += "], \"material\": " + materialJson(item.material);
    if (item.shaderProgram) out += ", \"program\": " + programJson(*item.shaderProgram);
    out += ", \"boxes\": {";
    bool firstBox = true;
    for (const auto &box : boxes)
      if (isPrefix(box.path, item.path)) {
        out += (firstBox ? "" : ", ") + jstr(tracer.nameOf(box.node)) + ": " + boxJson(box, tracer);
        firstBox = false;
      }
    out += "}}";
  }
  return out + "}";
}

std::string feedJson(runtime::RuntimeSession &session,
                     const std::set<extract::RenderItemId> &live,
                     const x3d::sim::FieldTracer &tracer,
                     const std::set<std::string> &defs) {
  auto &ex = session.extractor();
  const InlineDefs inlineDefs = inlineDefNames(session);
  std::map<extract::RenderItemId, std::string> names;
  std::string out = "{\"items\": {";
  std::map<std::string, int> used;
  bool first = true;
  for (extract::RenderItemId id : live) {
    const auto &item = ex.item(id);
    std::string name = placementName(item.path, tracer, defs, inlineDefs);
    if (const int n = ++used[name]; n > 1) name += "@" + std::to_string(n);
    names[id] = name;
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
    out += ", \"material\": {\"model\": " + jstr(modelName(mat.model));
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
    out += appearanceJson(mat, true) + "}";
    if (item.renderedTexture)
      out += ", \"renderedTexture\": " + jstr(tracer.nameOf(item.renderedTexture));
    if (item.localFog >= 0)
      out += ", \"localFog\": " +
             fogJson(ex.snapshotLocalFogs()[static_cast<std::size_t>(item.localFog)]);

    out += ", \"lights\": " + std::to_string(item.lights.size());
    out += std::string(", \"castShadow\": ") + (item.castShadow ? "true" : "false");
    out += std::string(", \"shader\": ") + (item.shaderProgram ? "true" : "false");
    if (item.shaderProgram) out += ", \"program\": " + programJson(*item.shaderProgram);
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

  out += ", \"camera\": " + cameraJson(ex.camera());

  const auto bg = ex.background();
  out += ", \"background\": {\"node\": " + jstr(tracer.nameOf(bg.node));
  out += ", \"skyColor\": " + colors(bg.skyColor);
  out += ", \"skyAngle\": " + floats(bg.skyAngle);
  out += ", \"groundColor\": " + colors(bg.groundColor);
  out += ", \"groundAngle\": " + floats(bg.groundAngle);
  out += ", \"transparency\": " + num(bg.transparency);
  out += std::string(", \"panorama\": ") + (bg.hasPanorama() ? "true" : "false");
  out += "}";

  out += ", \"fog\": " + fogJson(ex.fog());
  out += ", \"layers\": " + std::to_string(ex.layers().size());

  // Descriptors few scenes have: each key appears only when it holds an entry,
  // an object keyed by node name.
  const auto section = [&](const char *key, const std::vector<std::pair<std::string, std::string>> &v) {
    if (v.empty()) return;
    out += std::string(", \"") + key + "\": {";
    for (std::size_t i = 0; i < v.size(); ++i)
      out += (i ? ", " : "") + jstr(v[i].first) + ": " + v[i].second;
    out += "}";
  };
  std::vector<std::pair<std::string, std::string>> entries;
  for (const auto &box : ex.boundingBoxDisplays())
    entries.emplace_back(tracer.nameOf(box.node), boxJson(box, tracer));
  section("boundingBoxes", entries);

  // The viewpoint list (§23.2.5) as far as ViewpointGroups shape it.
  entries.clear();
  for (const auto &v : session.context().viewpoints())
    if (!v.groups.empty())
      entries.emplace_back(tracer.nameOf(v.node), std::string("{\"usable\": ") + yes(v.usable) +
                                                      ", \"listed\": " + yes(v.listed) + "}");
  section("viewpoints", entries);

  entries.clear();
  for (const auto &cube : ex.generatedCubeMaps()) {
    std::vector<std::string> users;
    for (const auto id : cube.users) users.push_back(names[id]);
    entries.emplace_back(
        tracer.nameOf(cube.node),
        "{\"update\": " + jstr(cube.update) + ", \"size\": " + std::to_string(cube.size) +
            ", \"render\": " + yes(cube.render) + ", \"origin\": " +
            arr(cube.worldOrigin.x, cube.worldOrigin.y, cube.worldOrigin.z) +
            ", \"users\": " + strings(users) + "}");
  }
  section("generatedCubeMaps", entries);

  entries.clear();
  for (const auto &t : ex.renderedTextures())
    entries.emplace_back(
        tracer.nameOf(t.node),
        "{\"width\": " + std::to_string(t.width) + ", \"height\": " + std::to_string(t.height) +
            ", \"colorDepth\": " + std::to_string(t.colorDepth) + ", \"depthMap\": " +
            yes(t.depthMap) + ", \"render\": " + yes(t.render) + ", \"camera\": " +
            cameraJson(t.camera) + ", \"skyColor\": " + colors(t.background.skyColor) +
            ", \"fog\": " + fogJson(t.fog) + ", \"headlight\": " + yes(t.headlight) +
            ", \"write\": " + yes(t.output.write) + ", \"frame\": " +
            std::to_string(t.output.frame) + ", \"urls\": " + strings(t.output.urls) + "}");
  section("renderedTextures", entries);

  entries.clear();
  for (const auto &l : ex.environmentLights()) {
    const auto &e = l.environmentToWorld.m;
    entries.emplace_back(
        tracer.nameOf(l.node),
        "{\"color\": " + arr(l.color.r, l.color.g, l.color.b) + ", \"intensity\": " +
            num(l.intensity) + ", \"ambientIntensity\": " + num(l.ambientIntensity) +
            ", \"global\": " + yes(l.global) + ", \"shadows\": " + yes(l.shadows) +
            ", \"shadowIntensity\": " + num(l.shadowIntensity) + ", \"origin\": " +
            arr(l.worldOrigin.x, l.worldOrigin.y, l.worldOrigin.z) + ", \"xAxis\": " +
            arr(e[0], e[1], e[2]) + ", \"yAxis\": " + arr(e[4], e[5], e[6]) +
            ", \"zAxis\": " + arr(e[8], e[9], e[10]) + ", \"diffuseCoefficients\": " +
            floats(l.diffuseCoefficients) + ", \"diffuse\": " +
            jstr(sourceName(l.diffuseTexture.source)) + ", \"specular\": " +
            jstr(sourceName(l.specularTexture.source)) + "}");
  }
  section("environmentLights", entries);

  entries.clear();
  for (const auto &v : ex.disPduVisuals()) {
    const auto &m = v.world.m;
    std::string world;
    for (int i = 0; i < 16; ++i) world += (i ? ", " : "") + full(m[i]);
    entries.emplace_back(tracer.nameOf(v.node),
                         "{\"whichGeometry\": " + std::to_string(v.whichGeometry) + ", \"world\": [" +
                             world + "], \"bboxCenter\": " +
                             arr(v.bboxCenter.x, v.bboxCenter.y, v.bboxCenter.z) +
                             ", \"bboxSize\": " + arr(v.bboxSize.x, v.bboxSize.y, v.bboxSize.z) + "}");
  }
  section("disPduVisuals", entries);

  entries.clear();
  for (const auto &m : ex.movies())
    entries.emplace_back(tracer.nameOf(m.node), "{\"time\": " + (std::isfinite(m.time) ? full(m.time) : "null") + "}");
  section("movies", entries);
  return out + "}";
}

} // namespace x3d::scene_run::detail
