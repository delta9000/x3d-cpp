// LightScopes and FogScopes — which of a snapshot's lights and LocalFogs apply
// to a placement, without testing every one against every placement.
#ifndef X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_LIGHT_SCOPES_HPP
#define X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_LIGHT_SCOPES_HPP

#include "RenderItem.hpp"
#include "RenderPlacement.hpp"

#include <cstddef>
#include <map>
#include <unordered_map>
#include <vector>

namespace x3d::runtime::extract {

class LightScopes {
public:
  /// Index `lights`. Call again whenever the list changes.
  void assign(const std::vector<LightDesc> &lights);

  /// Every i, ascending, for which lightApplies(lights[i], path) holds. `lights`
  /// is the list last passed to assign(). Paths that the same lights reach get
  /// one shared set.
  const LightSet &along(const std::vector<LightDesc> &lights, const PathKey &path) const;

private:
  // Lights with one scope, rendered scene and layer, so one lightApplies() call
  // answers for the whole group.
  struct Group {
    const X3DNode *scene;
    const X3DNode *layerSet;
    const X3DNode *layer;
    std::vector<std::size_t> lights;
  };
  std::vector<Group> groups_;
  std::vector<std::size_t> wide_; // the groups without a scope
  // Groups with one by the hash of their scopePath, which is a prefix of the
  // path of every placement they light.
  std::unordered_map<std::size_t, std::vector<std::size_t>> scoped_;
  mutable std::map<std::vector<std::size_t>, LightSet> sets_; // by the groups that apply
};

/// The LocalFog that governs a placement, without testing every fog against
/// every placement (§24.4.4).
class FogScopes {
public:
  void assign(const std::vector<LocalFogDesc> &fogs);

  /// The index in `fogs`, the list last passed to assign(), of the fog with the
  /// deepest scope around `path`, the last of equals; else, unless the path is
  /// in a RenderedTexture's scene, the first fog without a scope; else -1.
  int along(const std::vector<LocalFogDesc> &fogs, const PathKey &path, bool inRenderedScene) const;

private:
  int wide_ = -1;
  std::unordered_map<std::size_t, std::vector<std::size_t>> scoped_; // by hash of scopePath
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_SCENE_EXTRACTOR_LIGHT_SCOPES_HPP
