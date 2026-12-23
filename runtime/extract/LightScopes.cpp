#include "extract/scene_extractor/LightScopes.hpp"

#include "Layering.hpp"
#include "RenderPlacement.hpp"
#include "RenderedTextureScope.hpp"

#include <algorithm>
#include <functional>

namespace x3d::runtime::extract {

namespace {

std::size_t extend(std::size_t hash, const X3DNode *node) {
  return hash ^ (std::hash<const X3DNode *>{}(node) + 0x9e3779b9u + (hash << 6) + (hash >> 2));
}

} // namespace

void LightScopes::assign(const std::vector<LightDesc> &lights) {
  wide_.clear();
  scoped_.clear();
  for (std::size_t i = 0; i < lights.size(); ++i) {
    const LightDesc &light = lights[i];
    if (!light.global && light.scopeRoot && !light.scopePath.empty()) {
      std::size_t hash = 0;
      for (const X3DNode *node : light.scopePath) hash = extend(hash, node);
      scoped_[hash].push_back(i);
      continue;
    }
    const PathKey &path = light.path;
    const X3DNode *scene = rendered::sceneOfPath(path);
    const X3DNode *set = light.node && path.size() > 1 && layering::isLayerSet(path[0]) ? path[0] : nullptr;
    const X3DNode *layer = set ? path[1] : nullptr;
    auto group = std::find_if(wide_.begin(), wide_.end(), [&](const Wide &w) {
      return w.scene == scene && w.layerSet == set && w.layer == layer &&
             !lights[w.lights.front()].node == !light.node;
    });
    if (group == wide_.end()) group = wide_.insert(group, {scene, set, layer, {}});
    group->lights.push_back(i);
  }
}

void LightScopes::along(const std::vector<LightDesc> &lights, const PathKey &path,
                        std::vector<std::size_t> &indices) const {
  indices.clear();
  for (const Wide &group : wide_)
    if (lightApplies(lights[group.lights.front()], path))
      indices.insert(indices.end(), group.lights.begin(), group.lights.end());
  if (!scoped_.empty()) {
    std::size_t hash = 0;
    for (std::size_t depth = 0; depth < path.size(); ++depth) {
      hash = extend(hash, path[depth]);
      const auto found = scoped_.find(hash);
      if (found == scoped_.end()) continue;
      for (const std::size_t i : found->second)
        if (lights[i].scopePath.size() == depth + 1 && lightApplies(lights[i], path))
          indices.push_back(i);
    }
  }
  if (!std::is_sorted(indices.begin(), indices.end())) std::sort(indices.begin(), indices.end());
}

} // namespace x3d::runtime::extract
