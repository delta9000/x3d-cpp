#include "codec.hpp"

#include "ProtoNameMaps.hpp"

#include <cfloat>
#include <climits>
#include <cmath>
#include <cstring>
#include <limits>
#include <span>
#include <stdexcept>
#include <variant>
#include <vector>

namespace x3d::x3drc {

namespace {

using T = X3DFieldType;

enum class Kind { Bool, Int, Float, Double, String, Image, Node };

struct Shape {
  Kind kind;
  std::size_t width; // numbers per element for Float and Double, else 1
  bool multi;
};

Shape shapeOf(X3DFieldType type) {
  switch (type) {
  case T::SFBool: return {Kind::Bool, 1, false};
  case T::MFBool: return {Kind::Bool, 1, true};
  case T::SFInt32: return {Kind::Int, 1, false};
  case T::MFInt32: return {Kind::Int, 1, true};
  case T::SFFloat: return {Kind::Float, 1, false};
  case T::MFFloat: return {Kind::Float, 1, true};
  case T::SFDouble: case T::SFTime: return {Kind::Double, 1, false};
  case T::MFDouble: case T::MFTime: return {Kind::Double, 1, true};
  case T::SFString: case T::SFEnum: return {Kind::String, 1, false};
  case T::MFString: case T::MFEnum: return {Kind::String, 1, true};
  case T::SFVec2f: return {Kind::Float, 2, false};
  case T::MFVec2f: return {Kind::Float, 2, true};
  case T::SFVec3f: case T::SFColor: return {Kind::Float, 3, false};
  case T::MFVec3f: case T::MFColor: return {Kind::Float, 3, true};
  case T::SFVec4f: case T::SFColorRGBA: case T::SFRotation: return {Kind::Float, 4, false};
  case T::MFVec4f: case T::MFColorRGBA: case T::MFRotation: return {Kind::Float, 4, true};
  case T::SFMatrix3f: return {Kind::Float, 9, false};
  case T::MFMatrix3f: return {Kind::Float, 9, true};
  case T::SFMatrix4f: return {Kind::Float, 16, false};
  case T::MFMatrix4f: return {Kind::Float, 16, true};
  case T::SFVec2d: return {Kind::Double, 2, false};
  case T::MFVec2d: return {Kind::Double, 2, true};
  case T::SFVec3d: return {Kind::Double, 3, false};
  case T::MFVec3d: return {Kind::Double, 3, true};
  case T::SFVec4d: case T::SFQuaternion: return {Kind::Double, 4, false};
  case T::MFVec4d: case T::MFQuaternion: return {Kind::Double, 4, true};
  case T::SFMatrix3d: return {Kind::Double, 9, false};
  case T::MFMatrix3d: return {Kind::Double, 9, true};
  case T::SFMatrix4d: return {Kind::Double, 16, false};
  case T::MFMatrix4d: return {Kind::Double, 16, true};
  case T::SFImage: return {Kind::Image, 1, false};
  case T::MFImage: return {Kind::Image, 1, true};
  case T::SFNode: return {Kind::Node, 1, false};
  case T::MFNode: return {Kind::Node, 1, true};
  }
  return {Kind::Node, 1, false};
}

struct Failure {
  std::string pointer, message;
};

Decoded fail(std::string pointer, std::string message) {
  return {std::nullopt, {std::move(pointer), std::move(message)}};
}

// A finite JSON number as a double, or a failure message.
const char *finiteNumber(const JsonValue &v, double &out) {
  if (!v.isNumber()) return "expected a number";
  if (!std::isfinite(v.number)) return "number is out of range";
  out = v.number;
  return nullptr;
}

const char *toFloat(const JsonValue &v, float &out) {
  double d = 0;
  if (const char *why = finiteNumber(v, d)) return why;
  if (std::fabs(d) > static_cast<double>(FLT_MAX)) {
    // A value that rounds to FLT_MAX is still representable.
    const float rounded = static_cast<float>(d);
    if (!std::isfinite(rounded)) return "number is beyond single precision";
  }
  out = static_cast<float>(d);
  return nullptr;
}

const char *toInt(const JsonValue &v, long long lo, long long hi, long long &out) {
  double d = 0;
  if (const char *why = finiteNumber(v, d)) return why;
  if (std::trunc(d) != d) return "expected an integer";
  if (d < static_cast<double>(lo) || d > static_cast<double>(hi)) return "integer is out of range";
  out = static_cast<long long>(d);
  return nullptr;
}

// The numbers of a flat array into `out`, `width` per element; an SF value
// takes exactly one element.
template <class S>
std::optional<Failure> numbers(const JsonValue &json, std::size_t width, bool multi,
                               std::vector<S> &out) {
  if (!json.isArray())
    return Failure{"", multi ? "expected one flat array of numbers"
                             : "expected an array of " + std::to_string(width) + " numbers"};
  const auto n = json.array().size();
  if (n > 0 && json.array()[0].isArray())
    return Failure{pointerToken(0), "expected a number; the numbers go in one flat array, not nested arrays"};
  if (multi ? n % width != 0 : n != width)
    return Failure{"", multi ? "expected one flat array whose length is a multiple of " + std::to_string(width) +
                                   ", not " + std::to_string(n)
                             : "expected " + std::to_string(width) + " numbers, not " + std::to_string(n)};
  out.resize(n);
  for (std::size_t i = 0; i < n; ++i) {
    const char *why = nullptr;
    if constexpr (std::is_same_v<S, float>) why = toFloat(json.array()[i], out[i]);
    else {
      double d = 0;
      why = finiteNumber(json.array()[i], d);
      out[i] = d;
    }
    if (why) return Failure{pointerToken(i), why};
  }
  return std::nullopt;
}

template <class E, class S> std::vector<E> pack(const std::vector<S> &flat, std::size_t width) {
  std::vector<E> out(flat.size() / width);
  static_assert(sizeof(E) % sizeof(S) == 0);
  if (!flat.empty()) std::memcpy(static_cast<void *>(out.data()), flat.data(), flat.size() * sizeof(S));
  return out;
}

std::optional<Failure> image(const JsonValue &json, core::SFImage &out) {
  if (!json.isArray()) return Failure{"", "expected an SFImage array"};
  const auto &a = json.array();
  if (a.size() < 3) return Failure{"", "an SFImage needs width, height and components"};
  long long w = 0, h = 0, c = 0;
  if (const char *why = toInt(a[0], 0, INT_MAX, w)) return Failure{"/0", why};
  if (const char *why = toInt(a[1], 0, INT_MAX, h)) return Failure{"/1", why};
  if (const char *why = toInt(a[2], 0, 4, c)) return Failure{"/2", why};
  const auto pixels = static_cast<unsigned long long>(w) * static_cast<unsigned long long>(h);
  if (pixels != a.size() - 3)
    return Failure{"", "an SFImage of " + std::to_string(w) + "x" + std::to_string(h) +
                           " needs " + std::to_string(pixels) + " pixels"};
  if (pixels && c == 0) return Failure{"/2", "a non-empty SFImage needs 1 to 4 components"};
  out.width = static_cast<int>(w);
  out.height = static_cast<int>(h);
  out.numComponents = static_cast<int>(c);
  out.data.assign(pixels * static_cast<unsigned long long>(c), 0);
  const long long maxPixel = c == 4 ? 0xFFFFFFFFLL : (1LL << (8 * c)) - 1;
  for (unsigned long long p = 0; p < pixels; ++p) {
    long long v = 0;
    if (const char *why = toInt(a[p + 3], 0, maxPixel, v))
      return Failure{pointerToken(static_cast<std::size_t>(p + 3)), why};
    for (long long k = 0; k < c; ++k)
      out.data[p * c + k] = static_cast<unsigned char>((v >> (8 * (c - 1 - k))) & 0xFF);
  }
  return std::nullopt;
}

/// Appends array elements while the text stays within `max` bytes.
class Bounded {
public:
  explicit Bounded(std::size_t max) : max_(max) {}
  /// False once the text is past the limit; the caller stops there.
  bool raw(std::string_view json) {
    array_.raw(json);
    return array_.size() <= max_;
  }
  std::optional<std::string> done() const {
    std::string text = array_.done();
    if (text.size() > max_) return std::nullopt;
    return text;
  }

private:
  Arr array_;
  std::size_t max_;
};

/// `n` elements of at least one digit and one comma each cannot fit in `max`.
bool cannotFit(std::size_t n, std::size_t max) { return n > max / 2 + 1; }

std::optional<std::string> encodeImage(const core::SFImage &img, std::size_t max) {
  Bounded a(max);
  a.raw(number(img.width));
  a.raw(number(img.height));
  a.raw(number(img.numComponents));
  const std::size_t c = static_cast<std::size_t>(img.numComponents);
  if (c > 0) {
    if (cannotFit(img.data.size() / c, max)) return std::nullopt;
    for (std::size_t p = 0; p + c <= img.data.size(); p += c) {
      unsigned long long v = 0;
      for (std::size_t k = 0; k < c; ++k) v = (v << 8) | img.data[p + k];
      if (!a.raw(number(v))) return std::nullopt;
    }
  }
  return a.done();
}

/// The elements of `list` through `encode`, or nothing past `max` bytes.
template <class List, class F>
std::optional<std::string> encodeList(const List &list, std::size_t max, F &&encode) {
  if (cannotFit(list.size(), max)) return std::nullopt;
  Bounded a(max);
  for (const auto &e : list)
    if (!a.raw(encode(e))) return std::nullopt;
  return a.done();
}

// Apply `f` to the vector inside an MF value.
template <class F> auto withVector(FieldValue &value, F &&f) {
  // Named outside the lambda: clang 14 crashes on `f` in its trailing return type.
  using Result = decltype(f(std::declval<std::vector<int> &>()));
  return std::visit(
      [&](auto &v) -> Result {
        using V = std::decay_t<decltype(v)>;
        if constexpr (requires { typename V::value_type; v.push_back(*v.begin()); } &&
                      !std::is_same_v<V, std::string>)
          return f(v);
        else
          throw std::logic_error("not an MF value");
      },
      const_cast<FieldValue::Storage &>(value.storage()));
}

} // namespace

std::string wireTypeName(X3DFieldType type) { return x3d::codec::fieldTypeName(type); }

bool isValueType(X3DFieldType type) { return shapeOf(type).kind != Kind::Node; }

Decoded decodeValue(X3DFieldType type, const JsonValue &json) {
  const Shape s = shapeOf(type);
  auto ok = [&](auto v) { return Decoded{FieldValue::of(type, std::move(v)), {}}; };
  switch (s.kind) {
  case Kind::Node: return fail("", "node values are not field values");
  case Kind::Bool:
    if (!s.multi) {
      if (!json.isBool()) return fail("", "expected true or false");
      return ok(json.boolean);
    } else {
      if (!json.isArray()) return fail("", "expected an array");
      std::vector<bool> out;
      for (std::size_t i = 0; i < json.array().size(); ++i) {
        if (!json.array()[i].isBool()) return fail(pointerToken(i), "expected true or false");
        out.push_back(json.array()[i].boolean);
      }
      return ok(std::move(out));
    }
  case Kind::Int:
    if (!s.multi) {
      long long v = 0;
      if (const char *why = toInt(json, INT32_MIN, INT32_MAX, v)) return fail("", why);
      return ok(static_cast<int>(v));
    } else {
      if (!json.isArray()) return fail("", "expected an array");
      std::vector<int> out;
      for (std::size_t i = 0; i < json.array().size(); ++i) {
        long long v = 0;
        if (const char *why = toInt(json.array()[i], INT32_MIN, INT32_MAX, v))
          return fail(pointerToken(i), why);
        out.push_back(static_cast<int>(v));
      }
      return ok(std::move(out));
    }
  case Kind::String:
    if (!s.multi) {
      if (!json.isString()) return fail("", "expected a string");
      if (!validUtf8(json.str())) return fail("", "expected a string of Unicode scalar values");
      return ok(std::string(json.str()));
    } else {
      if (!json.isArray()) return fail("", "expected an array of strings");
      std::vector<std::string> out;
      for (std::size_t i = 0; i < json.array().size(); ++i) {
        if (!json.array()[i].isString()) return fail(pointerToken(i), "expected a string");
        if (!validUtf8(json.array()[i].str()))
          return fail(pointerToken(i), "expected a string of Unicode scalar values");
        out.push_back(std::string(json.array()[i].str()));
      }
      return ok(std::move(out));
    }
  case Kind::Image:
    if (!s.multi) {
      core::SFImage img{};
      if (auto f = image(json, img)) return fail(f->pointer, f->message);
      return ok(std::move(img));
    } else {
      if (!json.isArray()) return fail("", "expected an array of SFImage arrays");
      std::vector<core::SFImage> out(json.array().size());
      for (std::size_t i = 0; i < json.array().size(); ++i)
        if (auto f = image(json.array()[i], out[i]))
          return fail(pointerToken(i) + f->pointer, f->message);
      return ok(std::move(out));
    }
  case Kind::Float:
  case Kind::Double: break;
  }

  // Scalars travel as a JSON number; everything else as a flat array.
  if (!s.multi && s.width == 1) {
    if (s.kind == Kind::Float) {
      float f = 0;
      if (const char *why = toFloat(json, f)) return fail("", why);
      return ok(f);
    }
    double d = 0;
    if (const char *why = finiteNumber(json, d)) return fail("", why);
    return ok(d);
  }
  FieldValue out(type);
  if (s.kind == Kind::Float) {
    std::vector<float> flat;
    if (auto f = numbers(json, s.width, s.multi, flat)) return fail(f->pointer, f->message);
    std::span<const float> dst = out.floats();
    if (!s.multi) {
      std::memcpy(const_cast<float *>(dst.data()), flat.data(), flat.size() * sizeof(float));
      return {out, {}};
    }
    switch (type) {
    case T::MFFloat: return ok(flat);
    case T::MFVec2f: return ok(pack<core::SFVec2f>(flat, 2));
    case T::MFVec3f: return ok(pack<core::SFVec3f>(flat, 3));
    case T::MFColor: return ok(pack<core::SFColor>(flat, 3));
    case T::MFVec4f: return ok(pack<core::SFVec4f>(flat, 4));
    case T::MFColorRGBA: return ok(pack<core::SFColorRGBA>(flat, 4));
    case T::MFRotation: return ok(pack<core::SFRotation>(flat, 4));
    case T::MFMatrix3f: return ok(pack<core::SFMatrix3f>(flat, 9));
    case T::MFMatrix4f: return ok(pack<core::SFMatrix4f>(flat, 16));
    default: break;
    }
  } else {
    std::vector<double> flat;
    if (auto f = numbers(json, s.width, s.multi, flat)) return fail(f->pointer, f->message);
    std::span<const double> dst = out.doubles();
    if (!s.multi) {
      std::memcpy(const_cast<double *>(dst.data()), flat.data(), flat.size() * sizeof(double));
      return {out, {}};
    }
    switch (type) {
    case T::MFDouble: case T::MFTime: return ok(flat);
    case T::MFVec2d: return ok(pack<core::SFVec2d>(flat, 2));
    case T::MFVec3d: return ok(pack<core::SFVec3d>(flat, 3));
    case T::MFVec4d: return ok(pack<core::SFVec4d>(flat, 4));
    case T::MFQuaternion: return ok(pack<core::SFQuaternion>(flat, 4));
    case T::MFMatrix3d: return ok(pack<core::SFMatrix3d>(flat, 9));
    case T::MFMatrix4d: return ok(pack<core::SFMatrix4d>(flat, 16));
    default: break;
    }
  }
  return fail("", "unsupported field type");
}

Decoded decodeElement(X3DFieldType type, const JsonValue &json) {
  const Shape s = shapeOf(type);
  if (!s.multi || s.kind == Kind::Node) return fail("", "indexed edits need an MF field");
  // Tuple elements already have the flat-array form of a one-element MF value.
  if ((s.kind == Kind::Float || s.kind == Kind::Double) && s.width > 1)
    return decodeValue(type, json);
  // Wrap a scalar, string or SFImage in a one-element array and drop the
  // wrapper's "/0" from any pointer.
  const JsonValue wrapper = JsonValue::arrayOf(&json, 1);
  Decoded d = decodeValue(type, wrapper);
  if (!d.value) {
    auto &p = d.error.pointer;
    if (p == "/0") p.clear();
    else if (p.rfind("/0/", 0) == 0) p.erase(0, 2);
  }
  return d;
}

std::string encodeValue(const FieldValue &value) {
  return *encodeValueWithin(value, std::numeric_limits<std::size_t>::max());
}

std::optional<std::string> encodeValueWithin(const FieldValue &value, std::size_t max) {
  const Shape s = shapeOf(value.type());
  const auto scalar = [&](std::string text) -> std::optional<std::string> {
    if (text.size() > max) return std::nullopt;
    return text;
  };
  switch (s.kind) {
  case Kind::Node: return scalar("null");
  case Kind::Bool:
    if (!s.multi) return scalar(boolean(*value.get<bool>()));
    return encodeList(*value.get<std::vector<bool>>(), max, [](bool b) { return boolean(b); });
  case Kind::Int:
    if (!s.multi) return scalar(number(*value.get<int>()));
    return encodeList(*value.get<std::vector<int>>(), max, [](int i) { return number(i); });
  case Kind::String:
    if (!s.multi) {
      const auto &text = *value.get<std::string>();
      if (text.size() > max) return std::nullopt;
      return scalar(quote(text));
    } else {
      Bounded a(max);
      for (const auto &t : *value.get<std::vector<std::string>>())
        if (t.size() > max || !a.raw(quote(t))) return std::nullopt;
      return a.done();
    }
  case Kind::Image:
    if (!s.multi) return encodeImage(*value.get<core::SFImage>(), max);
    else {
      Bounded a(max);
      for (const auto &img : *value.get<std::vector<core::SFImage>>()) {
        const auto one = encodeImage(img, max);
        if (!one || !a.raw(*one)) return std::nullopt;
      }
      return a.done();
    }
  case Kind::Float: {
    const auto f = value.floats();
    if (!s.multi && s.width == 1) return scalar(number(f.empty() ? 0.0f : f[0]));
    return encodeList(f, max, [](float x) { return number(x); });
  }
  case Kind::Double: {
    const auto d = value.doubles();
    if (!s.multi && s.width == 1) return scalar(number(d.empty() ? 0.0 : d[0]));
    return encodeList(d, max, [](double x) { return number(x); });
  }
  }
  return scalar("null");
}

std::size_t elementCount(const FieldValue &value) {
  return withVector(const_cast<FieldValue &>(value), [](auto &v) { return v.size(); });
}

bool setElement(FieldValue &value, std::size_t index, const FieldValue &element) {
  return withVector(value, [&](auto &v) {
    using V = std::decay_t<decltype(v)>;
    const auto *e = element.get<V>();
    if (!e || e->size() != 1 || index >= v.size()) return false;
    v[index] = (*e)[0];
    return true;
  });
}

void appendElement(FieldValue &value, const FieldValue &element) {
  withVector(value, [&](auto &v) {
    using V = std::decay_t<decltype(v)>;
    const auto *e = element.get<V>();
    if (e && e->size() == 1) v.push_back((*e)[0]);
    return true;
  });
}

bool removeElement(FieldValue &value, std::size_t index) {
  return withVector(value, [&](auto &v) {
    if (index >= v.size()) return false;
    v.erase(v.begin() + static_cast<std::ptrdiff_t>(index));
    return true;
  });
}

} // namespace x3d::x3drc
