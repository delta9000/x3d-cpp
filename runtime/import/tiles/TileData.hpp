// Private data shared by the bounded readers and the streaming controller.
#pragma once

#include "Tileset.hpp"
#include "JsonLite.hpp"

#include <stdexcept>
#include <string_view>
#include <variant>

namespace x3d::nodes { class MetadataSet; }

namespace x3d::tiles::detail {

using Bytes = std::span<const std::uint8_t>;
using json::Value;
using core::SFVec3d;
using core::MFVec3f;
using core::MFColorRGBA;

[[noreturn]] inline void invalid(std::string_view reason) {
  throw std::runtime_error("3D Tiles: " + std::string(reason));
}
// More memory or tile records than remain. Releasing cached content can help.
struct BudgetExceeded : std::runtime_error {
  explicit BudgetExceeded(std::string_view reason) : std::runtime_error("3D Tiles: " + std::string(reason)) {}
};
const Value &field(const Value &object, std::string_view name);
double numeric(const Value &value);
std::size_t count(const Value &value, std::size_t maximum);
std::string uri(const Value &value);
json::Document readJson(Bytes bytes, const Limits &limits);
template<std::size_t N> std::array<double,N> numbers(const Value &v) {
  if (!v.isArray() || v.array().size() != N) invalid("wrong array length");
  std::array<double,N> result;
  for (std::size_t i = 0; i < N; ++i) result[i] = numeric(v.at(i));
  return result;
}

Matrix product(const Matrix &a, const Matrix &b);
Matrix translation(const SFVec3d &t);
SFVec3d point(const Matrix &m, const SFVec3d &v);
inline SFVec3d cross(const SFVec3d &a, const SFVec3d &b) {
  return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}
inline constexpr Matrix yToZ{1,0,0,0, 0,0,1,0, 0,-1,0,0, 0,0,0,1};

struct Box {
  SFVec3d center{};
  std::array<SFVec3d,3> axes{}; // world-space half axes
  std::array<double,3> lengths{};
  bool orthogonal = true;
};

struct Ellipsoid {
  SFVec3d center{};
  std::array<SFVec3d,3> directions{};
  std::array<double,3> radii{};
};

struct Region {
  std::array<double,6> limits; // west, south, east, north, minimum and maximum height
  runtime::geo::OriginFrame origin;
};

struct Bound {
  std::variant<Box,Ellipsoid,Region> shape;
  double distance(const SFVec3d &eye) const;
  bool visible(const runtime::Mat4 &clip, runtime::ClipDepth depth = runtime::ClipDepth::MinusOneToOne) const;
};

struct Resident;
struct Source {
  std::string uri;
  std::optional<std::size_t> group;
  std::shared_ptr<const Bound> bound; // rarely present, and a large record
  std::shared_ptr<Resident> resident;
  bool listed = false; // in the controller's list of sources with a resident
  std::shared_ptr<nodes::MetadataSet> groupMetadata, metadata;
};
struct Implicit {
  unsigned branches, subtreeLevels, levels;
  std::string subtreeUri;
  std::vector<Source> contents;
  std::shared_ptr<const Value> schema;
  std::string schemaUri;
  std::optional<std::array<double,6>> region;
  Bound box;
};
struct Address {
  unsigned level = 0;
  std::uint64_t x = 0, y = 0, z = 0;
};
struct Tile {
  Matrix transform = identity; // tile to ECEF
  Bound bound;
  std::shared_ptr<const Bound> requestVolume; // as in Source
  double error = 0;
  bool add = false;
  std::vector<Source> sources;
  std::vector<Tile> children;
  std::shared_ptr<const Implicit> implicit; // subtree request placeholder
  std::shared_ptr<const Value> schemaManifest; // awaiting the external schema for JSON entities
  Address address;
  std::shared_ptr<nodes::MetadataSet> tilesetMetadata, metadata;
};

// hierarchyBytes receives the cost of metadata, content records and URIs;
// entities, whether the document has metadata entities.
Tile readTree(const Value &doc, const Limits &limits, std::size_t depth,
              std::size_t &remaining, const Matrix &parent,
              const runtime::geo::OriginFrame &origin, std::shared_ptr<const Value> schema = {},
              std::size_t *hierarchyBytes = nullptr, bool *entities = nullptr);
Matrix relative(const Matrix &ecef, const runtime::geo::OriginFrame &origin);

std::string expandUri(std::string_view pattern, Address address, unsigned branches,
                      std::size_t limit = 16384);
Bound implicitBound(const Implicit &, Address, const runtime::geo::OriginFrame &);
void subtreeDimensions(const Implicit &, std::size_t &tiles, std::size_t &leaves, const Limits &);
struct Subtree {
  json::Document json;
  Bytes internal;
  std::shared_ptr<const Value> schema;
  struct Buffer {
    std::string uri;
    std::size_t size;
    std::vector<std::uint8_t> data;
  };
  std::vector<Buffer> buffers;
};
Subtree readSubtree(Bytes bytes, const Limits &limits);
Tile expandSubtree(const Subtree &, const Tile &placeholder, const Limits &, std::size_t &remaining,
                   std::size_t &memory, const runtime::geo::OriginFrame &);

// glTF to tile axes are y to z. The matrix to apply before that for a tileset
// whose asset.gltfUpAxis, a property from before 1.0, names another axis.
Matrix legacyUpAxis(const Value &doc);

struct Part {
  Bytes model; // borrowed embedded GLB
  std::string modelUri;
  bool pointCloud = false;
  std::shared_ptr<nodes::MetadataSet> batch;
  core::MFInt32 batchIds;
  std::size_t metadataBytes = 0;
  MFVec3f positions, normals;
  MFColorRGBA colors;
  std::vector<Matrix> instances; // model to tile, including RTC and axis conversion
};

std::vector<Part> readContainer(Bytes bytes, const Limits &limits);
void checkGlb(Bytes bytes, const Limits &limits);
} // namespace x3d::tiles::detail
