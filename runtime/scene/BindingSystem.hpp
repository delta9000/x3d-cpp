// BindingSystem.hpp — owns one BindingStack per (layer, bindable category), enrols
// bindable nodes from a Scene, wires each node's set_bind handler to drive its
// layer's stack, and default-binds the first of each category in each layer
// (§35.2.3: every layer has its own binding stacks). Decoupled from
// X3DExecutionContext via a Poster (post an event), a Clock (current time) and a
// LayerOf / ActiveLayer pair of callbacks — so there is no include cycle with the
// context. Without those callbacks every node is in layer 0 (null). Context-owned,
// purely event-driven. namespace x3d::runtime.
#ifndef X3D_RUNTIME_BINDING_SYSTEM_HPP
#define X3D_RUNTIME_BINDING_SYSTEM_HPP

#include "CallbackLifetime.hpp"
#include "FieldRead.hpp"
#include "BindingStack.hpp"
#include "RenderedTextureScope.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "X3DScene.hpp"

#include <any>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {
using nodes::InterfaceId;
using nodes::RenderedTexture;
using nodes::X3DBindableNode;
using nodes::X3DInterfaceRegistry;
using nodes::X3DNode;

class BindingSystem {
public:
  BindingSystem() = default;
  // User-owned poster/clock/sink captures can run code from their destructors.
  // Revoke before either those captures or the binding maps start destruction.
  ~BindingSystem() { if (!retireCallbacks()) std::terminate(); }
  BindingSystem(const BindingSystem &) = delete;
  BindingSystem &operator=(const BindingSystem &) = delete;
  BindingSystem(BindingSystem &&) = delete;
  BindingSystem &operator=(BindingSystem &&) = delete;

  [[nodiscard]] bool retireCallbacks() noexcept { return callbacks_.retire(); }
  bool canRetireCallbacks() const noexcept { return callbacks_.canRetire(); }

  using Poster = std::function<void(X3DNode *, const std::string &, std::any)>;
  using Clock = std::function<double()>;
  using TransitionSink = std::function<void(BindTransition)>;
  // The layer a node belongs to (null = layer 0), and the navigation layer.
  using LayerOf = std::function<const X3DNode *(const X3DNode *)>;
  using ActiveLayer = std::function<const X3DNode *()>;
  using Key = std::pair<const X3DNode *, std::string>; // (layer, category)

  // Install the layer callbacks before enrollScene (the context does).
  void setLayerResolver(LayerOf layerOf, ActiveLayer active) {
    layerOf_ = std::move(layerOf);
    activeLayer_ = std::move(active);
  }
  void setViewpointSelectionResolver(std::function<bool()> selection,
                                     std::function<void(X3DNode *)> inactiveReselection) {
    viewpointSelection_ = std::move(selection);
    inactiveViewpointReselection_ = std::move(inactiveReselection);
  }
  const X3DNode *activeLayer() const { return activeLayer_ ? activeLayer_() : nullptr; }

  // Enrol every bindable node; wire its set_bind handler to post via `poster`.
  void enrollScene(const Scene &scene, Poster poster, Clock clock,
                   TransitionSink sink = {}, std::function<bool(const X3DNode *)> frozen = {},
                   X3DNode *initialViewpoint = nullptr,
                   const std::vector<X3DNode *> *bindables = nullptr) {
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

  // Dynamically loaded Inline content is enrolled without initial binding.
  void enrollAdditional(X3DNode *root) {
    std::unordered_set<const X3DNode *> seen;
    walk(root, seen);
  }

  // Bind the first enrolled node of each (layer, category) that has no current
  // top. Runs at build time (no active cascade) -> set isBound + bindTime directly
  // via reflection (§23.3.1 case 1: "during loading" bindTime must be emitted).
  // sendDefaults() sends the events once the behavior systems can receive them.
  void bindDefaults() {
    const double t = clock_();
    unsentDefaults_.clear();
    BindingStack::Emit emit = [this, t](X3DNode *n, bool bound) {
      setIsBound(n, bound);
      setBindTime(n, t);
      std::erase_if(unsentDefaults_, [n](const auto &entry) { return entry.first == n; });
      if (bound) unsentDefaults_.emplace_back(n, t);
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

  bool hasUnsentDefaults() const { return !unsentDefaults_.empty(); }

  // §7.2.2: each node the read bound sends isBound TRUE, unless an event has
  // moved it off the top of its stack since.
  void sendDefaults() {
    for (const auto &[node, time] : std::exchange(unsentDefaults_, {})) {
      if (bound(category(node), layerOf(node)) != node) continue;
      poster_(node, "isBound", std::any(SFBool(true)));
      poster_(node, "bindTime", std::any(SFTime(time)));
    }
  }

  // §23.3.1: a viewpoint's navigationInfo receives set_bind TRUE when the
  // viewpoint is bound and set_bind FALSE when it is unbound, in the same
  // timestamp. Every transition counts, so a viewpoint bound and unbound
  // within one timestamp passes both events on.
  void followNavigationInfo(X3DNode *vp, bool bound) {
    if (X3DNode *nav = navigationInfoOf(vp)) poster_(nav, "set_bind", std::any(SFBool(bound)));
  }

  // The NavigationInfo a viewpoint names in its navigationInfo field, if any.
  static X3DNode *navigationInfoOf(const X3DNode *vp) {
    if (!vp) return nullptr;
    const auto *f = findField(*vp, "navigationInfo");
    if (!f) return nullptr;
    const FieldRef<std::shared_ptr<X3DNode>> node(*vp, *f);
    X3DNode *nav = node ? node->get() : nullptr;
    return nav && category(nav) == "NavigationInfo" ? nav : nullptr;
  }

  // The bound node of `category` in the navigation (active) layer.
  X3DNode *bound(const std::string &category) const { return bound(category, activeLayer()); }
  // The bound node of `category` in `layer` (null = layer 0).
  X3DNode *bound(const std::string &category, const X3DNode *layer) const {
    auto it = stacks_.find(Key{layer, category});
    return it == stacks_.end() ? nullptr : it->second.top();
  }

  // Every enrolled node of `category` in `layer` (null = layer 0), in
  // document order.
  const std::vector<X3DNode *> &enrolled(const std::string &category, const X3DNode *layer) const {
    static const std::vector<X3DNode *> kNone;
    auto it = enrolled_.find(Key{layer, category});
    return it == enrolled_.end() ? kNone : it->second;
  }

  void removeNode(X3DNode *node) { removeNodes({node}); }

  // §7.2.2 r9 / §23.3.1 r9: a deleted bound node behaves as set_bind FALSE.
  // Publish while its outgoing ROUTEs are live during ordinary scene edits.
  // Other teardown paths may already have suspended the departing nodes.
  void removeNodes(const std::unordered_set<const X3DNode *> &nodes,
                   const std::function<bool(X3DNode *)> &publishDeparture = {}) {
    if (nodes.empty() || !poster_) return;
    const auto removed = [&](const X3DNode *node) { return nodes.contains(node); };
    for (const auto *node : nodes)
      if (auto *bindable = dynamic_cast<X3DBindableNode *>(const_cast<X3DNode *>(node)))
        bindable->setOnSet_bindHandler({});
    for (auto &[_, entries] : enrolled_) std::erase_if(entries, removed);
    std::erase_if(initialFirst_, [&](const auto &entry) { return removed(entry.second); });
    std::erase_if(unsentDefaults_, [&](const auto &entry) { return removed(entry.first); });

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

  // Category of a bindable node: viewpoint family / background family / own type.
  static std::string category(X3DNode *n) {
    if (X3DInterfaceRegistry::nodeImplements(n, InterfaceId::X3DViewpointNode))
      return "Viewpoint";
    if (X3DInterfaceRegistry::nodeImplements(n, InterfaceId::X3DBackgroundNode))
      return "Background";
    return n->nodeTypeName();
  }

private:
  // Write an output field directly via reflection (bypasses the event cascade).
  template <typename T>
  static void setField(X3DNode *n, const char *name, T value) {
    for (const auto &f : n->fields())
      if (f.x3dName == name && f.set) { f.set(*n, std::any(T(value))); return; }
  }
  static void setIsBound(X3DNode *n, bool bound) { setField(n, "isBound", SFBool(bound)); }
  static void setBindTime(X3DNode *n, double t)  { setField(n, "bindTime", SFTime(t)); }

  const X3DNode *layerOf(const X3DNode *n) const { return layerOf_ ? layerOf_(n) : nullptr; }

  static BindTransition viewpointPop(const BindingStack &stack) {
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

  void enroll(X3DNode *node) {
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

  void walk(X3DNode *n, std::unordered_set<const X3DNode *> &seen,
            const Scene::InlineScenes &inlines = {}) {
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

  void findInitial(X3DNode *node, const Scene &scene,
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

  CallbackLifetime callbacks_;
  Poster poster_;
  Clock clock_;
  TransitionSink sink_;
  std::function<bool(const X3DNode *)> frozen_;
  LayerOf layerOf_;
  ActiveLayer activeLayer_;
  std::function<bool()> viewpointSelection_;
  std::function<void(X3DNode *)> inactiveViewpointReselection_;
  std::map<Key, BindingStack> stacks_;
  std::map<Key, std::vector<X3DNode *>> enrolled_;
  std::map<Key, X3DNode *> initialFirst_;
  std::vector<std::pair<X3DNode *, double>> unsentDefaults_; // node, bindTime
};

} // namespace x3d::runtime
#endif // X3D_RUNTIME_BINDING_SYSTEM_HPP
