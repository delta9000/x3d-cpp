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
#include "RecursionLimits.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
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

inline bool isLayerSet(const X3DNode *n) { return n && n->nodeTypeName() == "LayerSet"; }

// The scene's LayerSet: the first root LayerSet, or null.
template <class Roots> const X3DNode *rootLayerSet(const Roots &roots) {
  for (const auto &r : roots) {
    const X3DNode *n = &*r;
    if (isLayerSet(n)) return n;
  }
  return nullptr;
}

// layers[ordinal-1], or null for ordinal 0, an out-of-range ordinal or no set.
inline const X3DNode *layerAt(const X3DNode *set, int ordinal) {
  if (!set || ordinal < 1) return nullptr;
  const auto layers = read<NodeList>(*set, "layers", {});
  if (static_cast<std::size_t>(ordinal) > layers.size()) return nullptr;
  return layers[static_cast<std::size_t>(ordinal - 1)].get();
}

// The ordinal of `layer` (first matching layers entry), 0 for null or unknown.
inline int ordinalOf(const X3DNode *set, const X3DNode *layer) {
  if (!set || !layer) return 0;
  const auto layers = read<NodeList>(*set, "layers", {});
  for (std::size_t i = 0; i < layers.size(); ++i)
    if (layers[i].get() == layer) return static_cast<int>(i + 1);
  return 0;
}

// The layer of a root..node path: the `layers` entry following a root LayerSet.
inline const X3DNode *layerOfPath(const std::vector<const X3DNode *> &path) {
  if (path.size() < 2 || !isLayerSet(path[0])) return nullptr;
  return ordinalOf(path[0], path[1]) > 0 ? path[1] : nullptr;
}

// Is `layer` (null = layer 0) listed in `order`? §35.4.2: only listed ordinals
// render or take part in picking. Without a LayerSet, layer 0 is listed.
inline bool listed(const X3DNode *set, const X3DNode *layer) {
  if (!set) return layer == nullptr;
  const auto order = read<std::vector<int>>(*set, "order", {0});
  if (!layer) return std::find(order.begin(), order.end(), 0) != order.end();
  const auto layers = read<NodeList>(*set, "layers", {});
  return std::any_of(order.begin(), order.end(), [&](int ordinal) {
    return ordinal > 0 && static_cast<std::size_t>(ordinal) <= layers.size() &&
           layers[ordinal - 1].get() == layer;
  });
}

// Is `layer` (null = layer 0) drawn: listed in `order` and visible?
inline bool rendered(const X3DNode *set, const X3DNode *layer) {
  return listed(set, layer) && (!layer || read<bool>(*layer, "visible", true));
}

// Is `layer` pickable? Layer 0 always is; an X3DLayerNode reads `pickable`.
inline bool pickable(const X3DNode *layer) {
  return !layer || read<bool>(*layer, "pickable", true);
}

// The navigation layer (§35.4.2 activeLayer). An ordinal that names no layer
// falls back to layer 0, the layer a scene without a LayerSet navigates in.
inline const X3DNode *activeLayer(const X3DNode *set) {
  if (!set) return nullptr;
  return layerAt(set, read<int>(*set, "activeLayer", 0));
}

// Every node reachable from the scene roots, mapped to its layer. Nodes under
// a root LayerSet's `layers` entries belong to that entry; everything else to
// layer 0. A node USE'd in two layers keeps the first one met. Rebuild after a
// topology change (the execution context does this lazily).
class LayerIndex {
public:
  // A complete preorder with no LayerSet needs no second containment walk.
  void buildLayerZero(const std::vector<X3DNode *> &nodes) {
    layerZeroTree_ = true;
    layerSet_ = nullptr;
    screenNodes_ = 0;
    layerOf_.clear();
    layerOf_.reserve(nodes.size());
    for (const auto *node : nodes) addLayerZero(node);
  }

  void reserveLayerZero(std::size_t count) { layerOf_.reserve(count); }

  void addLayerZero(const X3DNode *node) {
    if (layerOf_.emplace(node, nullptr).second && isScreenNode(node)) ++screenNodes_;
  }

  void removeLayerZero(const X3DNode *node) {
    if (layerOf_.erase(node) && isScreenNode(node)) --screenNodes_;
  }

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
  const X3DNode *layerOf(const X3DNode *n) const {
    auto it = layerOf_.find(n);
    return it == layerOf_.end() ? nullptr : it->second;
  }
  bool contains(const X3DNode *n) const { return layerOf_.count(n) != 0; }
  // Does the scene hold any §36 screen-relative node (LayoutGroup, LayoutLayer,
  // ScreenGroup, ScreenFontStyle)? Lets view-dependent systems skip layout work.
  bool hasScreenNodes() const { return screenNodes_; }
  // Layer 0 plus every LayerSet.layers entry, in ordinal order.
  std::vector<const X3DNode *> layers() const {
    std::vector<const X3DNode *> out{nullptr};
    if (layerSet_)
      for (const auto &layer : read<NodeList>(*layerSet_, "layers", {}))
        if (layer && std::find(out.begin(), out.end(), layer.get()) == out.end())
          out.push_back(layer.get());
    return out;
  }

private:
  static bool isScreenNode(const X3DNode *n) {
    const auto type = n->nodeTypeName();
    return type == "LayoutGroup" || type == "LayoutLayer" || type == "ScreenGroup" ||
           type == "ScreenFontStyle";
  }

  void walk(const X3DNode *n, const X3DNode *layer, std::size_t depth,
            const ProtoPeersByPrimary &peers, const Scene::InlineScenes &inlines) {
    if (!n || depth >= kMaxNestingDepth) return;
    if (!layerOf_.emplace(n, layer).second) return;
    if (isScreenNode(n)) ++screenNodes_;
    forEachSceneChild(inlines, *n, [&](const x3d::core::FieldInfo &, const std::shared_ptr<X3DNode> &c) {
      walk(c.get(), layer, depth + 1, peers, inlines);
    });
    const auto placement = peers.find(n);
    if (placement != peers.end())
      for (const auto *peer : placement->second) walk(peer, layer, depth + 1, peers, inlines);
  }

  const X3DNode *layerSet_ = nullptr;
  bool layerZeroTree_ = false;
  std::size_t screenNodes_ = 0;
  std::unordered_map<const X3DNode *, const X3DNode *> layerOf_;
};

} // namespace x3d::runtime::layering

#endif // X3D_RUNTIME_LAYERING_HPP
