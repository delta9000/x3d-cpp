// RenderedTextureScope.hpp — the scenes of RenderedTexture nodes (ISO/IEC
// 19775-1 v4.1 §18.4.7). A RenderedTexture's `children` are a separate scene
// drawn into the texture, not part of the graph that holds the texture: the
// render, light, LocalFog, pick and binding walks do not descend into them
// from an Appearance. The render-feed walks visit each such scene on its own,
// on paths that start with the RenderedTexture node (its frame is the origin
// of the children).
// namespace x3d::runtime::rendered.
#ifndef X3D_RUNTIME_RENDERED_TEXTURE_SCOPE_HPP
#define X3D_RUNTIME_RENDERED_TEXTURE_SCOPE_HPP

#include "FieldRead.hpp"
#include "RecursionLimits.hpp"
#include "x3d/nodes/RenderedTexture.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "X3DScene.hpp"

#include <cstddef>
#include <memory>
#include <unordered_set>
#include <vector>

namespace x3d::runtime::rendered {

using x3d::nodes::X3DNode;

inline bool isRenderedTexture(const X3DNode *n) {
  return dynamic_cast<const x3d::nodes::RenderedTexture *>(n) != nullptr;
}

// Is `field` of `n` a RenderedTexture's scene (its `children`)?
inline bool isSceneField(const X3DNode &n, const x3d::core::FieldInfo &field) {
  return field.x3dName == "children" && isRenderedTexture(&n);
}

// The RenderedTexture whose scene a root..node path lies in (the path's first
// node), or null for the main scene.
inline const X3DNode *sceneOfPath(const std::vector<const X3DNode *> &path) {
  return !path.empty() && isRenderedTexture(path.front()) ? path.front() : nullptr;
}

// Every RenderedTexture reachable from the scene roots, including those used
// inside another RenderedTexture's scene and those only a shader's author field
// holds, in depth-first discovery order.
inline std::vector<const X3DNode *> collect(const Scene &scene) {
  std::vector<const X3DNode *> out;
  std::unordered_set<const X3DNode *> seen;
  std::size_t visits = 0;
  const bool authorNodes = scene.authorFields && scene.authorFields->hasNodeFields();
  auto visit = [&](auto &&self, const X3DNode *n, std::size_t depth) -> void {
    if (!n || depth >= x3d::kMaxNestingDepth || !seen.insert(n).second ||
        ++visits > x3d::kMaxGraphWalkVisits)
      return;
    if (isRenderedTexture(n)) out.push_back(n);
    forEachSceneChild(scene.expandedInlineScenes, *n, [&](const x3d::core::FieldInfo &, const std::shared_ptr<X3DNode> &c) {
      self(self, c.get(), depth + 1);
    });
    if (authorNodes)
      forEachShaderFieldNode(*scene.authorFields, *n, [&](const std::shared_ptr<X3DNode> &c) {
        self(self, c.get(), depth + 1);
      });
  };
  for (const auto &root : scene.rootNodes) visit(visit, root.get(), 0);
  return out;
}

} // namespace x3d::runtime::rendered

#endif // X3D_RUNTIME_RENDERED_TEXTURE_SCOPE_HPP
