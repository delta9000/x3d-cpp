// LightScopes — which of a snapshot's lights apply to a placement, without
// testing every light against every placement.
#ifndef X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_LIGHT_SCOPES_HPP
#define X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_LIGHT_SCOPES_HPP

#include "RenderItem.hpp"

#include <cstddef>
#include <unordered_map>
#include <vector>

namespace x3d::runtime::extract {

class LightScopes {
public:
  /// Index `lights`. Call again whenever the list changes.
  void assign(const std::vector<LightDesc> &lights);

  /// Set `indices` to every i, ascending, for which lightApplies(lights[i], path)
  /// holds. `lights` is the list last passed to assign().
  void along(const std::vector<LightDesc> &lights, const PathKey &path,
             std::vector<std::size_t> &indices) const;

private:
  // Lights without a scope, grouped by what decides their rendered scene and
  // layer, so one lightApplies() call answers for the whole group.
  struct Wide {
    const X3DNode *scene;
    const X3DNode *layerSet;
    const X3DNode *layer;
    std::vector<std::size_t> lights;
  };
  std::vector<Wide> wide_;
  // Scoped lights by the hash of their scopePath, which is a prefix of the
  // path of every placement they light.
  std::unordered_map<std::size_t, std::vector<std::size_t>> scoped_;
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_LIGHT_SCOPES_HPP
