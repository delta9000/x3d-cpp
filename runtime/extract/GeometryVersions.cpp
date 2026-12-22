#include "extract/scene_extractor/GeometryVersions.hpp"

#include <algorithm>
#include <limits>
#include <stdexcept>

namespace x3d::runtime::extract {

std::uint32_t GeometryVersions::current(const X3DNode *geom) {
  return versions_.try_emplace(geom, floor_).first->second;
}

std::uint32_t GeometryVersions::advance(const X3DNode *geom) {
  auto &version = versions_.try_emplace(geom, floor_).first->second;
  if (version == std::numeric_limits<std::uint32_t>::max())
    throw std::overflow_error("geometry content identity exhausted; take a full snapshot");
  return ++version;
}

std::uint32_t GeometryVersions::of(const X3DNode *geom, const MeshData *mesh) {
  auto &versions = meshes_[geom];
  auto found = versions.find(mesh);
  if (found != versions.end()) return found->second;
  const auto version = versions.empty() ? current(geom) : advance(geom);
  versions.emplace(mesh, version);
  return version;
}

void GeometryVersions::startSnapshot(const std::unordered_set<const X3DNode *> &live) {
  for (auto it = versions_.begin(); it != versions_.end();) {
    if (!live.count(it->first)) {
      // A version at the limit saturates; advancing it throws first.
      const std::uint32_t next = it->second == std::numeric_limits<std::uint32_t>::max()
          ? it->second : it->second + 1;
      floor_ = std::max(floor_, next);
      it = versions_.erase(it);
    } else {
      advance(it->first);
      ++it;
    }
  }
  meshes_.clear();
}

void GeometryVersions::forget(const X3DNode *geom) {
  const auto it = versions_.find(geom);
  if (it == versions_.end()) return;
  if (it->second == std::numeric_limits<std::uint32_t>::max())
    throw std::overflow_error("geometry content identity exhausted; take a full snapshot");
  floor_ = std::max(floor_, it->second + 1);
  versions_.erase(it);
}

} // namespace x3d::runtime::extract
