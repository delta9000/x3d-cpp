// UsdStage.cpp — see UsdStage.hpp.
#include "UsdStage.hpp"

#include "UsdFiles.hpp"

#include "prim-reconstruct.hh"
#include "usdGeom.hh"
#include "usdLux.hh"
#include "usdShade.hh"
#include "usdSkel.hh"
#include "value-types.hh"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace x3d::runtime::importer {

namespace {
using Content = ImportWarning::Content;
using Effect = ImportWarning::Effect;

namespace tu = tinyusdz;
namespace value = tinyusdz::value;
using tu::PrimSpec;

constexpr double kPi = 3.14159265358979323846;
constexpr int kSides = 32;       ///< around a round shape
constexpr int kCurveSteps = 8;   ///< line segments per cubic curve segment

// ---------------------------------------------------------------- values

template <class To, class From> bool convertFrom(value::Value &v) {
  // Not strict: a role type (point3d) also reads as its plain type (double3).
  const auto *in = v.as<std::vector<From>>(/*strict=*/false);
  if (!in) return false;
  std::vector<To> out(in->size());
  for (std::size_t i = 0; i < in->size(); ++i)
    for (std::size_t c = 0; c < sizeof(To) / sizeof(float); ++c) {
      if constexpr (std::is_same_v<From, value::half3> || std::is_same_v<From, value::half2>)
        out[i][c] = value::half_to_float((*in)[i][c]);
      else
        out[i][c] = static_cast<float>((*in)[i][c]);
    }
  v = out;
  return true;
}

/// Makes an array of three- or two-component numbers of any precision one of `To`.
template <class To> void toFloats(value::Value &v) {
  if constexpr (sizeof(To) == 3 * sizeof(float))
    convertFrom<To, value::float3>(v) || convertFrom<To, value::double3>(v) || convertFrom<To, value::half3>(v);
  else
    convertFrom<To, value::float2>(v) || convertFrom<To, value::double2>(v) || convertFrom<To, value::half2>(v);
}

tu::Attribute *attribute(PrimSpec &ps, const std::string &name) {
  const auto it = ps.props().find(name);
  return it != ps.props().end() && it->second.is_attribute() ? &it->second.attribute() : nullptr;
}

template <class To> void toFloats(PrimSpec &ps, const std::string &name) {
  tu::Attribute *a = attribute(ps, name);
  if (!a) return;
  toFloats<To>(a->get_var().value_raw());
  for (auto &sample : a->get_var().ts_raw().samples()) toFloats<To>(sample.value);
  a->set_type_name(value::TypeTraits<std::vector<To>>::type_name());
}

/// The default value, otherwise the first time sample; null when `name` holds
/// no T.
template <class T> const T *get(PrimSpec &ps, const std::string &name) {
  const tu::Attribute *a = attribute(ps, name);
  if (!a) return nullptr;
  if (const T *v = a->get_var().value_raw().as<T>(/*strict=*/false)) return v;
  for (const auto &sample : a->get_var().ts_raw().get_samples())
    if (!sample.blocked) return sample.value.as<T>(/*strict=*/false);
  return nullptr;
}

double number(PrimSpec &ps, const std::string &name, double fallback) {
  if (const auto *d = get<double>(ps, name)) return *d;
  if (const auto *f = get<float>(ps, name)) return static_cast<double>(*f);
  return fallback;
}

std::string token(PrimSpec &ps, const std::string &name, const std::string &fallback) {
  const auto *t = get<value::token>(ps, name);
  return t ? t->str() : fallback;
}

template <class T> void put(PrimSpec &ps, const std::string &name, const T &v, bool varying = true) {
  tu::Attribute a;
  a.set_value(v);
  a.variability() = varying ? tu::Variability::Varying : tu::Variability::Uniform;
  ps.props()[name] = tu::Property(std::move(a));
}

// ---------------------------------------------------------------- shapes

struct Surface {
  std::vector<value::point3f> points;
  std::vector<value::normal3f> normals;
  std::vector<int> counts, indices;

  void vertex(const std::array<double, 3> &p, const std::array<double, 3> &n) {
    points.push_back({static_cast<float>(p[0]), static_cast<float>(p[1]), static_cast<float>(p[2])});
    normals.push_back({static_cast<float>(n[0]), static_cast<float>(n[1]), static_cast<float>(n[2])});
  }
  void face(std::initializer_list<int> f) {
    counts.push_back(static_cast<int>(f.size()));
    indices.insert(indices.end(), f);
  }
};

/// One corner of an outline turned about the axis: radius, height, normal.
struct Rim {
  double r, z, nr, nz;
};
/// Where the outline has an edge, the corner is there twice, once per side:
/// bands join corners 0-1, 2-3 and so on.
using Outline = std::vector<Rim>;

/// `p` in a frame with Z along the axis, on the shape's own axis.
std::array<double, 3> onAxis(const std::string &axis, double x, double y, double z) {
  if (axis == "X") return {z, x, y};
  if (axis == "Y") return {y, z, x};
  return {x, y, z};
}

Surface revolve(const Outline &outline, const std::string &axis) {
  Surface s;
  for (std::size_t band = 0; band + 1 < outline.size(); band += 2) {
    const int base = static_cast<int>(s.points.size());
    for (const Rim &rim : {outline[band], outline[band + 1]})
      for (int i = 0; i < kSides; ++i) {
        const double a = 2 * kPi * i / kSides, c = std::cos(a), n = std::sin(a);
        s.vertex(onAxis(axis, rim.r * c, rim.r * n, rim.z), onAxis(axis, rim.nr * c, rim.nr * n, rim.nz));
      }
    for (int i = 0; i < kSides; ++i) {
      const int j = (i + 1) % kSides;
      if (outline[band].r == 0)
        s.face({base + i, base + kSides + j, base + kSides + i});
      else if (outline[band + 1].r == 0)
        s.face({base + i, base + j, base + kSides + i});
      else
        s.face({base + i, base + j, base + kSides + j, base + kSides + i});
    }
  }
  return s;
}

/// Bands along an arc about (0, z) from latitude a0 to a1.
void addArc(Outline &o, double r, double z, double a0, double a1, int bands) {
  const auto at = [&](int i) {
    const double a = a0 + (a1 - a0) * i / bands;
    const bool pole = std::fabs(std::fabs(a) - kPi / 2) < 1e-9;
    const double c = pole ? 0 : std::cos(a);
    return Rim{r * c, z + r * std::sin(a), c, std::sin(a)};
  };
  for (int i = 0; i < bands; ++i) o.insert(o.end(), {at(i), at(i + 1)});
}

/// The side of a cone frustum, with its caps.
void addSide(Outline &o, double r0, double r1, double h) {
  const double l = std::hypot(2 * h, r0 - r1), nr = l > 0 ? 2 * h / l : 1, nz = l > 0 ? (r0 - r1) / l : 0;
  o.insert(o.end(), {{r0, -h, nr, nz}, {r1, h, nr, nz}});
}

std::optional<Surface> tessellate(PrimSpec &ps) {
  const std::string &type = ps.typeName();
  const std::string axis = token(ps, "axis", "Z");
  Outline o;
  if (type == "Sphere") {
    addArc(o, number(ps, "radius", 1), 0, -kPi / 2, kPi / 2, kSides / 2);
  } else if (type == "Cone") {
    const double r = number(ps, "radius", 1), h = number(ps, "height", 2) / 2;
    o = {{0, -h, 0, -1}, {r, -h, 0, -1}};
    addSide(o, r, 0, h);
  } else if (type == "Cylinder" || type == "Cylinder_1") {
    const double r = number(ps, "radius", 1), h = number(ps, "height", 2) / 2;
    const double bottom = number(ps, "radiusBottom", r), top = number(ps, "radiusTop", r);
    o = {{0, -h, 0, -1}, {bottom, -h, 0, -1}};
    addSide(o, bottom, top, h);
    o.insert(o.end(), {{top, h, 0, 1}, {0, h, 0, 1}});
  } else if (type == "Capsule" || type == "Capsule_1") {
    const double r = number(ps, "radius", 0.5), h = number(ps, "height", 1) / 2;
    const double bottom = number(ps, "radiusBottom", r), top = number(ps, "radiusTop", r);
    addArc(o, bottom, -h, -kPi / 2, 0, kSides / 4);
    addSide(o, bottom, top, h);
    addArc(o, top, h, 0, kPi / 2, kSides / 4);
  } else if (type == "Cube") {
    Surface s;
    const double h = number(ps, "size", 2) / 2;
    for (const char *a : {"X", "Y", "Z"})
      for (const double side : {-1.0, 1.0}) {
        const int base = static_cast<int>(s.points.size());
        for (const auto &[x, y] : {std::pair{-1.0, -1.0}, {1.0, -1.0}, {1.0, 1.0}, {-1.0, 1.0}})
          s.vertex(onAxis(a, h * x * side, h * y, h * side), onAxis(a, 0, 0, side));
        s.face({base, base + 1, base + 2, base + 3});
      }
    return s;
  } else if (type == "Plane") {
    Surface s;
    const double w = number(ps, "width", 2) / 2, l = number(ps, "length", 2) / 2;
    for (const auto &[x, y] : {std::pair{-1.0, -1.0}, {1.0, -1.0}, {1.0, 1.0}, {-1.0, 1.0}}) {
      // The width lies along X, or along Z for a plane that faces X.
      if (axis == "X")
        s.vertex({0, l * y, -w * x}, {1, 0, 0});
      else if (axis == "Y")
        s.vertex({w * x, 0, -l * y}, {0, 1, 0});
      else
        s.vertex({w * x, l * y, 0}, {0, 0, 1});
    }
    s.face({0, 1, 2, 3});
    return s;
  } else {
    return std::nullopt;
  }
  return revolve(o, axis);
}

/// Primvars laid out for the shape's own points do not fit the tessellation.
void keepConstantPrimvars(PrimSpec &ps) {
  for (auto it = ps.props().begin(); it != ps.props().end();) {
    const bool primvar = it->first.compare(0, 9, "primvars:") == 0 && it->second.is_attribute();
    const auto &interpolation = it->second.get_attribute().metas().interpolation;
    it = primvar && interpolation && interpolation.value() != tu::Interpolation::Constant ? ps.props().erase(it)
                                                                                           : std::next(it);
  }
}

void makeMesh(PrimSpec &ps, const Surface &s) {
  if (ps.typeName() == "Plane" && !attribute(ps, "doubleSided")) put(ps, "doubleSided", true, false);
  keepConstantPrimvars(ps);
  ps.typeName() = "Mesh";
  ps.props().erase("orientation"); // USD tessellates its shapes right-handed
  put(ps, "points", s.points);
  put(ps, "normals", s.normals);
  ps.props()["normals"].attribute().metas().interpolation = tu::Interpolation::Vertex;
  put(ps, "faceVertexCounts", s.counts);
  put(ps, "faceVertexIndices", s.indices);
  put(ps, "subdivisionScheme", value::token("none"), false);
}

// ---------------------------------------------------------------- strokes

Vec3 operator*(float k, const value::point3f &p) { return {k * p[0], k * p[1], k * p[2]}; }
Vec3 operator+(const Vec3 &a, const Vec3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }

/// Weights of a cubic segment's four points at `t`.
std::array<float, 4> cubic(const std::string &basis, float t) {
  const float u = 1 - t, t2 = t * t, t3 = t2 * t;
  if (basis == "bspline") return {u * u * u / 6, (3 * t3 - 6 * t2 + 4) / 6, (-3 * t3 + 3 * t2 + 3 * t + 1) / 6, t3 / 6};
  if (basis == "catmullRom")
    return {(-t3 + 2 * t2 - t) / 2, (3 * t3 - 5 * t2 + 2) / 2, (-3 * t3 + 4 * t2 + t) / 2, (t3 - t2) / 2};
  return {u * u * u, 3 * u * u * t, 3 * u * t2, t3};
}

/// Points along one curve; its last point is the first again when it closes.
std::vector<Vec3> along(const std::vector<value::point3f> &points, std::size_t first, std::size_t n, bool linear,
                        const std::string &basis, const std::string &wrap) {
  std::vector<Vec3> out;
  const bool closed = wrap == "periodic";
  const auto p = [&](std::size_t i) { return points[first + (closed ? i % n : i)]; };
  if (linear || n < 4) {
    for (std::size_t i = 0; i < n + (closed && n > 2 ? 1 : 0); ++i) out.push_back(1.0f * p(i));
    return out;
  }
  const bool bezier = basis != "bspline" && basis != "catmullRom";
  const std::size_t step = bezier ? 3 : 1;
  const std::size_t segments = closed ? n / step : (n - 4) / step + 1;
  const bool pinned = wrap == "pinned" && !bezier;
  const auto segment = [&](const std::array<Vec3, 4> &c, bool last) {
    for (int k = 0; k < kCurveSteps + (last ? 1 : 0); ++k) {
      const auto w = cubic(basis, static_cast<float>(k) / kCurveSteps);
      Vec3 at;
      for (std::size_t i = 0; i < 4; ++i) at = at + Vec3{w[i] * c[i].x, w[i] * c[i].y, w[i] * c[i].z};
      out.push_back(at);
    }
  };
  const auto v = [&](std::size_t i) { return 1.0f * p(i); };
  // A pinned curve reaches its end points through one mirrored point each.
  if (pinned) segment({2.0f * p(0) + -1.0f * p(1), v(0), v(1), v(2)}, false);
  for (std::size_t s = 0; s < segments; ++s)
    segment({v(s * step), v(s * step + 1), v(s * step + 2), v(s * step + 3)}, !pinned && s + 1 == segments);
  if (pinned) segment({v(n - 3), v(n - 2), v(n - 1), 2.0f * p(n - 1) + -1.0f * p(n - 2)}, true);
  return out;
}

std::optional<UsdStrokes> strokes(PrimSpec &ps) {
  toFloats<value::point3f>(ps, "points");
  toFloats<value::color3f>(ps, "primvars:displayColor");
  const auto *points = get<std::vector<value::point3f>>(ps, "points");
  if (!points || points->empty()) return std::nullopt;
  UsdStrokes out;
  out.mesh.name = ps.name();
  std::vector<value::color3f> colors;
  if (const auto *c = get<std::vector<value::color3f>>(ps, "primvars:displayColor")) {
    colors = *c;
    if (const auto *indices = get<std::vector<int>>(ps, "primvars:displayColor:indices")) {
      colors.clear();
      for (const int i : *indices)
        if (i >= 0 && static_cast<std::size_t>(i) < c->size()) colors.push_back((*c)[static_cast<std::size_t>(i)]);
    }
  }
  if (!colors.empty()) out.color = {colors[0][0], colors[0][1], colors[0][2], 1};
  if (const auto *o = get<std::vector<float>>(ps, "primvars:displayOpacity"); o && !o->empty()) out.color.w = (*o)[0];
  const auto addColor = [&](std::size_t i) { out.mesh.colors.push_back({colors[i][0], colors[i][1], colors[i][2], 1}); };

  if (ps.typeName() == "Points") {
    out.mesh.topology = ImportMesh::Topology::Points;
    for (const auto &p : *points) out.mesh.positions.push_back(1.0f * p);
    if (colors.size() == points->size() && colors.size() > 1)
      for (std::size_t i = 0; i < colors.size(); ++i) addColor(i);
    return out;
  }

  const auto *counts = get<std::vector<int>>(ps, "curveVertexCounts");
  if (!counts) return std::nullopt;
  const bool linear = token(ps, "type", "cubic") == "linear";
  const std::string basis = token(ps, "basis", "bezier"), wrap = token(ps, "wrap", "nonperiodic");
  const bool perPoint = linear && wrap != "periodic" && colors.size() == points->size() && colors.size() > 1;
  const bool perCurve = !perPoint && colors.size() == counts->size() && colors.size() > 1;
  out.mesh.topology = ImportMesh::Topology::Lines;
  std::size_t first = 0;
  for (std::size_t curve = 0; curve < counts->size(); ++curve) {
    const int n = (*counts)[curve];
    if (n < 0 || static_cast<std::size_t>(n) > points->size() - first) break;
    const auto line = along(*points, first, static_cast<std::size_t>(n), linear, basis, wrap);
    for (std::size_t i = 0; i < line.size(); ++i) {
      if (i > 0) {
        const auto at = static_cast<std::uint32_t>(out.mesh.positions.size());
        out.mesh.indices.insert(out.mesh.indices.end(), {at - 1, at});
      }
      out.mesh.positions.push_back(line[i]);
      if (perPoint) addColor(first + i);
      if (perCurve) addColor(curve);
    }
    first += static_cast<std::size_t>(n);
  }
  if (out.mesh.indices.empty()) return std::nullopt;
  return out;
}

// ---------------------------------------------------------------- stage

class Builder {
public:
  Builder(ImportWarnings &warnings) : warnings_(warnings) {}

  UsdStage run(tu::Layer &layer) {
    for (auto &[name, ps] : layer.primspecs()) index(ps, "/" + name);
    out_.stage.metas() = layer.metas();
    for (const auto &name : layer.metas().primChildren) {
      const auto it = layer.primspecs().find(name.str());
      if (it == layer.primspecs().end()) continue;
      if (auto prim = build(it->second, "/" + it->first, {}, false, false))
        out_.stage.add_root_prim(std::move(*prim));
      it->second = PrimSpec(); // its data now lives in the stage
    }
    if (hiddenPurposes_) dropped(Content::Hierarchy, std::to_string(hiddenPurposes_) + " prims of purpose 'guide' or 'proxy' left out");
    for (const auto &[type, count] : unsupported_)
      dropped(Content::Geometry, std::to_string(count) + " " + type + " prims dropped: this geometry is not supported");
    return std::move(out_);
  }

private:
  ImportWarnings &warnings_;
  std::set<std::string> warned_;
  UsdStage out_;
  std::set<std::string> prototypes_;
  std::map<std::string, std::string> shaders_; ///< Shader prim -> its info:id
  std::size_t hiddenPurposes_ = 0;
  std::map<std::string, std::size_t> unsupported_;

  void warn(Content content, Effect effect, std::string w) {
    if (warned_.insert(w).second) warnings_.push_back({content, effect, std::move(w)});
  }
  void dropped(Content content, std::string w) { warn(content, Effect::Dropped, std::move(w)); }

  /// The prototypes and shaders under the prim at `path`.
  void index(PrimSpec &ps, const std::string &path) {
    if (ps.typeName() == "Shader") shaders_.emplace(path, token(ps, "info:id", ""));
    if (ps.typeName() == "PointInstancer")
      if (const auto it = ps.props().find("prototypes"); it != ps.props().end() && it->second.is_relationship()) {
        const tu::Relationship &rel = it->second.get_relationship();
        if (rel.is_path()) prototypes_.insert(rel.targetPath.prim_part());
        for (const auto &p : rel.targetPathVector) prototypes_.insert(p.prim_part());
      }
    for (auto &child : ps.children()) index(child, path + "/" + child.name());
  }

  /// In USD a connected input reads its source, whatever value is authored
  /// beside the connection; tinyusdz reads the value. Drops the value when the
  /// source is one that Tydra follows.
  void preferConnections(PrimSpec &ps, const std::string &path) {
    static const std::set<std::string> kTextured = {
        "inputs:diffuseColor", "inputs:emissiveColor", "inputs:specularColor", "inputs:normal",
        "inputs:occlusion",    "inputs:opacity",       "inputs:roughness",     "inputs:metallic",
        "inputs:displacement"};
    static const std::set<std::string> kConstant = {"inputs:ior", "inputs:clearcoat", "inputs:clearcoatRoughness",
                                                    "inputs:opacityThreshold"};
    const std::string own = token(ps, "info:id", "");
    const bool surface = own == "UsdPreviewSurface";
    if (!surface && own != "UsdUVTexture" && own != "UsdTransform2d" && own.compare(0, 16, "UsdPrimvarReader") != 0)
      return; // no other shader is read
    std::vector<std::string> unconnected;
    for (auto &[name, property] : ps.props()) {
      if (name.compare(0, 7, "inputs:") != 0 || !property.is_attribute()) continue;
      tu::Attribute &a = property.attribute();
      if (a.connections().empty()) continue;
      const tu::Path &source = a.connections().front();
      if (source.prop_part().empty()) continue; // `connect = None`
      const bool valued = !a.is_connection();
      if (surface && kConstant.count(name)) {
        const auto from = shaders_.find(source.prim_part());
        const bool texture = from != shaders_.end() && from->second == "UsdUVTexture";
        dropped(Content::Material, "shader '" + path + "': " +
             (texture ? "X3D has no texture for " + name : "the connection of " + name + " is not read") + "; " +
             (valued ? "the input's own value is used" : "its default is used"));
        if (!valued) unconnected.push_back(name);
        continue;
      }
      if (!valued) continue;
      const auto shader = shaders_.find(source.prim_part());
      const std::string id = shader == shaders_.end() ? "" : shader->second;
      const bool followed = (id == "UsdUVTexture" && (!surface || kTextured.count(name))) ||
                            (!surface && (id == "UsdTransform2d" || id.compare(0, 16, "UsdPrimvarReader") == 0));
      if (!followed || a.connections().size() != 1) {
        dropped(Content::Material, "shader '" + path + "': the connection of " + name + " to '" + source.full_path_name() +
             "' is not read; the input's own value is used");
        continue;
      }
      tu::Attribute connected;
      connected.set_type_name(a.type_name());
      connected.set_connections(a.connections());
      connected.metas() = a.metas();
      connected.variability() = a.variability();
      a = std::move(connected);
    }
    for (const auto &name : unconnected) ps.props().erase(name);
  }

  /// Whether a prototype is at, below or above `path`.
  bool leadsToPrototype(const std::string &path) const {
    const auto it = prototypes_.lower_bound(path);
    if (it != prototypes_.end() && it->compare(0, path.size(), path) == 0) return true;
    for (auto slash = path.rfind('/'); slash != std::string::npos && slash > 0; slash = path.rfind('/', slash - 1))
      if (prototypes_.count(path.substr(0, slash))) return true;
    return false;
  }

  void visibility(PrimSpec &ps, const std::string &path) {
    const tu::Attribute *a = attribute(ps, "visibility");
    if (!a) return;
    UsdVisibility v;
    const auto visible = [](const value::Value &t) {
      const auto *s = t.as<value::token>();
      return !s || s->str() != "invisible";
    };
    v.visible = visible(a->get_var().value_raw());
    for (const auto &sample : a->get_var().ts_raw().get_samples())
      v.samples.emplace_back(sample.t, sample.blocked || visible(sample.value));
    if (!v.samples.empty()) v.visible = v.samples.front().second;
    if (!v.visible || !v.samples.empty()) out_.visibility.emplace(path, std::move(v));
  }

  static bool isShape(const std::string &type) {
    for (const char *t : {"Mesh", "Cube", "Sphere", "Cylinder", "Cylinder_1", "Cone", "Capsule", "Capsule_1", "Plane",
                          "Points", "BasisCurves", "HermiteCurves", "NurbsCurves", "NurbsPatch", "TetMesh", "Volume"})
      if (type == t) return true;
    return false;
  }

  /// Gives a mesh the types and variabilities tinyusdz insists on.
  void normalize(PrimSpec &ps, const std::string &path) {
    toFloats<value::point3f>(ps, "points");
    toFloats<value::normal3f>(ps, "normals");
    toFloats<value::normal3f>(ps, "primvars:normals");
    toFloats<value::color3f>(ps, "primvars:displayColor");
    for (const char *name : {"doubleSided", "orientation", "subdivisionScheme"})
      if (tu::Attribute *a = attribute(ps, name)) a->variability() = tu::Variability::Uniform;
    for (auto it = ps.props().begin(); it != ps.props().end();) {
      if (!it->second.is_attribute()) {
        ++it;
        continue;
      }
      tu::Attribute &a = it->second.attribute();
      const bool data = it->first.compare(0, 9, "primvars:") == 0 || it->first == "normals";
      const value::Value &v = a.get_var().value_raw();
      // An attribute without a value, an empty one, and normals of a type that
      // cannot be one count as missing, as in USD.
      const bool empty = !a.has_value() || a.has_blocked() || (v.is_array() && v.array_size() == 0) ||
                         (it->first == "normals" && !v.as<std::vector<value::normal3f>>());
      if (data && !a.has_timesamples() && !a.has_connections() && empty) {
        it = ps.props().erase(it);
        continue;
      }
      if (data && (v.as<std::vector<value::double2>>(false) || v.as<std::vector<value::half2>>(false) ||
                   v.as<std::vector<value::float2>>(false)))
        toFloats<value::texcoord2f>(ps, it->first);
      ++it;
    }
    if (token(ps, "subdivisionScheme", "catmullClark") == "none" && !attribute(ps, "normals") &&
        !attribute(ps, "primvars:normals"))
      out_.faceted.insert(path);
  }

  /// `abstract`: under a class kept for its prototypes. `instanced`: under a
  /// PointInstancer, where an `over` can be a prototype.
  std::optional<tu::Prim> build(PrimSpec &ps, const std::string &path, std::string purpose, bool abstract,
                                bool instanced) {
    if (ps.specifier() == tu::Specifier::Class && !abstract) {
      if (!leadsToPrototype(path)) return std::nullopt;
      out_.abstract.insert(path);
      abstract = true;
    }
    if (ps.specifier() == tu::Specifier::Over && !instanced && !leadsToPrototype(path)) return std::nullopt;
    purpose = token(ps, "purpose", purpose);
    const std::string type = ps.typeName();
    if (isShape(type)) {
      if (purpose == "guide" || purpose == "proxy") {
        ++hiddenPurposes_;
        return std::nullopt;
      }
      if (const auto surface = tessellate(ps))
        makeMesh(ps, *surface);
      else if (type == "Points" || type == "BasisCurves") {
        if (auto s = strokes(ps)) out_.strokes.emplace(path, std::move(*s));
      } else if (type != "Mesh") {
        ++unsupported_[type];
      }
      if (ps.typeName() == "Mesh") normalize(ps, path);
    }
    if (type == "Shader") preferConnections(ps, path);
    if (type == "Shader") // read as `uniform` constants
      for (const char *name : {"inputs:scale", "inputs:bias"}) {
        tu::Attribute *a = attribute(ps, name);
        if (!a || !a->get_var().value_raw().as<value::float4>()) continue;
        put(ps, name, value::float4(*a->get_var().value_raw().as<value::float4>()), /*varying=*/false);
      }
    visibility(ps, path);
    tu::Prim prim = typed(ps, path);
    instanced = instanced || type == "PointInstancer";
    for (auto &child : ps.children())
      if (auto c = build(child, path + "/" + child.name(), purpose, abstract, instanced))
        prim.children().emplace_back(std::move(*c));
    return prim;
  }

  template <class T> static void name(T &out, const PrimSpec &ps) {
    out.meta = ps.metas();
    out.name = ps.name();
    out.spec = ps.specifier();
  }

  template <class T> std::optional<tu::Prim> as(const PrimSpec &ps, const std::string &path) {
    T out;
    std::string warning, err;
    if (!tu::prim::ReconstructPrim(ps.specifier(), ps.props(), {}, &out, &warning, &err)) {
      dropped(Content::Hierarchy, "prim '" + path + "' could not be read: " + usdMessage(err));
      return std::nullopt;
    }
    name(out, ps);
    tu::Prim prim(ps.name(), value::Value(out));
    prim.prim_type_name() = ps.typeName();
    return prim;
  }

  template <class... T> std::optional<tu::Prim> oneOf(const PrimSpec &ps, const std::string &path) {
    std::optional<tu::Prim> out;
    // Stops at the type whose name matches.
    (void)((ps.typeName() == value::TypeTraits<T>::type_name() && (out = as<T>(ps, path), true)) || ...);
    return out;
  }

  /// The prim without its children. A prim of a type that draws nothing here,
  /// or that cannot be read, is a plain group.
  tu::Prim typed(PrimSpec &ps, const std::string &path) {
    if (auto prim = oneOf<tu::Xform, tu::Scope, tu::GeomMesh, tu::GeomSubset, tu::GeomPoints, tu::GeomBasisCurves,
                          tu::GeomCamera, tu::PointInstancer, tu::SphereLight, tu::DomeLight, tu::CylinderLight,
                          tu::DiskLight, tu::RectLight, tu::DistantLight, tu::SkelRoot, tu::Skeleton,
                          tu::SkelAnimation, tu::BlendShape, tu::Shader, tu::Material>(ps, path))
      return std::move(*prim);
    const std::string &type = ps.typeName();
    if (type.ends_with("Light") || type.find("Light_") != std::string::npos)
      dropped(Content::Light, "light '" + path + "' dropped; the type " + type + " is not read");
    tu::Model group;
    std::string warning, err;
    // Fails only on a broken xformOpOrder; the group then stays in place.
    (void)tu::prim::ReconstructPrim(ps.specifier(), ps.props(), {}, &group, &warning, &err);
    name(group, ps);
    return tu::Prim(ps.name(), value::Value(group));
  }
};

} // namespace

UsdStage buildUsdStage(tinyusdz::Layer layer, ImportWarnings &warnings) {
  return Builder(warnings).run(layer);
}

} // namespace x3d::runtime::importer
