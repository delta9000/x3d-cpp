#include "PackedMeshView.hpp"
#include "doctest/doctest.h"

#include <bit>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <vector>

using namespace x3d::core;
using namespace x3d::runtime::extract;

namespace {

using Code = PackedMeshError::Code;

std::vector<std::uint8_t> littleEndian(std::size_t width,
                                       std::initializer_list<std::uint32_t> values) {
  std::vector<std::uint8_t> bytes;
  for (auto value : values) {
    for (std::size_t i = 0; i < width; ++i)
      bytes.push_back(static_cast<std::uint8_t>(value >> (8 * i)));
  }
  return bytes;
}

std::uint32_t floatBits(float value) { return std::bit_cast<std::uint32_t>(value); }

PackedMesh triangle() {
  PackedMesh mesh;
  mesh.vertex_count = 3;
  mesh.set_attrib(VertexAttrib::Position, {.vertex_count = 3},
                  littleEndian(4, {0, 0, 0, floatBits(2.0f), 0, 0, 0, floatBits(-3.0f), 0}));
  mesh.index_count = 3;
  mesh.index_view = {.component_type = ComponentType::UShort,
                     .components_per_vertex = 1,
                     .vertex_count = 3};
  mesh.index_data = littleEndian(2, {2, 0, 1});
  return mesh;
}

} // namespace

TEST_CASE("packed mesh view reads positions, indices and bounds") {
  PackedMesh mesh = triangle();

  SUBCASE("tightly packed unsigned short indices") {}
  SUBCASE("unsigned int indices with an offset and stride") {
    mesh.index_view.component_type = ComponentType::UnsignedInt;
    mesh.index_view.byte_offset = 4;
    mesh.index_view.byte_stride = 8;
    mesh.index_data = littleEndian(4, {400, 2, 400, 0, 400, 1});
  }

  const PackedMeshView view(mesh);
  REQUIRE(view.valid());
  CHECK_FALSE(view.error());
  CHECK(view.triangleCount() == 1);
  CHECK(view.index(0) == 2u);
  CHECK(view.index(2) == 1u);
  CHECK_FALSE(view.index(3));
  CHECK((view.position(1) == SFVec3f{2, 0, 0}));
  CHECK_FALSE(view.position(std::numeric_limits<std::size_t>::max()));
  CHECK_FALSE(view.normal(0));
  CHECK_FALSE(view.texcoord(2, 0));
  const auto bounds = view.computeBounds();
  CHECK_FALSE(bounds.empty);
  CHECK((bounds.min == SFVec3f{0, -3, 0}));
  CHECK((bounds.max == SFVec3f{2, 0, 0}));
}

TEST_CASE("packed mesh view reads normalized and raw attribute components") {
  PackedMesh mesh;
  mesh.vertex_count = 1;
  mesh.topology = Topology::Points;
  mesh.set_attrib(VertexAttrib::Position,
                  {.byte_offset = 2, .byte_stride = 10, .component_type = ComponentType::Short,
                   .components_per_vertex = 4, .normalized = true, .vertex_count = 1},
                  littleEndian(2, {900, 0x8000, 0x7fff, 0xffff, 0x1234}));
  mesh.set_attrib(VertexAttrib::Normal,
                  {.component_type = ComponentType::Byte, .normalized = true, .vertex_count = 1},
                  {0x80, 0x7f, 0x00});
  mesh.set_attrib(VertexAttrib::Tangent,
                  {.component_type = ComponentType::Byte, .components_per_vertex = 4,
                   .vertex_count = 1},
                  {1, 2, 3, 0xff});
  mesh.set_attrib(VertexAttrib::TexCoord0,
                  {.component_type = ComponentType::UShort, .components_per_vertex = 2,
                   .normalized = true, .vertex_count = 1},
                  littleEndian(2, {0xffff, 0}));
  mesh.set_attrib(VertexAttrib::TexCoord1,
                  {.components_per_vertex = 2, .vertex_count = 1},
                  littleEndian(4, {floatBits(0.25f), floatBits(0.75f)}));
  mesh.set_attrib(VertexAttrib::Color,
                  {.component_type = ComponentType::UByte, .normalized = true, .vertex_count = 1},
                  {0xff, 0x80, 0});
  mesh.set_attrib(VertexAttrib::Joints,
                  {.component_type = ComponentType::UShort, .components_per_vertex = 4,
                   .vertex_count = 1},
                  littleEndian(2, {0, 1, 1000, 0xffff}));
  mesh.set_attrib(VertexAttrib::Weights,
                  {.component_type = ComponentType::UnsignedInt, .components_per_vertex = 4,
                   .normalized = true, .vertex_count = 1},
                  littleEndian(4, {0, 0x80000000, 0xffffffff, 0}));

  float alpha = 1.0f;
  SUBCASE("RGB supplies opaque alpha") {}
  SUBCASE("RGBA decodes authored alpha") {
    const auto slot = static_cast<std::size_t>(VertexAttrib::Color);
    mesh.attribute_views[slot].components_per_vertex = 4;
    mesh.attribute_data[mesh.attribute_views[slot].buffer_index].push_back(0x40);
    alpha = 64.0f / 255.0f;
  }

  const PackedMeshView view(mesh);
  REQUIRE(view.valid());
  CHECK((view.position(0) == SFVec3f{-1, 1, -1.0f / 32767.0f}));
  CHECK((view.normal(0) == SFVec3f{-1, 1, 0}));
  CHECK((view.tangent(0) == SFVec4f{1, 2, 3, -1}));
  CHECK((view.texcoord(0, 0) == SFVec2f{1, 0}));
  CHECK((view.texcoord(1, 0) == SFVec2f{0.25f, 0.75f}));
  CHECK((view.color(0) == SFColorRGBA{1, 128.0f / 255.0f, 0, alpha}));
  CHECK((view.joints(0) == SFVec4f{0, 1, 1000, 65535}));
  CHECK((view.weights(0) == SFVec4f{0, 0.5f, 1, 0}));
  CHECK(view.index(0) == 0u);
  CHECK_FALSE(view.index(1));
  CHECK(view.triangleCount() == 0);
}

TEST_CASE("packed mesh view steps through a strided attribute to its final element") {
  PackedMesh mesh;
  mesh.vertex_count = 3;
  mesh.set_attrib(VertexAttrib::Position,
                  {.byte_offset = 4, .byte_stride = 16, .vertex_count = 3},
                  littleEndian(4, {999, 0, 0, 0, 999, floatBits(2.0f), 0, 0, 999,
                                   0, floatBits(-3.0f), 0}));
  const PackedMeshView view(mesh);
  REQUIRE(view.valid());
  CHECK(view.triangleCount() == 1);
  CHECK(view.index(2) == 2u);
  CHECK((view.position(2) == SFVec3f{0, -3, 0}));

  const auto size = mesh.attribute_data.front().size();
  for (std::size_t length = 0; length < size; ++length) {
    CAPTURE(length);
    auto truncated = mesh;
    truncated.attribute_data.front().resize(length);
    const PackedMeshView invalid(truncated);
    REQUIRE(invalid.error());
    CHECK(invalid.error()->code == Code::TruncatedSlab);
    CHECK(invalid.error()->attribute == VertexAttrib::Position);
  }
}

TEST_CASE("packed mesh view reports the first malformed attribute") {
  PackedMesh mesh = triangle();
  auto &position = mesh.attribute_views[static_cast<std::size_t>(VertexAttrib::Position)];
  auto expected = Code::MissingPosition;

  SUBCASE("missing required position") { mesh.attrib_mask = 0; }
  SUBCASE("slab index out of range") {
    position.buffer_index = 1;
    expected = Code::BufferIndexOutOfRange;
  }
  SUBCASE("unknown scalar type") {
    position.component_type = static_cast<ComponentType>(65535);
    expected = Code::InvalidComponentType;
  }
  SUBCASE("invalid component count") {
    position.components_per_vertex = 5;
    expected = Code::InvalidComponentCount;
  }
  SUBCASE("float normalization") {
    position.normalized = true;
    expected = Code::InvalidNormalization;
  }
  SUBCASE("view count differs from vertex count") {
    position.vertex_count = 2;
    expected = Code::CountMismatch;
  }
  SUBCASE("misaligned offset") {
    position.byte_offset = 3;
    expected = Code::MisalignedOffset;
  }
  SUBCASE("misaligned stride") {
    position.byte_stride = 13;
    expected = Code::InvalidStride;
  }
  SUBCASE("stride overlapping the next element") {
    position.byte_stride = 4;
    expected = Code::InvalidStride;
  }
  SUBCASE("offset plus width would wrap in 32 bits") {
    position.byte_offset = 0xfffffffcu;
    expected = Code::TruncatedSlab;
  }
  SUBCASE("offset, count and stride near UINT32_MAX") {
    position.byte_offset = 4;
    position.byte_stride = 0xfffffffcu;
    position.vertex_count = mesh.vertex_count = 0xffffffffu;
    expected = Code::TruncatedSlab;
  }

  // An invalid index slab must not hide the earlier attribute error.
  mesh.index_data.clear();
  const PackedMeshView view(mesh);
  REQUIRE(view.error());
  CHECK_FALSE(view.valid());
  CHECK(view.error()->code == expected);
  CHECK(view.error()->attribute == VertexAttrib::Position);
  CHECK_FALSE(view.position(0));
  CHECK_FALSE(view.index(0));
  CHECK(view.triangleCount() == 0);
  CHECK(view.computeBounds().empty);
}

TEST_CASE("packed mesh view checks every active attribute and ignores inactive slots") {
  PackedMesh mesh = triangle();
  const auto slot = static_cast<std::size_t>(VertexAttrib::TexCoord1);
  mesh.attribute_views[slot].buffer_index = 400;
  CHECK(PackedMeshView(mesh).valid());

  mesh.set_attrib(VertexAttrib::TexCoord1, {.components_per_vertex = 2, .vertex_count = 3},
                  littleEndian(4, {0, 0, 0, 0, 0}));
  const PackedMeshView view(mesh);
  REQUIRE(view.error());
  CHECK(view.error()->attribute == VertexAttrib::TexCoord1);
  CHECK(view.error()->code == Code::TruncatedSlab);
}

TEST_CASE("packed mesh view rejects malformed index layouts and values") {
  PackedMesh mesh = triangle();
  auto expected = Code::TruncatedSlab;
  std::optional<std::size_t> element;

  SUBCASE("truncated index slab") { mesh.index_data.pop_back(); }
  SUBCASE("unsupported index scalar type") {
    mesh.index_view.component_type = ComponentType::UByte;
    expected = Code::InvalidComponentType;
  }
  SUBCASE("indices must be scalar") {
    mesh.index_view.components_per_vertex = 2;
    expected = Code::InvalidComponentCount;
  }
  SUBCASE("indices cannot be normalized") {
    mesh.index_view.normalized = true;
    expected = Code::InvalidNormalization;
  }
  SUBCASE("view count differs from index count") {
    mesh.index_view.vertex_count = 1;
    expected = Code::CountMismatch;
  }
  SUBCASE("index equal to the vertex count") {
    mesh.index_data = littleEndian(2, {0, mesh.vertex_count, 1});
    expected = Code::IndexOutOfRange;
    element = 1;
  }
  SUBCASE("large unsigned int index does not narrow to a valid short index") {
    mesh.index_view.component_type = ComponentType::UnsignedInt;
    mesh.index_data = littleEndian(4, {65536, 0, 1});
    expected = Code::IndexOutOfRange;
    element = 0;
  }

  const PackedMeshView view(mesh);
  REQUIRE(view.error());
  CHECK(view.error()->code == expected);
  CHECK_FALSE(view.error()->attribute);
  CHECK(view.error()->element == element);
}
