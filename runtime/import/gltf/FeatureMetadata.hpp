#pragma once

#include "vendor/cgltf.h"
#include "../tiles/Metadata.hpp"

namespace x3d::runtime::importer {

class FeatureMetadata {
public:
  static void checkBufferBudget(const cgltf_data &data);
  void readTables(const cgltf_data &data, const std::string &path, std::vector<std::string> &warnings);
  tiles::detail::Set primitive(const cgltf_data &data, const cgltf_primitive &prim, std::size_t vertices);
private:
  tiles::Limits limits_;
  tiles::detail::MetadataBudget budget_{limits_.metadataValues,limits_.residentBytes};
  std::shared_ptr<nodes::MetadataSet> tables_;
};

} // namespace x3d::runtime::importer
