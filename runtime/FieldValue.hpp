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

#include <any>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace x3d::runtime {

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

  // Instantiate the variant's per-alternative operations once in the library.
  FieldValue(const FieldValue &);
  FieldValue(FieldValue &&) noexcept;
  FieldValue &operator=(const FieldValue &);
  FieldValue &operator=(FieldValue &&) noexcept;
  ~FieldValue();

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

  bool operator==(const FieldValue &) const;

private:
  core::X3DFieldType type_;
  Storage storage_;
};

/// The current value of reflected field `field` of `node` (enum fields as
/// tokens; an inputOutput or initializeOnly author field declared without a
/// value gives its type's default). Nothing when the field cannot be read or
/// holds no value (an outputOnly field never sent).
std::optional<FieldValue> readFieldValue(const nodes::X3DNode &node, const core::FieldInfo &field);

/// True when `a` and `b` hold the same value of `type`. Unlike
/// FieldValue::operator==, a NaN component equals a NaN component, so a value
/// compared with itself is always the same. False when either is not a value
/// of `type`. SFNode/MFNode compare node identity.
bool sameFieldValue(core::X3DFieldType type, const std::any &a, const std::any &b);

} // namespace x3d::runtime

namespace x3d::codec {

/// The strict text codec's result owns the parsed value on success.
struct FieldValueParse {
  std::optional<x3d::runtime::FieldValue> value; // set on success
  std::string error;                             // why not, naming the component
  explicit operator bool() const { return value.has_value(); }
};

} // namespace x3d::codec

#endif // X3D_RUNTIME_FIELD_VALUE_HPP
