#pragma once

#include "cgltf/cgltf.h"
#include "CgltfSource.hpp"
#include "../tiles/Metadata.hpp"

namespace x3d::runtime::importer {

class FeatureMetadata {
public:
  static void checkBufferBudget(const cgltf_data &data);
  // An in-memory model reads an external schemaUri through `read`; otherwise
  // it is a file confined to the model's directory.
  void readDeclarations(const cgltf_data &data, const std::string &path,
                        const GltfReader *read = nullptr);
  tiles::detail::Set primitive(const cgltf_data &data, const cgltf_primitive &prim, std::size_t vertices);
private:
  json::Document document_, externalSchema_;
  const json::Value *schema_=nullptr;
  tiles::Limits limits_;
  tiles::detail::MetadataBudget budget_{limits_.metadataValues,limits_.residentBytes};
  std::shared_ptr<nodes::MetadataSet> tables_;
};

} // namespace x3d::runtime::importer
