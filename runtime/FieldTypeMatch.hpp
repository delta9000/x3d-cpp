// FieldTypeMatch.hpp — field-type equality for ROUTE and IS checks.
// namespace x3d::runtime.
//
// The generated bindings store a bounded SFString or MFString field (such as
// GeneratedCubeMapTexture.update) as SFEnum or MFEnum. On the wire they are
// still SFString and MFString (ISO/IEC 19775-1 §4.4.8.2 requires equal field
// types, not equal storage), so a ROUTE or IS between the two is legal. An
// enum sink still ignores a token outside its choice list on delivery.
#ifndef X3D_RUNTIME_FIELD_TYPE_MATCH_HPP
#define X3D_RUNTIME_FIELD_TYPE_MATCH_HPP

#include "x3d/core/X3DReflection.hpp"

namespace x3d::runtime {

/// The X3D field type a reflected field type carries on the wire.
constexpr x3d::core::X3DFieldType wireFieldType(x3d::core::X3DFieldType t) {
  using x3d::core::X3DFieldType;
  if (t == X3DFieldType::SFEnum) return X3DFieldType::SFString;
  if (t == X3DFieldType::MFEnum) return X3DFieldType::MFString;
  return t;
}

/// True when a ROUTE or IS may connect fields of types `a` and `b`.
constexpr bool sameWireType(x3d::core::X3DFieldType a, x3d::core::X3DFieldType b) {
  return wireFieldType(a) == wireFieldType(b);
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_FIELD_TYPE_MATCH_HPP
