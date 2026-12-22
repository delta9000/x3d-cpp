// FieldValueVisit.hpp — typed, borrow-first access to a reflected data field
// (everything but SFNode/MFNode), and the heap bytes a copy of it costs.
// namespace x3d::runtime.
#ifndef X3D_RUNTIME_FIELD_VALUE_VISIT_HPP
#define X3D_RUNTIME_FIELD_VALUE_VISIT_HPP

#include "CoreTypes.hpp"
#include "FieldRead.hpp"

#include <cstddef>
#include <string>
#include <type_traits>
#include <vector>

namespace x3d::runtime {

/// Call `fn(value)` with `f`'s value in `n` as its C++ type and return true.
/// SFEnum/MFEnum fields pass their token string. Returns false, without calling
/// `fn`, for node fields and for a field that cannot be read.
template <class Fn>
bool visitDataField(const x3d::nodes::X3DNode &n, const x3d::core::FieldInfo &f, Fn &&fn) {
  using x3d::core::X3DFieldType;
  using x3d::core::SFBool;
  using x3d::core::SFColor;
  using x3d::core::SFColorRGBA;
  using x3d::core::SFDouble;
  using x3d::core::SFFloat;
  using x3d::core::SFImage;
  using x3d::core::SFInt32;
  using x3d::core::SFMatrix3d;
  using x3d::core::SFMatrix3f;
  using x3d::core::SFMatrix4d;
  using x3d::core::SFMatrix4f;
  using x3d::core::SFQuaternion;
  using x3d::core::SFRotation;
  using x3d::core::SFString;
  using x3d::core::SFTime;
  using x3d::core::SFVec2d;
  using x3d::core::SFVec2f;
  using x3d::core::SFVec3d;
  using x3d::core::SFVec3f;
  using x3d::core::SFVec4d;
  using x3d::core::SFVec4f;
  using x3d::core::MFBool;
  using x3d::core::MFColor;
  using x3d::core::MFColorRGBA;
  using x3d::core::MFDouble;
  using x3d::core::MFFloat;
  using x3d::core::MFImage;
  using x3d::core::MFInt32;
  using x3d::core::MFMatrix3d;
  using x3d::core::MFMatrix3f;
  using x3d::core::MFMatrix4d;
  using x3d::core::MFMatrix4f;
  using x3d::core::MFQuaternion;
  using x3d::core::MFRotation;
  using x3d::core::MFString;
  using x3d::core::MFTime;
  using x3d::core::MFVec2d;
  using x3d::core::MFVec2f;
  using x3d::core::MFVec3d;
  using x3d::core::MFVec3f;
  using x3d::core::MFVec4d;
  using x3d::core::MFVec4f;
  const auto as = [&](auto tag) {
    using T = typename decltype(tag)::type;
    const FieldRef<T> value(n, f);
    if (!value) return false;
    fn(*value);
    return true;
  };
#define X3D_VISIT_FIELD(NAME)                                                  \
  case X3DFieldType::NAME:                                                     \
    return as(std::type_identity<NAME>{});
  switch (f.type) {
    X3D_VISIT_FIELD(SFBool) X3D_VISIT_FIELD(SFColor) X3D_VISIT_FIELD(SFColorRGBA)
    X3D_VISIT_FIELD(SFDouble) X3D_VISIT_FIELD(SFFloat) X3D_VISIT_FIELD(SFImage)
    X3D_VISIT_FIELD(SFInt32) X3D_VISIT_FIELD(SFMatrix3d) X3D_VISIT_FIELD(SFMatrix3f)
    X3D_VISIT_FIELD(SFMatrix4d) X3D_VISIT_FIELD(SFMatrix4f) X3D_VISIT_FIELD(SFQuaternion)
    X3D_VISIT_FIELD(SFRotation) X3D_VISIT_FIELD(SFString) X3D_VISIT_FIELD(SFTime)
    X3D_VISIT_FIELD(SFVec2d) X3D_VISIT_FIELD(SFVec2f) X3D_VISIT_FIELD(SFVec3d)
    X3D_VISIT_FIELD(SFVec3f) X3D_VISIT_FIELD(SFVec4d) X3D_VISIT_FIELD(SFVec4f)
    X3D_VISIT_FIELD(MFBool) X3D_VISIT_FIELD(MFColor) X3D_VISIT_FIELD(MFColorRGBA)
    X3D_VISIT_FIELD(MFDouble) X3D_VISIT_FIELD(MFFloat) X3D_VISIT_FIELD(MFImage)
    X3D_VISIT_FIELD(MFInt32) X3D_VISIT_FIELD(MFMatrix3d) X3D_VISIT_FIELD(MFMatrix3f)
    X3D_VISIT_FIELD(MFMatrix4d) X3D_VISIT_FIELD(MFMatrix4f) X3D_VISIT_FIELD(MFQuaternion)
    X3D_VISIT_FIELD(MFRotation) X3D_VISIT_FIELD(MFString) X3D_VISIT_FIELD(MFTime)
    X3D_VISIT_FIELD(MFVec2d) X3D_VISIT_FIELD(MFVec2f) X3D_VISIT_FIELD(MFVec3d)
    X3D_VISIT_FIELD(MFVec3f) X3D_VISIT_FIELD(MFVec4d) X3D_VISIT_FIELD(MFVec4f)
  case X3DFieldType::SFEnum:
  case X3DFieldType::MFEnum: {
    if (!f.getEnumString) return false;
    const std::string token = f.getEnumString(n);
    fn(token);
    return true;
  }
  default:
    return false;
  }
#undef X3D_VISIT_FIELD
}

/// Element and character bytes a copy of `value` allocates. Scalars cost none:
/// they live in the node that the node limit already counts.
template <class T> std::size_t fieldDataBytes(const T &) { return 0; }
inline std::size_t fieldDataBytes(const std::string &s) { return s.size(); }
inline std::size_t fieldDataBytes(const x3d::core::SFImage &i) { return i.data.size(); }
inline std::size_t fieldDataBytes(const std::vector<bool> &v) { return v.size() / 8; }
template <class T> std::size_t fieldDataBytes(const std::vector<T> &v) {
  std::size_t bytes = v.size() * sizeof(T);
  if constexpr (std::is_same_v<T, std::string> || std::is_same_v<T, x3d::core::SFImage>)
    for (const auto &e : v) bytes += fieldDataBytes(e);
  return bytes;
}

/// The bytes a copy of a boxed field value allocates; zero for scalars, node
/// values (the node limit counts those) and unrecognized types.
inline std::size_t boxedFieldDataBytes(const std::any &value) {
  std::size_t bytes = 0;
  const auto as = [&](auto tag) {
    using T = typename decltype(tag)::type;
    const T *v = std::any_cast<T>(&value);
    if (v) bytes = fieldDataBytes(*v);
    return v != nullptr;
  };
  using x3d::core::SFImage;
  using x3d::core::SFString;
  using x3d::core::MFBool;
  using x3d::core::MFColor;
  using x3d::core::MFColorRGBA;
  using x3d::core::MFDouble;
  using x3d::core::MFFloat;
  using x3d::core::MFImage;
  using x3d::core::MFInt32;
  using x3d::core::MFMatrix3d;
  using x3d::core::MFMatrix3f;
  using x3d::core::MFMatrix4d;
  using x3d::core::MFMatrix4f;
  using x3d::core::MFQuaternion;
  using x3d::core::MFRotation;
  using x3d::core::MFString;
  using x3d::core::MFVec2d;
  using x3d::core::MFVec2f;
  using x3d::core::MFVec3d;
  using x3d::core::MFVec3f;
  using x3d::core::MFVec4d;
  using x3d::core::MFVec4f;
  const auto any = [&](auto... tag) { return (as(tag) || ...); };
  any(std::type_identity<SFString>{}, std::type_identity<SFImage>{},
      std::type_identity<MFBool>{}, std::type_identity<MFColor>{},
      std::type_identity<MFColorRGBA>{}, std::type_identity<MFDouble>{},
      std::type_identity<MFFloat>{}, std::type_identity<MFImage>{},
      std::type_identity<MFInt32>{}, std::type_identity<MFMatrix3d>{},
      std::type_identity<MFMatrix3f>{}, std::type_identity<MFMatrix4d>{},
      std::type_identity<MFMatrix4f>{}, std::type_identity<MFQuaternion>{},
      std::type_identity<MFRotation>{}, std::type_identity<MFString>{},
      std::type_identity<MFVec2d>{}, std::type_identity<MFVec2f>{},
      std::type_identity<MFVec3d>{}, std::type_identity<MFVec3f>{},
      std::type_identity<MFVec4d>{}, std::type_identity<MFVec4f>{});
  return bytes;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_FIELD_VALUE_VISIT_HPP
