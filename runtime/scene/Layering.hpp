// Layering.hpp — ISO/IEC 19775-1 §35 layer membership. A scene has at most one
// LayerSet, a root node. Its `layers` entries are numbered from 1 (ordinal k is
// layers[k-1]); every node outside them is in layer 0. Each layer owns its own
// binding stacks, viewer and pick pass, so systems key per-layer state on the
// layer node (nullptr for layer 0). LayerIndex maps every reachable node to its
// layer; the free functions answer the same question for a root..node path.
// namespace x3d::runtime::layering.
#ifndef X3D_RUNTIME_LAYERING_HPP
#define X3D_RUNTIME_LAYERING_HPP

#include "FieldRead.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "X3DScene.hpp"

#include <cstddef>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace x3d::runtime::layering {

using x3d::nodes::X3DNode;
using NodeList = std::vector<std::shared_ptr<X3DNode>>;

template <class T>
T read(const X3DNode &n, std::string_view name, T fallback) {
  const auto *f = findField(n, name);
  if (!f) return fallback;
  FieldRef<T> v(n, *f);
  return v ? *v : fallback;
}

bool isLayerSet(const X3DNode *n);

// The scene's LayerSet: the first root LayerSet, or null.
template <class Roots> const X3DNode *rootLayerSet(const Roots &roots) {
  for (const auto &r : roots) {
    const X3DNode *n = &*r;
    if (isLayerSet(n)) return n;
  }
  return nullptr;
}

// layers[ordinal-1], or null for ordinal 0, an out-of-range ordinal or no set.
const X3DNode *layerAt(const X3DNode *set, int ordinal);

// The ordinal of `layer` (first matching layers entry), 0 for null or unknown.
int ordinalOf(const X3DNode *set, const X3DNode *layer);

// The layer of a root..node path: the `layers` entry following a root LayerSet.
const X3DNode *layerOfPath(const std::vector<const X3DNode *> &path);

// Is `layer` (null = layer 0) listed in `order`? §35.4.2: only listed ordinals
// render or take part in picking. Without a LayerSet, layer 0 is listed.
bool listed(const X3DNode *set, const X3DNode *layer);

// Is `layer` (null = layer 0) drawn: listed in `order` and visible?
bool rendered(const X3DNode *set, const X3DNode *layer);

// Is `layer` pickable? Layer 0 always is; an X3DLayerNode reads `pickable`.
bool pickable(const X3DNode *layer);

// The navigation layer (§35.4.2 activeLayer). An ordinal that names no layer
// falls back to layer 0, the layer a scene without a LayerSet navigates in.
const X3DNode *activeLayer(const X3DNode *set);

// Every node reachable from the scene roots, mapped to its layer. Nodes under
// a root LayerSet's `layers` entries belong to that entry; everything else to
// layer 0. A node USE'd in two layers keeps the first one met. Rebuild after a
// topology change (the execution context does this lazily).
class LayerIndex {
public:
  // A complete preorder with no LayerSet needs no second containment walk.
  void buildLayerZero(const std::vector<X3DNode *> &nodes);

  void reserveLayerZero(std::size_t count);

  void addLayerZero(const X3DNode *node);

  void removeLayerZero(const X3DNode *node);

  template <class Roots> void build(const Roots &roots, const ProtoPeersByPrimary &peers = {},
                                   const Scene::InlineScenes &inlines = {}) {
    layerOf_.clear();
    screenNodes_ = 0;
    layerZeroTree_ = false;
    layerSet_ = rootLayerSet(roots);
    // Layer subtrees first, so a node shared with layer-0 content reports its
    // layer, then everything else as layer 0.
    if (layerSet_) {
      for (const auto &layer : read<NodeList>(*layerSet_, "layers", {}))
        if (layer) walk(layer.get(), layer.get(), 0, peers, inlines);
    }
    for (const auto &r : roots)
      if (&*r != layerSet_) walk(&*r, nullptr, 0, peers, inlines);
    if (layerSet_) layerOf_.emplace(layerSet_, nullptr);
  }

  bool hasLayerZeroTree() const { return layerZeroTree_; }
  const X3DNode *layerSet() const { return layerSet_; }
  // The node's layer, or null for layer 0 (also for a node the index never met).
  const X3DNode *layerOf(const X3DNode *n) const;
  bool contains(const X3DNode *n) const;
  // Does the scene hold any §36 screen-relative node (LayoutGroup, LayoutLayer,
  // ScreenGroup, ScreenFontStyle)? Lets view-dependent systems skip layout work.
  bool hasScreenNodes() const { return screenNodes_; }
  // Layer 0 plus every LayerSet.layers entry, in ordinal order.
  std::vector<const X3DNode *> layers() const;

private:
  static bool isScreenNode(const X3DNode *n);

  void walk(const X3DNode *n, const X3DNode *layer, std::size_t depth,
            const ProtoPeersByPrimary &peers, const Scene::InlineScenes &inlines);

  const X3DNode *layerSet_ = nullptr;
  bool layerZeroTree_ = false;
  std::size_t screenNodes_ = 0;
  std::unordered_map<const X3DNode *, const X3DNode *> layerOf_;
};

} // namespace x3d::runtime::layering

#endif // X3D_RUNTIME_LAYERING_HPP
