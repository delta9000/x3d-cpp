#include "Layering.hpp"

#include "RecursionLimits.hpp"

#include <algorithm>

namespace x3d::runtime::layering {

bool isLayerSet(const X3DNode *n) { return n && n->nodeTypeName() == "LayerSet"; }

const X3DNode *layerAt(const X3DNode *set, int ordinal) {
  if (!set || ordinal < 1) return nullptr;
  const auto layers = read<NodeList>(*set, "layers", {});
  if (static_cast<std::size_t>(ordinal) > layers.size()) return nullptr;
  return layers[static_cast<std::size_t>(ordinal - 1)].get();
}

int ordinalOf(const X3DNode *set, const X3DNode *layer) {
  if (!set || !layer) return 0;
  const auto layers = read<NodeList>(*set, "layers", {});
  for (std::size_t i = 0; i < layers.size(); ++i)
    if (layers[i].get() == layer) return static_cast<int>(i + 1);
  return 0;
}

const X3DNode *layerOfPath(const std::vector<const X3DNode *> &path) {
  if (path.size() < 2 || !isLayerSet(path[0])) return nullptr;
  return ordinalOf(path[0], path[1]) > 0 ? path[1] : nullptr;
}

bool listed(const X3DNode *set, const X3DNode *layer) {
  if (!set) return layer == nullptr;
  const auto order = read<std::vector<int>>(*set, "order", {0});
  if (!layer) return std::find(order.begin(), order.end(), 0) != order.end();
  const auto layers = read<NodeList>(*set, "layers", {});
  return std::any_of(order.begin(), order.end(), [&](int ordinal) {
    return ordinal > 0 && static_cast<std::size_t>(ordinal) <= layers.size() &&
           layers[ordinal - 1].get() == layer;
  });
}

bool rendered(const X3DNode *set, const X3DNode *layer) {
  return listed(set, layer) && (!layer || read<bool>(*layer, "visible", true));
}

bool pickable(const X3DNode *layer) {
  return !layer || read<bool>(*layer, "pickable", true);
}

const X3DNode *activeLayer(const X3DNode *set) {
  if (!set) return nullptr;
  return layerAt(set, read<int>(*set, "activeLayer", 0));
}

void LayerIndex::buildLayerZero(const std::vector<X3DNode *> &nodes) {
  layerZeroTree_ = true;
  layerSet_ = nullptr;
  screenNodes_ = 0;
  layerOf_.clear();
  layerOf_.reserve(nodes.size());
  for (const auto *node : nodes) addLayerZero(node);
}

void LayerIndex::reserveLayerZero(std::size_t count) { layerOf_.reserve(count); }

void LayerIndex::addLayerZero(const X3DNode *node) {
  if (layerOf_.emplace(node, nullptr).second && isScreenNode(node)) ++screenNodes_;
}

void LayerIndex::removeLayerZero(const X3DNode *node) {
  if (layerOf_.erase(node) && isScreenNode(node)) --screenNodes_;
}

const X3DNode *LayerIndex::layerOf(const X3DNode *n) const {
  auto it = layerOf_.find(n);
  return it == layerOf_.end() ? nullptr : it->second;
}

bool LayerIndex::contains(const X3DNode *n) const { return layerOf_.count(n) != 0; }

std::vector<const X3DNode *> LayerIndex::layers() const {
  std::vector<const X3DNode *> out{nullptr};
  if (layerSet_)
    for (const auto &layer : read<NodeList>(*layerSet_, "layers", {}))
      if (layer && std::find(out.begin(), out.end(), layer.get()) == out.end())
        out.push_back(layer.get());
  return out;
}

bool LayerIndex::isScreenNode(const X3DNode *n) {
  const auto type = n->nodeTypeName();
  return type == "LayoutGroup" || type == "LayoutLayer" || type == "ScreenGroup" ||
         type == "ScreenFontStyle";
}

void LayerIndex::walk(const X3DNode *n, const X3DNode *layer, std::size_t depth,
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

} // namespace x3d::runtime::layering
