// Scene edges used by runtime walks independently of the document model.
#ifndef X3D_RUNTIME_SCENE_TRAVERSAL_HPP
#define X3D_RUNTIME_SCENE_TRAVERSAL_HPP

#include "CoreTypes.hpp"
#include "FieldRead.hpp"

#include <functional>
#include <map>
#include <memory>
#include <unordered_map>
#include <vector>

namespace x3d::runtime {

class Scene;

struct NodeAddressLess {
  using is_transparent = void;
  bool operator()(const auto &a, const auto &b) const {
    return std::less<const X3DNode *>{}(std::to_address(a), std::to_address(b));
  }
};
using InlineScenes = std::map<SFNode, std::shared_ptr<Scene>, NodeAddressLess>;

// A loaded Inline contributes its child scene roots to the runtime graph.
// The traversal edge has no accessor and is absent from reflected fields.
const MFNode *inlineRoots(const InlineScenes &scenes, const X3DNode &node);

template<class Visit>
void forEachInlineChild(const InlineScenes &scenes, const X3DNode &node, Visit &&visit) {
  if (const auto *roots = inlineRoots(scenes, node)) {
    static const FieldInfo content{"children", X3DFieldType::MFNode, AccessType::InitializeOnly,
                                   {}, {}, {}, {}, {}};
    for (const auto &child : *roots)
      if (child) visit(content, child);
  }
}

template<class Visit>
void forEachSceneChild(const InlineScenes &scenes, const X3DNode &node, Visit &&visit) {
  forEachChildNode(node, visit);
  forEachInlineChild(scenes, node, visit);
}

// An Inline's child scene establishes a local light and fog scope.
bool hasChildScope(const X3DNode &node);

// Secondary PROTO roots in body order, keyed by the primary's scene placement.
using ProtoPeersByPrimary =
    std::unordered_map<const X3DNode *, std::vector<const X3DNode *>>;

ProtoPeersByPrimary protoPeersInSceneOrder(const Scene &scene);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_TRAVERSAL_HPP
