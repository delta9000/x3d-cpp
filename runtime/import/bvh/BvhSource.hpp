#ifndef X3D_RUNTIME_IMPORT_BVH_SOURCE_HPP
#define X3D_RUNTIME_IMPORT_BVH_SOURCE_HPP

#include "ImportSource.hpp"

namespace x3d::runtime::importer {

class BvhSource final : public ImportSource {
public:
  ImportScene load(const std::string &path) override;
  ImportScene loadWithOptions(const std::string &path, const ImportOptions &options) override;
};

} // namespace x3d::runtime::importer
#endif
