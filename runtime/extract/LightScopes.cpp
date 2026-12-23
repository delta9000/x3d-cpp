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

std::size_t pathHash(const PathKey &path) {
  std::size_t hash = 0;
  for (const X3DNode *node : path) hash = extend(hash, node);
  return hash;
}

} // namespace

void LightScopes::assign(const std::vector<LightDesc> &lights) {
  groups_.clear();
  wide_.clear();
  scoped_.clear();
  sets_.clear();
  static const PathKey none;
  const auto scopeOf = [](const LightDesc &light) -> const PathKey & {
    return light.global || !light.scopeRoot ? none : light.scopePath;
  };
  for (std::size_t i = 0; i < lights.size(); ++i) {
    const LightDesc &light = lights[i];
    const PathKey &scope = scopeOf(light);
    const PathKey &path = light.path;
    const X3DNode *scene = rendered::sceneOfPath(path);
    const X3DNode *set = light.node && path.size() > 1 && layering::isLayerSet(path[0]) ? path[0] : nullptr;
    const X3DNode *layer = set ? path[1] : nullptr;
    auto &candidates = scope.empty() ? wide_ : scoped_[pathHash(scope)];
    const auto found = std::find_if(candidates.begin(), candidates.end(), [&](std::size_t g) {
      const Group &group = groups_[g];
      const LightDesc &first = lights[group.lights.front()];
      return group.scene == scene && group.layerSet == set && group.layer == layer &&
             !first.node == !light.node && scopeOf(first) == scope;
    });
    if (found != candidates.end()) {
      groups_[*found].lights.push_back(i);
      continue;
    }
    candidates.push_back(groups_.size());
    groups_.push_back({scene, set, layer, {i}});
  }
}

const LightSet &LightScopes::along(const std::vector<LightDesc> &lights, const PathKey &path) const {
  std::vector<std::size_t> applying;
  const auto add = [&](std::size_t g) {
    if (lightApplies(lights[groups_[g].lights.front()], path)) applying.push_back(g);
  };
  for (const std::size_t g : wide_) add(g);
  if (!scoped_.empty()) {
    std::size_t hash = 0;
    for (std::size_t depth = 0; depth < path.size(); ++depth) {
      hash = extend(hash, path[depth]);
      const auto found = scoped_.find(hash);
      if (found == scoped_.end()) continue;
      for (const std::size_t g : found->second)
        if (lights[groups_[g].lights.front()].scopePath.size() == depth + 1) add(g);
    }
  }
  const auto [entry, inserted] = sets_.try_emplace(std::move(applying));
  if (inserted) {
    std::vector<std::size_t> indices;
    for (const std::size_t g : entry->first)
      indices.insert(indices.end(), groups_[g].lights.begin(), groups_[g].lights.end());
    if (!std::is_sorted(indices.begin(), indices.end())) std::sort(indices.begin(), indices.end());
    entry->second = std::move(indices);
  }
  return entry->second;
}

void FogScopes::assign(const std::vector<LocalFogDesc> &fogs) {
  wide_ = -1;
  scoped_.clear();
  for (std::size_t i = 0; i < fogs.size(); ++i) {
    const PathKey &scope = fogs[i].scopePath;
    if (scope.empty()) {
      if (wide_ < 0) wide_ = static_cast<int>(i);
      continue;
    }
    auto &candidates = scoped_[pathHash(scope)];
    const auto same = std::find_if(candidates.begin(), candidates.end(),
                                   [&](std::size_t c) { return fogs[c].scopePath == scope; });
    if (same == candidates.end()) candidates.push_back(i);
    else *same = i;
  }
}

int FogScopes::along(const std::vector<LocalFogDesc> &fogs, const PathKey &path,
                     bool inRenderedScene) const {
  int found = inRenderedScene ? -1 : wide_;
  if (scoped_.empty()) return found;
  std::size_t hash = 0;
  for (std::size_t depth = 0; depth < path.size(); ++depth) {
    hash = extend(hash, path[depth]);
    const auto candidates = scoped_.find(hash);
    if (candidates == scoped_.end()) continue;
    for (const std::size_t i : candidates->second) {
      const PathKey &scope = fogs[i].scopePath;
      if (scope.size() == depth + 1 && std::equal(scope.begin(), scope.end(), path.begin()))
        found = static_cast<int>(i);
    }
  }
  return found;
}

} // namespace x3d::runtime::extract
