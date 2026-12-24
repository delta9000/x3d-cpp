// OGC 3D Tiles. All callbacks and scene changes run on the host tick.
#pragma once

#include "AssetResolver.hpp"
#include "GeoFrame.hpp"
#include "InlineResolver.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace x3d::nodes { class MetadataSet; }
namespace x3d::runtime { class X3DDocument; }

namespace x3d::tiles {

using Matrix = std::array<double, 16>;
inline constexpr Matrix identity{1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};

struct Limits {
  std::size_t jsonBytes = 16u << 20;
  std::size_t contentBytes = 64u << 20;
  std::size_t residentBytes = 256u << 20;
  std::size_t tiles = 1u << 20; // residentBytes usually ends first
  std::size_t depth = 48;
  std::size_t children = 1024;
  std::size_t instances = 100000;
  std::size_t points = 2000000;
  std::size_t requestsPerTick = 16;
  std::size_t inFlightRequests = 32;
  std::size_t subtreeBits = 8u << 20; // maximum bits per availability stream
  std::size_t metadataValues = 1u << 20; // per document or composite
};

struct View {
  core::SFVec3d eye{}; // X3D world coordinates in the chosen OriginFrame
  double verticalFov = 0.7853981633974483;
  double heightPixels = 1080;
  std::optional<runtime::Mat4> worldToClip;
  runtime::ClipDepth depth = runtime::ClipDepth::MinusOneToOne;
};

struct Content {
  std::string tilesetUri; // declaring document, also the scope of group
  std::string uri;
  std::optional<std::size_t> group; // index in the declaring tileset
  std::shared_ptr<runtime::Scene> scene;
  std::vector<Matrix> placements; // column-major model-to-X3D-world, one per instance
};

// Look up an already resolved feature ID in a batch or structural property table.
std::shared_ptr<nodes::MetadataSet> featureProperties(const nodes::MetadataSet &propertyTable,
                                                      std::size_t featureId);

// An independent document of a displayed tile's graph, for a session of its
// own: cloned nodes (shared nodes stay shared), DEF names, base URLs and
// scene-level ROUTEs. PROTO declarations, Inline loader state and the
// tileset's resolvers are not carried over.
runtime::X3DDocument documentOf(const runtime::Scene &scene);

// The same graph under one root node at its placements in the world: a Transform
// for a single placement, else a Group of Transforms that share the model.
runtime::X3DDocument placedDocumentOf(const Content &content);

struct Selection {
  std::vector<std::shared_ptr<const Content>> contents;
  std::vector<std::string> errors;
  bool pending = false;
};

// Where to put a tileset that is shown by itself.
struct Frame {
  runtime::geo::OriginFrame origin; // for the Tileset
  core::SFVec3f center{};           // of the root's bounding volume, in the world
  float radius = 0;
};
// A root far from the earth's centre is taken as earth-fixed: the origin is its
// transform's translation, or the centre of its bounding volume where the
// transform has none, with east, up and south as +X, +Y and +Z. Any other root
// keeps its origin, and its +Z becomes +Y. Throws as the Tileset does.
Frame frameOf(std::span<const std::uint8_t> json, const Limits &limits = {});

class Tileset {
public:
  // documentUri identifies the root document for relative URI resolution.
  Tileset(std::span<const std::uint8_t> json, std::string documentUri,
          runtime::extract::AssetResolver assets, runtime::InlineResolver models,
          Limits limits = {}, runtime::geo::OriginFrame origin = {});
  ~Tileset();
  Tileset(Tileset &&) noexcept;
  Tileset &operator=(Tileset &&) noexcept;
  // A resolver must not tick, assign to or destroy its own tileset. A nested
  // tick throws std::logic_error and changes nothing.
  Selection tick(std::span<const View> views, double maximumErrorPixels = 16);
private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

} // namespace x3d::tiles
