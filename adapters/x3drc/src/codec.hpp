// Field values on the X3DRC wire (the value forms of the X3D JSON encoding
// draft, ISO/IEC 19776-5): strict decoding with a JSON Pointer to the
// offending component, and encoding in the shortest round-trip form.
#ifndef X3DRC_CODEC_HPP
#define X3DRC_CODEC_HPP

#include "json.hpp"

#include "FieldValue.hpp"

#include <optional>
#include <string>

namespace x3d::x3drc {

using x3d::core::X3DFieldType;
using x3d::runtime::FieldValue;

/// Why a value did not decode. `pointer` is relative to the decoded value
/// (empty for the value itself, "/3" for the fourth number of a flat array).
struct DecodeError {
  std::string pointer;
  std::string message;
};

struct Decoded {
  std::optional<FieldValue> value;
  DecodeError error;
};

/// The X3D type name that travels on the wire: SFEnum and MFEnum are SFString
/// and MFString there.
std::string wireTypeName(X3DFieldType type);

/// Whether the codec handles `type`: every type but SFNode and MFNode.
bool isValueType(X3DFieldType type);

/// Decode `json` as a value of `type` (not a node type). Enum types decode
/// as token strings; the caller checks the tokens against the field.
Decoded decodeValue(X3DFieldType type, const JsonValue &json);

/// Decode one element of MF type `type` (the wire form of its SF type: a
/// number for MFFloat, a flat tuple for MFVec3f, an SFImage array for
/// MFImage) as an MF value of length one.
Decoded decodeElement(X3DFieldType type, const JsonValue &json);

/// The wire form of `value` (not a node type).
std::string encodeValue(const FieldValue &value);
/// The same text, or nothing when it is longer than `max` bytes. Stops
/// encoding there, so the cost follows `max` and not the size of the value.
std::optional<std::string> encodeValueWithin(const FieldValue &value, std::size_t max);

/// The number of X3D elements in an MF value.
std::size_t elementCount(const FieldValue &value);

/// Indexed edits on an MF value, with `element` an MF value of the same type
/// and length one. They return false when `index` is out of range.
bool setElement(FieldValue &value, std::size_t index, const FieldValue &element);
void appendElement(FieldValue &value, const FieldValue &element);
bool removeElement(FieldValue &value, std::size_t index);

} // namespace x3d::x3drc

#endif // X3DRC_CODEC_HPP
