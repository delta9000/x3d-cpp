// GltfWriter.cpp — see GltfWriter.hpp for what is and is not exported.
#include "GltfWriter.hpp"
#include "MaterialSystem.hpp"
#include "SceneExtractor.hpp"
#include "TextureExtract.hpp"
#include "Utf8.hpp"

#include "Interpolation.hpp"
#include "NurbsInterpolatorSystem.hpp"
#include "SplineInterpolation.hpp"
#include "X3DProtoClone.hpp"
#include "HAnimMotionSystem.hpp"

#include "TransformSystem.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/GeoViewpoint.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/TextureBackground.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>
#include <tuple>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace x3d::runtime::extract {
using nodes::HAnimHumanoid;
using nodes::HAnimJoint;
namespace {

// glTF constants.
constexpr int kFloat = 5126, kUint32 = 5125;
constexpr int kArrayBuffer = 34962, kElementArrayBuffer = 34963;
constexpr int kRepeat = 10497, kMirroredRepeat = 33648, kClampToEdge = 33071;
constexpr float kMinRange = 1e-6f; // glTF light range must be positive

std::string num(double v) {
  if (!std::isfinite(v) || v == 0.0) v = 0.0; // also folds -0 to 0
  // to_chars ignores LC_NUMERIC; snprintf would emit ',' under some locales.
  char buf[40];
  const auto res = std::to_chars(buf, buf + sizeof buf, v, std::chars_format::general, 9);
  return std::string(buf, res.ptr);
}

// A JSON string literal; malformed UTF-8 bytes become U+FFFD (the JSON chunk
// must be UTF-8).
std::string quote(const std::string &text) {
  const bool malformed = codec::utf8::firstInvalid(text) != std::string::npos;
  const std::string cleaned = malformed ? codec::utf8::sanitize(text) : std::string();
  const std::string &s = malformed ? cleaned : text;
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

std::string join(const std::vector<std::string> &parts) {
  std::string out;
  for (std::size_t i = 0; i < parts.size(); ++i) {
    if (i) out += ",";
    out += parts[i];
  }
  return out;
}

std::string array(std::initializer_list<double> values) {
  std::vector<std::string> parts;
  for (double v : values) parts.push_back(num(v));
  return "[" + join(parts) + "]";
}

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

int intern(std::vector<std::string> &list, const std::string &value) {
  auto it = std::find(list.begin(), list.end(), value);
  if (it == list.end()) it = list.insert(list.end(), value);
  return static_cast<int>(it - list.begin());
}

bool coreImageUrl(const std::string &url) {
  std::string path = url.substr(0, url.find_first_of("?#"));
  std::transform(path.begin(), path.end(), path.begin(),
                 [](unsigned char c) { return std::tolower(c); });
  return path.ends_with(".png") || path.ends_with(".jpg") || path.ends_with(".jpeg");
}

float perspectiveFov(float radians) {
  if (!std::isfinite(radians)) return std::numbers::pi_v<float> / 4;
  if (radians <= 0) return 1e-3f;
  if (radians >= std::numbers::pi_v<float>) return 3.14f;
  return radians;
}

// ---- a minimal PNG encoder (stored, i.e. uncompressed, deflate blocks) ----

std::uint32_t crc32(const unsigned char *data, std::size_t n,
                    std::uint32_t crc = 0) {
  static const auto table = [] {
    std::array<std::uint32_t, 256> t{};
    for (std::uint32_t i = 0; i < 256; ++i) {
      std::uint32_t c = i;
      for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
      t[i] = c;
    }
    return t;
  }();
  crc = ~crc;
  for (std::size_t i = 0; i < n; ++i) crc = table[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
  return ~crc;
}

void be32(std::string &out, std::uint32_t v) {
  for (int shift = 24; shift >= 0; shift -= 8)
    out += static_cast<char>((v >> shift) & 0xFF);
}

void pngChunk(std::string &out, const char *type, const std::string &body) {
  be32(out, static_cast<std::uint32_t>(body.size()));
  const std::string tagged = std::string(type, 4) + body;
  out += tagged;
  be32(out, crc32(reinterpret_cast<const unsigned char *>(tagged.data()),
                  tagged.size()));
}

// `pixels` holds height rows of width*components bytes, bottom row first (the
// X3D and TexturePixels convention); PNG wants the top row first. Returns ""
// when the dimensions and the data do not agree.
std::string encodePng(std::size_t width, std::size_t height, int components,
                      const unsigned char *pixels, std::size_t size) {
  if (width == 0 || height == 0 || components < 1 || components > 4 ||
      width > 0x7FFFFFFFu || height > 0x7FFFFFFFu)
    return {};
  const std::size_t stride = width * static_cast<std::size_t>(components);
  if (size / stride < height) return {};

  std::string raw; // filter byte 0 + row, top row first
  raw.reserve((stride + 1) * height);
  for (std::size_t y = height; y-- > 0;) {
    raw += '\0';
    raw.append(reinterpret_cast<const char *>(pixels + y * stride), stride);
  }
  std::string z = "\x78\x01"; // zlib header, no compression
  std::uint32_t a = 1, b = 0;  // adler32
  for (unsigned char c : raw) {
    a = (a + c) % 65521u;
    b = (b + a) % 65521u;
  }
  for (std::size_t at = 0; at < raw.size();) {
    const std::size_t n = std::min<std::size_t>(65535, raw.size() - at);
    z += static_cast<char>(at + n == raw.size() ? 1 : 0);
    z += static_cast<char>(n & 0xFF);
    z += static_cast<char>(n >> 8);
    z += static_cast<char>(~n & 0xFF);
    z += static_cast<char>((~n >> 8) & 0xFF);
    z.append(raw, at, n);
    at += n;
  }
  be32(z, (b << 16) | a);

  static const int colorType[] = {0, 0, 4, 2, 6}; // grey, grey+a, rgb, rgba
  std::string ihdr;
  be32(ihdr, static_cast<std::uint32_t>(width));
  be32(ihdr, static_cast<std::uint32_t>(height));
  ihdr += '\x08';
  ihdr += static_cast<char>(colorType[components]);
  ihdr.append(3, '\0'); // deflate, adaptive filtering, no interlace
  std::string png("\x89PNG\r\n\x1a\n", 8);
  pngChunk(png, "IHDR", ihdr);
  pngChunk(png, "IDAT", z);
  pngChunk(png, "IEND", {});
  return png;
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

// An SFNode field's value, or null when `n` has no SFNode field `name` (some
// nodes have an MFNode field of that name, e.g. RigidBody.geometry).
std::shared_ptr<X3DNode> sfNode(const X3DNode &n, const char *name) {
  for (const FieldInfo &f : n.fields())
    if (f.x3dName == name && f.type == X3DFieldType::SFNode && f.get)
      return geombounds::getNode(n, name);
  return nullptr;
}

// ---- interpolator sampling ----

// What an interpolator emits, as glTF sees it: a rotation is a quaternion.
enum class SampleKind { None, Scalar, Color, Vec3, Rotation };

// Samples of one interpolator: fractions (the X3D key domain) and values.
struct Samples {
  SampleKind kind = SampleKind::None;
  std::vector<float> fractions;
  std::vector<float> values;
};

// Steps per key interval when glTF's LINEAR between keys is not what the
// interpolator does (HSV colours, splines, squad) or the value is mapped
// non-linearly on the way to glTF.
constexpr int kSubsteps = 8;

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
      return squad ? squadOrientation(key, kv, f, normalize)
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

struct MeshAccessors {
  int position = -1, normal = -1, tangent = -1, color = -1, indices = -1;
  std::vector<int> texcoords;
  std::size_t triangles = 0;
};

class Writer {
public:
  Writer(const GltfWriteOptions &options, GltfWriteReport &report)
      : options_(options), report_(report) {}

  void add(const RenderItem &item) {
    if (item.geometry_ext.kind == Geometry::Kind::Packed) {
      ++report_.skippedPacked;
      return;
    }
    // §41 volumes have no glTF form; their box mesh is not content.
    if (item.volume) {
      ++report_.skippedVolumes;
      return;
    }
    // §40 particles change every tick; a static file has no form for them.
    if (item.particles) {
      ++report_.skippedParticles;
      return;
    }
    const MeshData &mesh = *item.mesh;
    if (mesh.positions.empty() || mesh.indices.empty()) {
      ++report_.skippedEmpty;
      return;
    }
    if (item.shaderProgram) ++report_.droppedShaders;
    if (item.skin && item.skin->binding && !item.skin->binding->empty()) {
      if (addSkinned(item)) return;
      ++report_.staticSkins;
    }

    const MeshAccessors &acc = accessorsFor(item.mesh);
    const int material =
        materialFor(item.material, mesh, acc, materialNodeOf(item));
    // Morph targets of an animated geometry, when they fit this mesh.
    const X3DNode *geometry = geometryNodeOf(item);
    const GltfMorph *morph = nullptr;
    if (const auto m = morphs_.find(geometry);
        m != morphs_.end() &&
        m->second->targets.front().positions.size() == mesh.positions.size() &&
        (!m->second->segment ||
         std::find(item.path.begin(), item.path.end(), m->second->segment) !=
             item.path.end()))
      morph = m->second;
    // Morph targets carry this placement's TextureTransform, which lives on
    // the appearance, so a morphed mesh is only shared by one appearance.
    const X3DNode *appearance = nullptr;
    if (morph && !item.path.empty() && item.path.back())
      appearance = sfNode(*item.path.back(), "appearance").get();
    const auto key = std::make_tuple(item.mesh.get(), material, appearance);
    auto found = meshIndex_.find(key);
    if (found == meshIndex_.end()) {
      std::vector<std::string> attrs{"\"POSITION\":" +
                                     std::to_string(acc.position)};
      if (acc.normal >= 0)
        attrs.push_back("\"NORMAL\":" + std::to_string(acc.normal));
      if (acc.tangent >= 0)
        attrs.push_back("\"TANGENT\":" + std::to_string(acc.tangent));
      for (std::size_t i = 0; i < acc.texcoords.size(); ++i)
        attrs.push_back("\"TEXCOORD_" + std::to_string(i) +
                        "\":" + std::to_string(acc.texcoords[i]));
      if (acc.color >= 0)
        attrs.push_back("\"COLOR_0\":" + std::to_string(acc.color));
      const int mode = mesh.topology == Topology::Triangles ? 4
                       : mesh.topology == Topology::Lines ? 1 : 0;
      std::string targets, weights;
      if (mesh.splats) {
        const std::vector<std::string> &splat = splatAttributes(item.mesh);
        attrs.insert(attrs.end(), splat.begin(), splat.end());
        targets = ",\"extensions\":{\"KHR_gaussian_splatting\":{\"kernel\":\"ellipse\","
                  "\"colorSpace\":\"" +
                  std::string(mesh.splats->linearColor ? "lin_rec709_display"
                                                       : "srgb_rec709_display") +
                  "\"}}";
        usesSplats_ = true;
        ++report_.splats;
      }
      if (morph) {
        const std::vector<std::string> &t = targetsFor(item, *morph, acc);
        targets = ",\"targets\":[" + join(t) + "]";
        std::vector<std::string> w(t.size(), "0");
        if (morph->weights.size() == t.size())
          for (std::size_t k = 0; k < t.size(); ++k) w[k] = num(morph->weights[k]);
        weights = ",\"weights\":[" + join(w) + "]";
      }
      meshes_.push_back("{\"primitives\":[{\"attributes\":{" + join(attrs) +
                        "},\"indices\":" + std::to_string(acc.indices) +
                        ",\"material\":" + std::to_string(material) +
                        ",\"mode\":" + std::to_string(mode) + targets + "}]" +
                        weights + "}");
      found = meshIndex_.emplace(key, static_cast<int>(meshes_.size()) - 1)
                  .first;
    }

    std::string node = "{\"mesh\":" + std::to_string(found->second);
    std::string name;
    for (const X3DNode *n : item.path)
      if (n && !n->getDEF().empty()) name = n->getDEF();
    if (!name.empty()) node += ",\"name\":" + quote(name);

    // Without an animated Transform above it the item is a root carrying its
    // world matrix. Under one, it hangs off that Transform's node with
    // whatever is left of its world matrix, so the composed matrix is still
    // exactly item.worldTransform at export time.
    Mat4 below = Mat4::identity();
    const int parent = contentParent(item.path, below);
    const Mat4 local =
        parent < 0 ? item.worldTransform : below.inverse() * item.worldTransform;
    if (!isIdentity(local)) node += "," + matrixJson(local);
    const int index = attach(parent, node);
    if (morph) morphNodes_[geometry].push_back(index);
    ++itemNodes_;
    report_.triangles += acc.triangles;
  }

  void setMorphs(const std::vector<GltfMorph> &morphs) {
    for (const GltfMorph &m : morphs)
      if (m.geometry && !m.targets.empty()) morphs_[m.geometry] = &m;
  }

  void setEnvironment(const GltfSceneExtras &extras) {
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

  void addFogScopes(const std::vector<LocalFogDesc> &fogs) {
    for (const LocalFogDesc &fog : fogs) {
      if (!fog.scopePath.empty() && fogScopes_.at(fog.scopePath).node < 0) {
        Mat4 below;
        contentParent(fog.scopePath, below);
      }
    }
  }

  // Keep the humanoid and palette joints of every skinned item as glTF
  // nodes, before any item is placed, so rigid parts and skins hang from
  // the same joint nodes.
  void prepareSkins(const std::vector<const RenderItem *> &items) {
    for (const RenderItem *item : items) {
      if (!item || !item->skin || !item->skin->binding) continue;
      const hanim::SkinBinding &b = *item->skin->binding;
      if (b.empty() || !b.humanoid) continue;
      keptTransforms_.insert(b.humanoid);
      keptTransforms_.insert(b.joints.begin(), b.joints.end());
      // Any Transform inside skin is part of this placement's frame, shared
      // by the rigid vertices and the real joints.
      auto humanoid = std::find(item->path.begin(), item->path.end(), b.humanoid);
      for (auto p = humanoid; p != item->path.end(); ++p)
        if (TransformSystem::isTransform(*p)) keptTransforms_.insert(*p);
    }
  }

  // Every node below `humanoid`'s skeleton, as the chain from the skeleton
  // root down to it (the path the extractor walks; the first chain wins).
  const std::unordered_map<const X3DNode *, PathKey> &
  skeletonOf(const X3DNode *humanoid) {
    if (const auto found = skeletons_.find(humanoid); found != skeletons_.end())
      return found->second;
    auto &out = skeletons_[humanoid];
    PathKey chain;
    std::function<void(const X3DNode *)> rec = [&](const X3DNode *n) {
      if (!n || chain.size() >= kMaxNestingDepth || out.count(n)) return;
      chain.push_back(n);
      out.emplace(n, chain);
      forEachChildNode(*n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
        if (f.x3dName == "children") rec(c.get());
      });
      chain.pop_back();
    };
    forEachChildNode(*humanoid, [&](const FieldInfo &f,
                                    const std::shared_ptr<X3DNode> &c) {
      if (f.x3dName == "skeleton") rec(c.get());
    });
    return out;
  }

  static const std::string &jointName(const HAnimJoint &joint) {
    return joint.getName().empty() ? joint.getDEF() : joint.getName();
  }

  // The glTF skin of one placement of a humanoid's skin (`frame`: the
  // shape's ancestors). Joint 0 is a node with the frame's world matrix and
  // an identity inverse bind, for vertices no joint weights; joint j+1 is
  // palette joint j with B_j^-1 from the binding.
  int skinFor(const hanim::SkinBinding &b, const PathKey &frame) {
    const auto key = std::make_pair(&b, frame);
    if (const auto found = skinIndex_.find(key); found != skinIndex_.end())
      return found->second;
    Mat4 below = Mat4::identity();
    const int anchor = contentParent(frame, below);
    auto &marker = skinMarkers_[anchor];
    marker.humanoid = dynamic_cast<const HAnimHumanoid *>(b.humanoid);
    std::vector<std::string> joints{std::to_string(anchor)};
    const Mat4 identity = Mat4::identity();
    std::vector<float> inverse(identity.m.begin(), identity.m.end());
    const auto &skeleton = skeletonOf(b.humanoid);
    for (std::size_t j = 0; j < b.joints.size(); ++j) {
      PathKey path = frame;
      if (const auto chain = skeleton.find(b.joints[j]); chain != skeleton.end())
        path.insert(path.end(), chain->second.begin(), chain->second.end());
      else
        path.push_back(b.joints[j]); // posed alone, as evaluatePose does
      const int node = contentParent(path, below);
      joints.push_back(std::to_string(node));
      marker.jointNames.emplace(node, jointName(dynamic_cast<const HAnimJoint &>(*b.joints[j])));
      const Mat4 &m = j < b.inverseBind.size() ? b.inverseBind[j] : Mat4::identity();
      inverse.insert(inverse.end(), m.m.begin(), m.m.end());
    }
    std::string json = "{";
    if (!b.humanoid->getDEF().empty())
      json += "\"name\":" + quote(b.humanoid->getDEF()) + ",";
    json += "\"skeleton\":" + std::to_string(anchor) +
            ",\"joints\":[" + join(joints) + "],\"inverseBindMatrices\":" +
            std::to_string(floatAccessor(inverse, 16, "MAT4", false, 0)) + "}";
    skins_.push_back(json);
    report_.skins = skins_.size();
    return skinIndex_.emplace(key, static_cast<int>(skins_.size()) - 1).first->second;
  }

  // A skinned item as a glTF skinned mesh: the binding's bind-pose
  // coordinates and normals, JOINTS_n/WEIGHTS_n from its influences (every
  // influence, four per set), and its Joint displacers as morph targets.
  // glTF composes joint world * inverse bind, which is the humanoid's world
  // matrix times D_j = C_j B_j^-1, so the posed mesh matches deformedMesh().
  // False when the corners do not map to skin coordinates.
  bool addSkinned(const RenderItem &item) {
    const hanim::SkinBinding &b = *item.skin->binding;
    const MeshData &mesh = *item.mesh;
    const std::size_t n = mesh.positions.size();
    if (item.path.size() < 2) return false;
    const auto leaf = item.path.end() - 1;
    const auto humanoid = std::find(item.path.begin(), leaf, b.humanoid);
    if (mesh.sourceCoordIndex.size() != n || !dynamic_cast<const HAnimHumanoid *>(b.humanoid) ||
        b.influenceOffset.size() != b.bindPositions.size() + 1 ||
        humanoid == leaf ||
        std::any_of(b.joints.begin(), b.joints.end(), [](const X3DNode *joint) {
          return !dynamic_cast<const HAnimJoint *>(joint);
        }))
      return false;
    for (std::uint32_t source : mesh.sourceCoordIndex)
      if (source >= b.bindPositions.size()) return false;

    // Match the full instance path used by contentParent, including groups
    // above the last transform. Sibling shapes in that frame share one skin.
    auto end = leaf;
    while (end > humanoid + 1 && !TransformSystem::isTransform(*(end - 1))) --end;
    const PathKey frame(item.path.begin(), end);
    const int skin = skinFor(b, frame);
    const auto meshKey = std::make_pair(item.mesh.get(), &b);
    auto bound = skinMeshes_.find(meshKey);
    if (bound == skinMeshes_.end()) {
      auto bind = std::make_shared<MeshData>(mesh);
      for (std::size_t i = 0; i < n; ++i)
        bind->positions[i] = b.bindPositions[mesh.sourceCoordIndex[i]];
      if (!b.bindNormals.empty() && mesh.sourceNormalIndex.size() == n &&
          bind->normals.size() == n)
        for (std::size_t i = 0; i < n; ++i)
          if (mesh.sourceNormalIndex[i] < b.bindNormals.size())
            bind->normals[i] = b.bindNormals[mesh.sourceNormalIndex[i]];
      bound = skinMeshes_.emplace(meshKey, SkinMesh{MeshRef(std::move(bind)), {}, {}}).first;
      SkinMesh &sm = bound->second;
      sm.attributes = skinAttributes(b, mesh.sourceCoordIndex);
      sm.targets = displacerTargets(b, mesh.sourceCoordIndex);
    }
    const SkinMesh &sm = bound->second;
    const MeshAccessors &acc = accessorsFor(sm.mesh);
    const int material = materialFor(item.material, *sm.mesh, acc, materialNodeOf(item));
    const auto key = std::make_tuple(sm.mesh.get(), material);
    auto found = skinMeshIndex_.find(key);
    if (found == skinMeshIndex_.end()) {
      std::vector<std::string> attrs{"\"POSITION\":" + std::to_string(acc.position)};
      if (acc.normal >= 0) attrs.push_back("\"NORMAL\":" + std::to_string(acc.normal));
      if (acc.tangent >= 0) attrs.push_back("\"TANGENT\":" + std::to_string(acc.tangent));
      for (std::size_t i = 0; i < acc.texcoords.size(); ++i)
        attrs.push_back("\"TEXCOORD_" + std::to_string(i) +
                        "\":" + std::to_string(acc.texcoords[i]));
      if (acc.color >= 0) attrs.push_back("\"COLOR_0\":" + std::to_string(acc.color));
      attrs.insert(attrs.end(), sm.attributes.begin(), sm.attributes.end());
      const int mode = sm.mesh->topology == Topology::Triangles ? 4
                       : sm.mesh->topology == Topology::Lines ? 1 : 0;
      std::string targets, weights;
      if (!sm.targets.empty()) {
        targets = ",\"targets\":[" + join(sm.targets) + "]";
        std::vector<std::string> w;
        w.reserve(b.displacers.size());
        for (const hanim::JointDisplacer &d : b.displacers)
          w.push_back(num(geombounds::getField<float>(*d.node, "weight", 0.0f)));
        weights = ",\"weights\":[" + join(w) + "]";
      }
      meshes_.push_back("{\"primitives\":[{\"attributes\":{" + join(attrs) +
                        "},\"indices\":" + std::to_string(acc.indices) +
                        ",\"material\":" + std::to_string(material) +
                        ",\"mode\":" + std::to_string(mode) + targets + "}]" +
                        weights + "}");
      found = skinMeshIndex_.emplace(key, static_cast<int>(meshes_.size()) - 1).first;
    }

    // glTF ignores a skinned mesh node's transform. Keep the scope if it
    // carries a LocalFog, even though the mesh pose comes from its joints.
    std::string node = "{\"mesh\":" + std::to_string(found->second) +
                       ",\"skin\":" + std::to_string(skin);
    std::string name;
    for (const X3DNode *p : item.path)
      if (p && !p->getDEF().empty()) name = p->getDEF();
    if (!name.empty()) node += ",\"name\":" + quote(name);
    int parent = -1;
    if (!fogScopes_.empty()) {
      PathKey scope = item.path;
      while (!scope.empty() && !fogScopes_.count(scope)) scope.pop_back();
      if (!scope.empty()) {
        Mat4 below;
        parent = contentParent(scope, below);
      }
    }
    const int index = attach(parent, node);
    if (!sm.targets.empty()) {
      skinMeshNodes_[b.humanoid].push_back(index);
      for (std::size_t d = 0; d < b.displacers.size(); ++d)
        skinDisplacers_[b.displacers[d].node] = {&b, d};
    }
    ++itemNodes_;
    report_.triangles += acc.triangles;
    return true;
  }

  // KHR_gaussian_splatting attributes ("NAME":accessor) of a splat mesh:
  // SCALE, ROTATION, OPACITY and the coefficients of every complete degree.
  const std::vector<std::string> &splatAttributes(const MeshRef &mesh) {
    auto found = splatAttributes_.find(mesh.get());
    if (found != splatAttributes_.end()) return found->second;
    const SplatData &s = *mesh->splats;
    const std::string prefix = "\"KHR_gaussian_splatting:";
    std::vector<std::string> attrs;
    std::vector<float> data;
    for (const SFVec3f &v : s.scales) data.insert(data.end(), {v.x, v.y, v.z});
    attrs.push_back(prefix + "SCALE\":" + std::to_string(floatAccessor(data, 3, "VEC3", false)));
    data.clear();
    for (const SFVec4f &q : s.rotations) data.insert(data.end(), {q.x, q.y, q.z, q.w});
    attrs.push_back(prefix + "ROTATION\":" +
                    std::to_string(floatAccessor(data, 4, "VEC4", false)));
    attrs.push_back(prefix + "OPACITY\":" +
                    std::to_string(floatAccessor(s.opacities, 1, "SCALAR", false)));
    const std::size_t per = s.coefficientsPerSplat();
    for (int l = 0; l <= s.shDegree; ++l)
      for (int n = 0; n <= 2 * l; ++n) {
        const std::size_t k = static_cast<std::size_t>(l * l + n);
        data.clear();
        for (std::size_t i = 0; i < s.count(); ++i) {
          const SFVec3f &c = s.sh[i * per + k];
          data.insert(data.end(), {c.x, c.y, c.z});
        }
        attrs.push_back(prefix + "SH_DEGREE_" + std::to_string(l) + "_COEF_" +
                        std::to_string(n) + "\":" +
                        std::to_string(floatAccessor(data, 3, "VEC3", false)));
      }
    return splatAttributes_.emplace(mesh.get(), std::move(attrs)).first->second;
  }

  // JOINTS_n / WEIGHTS_n attributes ("NAME":accessor) for corners mapped to
  // skin coordinates by `sources`. Joint 0 holds unweighted vertices.
  std::vector<std::string> skinAttributes(const hanim::SkinBinding &b,
                                          const std::vector<std::uint32_t> &sources) {
    std::size_t width = 1;
    for (std::uint32_t s : sources)
      width = std::max<std::size_t>(width, b.influenceOffset[s + 1] - b.influenceOffset[s]);
    const std::size_t sets = (width + 3) / 4;
    const bool wide = b.joints.size() + 1 > 256;
    std::vector<std::string> out;
    for (std::size_t set = 0; set < sets; ++set) {
      std::vector<std::uint16_t> joints;
      std::vector<float> weights;
      for (std::uint32_t s : sources) {
        const std::uint32_t begin = b.influenceOffset[s], end = b.influenceOffset[s + 1];
        for (std::size_t k = 0; k < 4; ++k) {
          const std::size_t at = set * 4 + k;
          if (begin == end) {
            joints.push_back(0);
            weights.push_back(at == 0 ? 1.0f : 0.0f);
          } else if (begin + at < end && b.influences[begin + at].joint < b.joints.size()) {
            joints.push_back(static_cast<std::uint16_t>(b.influences[begin + at].joint + 1));
            weights.push_back(b.influences[begin + at].weight);
          } else {
            joints.push_back(0);
            weights.push_back(0.0f);
          }
        }
      }
      int v;
      if (wide) {
        v = view(joints.data(), joints.size() * sizeof(std::uint16_t), kArrayBuffer);
      } else {
        std::vector<std::uint8_t> narrow;
        narrow.reserve(joints.size());
        for (std::uint16_t j : joints) narrow.push_back(static_cast<std::uint8_t>(j));
        v = view(narrow.data(), narrow.size(), kArrayBuffer);
      }
      accessors_.push_back("{\"bufferView\":" + std::to_string(v) +
                           ",\"componentType\":" + (wide ? "5123" : "5121") +
                           ",\"count\":" + std::to_string(sources.size()) +
                           ",\"type\":\"VEC4\"}");
      out.push_back("\"JOINTS_" + std::to_string(set) +
                    "\":" + std::to_string(accessors_.size() - 1));
      out.push_back("\"WEIGHTS_" + std::to_string(set) + "\":" +
                    std::to_string(floatAccessor(weights, 4, "VEC4", false)));
    }
    return out;
  }

  // One morph target per Joint displacer. X3D adds weight * C_owner *
  // displacement after skinning; a glTF target is added before, so the
  // offset is stored as B_owner * displacement, which skinning turns into
  // C_owner * displacement for a vertex the owning joint fully weights.
  std::vector<std::string> displacerTargets(const hanim::SkinBinding &b,
                                            const std::vector<std::uint32_t> &sources) {
    std::vector<std::string> out;
    for (const hanim::JointDisplacer &d : b.displacers) {
      std::vector<SFVec3f> offset(b.bindPositions.size(), SFVec3f{0, 0, 0});
      const Mat4 bind = d.joint < b.inverseBind.size() ? b.inverseBind[d.joint].inverse()
                                                       : Mat4::identity();
      for (std::size_t k = 0; k < d.index.size() && k < d.displacement.size(); ++k) {
        if (d.index[k] >= offset.size()) continue;
        const SFVec3f v = bind.transformDirection(d.displacement[k]);
        SFVec3f &o = offset[d.index[k]];
        o = {o.x + v.x, o.y + v.y, o.z + v.z};
      }
      std::vector<float> flat;
      for (std::uint32_t s : sources) {
        const SFVec3f &o = offset[s];
        flat.insert(flat.end(), {std::isfinite(o.x) ? o.x : 0.0f,
                                 std::isfinite(o.y) ? o.y : 0.0f,
                                 std::isfinite(o.z) ? o.z : 0.0f});
      }
      out.push_back("{\"POSITION\":" +
                    std::to_string(floatAccessor(flat, 3, "VEC3", true)) + "}");
    }
    return out;
  }

  // Declare the animations before any item is added: their targets decide
  // which Transforms are kept as nodes.
  void setAnimations(const std::vector<GltfAnimation> &animations) {
    animations_ = &animations;
    for (const GltfAnimation &animation : animations)
      for (const GltfAnimationChannel &channel : animation.channels) {
        if (!channel.target) continue;
        animatedFields_[channel.target].insert(channel.field);
        // Nodes whose own glTF node moves: Transforms, viewpoints and lights
        // with a translation/rotation/scale channel, and Transforms whose
        // centre or scaleOrientation moves.
        if ((channel.path != GltfAnimationChannel::Path::Property &&
             channel.path != GltfAnimationChannel::Path::Weights) ||
            channel.field == "center" || channel.field == "scaleOrientation")
          animatedTargets_.insert(channel.target);
      }
  }

  void add(const LightDesc &light) {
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

  void add(const GltfCamera &camera) {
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

  /// Bytes of the binary chunk so far.
  std::size_t binaryBytes() const { return binBytes_; }

  std::string finish() {
    writeAnimations();
    if (cameras_.size() > 1 && (!fogScopes_.empty() || !animatedTargets_.empty() ||
                                !keptTransforms_.empty()))
      prioritizeCamera();
    report_.nodes = itemNodes_;
    report_.lights = lights_.size();
    report_.cameras = cameras_.size();
    // Several bindings may share a frame. Its single marker names the union
    // of their palettes, while each skin keeps its own inverse bind accessor.
    for (const auto &[anchor, marker] : skinMarkers_) {
      const auto &humanoid = *marker.humanoid;
      std::vector<std::string> names, info;
      for (const auto &[node, name] : marker.jointNames)
        names.push_back(quote(std::to_string(node)) + ":" + quote(name));
      for (const auto &entry : humanoid.getInfo()) info.push_back(quote(entry));
      const std::string hanim =
          "\"hanim\":{\"name\":" + quote(humanoid.getName()) +
          ",\"loa\":" + std::to_string(humanoid.getLoa()) +
          ",\"version\":" + quote(to_string(humanoid.getVersion())) +
          ",\"info\":[" + join(info) + "],\"skeletalConfiguration\":" +
          quote(humanoid.getSkeletalConfiguration()) + ",\"jointNames\":{" + join(names) + "}}";
      // A LocalFog scope node already holds extras.x3d; share that object.
      std::string &body = nodes_[static_cast<std::size_t>(anchor)].body;
      static constexpr std::string_view kX3dExtras = "\"extras\":{\"x3d\":{";
      if (const auto at = body.find(kX3dExtras); at != std::string::npos)
        body.insert(at + kX3dExtras.size(), hanim + ",");
      else
        body += ",\"extras\":{\"x3d\":{" + hanim + "}}";
    }
    std::vector<std::string> nodes;
    for (const Node &n : nodes_) {
      std::string json = n.body;
      if (!n.children.empty()) {
        std::vector<std::string> kids;
        kids.reserve(n.children.size());
        for (int c : n.children) kids.push_back(std::to_string(c));
        json += ",\"children\":[" + join(kids) + "]";
      }
      nodes.push_back(json + "}");
    }
    report_.meshes = meshes_.size();
    report_.materials = materials_.size();
    report_.textures = textures_.size();

    std::vector<std::string> top;
    top.push_back("\"asset\":{\"version\":\"2.0\",\"generator\":" +
                  quote(options_.generator) + "}");
    std::vector<std::string> used;
    if (usesUnlit_) used.push_back("\"KHR_materials_unlit\"");
    if (usesPointer_) used.push_back("\"KHR_animation_pointer\"");
    if (usesSplats_) used.push_back("\"KHR_gaussian_splatting\"");
    if (!lights_.empty()) used.push_back("\"KHR_lights_punctual\"");
    if (!used.empty())
      top.push_back("\"extensionsUsed\":[" + join(used) + "]");
    if (!lights_.empty())
      top.push_back("\"extensions\":{\"KHR_lights_punctual\":{\"lights\":[" +
                    join(lights_) + "]}}");
    std::vector<std::string> roots;
    roots.reserve(roots_.size());
    for (int r : roots_) roots.push_back(std::to_string(r));
    top.push_back("\"scene\":0");
    std::vector<std::string> scene;
    if (!roots.empty()) scene.push_back("\"nodes\":[" + join(roots) + "]");
    if (!sceneExtras_.empty())
      scene.push_back("\"extras\":{\"x3d\":{" + join(sceneExtras_) + "}}");
    top.push_back("\"scenes\":[{" + join(scene) + "}]");
    auto section = [&](const char *name, const std::vector<std::string> &v) {
      if (!v.empty())
        top.push_back(std::string("\"") + name + "\":[" + join(v) + "]");
    };
    section("nodes", nodes);
    section("meshes", meshes_);
    section("skins", skins_);
    section("materials", materials_);
    section("textures", textures_);
    section("images", images_);
    section("samplers", samplers_);
    section("cameras", cameras_);
    section("animations", animationJson_);
    section("accessors", accessors_);
    section("bufferViews", views_);
    if (binBytes_)
      top.push_back("\"buffers\":[{\"byteLength\":" +
                    std::to_string(binBytes_) + "}]");
    std::string json = "{" + join(top) + "}";
    while (json.size() % 4) json += ' ';

    std::string out;
    auto u32 = [&](std::size_t v) {
      const std::uint32_t x = static_cast<std::uint32_t>(v);
      const unsigned char b[4] = {
          static_cast<unsigned char>(x), static_cast<unsigned char>(x >> 8),
          static_cast<unsigned char>(x >> 16),
          static_cast<unsigned char>(x >> 24)};
      out.append(reinterpret_cast<const char *>(b), 4);
    };
    const std::size_t total =
        12 + 8 + json.size() + (binBytes_ ? 8 + binBytes_ : 0);
    out.reserve(total);
    u32(0x46546C67); // "glTF"
    u32(2);
    u32(total);
    u32(json.size());
    u32(0x4E4F534A); // "JSON"
    out += json;
    if (binBytes_) {
      u32(binBytes_);
      u32(0x004E4942); // "BIN\0"
      for (const std::string &chunk : binChunks_) out += chunk;
    }
    return out;
  }

private:
  // Keep neighbouring small views together without repeatedly moving the
  // entire BIN chunk as it grows. Large views get their own storage.
  std::size_t appendBinary(const void *data, std::size_t bytes) {
    const std::size_t offset = binBytes_;
    if (!bytes) return offset;
    const std::size_t padding = (4 - bytes % 4) % 4;
    const std::size_t padded = bytes + padding;
    if (padded > std::string{}.max_size() - offset)
      throw std::length_error("glTF: binary chunk too large");
    constexpr std::size_t chunkSize = 128 * 1024;
    if (binChunks_.empty() || binChunks_.back().size() + padded > chunkSize)
      binChunks_.emplace_back();
    std::string &chunk = binChunks_.back();
    if (padding) chunk.reserve(chunk.size() + padded);
    chunk.append(static_cast<const char *>(data), bytes);
    chunk.append(padding, '\0');
    binBytes_ += padded;
    return offset;
  }

  // Append little-endian floats / uint32s as a 4-byte-aligned buffer view.
  // `target` 0 marks data that is not vertex data (animation samples).
  int view(const void *data, std::size_t bytes, int target) {
    const std::size_t offset = appendBinary(data, bytes);
    views_.push_back("{\"buffer\":0,\"byteOffset\":" + std::to_string(offset) +
                     ",\"byteLength\":" + std::to_string(bytes) +
                     (target ? ",\"target\":" + std::to_string(target) : "") +
                     "}");
    return static_cast<int>(views_.size()) - 1;
  }

  // Add a node under `parent` (-1: a scene root) and return its index.
  int attach(int parent, const std::string &body) {
    nodes_.push_back(Node{body, {}, parent});
    const int index = static_cast<int>(nodes_.size()) - 1;
    if (parent < 0) roots_.push_back(index);
    else nodes_[static_cast<std::size_t>(parent)].children.push_back(index);
    return index;
  }

  // The importer binds in scene traversal order. Keep camera zero first
  // even when an earlier item's fog scope or animation frame placed its parent.
  void prioritizeCamera() {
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
  int frameNode(int parent, const Mat4 &below, const PathKey &path) {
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
  void registerTarget(const X3DNode *target, int node) {
    TransformInstance inst;
    inst.trs = inst.scale = inst.tail = node;
    inst.after = Mat4::identity();
    targetInstances_[target].push_back(inst);
  }

  // An identity node keeps a LocalFog scope in the flattened hierarchy.
  int fogParent(const PathKey &path, int parent) {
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
  int contentParent(const PathKey &path, Mat4 &below, bool *retainedFrame = nullptr) {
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

  bool fieldAnimated(const X3DNode *node, const char *field) const {
    if (!node) return false;
    const auto found = animatedFields_.find(node);
    return found != animatedFields_.end() && found->second.count(field);
  }

  // The X3D material node of an item's shape, or null.
  static const X3DNode *materialNodeOf(const RenderItem &item) {
    if (item.path.empty() || !item.path.back()) return nullptr;
    const auto appearance = sfNode(*item.path.back(), "appearance");
    if (!appearance) return nullptr;
    return sfNode(*appearance, "material").get();
  }

  static const X3DNode *geometryNodeOf(const RenderItem &item) {
    if (item.path.empty() || !item.path.back()) return nullptr;
    return sfNode(*item.path.back(), "geometry").get();
  }

  // Return a copy with the animated fields applied for the morph sample.
  static std::shared_ptr<X3DNode>
  textureAppearanceAt(const std::shared_ptr<X3DNode> &appearance,
                      const std::vector<GltfTextureFieldValue> &fields) {
    if (!appearance || fields.empty()) return appearance;
    std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> cloneMap;
    const auto clone = deepClone(appearance, cloneMap);
    if (!clone) return appearance;
    for (const GltfTextureFieldValue &v : fields) {
      const auto node = cloneMap.find(v.node);
      if (node == cloneMap.end() || !node->second) continue;
      for (const FieldInfo &f : node->second->fields())
        if (f.x3dName == v.field && f.set) f.set(*node->second, v.value);
    }
    return clone;
  }

  // The morph targets of `item`'s mesh as glTF target objects: each a
  // difference from the base mesh in the attributes the base mesh has. The
  // base mesh has the placement's TextureTransform baked in, so each target
  // gets it too, at that target's animated values.
  const std::vector<std::string> &targetsFor(const RenderItem &item,
                                             const GltfMorph &morph,
                                             const MeshAccessors &acc) {
    std::shared_ptr<X3DNode> appearance;
    if (!item.path.empty() && item.path.back())
      appearance = sfNode(*item.path.back(), "appearance");
    const auto cacheKey = std::make_pair(item.mesh.get(), appearance.get());
    auto found = morphTargets_.find(cacheKey);
    if (found != morphTargets_.end()) return found->second;
    const MeshData &base = *item.mesh;
    const std::size_t n = base.positions.size();
    auto finite = [](float v) { return std::isfinite(v) ? v : 0.0f; };
    auto unitNormal = [](const SFVec3f &v) {
      const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (len > 1e-20f && std::isfinite(len))
        return SFVec3f{v.x / len, v.y / len, v.z / len};
      return SFVec3f{0, 0, 1};
    };
    std::vector<std::string> out;
    std::vector<float> flat;
    static const std::vector<GltfTextureFieldValue> kNoFields;
    for (std::size_t k = 0; k < morph.targets.size(); ++k) {
      MeshData target = morph.targets[k];
      const auto animatedAppearance = textureAppearanceAt(
          appearance, k < morph.textureFields.size() ? morph.textureFields[k] : kNoFields);
      auto material = materialOf(animatedAppearance.get());
      for (auto *side = &material; side; side = side->backMaterial.get())
        enrichTextureRefs(side->textures, morph.geometry, animatedAppearance.get());
      bakeTextureCoordinates(target,
          planTextureCoordinateBake(target, material, animatedAppearance.get()));
      std::vector<std::string> attrs;
      flat.clear();
      for (std::size_t i = 0; i < n; ++i) {
        const SFVec3f &a = base.positions[i], &b = target.positions[i];
        flat.insert(flat.end(), {finite(b.x) - finite(a.x), finite(b.y) - finite(a.y),
                                 finite(b.z) - finite(a.z)});
      }
      // POSITION accessors, targets included, need bounds.
      attrs.push_back("\"POSITION\":" + std::to_string(floatAccessor(flat, 3, "VEC3", true)));
      if (acc.normal >= 0 && target.normals.size() == n) {
        flat.clear();
        for (std::size_t i = 0; i < n; ++i) {
          const SFVec3f a = unitNormal(base.normals[i]), b = unitNormal(target.normals[i]);
          flat.insert(flat.end(), {b.x - a.x, b.y - a.y, b.z - a.z});
        }
        attrs.push_back("\"NORMAL\":" + std::to_string(floatAccessor(flat, 3, "VEC3", false)));
      }
      for (std::size_t set = 0; set < acc.texcoords.size(); ++set) {
        const std::vector<SFVec2f> &a = set ? base.texcoordSets[set] : base.texcoords;
        const std::vector<SFVec2f> *b =
            set ? (set < target.texcoordSets.size() ? &target.texcoordSets[set] : nullptr)
                : &target.texcoords;
        if (!b || b->size() != n || a.size() != n) continue;
        flat.clear();
        for (std::size_t i = 0; i < n; ++i)
          // t is flipped to glTF's top-left origin, so its difference is too.
          flat.insert(flat.end(), {finite((*b)[i].x) - finite(a[i].x),
                                   finite(a[i].y) - finite((*b)[i].y)});
        attrs.push_back("\"TEXCOORD_" + std::to_string(set) +
                        "\":" + std::to_string(floatAccessor(flat, 2, "VEC2", false)));
      }
      out.push_back("{" + join(attrs) + "}");
    }
    return morphTargets_.emplace(cacheKey, std::move(out)).first->second;
  }

  // ---- animation ----

  // One output sampler's keyframes: times may repeat (an X3D jump).
  struct Keys {
    std::vector<float> times;
    std::vector<float> values;
    std::size_t width = 0;
    bool rotation = false; // unit quaternions, kept in one hemisphere
    bool step = false;     // glTF STEP: each key holds until the next
  };

  // The union of the channels' times, each repeated time once per side of
  // the jump: (time, right side?).
  static std::vector<std::pair<float, bool>>
  timeline(const std::vector<const GltfAnimationChannel *> &channels,
           bool densify) {
    std::vector<float> all;
    std::set<float> jumps;
    for (const GltfAnimationChannel *ch : channels) {
      all.insert(all.end(), ch->times.begin(), ch->times.end());
      for (std::size_t i = 1; i < ch->times.size(); ++i)
        if (ch->times[i] == ch->times[i - 1]) jumps.insert(ch->times[i]);
    }
    std::sort(all.begin(), all.end());
    all.erase(std::unique(all.begin(), all.end()), all.end());
    std::vector<std::pair<float, bool>> out;
    for (std::size_t i = 0; i < all.size(); ++i) {
      out.emplace_back(all[i], false);
      if (jumps.count(all[i])) out.emplace_back(all[i], true);
      if (densify && i + 1 < all.size())
        for (int k = 1; k < kSubsteps; ++k)
          out.emplace_back(all[i] + (all[i + 1] - all[i]) * float(k) / kSubsteps,
                           false);
    }
    return out;
  }

  // A channel's value at `time` (`right`: after a jump there), linear between
  // keys, spherical for quaternions, held before the first and after the last.
  static void valueAt(const GltfAnimationChannel &ch, std::size_t width,
                      bool rotation, float time, bool right, float *out) {
    const std::vector<float> &t = ch.times;
    const auto lo = std::lower_bound(t.begin(), t.end(), time);
    const auto hi = std::upper_bound(t.begin(), t.end(), time);
    std::size_t at;
    if (lo != hi) {
      at = static_cast<std::size_t>((right ? hi - 1 : lo) - t.begin());
    } else if (hi == t.begin()) {
      at = 0;
    } else if (hi == t.end()) {
      at = t.size() - 1;
    } else if (ch.step) {
      at = static_cast<std::size_t>(hi - t.begin()) - 1;
    } else {
      const std::size_t i = static_cast<std::size_t>(hi - t.begin()) - 1;
      const float u = (time - t[i]) / (t[i + 1] - t[i]);
      const float *a = &ch.values[i * width], *b = &ch.values[(i + 1) * width];
      if (!rotation) {
        for (std::size_t k = 0; k < width; ++k) out[k] = a[k] + (b[k] - a[k]) * u;
        return;
      }
      const Quat q = slerp(Quat{a[0], a[1], a[2], a[3]}, Quat{b[0], b[1], b[2], b[3]}, u);
      out[0] = float(q.x); out[1] = float(q.y); out[2] = float(q.z); out[3] = float(q.w);
      return;
    }
    for (std::size_t k = 0; k < width; ++k) out[k] = ch.values[at * width + k];
  }

  // Sample `fn(time, right, out)` over the channels' common timeline.
  template <typename Fn>
  static Keys resample(const std::vector<const GltfAnimationChannel *> &channels,
                       std::size_t width, bool rotation, bool densify, Fn fn) {
    Keys keys;
    keys.width = width;
    keys.rotation = rotation;
    keys.step = !channels.empty() &&
                std::all_of(channels.begin(), channels.end(),
                            [](const GltfAnimationChannel *c) { return c->step; });
    std::vector<float> v(width);
    for (const auto &[time, right] : timeline(channels, densify)) {
      fn(time, right, v.data());
      keys.times.push_back(time);
      keys.values.insert(keys.values.end(), v.begin(), v.end());
    }
    return keys;
  }

  // Write `keys` as a LINEAR (or STEP) sampler of `samplers`; returns its
  // index.
  int sampler(Keys keys, std::vector<std::string> &samplers) {
    // glTF wants strictly increasing times; X3D allows a repeated key for a
    // jump. Nudge repeats forward by the smallest float step.
    std::vector<float> &times = keys.times;
    for (std::size_t i = 0; i < times.size(); ++i) {
      if (!std::isfinite(times[i]) || times[i] < 0) times[i] = 0;
      if (i && times[i] <= times[i - 1])
        times[i] = std::nextafter(times[i - 1], std::numeric_limits<float>::max());
    }
    if (keys.rotation) {
      // Unit length, and each key in the hemisphere of the one before.
      for (std::size_t i = 0; i < times.size(); ++i) {
        float *q = &keys.values[i * 4];
        const float len =
            std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
        if (!(len > 1e-12f) || !std::isfinite(len)) {
          q[0] = q[1] = q[2] = 0;
          q[3] = 1;
        } else {
          for (int k = 0; k < 4; ++k) q[k] /= len;
        }
        if (i) {
          const float *p = q - 4;
          if (p[0] * q[0] + p[1] * q[1] + p[2] * q[2] + p[3] * q[3] < 0)
            for (int k = 0; k < 4; ++k) q[k] = -q[k];
        }
      }
    }
    for (float &v : keys.values)
      if (!std::isfinite(v)) v = 0;
    static const char *const kTypes[] = {"", "SCALAR", "VEC2", "VEC3", "VEC4"};
    const int input = floatAccessor(times, 1, "SCALAR", true, 0);
    const int output = floatAccessor(keys.values, static_cast<int>(keys.width),
                                     kTypes[keys.width], false, 0);
    samplers.push_back("{\"input\":" + std::to_string(input) + ",\"output\":" +
                       std::to_string(output) + ",\"interpolation\":\"" +
                       (keys.step ? "STEP" : "LINEAR") + "\"}");
    return static_cast<int>(samplers.size()) - 1;
  }

  void nodeChannel(std::vector<std::string> &channels, int sampler, int node,
                   const char *path) {
    channels.push_back("{\"sampler\":" + std::to_string(sampler) +
                       ",\"target\":{\"node\":" + std::to_string(node) +
                       ",\"path\":\"" + path + "\"}}");
    ++report_.animationChannels;
  }

  void pointerChannel(std::vector<std::string> &channels, int sampler,
                      const std::string &pointer) {
    channels.push_back(
        "{\"sampler\":" + std::to_string(sampler) +
        ",\"target\":{\"path\":\"pointer\",\"extensions\":{"
        "\"KHR_animation_pointer\":{\"pointer\":" + quote(pointer) + "}}}}");
    ++report_.animationChannels;
    ++report_.pointerChannels;
    usesPointer_ = true;
  }

  // The channels of one target in one animation, by X3D field (node paths
  // by their glTF name).
  using FieldChannels = std::map<std::string, const GltfAnimationChannel *>;

  static std::string fieldKey(const GltfAnimationChannel &ch) {
    switch (ch.path) {
      case GltfAnimationChannel::Path::Translation: return "translation";
      case GltfAnimationChannel::Path::Rotation: return "rotation";
      case GltfAnimationChannel::Path::Scale: return "scale";
      case GltfAnimationChannel::Path::Weights: return "weights";
      default: return ch.field;
    }
  }

  // Translation, rotation, scale, center and scaleOrientation of a node kept
  // as glTF nodes (see contentParent for the layout).
  void writeNodeChannels(const X3DNode &target, const FieldChannels &f,
                         std::vector<std::string> &samplers,
                         std::vector<std::string> &channels) {
    const auto instances = targetInstances_.find(&target);
    if (instances == targetInstances_.end()) return;
    auto get = [&](const char *name) -> const GltfAnimationChannel * {
      const auto it = f.find(name);
      return it == f.end() ? nullptr : it->second;
    };
    const GltfAnimationChannel *T = get("translation"), *R = get("rotation"),
                               *S = get("scale"), *C = get("center"),
                               *SO = get("scaleOrientation");
    const SFVec3f c0 = geombounds::getVec3fLenient(target, "center", {0, 0, 0});
    const SFVec3f t0 = geombounds::getVec3fLenient(target, "translation", {0, 0, 0});
    const auto so0 = quaternion(
        geombounds::getField<SFRotation>(target, "scaleOrientation", {0, 0, 1, 0}));
    auto vec3 = [](const GltfAnimationChannel *ch, const SFVec3f &dflt, float time,
                   bool right) {
      std::array<float, 3> v{dflt.x, dflt.y, dflt.z};
      if (ch) valueAt(*ch, 3, false, time, right, v.data());
      return v;
    };
    auto quat = [&](float time, bool right) {
      std::array<float, 4> q{float(so0[0]), float(so0[1]), float(so0[2]),
                             float(so0[3])};
      if (SO) valueAt(*SO, 4, true, time, right, q.data());
      return q;
    };

    int trsT = -1, trsR = -1, scl = -1, soR = -1, tailT = -1, tailR = -1;
    if (T || C) // the trs node's translation is T + centre
      trsT = sampler(resample({T ? T : C, C ? C : T}, 3, false, false,
                              [&](float time, bool right, float *out) {
                                const auto t = vec3(T, t0, time, right);
                                const auto c = vec3(C, c0, time, right);
                                for (int k = 0; k < 3; ++k) out[k] = t[k] + c[k];
                              }),
                     samplers);
    if (R)
      trsR = sampler(resample({R}, 4, true, false,
                              [&](float time, bool right, float *out) {
                                valueAt(*R, 4, true, time, right, out);
                              }),
                     samplers);
    if (S)
      scl = sampler(resample({S}, 3, false, false,
                             [&](float time, bool right, float *out) {
                               valueAt(*S, 3, false, time, right, out);
                             }),
                    samplers);
    if (SO && std::any_of(instances->second.begin(), instances->second.end(),
                          [](const TransformInstance &i) { return i.oriented; })) {
      soR = sampler(resample({SO}, 4, true, false,
                             [&](float time, bool right, float *out) {
                               const auto q = quat(time, right);
                               std::copy(q.begin(), q.end(), out);
                             }),
                    samplers);
      tailR = sampler(resample({SO}, 4, true, false,
                               [&](float time, bool right, float *out) {
                                 const auto q = quat(time, right);
                                 out[0] = -q[0]; out[1] = -q[1]; out[2] = -q[2];
                                 out[3] = q[3];
                               }),
                      samplers);
    }
    // The tail undoes the centre: -C, or SR^-1(-C) under a scaleOrientation
    // (a rotated vector, so densified when SR moves).
    bool anyOriented = false, anyPlain = false;
    for (const TransformInstance &inst : instances->second)
      (inst.oriented ? anyOriented : anyPlain) = true;
    int tailOriented = -1;
    if ((C || SO) && anyOriented)
      tailOriented = sampler(
          resample({C ? C : SO, SO ? SO : C}, 3, false, SO != nullptr,
                   [&](float time, bool right, float *out) {
                     const auto c = vec3(C, c0, time, right);
                     const auto q = quat(time, right);
                     // Rotate -C by the conjugate of q.
                     const Quat inv{-q[0], -q[1], -q[2], q[3]};
                     const Quat r = quatMul(quatMul(inv, Quat{-c[0], -c[1], -c[2], 0}),
                                            Quat{q[0], q[1], q[2], q[3]});
                     out[0] = float(r.x); out[1] = float(r.y); out[2] = float(r.z);
                   }),
          samplers);
    if (C && anyPlain)
      tailT = sampler(resample({C}, 3, false, false,
                               [&](float time, bool right, float *out) {
                                 valueAt(*C, 3, false, time, right, out);
                                 for (int k = 0; k < 3; ++k) out[k] = -out[k];
                               }),
                      samplers);

    for (const TransformInstance &inst : instances->second) {
      if (trsT >= 0) nodeChannel(channels, trsT, inst.trs, "translation");
      if (trsR >= 0) nodeChannel(channels, trsR, inst.trs, "rotation");
      if (scl >= 0) nodeChannel(channels, scl, inst.scale, "scale");
      if (inst.oriented) {
        if (soR >= 0) nodeChannel(channels, soR, inst.scale, "rotation");
        if (tailR >= 0) nodeChannel(channels, tailR, inst.tail, "rotation");
        if (tailOriented >= 0)
          nodeChannel(channels, tailOriented, inst.tail, "translation");
      } else if (tailT >= 0 && inst.tail != inst.trs) {
        nodeChannel(channels, tailT, inst.tail, "translation");
      }
    }
  }

  // Material, light and camera properties, through KHR_animation_pointer.
  // Returns false when the target has nothing exported to animate.
  bool writePointerChannels(const X3DNode &target, const FieldChannels &f,
                            std::vector<std::string> &samplers,
                            std::vector<std::string> &channels) {
    auto get = [&](const char *name) -> const GltfAnimationChannel * {
      const auto it = f.find(name);
      return it == f.end() ? nullptr : it->second;
    };
    auto unit = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
    bool wrote = false;

    if (const auto mats = materialsBySource_.find(&target);
        mats != materialsBySource_.end()) {
      for (int index : mats->second) {
        const MaterialStatic &st = materialStatics_.at(index);
        const std::string at = "/materials/" + std::to_string(index);
        // The base colour: RGB from the lit colour field (or the emissive
        // colour when unlit), alpha from transparency.
        const char *rgbField = st.unlit ? "emissiveColor"
                               : st.model == MaterialModel::Physical ? "baseColor"
                               : st.model == MaterialModel::Unlit ? "emissiveColor"
                                                                    : "diffuseColor";
        const GltfAnimationChannel *rgb = st.vertexColor ? nullptr : get(rgbField);
        const GltfAnimationChannel *tr = get("transparency");
        if (rgb || tr) {
          std::vector<const GltfAnimationChannel *> in;
          if (rgb) in.push_back(rgb);
          if (tr) in.push_back(tr);
          pointerChannel(channels,
                         sampler(resample(in, 4, false, false,
                                          [&](float time, bool right, float *out) {
                                            std::copy(st.base.begin(), st.base.end(), out);
                                            if (rgb) valueAt(*rgb, 3, false, time, right, out);
                                            float a = 1.0f - st.base[3];
                                            if (tr) valueAt(*tr, 1, false, time, right, &a);
                                            for (int k = 0; k < 3; ++k) out[k] = unit(out[k]);
                                            out[3] = unit(1.0f - a);
                                          }),
                                 samplers),
                         at + "/pbrMetallicRoughness/baseColorFactor");
          wrote = true;
        }
        if (const auto *e = get("emissiveColor"); e && !st.unlit &&
                                                   st.model != MaterialModel::Unlit) {
          pointerChannel(channels,
                         sampler(resample({e}, 3, false, false,
                                          [&](float time, bool right, float *out) {
                                            valueAt(*e, 3, false, time, right, out);
                                            for (int k = 0; k < 3; ++k) out[k] = unit(out[k]);
                                          }),
                                 samplers),
                         at + "/emissiveFactor");
          wrote = true;
        }
        auto scalar = [&](const GltfAnimationChannel *ch, const char *pointer,
                          float (*map)(float)) {
          if (!ch) return;
          pointerChannel(channels,
                         sampler(resample({ch}, 1, false, false,
                                          [&](float time, bool right, float *out) {
                                            valueAt(*ch, 1, false, time, right, out);
                                            out[0] = map(out[0]);
                                          }),
                                 samplers),
                         at + pointer);
          wrote = true;
        };
        if (!st.unlit && st.model == MaterialModel::Physical) {
          scalar(get("metallic"), "/pbrMetallicRoughness/metallicFactor",
                 [](float v) { return std::clamp(v, 0.0f, 1.0f); });
          scalar(get("roughness"), "/pbrMetallicRoughness/roughnessFactor",
                 [](float v) { return std::clamp(v, 0.0f, 1.0f); });
        } else if (!st.unlit && st.model == MaterialModel::Phong) {
          // Blinn-Phong exponent (shininess * 128) to perceptual roughness,
          // as for the static value.
          scalar(get("shininess"), "/pbrMetallicRoughness/roughnessFactor",
                 [](float v) {
                   const double exponent = std::max(0.0, double(v)) * 128.0;
                   return float(std::pow(2.0 / (exponent + 2.0), 0.25));
                 });
        }
      }
      return wrote;
    }

    if (const auto lights = lightsByNode_.find(&target);
        lights != lightsByNode_.end()) {
      for (int index : lights->second) {
        const LightStatic &st = lightStatics_[static_cast<std::size_t>(index)];
        const std::string at =
            "/extensions/KHR_lights_punctual/lights/" + std::to_string(index);
        if (const auto *ch = get("color")) {
          pointerChannel(channels,
                         sampler(resample({ch}, 3, false, false,
                                          [&](float time, bool right, float *out) {
                                            valueAt(*ch, 3, false, time, right, out);
                                            for (int k = 0; k < 3; ++k) out[k] = unit(out[k]);
                                          }),
                                 samplers),
                         at + "/color");
          wrote = true;
        }
        auto scalar = [&](const GltfAnimationChannel *ch, const std::string &pointer,
                          auto map) {
          if (!ch) return;
          pointerChannel(channels,
                         sampler(resample({ch}, 1, false, false,
                                          [&](float time, bool right, float *out) {
                                            valueAt(*ch, 1, false, time, right, out);
                                            out[0] = map(out[0]);
                                          }),
                                 samplers),
                         pointer);
          wrote = true;
        };
        scalar(get("intensity"), at + "/intensity",
               [](float v) { return std::max(0.0f, v); });
        if (st.type != LightDesc::Type::Directional)
          scalar(get("radius"), at + "/range",
                 [](float v) { return std::max(v, kMinRange); });
        if (st.type == LightDesc::Type::Spot) {
          // glTF: 0 <= inner < outer <= pi/2, so the two clamp together.
          const auto *beam = get("beamWidth");
          const auto *cut = get("cutOffAngle");
          auto cone = [&](float time, bool right) {
            float b = st.beamWidth, c = st.cutOffAngle;
            if (beam) valueAt(*beam, 1, false, time, right, &b);
            if (cut) valueAt(*cut, 1, false, time, right, &c);
            const float outer = std::clamp(c, 1e-4f, 1.5707963f);
            return std::make_pair(std::clamp(b, 0.0f, outer - 1e-5f), outer);
          };
          std::vector<const GltfAnimationChannel *> in;
          if (beam) in.push_back(beam);
          if (cut) in.push_back(cut);
          if (!in.empty()) {
            pointerChannel(channels,
                           sampler(resample(in, 1, false, false,
                                            [&](float time, bool right, float *out) {
                                              out[0] = cone(time, right).first;
                                            }),
                                   samplers),
                           at + "/spot/innerConeAngle");
            pointerChannel(channels,
                           sampler(resample(in, 1, false, false,
                                            [&](float time, bool right, float *out) {
                                              out[0] = cone(time, right).second;
                                            }),
                                   samplers),
                           at + "/spot/outerConeAngle");
            wrote = true;
          }
        }
      }
      return wrote;
    }

    if (const auto cams = camerasByNode_.find(&target);
        cams != camerasByNode_.end()) {
      if (const auto *ch = get("fieldOfView")) {
        const int s = sampler(resample({ch}, 1, false, false,
                                       [&](float time, bool right, float *out) {
                                         valueAt(*ch, 1, false, time, right, out);
                                         out[0] = perspectiveFov(out[0]);
                                       }),
                              samplers);
        for (int index : cams->second)
          pointerChannel(channels, s,
                         "/cameras/" + std::to_string(index) + "/perspective/yfov");
        wrote = true;
      }
    }
    return wrote;
  }

  void writeAnimations() {
    if (!animations_) return;
    for (const GltfAnimation &animation : *animations_) {
      // Group the channels by target; within a target the last channel for
      // a field wins, like the last ROUTE event.
      std::vector<const X3DNode *> order;
      std::unordered_map<const X3DNode *, FieldChannels> byTarget;
      for (const GltfAnimationChannel &ch : animation.channels) {
        const bool rotation =
            ch.path == GltfAnimationChannel::Path::Rotation ||
            (ch.path == GltfAnimationChannel::Path::Property &&
             ch.field == "scaleOrientation");
        const auto morph = ch.path == GltfAnimationChannel::Path::Weights
                               ? morphs_.find(ch.target) : morphs_.end();
        const std::size_t width =
            ch.path == GltfAnimationChannel::Path::Weights
                ? (morph == morphs_.end() ? 0 : morph->second->targets.size())
            : rotation ? 4
            : ch.path != GltfAnimationChannel::Path::Property ? 3
            : (ch.field == "center" || ch.field.find("Color") != std::string::npos ||
               ch.field == "color")
                ? 3
                : 1;
        if (!ch.target || ch.times.empty() || width == 0 ||
            ch.values.size() != ch.times.size() * width ||
            !std::is_sorted(ch.times.begin(), ch.times.end())) {
          ++report_.skippedAnimationChannels;
          continue;
        }
        auto [it, fresh] = byTarget.try_emplace(ch.target);
        if (fresh) order.push_back(ch.target);
        it->second[fieldKey(ch)] = &ch;
      }
      std::vector<std::string> samplers, channels;
      // Joint displacer weights, gathered per skin: glTF animates a mesh's
      // weights as one array.
      std::map<const hanim::SkinBinding *,
               std::vector<std::pair<std::size_t, const GltfAnimationChannel *>>>
          displacerWeights;
      for (const X3DNode *target : order) {
        const FieldChannels &f = byTarget[target];
        if (const auto d = skinDisplacers_.find(target); d != skinDisplacers_.end()) {
          for (const auto &[name, ch] : f) {
            if (name == "weight") displacerWeights[d->second.first].emplace_back(d->second.second, ch);
            else ++report_.skippedAnimationChannels;
          }
          continue;
        }
        FieldChannels nodeFields, pointerFields;
        for (const auto &[name, ch] : f) {
          const bool node = ch->path != GltfAnimationChannel::Path::Property ||
                            name == "center" || name == "scaleOrientation";
          (node ? nodeFields : pointerFields).emplace(name, ch);
        }
        if (const auto w = nodeFields.find("weights"); w != nodeFields.end()) {
          // Morph weights: every exported shape using the geometry.
          const auto nodes = morphNodes_.find(target);
          if (nodes == morphNodes_.end()) {
            ++report_.skippedAnimationChannels;
          } else {
            Keys keys;
            keys.times = w->second->times;
            keys.values = w->second->values;
            keys.width = 1;
            const int s = sampler(std::move(keys), samplers);
            for (int node : nodes->second) nodeChannel(channels, s, node, "weights");
          }
          nodeFields.erase(w);
        }
        const std::size_t before = channels.size();
        if (!nodeFields.empty())
          writeNodeChannels(*target, nodeFields, samplers, channels);
        if (channels.size() == before && !nodeFields.empty())
          report_.skippedAnimationChannels += nodeFields.size();
        if (!pointerFields.empty() &&
            !writePointerChannels(*target, pointerFields, samplers, channels))
          report_.skippedAnimationChannels += pointerFields.size();
      }
      for (const auto &bound_ : displacerWeights) { const auto &binding = std::get<0>(bound_); const auto &list = std::get<1>(bound_); // named, not bound: clang 14 cannot capture structured bindings
        const std::size_t n = binding->displacers.size();
        std::vector<float> rest;
        rest.reserve(n);
        for (const hanim::JointDisplacer &d : binding->displacers)
          rest.push_back(geombounds::getField<float>(*d.node, "weight", 0.0f));
        std::vector<const GltfAnimationChannel *> in;
        for (const auto &entry : list) in.push_back(entry.second);
        Keys keys = resample(in, n, false, false, [&](float time, bool right, float *out) {
          std::copy(rest.begin(), rest.end(), out);
          for (const auto &[k, ch] : list) valueAt(*ch, 1, false, time, right, &out[k]);
        });
        keys.width = 1; // glTF weights: one SCALAR per target per key
        const int s = sampler(std::move(keys), samplers);
        for (int node : skinMeshNodes_[binding->humanoid])
          nodeChannel(channels, s, node, "weights");
      }
      if (channels.empty()) continue;
      std::string json = "{";
      if (!animation.name.empty()) json += "\"name\":" + quote(animation.name) + ",";
      animationJson_.push_back(json + "\"channels\":[" + join(channels) +
                               "],\"samplers\":[" + join(samplers) + "]}");
    }
    report_.animations = animationJson_.size();
  }

  int floatAccessor(std::span<const float> data, int components,
                    const char *type, bool bounds, int target = kArrayBuffer) {
    const int v = view(data.data(), data.size() * sizeof(float), target);
    const std::size_t count = data.size() / static_cast<std::size_t>(components);
    std::string a = "{\"bufferView\":" + std::to_string(v) +
                    ",\"componentType\":" + std::to_string(kFloat) +
                    ",\"count\":" + std::to_string(count) + ",\"type\":\"" +
                    type + "\"";
    if (bounds && count && components == 3) {
      // Scan position rows once, keeping each component's bounds in registers.
      std::array<float, 3> lo{data[0], data[1], data[2]};
      auto hi = lo;
      for (std::size_t i = 1; i < count; ++i) {
        for (std::size_t c = 0; c < lo.size(); ++c) {
          const float x = data[i * 3 + c];
          lo[c] = std::min(lo[c], x);
          hi[c] = std::max(hi[c], x);
        }
      }
      a += ",\"min\":" + array({lo[0], lo[1], lo[2]}) +
           ",\"max\":" + array({hi[0], hi[1], hi[2]});
    } else if (bounds && count) {
      std::vector<std::string> lo, hi;
      for (int c = 0; c < components; ++c) {
        float mn = data[static_cast<std::size_t>(c)], mx = mn;
        for (std::size_t i = 0; i < count; ++i) {
          const float x = data[i * static_cast<std::size_t>(components) +
                               static_cast<std::size_t>(c)];
          mn = std::min(mn, x);
          mx = std::max(mx, x);
        }
        lo.push_back(num(mn));
        hi.push_back(num(mx));
      }
      a += ",\"min\":[" + join(lo) + "],\"max\":[" + join(hi) + "]";
    }
    accessors_.push_back(a + "}");
    return static_cast<int>(accessors_.size()) - 1;
  }

  const MeshAccessors &accessorsFor(const MeshRef &ref) {
    auto found = meshAccessors_.find(ref.get());
    if (found != meshAccessors_.end()) return found->second;
    const MeshData &mesh = *ref;
    const std::size_t n = mesh.positions.size();
    MeshAccessors acc;

    const bool normals = mesh.hasNormals && mesh.normals.size() == n;
    const bool tangents = normals && mesh.hasTangents && mesh.tangents.size() == n;
    const bool colors = mesh.hasColors && mesh.colors.size() == n;
    // Each attribute fills the scratch space before its bytes are copied.
    auto flat = std::make_unique_for_overwrite<float[]>(n * (tangents || colors ? 4 : 3));
    float *dst = flat.get();
    for (const SFVec3f &p : mesh.positions) {
      // Accessor values must be finite.
      *dst++ = std::isfinite(p.x) ? p.x : 0.0f;
      *dst++ = std::isfinite(p.y) ? p.y : 0.0f;
      *dst++ = std::isfinite(p.z) ? p.z : 0.0f;
    }
    acc.position = floatAccessor({flat.get(), n * 3}, 3, "VEC3", true);

    if (normals) {
      dst = flat.get();
      for (const SFVec3f &v : mesh.normals) {
        // glTF normals must be unit length.
        const float len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
        if (len > 1e-20f && std::isfinite(len)) {
          *dst++ = v.x / len;
          *dst++ = v.y / len;
          *dst++ = v.z / len;
        } else {
          *dst++ = 0.0f;
          *dst++ = 0.0f;
          *dst++ = 1.0f;
        }
      }
      acc.normal = floatAccessor({flat.get(), n * 3}, 3, "VEC3", false);
    }

    // X3D 4.1 Tangent -> TANGENT: unit xyz, w = +-1. glTF allows TANGENT only
    // beside NORMAL; a degenerate tangent falls back to +X.
    if (tangents) {
      dst = flat.get();
      for (const SFVec4f &t : mesh.tangents) {
        const float len = std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z);
        if (len > 1e-20f && std::isfinite(len)) {
          *dst++ = t.x / len;
          *dst++ = t.y / len;
          *dst++ = t.z / len;
        } else {
          *dst++ = 1.0f;
          *dst++ = 0.0f;
          *dst++ = 0.0f;
        }
        *dst++ = t.w < 0.0f ? -1.0f : 1.0f;
      }
      acc.tangent = floatAccessor({flat.get(), n * 4}, 4, "VEC4", false);
    }

    auto texcoords = [&](const std::vector<SFVec2f> &uv) {
      float *out = flat.get();
      for (const SFVec2f &t : uv) {
        *out++ = std::isfinite(t.x) ? t.x : 0.0f;
        // X3D puts t = 0 at the bottom of the image; glTF at the top.
        *out++ = std::isfinite(t.y) ? 1.0f - t.y : 0.0f;
      }
      acc.texcoords.push_back(floatAccessor({flat.get(), n * 2}, 2, "VEC2", false));
    };
    if (mesh.texcoords.size() == n) {
      texcoords(mesh.texcoords);
      // Further UV sets; set 0 is `texcoords`. Stop at the first set that
      // does not match, since TEXCOORD_n must be contiguous.
      for (std::size_t s = 1; s < mesh.texcoordSets.size(); ++s) {
        if (mesh.texcoordSets[s].size() != n) break;
        texcoords(mesh.texcoordSets[s]);
      }
    }

    if (colors) {
      dst = flat.get();
      for (const SFColorRGBA &c : mesh.colors) {
        *dst++ = c.r;
        *dst++ = c.g;
        *dst++ = c.b;
        *dst++ = c.a;
      }
      acc.color = floatAccessor({flat.get(), n * 4}, 4, "VEC4", false);
    }

    // Indices: drop any primitive that references a missing vertex, and turn
    // clockwise triangles round (glTF front faces are always CCW).
    const std::size_t per = mesh.topology == Topology::Triangles ? 3
                            : mesh.topology == Topology::Lines ? 2 : 1;
    const auto complete = std::span(mesh.indices).first(mesh.indices.size() / per * per);
    std::span<const std::uint32_t> idx = complete;
    const bool reverse = per == 3 && !mesh.ccw;
    std::vector<std::uint32_t> filtered;
    if (reverse || !std::all_of(complete.begin(), complete.end(),
                                [n](std::uint32_t index) { return index < n; })) {
      filtered.reserve(complete.size());
      for (std::size_t i = 0; i < complete.size(); i += per) {
        const auto primitive = complete.subspan(i, per);
        if (!std::all_of(primitive.begin(), primitive.end(),
                         [n](std::uint32_t index) { return index < n; }))
          continue;
        filtered.insert(filtered.end(), primitive.begin(), primitive.end());
        if (reverse)
          std::swap(filtered[filtered.size() - 1], filtered[filtered.size() - 2]);
      }
      idx = filtered;
    }
    const int v = view(idx.data(), idx.size_bytes(), kElementArrayBuffer);
    accessors_.push_back("{\"bufferView\":" + std::to_string(v) +
                         ",\"componentType\":" + std::to_string(kUint32) +
                         ",\"count\":" + std::to_string(idx.size()) +
                         ",\"type\":\"SCALAR\"}");
    acc.indices = static_cast<int>(accessors_.size()) - 1;
    acc.triangles = per == 3 ? idx.size() / 3 : 0;
    return meshAccessors_.emplace(ref.get(), std::move(acc)).first->second;
  }

  int imageFor(const TextureRef &ref) {
    if (ref.source == TextureRef::Source::Inline) {
      const SFImage &img = ref.inlinePixels;
      if (img.width <= 0 || img.height <= 0) return -1;
      return embed(encodePng(static_cast<std::size_t>(img.width),
                             static_cast<std::size_t>(img.height),
                             img.numComponents, img.data.data(), img.data.size()));
    }
    if (ref.source != TextureRef::Source::Url) return -1;

    const std::string *external = nullptr;
    // Keep original encoded bytes when available. With several candidates
    // the resolver already chose the first usable one in authored order.
    const auto &pixels = ref.resolvedPixels;
    if (ref.url.size() == 1 && pixels.ready() && coreImageUrl(ref.url.front())) {
      const int image = embedFile(ref.url.front(), ref.baseUrl);
      if (image >= 0) return image;
    }
    if (pixels.ready() && pixels.pixels && pixels.pixels->layers == 1) {
      const TexturePixels &px = *pixels.pixels;
      const auto cached = decodedImages_.find(&px);
      if (cached != decodedImages_.end()) return cached->second;
      const int image = embed(encodePng(px.width, px.height, 4, px.rgba.data(), px.rgba.size()));
      if (image >= 0) {
        decodedImages_.emplace(&px, image);
        return image;
      }
    }
    for (const std::string &url : ref.url) {
      if (!coreImageUrl(url)) continue;
      if (!external) external = &url;
      const int image = embedFile(url, ref.baseUrl);
      if (image >= 0) return image;
    }
    if (!external) return -1;
    ++report_.externalImages;
    return intern(images_, "{\"uri\":" + quote(*external) + "}");
  }

  // A textureInfo object for `ref`, or "" (counted) when it cannot be written.
  std::string textureInfo(const TextureRef &ref, const MeshAccessors &acc,
                          const std::string &extra = {}) {
    const int image = !ref.hasTexCoordGen && !acc.texcoords.empty()
                          ? imageFor(ref) : -1;
    if (image < 0) {
      ++report_.droppedTextures;
      return {};
    }
    // glTF has REPEAT, MIRRORED_REPEAT and CLAMP_TO_EDGE; the X3D clamp modes
    // all map to CLAMP_TO_EDGE.
    const auto wrap = [](bool repeat, BoundaryMode mode) {
      return !repeat ? kClampToEdge : mode == BoundaryMode::MirroredRepeat ? kMirroredRepeat : kRepeat;
    };
    const int sampler = intern(
        samplers_,
        "{\"wrapS\":" + std::to_string(wrap(ref.repeatS, ref.extSampler.boundaryModeS)) +
            ",\"wrapT\":" + std::to_string(wrap(ref.repeatT, ref.extSampler.boundaryModeT)) +
            "}");
    const int texture =
        intern(textures_, "{\"sampler\":" + std::to_string(sampler) +
                              ",\"source\":" + std::to_string(image) + "}");
    std::string info = "{\"index\":" + std::to_string(texture);
    if (ref.channel > 0 &&
        static_cast<std::size_t>(ref.channel) < acc.texcoords.size())
      info += ",\"texCoord\":" + std::to_string(ref.channel);
    return info + extra + "}";
  }

  // Embed the PNG or JPEG file behind `url` through options_.readImage. -1
  // when there is no reader, it returns nothing, or the bytes are neither.
  int embedFile(const std::string &url, const std::string &baseUrl) {
    if (!options_.readImage) return -1;
    const std::string key = std::to_string(baseUrl.size()) + ":" + baseUrl + url;
    auto cached = fileImages_.find(key);
    if (cached != fileImages_.end()) return cached->second;
    const std::string bytes = options_.readImage(url, baseUrl);
    int image = -1;
    if (bytes.compare(0, 8, std::string("\x89PNG\r\n\x1a\n", 8)) == 0)
      image = embed(bytes, "image/png");
    else if (bytes.compare(0, 3, "\xFF\xD8\xFF") == 0)
      image = embed(bytes, "image/jpeg");
    fileImages_.emplace(key, image);
    return image;
  }

  // Store image bytes in the buffer and return the image index; identical
  // images are stored once. -1 for an empty (unencodable) image.
  int embed(const std::string &png, const char *mime = "image/png") {
    if (png.empty()) return -1;
    auto found = embedded_.find(png);
    if (found != embedded_.end()) return found->second;
    const std::size_t offset = appendBinary(png.data(), png.size());
    views_.push_back("{\"buffer\":0,\"byteOffset\":" + std::to_string(offset) +
                     ",\"byteLength\":" + std::to_string(png.size()) + "}");
    images_.push_back("{\"bufferView\":" + std::to_string(views_.size() - 1) +
                      ",\"mimeType\":\"" + mime + "\"}");
    ++report_.embeddedImages;
    return embedded_.emplace(png, static_cast<int>(images_.size()) - 1)
        .first->second;
  }

  int materialFor(const MaterialDesc &m, const MeshData &mesh,
                  const MeshAccessors &acc, const X3DNode *source) {
    // A material an animation drives gets glTF materials of its own, so a
    // channel aimed at it moves nothing else.
    if (source && !animatedFields_.count(source)) source = nullptr;
    using Slot = TextureRef::Slot;
    if (m.backMaterial) ++report_.droppedBackMaterials;
    // §11.2.2.5: lines and points without normals are unlit and take the
    // emissive colour.
    const bool unlit =
        m.model == MaterialModel::Unlit ||
        (mesh.topology != Topology::Triangles && acc.normal < 0);
    SFColorRGBA base = unlit ? m.unlitGeometryRGBA() : m.toRGBA();
    // A per-vertex Color replaces the material colour (COLOR_0 multiplies
    // baseColorFactor, so the factor's RGB goes to white).
    if (acc.color >= 0) base.r = base.g = base.b = 1.0f;
    // A ColorRGBA node replaces the alpha too (§17.2.2.3).
    bool vertexAlpha = false; // COLOR_0 carries an alpha below 1
    if (acc.color >= 0 && mesh.colorsHaveAlpha) {
      base.a = 1.0f;
      for (const SFColorRGBA &c : mesh.colors) vertexAlpha = vertexAlpha || c.a < 1.0f;
    }
    // glTF factors must lie in [0,1]; the lenient readers keep out-of-range
    // authored colours (validateRanges reports them).
    auto unit = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
    base = {unit(base.r), unit(base.g), unit(base.b), unit(base.a)};
    double metallic = 0.0, roughness = 1.0;
    if (m.model == MaterialModel::Physical) {
      metallic = unit(m.physical.metallic);
      roughness = unit(m.physical.roughness);
    } else if (m.model == MaterialModel::Phong) {
      // Blinn-Phong exponent (shininess * 128) to perceptual roughness.
      const double exponent = std::max(0.0, double(m.phong.shininess)) * 128.0;
      roughness = std::pow(2.0 / (exponent + 2.0), 0.25);
    }

    std::vector<std::string> pbr, fields;
    pbr.push_back("\"baseColorFactor\":" +
                  array({base.r, base.g, base.b, base.a}));
    pbr.push_back("\"metallicFactor\":" + num(metallic));
    pbr.push_back("\"roughnessFactor\":" + num(roughness));
    // Each glTF texture property is written at most once: the first texture
    // that maps to it wins and any further one is counted as unmapped.
    std::vector<std::string> written;
    auto slot = [&](std::vector<std::string> &into, const char *key,
                    const TextureRef &ref, const std::string &extra = {}) {
      if (std::find(written.begin(), written.end(), key) != written.end()) {
        ++report_.unmappedTextureSlots;
        return false;
      }
      const std::string info = textureInfo(ref, acc, extra);
      if (info.empty()) return false;
      written.push_back(key);
      into.push_back(std::string("\"") + key + "\":" + info);
      return true;
    };
    bool emissiveTexture = false;
    const bool phong = m.model == MaterialModel::Phong;
    for (const TextureRef &ref : m.textures) {
      if (unlit) {
        // KHR_materials_unlit shows the base colour, and an unlit X3D
        // surface's colour is its emissive colour and texture: an Appearance
        // with a texture and no Material, or UnlitMaterial.emissiveTexture.
        if (ref.slot == Slot::Emissive)
          slot(pbr, "baseColorTexture", ref);
        else
          ++report_.unmappedTextureSlots; // lighting inputs of an unlit surface
      } else if (ref.slot == Slot::BaseColor ||
                 (phong && ref.slot == Slot::Diffuse)) {
        slot(pbr, "baseColorTexture", ref);
      } else if (ref.slot == Slot::Normal) {
        slot(fields, "normalTexture", ref, ",\"scale\":" + num(m.normalScale));
      } else if (ref.slot == Slot::Emissive) {
        emissiveTexture = slot(fields, "emissiveTexture", ref);
      } else if (ref.slot == Slot::Occlusion) {
        const double strength = phong ? m.phong.occlusionStrength
                                      : m.physical.occlusionStrength;
        slot(fields, "occlusionTexture", ref,
             ",\"strength\":" + num(std::clamp(strength, 0.0, 1.0)));
      } else if (ref.slot == Slot::MetallicRoughness && !phong) {
        slot(pbr, "metallicRoughnessTexture", ref);
      } else {
        ++report_.unmappedTextureSlots; // specular, shininess, ambient
      }
    }
    fields.insert(fields.begin(),
                  "\"pbrMetallicRoughness\":{" + join(pbr) + "}");
    if (!unlit) {
      // glTF multiplies the emissive texture by emissiveFactor, whose default
      // is black; an X3D emissiveTexture with a black emissiveColor still
      // shows, so lift the factor to white in that case.
      SFColor e = m.emissive;
      if (emissiveTexture && e.r == 0 && e.g == 0 && e.b == 0) e = {1, 1, 1};
      if (e.r != 0 || e.g != 0 || e.b != 0 ||
          fieldAnimated(source, "emissiveColor"))
        fields.push_back("\"emissiveFactor\":" +
                         array({std::clamp(e.r, 0.0f, 1.0f),
                                std::clamp(e.g, 0.0f, 1.0f),
                                std::clamp(e.b, 0.0f, 1.0f)}));
    }
    if (m.alphaMode == AlphaMode::Mask) {
      fields.push_back("\"alphaMode\":\"MASK\"");
      fields.push_back("\"alphaCutoff\":" + num(std::max(0.0f, m.alphaCutoff)));
    } else if (m.alphaMode == AlphaMode::Blend ||
               (m.alphaMode == AlphaMode::Auto &&
                (base.a < 1.0f || vertexAlpha || m.alphaTexture() ||
                 fieldAnimated(source, "transparency")))) {
      fields.push_back("\"alphaMode\":\"BLEND\"");
    }
    if (m.doubleSided || !mesh.solid)
      fields.push_back("\"doubleSided\":true");
    if (unlit) {
      fields.push_back("\"extensions\":{\"KHR_materials_unlit\":{}}");
      usesUnlit_ = true;
    }
    const std::string json = "{" + join(fields) + "}";
    const auto key = std::make_pair(json, source);
    auto it = materialIndex_.find(key);
    if (it == materialIndex_.end()) {
      materials_.push_back(json);
      const int index = static_cast<int>(materials_.size()) - 1;
      it = materialIndex_.emplace(key, index).first;
      if (source) {
        MaterialStatic st;
        st.unlit = unlit;
        st.vertexColor = acc.color >= 0;
        st.model = m.model;
        st.base = {base.r, base.g, base.b, base.a};
        st.emissive = {unit(m.emissive.r), unit(m.emissive.g), unit(m.emissive.b)};
        st.metallic = float(metallic);
        st.roughness = float(roughness);
        materialStatics_.emplace(index, st);
        materialsBySource_[source].push_back(index);
      }
    }
    return it->second;
  }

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
  std::unordered_map<const MeshData *, MeshAccessors> meshAccessors_;
  std::map<std::tuple<const MeshData *, int, const X3DNode *>, int> meshIndex_;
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
  std::map<std::pair<const MeshData *, const X3DNode *>, std::vector<std::string>>
      morphTargets_;
  std::unordered_map<const MeshData *, std::vector<std::string>> splatAttributes_;
  bool usesPointer_ = false;
  bool usesUnlit_ = false;
  bool usesSplats_ = false;
};

} // namespace

std::string writeGlb(const std::vector<const RenderItem *> &items,
                     const GltfSceneExtras &extras,
                     const GltfWriteOptions &options, GltfWriteReport *report) {
  GltfWriteReport local;
  GltfWriteReport &r = report ? *report : local;
  // gltfExtrasFrom reports what it skipped before the writer runs; keep it.
  const std::size_t skippedRoutes = report ? r.skippedAnimationRoutes : 0;
  const std::size_t skippedMotions = report ? r.skippedMotions : 0;
  r = GltfWriteReport{};
  r.skippedAnimationRoutes = skippedRoutes;
  r.skippedMotions = skippedMotions;
  Writer writer(options, r);
  writer.setMorphs(extras.morphs);
  writer.setAnimations(extras.animations);
  writer.prepareSkins(items);
  writer.setEnvironment(extras);
  const auto overCap = [&](std::size_t bytes) {
    if (options.maxBytes && bytes > options.maxBytes)
      throw ParseResourceLimitError("glTF: maxBytes limit exceeded (" +
                                    std::to_string(options.maxBytes) + ")");
  };
  for (const RenderItem *item : items) {
    options.budget.check("writeGlb");
    if (item) writer.add(*item);
    overCap(writer.binaryBytes());
  }
  for (const LightDesc &light : extras.lights) {
    options.budget.check("writeGlb");
    writer.add(light);
  }
  for (const GltfCamera &camera : extras.cameras) {
    options.budget.check("writeGlb");
    writer.add(camera);
  }
  writer.addFogScopes(extras.localFogs);
  std::string glb = writer.finish();
  overCap(glb.size());
  return glb;
}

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
  auto endpoint = [&](const std::weak_ptr<X3DNode> &resolved,
                      const std::string &def) {
    auto node = resolved.lock();
    return node ? node : scene.resolve(def);
  };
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

  // The TimeSensor driving an interpolator sets its time scale.
  auto clockOf = [&](const std::shared_ptr<X3DNode> &interpolator) {
    for (const Route &drive : scene.routes) {
      const auto sink = endpoint(drive.to, drive.toNode);
      if (sink != interpolator || fieldName(drive.toField) != "fraction") continue;
      const auto source = endpoint(drive.from, drive.fromNode);
      if (source && source->nodeTypeName() == "TimeSensor" &&
          fieldName(drive.fromField) == "fraction")
        return static_cast<const X3DNode *>(source.get());
    }
    return static_cast<const X3DNode *>(nullptr);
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

  std::size_t skippedRoutes = 0;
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
  for (const Route &route : scene.routes) {
    const auto from = endpoint(route.from, route.fromNode);
    const auto to = endpoint(route.to, route.toNode);
    if (!from || !to || !isInterpolator(*from)) continue;
    const std::string output = fieldName(route.fromField);
    if (output != "value") {
      if (output == "geovalue" && to->nodeTypeName() == "GeoViewpoint" &&
          fieldName(route.toField) == "position") ++skippedRoutes;
      continue;
    }

    const std::string type = from->nodeTypeName();
    const std::string toType = to->nodeTypeName();
    if (toType == "TextureTransform" || toType == "TextureTransform2D") {
      // A TextureTransform is baked into the texture coordinates of every
      // shape using it, so it animates as morph targets of their geometry.
      const std::string field = fieldName(route.toField);
      const auto geometries = texturedGeometriesOf.find(to.get());
      if (!drivesTextureTransform(type, field) ||
          geometries == texturedGeometriesOf.end()) {
        ++skippedRoutes;
        continue;
      }
      const X3DNode *clock = clockOf(from);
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
        ++skippedRoutes;
        continue;
      }
      const X3DNode *clock = clockOf(from);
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
          ++skippedRoutes;
          continue;
        }
        const X3DNode *clock = clockOf(from);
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
      ++skippedRoutes;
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
    const X3DNode *clock = clockOf(from);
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
      skippedRoutes += sources.size();
      continue;
    }
    GltfMorph morph;
    std::vector<float> fractions;
    if (!morphTargets(geometryNode[surface.first], sources,
                      extractor.meshOptions(), ctx.geoProjection(), morph,
                      fractions)) {
      skippedRoutes += sources.size();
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
      skippedRoutes += sources.size();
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
    if (!any) skippedRoutes += sources.size();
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
  if (report) {
    report->skippedAnimationRoutes = skippedRoutes;
    report->skippedMotions = skippedMotions;
  }
  return extras;
}

std::string writeGlb(const SceneExtractor &extractor,
                     const std::vector<RenderItemId> &ids,
                     const GltfWriteOptions &options, GltfWriteReport *report) {
  options.budget.check("writeGlb");
  std::vector<const RenderItem *> items;
  items.reserve(ids.size());
  // §18.4.7: a RenderedTexture's scene is drawn into the texture, which glTF
  // cannot express; only the main scene is written.
  for (RenderItemId id : ids)
    if (!extractor.item(id).renderedTexture) items.push_back(&extractor.item(id));
  GltfWriteReport local;
  GltfWriteReport &r = report ? *report : local;
  const GltfSceneExtras extras = gltfExtrasFrom(extractor, &r);
  return writeGlb(items, extras, options, &r);
}

} // namespace x3d::runtime::extract
