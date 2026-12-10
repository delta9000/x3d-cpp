// FieldValue.hpp — one typed value for every X3D field type.
// The generated reflection thunks pass std::any; a binding, a wire protocol or
// a tool that handles values generically uses FieldValue instead, so it needs
// one switch on X3DFieldType rather than an any_cast per C++ type. The
// alternatives are the generated storage types, so converting to and from the
// thunks' std::any copies the value and does nothing else.
#ifndef X3D_RUNTIME_FIELD_VALUE_HPP
#define X3D_RUNTIME_FIELD_VALUE_HPP

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <any>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

// MF tuple values are viewed as flat scalar arrays (FieldValue::floats and
// doubles), which needs the tuple types to be tightly packed scalars.
#define X3D_FIELD_VALUE_PACKED(T, S, N)                                                  \
  static_assert(sizeof(x3d::core::T) == sizeof(S) * (N) &&                               \
                    alignof(x3d::core::T) == alignof(S) &&                               \
                    std::is_standard_layout_v<x3d::core::T> &&                           \
                    std::is_trivially_copyable_v<x3d::core::T>,                          \
                #T " must be " #N " packed " #S "s");
X3D_FIELD_VALUE_PACKED(SFVec2f, float, 2)
X3D_FIELD_VALUE_PACKED(SFVec3f, float, 3)
X3D_FIELD_VALUE_PACKED(SFVec4f, float, 4)
X3D_FIELD_VALUE_PACKED(SFColor, float, 3)
X3D_FIELD_VALUE_PACKED(SFColorRGBA, float, 4)
X3D_FIELD_VALUE_PACKED(SFRotation, float, 4)
X3D_FIELD_VALUE_PACKED(SFMatrix3f, float, 9)
X3D_FIELD_VALUE_PACKED(SFMatrix4f, float, 16)
X3D_FIELD_VALUE_PACKED(SFVec2d, double, 2)
X3D_FIELD_VALUE_PACKED(SFVec3d, double, 3)
X3D_FIELD_VALUE_PACKED(SFVec4d, double, 4)
X3D_FIELD_VALUE_PACKED(SFQuaternion, double, 4)
X3D_FIELD_VALUE_PACKED(SFMatrix3d, double, 9)
X3D_FIELD_VALUE_PACKED(SFMatrix4d, double, 16)
#undef X3D_FIELD_VALUE_PACKED

/**
 * @brief A field value tagged with its X3D field type.
 * @details `type()` decides the meaning: SFTime and SFDouble both hold a
 *          double, SFString and SFEnum both hold a std::string. Enum values
 *          are X3D tokens (MFEnum one token per element). Node values are the
 *          shared nodes themselves; X3DExecutionContext::idOf gives their
 *          identities. MFBool keeps the generated std::vector<bool>.
 */
class FieldValue {
public:
  using Storage = std::variant<
      bool, int, float, double, std::string, core::SFVec2f, core::SFVec3f, core::SFVec4f,
      core::SFVec2d, core::SFVec3d, core::SFVec4d, core::SFColor, core::SFColorRGBA,
      core::SFRotation, core::SFQuaternion, core::SFMatrix3f, core::SFMatrix4f,
      core::SFMatrix3d, core::SFMatrix4d, core::SFImage, core::SFNode, std::vector<bool>,
      std::vector<int>, std::vector<float>, std::vector<double>, std::vector<std::string>,
      std::vector<core::SFVec2f>, std::vector<core::SFVec3f>, std::vector<core::SFVec4f>,
      std::vector<core::SFVec2d>, std::vector<core::SFVec3d>, std::vector<core::SFVec4d>,
      std::vector<core::SFColor>, std::vector<core::SFColorRGBA>,
      std::vector<core::SFRotation>, std::vector<core::SFQuaternion>,
      std::vector<core::SFMatrix3f>, std::vector<core::SFMatrix4f>,
      std::vector<core::SFMatrix3d>, std::vector<core::SFMatrix4d>,
      std::vector<core::SFImage>, core::MFNode>;

  /// The X3D field default, including -1 for SFTime, identity matrices and
  /// (0 0 0 1) for homogeneous vectors.
  explicit FieldValue(core::X3DFieldType type = core::X3DFieldType::SFBool);

  /// A value of `type` holding `v`. Throws std::invalid_argument when `T` is
  /// not the storage type of `type` (for example a double for an SFFloat).
  template <class T> static FieldValue of(core::X3DFieldType type, T v) {
    FieldValue out(type);
    if (!std::holds_alternative<std::decay_t<T>>(out.storage_))
      throw std::invalid_argument("FieldValue::of: wrong storage type for the field type");
    out.storage_ = std::move(v);
    return out;
  }

  core::X3DFieldType type() const { return type_; }
  bool isMF() const;

  /// The stored value when `T` is the storage type, else null.
  template <class T> const T *get() const { return std::get_if<T>(&storage_); }
  template <class T> T *get() { return std::get_if<T>(&storage_); }
  const Storage &storage() const { return storage_; }

  /// SF and MF float tuples and floats as one flat array aliasing the
  /// storage (an MFVec3f of n values gives 3n floats). Empty for other types.
  std::span<const float> floats() const;
  /// The same for double-precision types (SFDouble, SFTime, Vec*d, ...).
  std::span<const double> doubles() const;

  /// The value as the generated reflection thunks take it. An enum value
  /// becomes its token string (MFEnum tokens joined by spaces), which
  /// X3DExecutionContext::writeField, postEvent and retained ingress accept.
  std::any toAny() const;
  /// A thunk's value as a FieldValue, or nothing when `v` does not hold the
  /// storage type of `type`. Enum types take a token string or an MFString.
  static std::optional<FieldValue> fromAny(core::X3DFieldType type, const std::any &v);

  bool operator==(const FieldValue &) const = default;

private:
  core::X3DFieldType type_;
  Storage storage_;
};

/// The current value of reflected field `field` of `node` (enum fields as
/// tokens; an inputOutput or initializeOnly author field declared without a
/// value gives its type's default). Nothing when the field cannot be read or
/// holds no value (an outputOnly field never sent).
std::optional<FieldValue> readFieldValue(const nodes::X3DNode &node, const core::FieldInfo &field);

// --- implementation ---------------------------------------------------------

namespace field_value_detail {
template <class T> inline constexpr std::size_t scalars = 0;
#define X3D_FV_SCALARS(T, N) template <> inline constexpr std::size_t scalars<core::T> = N;
X3D_FV_SCALARS(SFVec2f, 2) X3D_FV_SCALARS(SFVec3f, 3) X3D_FV_SCALARS(SFVec4f, 4)
X3D_FV_SCALARS(SFColor, 3) X3D_FV_SCALARS(SFColorRGBA, 4) X3D_FV_SCALARS(SFRotation, 4)
X3D_FV_SCALARS(SFMatrix3f, 9) X3D_FV_SCALARS(SFMatrix4f, 16)
X3D_FV_SCALARS(SFVec2d, 2) X3D_FV_SCALARS(SFVec3d, 3) X3D_FV_SCALARS(SFVec4d, 4)
X3D_FV_SCALARS(SFQuaternion, 4) X3D_FV_SCALARS(SFMatrix3d, 9) X3D_FV_SCALARS(SFMatrix4d, 16)
#undef X3D_FV_SCALARS
template <> inline constexpr std::size_t scalars<float> = 1;
template <> inline constexpr std::size_t scalars<double> = 1;

template <class S> struct ScalarOf { using type = void; };
#define X3D_FV_SCALAR_OF(T, S) template <> struct ScalarOf<core::T> { using type = S; };
X3D_FV_SCALAR_OF(SFVec2f, float) X3D_FV_SCALAR_OF(SFVec3f, float) X3D_FV_SCALAR_OF(SFVec4f, float)
X3D_FV_SCALAR_OF(SFColor, float) X3D_FV_SCALAR_OF(SFColorRGBA, float)
X3D_FV_SCALAR_OF(SFRotation, float) X3D_FV_SCALAR_OF(SFMatrix3f, float)
X3D_FV_SCALAR_OF(SFMatrix4f, float) X3D_FV_SCALAR_OF(SFVec2d, double)
X3D_FV_SCALAR_OF(SFVec3d, double) X3D_FV_SCALAR_OF(SFVec4d, double)
X3D_FV_SCALAR_OF(SFQuaternion, double) X3D_FV_SCALAR_OF(SFMatrix3d, double)
X3D_FV_SCALAR_OF(SFMatrix4d, double)
#undef X3D_FV_SCALAR_OF
template <> struct ScalarOf<float> { using type = float; };
template <> struct ScalarOf<double> { using type = double; };

template <class S, class V> std::span<const S> flat(const V &v) {
  using T = std::decay_t<V>;
  if constexpr (std::is_same_v<typename ScalarOf<T>::type, S>) {
    return {reinterpret_cast<const S *>(&v), scalars<T>};
  } else if constexpr (requires { typename T::value_type; } && !std::is_same_v<T, std::string> &&
                       !std::is_same_v<T, std::vector<bool>>) {
    using E = typename T::value_type;
    if constexpr (std::is_same_v<typename ScalarOf<E>::type, S>)
      return {reinterpret_cast<const S *>(v.data()), v.size() * scalars<E>};
    else
      return {};
  } else {
    return {};
  }
}

inline std::vector<std::string> splitTokens(const std::string &s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',') {
      if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
    } else {
      cur += c;
    }
  }
  if (!cur.empty()) out.push_back(std::move(cur));
  return out;
}
} // namespace field_value_detail

inline FieldValue::FieldValue(core::X3DFieldType type) : type_(type) {
  using T = core::X3DFieldType;
  auto identity3 = [](auto m) { for (int i = 0; i < 3; ++i) m.matrix[i][i] = 1; return m; };
  auto identity4 = [](auto m) { for (int i = 0; i < 4; ++i) m.matrix[i][i] = 1; return m; };
  switch (type) {
  case T::SFBool: storage_ = false; break;
  case T::SFInt32: storage_ = 0; break;
  case T::SFFloat: storage_ = 0.0f; break;
  case T::SFDouble: storage_ = 0.0; break;
  case T::SFTime: storage_ = -1.0; break;
  case T::SFString: case T::SFEnum: storage_ = std::string(); break;
  case T::SFVec2f: storage_ = SFVec2f{}; break;
  case T::SFVec3f: storage_ = SFVec3f{}; break;
  case T::SFVec4f: storage_ = SFVec4f{0, 0, 0, 1}; break;
  case T::SFVec2d: storage_ = SFVec2d{}; break;
  case T::SFVec3d: storage_ = SFVec3d{}; break;
  case T::SFVec4d: storage_ = SFVec4d{0, 0, 0, 1}; break;
  case T::SFColor: storage_ = SFColor{}; break;
  case T::SFColorRGBA: storage_ = SFColorRGBA{}; break;
  case T::SFRotation: storage_ = SFRotation{0, 0, 1, 0}; break;
  case T::SFQuaternion: storage_ = SFQuaternion{0, 0, 0, 1}; break;
  case T::SFMatrix3f: storage_ = identity3(SFMatrix3f{}); break;
  case T::SFMatrix4f: storage_ = identity4(SFMatrix4f{}); break;
  case T::SFMatrix3d: storage_ = identity3(SFMatrix3d{}); break;
  case T::SFMatrix4d: storage_ = identity4(SFMatrix4d{}); break;
  case T::SFImage: storage_ = SFImage{0, 0, 0, {}}; break;
  case T::SFNode: storage_ = SFNode{}; break;
  case T::MFBool: storage_ = std::vector<bool>{}; break;
  case T::MFInt32: storage_ = std::vector<int>{}; break;
  case T::MFFloat: storage_ = std::vector<float>{}; break;
  case T::MFDouble: case T::MFTime: storage_ = std::vector<double>{}; break;
  case T::MFString: case T::MFEnum: storage_ = std::vector<std::string>{}; break;
  case T::MFVec2f: storage_ = MFVec2f{}; break;
  case T::MFVec3f: storage_ = MFVec3f{}; break;
  case T::MFVec4f: storage_ = MFVec4f{}; break;
  case T::MFVec2d: storage_ = MFVec2d{}; break;
  case T::MFVec3d: storage_ = MFVec3d{}; break;
  case T::MFVec4d: storage_ = MFVec4d{}; break;
  case T::MFColor: storage_ = MFColor{}; break;
  case T::MFColorRGBA: storage_ = MFColorRGBA{}; break;
  case T::MFRotation: storage_ = MFRotation{}; break;
  case T::MFQuaternion: storage_ = MFQuaternion{}; break;
  case T::MFMatrix3f: storage_ = MFMatrix3f{}; break;
  case T::MFMatrix4f: storage_ = MFMatrix4f{}; break;
  case T::MFMatrix3d: storage_ = MFMatrix3d{}; break;
  case T::MFMatrix4d: storage_ = MFMatrix4d{}; break;
  case T::MFImage: storage_ = MFImage{}; break;
  case T::MFNode: storage_ = MFNode{}; break;
  default: throw std::invalid_argument("FieldValue: unknown field type");
  }
}

inline bool FieldValue::isMF() const {
  return (type_ >= core::X3DFieldType::MFBool && type_ <= core::X3DFieldType::MFVec4f) ||
         type_ == core::X3DFieldType::MFEnum;
}

inline std::span<const float> FieldValue::floats() const {
  return std::visit([](const auto &v) { return field_value_detail::flat<float>(v); }, storage_);
}

inline std::span<const double> FieldValue::doubles() const {
  return std::visit([](const auto &v) { return field_value_detail::flat<double>(v); }, storage_);
}

inline std::any FieldValue::toAny() const {
  if (type_ == core::X3DFieldType::MFEnum) {
    std::string joined;
    for (const auto &t : std::get<std::vector<std::string>>(storage_)) {
      if (!joined.empty()) joined += ' ';
      joined += t;
    }
    return joined;
  }
  return std::visit([](const auto &v) { return std::any(v); }, storage_);
}

inline std::optional<FieldValue> FieldValue::fromAny(core::X3DFieldType type, const std::any &v) {
  FieldValue out(type);
  if (type == core::X3DFieldType::MFEnum) {
    if (const auto *s = std::any_cast<std::string>(&v)) {
      out.storage_ = field_value_detail::splitTokens(*s);
      return out;
    }
  }
  const bool ok = std::visit(
      [&](auto &slot) {
        using T = std::decay_t<decltype(slot)>;
        if (const auto *p = std::any_cast<T>(&v)) {
          slot = *p;
          return true;
        }
        return false;
      },
      out.storage_);
  if (!ok) return std::nullopt;
  return out;
}

inline std::optional<FieldValue> readFieldValue(const nodes::X3DNode &node,
                                                const core::FieldInfo &field) {
  if (field.isEnum()) {
    if (!field.getEnumString) return std::nullopt;
    return FieldValue::fromAny(field.type, std::any(field.getEnumString(node)));
  }
  if (!field.get) return std::nullopt;
  const std::any v = field.get(node);
  // An initializeOnly or inputOutput author field declared without a value
  // stores nothing and holds its type's default. An outputOnly field that has
  // never been sent has no value.
  if (!v.has_value()) {
    if (field.access == core::AccessType::InputOutput ||
        field.access == core::AccessType::InitializeOnly)
      return FieldValue(field.type);
    return std::nullopt;
  }
  return FieldValue::fromAny(field.type, v);
}

/// True when `a` and `b` hold the same value of `type`. Unlike
/// FieldValue::operator==, a NaN component equals a NaN component, so a value
/// compared with itself is always the same. False when either is not a value
/// of `type`. SFNode/MFNode compare node identity.
inline bool sameFieldValue(core::X3DFieldType type, const std::any &a, const std::any &b) {
  const auto fa = FieldValue::fromAny(type, a);
  const auto fb = FieldValue::fromAny(type, b);
  if (!fa || !fb) return false;
  if (*fa == *fb) return true;
  auto sameSpan = [](auto x, auto y) {
    if (x.empty() || x.size() != y.size()) return false;
    for (std::size_t i = 0; i < x.size(); ++i)
      if (!(x[i] == y[i]) && !(x[i] != x[i] && y[i] != y[i])) return false;
    return true;
  };
  return sameSpan(fa->floats(), fb->floats()) || sameSpan(fa->doubles(), fb->doubles());
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_FIELD_VALUE_HPP
