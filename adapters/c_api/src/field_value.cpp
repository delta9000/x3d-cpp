#include "field_value.hpp"

#include "FieldValue.hpp"
#include "ProtoNameMaps.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <limits>
#include <string_view>
#include <type_traits>
#include <utility>

x3d_field_value::Strings::Strings(std::vector<std::string> source)
    : text(std::move(source)) {
  slices.reserve(text.size());
  for (const auto &string : text) slices.push_back({string.data(), string.size()});
}

x3d_field_value::Images::Images(std::vector<x3d::core::SFImage> source)
    : images(std::move(source)) {
  views.reserve(images.size());
  for (const auto &image : images)
    views.push_back({image.width, image.height, image.numComponents, image.data.data()});
}

x3d_value x3d_field_value::view() const {
  const void *pointer = std::visit([](const auto &values) -> const void * {
    using T = std::decay_t<decltype(values)>;
    if constexpr (std::is_same_v<T, Strings>)
      return values.slices.data();
    else if constexpr (std::is_same_v<T, Images>)
      return values.views.data();
    else
      return values.data();
  }, data);
  return {type, count, pointer};
}

namespace x3d::c_api {
namespace {

using namespace core;

static_assert(std::numeric_limits<SFInt32>::digits == 31);

template <class Native, class Wire, size_t Width>
void append(std::vector<Wire> &out, const Native &value) {
  if constexpr (Width == 1) {
    out.push_back(static_cast<Wire>(value));
  } else if constexpr (Width == 2) {
    const auto &[a, b] = value;
    out.insert(out.end(), {a, b});
  } else if constexpr (Width == 3) {
    const auto &[a, b, c] = value;
    out.insert(out.end(), {a, b, c});
  } else if constexpr (Width == 4) {
    const auto &[a, b, c, d] = value;
    out.insert(out.end(), {a, b, c, d});
  } else {
    for (const auto &row : value.matrix) out.insert(out.end(), row, row + std::size(row));
  }
}

template <class Native, class Wire, size_t Width>
Native decode(const Wire *value) {
  if constexpr (std::is_same_v<Native, bool>) {
    require(*value <= 1, X3D_ERR_ARGUMENT, "boolean values must be 0 or 1");
    return *value != 0;
  } else if constexpr (Width == 1) {
    return static_cast<Native>(*value);
  } else if constexpr (Width == 2) {
    return Native{value[0], value[1]};
  } else if constexpr (Width == 3) {
    return Native{value[0], value[1], value[2]};
  } else if constexpr (Width == 4) {
    return Native{value[0], value[1], value[2], value[3]};
  } else {
    Native matrix{};
    for (auto &row : matrix.matrix)
      for (auto &component : row) component = *value++;
    return matrix;
  }
}

// Both directions use the same mapping. Native tags can change independently
// of the published C tag numbers.
template <class Map>
auto dispatch(X3DFieldType type, Map &&map) {
#define FIELD_PAIR(SF, MF, C_TAG, WIRE, WIDTH)                                        \
  case X3DFieldType::SF: return map.template operator()<SF, WIRE, WIDTH, false>(X3D_SF##C_TAG); \
  case X3DFieldType::MF: return map.template operator()<SF, WIRE, WIDTH, true>(X3D_MF##C_TAG)
  switch (type) {
    FIELD_PAIR(SFBool, MFBool, BOOL, uint8_t, 1);
    FIELD_PAIR(SFInt32, MFInt32, INT32, int32_t, 1);
    FIELD_PAIR(SFFloat, MFFloat, FLOAT, float, 1);
    FIELD_PAIR(SFDouble, MFDouble, DOUBLE, double, 1);
    FIELD_PAIR(SFTime, MFTime, TIME, double, 1);
    FIELD_PAIR(SFString, MFString, STRING, x3d_string, 1);
    FIELD_PAIR(SFVec2f, MFVec2f, VEC2F, float, 2);
    FIELD_PAIR(SFVec3f, MFVec3f, VEC3F, float, 3);
    FIELD_PAIR(SFVec4f, MFVec4f, VEC4F, float, 4);
    FIELD_PAIR(SFVec2d, MFVec2d, VEC2D, double, 2);
    FIELD_PAIR(SFVec3d, MFVec3d, VEC3D, double, 3);
    FIELD_PAIR(SFVec4d, MFVec4d, VEC4D, double, 4);
    FIELD_PAIR(SFColor, MFColor, COLOR, float, 3);
    FIELD_PAIR(SFColorRGBA, MFColorRGBA, COLORRGBA, float, 4);
    FIELD_PAIR(SFRotation, MFRotation, ROTATION, float, 4);
    FIELD_PAIR(SFQuaternion, MFQuaternion, QUATERNION, double, 4);
    FIELD_PAIR(SFMatrix3f, MFMatrix3f, MATRIX3F, float, 9);
    FIELD_PAIR(SFMatrix4f, MFMatrix4f, MATRIX4F, float, 16);
    FIELD_PAIR(SFMatrix3d, MFMatrix3d, MATRIX3D, double, 9);
    FIELD_PAIR(SFMatrix4d, MFMatrix4d, MATRIX4D, double, 16);
    default: throw Error{X3D_ERR_UNSUPPORTED, "field type is unavailable in the C API"};
  }
#undef FIELD_PAIR
}

x3d_field_value strings(x3d_field_type tag, std::vector<std::string> values) {
  return {tag, values.size(), x3d_field_value::Strings(std::move(values))};
}

bool isImage(X3DFieldType type) { return type == X3DFieldType::SFImage || type == X3DFieldType::MFImage; }

// X3D stores an image as whole pixels: the size must match exactly.
std::size_t imageBytes(int64_t width, int64_t height, int64_t components) {
  require(width >= 0 && height >= 0 && components >= 0 && components <= 4, X3D_ERR_ARGUMENT,
          "image width, height and components must be non-negative, components at most 4");
  require(width <= std::numeric_limits<int32_t>::max() / std::max<int64_t>(height, 1),
          X3D_ERR_LIMIT, "image exceeds the size limit");
  const auto pixels = static_cast<std::size_t>(width * height);
  require(pixels == 0 || components > 0, X3D_ERR_ARGUMENT, "a non-empty image needs 1 to 4 components");
  return pixels * static_cast<std::size_t>(components);
}

x3d_field_value images(x3d_field_type tag, std::vector<SFImage> values) {
  for (const auto &image : values)
    require(image.data.size() == imageBytes(image.width, image.height, image.numComponents),
            X3D_ERR_NOT_READABLE, "stored image does not match its size");
  const auto count = values.size();
  return {tag, count, x3d_field_value::Images(std::move(values))};
}

SFImage copyImage(const x3d_image &value) {
  const auto bytes = imageBytes(value.width, value.height, value.components);
  require(value.pixels || bytes == 0, X3D_ERR_ARGUMENT, "null image pixels");
  SFImage image{value.width, value.height, value.components, {}};
  if (bytes) image.data.assign(value.pixels, value.pixels + bytes);
  return image;
}

std::string copyString(const x3d_string &value) {
  require(value.data || value.size == 0, X3D_ERR_ARGUMENT, "null string data");
  require(value.size <= std::string{}.max_size(), X3D_ERR_LIMIT, "string exceeds the size limit");
  return std::string(value.data ? value.data : "", value.size);
}

} // namespace

void checkReadable(const FieldInfo &field) {
  if (!field.isReadable())
    throw OwnedError{X3D_ERR_NOT_READABLE, "field '" + field.x3dName + "' has no value to read"};
  if (field.type == X3DFieldType::SFNode || field.type == X3DFieldType::MFNode)
    throw OwnedError{X3D_ERR_UNSUPPORTED, "field '" + field.x3dName + "' holds nodes: list its children instead"};
  if (isImage(field.type)) return;
  if (field.isEnum()) {
    require(bool(field.getEnumString), X3D_ERR_UNSUPPORTED, "field has no enum token reader");
  } else {
    dispatch(field.type, []<class, class, size_t, bool>(x3d_field_type) {});
  }
}

x3d_field_value wireValue(const runtime::FieldValue &value) {
  if (value.type() == X3DFieldType::SFEnum)
    return strings(X3D_SFENUM, {*value.get<std::string>()});
  if (value.type() == X3DFieldType::MFEnum)
    return strings(X3D_MFENUM, *value.get<std::vector<std::string>>());
  if (value.type() == X3DFieldType::SFImage) return images(X3D_SFIMAGE, {*value.get<SFImage>()});
  if (value.type() == X3DFieldType::MFImage) return images(X3D_MFIMAGE, *value.get<MFImage>());
  return dispatch(value.type(), [&]<class Native, class Wire, size_t Width, bool Multi>(
      x3d_field_type tag) -> x3d_field_value {
    if constexpr (std::is_same_v<Wire, x3d_string>) {
      if constexpr (Multi) return strings(tag, *value.get<MFString>());
      else return strings(tag, {*value.get<SFString>()});
    } else if constexpr (std::is_same_v<Wire, float> || std::is_same_v<Wire, double>) {
      const auto flat = [&] {
        if constexpr (std::is_same_v<Wire, float>) return value.floats();
        else return value.doubles();
      }();
      return {tag, flat.size() / Width, std::vector<Wire>(flat.begin(), flat.end())};
    } else {
      std::vector<Wire> values;
      if constexpr (Multi) {
        const auto &elements = *value.get<std::vector<Native>>();
        values.reserve(elements.size());
        for (const auto &element : elements) append<Native, Wire, Width>(values, element);
        return {tag, elements.size(), std::move(values)};
      } else {
        append<Native, Wire, Width>(values, *value.get<Native>());
        return {tag, 1, std::move(values)};
      }
    }
  });
}

x3d_field_value readValue(const FieldInfo &field, const X3DNode &node) {
  checkReadable(field);
  const auto value = runtime::readFieldValue(node, field);
  require(bool(value), X3D_ERR_NOT_READABLE, "field has no stored value");
  return wireValue(*value);
}

namespace {

std::string nameOfTag(uint32_t tag) {
  if (tag == X3D_SFENUM) return "SFEnum";
  if (tag == X3D_MFENUM) return "MFEnum";
  for (int i = 0; i <= static_cast<int>(X3DFieldType::MFEnum); ++i)
    if (const auto type = static_cast<X3DFieldType>(i); typeTag(type) == tag) return codec::fieldTypeName(type);
  return "of unknown type " + std::to_string(tag);
}

void requireType(const FieldInfo &field, const x3d_value &value, x3d_field_type expected) {
  if (value.type == expected) return;
  throw OwnedError{X3D_ERR_TYPE, field.x3dName + " is " + nameOfTag(expected) + ", and the value is " +
                                     nameOfTag(value.type)};
}

} // namespace

runtime::FieldValue copyInput(const FieldInfo &field, const x3d_value &value) {
  const auto type = field.type;
  if (field.isEnum()) {
    const bool multi = type == X3DFieldType::MFEnum;
    requireType(field, value, multi ? X3D_MFENUM : X3D_SFENUM);
    require(multi || value.count == 1, X3D_ERR_ARGUMENT, "SF values require one element");
    require(value.data || value.count == 0, X3D_ERR_ARGUMENT, "null field data");
    require(value.count <= std::numeric_limits<ptrdiff_t>::max() / sizeof(x3d_string),
            X3D_ERR_LIMIT, "field input exceeds the array size limit");
    require(!value.count || reinterpret_cast<uintptr_t>(value.data) % alignof(x3d_string) == 0,
            X3D_ERR_ARGUMENT, "field data is misaligned for its type");
    const auto *data = static_cast<const x3d_string *>(value.data);
    std::vector<std::string> tokens;
    tokens.reserve(value.count);
    for (size_t i = 0; i < value.count; ++i) {
      auto token = copyString(data[i]);
      // Unknown tokens would be dropped silently by the node's enum setter.
      require(field.enumTokens.empty() ||
                  std::ranges::find(field.enumTokens, std::string_view(token)) !=
                      field.enumTokens.end(),
              X3D_ERR_ARGUMENT, "token is not one of the field's enum values");
      tokens.push_back(std::move(token));
    }
    if (multi) return runtime::FieldValue::of(type, std::move(tokens));
    return runtime::FieldValue::of(type, std::move(tokens.front()));
  }
  if (isImage(type)) {
    const bool multi = type == X3DFieldType::MFImage;
    requireType(field, value, multi ? X3D_MFIMAGE : X3D_SFIMAGE);
    require(multi || value.count == 1, X3D_ERR_ARGUMENT, "SF values require one element");
    require(value.data || value.count == 0, X3D_ERR_ARGUMENT, "null field data");
    require(value.count <= std::numeric_limits<ptrdiff_t>::max() / sizeof(x3d_image),
            X3D_ERR_LIMIT, "field input exceeds the array size limit");
    require(!value.count || reinterpret_cast<uintptr_t>(value.data) % alignof(x3d_image) == 0,
            X3D_ERR_ARGUMENT, "field data is misaligned for its type");
    const auto *data = static_cast<const x3d_image *>(value.data);
    if (!multi) return runtime::FieldValue::of(type, copyImage(data[0]));
    MFImage list;
    list.reserve(value.count);
    for (size_t i = 0; i < value.count; ++i) list.push_back(copyImage(data[i]));
    return runtime::FieldValue::of(type, std::move(list));
  }
  return dispatch(type, [&]<class Native, class Wire, size_t Width, bool Multi>(
      x3d_field_type tag) -> runtime::FieldValue {
    requireType(field, value, tag);
    require(Multi || value.count == 1, X3D_ERR_ARGUMENT, "SF values require one element");
    require(value.data || value.count == 0, X3D_ERR_ARGUMENT, "null field data");
    require(value.count <= std::numeric_limits<ptrdiff_t>::max() / (Width * sizeof(Wire)),
            X3D_ERR_LIMIT, "field input exceeds the array size limit");
    require(!value.count || reinterpret_cast<uintptr_t>(value.data) % alignof(Wire) == 0,
            X3D_ERR_ARGUMENT, "field data is misaligned for its type");
    const auto *data = static_cast<const Wire *>(value.data);
    auto element = [&](size_t i) -> Native {
      if constexpr (std::is_same_v<Wire, x3d_string>) return copyString(data[i]);
      else return decode<Native, Wire, Width>(data + i * Width);
    };
    if constexpr (Multi) {
      std::vector<Native> values;
      values.reserve(value.count);
      for (size_t i = 0; i < value.count; ++i) values.push_back(element(i));
      return runtime::FieldValue::of(type, std::move(values));
    } else {
      return runtime::FieldValue::of(type, element(0));
    }
  });
}

x3d_field_type typeTag(const FieldInfo &field) { return typeTag(field.type); }

x3d_field_type typeTag(X3DFieldType type) {
  switch (type) {
  case X3DFieldType::SFEnum: return X3D_SFENUM;
  case X3DFieldType::MFEnum: return X3D_MFENUM;
  case X3DFieldType::SFNode: return X3D_SFNODE;
  case X3DFieldType::MFNode: return X3D_MFNODE;
  case X3DFieldType::SFImage: return X3D_SFIMAGE;
  case X3DFieldType::MFImage: return X3D_MFIMAGE;
  default: break;
  }
  try {
    return dispatch(type, []<class, class, size_t, bool>(x3d_field_type tag) { return tag; });
  } catch (const Error &) {
    return {};
  }
}

} // namespace x3d::c_api
