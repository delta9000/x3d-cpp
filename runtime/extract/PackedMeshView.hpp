// Checked CPU access to the little-endian slabs of a PackedMesh.
#ifndef X3D_RUNTIME_EXTRACT_PACKED_MESH_VIEW_HPP
#define X3D_RUNTIME_EXTRACT_PACKED_MESH_VIEW_HPP

#include "PackedMesh.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>

namespace x3d::runtime::extract {

struct PackedMeshError {
  enum class Code {
    MissingPosition,
    BufferIndexOutOfRange,
    InvalidComponentType,
    InvalidComponentCount,
    InvalidNormalization,
    CountMismatch,
    MisalignedOffset,
    InvalidStride,
    TruncatedSlab,
    IndexOutOfRange,
  };

  Code code;
  std::optional<VertexAttrib> attribute; // Empty for an error in the index slab.
  std::optional<std::size_t> element;      // Set for an out-of-range index value.
};

// Borrows a mesh that must remain alive and unmodified for the view's lifetime.
// Construction validates the active views in slot order, then the indices.
// Accessors return nullopt for invalid views, absent attributes or out-of-range
// elements. The view never allocates or converts the mesh to another layout.
class PackedMeshView {
public:
  explicit PackedMeshView(const PackedMesh &mesh) : mesh_(mesh), error_(validate()) {}
  PackedMeshView(const PackedMesh &&) = delete;

  bool valid() const { return !error_; }
  const std::optional<PackedMeshError> &error() const { return error_; }

  std::optional<core::SFVec3f> position(std::size_t i) const {
    return vector3(VertexAttrib::Position, i);
  }

  std::optional<core::SFVec3f> normal(std::size_t i) const {
    return vector3(VertexAttrib::Normal, i);
  }

  std::optional<core::SFVec4f> tangent(std::size_t i) const {
    return vector4(VertexAttrib::Tangent, i);
  }

  std::optional<core::SFVec2f> texcoord(std::size_t set, std::size_t i) const {
    if (set > 1) return std::nullopt;
    if (auto v = attribute(set == 0 ? VertexAttrib::TexCoord0 : VertexAttrib::TexCoord1, i))
      return core::SFVec2f{(*v)[0], (*v)[1]};
    return std::nullopt;
  }

  std::optional<core::SFColorRGBA> color(std::size_t i) const {
    if (auto v = attribute(VertexAttrib::Color, i)) {
      const auto &layout = mesh_.attribute_views[static_cast<std::size_t>(VertexAttrib::Color)];
      return core::SFColorRGBA{(*v)[0], (*v)[1], (*v)[2],
                               layout.components_per_vertex == 3 ? 1.0f : (*v)[3]};
    }
    return std::nullopt;
  }

  std::optional<core::SFVec4f> joints(std::size_t i) const {
    return vector4(VertexAttrib::Joints, i);
  }

  std::optional<core::SFVec4f> weights(std::size_t i) const {
    return vector4(VertexAttrib::Weights, i);
  }

  // Non-indexed geometry has an implicit run from 0 to vertex_count - 1.
  std::optional<std::uint32_t> index(std::size_t i) const {
    if (!valid() || i >= drawCount()) return std::nullopt;
    return mesh_.is_indexed() ? readIndex(i) : static_cast<std::uint32_t>(i);
  }

  std::uint32_t triangleCount() const {
    return valid() && mesh_.topology == Topology::Triangles ? drawCount() / 3 : 0;
  }

  Aabb computeBounds() const {
    Aabb bounds;
    if (valid()) {
      for (std::size_t i = 0; i < mesh_.vertex_count; ++i)
        bounds.expand(*position(i));
    }
    return bounds;
  }

private:
  using Code = PackedMeshError::Code;
  const PackedMesh &mesh_;
  std::optional<PackedMeshError> error_;

  std::uint32_t drawCount() const {
    return mesh_.is_indexed() ? mesh_.index_count : mesh_.vertex_count;
  }

  static std::size_t componentSize(ComponentType type) {
    switch (type) {
    case ComponentType::Byte:
    case ComponentType::UByte: return 1;
    case ComponentType::Short:
    case ComponentType::UShort: return 2;
    case ComponentType::UnsignedInt:
    case ComponentType::Float: return 4;
    }
    return 0;
  }

  static bool validComponentCount(VertexAttrib slot, std::uint8_t count) {
    switch (slot) {
    case VertexAttrib::Position:
    case VertexAttrib::Normal:
    case VertexAttrib::Color: return count == 3 || count == 4;
    case VertexAttrib::TexCoord0:
    case VertexAttrib::TexCoord1: return count == 2;
    case VertexAttrib::Tangent:
    case VertexAttrib::Joints:
    case VertexAttrib::Weights: return count == 4;
    }
    return false;
  }

  static std::size_t stride(const VertexBufferView &view, std::size_t scalarSize) {
    return view.byte_stride != 0 ? view.byte_stride : scalarSize * view.components_per_vertex;
  }

  static std::optional<Code> validateLayout(const VertexBufferView &view, std::size_t slabSize,
                                            std::uint32_t count) {
    const std::size_t scalarSize = componentSize(view.component_type);
    if (scalarSize == 0) return Code::InvalidComponentType;
    if (view.normalized && view.component_type == ComponentType::Float)
      return Code::InvalidNormalization;
    if (view.vertex_count != count) return Code::CountMismatch;
    if (view.byte_offset % scalarSize != 0) return Code::MisalignedOffset;

    const std::size_t elementSize = scalarSize * view.components_per_vertex;
    const std::size_t step = stride(view, scalarSize);
    if (step < elementSize || step % scalarSize != 0) return Code::InvalidStride;
    if (view.byte_offset > slabSize) return Code::TruncatedSlab;
    if (count == 0) return std::nullopt;

    // Count the steps that can fit after reserving space for the last element.
    // This avoids overflow in offset + (count - 1) * stride + elementSize.
    const std::size_t available = slabSize - view.byte_offset;
    if (elementSize > available || count - 1 > (available - elementSize) / step)
      return Code::TruncatedSlab;
    return std::nullopt;
  }

  std::optional<PackedMeshError> validate() const {
    if (!mesh_.empty() && !mesh_.has(VertexAttrib::Position))
      return PackedMeshError{Code::MissingPosition, VertexAttrib::Position, {}};

    for (std::size_t i = 0; i < mesh_.attribute_views.size(); ++i) {
      const auto slot = static_cast<VertexAttrib>(i);
      if (!mesh_.has(slot)) continue;
      const auto &view = mesh_.attribute_views[i];
      if (view.buffer_index >= mesh_.attribute_data.size())
        return PackedMeshError{Code::BufferIndexOutOfRange, slot, {}};
      if (!validComponentCount(slot, view.components_per_vertex))
        return PackedMeshError{Code::InvalidComponentCount, slot, {}};
      const auto &slab = mesh_.attribute_data[view.buffer_index];
      if (auto code = validateLayout(view, slab.size(), mesh_.vertex_count))
        return PackedMeshError{*code, slot, {}};
    }

    if (mesh_.is_indexed()) {
      const auto &view = mesh_.index_view;
      if (view.component_type != ComponentType::UShort &&
          view.component_type != ComponentType::UnsignedInt)
        return PackedMeshError{Code::InvalidComponentType, {}, {}};
      if (view.components_per_vertex != 1)
        return PackedMeshError{Code::InvalidComponentCount, {}, {}};
      if (view.normalized) return PackedMeshError{Code::InvalidNormalization, {}, {}};
      if (auto code = validateLayout(view, mesh_.index_data.size(), mesh_.index_count))
        return PackedMeshError{*code, {}, {}};
      for (std::size_t i = 0; i < mesh_.index_count; ++i) {
        if (readIndex(i) >= mesh_.vertex_count)
          return PackedMeshError{Code::IndexOutOfRange, {}, i};
      }
    }
    return std::nullopt;
  }

  static std::uint32_t readLittleEndian(const std::uint8_t *bytes, std::size_t size) {
    std::uint32_t value = 0;
    for (std::size_t i = 0; i < size; ++i)
      value |= static_cast<std::uint32_t>(bytes[i]) << (8 * i);
    return value;
  }

  template <typename T>
  static float decodeInteger(T value, bool normalized) {
    const auto scalar = static_cast<float>(value);
    if (!normalized) return scalar;
    return std::max(-1.0f, scalar / static_cast<float>(std::numeric_limits<T>::max()));
  }

  static float decodeComponent(const std::uint8_t *bytes, std::size_t size,
                               ComponentType type, bool normalized) {
    const auto bits = readLittleEndian(bytes, size);
    switch (type) {
    case ComponentType::Byte:
      return decodeInteger(std::bit_cast<std::int8_t>(static_cast<std::uint8_t>(bits)), normalized);
    case ComponentType::UByte:
      return decodeInteger(static_cast<std::uint8_t>(bits), normalized);
    case ComponentType::Short:
      return decodeInteger(std::bit_cast<std::int16_t>(static_cast<std::uint16_t>(bits)), normalized);
    case ComponentType::UShort:
      return decodeInteger(static_cast<std::uint16_t>(bits), normalized);
    case ComponentType::UnsignedInt:
      return decodeInteger(bits, normalized);
    case ComponentType::Float:
      return std::bit_cast<float>(bits);
    }
    return 0.0f; // Only validated component types reach this function.
  }

  std::uint32_t readIndex(std::size_t i) const {
    const auto &layout = mesh_.index_view;
    const auto size = componentSize(layout.component_type);
    const auto offset = layout.byte_offset + i * stride(layout, size);
    return readLittleEndian(mesh_.index_data.data() + offset, size);
  }

  std::optional<std::array<float, 4>> attribute(VertexAttrib slot, std::size_t i) const {
    if (!valid() || i >= mesh_.vertex_count || !mesh_.has(slot)) return std::nullopt;
    const auto &layout = mesh_.attribute_views[static_cast<std::size_t>(slot)];
    const auto size = componentSize(layout.component_type);
    const auto offset = layout.byte_offset + i * stride(layout, size);
    const auto *bytes = mesh_.attribute_data[layout.buffer_index].data() + offset;
    std::array<float, 4> result{};
    for (std::size_t component = 0; component < layout.components_per_vertex; ++component) {
      result[component] = decodeComponent(bytes + component * size, size,
                                          layout.component_type, layout.normalized);
    }
    return result;
  }

  std::optional<core::SFVec3f> vector3(VertexAttrib slot, std::size_t i) const {
    if (auto v = attribute(slot, i)) return core::SFVec3f{(*v)[0], (*v)[1], (*v)[2]};
    return std::nullopt;
  }

  std::optional<core::SFVec4f> vector4(VertexAttrib slot, std::size_t i) const {
    if (auto v = attribute(slot, i)) return core::SFVec4f{(*v)[0], (*v)[1], (*v)[2], (*v)[3]};
    return std::nullopt;
  }
};

} // namespace x3d::runtime::extract
#endif // X3D_RUNTIME_EXTRACT_PACKED_MESH_VIEW_HPP
