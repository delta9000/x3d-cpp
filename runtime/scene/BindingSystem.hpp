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

#include "BindingStack.hpp"
#include "CallbackLifetime.hpp"
#include "X3DScene.hpp"

#include <any>
#include <functional>
#include <map>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::nodes { class X3DBindableNode; }

namespace x3d::runtime {
using nodes::X3DBindableNode;
using nodes::X3DNode;

class BindingSystem {
public:
  BindingSystem();
  // User-owned poster/clock/sink captures can run code from their destructors.
  // Revoke before either those captures or the binding maps start destruction.
  ~BindingSystem();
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
  void setLayerResolver(LayerOf layerOf, ActiveLayer active);
  void setViewpointSelectionResolver(std::function<bool()> selection,
                                     std::function<void(X3DNode *)> inactiveReselection);
  const X3DNode *activeLayer() const;

  // Enrol every bindable node; wire its set_bind handler to post via `poster`.
  void enrollScene(const Scene &scene, Poster poster, Clock clock,
                   TransitionSink sink = {}, std::function<bool(const X3DNode *)> frozen = {},
                   X3DNode *initialViewpoint = nullptr,
                   const std::vector<X3DNode *> *bindables = nullptr);

  // Dynamically loaded Inline content is enrolled without initial binding.
  void enrollAdditional(X3DNode *root);

  // Bind the first enrolled node of each (layer, category) that has no current
  // top. Runs at build time (no active cascade) -> set isBound + bindTime directly
  // via reflection (§23.3.1 case 1: "during loading" bindTime must be emitted).
  void bindDefaults();

  // §23.3.1: a viewpoint's navigationInfo receives set_bind TRUE when the
  // viewpoint is bound and set_bind FALSE when it is unbound, in the same
  // timestamp. Every transition counts, so a viewpoint bound and unbound
  // within one timestamp passes both events on.
  void followNavigationInfo(X3DNode *vp, bool bound);

  // The NavigationInfo a viewpoint names in its navigationInfo field, if any.
  static X3DNode *navigationInfoOf(const X3DNode *vp);

  // The bound node of `category` in the navigation (active) layer.
  X3DNode *bound(const std::string &category) const;
  // The bound node of `category` in `layer` (null = layer 0).
  X3DNode *bound(const std::string &category, const X3DNode *layer) const;

  // Every enrolled node of `category` in `layer` (null = layer 0), in
  // document order.
  const std::vector<X3DNode *> &enrolled(const std::string &category, const X3DNode *layer) const;

  void removeNode(X3DNode *node);

  // §7.2.2 r9 / §23.3.1 r9: a deleted bound node behaves as set_bind FALSE.
  // Publish while its outgoing ROUTEs are live during ordinary scene edits.
  // Other teardown paths may already have suspended the departing nodes.
  void removeNodes(const std::unordered_set<const X3DNode *> &nodes,
                   const std::function<bool(X3DNode *)> &publishDeparture = {});

  // Category of a bindable node: viewpoint family / background family / own type.
  static std::string category(X3DNode *n);

private:
  const X3DNode *layerOf(const X3DNode *n) const;

  static BindTransition viewpointPop(const BindingStack &stack);

  void enroll(X3DNode *node);

  void walk(X3DNode *n, std::unordered_set<const X3DNode *> &seen,
            const Scene::InlineScenes &inlines = {});

  void findInitial(X3DNode *node, const Scene &scene,
                   std::unordered_set<const X3DNode *> &seen);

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
};

} // namespace x3d::runtime
#endif // X3D_RUNTIME_BINDING_SYSTEM_HPP
