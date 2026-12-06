// X3DExecutionContext.hpp
// Ties together the route graph, the event cascade, the active-node registry,
// and a clock. This is the object a browser drives each frame: register routes
// and behaviors, then call tick(now) to advance time and run the resulting
// event cascade to quiescence.
#ifndef X3D_RUNTIME_EXECUTION_CONTEXT_HPP
#define X3D_RUNTIME_EXECUTION_CONTEXT_HPP

#include "BindingSystem.hpp"
#include "BoundsSystem.hpp"
#include "CycleBreaker.hpp"
#include "DirtyTracker.hpp"
#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "HeadPose.hpp"
#include "KeyState.hpp"
#include "NavigationMode.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "FieldValue.hpp"
#include "NodeIdentity.hpp"
#include "PickSystem.hpp"
#include "PointerState.hpp"
#include "RecursionLimits.hpp"
#include "ViewpointOffset.hpp"
#include "TransformSystem.hpp"
#include "UnitConversion.hpp"
#include "X3DEventCascade.hpp"
#include "X3DEventGraph.hpp"
#include "X3DFieldAddress.hpp"
#include "X3DSystem.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include "x3d/nodes/GeoViewpoint.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"
#include "x3d/nodes/LayerSet.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include "x3d/nodes/X3DNurbsControlCurveNode.hpp"
#include "x3d/nodes/NurbsTextureCoordinate.hpp"
#include "x3d/nodes/Contour2D.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint> // pickCalls_ diagnostic counter
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

/// Failed writes leave both the field and dirty tracker unchanged.
enum class FieldWriteResult {
  Ok,           ///< Written, and the dirty-tracker was updated.
  NullNode,     ///< `node` was null.
  DetachedNode, ///< Node was removed with an Inline subtree.
  /// No field of that x3dName in the static table or author-field store.
  UnknownField,
  /// Field is outputOnly or has no generated write thunk.
  NotWritable,
  TypeMismatch, ///< Wrong value type or unknown enum token.
  Filtered,     ///< An input filter rejected the value.
};

/// Human-readable form of a FieldWriteResult, for diagnostics and test failures.
/// Avoid toString: doctest stringifies via `toString(toString(x))`, so an
/// overload of that name in this namespace breaks any consumer that combines
/// `using namespace x3d::runtime` with doctest.
inline const char *fieldWriteResultName(FieldWriteResult r) {
  switch (r) {
  case FieldWriteResult::Ok:           return "Ok";
  case FieldWriteResult::NullNode:     return "NullNode";
  case FieldWriteResult::DetachedNode: return "DetachedNode";
  case FieldWriteResult::UnknownField: return "UnknownField";
  case FieldWriteResult::NotWritable:  return "NotWritable";
  case FieldWriteResult::TypeMismatch: return "TypeMismatch";
  case FieldWriteResult::Filtered:     return "Filtered";
  }
  return "?";
}

class Scene;
struct BridgeResult;
struct AnchorActivation;
struct InteractionOptions;
class NavigationSystem;

/**
 * @brief Runtime execution context: routes + cascade + active nodes + clock.
 * @details Owns the routing graph and a single long-lived cascade built over
 *          it. `postEvent` seeds an event; behaviors call it from `update` or
 *          from inputOnly handlers. `tick(now)` advances the clock, lets every
 *          active node emit its time-driven events, then runs the cascade —
 *          events posted while the cascade is draining (e.g. an interpolator's
 *          handler emitting value_changed) are processed in the same frame.
 */
/// One viewpoint of a layer, as X3DExecutionContext::viewpoints() lists it.
struct ViewpointDesc {
  NodeId id;                  ///< generation-checked identity
  const X3DNode *node = nullptr;
  std::string description;    ///< the authored description
  Mat4 worldPose;             ///< viewpoint->world, authored pose (no navigation offset)
  extract::CameraDesc camera; ///< the camera this viewpoint gives when bound
  bool bound = false;         ///< currently bound in its layer
};

class X3DExecutionContext {
public:
  X3DExecutionContext() { installFieldWriteObserver(); }
  /// Bind the scene field owner and resolve null to the built-in backend once.
  explicit X3DExecutionContext(std::shared_ptr<DynamicFieldStore> fields,
                               std::shared_ptr<const geo::GeoProjection> projection = {},
                               PickSystem::NurbsWeightMode weightMode = PickSystem::NurbsWeightMode::Premultiplied)
      : geoProjection_(projection ? std::move(projection) : geo::builtinProjectionOwner()),
        authorFields_(std::move(fields)), authorOwnerFixed_(true),
        cascade_(graph_, authorFields_), pick_(geoProjection_, weightMode) {
    installFieldWriteObserver();
  }

  /// Immutable backend selection shared by all runtime paths in this context.
  const geo::GeoProjection &geoProjection() const { return *geoProjection_; }
  PickSystem::NurbsWeightMode nurbsWeightMode() const { return pick_.nurbsWeightMode(); }

  /// A standalone context owns fresh fields. Access fixes that owner; a parsed
  /// Scene should be supplied at construction, or bound before first access.
  DynamicFieldStore &authorFields() const {
    authorOwnerFixed_ = true;
    return *authorFields_;
  }

  /// First scene build may bind an untouched default context. Later builds must
  /// use that same owner; silently replacing live author state is forbidden.
  void bindSceneAuthorFields(const Scene &scene) {
    if (!scene.authorFields) throw std::invalid_argument("null Scene author-field owner");
    if (authorFields_ == scene.authorFields) { authorOwnerFixed_ = true; return; }
    if (authorOwnerFixed_ || authorFields_->entryCount() != 0 ||
        tickGeneration_ != 0 || !cascade_.pending_.empty())
      throw std::logic_error("execution context already has another author-field owner");
    authorFields_ = scene.authorFields;
    cascade_.bindAuthorFields(authorFields_);
    authorOwnerFixed_ = true;
  }
  // The cascade, scene bindings and handlers refer to this exact address.
  X3DExecutionContext(const X3DExecutionContext &) = delete;
  X3DExecutionContext &operator=(const X3DExecutionContext &) = delete;
  X3DExecutionContext(X3DExecutionContext &&) = delete;
  X3DExecutionContext &operator=(X3DExecutionContext &&) = delete;
  ~X3DExecutionContext() { if (!retireCallbacks()) std::terminate(); }

  /// Terminal callback revocation for this activation. Idempotent; returns
  /// false without retiring anything while tick/process/writeField or one of
  /// our node callbacks is on the stack. The host must defer teardown until it
  /// returns. All access is serial; concurrent destruction is not supported.
  /// Retire before destroying context-owned state, including on constructor
  /// unwinding. Node storage may survive; its retired runtime inputs are inert.
  [[nodiscard]] bool retireCallbacks() noexcept {
    if (!callbacks_.canRetire() || !bindings_.canRetireCallbacks()) return false;
    {
      auto invocation = callbacks_.enter();
      flushDetachedNodes();
      for (const auto &shutdown : scriptShutdown_) shutdown();
      scriptShutdown_.clear();
    }
    (void)callbacks_.retire();
    (void)bindings_.retireCallbacks();
    return true;
  }

  auto callbackLease() const {
    return callbacks_.guardOr([] { return true; }, false);
  }

  /// Runtime-owned node handlers are valid only while both their activation
  /// and their behavior system live. Weak guards cover partial attachment
  /// failure before addSystem(), without retaining nodes or either owner.
  template <class F> auto guardCallback(System &owner, F callback) const {
    return callbacks_.guard(owner.callbacks_.guard(std::move(callback)));
  }

  template <class F> auto guardInputFilter(System &owner, F filter) const {
    return callbacks_.guardOr(owner.callbacks_.guardOr(std::move(filter), true), true);
  }

  /** @brief Register a ROUTE from a source field endpoint to a sink endpoint.
   */
  void addRoute(const FieldAddress &from, const FieldAddress &to) {
    if (cascade_.removed_.count(from.node) || cascade_.removed_.count(to.node)) return;
    graph_.addRoute(canonical(from), canonical(to));
  }

  /** @brief Remove a ROUTE (dynamic SAI deleteRoute, §4.3.7). No-op if absent.
   */
  void removeRoute(const FieldAddress &from, const FieldAddress &to) {
    graph_.removeRoute(canonical(from), canonical(to));
  }

  /**
   * @brief Bridge a parsed Scene's DEF-named ROUTEs onto this context.
   * @details Thin wrapper over `buildRoutes(scene, *this)` so a browser can
   *          drive a loaded document in one call. Defined inline in
   *          X3DSceneBridge.hpp (which owns the resolution + validation logic);
   *          include that header to use this method.
   * @return The bridge result (routes added + any rejected with reasons).
   */
  BridgeResult buildFrom(Scene &scene);

  /// Build the scene-graph layer for a parsed Scene: index the Transform
  /// hierarchy and route the cascade's field deliveries into the dirty tracker.
  void buildSceneGraph(Scene &scene) {
    bindSceneAuthorFields(scene);
    normalizeRuntimeUnits(scene);
    cascade_.removed_.clear();
    // Sanitize first: sever any containment cycle (a node that is its own
    // ancestor, e.g. from a malformed <X DEF='a' USE='a'/>) so the recursive
    // walkers below (transform/bounds/binding/pick + later extract) traverse a
    // DAG and cannot stack-overflow. No-op on well-formed scenes. See CycleBreaker.
    breakContainmentCycles(scene);
    captureSceneNodes(scene);
    transforms_.buildIndex(scene);
    bounds_.buildBounds(scene, transforms_);
    layersValid_ = false;
    bindings_.setLayerResolver([this](const X3DNode *n) { return layerOf(n); },
                               [this] { return activeLayer(); });
    bindings_.enrollScene(scene,
        [this](X3DNode *n, const std::string &f, std::any v) { postEvent(n, f, std::move(v)); },
        [this] { return now(); },
        [this](BindTransition k) { lastVpTransition_ = k; });
    bindings_.bindDefaults();
    pick_.build(scene);
    vpWorldValid_ = false;
  }

  // Called after an Inline subtree is spliced into the live Scene.
  void refreshSceneTopology(Scene &scene) {
    bindSceneAuthorFields(scene);
    normalizeRuntimeUnits(scene);
    captureSceneNodes(scene);
    transforms_.buildIndex(scene);
    bounds_.buildBounds(scene, transforms_);
    layersValid_ = false;
    pick_.build(scene);
    vpWorldValid_ = false;
  }

  /// Make `node` a root of the running scene (SAI X3DScene.addRootNode). Its
  /// subtree attaches to every System and the topology indices rebuild. False
  /// for a null node or one that is already a root.
  bool addRootNode(Scene &scene, std::shared_ptr<X3DNode> node) {
    if (!node) return false;
    for (const auto &root : scene.rootNodes)
      if (root == node) return false;
    scene.rootNodes.push_back(std::move(node));
    rootNodesChanged(scene);
    return true;
  }

  /// Remove `node` from the running scene's roots (SAI
  /// X3DScene.removeRootNode). Nodes no longer reachable leave the scene as a
  /// removeChildren would make them (§4.4.3: removal is not deletion). False
  /// when `node` is not a root.
  bool removeRootNode(Scene &scene, const X3DNode *node) {
    const auto it = std::find_if(scene.rootNodes.begin(), scene.rootNodes.end(),
                                 [&](const auto &root) { return root.get() == node; });
    if (!node || it == scene.rootNodes.end()) return false;
    scene.rootNodes.erase(it);
    rootNodesChanged(scene);
    return true;
  }

  void attachNewSubtree(X3DNode *root) {
    std::unordered_set<const X3DNode *> seen;
    collectSubtreeNodes(root, seen);
    for (const auto *n : seen) attachNode(const_cast<X3DNode *>(n));
  }

  void collectSubtreeNodes(const X3DNode *root,
                           std::unordered_set<const X3DNode *> &nodes,
                           std::size_t depth = 0) const {
    if (!root || depth >= kMaxNestingDepth || !nodes.insert(root).second) return;
    forEachChildNode(*root, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
      collectSubtreeNodes(child.get(), nodes, depth + 1);
    });
    for (const auto &field : authorFields_->authorFields(*root)) {
      if (!field.get) continue;
      if (field.type == X3DFieldType::SFNode) {
        const auto value = field.get(*root);
        if (const auto *child = std::any_cast<SFNode>(&value))
          collectSubtreeNodes(child->get(), nodes, depth + 1);
      } else if (field.type == X3DFieldType::MFNode) {
        const auto value = field.get(*root);
        if (const auto *children = std::any_cast<MFNode>(&value))
          for (const auto &child : *children)
            collectSubtreeNodes(child.get(), nodes, depth + 1);
      }
    }
  }

  /// Detach nodes from every index. `eraseAuthorFields` (the default) is for
  /// nodes that are going away and drops their ROUTEs. Without it the nodes
  /// only left the scene graph: a node whose owner is known keeps its ROUTEs
  /// until it is destroyed, so reinserting it reconnects them (§4.4.3: removal
  /// is not deletion).
  void detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                   bool eraseAuthorFields = true) {
    std::unordered_set<const X3DNode *> unrouted;
    for (const X3DNode *n : nodes)
      if (eraseAuthorFields || !parkedRoutes_.count(n)) {
        unrouted.insert(n);
        parkedRoutes_.erase(n);
      }
    graph_.removeNodes(unrouted);
    cascade_.removeNodes(nodes);
    dirty_.removeNodes(nodes);
    pendingDirty_.removeNodes(nodes);
    for (const X3DNode *n : nodes) {
      auto *node = const_cast<X3DNode *>(n);
      for (const auto &s : systems_) s->detach(node, *this);
      if (!detachListeners_->empty()) {
        const auto listeners = detachListeners_;
        for (const auto &l : *listeners) l.fn(n);
      }
      // Per-node listeners capture `node` by raw pointer; they must not outlive
      // it. detachNodes is the last gate before the caller drops the node's
      // shared_ptr (e.g. InlineRuntimeSystem tile retirement).
      removeFieldWriteListeners(n);
      identity_.release(n);
      bindings_.removeNode(node);
      if (eraseAuthorFields) authorFields_->erase(*node);
      sceneNodes_.erase(n);
      pendingDetach_.erase(n);
      offsets_.erase(node);
    }
    cascade_.removeNodes(nodes); // discard unbind events addressed to removed nodes
  }

  // Structural field writes advance this automatically. Call explicitly after
  // direct root/PROTO-route edits that bypass writeField and cascade delivery.
  void markSceneTopologyChanged() { ++sceneTopologyRevision_; }
  std::uint64_t sceneTopologyRevision() const { return sceneTopologyRevision_; }

  void clearRoutes() { graph_.clear(); }

  /**
   * @brief Register a behavior System (event-driven or time-driven).
   * @details The System is retained; call `attach(node, *this)` on it for each
   *          node it should service (event-driven systems wire their handler
   *          there). Each `tick` calls every registered system's `update`.
   */
  void addSystem(std::shared_ptr<System> system) {
    systems_.push_back(std::move(system));
  }

  template <class T> T *findSystem() const {
    for (const auto &system : systems_)
      if (auto *match = dynamic_cast<T *>(system.get())) return match;
    return nullptr;
  }

  /**
   * @brief Register a post-cascade hook run after the per-tick cascade drains.
   * @details ISO 19775-1 §29.2.4 requires a Script's eventsProcessed() to run
   *          after the batch of received events has drained — i.e. after the
   *          cascade, not in the pre-cascade System pass. The ScriptSystem
   *          installs its eventsProcessed phase here; it is invoked each tick
   *          after `cascade_.process()` and may post + drain further events.
   *          Hooks run in registration order. (Generic so the context need not
   *          depend on ScriptSystem's type.)
   */
  void addPostCascadeHook(std::function<void(X3DExecutionContext &)> hook) {
    postCascade_.push_back(std::move(hook));
  }

  /**
   * @brief Convenience: register a ScriptSystem as the first System (so its
   *        prepareEvents/update runs before other sensors and the cascade) and
   *        wire its post-cascade eventsProcessed phase.
   * @details `sys` must expose `update(now, ctx)` (prepareEvents phase) and
   *          `runEventsProcessed(ctx)` (post-cascade phase), and `shutdown()`
   *          (ISO/IEC 19775-1 §29.2.3). Templated so this
   *          header stays free of a ScriptSystem include (avoids the cycle:
   *          ScriptSystem includes this header).
   */
  template <class ScriptSystemT>
  void addScriptSystem(std::shared_ptr<ScriptSystemT> sys) {
    systems_.insert(systems_.begin(), sys);  // first: prepareEvents before routes
    scriptShutdown_.push_back([sys] { sys->shutdown(); });
    addPostCascadeHook(
        [sys](X3DExecutionContext &ctx) { sys->runEventsProcessed(ctx); });
    // §29.2: an event reaching a Script's inputOnly author field (a ROUTE, or
    // any direct post) runs its handler -- no embedder polling needed.
    cascade_.addAuthorInputListener(
        [this, sys](const FieldAddress &addr, const FieldInfo &info,
                    const std::any &value) {
          sys->onAuthorInput(addr.node, info, value, *this);
        });
  }

  /// Queue an external input or legacy seed. `Ok` reports queue admission.
  /// Generated enum token strings are checked here. Input filters run later,
  /// when the cascade delivers the occurrence.
  FieldWriteResult postEvent(X3DNode *node, const std::string &field, std::any value) {
    if (!node) return FieldWriteResult::NullNode;
    if (cascade_.removed_.count(node)) return FieldWriteResult::DetachedNode;
    return cascade_.postEvent(node, field, std::move(value))
        ? FieldWriteResult::Ok : FieldWriteResult::TypeMismatch;
  }

  /// The declared type of `field` on `node` (aliases resolved, author fields
  /// included), or nothing when the node has no such field.
  std::optional<X3DFieldType> fieldType(const X3DNode *node, const std::string &field) const {
    if (!node) return std::nullopt;
    const std::string canonical = resolveFieldAlias(node, *authorFields_, field);
    const auto info = findEffectiveField(*node, *authorFields_, [&](const FieldInfo &f) {
      return f.x3dName == canonical || f.x3dName == field;
    });
    if (info) return info->type;
    return std::nullopt;
  }

  /// postEvent with a typed value. A value whose type() differs from the
  /// field's declared type (an SFDouble for an SFTime field) is TypeMismatch.
  FieldWriteResult postEvent(X3DNode *node, const std::string &field, const FieldValue &value) {
    if (auto declared = fieldType(node, field); declared && *declared != value.type())
      return FieldWriteResult::TypeMismatch;
    return postEvent(node, field, value.toAny());
  }

  /// writeField with a typed value, checked against the declared type as
  /// postEvent(FieldValue) is.
  [[nodiscard]] FieldWriteResult writeField(X3DNode *node, const std::string &field,
                                            const FieldValue &value) {
    if (auto declared = fieldType(node, field); declared && *declared != value.type())
      return FieldWriteResult::TypeMismatch;
    return writeField(node, field, value.toAny());
  }

  /// Queue an outputOnly production for first-admitted, per-timestamp delivery.
  /// Producers must not call a node emitter/setter before this: the cascade
  /// owns admission and storage mutation together. Legacy postEvent producers
  /// are unchanged and are outside this scoped generated-output guarantee.
  void postOutputEvent(X3DNode *node, const std::string &field, std::any value) {
    if (cascade_.removed_.count(node)) return;
    cascade_.postOutputEvent(node, field, std::move(value));
  }

  void addInputFilter(std::function<bool(const FieldAddress &, const std::any &)> filter) {
    cascade_.addInputFilter(std::move(filter));
  }

  /// Observe every admitted cascade delivery in order (EventCascade::addDeliveryTap).
  void addDeliveryTap(EventCascade::DeliveryTap tap) {
    cascade_.addDeliveryTap(std::move(tap));
  }

  /**
   * Write through reflection and classify dirty state as cascade delivery does.
   * Apply storage and listener notifications immediately. Render extraction
   * publishes a between-tick write after the next tick settles derived state.
   * A failed write changes neither storage nor dirty state.
   */
  [[nodiscard]] FieldWriteResult writeField(X3DNode *node,
                                            const std::string &field,
                                            std::any value) {
    auto invocation = callbacks_.enter();
    if (!node) return FieldWriteResult::NullNode;
    if (cascade_.removed_.count(node)) return FieldWriteResult::DetachedNode;
    FieldAddress address{node, field};
    const auto *info = findField(*node, field);
    FieldTable authorFields;
    if (!info) {
      authorFields = authorFields_->authorFields(*node);
      const auto named = [&](const FieldInfo &candidate) { return candidate.x3dName == field; };
      if (std::none_of(authorFields.begin(), authorFields.end(), named)) {
        address.field = resolveFieldAlias(node, field);
        info = findField(*node, address.field);
      }
    }
    if (info) {
      if (info->access == AccessType::OutputOnly || !info->set)
        return FieldWriteResult::NotWritable;
      if (!cascade_.acceptsInput(address, value)) return FieldWriteResult::Filtered;
      std::any retained = info->get && info->isNode() ? info->get(*node) : std::any{};
      // add/remove MFNode inputs edit the stored list; retain what they drop.
      if (info->access == AccessType::InputOnly && info->type == X3DFieldType::MFNode)
        retained = cascade_.editNodeList(address, value, false);
      if (const auto *tokens = std::any_cast<std::string>(&value); info->isEnum() && tokens) {
        if (!EventCascade::acceptsEnumString(*node, *info, *tokens))
          return FieldWriteResult::TypeMismatch;
        info->setEnumString(*node, *tokens);
      } else {
        try {
          info->set(*node, value);
        } catch (const std::bad_any_cast &) {
          // The generated setter casts before changing storage.
          return FieldWriteResult::TypeMismatch;
        }
      }
      onFieldWritten(address, std::move(retained), value);
      // As a routed delivery does: set_spine replaces spine, and so on.
      if (!(info->isEnum() && std::any_cast<std::string>(&value)))
        cascade_.replaceInitialValue(address, *info, value);
      return FieldWriteResult::Ok;
    }
    address.field = resolveFieldAlias(authorFields, field);
    for (const auto &authored : authorFields) {
      if (authored.x3dName != address.field) continue;
      if (authored.access == AccessType::OutputOnly) return FieldWriteResult::NotWritable;
      if (!cascade_.acceptsInput(address, value)) return FieldWriteResult::Filtered;
      if (!anyMatchesFieldType(value, authored.type)) return FieldWriteResult::TypeMismatch;
      std::any retained = authored.get && authored.isNode() ? authored.get(*node) : std::any{};
      authorFields_->setValue(*node, address.field, value);
      onFieldWritten(address, std::move(retained), value);
      return FieldWriteResult::Ok;
    }
    return FieldWriteResult::UnknownField;
  }

  /**
   * @brief Advance to time `now`: update active nodes, then drain the cascade.
   * @details ISO 19775-1 §4.4.8.3 steps 2–3 (evaluate
   *          systems/sensors → drain the routed cascade) repeat until a pass
   *          produces no new events, before post-processing. This lets a
   *          sensor→route→sensor chain resolve within one tick even when the
   *          downstream sensor is ordered earlier in `systems_` (it would
   *          otherwise read the stale value and lag a frame). The whole loop is
   *          one timestamp: the per-field cap persists across the passes
   *          (each drain continues the timestamp via `process(false)`), so
   *          generated outputOnly fields using postOutputEvent emit once. The
   *          reached-field bookkeeping is monotone and bounded by the finite
   *          set of fields; repeated inputOnly occurrences still deliver. Legacy
   *          seed producers are not covered by the generated-output cap.
   */
  struct TickTimings {
    double systemsAndCascadeMs = 0;
    double postCascadeMs = 0;
    double transformsMs = 0;
    double boundsMs = 0;
  };

  void tick(double now) { tick(now, nullptr); }

  using RetainedInput = EventCascade::RetainedInput;
  using IngressOutcome = EventCascade::IngressOutcome;
  /// Retained candidates become visible together, before systems. The whole
  /// batch is checked first (EventCascade::checkRetained); a failing input
  /// throws invalid_argument before anything is stored or the tick advances.
  /// Queued input occurrences and ROUTEs share this tick's timestamp guards.
  /// A failure after the check can leave partial native effects; no rollback
  /// is promised.
  void tick(double now, const std::vector<RetainedInput> &ingress) {
    tick(now, nullptr, ingress);
  }

  /// Optional phase timings for host profiling; no clock reads when null.
  void tick(double now, TickTimings *timings) { tick(now, timings, {}); }

  void tick(double now, TickTimings *timings,
            const std::vector<RetainedInput> &ingress) {
    tick(now, timings, ingress, nullptr);
  }

  /// As above; `outcomes`, when not null, receives one IngressOutcome per
  /// ingress input in batch order (Applied or Filtered by an input filter).
  void tick(double now, TickTimings *timings,
            const std::vector<RetainedInput> &ingress,
            std::vector<IngressOutcome> *outcomes) {
    if (outcomes) outcomes->clear();
    // Check before the re-entrancy guard and the tick counter: a rejected
    // batch is not an advance.
    for (std::size_t i = 0; i < ingress.size(); ++i)
      if (auto why = EventCascade::checkRetained(ingress[i]); !why.empty())
        throw std::invalid_argument("retained ingress input " + std::to_string(i) + ": " + why);
    auto invocation = callbacks_.enter();
    // Guard against re-entrant tick() (e.g. a System calling tick() from
    // update()).  A recursive tick would clobber the outer tick's timestamp
    // state (now_, dirty_, produced_/fired_ guards) and consume pending
    // events belonging to the outer tick.  Silent no-op is the safest
    // recovery — callers that need nested evaluation should use process().
    if (ticking_) return;
    struct Guard {
      bool &ref;
      Guard(bool &r) : ref(r) { ref = true; }
      ~Guard() { ref = false; }
    } guard{ticking_};

    // Count completed advances independently of simulation time, which may repeat.
    // Increment after the re-entrancy guard so a nested no-op creates no advance.
    ++tickGeneration_;

    using Clock = std::chrono::steady_clock;
    auto phaseStart = timings ? Clock::now() : Clock::time_point{};
    if (timings) *timings = {};
    const auto finishPhase = [&](double TickTimings::*phase) {
      if (!timings) return;
      const auto end = Clock::now();
      timings->*phase = std::chrono::duration<double, std::milli>(end - phaseStart).count();
      phaseStart = end;
    };
    now_ = now;
    purgeParkedRoutes();                  // destroyed removed nodes lose ROUTEs
    pointerConsumedBySensor_ = false;     // reset per-tick arbitration flag
    dirty_.clear();                       // drop last tick's changed-set
    std::swap(dirty_, pendingDirty_);     // carry marks from between ticks
    cascade_.beginTimestamp();            // open the tick's single timestamp
    for (const auto &s : systems_) s->beginTick(now, *this);
    if (!ingress.empty()) {
      auto staged = cascade_.stageRetained(ingress);
      if (outcomes) *outcomes = std::move(staged);
      cascade_.process(/*freshTimestamp=*/false);
      flushDetachedNodes();
    }
    // §4.4.8.3 re-evaluate systems + drain until quiescence.
    std::size_t productions;
    do {
      for (const auto &s : systems_) {
        s->update(now, *this);
      }
      productions = cascade_.process(/*freshTimestamp=*/false);
      flushDetachedNodes();
    } while (productions != 0);
    finishPhase(&TickTimings::systemsAndCascadeMs);
    // §29.2.4: Script eventsProcessed() runs after the batch drains. Each hook
    // may post + drain further events (it calls process() internally).
    for (const auto &hook : postCascade_) {
      hook(*this);
      flushDetachedNodes();
    }
    finishPhase(&TickTimings::postCascadeMs);
    transforms_.propagate(dirty_);        // dirtied locals -> world transforms
    finishPhase(&TickTimings::transformsMs);
    bounds_.propagate(dirty_, transforms_); // dirtied geometry -> bounds
    finishPhase(&TickTimings::boundsMs);
  }

  /** @brief Drain pending events without advancing the clock.
   * Standalone outermost calls begin a fresh cascade. Calls inside tick (including
   * Script post-cascade hooks), or nested inside another drain, share its guards.
   */
  void process() {
    auto invocation = callbacks_.enter();
    cascade_.process(/*freshTimestamp=*/!ticking_);
    if (!ticking_) flushDetachedNodes();
  }

  double now() const { return now_; }

  /** @brief Monotonic count of completed tick() advances.
   *
   * The identity of "which tick are we on", decoupled from the simulation clock.
   * Starts at 0 (no tick has run) and increments once per non-re-entrant tick(),
   * never decreasing and never repeating — so it stays a valid tick identity for
   * a paused, fixed-timestep, or replayed clock, where now() repeats.
   */
  std::uint64_t tickGeneration() const { return tickGeneration_; }
  /// True while tick() runs (systems, cascade drains, post-cascade hooks).
  bool ticking() const { return ticking_; }
  /// No guarded native call is in flight, and callbacks have not retired.
  /// This is an owner-thread lifecycle check, not a concurrency lock.
  bool callbacksIdle() const {
    return callbacks_.canRetire() && !callbacks_.retired();
  }

  const EventGraph &graph() const { return graph_; }

  /// Pull surface (read after tick): the per-node dirty set for this tick.
  const DirtyTracker &dirtyTracker() const { return dirty_; }
  /// The live scene has writes whose derived state awaits a tick.
  bool hasPendingFieldChanges() const { return !pendingDirty_.changedNodes().empty(); }
  /// View-dependent selection (an LOD level computed from the camera) is not a
  /// settable field, so it bypasses classifyDirty; this marks the subtree for
  /// the next delta() re-walk.
  void markActiveChildChanged(X3DNode *n) {
    if (n) dirty_.markDirty(n, DirtyActiveChild);
  }
  /// Pull surface: first-path world transform of a node; a non-Transform node
  /// inherits its nearest Transform ancestor (identity if unknown).
  Mat4 worldTransform(const X3DNode *n) const {
    return transforms_.worldTransform(n);
  }
  /// Pull surface: world transform of any node — Transform nodes get their own
  /// world; non-Transform nodes inherit their nearest ancestor Transform's
  /// world. Identity if unindexed or no Transform ancestor. Required when the
  /// target is reachable via both a non-Transform reference (e.g. targetObject,
  /// use field) and a Transform ancestor (e.g. children); the scene-graph walk
  /// from roots can find the wrong path, so we walk up via the parent index.
  Mat4 worldTransformAny(const X3DNode *n) const {
    return transforms_.worldTransformAny(n);
  }
  /// Pull surface: world transform of a Transform node through one parent edge
  /// (a DEF/USE node under two parents has a world per parent; computed live).
  Mat4 worldTransformUnder(const X3DNode *parent, const X3DNode *n) const {
    return transforms_.worldTransformUnder(parent, n);
  }
  /// Pull surface: monotonic TransformSystem revision — bumps whenever any world
  /// matrix or the transform index changes (a no-op tick leaves it unchanged).
  /// A cheap cache key for transform-derived consumer state (e.g. a pick index).
  std::uint64_t transformRevision() const { return transforms_.revision(); }
  /// Bumped only when the transform hierarchy changes, not when a matrix does.
  std::uint64_t transformStructureRevision() const { return transforms_.structureRevision(); }
  /// Pull surface: scene root nodes captured at buildSceneGraph — the walk roots
  /// for view-dependent active-path reachability.
  const std::vector<const X3DNode *> &sceneRoots() const {
    return transforms_.sceneRoots();
  }
  /// Pull surface: local-frame AABB of a node (empty if unknown).
  Aabb localBounds(const X3DNode *n) const { return bounds_.localBounds(n); }
  /// Pull surface: world-space AABB (= local bounds x composed ancestor
  /// transforms). Uses TransformSystem::worldTransformAny (walk up via parent
  /// index) rather than PickSystem::worldOf (walk down from roots) so a
  /// non-Transform target reachable via a non-Transform reference (e.g.
  /// TransformSensor.targetObject) still resolves through its Transform
  /// ancestor — the latter would pick whichever root-path finds it first.
  /// O(1) per call; fine for `LOOKAT`/sensors.
  Aabb worldBounds(const X3DNode *n) const {
    return bounds_.localBounds(n).transformed(transforms_.worldTransformAny(n));
  }

  /// §35 layers. Every node belongs to one layer: a LayerSet.layers entry, or
  /// layer 0 (null) for everything outside them. The index is rebuilt lazily
  /// after a topology change.
  const layering::LayerIndex &layerIndex() const {
    if (!layersValid_ || layersTopology_ != sceneTopologyRevision_) {
      std::vector<const X3DNode *> roots;
      for (const auto &weak : sceneRoots_)
        if (auto root = weak.lock()) roots.push_back(root.get());
      layers_.build(roots);
      layersTopology_ = sceneTopologyRevision_;
      layersValid_ = true;
    }
    return layers_;
  }
  /// The layer `n` belongs to (null = layer 0).
  const X3DNode *layerOf(const X3DNode *n) const { return layerIndex().layerOf(n); }
  /// The navigation layer selected by LayerSet.activeLayer (null = layer 0).
  /// Navigation, the host viewer pose and the unqualified bound*() queries use it.
  const X3DNode *activeLayer() const {
    return layering::activeLayer(layerIndex().layerSet());
  }

  /// Pull surface: the currently bound node per bindable category (null if
  /// none), in the navigation layer, or in `layer` (null = layer 0).
  X3DNode *boundBindable(const std::string &category) const { return bindings_.bound(category); }
  X3DNode *boundBindable(const std::string &category, const X3DNode *layer) const {
    return bindings_.bound(category, layer);
  }
  X3DNode *boundViewpoint() const { return bindings_.bound("Viewpoint"); }
  X3DNode *boundViewpoint(const X3DNode *layer) const { return bindings_.bound("Viewpoint", layer); }
  // a deleted bound node behaves as set_bind `FALSE` (pop its stack).
  void removeBoundNode(X3DNode *node) { bindings_.removeNode(node); }
  X3DNode *boundNavigationInfo() const { return bindings_.bound("NavigationInfo"); }
  X3DNode *boundNavigationInfo(const X3DNode *layer) const {
    return bindings_.bound("NavigationInfo", layer);
  }
  X3DNode *boundBackground() const { return bindings_.bound("Background"); }
  X3DNode *boundBackground(const X3DNode *layer) const { return bindings_.bound("Background", layer); }
  X3DNode *boundFog() const { return bindings_.bound("Fog"); }
  X3DNode *boundFog(const X3DNode *layer) const { return bindings_.bound("Fog", layer); }

  // side-channel — kind of the latest viewpoint bind transition.
  BindTransition lastViewpointBindTransition() const { return lastVpTransition_; }
  void setLastViewpointBindTransition(BindTransition k) { lastVpTransition_ = k; }
  // Consumer → runtime pointer input (input seam, spec §4.1/§6).
  // Call these between ticks to feed the current pointer state; each
  // bumps PointerState::revision so PointingSensorSystem can skip ticks
  // where nothing changed (§20.4.4 — isOver events only on pointer motion).
  // The consumer is responsible for un-projecting the screen position to a
  // world-space ray; no projection/near/far parameters ever cross this seam.
  /// Set the current world-space bearing (ray origin + direction).
  void setPointer(const Ray &worldRay) { pointer_.setRay(worldRay); }

  /// §35 layered scenes: the pointer's world ray in each layer under the cursor,
  /// in render order (bottom first). Replaces the previous list; pass an empty
  /// list to go back to the single setPointer ray. See PointerState::layerRays.
  void setPointerLayerRays(std::vector<PointerState::LayerRay> rays) {
    pointer_.setLayerRays(std::move(rays));
  }

  /// Set the primary-button pressed state.
  void setPointerButton(bool down) { pointer_.setButtonDown(down); }

  /// Set whether the pointer is present (inside the view / active input region).
  void setPointerPresent(bool present) { pointer_.setPresent(present); }

  /// Set the normalized cursor position (x rightward, y upward, ~[0,1] across
  /// the view). This is the camera-independent signal NavigationSystem uses for
  /// `EXAMINE`/`FLY` drag — feed raw cursor pixels divided by the framebuffer size.
  void setPointerScreen(float x, float y) { pointer_.setScreen(x, y); }

  /// Set the held modifier keys (kModifierShift | kModifierCtrl | kModifierAlt,
  /// NavigationMode.hpp). EXPLORE navigation reads them; while it is the bound
  /// mode, Shift hands the pointer to navigation instead of pointing-device
  /// sensors and Anchors (§23.4.4).
  void setPointerModifiers(unsigned modifiers) { pointer_.setModifiers(modifiers); }

  /// True while EXPLORE is the active layer's navigation mode and Shift is
  /// held: the pointer belongs to navigation, not to sensors (§23.4.4).
  bool pointerReservedForNavigation() const {
    if (!(pointer_.modifiers & kModifierShift)) return false;
    return resolveNavigationMode(dynamic_cast<const x3d::nodes::NavigationInfo *>(
               boundNavigationInfo())) == NavigationMode::Explore;
  }

  /// Read-only access to the current pointer snapshot (for PointingSensorSystem).
  const PointerState &pointerState() const { return pointer_; }
  // Consumer keyboard input.
  // Call setKey between ticks to feed key press/release events; each call
  // bumps KeyState::revision so NavigationSystem can skip ticks where no
  // key activity occurred (mirrors the PointerState revision pattern).
  /// Record a key press (down=true) or release (down=false).
  void setKey(int code, bool down) { keys_.setKey(code, down); }

  // §21 Key Device Sensor input: discrete keystroke events for KeySensor /
  // StringSensor (richer than the nav `held` set — see KeyState::KeyEvent).
  /// Push a character key press/release (the produced UTF-8 character).
  void pushKeyCharacter(const std::string &c, bool down) { keys_.pushCharacter(c, down); }
  /// Push an action key press/release (§21 Table 21.2 value).
  void pushActionKey(int code, bool down) { keys_.pushActionKey(code, down); }
  /// Push a modifier key press/release (1=shift, 2=control, 3=alt).
  void pushModifierKey(int which, bool down) { keys_.pushModifierKey(which, down); }
  /// Push the OS string-terminate key (StringSensor finalText).
  void pushStringTerminator() { keys_.pushTerminator(); }
  /// Push the OS delete-preceding-character key (StringSensor deletion).
  void pushStringDeletion() { keys_.pushDeletion(); }
  /// Drop consumed key events (KeyDeviceSensorSystem calls this each tick).
  void clearKeyEvents() { keys_.clearEvents(); }

  /// Read-only access to the current keyboard snapshot (for NavigationSystem).
  const KeyState &keyState() const { return keys_; }

  // Nav-vs-sensor arbitration (§20.2.1): true while a pointing-device sensor
  // grab owns the pointer this tick. Reset at tick start; PointingSensorSystem
  // sets it; NavigationSystem honors it (skips pointer-drag). See ADR / the
  // reference-consumer interaction spec.
  bool pointerConsumedBySensor() const { return pointerConsumedBySensor_; }

  // --- Field-write listeners -------------------------------------------------

  /**
   * @brief One field write, as listeners see it.
   * @details `value` is the delivered value: the stored value for an
   *          inputOutput or outputOnly field (an enum field written by token
   *          carries the token string), the occurrence for an inputOnly field
   *          (for addChildren, the nodes added). It is valid only during the
   *          callback. `time` is the context's current time and `turn` its
   *          tickGeneration() when the write happened; a write between ticks
   *          carries the last tick's values.
   */
  struct FieldEvent {
    const FieldAddress &address; ///< Canonical (alias-resolved) address.
    X3DNode *node;
    std::string_view field;
    const std::any &value;
    double time;
    std::uint64_t turn;

    /// The static reflection entry, or null for an author (Script) field.
    const FieldInfo *info() const { resolve(); return info_; }
    X3DFieldType type() const { resolve(); return type_; }
    AccessType access() const { resolve(); return access_; }

    /// The delivered value as a FieldValue, or nothing if it does not hold the
    /// field's storage type.
    std::optional<FieldValue> fieldValue() const { return FieldValue::fromAny(type(), value); }

    /// A listener that needs only the address may take `const FieldAddress &`.
    operator const FieldAddress &() const { return address; }

    FieldEvent(const FieldAddress &a, const std::any &v, double t, std::uint64_t n,
               const DynamicFieldStore *author)
        : address(a), node(a.node), field(a.field), value(v), time(t), turn(n), author_(author) {}

  private:
    void resolve() const {
      if (resolved_) return;
      resolved_ = true;
      if (!node) return;
      if ((info_ = findField(*node, field))) {
        type_ = info_->type;
        access_ = info_->access;
        return;
      }
      if (author_)
        for (const auto &f : author_->authorFields(*node))
          if (f.x3dName == field) { type_ = f.type; access_ = f.access; return; }
    }
    const DynamicFieldStore *author_;
    mutable bool resolved_ = false;
    mutable const FieldInfo *info_ = nullptr;
    mutable X3DFieldType type_ = X3DFieldType::SFBool;
    mutable AccessType access_ = AccessType::InputOutput;
  };

  /// A registration token. 0 never names a listener.
  using ListenerId = std::uint64_t;
  using FieldListener = std::function<void(const FieldEvent &)>;

  /// Called after every field write (a cascade delivery, staged ingress or
  /// writeField), for a System whose node reacts to a write itself — e.g.
  /// §30.4.6 IntegerTrigger re-emitting triggerValue, §21.2 key-device focus.
  /// Writes an input filter dropped are not reported. The listener may post
  /// events; they join the current timestamp.
  ListenerId addFieldWriteListener(FieldListener l) {
    return addFieldWriteListener(nullptr, std::move(l));
  }
  /**
   * @brief Owner-tagged variant: the listener is removed when `owner` is
   *        detached (detachNodes), so it can never outlive the node it
   *        captures a raw pointer to. Use for per-node listeners.
   */
  ListenerId addFieldWriteListener(const X3DNode *owner, FieldListener l) {
    const ListenerId id = nextListenerId_++;
    writable(fieldWriteListeners_).push_back({id, owner, std::move(l)});
    listenerIndex_[id] = {ListenerKind::Global, owner};
    return id;
  }
  /// Called only for writes to `node` itself, and removed when `node` is
  /// detached. Dispatch looks the node up instead of offering the write to
  /// every listener, so a System that watches one field set per node (shaders
  /// per Appearance) costs nothing on unrelated writes.
  ListenerId addNodeFieldWriteListener(const X3DNode *node, FieldListener l) {
    const ListenerId id = nextListenerId_++;
    writable(nodeFieldWriteListeners_)[node].push_back({id, std::move(l)});
    listenerIndex_[id] = {ListenerKind::Node, node};
    return id;
  }
  /// Called once per delivery to one readable field (inputOutput or
  /// outputOnly, author fields included) of `node`, by any path: cascade
  /// delivery, ROUTE, staged ingress, writeField or a generated output. Field
  /// aliases resolve to the canonical name. Throws invalid_argument for a null
  /// node, an unknown field or one that cannot be read. Removed with
  /// removeListener or when `node` is detached.
  ListenerId observe(const X3DNode *node, std::string_view field, FieldListener l) {
    if (!node || !l) throw std::invalid_argument("observe needs a node and a callback");
    const std::string canonical = resolveFieldAlias(node, *authorFields_, std::string(field));
    bool found = false;
    for (const auto &info : effectiveFields(*node, *authorFields_)) {
      if (info.x3dName != canonical) continue;
      if ((info.access != AccessType::InputOutput && info.access != AccessType::OutputOnly) ||
          !info.get)
        throw std::invalid_argument("observe needs a readable field: " + canonical);
      found = true;
      break;
    }
    if (!found) throw std::invalid_argument("observe: unknown field " + canonical);
    const ListenerId id = nextListenerId_++;
    writable(fieldObservers_)[node].push_back({id, canonical, std::move(l)});
    listenerIndex_[id] = {ListenerKind::Field, node};
    return id;
  }
  /// Remove exactly one registration. Safe from inside any callback, its own
  /// included: a removed listener is not called again, even for a write
  /// already being dispatched. False if the id is unknown or already removed
  /// (including by its node's detach).
  bool removeListener(ListenerId id) {
    auto it = listenerIndex_.find(id);
    if (it == listenerIndex_.end()) return false;
    const auto [kind, node] = it->second;
    listenerIndex_.erase(it);
    ++listenerRemovals_;
    auto drop = [id](auto &v) {
      v.erase(std::remove_if(v.begin(), v.end(), [id](const auto &e) { return e.id == id; }), v.end());
    };
    switch (kind) {
    case ListenerKind::Global: drop(writable(fieldWriteListeners_)); break;
    case ListenerKind::Node: {
      auto &map = writable(nodeFieldWriteListeners_);
      if (auto f = map.find(node); f != map.end()) { drop(f->second); if (f->second.empty()) map.erase(f); }
      break;
    }
    case ListenerKind::Field: {
      auto &map = writable(fieldObservers_);
      if (auto f = map.find(node); f != map.end()) { drop(f->second); if (f->second.empty()) map.erase(f); }
      break;
    }
    case ListenerKind::Detach: drop(writable(detachListeners_)); break;
    }
    return true;
  }
  /// Remove every listener tagged with or scoped to `owner` (no-op if none).
  void removeFieldWriteListeners(const X3DNode *owner) {
    ++listenerRemovals_;
    auto owned = [owner](const GlobalListener &e) { return e.owner == owner; };
    if (owner && std::any_of(fieldWriteListeners_->begin(), fieldWriteListeners_->end(), owned)) {
      auto &list = writable(fieldWriteListeners_);
      for (const auto &e : list) if (e.owner == owner) listenerIndex_.erase(e.id);
      list.erase(std::remove_if(list.begin(), list.end(), owned), list.end());
    }
    if (auto f = nodeFieldWriteListeners_->find(owner); f != nodeFieldWriteListeners_->end()) {
      for (const auto &e : f->second) listenerIndex_.erase(e.id);
      writable(nodeFieldWriteListeners_).erase(owner);
    }
    if (auto f = fieldObservers_->find(owner); f != fieldObservers_->end()) {
      for (const auto &e : f->second) listenerIndex_.erase(e.id);
      writable(fieldObservers_).erase(owner);
    }
  }

  /// Called once for each node as detachNodes releases it, before its
  /// identity is released and its listeners removed. Remove with
  /// removeListener.
  using NodeDetachListener = std::function<void(const X3DNode *)>;
  ListenerId addNodeDetachListener(NodeDetachListener fn) {
    const ListenerId id = nextListenerId_++;
    writable(detachListeners_).push_back({id, std::move(fn)});
    listenerIndex_[id] = {ListenerKind::Detach, nullptr};
    return id;
  }

  // --- Node identity -----------------------------------------------------------

  /// The node's generation-checked identity, issued on first use. It stops
  /// resolving once the node is detached (see NodeIdentity). A node outside
  /// sceneNodes() gets the null identity.
  NodeId idOf(const X3DNode *node) {
    return node && sceneNodes_.count(node) ? identity_.idOf(node) : NodeId{};
  }
  /// As above for any node the caller holds, such as an expanded Inline's
  /// original node: the identity also stops resolving when the node is
  /// destroyed.
  NodeId idOf(const std::shared_ptr<X3DNode> &node) { return identity_.idOf(node); }
  /// The owning pointer for an identity issued from a shared_ptr, or null.
  std::shared_ptr<X3DNode> lockById(NodeId id) const { return identity_.lock(id); }
  /// The live node an identity names, or null after the node was detached.
  X3DNode *nodeById(NodeId id) const { return identity_.resolve(id); }
  /// Every node reachable from the scene roots and retained Inline content,
  /// as of the last scene-graph build or topology refresh.
  const std::unordered_set<const X3DNode *> &sceneNodes() const { return sceneNodes_; }

private:
  /// The endpoint with its field alias resolved over generated and author fields.
  FieldAddress canonical(const FieldAddress &a) const {
    return FieldAddress{a.node, resolveFieldAlias(a.node, *authorFields_, a.field)};
  }

  // Copy-on-write: a dispatch in progress holds a snapshot (a second
  // reference), and only then does a registration copy the list. Otherwise
  // it is changed in place, so registering n listeners costs O(n), not O(n^2).
  template <class T> static T &writable(std::shared_ptr<T> &p) {
    if (p.use_count() > 1) p = std::make_shared<T>(*p);
    return *p;
  }

  void installFieldWriteObserver() {
    cascade_.observer_ = [this](const FieldAddress &a, std::any retained, const std::any &value) {
      onFieldWritten(a, std::move(retained), value);
    };
  }

public:
  void setPointerConsumedBySensor(bool v) { pointerConsumedBySensor_ = v; }

  /// Accumulated world transform at `node` (product of ancestor Transform
  /// local matrices). Identity if not found. A pointing-device sensor has no
  /// transform of its own, so this is its parent-group frame — the coordinate
  /// system its hitPoint_changed/hitNormal_changed outputs are expressed in
  /// (§20.4.4). Delegates to PickSystem::worldOf.
  Mat4 worldOf(const X3DNode *node) const { return pick_.worldOf(node); }

  /// The first-path world frame of `node` (its own Transform included), with the
  /// §36 layout frames above it formed for its layer's camera. Equals worldOf()
  /// in a scene without screen-relative nodes.
  Mat4 frameOf(const X3DNode *node) const {
    if (!layerIndex().hasScreenNodes()) return worldOf(node);
    std::vector<const X3DNode *> ancestors; // parent first
    const Mat4 plain = pick_.worldOf(node, &ancestors);
    if (!std::any_of(ancestors.begin(), ancestors.end(),
                     [](const X3DNode *n) { return layout::isLayoutFrame(n); }))
      return plain;
    extract::PathKey path(ancestors.rbegin(), ancestors.rend());
    path.push_back(node);
    return layoutPathFrame(path, node);
  }
  /// The world frame of the last node of `path` (its own Transform included),
  /// with layout frames above it.
  Mat4 layoutPathFrame(const extract::PathKey &path, const X3DNode *node) const {
    const X3DNode *layer = layering::layerOfPath(path);
    const layout::FrameSource frames = frameSource();
    Mat4 m = pick_.liveWorld(path, cameraWorldPosition(layer), cameraWorldUp(layer), &frames);
    if (TransformSystem::isTransform(node)) m = m * TransformSystem::localMatrix(node, geoProjection());
    return m;
  }

  /// The world frame of `node` reached through `viaPath` (a pick path that passes
  /// through `node`'s parent): the frame of that occurrence, so a USE'd pointing
  /// sensor reports hit points in the coordinates of the occurrence that was
  /// picked (§20.2.1). Under a §36 layout frame (LayoutGroup, LayoutLayer,
  /// ScreenGroup) this is the screen-relative frame the geometry was picked in.
  /// A path not through the parent gives worldOf(node).
  Mat4 worldOf(const X3DNode *node, const extract::PathKey &viaPath) const {
    for (std::size_t i = viaPath.size(); i-- > 0;) {
      bool parent = false;
      forEachChildNode(*viaPath[i], [&](const x3d::core::FieldInfo &,
                                        const std::shared_ptr<X3DNode> &c) {
        parent = parent || c.get() == node;
      });
      if (!parent) continue;
      extract::PathKey prefix(viaPath.begin(), viaPath.begin() + static_cast<std::ptrdiff_t>(i + 1));
      prefix.push_back(node);
      return layoutPathFrame(prefix, node);
    }
    return worldOf(node);
  }

  /// Closest pick along a world-space ray (PickResult.hit == false on a miss).
  /// Threads the live viewer pose so geometry under a Billboard is picked in the
  /// view-rotated frame (matches the extractor's per-path billboard rotation).
  // Diagnostic: number of whole-scene picks performed via pick() process-wide.
  // Pointing-sensor resolution picks the scene on every pointer motion, so a
  // scene with no pointing-device sensors should never incur one; tests snapshot
  // this around tick() to assert PointingSensorSystem skips the pick entirely.
  // Process-wide diagnostics only, not semantic state or per-world metrics.
  // Independent owner-thread worlds may contribute concurrently. Relaxed
  // ordering counts work without imposing synchronization on scene state.
  static inline std::atomic<std::uint64_t> pickCalls_{0};
  static std::uint64_t pickCallCount() {
    return pickCalls_.load(std::memory_order_relaxed);
  }

  /** @brief Current particle surfaces for picking (installParticleSystems). */
  void setParticlePickSource(PickSystem::ParticleSource source) {
    pick_.setParticleSource(std::move(source));
  }
  /// §40: the pickable particle surface of a ParticleSystem in its local
  /// frame (QUAD, TRIANGLE and GEOMETRY particles), or null.
  std::shared_ptr<const extract::MeshData> particlePickMesh(const X3DNode *system) const {
    return pick_.particleMesh(system);
  }
  /// §40: the source of ParticleSystem bounds (installParticleSystems).
  void setParticleBoundsSource(BoundsSystem::ParticleSource source) {
    bounds_.setParticleSource(std::move(source));
  }
  /// A node whose bounds changed without a field write (live particles); the
  /// tick's bounds pass recomputes it and its ancestors.
  void markBoundsChanged(X3DNode *n) {
    if (n) dirty_.markDirty(n, DirtyBounds);
  }

  PickResult pick(const Ray &worldRay) const {
    pickCalls_.fetch_add(1, std::memory_order_relaxed);
    const layout::FrameSource frames = frameSource();
    return pick_.pickClosest(worldRay, bounds_, cameraWorldPosition(), cameraWorldUp(),
                             x3d::kMaxGraphWalkVisits, &transforms_, PickLayer{}, &frames);
  }
  /// Closest pick within one layer (null = layer 0), with that layer's viewer
  /// orienting its Billboards. Misses if the layer is not drawn or not pickable.
  PickResult pick(const Ray &worldRay, const X3DNode *layer) const {
    pickCalls_.fetch_add(1, std::memory_order_relaxed);
    const layout::FrameSource frames = frameSource();
    return pick_.pickClosest(worldRay, bounds_, cameraWorldPosition(layer),
                             cameraWorldUp(layer), x3d::kMaxGraphWalkVisits, &transforms_,
                             PickLayer{true, layer}, &frames);
  }
  /// The pointer's pick (§35.2: layers are tried from the top down and the
  /// first layer with a hit wins). With per-layer rays (setPointerLayerRays) each
  /// layer is tested with its own ray; otherwise the single pointer ray is
  /// tested against every drawn, pickable layer.
  PickResult pickPointer() const {
    if (pointer_.layerRays.empty()) return pick(pointer_.ray);
    for (auto it = pointer_.layerRays.rbegin(); it != pointer_.layerRays.rend(); ++it) {
      PickResult hit = pickPointerLayer(*it);
      if (hit.hit) return hit;
    }
    return {};
  }

  PickResult pickPointerLayer(const PointerState::LayerRay &bearing) const {
    if (!(bearing.pickDistance > 0)) return {};
    PickResult hit = pick(bearing.ray, bearing.layer);
    return hit.distance <= bearing.pickDistance ? hit : PickResult{};
  }

  /// Avatar collision query (ISO 19775-1 §23.4.2): the closest collidable hit of
  /// a world ray within maxDist; `groups` receives the enclosing enabled
  /// Collision nodes. See PickSystem::castCollidable for the traversal rules.
  PickResult collide(const Ray &worldRay, float maxDist,
                     std::vector<X3DNode *> *groups = nullptr) const {
    return pick_.castCollidable(worldRay, maxDist, groups);
  }

  /// §36.4.3: a LayoutLayer without a bound Viewpoint is seen through a default
  /// OrthoViewpoint (position 0 0 10, fieldOfView -1 -1 1 1), as X_ITE does.
  bool isUnboundLayoutLayer(const X3DNode *layer) const {
    return layer && layer->nodeTypeName() == "LayoutLayer" && !boundViewpoint(layer);
  }
  static Mat4 layoutLayerView() { return Mat4::translation(SFVec3f{0, 0, -10}); }

  /// The camera of `layer` (null = layer 0): its view matrix and the projection
  /// parameters of its bound Viewpoint (an OrthoViewpoint is orthographic).
  extract::CameraDesc cameraOf(const X3DNode *layer) const {
    extract::CameraDesc cam;
    cam.viewMatrix = viewMatrix(layer);
    if (isUnboundLayoutLayer(layer)) {
      cam.ortho = true;
      cam.orthoFieldOfView = {-1, -1, 1, 1};
    } else if (const X3DNode *vp = boundViewpoint(layer)) {
      applyViewpointProjection(cam, vp, boundNavigationInfo(layer));
    } else {
      applyViewpointProjection(cam, nullptr, boundNavigationInfo(layer));
    }
    return cam;
  }

  /// Every Viewpoint and OrthoViewpoint in `layer` (null = layer 0), in
  /// document order: its identity, description, authored world pose (without
  /// the user's navigation offset) and the camera it gives when bound.
  std::vector<ViewpointDesc> viewpoints(const X3DNode *layer) {
    std::vector<ViewpointDesc> out;
    const X3DNode *nav = boundNavigationInfo(layer);
    const X3DNode *bound = boundViewpoint(layer);
    for (X3DNode *vp : bindings_.enrolled("Viewpoint", layer)) {
      ViewpointDesc d;
      d.id = idOf(vp);
      d.node = vp;
      d.description = geombounds::getField<std::string>(*vp, "description", {});
      d.worldPose = pick_.worldOf(vp) * viewpointLocalPose(*vp);
      d.camera.viewMatrix = d.worldPose.inverse();
      applyViewpointProjection(d.camera, vp, nav);
      d.bound = vp == bound;
      out.push_back(std::move(d));
    }
    return out;
  }
  std::vector<ViewpointDesc> viewpoints() { return viewpoints(activeLayer()); }

  /// The projection parameters a camera takes from viewpoint `vp` (null: none
  /// bound) and NavigationInfo `nav` (null: none bound). §23.3.1: a positive
  /// nearDistance / farDistance sets the plane; otherwise §23.4.4: near is half
  /// the avatarSize collision radius and far the visibilityLimit (0: no limit,
  /// the default far plane stays). All in the viewpoint's coordinate system.
  static void applyViewpointProjection(extract::CameraDesc &cam, const X3DNode *vp,
                                       const X3DNode *nav) {
    float nearD = -1.0f, farD = -1.0f;
    if (vp) {
      if (vp->nodeTypeName() == "OrthoViewpoint") {
        cam.ortho = true;
        cam.orthoFieldOfView = layering::read<std::vector<float>>(*vp, "fieldOfView", {});
      } else {
        cam.fieldOfView = layering::read<float>(*vp, "fieldOfView", 0.7854f);
      }
      nearD = layering::read<float>(*vp, "nearDistance", -1.0f);
      farD = layering::read<float>(*vp, "farDistance", -1.0f);
    }
    if (nav) {
      if (!(nearD > 0.0f)) {
        const auto avatar = layering::read<std::vector<float>>(*nav, "avatarSize", {});
        if (!avatar.empty() && avatar.front() > 0.0f) nearD = 0.5f * avatar.front();
      }
      if (!(farD > 0.0f)) farD = layering::read<float>(*nav, "visibilityLimit", 0.0f);
    }
    if (nearD > 0.0f && std::isfinite(nearD)) cam.nearPlane = nearD;
    if (farD > 0.0f && std::isfinite(farD)) {
      cam.farPlane = farD;
      cam.farLimited = true;
      if (farD <= cam.nearPlane) cam.nearPlane = 0.5f * farD;
    }
  }

  /// The drawing surface (§36 Layout PIXEL units, ScreenGroup, ScreenFontStyle).
  /// Hosts call this when the window size or pixel density changes.
  void setSurface(const layout::Surface &surface) { surface_ = surface; }
  const layout::Surface &surface() const { return surface_; }
  /// Layer cameras and the surface, for layout frames along a path.
  layout::FrameSource frameSource() const {
    return {[this](const X3DNode *layer) { return cameraOf(layer); }, surface_};
  }

  /// World->camera matrix of `layer` (null = layer 0). The navigation layer's
  /// is viewMatrix(). Any other layer views from its own bound Viewpoint and that
  /// viewpoint's stored offset; host head tracking and the absolute viewer pose
  /// steer only the navigation layer, so a HUD layer stays fixed on screen.
  Mat4 viewMatrix(const X3DNode *layer) const {
    if (isUnboundLayoutLayer(layer)) return layoutLayerView();
    if (layer == activeLayer()) return viewMatrix();
    X3DNode *vp = boundViewpoint(layer);
    if (!vp) return Mat4::identity();
    return (pick_.worldOf(vp) * viewpointLocalPose(*vp) * viewpointOffset(vp).local).inverse();
  }
  /// Viewer position / up of `layer`, as cameraWorldPosition() / cameraWorldUp().
  SFVec3f cameraWorldPosition(const X3DNode *layer) const {
    return viewMatrix(layer).inverse().transformPoint(SFVec3f{0, 0, 0});
  }
  SFVec3f cameraWorldUp(const X3DNode *layer) const {
    return viewMatrix(layer).inverse().transformDirection(SFVec3f{0, 1, 0});
  }

  /// World->camera (view) matrix of the navigation layer. An absolute host pose
  /// takes precedence; otherwise view = worldOf · authoredPose · navOffset ·
  /// headPose. Authored position/orientation stay pristine (§23.2.3). With no
  /// bound Viewpoint, head tracking composes at the world origin.
  Mat4 viewMatrix() const {
    if (isUnboundLayoutLayer(activeLayer())) return layoutLayerView();
    if (viewerWorldPose_) return viewerWorldPose_->inverse();
    X3DNode *vp = boundViewpoint();
    const Mat4 base = vp ? boundViewpointWorldPose() * viewpointOffset(vp).local
                        : Mat4::identity();
    const Mat4 cam = base *
                     (Mat4::translation(head_.position) * Mat4::rotation(head_.orientation));
    return cam.inverse();
  }

  /// Authored camera-to-world pose of the bound Viewpoint, or identity if none.
  /// Includes its ancestor frame (first path) and GeoViewpoint tangent frame;
  /// excludes navigation, head tracking, and the absolute host override.
  Mat4 boundViewpointWorldPose() const {
    X3DNode *vp = boundViewpoint();
    if (!vp) return Mat4::identity();
    const Mat4 pose = viewpointLocalPose(*vp);
    // worldOf walks the scene to find the viewpoint's first path; camera
    // queries come many times per tick (every pick, every Switch/LOD/Billboard
    // consumer). Hold the result until one of its transform ancestors is written,
    // the binding changes, or the topology does.
    const std::uint64_t topology = sceneTopologyRevision();
    if (!vpWorldValid_ || vpWorldNode_ != vp || vpWorldTopology_ != topology) {
      vpWorld_ = pick_.worldOf(vp, &vpWorldAncestors_);
      vpWorldNode_ = vp;
      vpWorldTopology_ = topology;
      vpWorldValid_ = true;
    }
    return vpWorld_ * pose;
  }

  /// A viewpoint's authored pose in its parent frame: position + orientation,
  /// or the GeoViewpoint tangent frame (§25.3.11).
  Mat4 viewpointLocalPose(const X3DNode &vp) const {
    SFRotation ori = geombounds::getField<SFRotation>(vp, "orientation", {0,0,1,0});
    Mat4 pose;
    if (dynamic_cast<const x3d::nodes::GeoViewpoint *>(&vp) != nullptr) {
      // §25.3.11: position is geographic; orientation is relative to local east/up/south.
      if (!geo::tangentFrameOf(vp, geo::fieldOf<SFVec3d>(vp, "position", {0,0,0}), pose, geoProjection()))
        pose = Mat4::identity();
      return pose * Mat4::rotation(ori);
    }
    return Mat4::translation(geombounds::getVec3fLenient(vp, "position", {0,0,0})) *
           Mat4::rotation(ori);
  }

  // Per-viewpoint user offset (process-local; §23.3.1 relative viewing transform).
  const ViewpointOffset &viewpointOffset(X3DNode *vp) const {
    static const ViewpointOffset kIdentity{};
    auto it = offsets_.find(vp);
    return it == offsets_.end() ? kIdentity : it->second;
  }
  void setViewpointOffset(X3DNode *vp, const ViewpointOffset &off) { offsets_[vp] = off; }

  /// Override the viewer with a rigid camera-to-world matrix in X3D world
  /// coordinates (translation + rotation). Takes effect immediately, even
  /// without a bound Viewpoint; persists across binds and setHeadPose calls
  /// until explicitly cleared.
  ///
  /// Returns false, and keeps the previous pose, for a matrix that is not
  /// finite, has a projective bottom row, or whose 3x3 part is not a proper
  /// rotation within kViewerPoseTolerance (scale, shear or a reflection).
  /// Accepted matrices are re-orthonormalized, so float drift accumulated by a
  /// host's tracking or navigation never reaches the view as scale or shear.
  static constexpr float kViewerPoseTolerance = 1e-3f;
  bool setViewerWorldPose(const Mat4 &pose) {
    auto rigid = rigidViewerPose(pose);
    if (!rigid) return false;
    viewerWorldPose_ = *rigid;
    return true;
  }
  /// Resume the bound Viewpoint (or world origin) + stored head pose.
  void clearViewerWorldPose() { viewerWorldPose_.reset(); }

  // Relative head tracking, composed after navigation when no world override is set.
  // Writes remain stored while overridden and take effect when it is cleared.
  void setHeadPose(const SFVec3f &pos, const SFRotation &ori) { head_.set(pos, ori); }
  const HeadPose &headPose() const { return head_; }

  /// Viewer world-space position = camera-to-world translation.
  SFVec3f cameraWorldPosition() const {
    return viewMatrix().inverse().transformPoint(SFVec3f{0, 0, 0});
  }
  /// Viewer world-space up vector (+Y of the camera frame).
  SFVec3f cameraWorldUp() const {
    return viewMatrix().inverse().transformDirection(SFVec3f{0, 1, 0});
  }

  /// The rigid pose setViewerWorldPose would store for `pose`, or nullopt when
  /// it rejects the matrix (see there).
  static std::optional<Mat4> rigidViewerPose(const Mat4 &pose) {
    for (float v : pose.m)
      if (!std::isfinite(v)) return std::nullopt;
    const float tol = kViewerPoseTolerance;
    if (std::fabs(pose.m[3]) > tol || std::fabs(pose.m[7]) > tol ||
        std::fabs(pose.m[11]) > tol || std::fabs(pose.m[15] - 1.0f) > tol)
      return std::nullopt;
    using V = std::array<double, 3>;
    auto col = [&](int c) { return V{pose.m[c * 4], pose.m[c * 4 + 1], pose.m[c * 4 + 2]}; };
    auto dot = [](const V &a, const V &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    const V x = col(0), y = col(1), z = col(2);
    for (const V &c : {x, y, z})
      if (std::fabs(dot(c, c) - 1.0) > 2.0 * tol) return std::nullopt;
    if (std::fabs(dot(x, y)) > tol || std::fabs(dot(y, z)) > tol ||
        std::fabs(dot(x, z)) > tol)
      return std::nullopt;
    const V cr{x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2],
               x[0] * y[1] - x[1] * y[0]};
    if (dot(cr, z) <= 0.0) return std::nullopt; // reflection
    // Gram-Schmidt: keep x's direction, then y's plane; z completes the frame.
    auto norm = [&](V v) {
      const double l = std::sqrt(dot(v, v));
      return V{v[0] / l, v[1] / l, v[2] / l};
    };
    const V nx = norm(x);
    const double d = dot(nx, y);
    const V ny = norm(V{y[0] - d * nx[0], y[1] - d * nx[1], y[2] - d * nx[2]});
    const V nz{nx[1] * ny[2] - nx[2] * ny[1], nx[2] * ny[0] - nx[0] * ny[2],
               nx[0] * ny[1] - nx[1] * ny[0]};
    Mat4 out = pose;
    for (int r = 0; r < 3; ++r) {
      out.m[r] = static_cast<float>(nx[r]);
      out.m[4 + r] = static_cast<float>(ny[r]);
      out.m[8 + r] = static_cast<float>(nz[r]);
    }
    out.m[3] = out.m[7] = out.m[11] = 0.0f;
    out.m[15] = 1.0f;
    return out;
  }

  /// Keep host-owned nodes live while they are unreachable from the scene
  /// roots: their fields, ROUTEs and attached systems keep working when a graph
  /// edit detaches them. They are not render roots. The caller attaches its own
  /// systems; this only records liveness.
  void retainNodes(const std::vector<std::shared_ptr<X3DNode>> &nodes) {
    for (const auto &node : nodes) {
      if (!node) continue;
      retainedNodes_.push_back(node);
      collectSubtreeRefs(node, sceneNodes_, nodeRefs_);
    }
  }

private:
  using NodeRefs = std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>>;

  // collectSubtreeNodes that also records an owning reference per node, so a
  // node that leaves the scene can be told apart from one that was destroyed.
  void collectSubtreeRefs(const std::shared_ptr<X3DNode> &root,
                          std::unordered_set<const X3DNode *> &nodes, NodeRefs &refs,
                          std::size_t depth = 0) const {
    if (!root || depth >= kMaxNestingDepth || !nodes.insert(root.get()).second) return;
    refs[root.get()] = root;
    forEachChildNode(*root, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
      collectSubtreeRefs(child, nodes, refs, depth + 1);
    });
    for (const auto &field : authorFields_->authorFields(*root)) {
      if (!field.get) continue;
      if (field.type == X3DFieldType::SFNode) {
        const auto value = field.get(*root);
        if (const auto *child = std::any_cast<SFNode>(&value))
          collectSubtreeRefs(*child, nodes, refs, depth + 1);
      } else if (field.type == X3DFieldType::MFNode) {
        const auto value = field.get(*root);
        if (const auto *children = std::any_cast<MFNode>(&value))
          for (const auto &child : *children) collectSubtreeRefs(child, nodes, refs, depth + 1);
      }
    }
  }

  // Drop the kept ROUTEs and the removed mark of removed nodes that have since
  // been destroyed, so neither grows with every removal and a node built at a
  // dead node's address starts clean.
  void purgeParkedRoutes() {
    std::unordered_set<const X3DNode *> dead;
    for (const auto &[node, ref] : parkedRoutes_)
      if (ref.expired()) dead.insert(node);
    if (dead.empty()) return;
    graph_.removeNodes(dead);
    for (const X3DNode *n : dead) {
      parkedRoutes_.erase(n);
      cascade_.removed_.erase(n);
    }
  }

  void attachNode(X3DNode *node) {
    if (auto parked = parkedRoutes_.find(node); parked != parkedRoutes_.end()) {
      // A new node at a destroyed node's address must not inherit its ROUTEs.
      if (parked->second.expired()) graph_.removeNodes({node});
      parkedRoutes_.erase(parked);
    }
    cascade_.removed_.erase(node);
    if (pendingDetach_.erase(node)) return;
    for (const auto &system : systems_) system->attach(node, *this);
    if (dynamic_cast<X3DBindableNode *>(node)) bindings_.enrollAdditional(node);
  }

  void captureSceneNodes(const Scene &scene) {
    sceneGraphBuilt_ = true;
    sceneRoots_.clear();
    for (const auto &root : scene.rootNodes) sceneRoots_.push_back(root);
    for (const auto &peer : scene.protoPeerNodes) sceneRoots_.push_back(peer);
    sceneNodes_.clear();
    nodeRefs_.clear();
    for (const auto &root : sceneRoots_)
      if (const auto node = root.lock()) collectSubtreeRefs(node, sceneNodes_, nodeRefs_);
    for (const auto &node : retainedNodes_) collectSubtreeRefs(node, sceneNodes_, nodeRefs_);
    std::unordered_set<const X3DNode *> unattached;
    for (const auto *node : pendingDirty_.changedNodes())
      if (!sceneNodes_.count(node)) unattached.insert(node);
    pendingDirty_.removeNodes(unattached);
  }

  void rootNodesChanged(Scene &scene) {
    sceneRoots_.clear();
    for (const auto &root : scene.rootNodes) sceneRoots_.push_back(root);
    for (const auto &peer : scene.protoPeerNodes) sceneRoots_.push_back(peer);
    synchronizeSceneNodes();
    transforms_.buildIndex(scene);
    bounds_.buildBounds(scene, transforms_);
    layersValid_ = false;
    pick_.build(scene);
    vpWorldValid_ = false;
    markSceneTopologyChanged();
  }

  // An SFNode/MFNode write made while removal events drain (a beforeDetach
  // handler or a ROUTE it fires) asks for another pass instead of re-entering:
  // the outer walk would otherwise report the same removals twice and then
  // overwrite the inner pass's sceneNodes_ with its own stale walk.
  void synchronizeSceneNodes() {
    if (synchronizingScene_) { resyncScene_ = true; return; }
    synchronizingScene_ = true;
    struct Reset {
      bool &flag;
      ~Reset() { flag = false; }
    } reset{synchronizingScene_};
    // Each pass reports only nodes that left since the previous one; a scene
    // that keeps rewiring itself from its own removal events stops here and
    // is caught up by the next structural write or scene build.
    for (int pass = 0; pass < kMaxSceneSyncPasses; ++pass) {
      resyncScene_ = false;
      synchronizeSceneNodesOnce();
      if (!resyncScene_) return;
    }
  }

  void synchronizeSceneNodesOnce() {
    // A destroyed node's ROUTEs go before any new node can reuse its address.
    purgeParkedRoutes();
    std::unordered_set<const X3DNode *> reachable;
    NodeRefs refs;
    for (const auto &root : sceneRoots_)
      if (const auto node = root.lock()) collectSubtreeRefs(node, reachable, refs);
    for (const auto &node : retainedNodes_) collectSubtreeRefs(node, reachable, refs);
    std::unordered_set<const X3DNode *> removed;
    for (const auto *node : sceneNodes_)
      if (!reachable.count(node)) {
        removed.insert(node);
        // Keep its ROUTEs while something still owns it.
        if (auto known = nodeRefs_.find(node); known != nodeRefs_.end())
          parkedRoutes_[node] = known->second;
      }
    nodeRefs_ = std::move(refs);
    // Systems report what the removal ends (§22.4.3) while the nodes and
    // their ROUTEs are still live; the events drain in this timestamp.
    if (!removed.empty()) {
      for (const X3DNode *n : removed)
        for (const auto &s : systems_) s->beforeDetach(const_cast<X3DNode *>(n), *this);
      cascade_.process(/*freshTimestamp=*/!ticking_);
    }
    const auto previous = std::move(sceneNodes_);
    sceneNodes_ = reachable;
    if (ticking_ || cascade_.processDepth_ != 0) {
      pendingDetach_.insert(removed.begin(), removed.end());
      cascade_.removeNodes(removed);
    } else {
      detachNodes(removed, false);
    }
    for (const auto *node : reachable)
      if (!previous.count(node) && sceneNodes_.count(node))
        attachNode(const_cast<X3DNode *>(node));
  }

  void flushDetachedNodes() {
    if (cascade_.processDepth_ != 0) return;
    while (!pendingDetach_.empty()) {
      auto nodes = std::move(pendingDetach_);
      pendingDetach_.clear();
      auto retained = std::move(retainedNodeValues_);
      retainedNodeValues_.clear();
      detachNodes(nodes, false);
    }
    retainedNodeValues_.clear();
  }

  /// Map a delivered field to dirty flags on its node.
  // A field was written (cascade delivery or writeField): feed dirty tracking,
  // then the Systems that react to inputOutput writes.
  void onFieldWritten(const FieldAddress &a, std::any retained, const std::any &value) {
    // ISO/IEC 19775-1 §4.4.3: retain removed nodes until their callbacks return.
    if (retained.has_value() && (ticking_ || cascade_.processDepth_ != 0))
      retainedNodeValues_.push_back(std::move(retained));
    classifyDirty(a);
    if (vpWorldValid_ && a.node && TransformSystem::isTransform(a.node) &&
        std::find(vpWorldAncestors_.begin(), vpWorldAncestors_.end(), a.node) != vpWorldAncestors_.end())
      vpWorldValid_ = false;
    if (a.node && (dynamic_cast<const x3d::nodes::X3DGeometryNode *>(a.node) != nullptr ||
                   dynamic_cast<const x3d::nodes::X3DGeometricPropertyNode *>(a.node) != nullptr ||
                   dynamic_cast<const x3d::nodes::X3DNurbsControlCurveNode *>(a.node) != nullptr ||
                   dynamic_cast<const x3d::nodes::NurbsTextureCoordinate *>(a.node) != nullptr ||
                   dynamic_cast<const x3d::nodes::Contour2D *>(a.node) != nullptr ||
                   dynamic_cast<const x3d::nodes::GaussianSplats *>(a.node) != nullptr ||
                   dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(a.node) != nullptr))
      pick_.invalidateMeshes();
    // Snapshots: a listener may add or remove listeners while it runs. The
    // write is offered to the set registered before it, less any removed
    // since (checked only once a removal has happened during this dispatch).
    const auto listeners = fieldWriteListeners_;
    const std::uint64_t removals = listenerRemovals_;
    auto live = [&](ListenerId id) {
      return listenerRemovals_ == removals || listenerIndex_.count(id) != 0;
    };
    const bool nodeLive = a.node && !cascade_.removed_.count(a.node);
    std::shared_ptr<NodeFieldWriteListeners> nodes;
    std::shared_ptr<FieldObserverMap> observers;
    if (nodeLive && !nodeFieldWriteListeners_->empty()) nodes = nodeFieldWriteListeners_;
    if (nodeLive && !fieldObservers_->empty()) observers = fieldObservers_;
    if (listeners->empty() && !nodes && !observers) return;
    const FieldEvent event(a, value, now_, tickGeneration_, authorFields_.get());
    for (const auto &l : *listeners)
      if ((!l.owner || !cascade_.removed_.count(l.owner)) && live(l.id)) l.fn(event);
    if (nodes)
      if (auto found = nodes->find(a.node); found != nodes->end())
        for (const auto &l : found->second)
          if (live(l.id)) l.fn(event);
    if (observers)
      if (auto found = observers->find(a.node); found != observers->end())
        for (const auto &o : found->second)
          if (o.field == a.field && live(o.id)) o.fn(event);
  }

  // X3D 4.1 load reports (TextureOutputs.hpp): they describe the loaded
  // image and change nothing that is drawn, so they do not dirty the texture
  // (which would republish every material using it).
  static bool isTextureLoadOutput(const FieldAddress &a) {
    if (a.field != "width" && a.field != "height" && a.field != "colorDepth" &&
        a.field != "depth" && a.field != "hasSound")
      return false;
    return dynamic_cast<const x3d::nodes::ImageTexture *>(a.node) != nullptr ||
           dynamic_cast<const x3d::nodes::ImageTexture3D *>(a.node) != nullptr ||
           dynamic_cast<const x3d::nodes::MovieTexture *>(a.node) != nullptr;
  }

  void classifyDirty(const FieldAddress &a) {
    if (!a.node || isTextureLoadOutput(a)) return;
    // An unattached node can be edited immediately without its lifetime
    // extending to the next scene tick.
    if (!ticking_ && sceneGraphBuilt_ && !sceneNodes_.count(a.node)) return;
    static const char *kTRS[] = {"translation", "rotation", "scale", "center",
                                 "scaleOrientation"};
    static const char *kChildren[] = {"children", "addChildren", "removeChildren"};
    unsigned flags = DirtyField;
    bool nodeReferencesChanged = false;
    bool isTransformNode = TransformSystem::isTransform(a.node);
    for (const char *f : kChildren)
      if (a.field == f) { flags = DirtyChildren; nodeReferencesChanged = true; }
    // Every node-valued field participates in the scene indexes, not just
    // grouping children. Shape.geometry and geometry.coord replacements can
    // release their old node immediately and must refresh both indexes.
    if (const auto f = findEffectiveField(*a.node, *authorFields_, a.field);
        f && (f->type == X3DFieldType::SFNode || f->type == X3DFieldType::MFNode)) {
      flags |= DirtyChildren;
      nodeReferencesChanged = true;
      markSceneTopologyChanged();
    }
    // Switch selection changes preserve node references and the transform
    // index. A PROTO/Script field that happens to be named whichChoice is an
    // ordinary field write and keeps DirtyField.
    if (a.field == "whichChoice" && dynamic_cast<const x3d::nodes::Switch *>(a.node) != nullptr)
      flags = DirtyActiveChild;
    // visible changes active traversal even when the hidden branch emitted no
    // RenderItems, so it must invalidate the extraction baseline.
    if (a.field == "visible") flags |= DirtyChildren;
    // ISO/IEC 19775-1 §35.4.2: order selects the rendered Layer placements.
    if (a.field == "order" && dynamic_cast<const x3d::nodes::LayerSet *>(a.node) != nullptr)
      flags |= DirtyChildren;
    if (isTransformNode)
      for (const char *f : kTRS)
        if (a.field == f) flags = DirtyLocalTransform;
    if ((a.field == "llimit" || a.field == "ulimit" || a.field == "limitOrientation") &&
        dynamic_cast<const x3d::nodes::HAnimJoint *>(a.node))
      flags = DirtyLocalTransform;
    if (isTransformNode && (a.field == "geoCoords" || a.field == "geoCenter"))
      flags = DirtyLocalTransform; // §25.3.3 / §25.3.10 dynamic tangent anchors
    // geoSystem selects the frame's spatial reference, so it changes the local
    // matrix too; TransformSystem's cached local matrix refreshes only on this bit.
    if (isTransformNode && a.field == "geoSystem") flags |= DirtyLocalTransform;

    static const char *kBounds[] = {"size", "radius", "height", "bottomRadius",
        "point", "coord", "controlPoint", "crossSection", "spine", "scale",
        "geometry", "bboxSize", "string", "maxExtent"};
    for (const char *f : kBounds)
      if (a.field == f) { flags |= DirtyBounds; break; }
    if (flags & DirtyChildren) flags |= DirtyBounds;
    dirty_.markDirty(a.node, flags);
    if (!ticking_) pendingDirty_.markDirty(a.node, flags);
    if (nodeReferencesChanged) synchronizeSceneNodes();
  }

  // Declare before every dependent system so the owner also survives their teardown.
  const std::shared_ptr<const geo::GeoProjection> geoProjection_ = geo::builtinProjectionOwner();
  std::shared_ptr<DynamicFieldStore> authorFields_ = std::make_shared<DynamicFieldStore>();
  mutable bool authorOwnerFixed_ = false;
  CallbackLifetime callbacks_; // revoked in destructor body before any members
  EventGraph graph_;
  EventCascade cascade_{graph_, authorFields_};
  // The bridge may insert an interaction system ahead of one it installed earlier.
  friend std::shared_ptr<NavigationSystem>
  attachInteraction(Scene &, X3DExecutionContext &, InteractionOptions,
                    std::function<void(const AnchorActivation &)>, std::string);
  std::vector<std::shared_ptr<System>> systems_;
  std::vector<std::function<void()>> scriptShutdown_;
  std::vector<std::weak_ptr<X3DNode>> sceneRoots_;
  std::vector<std::shared_ptr<X3DNode>> retainedNodes_;
  std::unordered_set<const X3DNode *> sceneNodes_;
  NodeRefs nodeRefs_;      // owning references of sceneNodes_, from the last walk
  static constexpr int kMaxSceneSyncPasses = 64;
  bool synchronizingScene_ = false;
  bool resyncScene_ = false;
  NodeRefs parkedRoutes_;  // removed nodes whose ROUTEs stay until they die
  std::unordered_set<const X3DNode *> pendingDetach_;
  std::vector<std::any> retainedNodeValues_;
  std::uint64_t sceneTopologyRevision_ = 0;
  std::vector<std::function<void(X3DExecutionContext &)>> postCascade_;
  DirtyTracker dirty_;
  DirtyTracker pendingDirty_;
  bool sceneGraphBuilt_ = false;
  TransformSystem transforms_{geoProjection_};
  BoundsSystem bounds_;
  BindingSystem bindings_;
  PickSystem pick_{geoProjection_};
  PointerState pointer_;
  KeyState keys_;
  std::optional<Mat4> viewerWorldPose_; // host-owned absolute camera override
  HeadPose head_;                                          // head seam
  layout::Surface surface_;                                // §36 drawing surface
  std::unordered_map<X3DNode *, ViewpointOffset> offsets_; // per-viewpoint user offset
  BindTransition lastVpTransition_ = BindTransition::None; //
  double now_ = 0.0;
  std::uint64_t tickGeneration_ = 0; // monotonic advance count; see tickGeneration()
  bool ticking_ = false; // reentrancy guard for tick()
  bool pointerConsumedBySensor_ = false; // per-tick nav/sensor arbitration flag
  struct GlobalListener {
    ListenerId id;
    const X3DNode *owner; // nullptr = context-lifetime listener
    FieldListener fn;
  };
  struct NodeListener {
    ListenerId id;
    FieldListener fn;
  };
  struct FieldObserver {
    ListenerId id;
    std::string field; // canonical
    FieldListener fn;
  };
  struct DetachListener {
    ListenerId id;
    NodeDetachListener fn;
  };
  enum class ListenerKind : std::uint8_t { Global, Node, Field, Detach };
  // boundViewpointWorldPose memo (see there).
  mutable layering::LayerIndex layers_;
  mutable std::uint64_t layersTopology_ = 0;
  mutable bool layersValid_ = false;
  mutable const X3DNode *vpWorldNode_ = nullptr;
  mutable Mat4 vpWorld_ = Mat4::identity();
  mutable std::uint64_t vpWorldTopology_ = 0;
  mutable bool vpWorldValid_ = false;
  mutable std::vector<const X3DNode *> vpWorldAncestors_;
  using FieldWriteListenerList = std::vector<GlobalListener>;
  using NodeFieldWriteListeners =
      std::unordered_map<const X3DNode *, std::vector<NodeListener>>;
  using FieldObserverMap = std::unordered_map<const X3DNode *, std::vector<FieldObserver>>;
  using DetachListenerList = std::vector<DetachListener>;
  // Shared so a dispatch snapshots them by reference, not by deep-copying
  // thousands of std::functions per field write (see writable()).
  std::shared_ptr<FieldWriteListenerList> fieldWriteListeners_ =
      std::make_shared<FieldWriteListenerList>();
  std::shared_ptr<FieldObserverMap> fieldObservers_ = std::make_shared<FieldObserverMap>();
  std::shared_ptr<DetachListenerList> detachListeners_ = std::make_shared<DetachListenerList>();
  std::unordered_map<ListenerId, std::pair<ListenerKind, const X3DNode *>> listenerIndex_;
  ListenerId nextListenerId_ = 1;
  std::uint64_t listenerRemovals_ = 0; // bumped by every removal; see onFieldWritten
  NodeIdentity identity_;
  std::shared_ptr<NodeFieldWriteListeners> nodeFieldWriteListeners_ =
      std::make_shared<NodeFieldWriteListeners>();
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EXECUTION_CONTEXT_HPP
