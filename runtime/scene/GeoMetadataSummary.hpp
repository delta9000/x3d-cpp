#ifndef X3D_RUNTIME_GEO_METADATA_SUMMARY_HPP
#define X3D_RUNTIME_GEO_METADATA_SUMMARY_HPP

#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes { class GeoMetadata; }

namespace x3d::runtime::geo {

/// Read Table 25.5's known entries without editing the authored fields.
std::vector<std::pair<std::string, std::string>>
metadataSummary(const nodes::GeoMetadata &metadata);

} // namespace x3d::runtime::geo

#endif
