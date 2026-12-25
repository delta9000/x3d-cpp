#ifndef X3D_C_FIELD_VALUE_HPP
#define X3D_C_FIELD_VALUE_HPP

#include "x3d/x3d_c.h"

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "FieldValueFwd.hpp"

#include <string>
#include <variant>
#include <vector>

struct x3d_field_value {
  struct Strings {
    explicit Strings(std::vector<std::string> source);
    Strings(Strings &&) noexcept = default; // slices point into the transferred text

    std::vector<std::string> text;
    std::vector<x3d_string> slices;
  };

  struct Images {
    explicit Images(std::vector<x3d::core::SFImage> source);
    Images(Images &&) noexcept = default; // views point into the transferred pixels

    std::vector<x3d::core::SFImage> images;
    std::vector<x3d_image> views;
  };

  x3d_field_type type;
  size_t count;
  std::variant<std::vector<uint8_t>, std::vector<int32_t>, std::vector<float>,
               std::vector<double>, Strings, Images> data;

  x3d_value view() const;
};

namespace x3d::c_api {

struct Error {
  x3d_status status;
  const char *message;
};

// A failure whose message is not a literal.
struct OwnedError {
  x3d_status status;
  std::string message;
  uint32_t line = 0; // of the input, where it did not parse
};

inline void require(bool condition, x3d_status status, const char *message) {
  if (!condition) throw Error{status, message};
}

void checkReadable(const core::FieldInfo &field);
x3d_field_value wireValue(const runtime::FieldValue &value);
x3d_field_value readValue(const core::FieldInfo &field, const core::X3DNode &node);
runtime::FieldValue copyInput(const core::FieldInfo &field, const x3d_value &value);
// The C tag of a field's type (SFNODE/MFNODE for node fields, 0 if unsupported).
x3d_field_type typeTag(const core::FieldInfo &field);
x3d_field_type typeTag(core::X3DFieldType type);

} // namespace x3d::c_api
#endif
