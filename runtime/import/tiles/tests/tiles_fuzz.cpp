#include "../Metadata.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  using namespace x3d::tiles;
  Limits limits;
  limits.jsonBytes = 128*1024;
  limits.contentBytes = 1024*1024;
  limits.points = limits.instances = 4096;
  limits.tiles = limits.children = 512;
  limits.metadataValues = 8192;
  limits.residentBytes = 4u << 20;
  if (size > limits.contentBytes) return 0;
  detail::Bytes bytes(data,size);
  try {
    const std::string_view prefix(reinterpret_cast<const char *>(data),std::min(size,std::size_t{4}));
    if (prefix=="cmpt" || prefix=="b3dm" || prefix=="i3dm" || prefix=="pnts") {
      detail::readContainer(bytes,limits);
    } else {
      auto subtree = detail::readSubtree(bytes,limits);
      if (subtree.json->member("tileAvailability")) {
        for (unsigned branches : {4u,8u}) {
          auto spec=std::make_shared<detail::Implicit>();
          spec->branches=branches;
          // A corpus entry can carry the declaring tileset schema alongside the subtree.
          if (auto *schema=subtree.json->member("schema")) spec->schema=std::make_shared<x3d::json::Value>(*schema);
          spec->subtreeLevels=3;
          spec->levels=6;
          spec->subtreeUri="{level}/{x}/{y}";
          auto *contents=subtree.json->member("contentAvailability");
          if (contents && contents->array().size()<=4)
            spec->contents.resize(contents->array().size());
          detail::Tile root;
          root.implicit=spec;
          auto left=limits.tiles, memory=limits.residentBytes;
          try { detail::expandSubtree(subtree,root,limits,left,memory,{}); }
          catch (const std::runtime_error &) {}
        }
        return 0;
      }
      const auto &doc = subtree.json;
      if (auto *batch=doc->member("batchTable")) {
        detail::MetadataBudget budget{limits.metadataValues,limits.residentBytes};
        auto rows=detail::count(detail::field(*doc,"BATCH_LENGTH"),limits.metadataValues);
        detail::batchTable(*batch,subtree.internal,rows,budget);
        return 0;
      }
      auto remaining = limits.tiles;
      const auto *schema=doc->member("schema");
      if (!schema && detail::metadataExtension(*doc)) schema=detail::metadataExtension(*doc)->member("schema");
      detail::readTree(*doc,limits,0,remaining,identity,{},schema ? std::make_shared<detail::Value>(*schema) : nullptr);
    }
  } catch (const std::runtime_error &) {
    // Malformed or unsupported input.
  }
  return 0;
}
