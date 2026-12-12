#include "c_api_internal.hpp"

#include "ImportInlineResolver.hpp"
#include "X3DProtoClone.hpp"
#include "x3d/nodes/MetadataSet.hpp"
#include "x3d/tiles.hpp"

#if defined(__EMSCRIPTEN__) && !defined(X3D_C_LINK_BUILTIN_DSP)
// The standalone web targets compile the adapter sources directly and
// link only the core runtime. Include the same tile implementation here.
#include "tiles/Metadata.cpp"
#include "tiles/Subtree.cpp"
#include "tiles/TileContainer.cpp"
#include "tiles/TileTree.cpp"
#include "tiles/Tileset.cpp"
#endif

#include <cmath>
#include <cstring>

using namespace x3d::c_api;
namespace tiles = x3d::tiles;

struct x3d_tileset {
  tiles::Tileset controller;
  const std::thread::id thread = std::this_thread::get_id();
  bool busy = false;
};

struct x3d_tile_selection {
  tiles::Selection selected;
};

namespace {

tiles::Limits tileLimits(const x3d_tileset_options *opts) {
  tiles::Limits limits;
#define X3D_TILE_LIMIT(field, member) \
  if (auto value = optionField(opts, offsetof(x3d_tileset_options, field), opts->field); \
      value && *value) limits.member = *value
  X3D_TILE_LIMIT(json_bytes, jsonBytes);
  X3D_TILE_LIMIT(content_bytes, contentBytes);
  X3D_TILE_LIMIT(resident_bytes, residentBytes);
  X3D_TILE_LIMIT(tiles, tiles);
  X3D_TILE_LIMIT(depth, depth);
  X3D_TILE_LIMIT(children, children);
  X3D_TILE_LIMIT(instances, instances);
  X3D_TILE_LIMIT(points, points);
  X3D_TILE_LIMIT(requests_per_tick, requestsPerTick);
  X3D_TILE_LIMIT(in_flight_requests, inFlightRequests);
  X3D_TILE_LIMIT(subtree_bits, subtreeBits);
  X3D_TILE_LIMIT(metadata_values, metadataValues);
#undef X3D_TILE_LIMIT
  return limits;
}

runtime::geo::OriginFrame tileOrigin(const x3d_tileset_options *opts) {
  runtime::geo::OriginFrame frame;
  const auto finiteVector = [](const double *v) {
    require(std::isfinite(v[0]) && std::isfinite(v[1]) && std::isfinite(v[2]),
            X3D_ERR_ARGUMENT, "non-finite tileset origin frame");
    return x3d::core::SFVec3d{v[0], v[1], v[2]};
  };
  if (opts->struct_size >= offsetof(x3d_tileset_options, origin) + sizeof opts->origin)
    frame.origin = finiteVector(opts->origin);
  if (const auto *basis = optionField(opts, offsetof(x3d_tileset_options, basis),
                                      opts->basis).value_or(nullptr)) {
    frame.rotateYUp = true;
    frame.basis = {finiteVector(basis), finiteVector(basis + 3), finiteVector(basis + 6)};
  }
  return frame;
}

x3d_tileset &idleTileset(x3d_tileset *pointer) {
  auto &set = required(pointer);
  require(set.thread == std::this_thread::get_id(), X3D_ERR_THREAD,
          "tileset belongs to another thread");
  require(!set.busy, X3D_ERR_BUSY, "tileset is already advancing");
  return set;
}

const tiles::Content &tileContent(const x3d_tile_selection *selection, size_t index) {
  const auto &contents = required(selection).selected.contents;
  require(index < contents.size(), X3D_ERR_NOT_FOUND, "tile content index is out of range");
  return *contents[index];
}

// A Scene copy aliases mutable nodes, including cached property tables.
// Clone the displayed graph once per document, preserving shared nodes and
// base URLs without retaining the tileset's resolver callbacks.
sdk::X3DDocument tileDocument(const runtime::Scene &source) {
  sdk::X3DDocument doc;
  doc.profile = source.sourceProfile.value_or(runtime::Profile::Full);
  if (source.sourceVersion) doc.version = source.sourceVersion->str();
  doc.head.components = source.sourceComponents;
  doc.head.units = source.sourceUnits;
  auto &scene = doc.scene;
  std::unordered_map<const sdk::X3DNode *, x3d::core::SFNode> clones;
  const runtime::CloneContext context{source.authorFields.get(), scene.authorFields.get(), {}};
  for (const auto &root : source.rootNodes)
    scene.rootNodes.push_back(runtime::deepClone(root, clones, context));
  for (const auto &[name, node] : source.defs)
    if (auto it = clones.find(node.get()); it != clones.end()) scene.define(name, it->second);
  for (const auto &[weak, base] : source.nodeBaseUrls) {
    if (auto node = weak.lock()) {
      if (auto it = clones.find(node.get()); it != clones.end())
        scene.nodeBaseUrls[it->second] = base;
    }
  }
  for (const auto &route : source.routes)
    scene.routes.emplace_back(route.fromNode, route.fromField, route.toNode, route.toField);
  return doc;
}

std::vector<x3d::core::SFNode> itemMetadata(const x3d_session &session, uint32_t item) {
  std::vector<x3d::core::SFNode> result;
  const auto &context = session.runtime->context();
  for (const auto *node : checkedItem(session, item).path) {
    auto owner = context.sceneNodeRef(node);
    if (owner && owner->getMetadata() && !context.isStaticDescendant(owner->getMetadata().get()))
      result.push_back(owner->getMetadata());
  }
  return result;
}

std::shared_ptr<x3d::nodes::MetadataSet> metadataSet(const x3d_session &session,
                                                     const x3d_node *handle) {
  auto set = std::dynamic_pointer_cast<x3d::nodes::MetadataSet>(checkedNode(session, handle));
  require(bool(set), X3D_ERR_TYPE, "expected a MetadataSet");
  return set;
}

} // namespace

extern "C" {

x3d_status x3d_tileset_create(const char *json, size_t size, const char *document_uri,
                              const x3d_tileset_options *opts, x3d_tileset **out) {
  return boundary([&] {
    auto &result = output(out);
    require(json && size && document_uri && *document_uri, X3D_ERR_ARGUMENT,
            "empty tileset JSON or document URI");
    require(opts && opts->struct_size >= offsetof(x3d_tileset_options, asset_user) + sizeof(void *),
            X3D_ERR_ARGUMENT, "x3d_tileset_options.struct_size is too small");
    require(opts->asset_handler, X3D_ERR_ARGUMENT, "missing tileset asset handler");
    const auto limits = tileLimits(opts);
    require(size <= limits.jsonBytes && size <= PTRDIFF_MAX, X3D_ERR_LIMIT,
            "tileset exceeds the JSON byte limit");
    auto assets = assetResolverFor(opts->asset_handler, opts->asset_user, limits.contentBytes);
    // Model urls go to the Inline handler, or to the asset handler without
    // one; glTF models, embedded GLBs included, are imported here.
    auto modelAssets = assets;
    if (auto handler = optionField(opts, offsetof(x3d_tileset_options, inline_handler),
                                   opts->inline_handler).value_or(nullptr)) {
      auto user = optionField(opts, offsetof(x3d_tileset_options, inline_user),
                              opts->inline_user).value_or(nullptr);
      modelAssets = assetResolverFor(handler, user, x3d::codec::ParseLimits{}.maxInputBytes);
    }
    auto models = runtime::importer::assetResolversWithGltf(std::move(modelAssets)).inlineScene;
    result = new x3d_tileset{tiles::Tileset({reinterpret_cast<const uint8_t *>(json), size},
        document_uri, std::move(assets), std::move(models), limits, tileOrigin(opts))};
  }, X3D_ERR_PARSE);
}

x3d_status x3d_tileset_destroy(x3d_tileset *set) {
  return boundary([&] {
    if (set) {
      idleTileset(set);
      delete set;
    }
  });
}

x3d_status x3d_tileset_tick(x3d_tileset *pointer, const x3d_tile_view *views, size_t count,
                            double maximum_error_pixels, x3d_tile_selection **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &set = idleTileset(pointer);
    std::array<tiles::View, 16> input;
    require(count <= input.size() && (!count || views), X3D_ERR_ARGUMENT, "invalid tile view array");
    // Use the caller's stride even when the library knows more view fields.
    const size_t stride = count ? views->struct_size : 0;
    constexpr auto minimum = offsetof(x3d_tile_view, height_pixels) + sizeof(double);
    require(!count || (stride >= minimum && stride <= PTRDIFF_MAX / count),
            X3D_ERR_ARGUMENT, "invalid x3d_tile_view.struct_size");
    for (size_t i = 0; i < count; ++i) {
      x3d_tile_view v{};
      std::memcpy(&v, reinterpret_cast<const uint8_t *>(views) + i * stride,
                  std::min(stride, sizeof v));
      require(v.struct_size == stride, X3D_ERR_ARGUMENT, "tile view sizes differ");
      input[i] = {{v.eye[0], v.eye[1], v.eye[2]}, v.vertical_fov, v.height_pixels, {}};
      if (const float *m = optionField(&v, offsetof(x3d_tile_view, world_to_clip),
                                       v.world_to_clip).value_or(nullptr))
        std::copy_n(m, 16, input[i].worldToClip.emplace().m.begin());
    }
    struct Reset {
      bool &busy;
      ~Reset() { busy = false; }
    } reset{set.busy};
    set.busy = true;
    result = new x3d_tile_selection{set.controller.tick({input.data(), count}, maximum_error_pixels)};
  }, X3D_ERR_ARGUMENT);
}

void x3d_tile_selection_free(x3d_tile_selection *selection) { delete selection; }

x3d_status x3d_tile_selection_pending(const x3d_tile_selection *selection, uint8_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(selection).selected.pending;
  });
}

x3d_status x3d_tile_selection_error_count(const x3d_tile_selection *selection, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(selection).selected.errors.size();
  });
}

x3d_status x3d_tile_selection_error(const x3d_tile_selection *selection, size_t index,
                                   x3d_string *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &errors = required(selection).selected.errors;
    require(index < errors.size(), X3D_ERR_NOT_FOUND, "tile error index is out of range");
    result = {errors[index].data(), errors[index].size()};
  });
}

x3d_status x3d_tile_selection_count(const x3d_tile_selection *selection, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(selection).selected.contents.size();
  });
}

x3d_status x3d_tile_selection_get(const x3d_tile_selection *selection, size_t index,
                                 x3d_tile_content *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &c = tileContent(selection, index);
    result = {{c.tilesetUri.data(), c.tilesetUri.size()}, {c.uri.data(), c.uri.size()},
              c.group.has_value(), c.group.value_or(0), c.placements.size()};
  });
}

x3d_status x3d_tile_selection_placement(const x3d_tile_selection *selection, size_t index,
                                       size_t placement, double out[16]) {
  return boundary([&] {
    require(out, X3D_ERR_ARGUMENT, "placement buffer is null");
    const auto &matrices = tileContent(selection, index).placements;
    require(placement < matrices.size(), X3D_ERR_NOT_FOUND, "tile placement index is out of range");
    std::copy_n(matrices[placement].begin(), 16, out);
  });
}

x3d_status x3d_tile_selection_document(const x3d_tile_selection *selection, size_t index,
                                      x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &c = tileContent(selection, index);
    auto base = x3d::codec::asset_document_detail::documentBaseDir(c.uri);
    result = new x3d_doc{tileDocument(*c.scene), std::move(base)};
  });
}

x3d_status x3d_session_item_metadata_count(const x3d_session *pointer, uint32_t item, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = itemMetadata(checkedSession(pointer), item).size();
  });
}

x3d_status x3d_session_item_metadata_get(const x3d_session *pointer, uint32_t item,
                                        size_t index, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto nodes = itemMetadata(session, item);
    require(index < nodes.size(), X3D_ERR_NOT_FOUND, "item metadata index is out of range");
    result = handleFor(session, nodes[index]);
  });
}

x3d_status x3d_session_metadata_count(const x3d_session *pointer, const x3d_node *set, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = metadataSet(checkedSession(pointer), set)->getValue().size();
  });
}

x3d_status x3d_session_metadata_get(const x3d_session *pointer, const x3d_node *set,
                                   size_t index, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto parent = metadataSet(session, set);
    const auto &values = parent->getValue();
    require(index < values.size() && values[index], X3D_ERR_NOT_FOUND, "missing metadata child");
    result = handleFor(session, values[index]);
  });
}

x3d_status x3d_session_feature_properties(const x3d_session *pointer, const x3d_node *table,
                                         size_t feature_id, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    auto row = tiles::featureProperties(*metadataSet(session, table), feature_id);
    require(bool(row), X3D_ERR_NOT_FOUND, "feature ID has no property row");
    result = handleFor(session, row);
  });
}

} // extern "C"
