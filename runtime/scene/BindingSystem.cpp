#include "BindingSystem.hpp"

#include "CoreTypes.hpp"
#include "FieldRead.hpp"
#include "RenderedTextureScope.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <exception>
#include <memory>

namespace x3d::runtime {

using nodes::InterfaceId;
using nodes::X3DInterfaceRegistry;

void BindingStack::bind(X3DNode *node, const Emit &emit) {
  if (!stack_.empty() && stack_.back() == node) return; // already bound
  X3DNode *prev = top();
  remove(node);
  stack_.push_back(node);
  if (prev) emit(prev, false);
  emit(node, true);
}

void BindingStack::select(X3DNode *node, const Emit &emit) {
  X3DNode *previous = top();
  if (previous == node) return;
  if (previous) stack_.pop_back();
  remove(node);
  stack_.push_back(node);
  if (previous) emit(previous, false);
  emit(node, true);
}

void BindingStack::unbind(X3DNode *node, const Emit &emit) {
  if (stack_.empty()) return;
  if (stack_.back() == node) {
    stack_.pop_back();
    emit(node, false);
    if (X3DNode *nt = top()) emit(nt, true);
  } else {
    remove(node); // non-top removal: no bound transition
  }
}

void BindingStack::pushDefault(X3DNode *node, const Emit &emit) {
  stack_.push_back(node);
  emit(node, true);
}

void BindingStack::remove(X3DNode *node) {
  stack_.erase(std::remove(stack_.begin(), stack_.end(), node), stack_.end());
}

namespace {

// Write an output field directly via reflection (bypasses the event cascade).
template <typename T>
void setField(X3DNode *n, const char *name, T value) {
  for (const auto &f : n->fields())
    if (f.x3dName == name && f.set) { f.set(*n, std::any(T(value))); return; }
}
void setIsBound(X3DNode *n, bool bound) { setField(n, "isBound", SFBool(bound)); }
void setBindTime(X3DNode *n, double t)  { setField(n, "bindTime", SFTime(t)); }

} // namespace

BindingSystem::BindingSystem() = default;

BindingSystem::~BindingSystem() {
  if (!retireCallbacks()) std::terminate();
}

void BindingSystem::setLayerResolver(LayerOf layerOf, ActiveLayer active) {
  layerOf_ = std::move(layerOf);
  activeLayer_ = std::move(active);
}

void BindingSystem::setViewpointSelectionResolver(std::function<bool()> selection,
                                                 std::function<void(X3DNode *)> inactiveReselection) {
  viewpointSelection_ = std::move(selection);
  inactiveViewpointReselection_ = std::move(inactiveReselection);
}

const X3DNode *BindingSystem::activeLayer() const { return activeLayer_ ? activeLayer_() : nullptr; }

void BindingSystem::enrollScene(const Scene &scene, Poster poster, Clock clock,
                                TransitionSink sink, std::function<bool(const X3DNode *)> frozen,
                                X3DNode *initialViewpoint,
                                const std::vector<X3DNode *> *bindables) {
  poster_ = std::move(poster);
  clock_ = std::move(clock);
  sink_ = std::move(sink);
  frozen_ = std::move(frozen);
  std::unordered_set<const X3DNode *> seen;
  if (bindables && !initialViewpoint) {
    for (auto *node : *bindables)
      if (!frozen_ || !frozen_(node)) enroll(node);
  } else {
    for (const auto &root : scene.rootNodes)
      walk(root.get(), seen, scene.expandedInlineScenes);
    for (const auto &peer : scene.protoPeerNodes)
      walk(peer.get(), seen, scene.expandedInlineScenes);
  }

  initialFirst_.clear();
  if (scene.expandedInlineScenes.empty()) {
    for (const auto &[key, nodes] : enrolled_)
      if (!nodes.empty()) initialFirst_.emplace(key, nodes.front());
  } else {
    // §7.2.2: eagerly expanded Inline nodes are live bind targets, but
    // cannot occupy the initial stacks of the containing world.
    seen.clear();
    for (const auto &root : scene.rootNodes) findInitial(root.get(), scene, seen);
    std::unordered_set<const X3DNode *> placedPeers;
    for (const auto &placement : scene.protoPeerPlacements) {
      const auto peer = placement.peer.lock();
      if (!peer) continue;
      placedPeers.insert(peer.get());
      if (const auto primary = placement.primary.lock(); primary && seen.contains(primary.get()))
        findInitial(peer.get(), scene, seen);
    }
    for (const auto &peer : scene.protoPeerNodes)
      if (!placedPeers.contains(peer.get())) findInitial(peer.get(), scene, seen);
  }
  // §23.3.1: a URL-named Viewpoint is considered first during the read.
  if (initialViewpoint && seen.contains(initialViewpoint) && category(initialViewpoint) == "Viewpoint")
    initialFirst_[Key{layerOf(initialViewpoint), "Viewpoint"}] = initialViewpoint;
}

void BindingSystem::enrollAdditional(X3DNode *root) {
  std::unordered_set<const X3DNode *> seen;
  walk(root, seen);
}

void BindingSystem::bindDefaults() {
  const double t = clock_();
  BindingStack::Emit emit = [t](X3DNode *n, bool bound) {
    setIsBound(n, bound);
    setBindTime(n, t);
  };
  for (const auto &[key, first] : initialFirst_) {
    if (!stacks_[key].top()) {
      if (sink_ && key.second == "Viewpoint" && key.first == activeLayer())
        sink_(BindTransition::Push);
      stacks_[key].pushDefault(first, emit);
    }
  }
  // §23.3.1: a viewpoint's navigationInfo receives set_bind TRUE when the
  // viewpoint is bound. The read binds each layer's first viewpoint, so its
  // NavigationInfo is bound by the read as well, after the layer's first
  // NavigationInfo, before any event of the first timestamp.
  std::vector<X3DNode *> dedicated;
  for (const auto &[key, stack] : stacks_)
    if (key.second == "Viewpoint")
      if (X3DNode *nav = navigationInfoOf(stack.top())) dedicated.push_back(nav);
  for (X3DNode *nav : dedicated)
    stacks_[Key{layerOf(nav), "NavigationInfo"}].bind(nav, emit);
}

void BindingSystem::followNavigationInfo(X3DNode *vp, bool bound) {
  if (X3DNode *nav = navigationInfoOf(vp)) poster_(nav, "set_bind", std::any(SFBool(bound)));
}

X3DNode *BindingSystem::navigationInfoOf(const X3DNode *vp) {
  if (!vp) return nullptr;
  const auto *f = findField(*vp, "navigationInfo");
  if (!f) return nullptr;
  const FieldRef<std::shared_ptr<X3DNode>> node(*vp, *f);
  X3DNode *nav = node ? node->get() : nullptr;
  return nav && category(nav) == "NavigationInfo" ? nav : nullptr;
}

X3DNode *BindingSystem::bound(const std::string &category) const { return bound(category, activeLayer()); }

X3DNode *BindingSystem::bound(const std::string &category, const X3DNode *layer) const {
  auto it = stacks_.find(Key{layer, category});
  return it == stacks_.end() ? nullptr : it->second.top();
}

const std::vector<X3DNode *> &BindingSystem::enrolled(const std::string &category, const X3DNode *layer) const {
  static const std::vector<X3DNode *> kNone;
  auto it = enrolled_.find(Key{layer, category});
  return it == enrolled_.end() ? kNone : it->second;
}

void BindingSystem::removeNode(X3DNode *node) { removeNodes({node}); }

void BindingSystem::removeNodes(const std::unordered_set<const X3DNode *> &nodes,
                                const std::function<bool(X3DNode *)> &publishDeparture) {
  if (nodes.empty() || !poster_) return;
  const auto removed = [&](const X3DNode *node) { return nodes.contains(node); };
  for (const auto *node : nodes)
    if (auto *bindable = dynamic_cast<X3DBindableNode *>(const_cast<X3DNode *>(node)))
      bindable->setOnSet_bindHandler({});
  for (auto &[_, entries] : enrolled_) std::erase_if(entries, removed);
  std::erase_if(initialFirst_, [&](const auto &entry) { return removed(entry.second); });

  const BindingStack::Emit emit = [&](X3DNode *node, bool bound) {
    if (removed(node) && (!publishDeparture || !publishDeparture(node))) {
      setIsBound(node, false);
      setBindTime(node, clock_());
    } else {
      poster_(node, "isBound", std::any(SFBool(bound)));
      poster_(node, "bindTime", std::any(SFTime(clock_())));
    }
    if (auto *nav = navigationInfoOf(node); nav && !removed(nav))
      poster_(nav, "set_bind", std::any(SFBool(bound)));
  };
  for (auto &[key, stack] : stacks_) {
    stack.removeBuriedIf(removed);
    auto *top = stack.top();
    if (!top || !removed(top)) continue;
    if (sink_ && key.second == "Viewpoint" && key.first == activeLayer())
      sink_(viewpointPop(stack));
    stack.unbind(top, emit);
  }
}

std::string BindingSystem::category(X3DNode *n) {
  if (X3DInterfaceRegistry::nodeImplements(n, InterfaceId::X3DViewpointNode))
    return "Viewpoint";
  if (X3DInterfaceRegistry::nodeImplements(n, InterfaceId::X3DBackgroundNode))
    return "Background";
  return n->nodeTypeName();
}

const X3DNode *BindingSystem::layerOf(const X3DNode *n) const { return layerOf_ ? layerOf_(n) : nullptr; }

BindTransition BindingSystem::viewpointPop(const BindingStack &stack) {
  // §23.3.1 uses the jump fields at the time of unbinding. Capture them
  // before deletion or later events at the same timestamp change them.
  const auto preservesView = [](const X3DNode *node) {
    const auto *field = node ? findField(*node, "jump") : nullptr;
    if (!field) return false;
    const FieldRef<SFBool> jump(*node, *field);
    return jump && !*jump;
  };
  return preservesView(stack.top()) || preservesView(stack.belowTop())
      ? BindTransition::PopContinuous : BindTransition::Pop;
}

void BindingSystem::enroll(X3DNode *node) {
  auto *b = dynamic_cast<X3DBindableNode *>(node);
  if (!b) return;
  const std::string cat = category(node);
  auto &list = enrolled_[Key{layerOf(node), cat}];
  if (std::find(list.begin(), list.end(), node) == list.end()) list.push_back(node);
  b->setOnSet_bindHandler(callbacks_.guard([this, node, cat](const SFBool &v) {
    BindingStack::Emit emit = [this](X3DNode *t, bool bound) {
      // §23.3.1: bindTime fires on every isBound transition (bind and unbind).
      poster_(t, "isBound", std::any(SFBool(bound)));
      poster_(t, "bindTime", std::any(SFTime(clock_())));
      followNavigationInfo(t, bound);
    };
    // §35.2.3: a bindable binds within its own layer's stack. The layer is
    // resolved now, so a node moved between layers binds where it lives.
    const X3DNode *layer = layerOf(node);
    auto &stack = stacks_[Key{layer, cat}];
    const bool navigation = sink_ && cat == "Viewpoint" && layer == activeLayer();
    if (v) {
      if (cat == "Viewpoint" && viewpointSelection_ && viewpointSelection_()) {
        const bool reselect = stack.top() == node;
        if (navigation) sink_(reselect ? BindTransition::Reselect : BindTransition::Push);
        else if (reselect && inactiveViewpointReselection_) inactiveViewpointReselection_(node);
        stack.select(node, emit);
      } else {
        if (navigation && stack.top() != node) sink_(BindTransition::Push);
        stack.bind(node, emit);
      }
    } else {
      if (navigation && stack.top() == node) sink_(viewpointPop(stack));
      stack.unbind(node, emit);
    }
  }));
}

void BindingSystem::walk(X3DNode *n, std::unordered_set<const X3DNode *> &seen,
                         const Scene::InlineScenes &inlines) {
  // Binding state is per node. Keep the first depth-first encounter so
  // shared placements never change which Viewpoint is the default.
  if (!n || (frozen_ && frozen_(n)) || !seen.insert(n).second) return;
  enroll(n);
  forEachSceneChild(inlines, *n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &c) {
    // §18.4.7: a RenderedTexture's Viewpoint, Background, Fog and
    // NavigationInfo serve that texture's scene; they never bind.
    if (rendered::isSceneField(*n, f)) return;
    walk(c.get(), seen, inlines);
  });
}

void BindingSystem::findInitial(X3DNode *node, const Scene &scene,
                                std::unordered_set<const X3DNode *> &seen) {
  if (!node || scene.expandedInlines.contains(node) ||
      (frozen_ && frozen_(node)) || !seen.insert(node).second)
    return;
  if (dynamic_cast<X3DBindableNode *>(node))
    initialFirst_.try_emplace(Key{layerOf(node), category(node)}, node);
  forEachChildNode(*node, [&](const FieldInfo &field, const auto &child) {
    if (!rendered::isSceneField(*node, field)) findInitial(child.get(), scene, seen);
  });
}

} // namespace x3d::runtime
