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
#include "OrderedNodeMap.hpp"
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
#include <span>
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
const char *fieldWriteResultName(FieldWriteResult r);

class Scene;
namespace extract { class SceneExtractor; }
struct ExternProtoSplice;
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
/// A ViewpointGroup enclosing a viewpoint (§23.4.7), as ViewpointDesc::groups
/// lists it.
struct ViewpointGroupDesc {
  NodeId id;
  const X3DNode *node = nullptr;
  std::string description;        ///< the group's entry in a tree-shaped viewpoint list
  bool displayed = true;          ///< the authored displayed field
  bool inRange = true;            ///< size 0 0 0, or the viewer is inside center ± size/2
  bool retainUserOffsets = false; ///< the authored retainUserOffsets field
};

/// One viewpoint of a layer, as X3DExecutionContext::viewpoints() lists it.
struct ViewpointDesc {
  NodeId id;                  ///< generation-checked identity
  const X3DNode *node = nullptr;
  std::string description;    ///< the authored description
  Mat4 worldPose;             ///< viewpoint->world, authored pose (no navigation offset)
  extract::CameraDesc camera; ///< the camera this viewpoint gives when bound
  bool bound = false;         ///< currently bound in its layer
  /// Enclosing ViewpointGroups, outermost first (the viewpoint list's tree path).
  std::vector<ViewpointGroupDesc> groups;
  /// §23.4.7: at least one placement has every enclosing group in range.
  bool usable = true;
  /// At least one usable placement also has every enclosing group displayed.
  bool listed = true;
};

class X3DExecutionContext {
public:
  X3DExecutionContext() { installFieldWriteObserver(); }
  /// Bind the scene field owner and resolve null to the built-in backend once.
  explicit X3DExecutionContext(std::shared_ptr<DynamicFieldStore> fields,
                               std::shared_ptr<const geo::GeoProjection> projection = {},
                               PickSystem::NurbsWeightMode weightMode = PickSystem::NurbsWeightMode::Premultiplied);

  /// Immutable backend selection shared by all runtime paths in this context.
  const geo::GeoProjection &geoProjection() const { return *geoProjection_; }
  PickSystem::NurbsWeightMode nurbsWeightMode() const { return pick_.nurbsWeightMode(); }

  /// A standalone context owns fresh fields. Access fixes that owner; a parsed
  /// Scene should be supplied at construction, or bound before first access.
  DynamicFieldStore &authorFields() const;

  /// First scene build may bind an untouched default context. Later builds must
  /// use that same owner; silently replacing live author state is forbidden.
  void bindSceneAuthorFields(const Scene &scene);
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
  [[nodiscard]] bool retireCallbacks() noexcept;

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
  void addRoute(const FieldAddress &from, const FieldAddress &to);

  /** @brief As addRoute, naming the endpoints' owners.
   *  @details An endpoint outside sceneNodes() (a node a Script created and
   *           has not inserted) is tracked through its owner: once that node
   *           is destroyed its ROUTEs stop delivering and are dropped, so a
   *           ROUTE never reaches a destroyed node. Null owners behave as
   *           addRoute, which leaves that guarantee to the caller.
   */
  void addRoute(const FieldAddress &from, const FieldAddress &to,
                const std::shared_ptr<X3DNode> &fromOwner,
                const std::shared_ptr<X3DNode> &toOwner);

  /// The owning pointer of a node in sceneNodes(), or null.
  std::shared_ptr<X3DNode> sceneNodeRef(const X3DNode *node) const {
    const auto it = nodeRefs_.find(node);
    return it == nodeRefs_.end() ? nullptr : it->second.lock();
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
  void buildSceneGraph(Scene &scene);
  void buildSceneGraph(Scene &scene, std::string_view worldUrl);

  // Reindex after mounting or retiring content in the live scene.
  void refreshSceneTopology(Scene &scene);
  /// Finish replacing live EXTERNPROTO placeholders, preserving their IDs,
  /// ROUTEs and field observations without posting initialization events.
  void attachResolvedExterns(Scene &scene, const std::vector<ExternProtoSplice> &splices,
                             std::size_t firstBodyRoute);

  /// Make `node` a root of the running scene (SAI X3DScene.addRootNode). Its
  /// subtree attaches to every System and the topology indices rebuild. False
  /// for a null node or one that is already a root.
  bool addRootNode(Scene &scene, std::shared_ptr<X3DNode> node);

  /// Remove `node` from the running scene's roots (SAI
  /// X3DScene.removeRootNode). Nodes no longer reachable leave the scene as a
  /// removeChildren would make them (§4.4.3: removal is not deletion). False
  /// when `node` is not a root.
  bool removeRootNode(Scene &scene, const X3DNode *node);

  void attachNewSubtree(X3DNode *root);
  bool isStaticDescendant(const X3DNode *node) const {
    return !cascade_.frozen_.empty() && cascade_.frozen_.contains(node);
  }

  void collectSubtreeNodes(const X3DNode *root,
                           std::unordered_set<const X3DNode *> &nodes,
                           std::size_t depth = 0,
                           std::vector<const X3DNode *> *order = nullptr) const;

  /// Detach nodes from every index. `eraseAuthorFields` (the default) is for
  /// nodes that are going away and drops their ROUTEs. Without it the nodes
  /// only left the scene graph: a node whose owner is known keeps its ROUTEs
  /// until it is destroyed, so reinserting it reconnects them (§4.4.3: removal
  /// is not deletion).
  void detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                   bool eraseAuthorFields = true);

  /// Retire a resource subtree. A departing active bindable keeps its
  /// identity and outgoing ROUTEs until the current cascade delivers unbind.
  void retireResourceNodes(const std::unordered_set<const X3DNode *> &nodes);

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

  /// X3D §4.4.8.3 orders the simulation phases after sensor and ROUTE
  /// processing, regardless of a host's system registration order.
  enum class PostCascadePhase { Particles, Physics, Completion };

  /// Register work after the sensor cascade settles. Hooks run in registration
  /// order within their phase. Completion includes Script eventsProcessed().
  void addPostCascadeHook(std::function<void(X3DExecutionContext &)> hook,
                          PostCascadePhase phase = PostCascadePhase::Completion) {
    postCascade_[static_cast<std::size_t>(phase)].push_back(std::move(hook));
  }

  /// Register Script lifecycle, prepareEvents before the initial ROUTEs, and
  /// eventsProcessed after the cascade. The template avoids a ScriptSystem
  /// include cycle.
  template <class ScriptSystemT>
  void addScriptSystem(std::shared_ptr<ScriptSystemT> sys) {
    systems_.insert(systems_.begin(), sys);
    beforeInitialCascade_.insert(beforeInitialCascade_.begin(),
        [sys](X3DExecutionContext &ctx) { sys->update(ctx.now(), ctx); });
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
  FieldWriteResult postEvent(X3DNode *node, const std::string &field, std::any value);

  /// Queue a seed on an already-resolved body field, as runtime systems do.
  FieldWriteResult postPhysicalEvent(X3DNode *node, const std::string &field, std::any value);

  /// The declared type of `field` on `node` (aliases resolved, author fields
  /// included), or nothing when the node has no such field.
  std::optional<X3DFieldType> fieldType(const X3DNode *node, const std::string &field) const;

  /// postEvent with a typed value. A value whose type() differs from the
  /// field's declared type (an SFDouble for an SFTime field) is TypeMismatch.
  FieldWriteResult postEvent(X3DNode *node, const std::string &field, const FieldValue &value);

  /// A PROTO instance interface field and its resolved storage or body targets.
  struct ProtoInterfaceField {
    std::string name;                 ///< declared interface field name
    X3DFieldType type;                ///< declared interface type
    AccessType access;                ///< declared interface access
    std::vector<FieldAddress> targets; ///< Resolved field addresses, in order
  };
  /// When `node` is the primary node of an expanded PROTO instance (in the
  /// built scene or one of its Inlines) and `field` names one of the
  /// instance's mapped interface fields, that field. `asSource` picks
  /// which inputOutput alias (`set_x` or `x_changed`) also matches. Host
  /// access resolves these targets before looking up native body fields.
  std::optional<ProtoInterfaceField> protoInterfaceField(const X3DNode *node,
                                                         const std::string &field,
                                                         bool asSource = false) const;
  /// Readable descriptor for an IS-connected outputOnly PROTO field.
  std::optional<FieldInfo> protoOutputField(const X3DNode &node, const std::string &field) const;
  /// Describe a mapped prototype interface by its public name and access mode.
  std::optional<FieldInfo> protoFieldInfo(const X3DNode &node, const std::string &field) const;

  /// writeField with a typed value, checked against the declared type as
  /// postEvent(FieldValue) is.
  [[nodiscard]] FieldWriteResult writeField(X3DNode *node, const std::string &field,
                                            const FieldValue &value);

  /// Queue an outputOnly production for first-admitted, per-timestamp delivery.
  /// Producers must not call a node emitter/setter before this: the cascade
  /// owns admission and storage mutation together. Generated outputOnly
  /// fields also get this cap when a producer queues them through postEvent.
  void postOutputEvent(X3DNode *node, const std::string &field, std::any value);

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
                                            std::any value);

  /// Write an already-resolved body field without reapplying its PROTO interface.
  [[nodiscard]] FieldWriteResult writePhysicalField(X3DNode *node, const std::string &field, std::any value);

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
   *          A NaN or infinite `now` throws invalid_argument before anything
   *          changes; the tick does not advance.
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
            const std::vector<RetainedInput> &ingress);

  /// As above; `outcomes`, when not null, receives one IngressOutcome per
  /// ingress input in batch order (Applied or Filtered by an input filter).
  void tick(double now, TickTimings *timings,
            const std::vector<RetainedInput> &ingress,
            std::vector<IngressOutcome> *outcomes);

  /** @brief Drain pending events without advancing the clock.
   * Standalone outermost calls begin a fresh cascade. Calls inside tick (including
   * Script post-cascade hooks), or nested inside another drain, share its guards.
   */
  void process();

  /** @brief process() with the clock one representable step before now().
   * @details §29.2.3: the events a Script's initialize() sends at load have
   *          timestamps less than any other event of that Script. Loading runs
   *          before the first tick, which may come at the same now(), so this
   *          drain stamps its events (and the handlers' timestamp argument) with
   *          `std::nextafter(now(), -inf)`; `then`, when given, runs after the
   *          drain under the same clock (Script eventsProcessed()). now() reads
   *          its previous value afterwards. Inside tick() the clock is left alone.
   */
  void processBeforeNow(const std::function<void()> &then = {});

  double now() const { return now_; }

  /** @brief Monotonic count of completed tick() advances.
   *
   * The identity of "which tick are we on", decoupled from the simulation clock.
   * Starts at 0 (no tick has run) and increments once per non-re-entrant tick(),
   * never decreasing and never repeating — so it stays a valid tick identity for
   * a paused, fixed-timestep, or replayed clock, where now() repeats.
   */
  std::uint64_t tickGeneration() const { return tickGeneration_; }
  /// The latest tick generation before the current one that ended with a
  /// non-empty dirtyTracker() set (0 if none); a later tick has cleared it. A
  /// pull consumer that last read generation G missed changes when this is
  /// greater than G.
  std::uint64_t droppedDirtyGeneration() const {
    return lastDirtyGeneration_ == tickGeneration_ ? previousDirtyGeneration_
                                                   : lastDirtyGeneration_;
  }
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
  const Scene::InlineScenes &inlineScenes() const { return inlineScenes_; }

  const ForcedLodLevels &forcedLodLevels() const { return forcedLodLevels_; }
  void publishForcedLodLevels(ForcedLodLevels levels) { forcedLodLevels_ = std::move(levels); }
  /// §9.3.2 autoRefresh: a url node's content is due for reload
  /// (UrlRefreshSystem). Marks it DirtyField without a field write, so the
  /// next delta() re-reads the materials that use it.
  void markContentRefreshed(const X3DNode *n) {
    if (n) dirty_.markDirty(n, DirtyField);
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
  /// worldTransformAny for per-tick hot loops: a Transform written through
  /// this context since the last propagate is read live, any other reuses its
  /// cached local matrix. A field set directly on a node, bypassing the
  /// context, is not seen until that node is next written or re-indexed.
  Mat4 worldTransformTracked(const X3DNode *n) const {
    return transforms_.worldTransformAny(n, &dirty_);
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
  Aabb visibleSceneBounds() const;

  struct SoundPlacement {
    Mat4 world;
    const X3DNode *layer;
  };
  using SoundPlacements = std::unordered_map<const X3DNode *, SoundPlacement>;
  /// First traversed placement of each classic Sound. No value for a standalone
  /// execution context without a scene graph.
  std::optional<SoundPlacements> visibleSoundPlacements() const;

  struct SoundInstance {
    extract::PathKey path;
    SoundPlacement placement;
  };
  /// All traversed Sound and SpatialSound placements, in scene order.
  std::optional<std::vector<SoundInstance>> visibleSoundInstances() const;

  /// §35 layers. Every node belongs to one layer: a LayerSet.layers entry, or
  /// layer 0 (null) for everything outside them. The index is rebuilt lazily
  /// after a topology change.
  const layering::LayerIndex &layerIndex() const;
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
  bool bindViewpointFragment(const X3DNode *source, const std::string &fragment);
  /// Queue a selection from the optional viewpoint list (§23.2.5).
  bool postViewpointSelection(X3DNode *node);
  void markViewpointJump() { viewpointJumpTick_ = tickGeneration_; }
  bool viewpointJumped(const X3DNode *layer) const {
    return layer == activeLayer() && viewpointJumpTick_ == tickGeneration_;
  }
  void markViewpointLanding() { ++viewpointLandingRevision_; }
  std::uint64_t viewpointLandingRevision() const { return viewpointLandingRevision_; }
  void markViewpointFramed() {
    framedLayer_ = activeLayer();
    viewpointFrameTick_ = tickGeneration_;
  }
  bool viewpointFramed(const X3DNode *layer) const {
    return layer == framedLayer_ && viewpointFrameTick_ == tickGeneration_;
  }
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
  bool pointerReservedForNavigation() const;

  /// The pointer the systems see. During a tick it is the oldest button change
  /// still queued in PointerState::edges, else the latest state; between ticks
  /// it is the latest state.
  const PointerState &pointerState() const { return ticking_ ? pointerTick_ : pointer_; }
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

    FieldEvent(const FieldAddress &a, const std::any &v, double t, std::uint64_t n,
               X3DFieldType type)
        : address(a), node(a.node), field(a.field), value(v), time(t), turn(n), author_(nullptr),
          resolved_(true), type_(type), access_(AccessType::OutputOnly) {}

  private:
    void resolve() const;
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
  ListenerId addFieldWriteListener(const X3DNode *owner, FieldListener l);
  /// Called only for writes to `node` itself, and removed when `node` is
  /// detached. Dispatch looks the node up instead of offering the write to
  /// every listener, so a System that watches one field set per node (shaders
  /// per Appearance) costs nothing on unrelated writes.
  ListenerId addNodeFieldWriteListener(const X3DNode *node, FieldListener l);
  /// Called once per delivery to one readable field (inputOutput or
  /// outputOnly, author fields included) of `node`, by any path: cascade
  /// delivery, ROUTE, staged ingress, writeField or a generated output. Field
  /// aliases resolve to the canonical name. Throws invalid_argument for a null
  /// node, an unknown field or one that cannot be read. Removed with
  /// removeListener or when `node` is detached.
  ListenerId observe(const X3DNode *node, std::string_view field, FieldListener l);
  /// Remove exactly one registration. Safe from inside any callback, its own
  /// included: a removed listener is not called again, even for a write
  /// already being dispatched. False if the id is unknown or already removed
  /// (including by its node's detach).
  bool removeListener(ListenerId id);
  /// Remove every listener tagged with or scoped to `owner` (no-op if none).
  void removeFieldWriteListeners(const X3DNode *owner);

  /// Called once for each node as detachNodes releases it, before its
  /// identity is released and its listeners removed. Remove with
  /// removeListener.
  using NodeDetachListener = std::function<void(const X3DNode *)>;
  ListenerId addNodeDetachListener(NodeDetachListener fn);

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

  void installFieldWriteObserver();
  // True when `value` (an SFNode or MFNode) reaches `node` through
  // containment fields, so writing it into `node` would close a cycle.
  bool wouldContain(const X3DNode &node, const std::any &value) const;
  bool wouldCrossStaticGroup(const std::any &value,
                             const std::unordered_set<const X3DNode *> *stagedNodes = nullptr,
                             const std::unordered_set<const X3DNode *> *stagedFrozen = nullptr) const;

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
  Mat4 frameOf(const X3DNode *node) const;
  /// The world frame of the last node of `path` (its own Transform included),
  /// with layout frames above it.
  Mat4 layoutPathFrame(const extract::PathKey &path, const X3DNode *node) const;

  /// The world frame of `node` reached through `viaPath` (a pick path that passes
  /// through `node`'s parent): the frame of that occurrence, so a USE'd pointing
  /// sensor reports hit points in the coordinates of the occurrence that was
  /// picked (§20.2.1). Under a §36 layout frame (LayoutGroup, LayoutLayer,
  /// ScreenGroup) this is the screen-relative frame the geometry was picked in.
  /// A path not through the parent gives worldOf(node).
  Mat4 worldOf(const X3DNode *node, const extract::PathKey &viaPath) const;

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
  // Defined in the .cpp, read through an out-of-line function: an inline
  // static would give each Windows DLL and executable its own copy.
  static std::atomic<std::uint64_t> pickCalls_;
  static std::uint64_t pickCallCount();

  /** @brief Current particle surfaces for picking (installParticleSystems). */
  void setParticlePickSource(PickSystem::ParticleSource source) {
    pick_.setParticleSource(std::move(source));
  }
  /// §40: the pickable particle surface of a ParticleSystem in its local
  /// frame (QUAD, TRIANGLE and GEOMETRY particles), or null.
  std::shared_ptr<const extract::MeshData> particlePickMesh(const X3DNode *system) const {
    return pick_.particleMesh(system);
  }
  /// Configure Text bounds before building the scene graph.
  void setTextBoundsMetrics(extract::FontMetrics metrics, extract::FontShaper shaper = {}) {
    bounds_.setFontMetrics(std::move(metrics), std::move(shaper));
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

  PickResult pick(const Ray &worldRay) const;
  /// Closest pick within one layer (null = layer 0), with that layer's viewer
  /// orienting its Billboards. Misses if the layer is not drawn or not pickable.
  PickResult pick(const Ray &worldRay, const X3DNode *layer) const;
  /// The pointer's pick (§35.2: layers are tried from the top down and the
  /// first layer with a hit wins). With per-layer rays (setPointerLayerRays) each
  /// layer is tested with its own ray; otherwise the single pointer ray is
  /// tested against every drawn, pickable layer.
  PickResult pickPointer() const;

  PickResult pickPointerLayer(const PointerState::LayerRay &bearing) const;

  /// Avatar collision query (ISO 19775-1 §23.4.2): the closest collidable hit of
  /// a world ray within maxDist in the active navigation layer. `groups`
  /// receives the enclosing enabled Collision nodes.
  PickResult collide(const Ray &worldRay, float maxDist,
                     std::vector<X3DNode *> *groups = nullptr) const;

  /// Sweep a spherical avatar through the active layer. With zero travel
  /// query existing surface contact, independent of the centre path direction.
  PickResult collideAvatar(const AvatarSweep &sweep,
                           std::vector<X3DNode *> *groups = nullptr) const;

  /// §36.4.3: a LayoutLayer without a bound Viewpoint is seen through a default
  /// OrthoViewpoint (position 0 0 10, fieldOfView -1 -1 1 1), as X_ITE does.
  bool isUnboundLayoutLayer(const X3DNode *layer) const {
    return layer && layer->nodeTypeName() == "LayoutLayer" && !boundViewpoint(layer);
  }
  static Mat4 layoutLayerView() { return Mat4::translation(SFVec3f{0, 0, -10}); }

  /// The camera of `layer` (null = layer 0): its view matrix and the projection
  /// parameters of its bound Viewpoint (an OrthoViewpoint is orthographic).
  extract::CameraDesc cameraOf(const X3DNode *layer) const;

  /// Every Viewpoint and OrthoViewpoint in `layer` (null = layer 0), in
  /// document order: its identity, description, authored world pose (without
  /// the user's navigation offset) and the camera it gives when bound.
  std::vector<ViewpointDesc> viewpoints(const X3DNode *layer);
  std::vector<ViewpointDesc> viewpoints() { return viewpoints(activeLayer()); }

  /// The enclosing ViewpointGroups of `vp` (§23.4.7), outermost first.
  /// Use its first listed placement, otherwise its first usable placement,
  /// otherwise its first placement. Test each box in its placement frame.
  std::vector<ViewpointGroupDesc> viewpointGroupsOf(const X3DNode *vp);
  bool viewpointRetainsOffsets(const X3DNode *vp);

  /// The projection parameters a camera takes from viewpoint `vp` (null: none
  /// bound) and NavigationInfo `nav` (null: none bound). §23.3.1: a positive
  /// nearDistance / farDistance sets the plane; otherwise §23.4.4: near is half
  /// the avatarSize collision radius and far the visibilityLimit (0: no limit,
  /// the default far plane stays). All in the viewpoint's coordinate system.
  static void applyViewpointProjection(extract::CameraDesc &cam, const X3DNode *vp,
                                       const X3DNode *nav);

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
  Mat4 viewMatrix(const X3DNode *layer) const { return cameraPose(layer).inverse(); }
  /// Camera->world matrix of `layer`: the inverse of viewMatrix(layer), built
  /// directly so the viewer's position and axes carry no inversion rounding.
  Mat4 cameraPose(const X3DNode *layer) const;
  /// Viewer position / up of `layer`, as cameraWorldPosition() / cameraWorldUp().
  SFVec3f cameraWorldPosition(const X3DNode *layer) const {
    return cameraPose(layer).transformPoint(SFVec3f{0, 0, 0});
  }
  SFVec3f cameraWorldUp(const X3DNode *layer) const {
    return cameraPose(layer).transformDirection(SFVec3f{0, 1, 0});
  }

  /// World->camera (view) matrix of the navigation layer. An absolute host pose
  /// takes precedence; otherwise view = worldOf · authoredPose · navOffset ·
  /// headPose. Authored position/orientation stay pristine (§23.2.3). With no
  /// bound Viewpoint, the layer uses its default navigation camera.
  Mat4 viewMatrix() const { return cameraPose().inverse(); }
  /// Camera->world matrix of the navigation layer (the inverse of viewMatrix()).
  Mat4 cameraPose() const;

  /// The viewer of a layer with no bound Viewpoint: at the Viewpoint default
  /// position (0 0 10) with the default orientation (§23.4.7), looking down -Z.
  static Mat4 defaultViewerPose() { return Mat4::translation(SFVec3f{0, 0, 10}); }

  /// Camera-to-world base of the navigation layer before head tracking: the
  /// bound or default Viewpoint's world pose and navigation offset.
  Mat4 viewerBasePose() const;

  /// Authored camera-to-world pose of the bound Viewpoint, or identity if none.
  /// Includes its ancestor frame (first path) and GeoViewpoint tangent frame;
  /// excludes navigation, head tracking, and the absolute host override.
  Mat4 boundViewpointWorldPose() const;

  /// A viewpoint's authored pose in its parent frame: position + orientation,
  /// or the GeoViewpoint tangent frame (§25.3.11).
  Mat4 viewpointLocalPose(const X3DNode &vp) const;

  // Per-viewpoint user offset (process-local; §23.3.1 relative viewing transform).
  const ViewpointOffset &viewpointOffset(const X3DNode *vp) const;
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
  bool setViewerWorldPose(const Mat4 &pose);
  /// Resume the bound Viewpoint (or the default viewer) + stored head pose.
  void clearViewerWorldPose() { viewerWorldPose_.reset(); }

  /// Set the world-to-clip matrices for VisibilitySensor. Matrices are
  /// column-major with clip depth -w to +w. Non-finite matrices are ignored.
  /// An empty effective list restores the bound-viewpoint frustum. Returns
  /// false if the system is absent or the list has more than 16 entries.
  bool setViewVolumes(std::span<const Mat4> worldToClip);

  // Relative head tracking, composed after navigation when no world override is set.
  // Writes remain stored while overridden and take effect when it is cleared.
  // Every component must be finite: a NaN or infinite one throws
  // invalid_argument and leaves the stored pose unchanged.
  void setHeadPose(const SFVec3f &pos, const SFRotation &ori);
  const HeadPose &headPose() const { return head_; }

  /// Viewer world-space position = camera-to-world translation.
  SFVec3f cameraWorldPosition() const {
    return cameraPose().transformPoint(SFVec3f{0, 0, 0});
  }
  /// Viewer world-space up vector (+Y of the camera frame).
  SFVec3f cameraWorldUp() const {
    return cameraPose().transformDirection(SFVec3f{0, 1, 0});
  }

  /// The rigid pose setViewerWorldPose would store for `pose`, or nullopt when
  /// it rejects the matrix (see there).
  static std::optional<Mat4> rigidViewerPose(const Mat4 &pose);

  /// Keep host-owned nodes live while they are unreachable from the scene
  /// roots: their fields, ROUTEs and attached systems keep working when a graph
  /// edit detaches them. They are not render roots. The caller attaches its own
  /// systems; this only records liveness.
  void retainNodes(const std::vector<std::shared_ptr<X3DNode>> &nodes);

private:
  friend class EventCascade;
  friend class X3DTimeDependentSystem;
  void addTimingFilter(std::function<bool(const FieldAddress &, const std::any &)> filter);
  void postElapsedTime(X3DNode *node, SFTime elapsed);

  friend class TimeSensorSystem;
  void postTimeSensorOutputs(X3DNode *node, SFTime time, SFFloat fraction);

  template<class, class> friend class InterpolatorSystem;
  void postInterpolatorOutput(X3DNode *node, const EventCascade::AnimationValue &value);

  friend class NavigationSystem;
  friend class ViewpointBindSystem;
  X3DNode *navigationViewpoint();
  const X3DNode *defaultNavigationViewpoint(const X3DNode *layer) const;
  Mat4 defaultNavigationPose(const X3DNode *layer) const;

  using NodeRefs = std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>>;

  // collectSubtreeNodes that also records an owning reference per node, so a
  // node that leaves the scene can be told apart from one that was destroyed.
  void collectSubtreeRefs(const std::shared_ptr<X3DNode> &root,
                          std::unordered_set<const X3DNode *> &nodes, NodeRefs &refs,
                          std::vector<X3DNode *> &order, std::size_t depth = 0) const;

  // Drop the kept ROUTEs and the removed mark of removed nodes that have since
  // been destroyed, so neither grows with every removal and a node built at a
  // dead node's address starts clean.
  void purgeParkedRoutes();
  // removed_ membership; clears a stale entry left at a destroyed node's address.
  bool removedNode(const X3DNode *node);

  void retireResourceNodes(const std::unordered_set<const X3DNode *> &nodes,
                           const X3DNode *mount);
  void detachNodes(const std::unordered_set<const X3DNode *> &nodes, bool eraseAuthorFields,
                   const X3DNode *mount);
  std::vector<const X3DNode *> detachOrder(const std::unordered_set<const X3DNode *> &nodes,
                                          const X3DNode *mount = nullptr) const;
  void attachNode(X3DNode *node);
  using AttachmentLists = std::unordered_map<std::uint64_t, std::vector<System *>>;
  void attachOwnedNode(X3DNode *node, AttachmentLists *lists = nullptr);

  struct InitialTree;
  friend class RuntimeSession;
  friend class InlineRuntimeSystem;
  friend class extract::SceneExtractor;
  // A pull hint for the last placement edit. It is usable only across this
  // exact revision interval. Retired identities are never dereferenced.
  struct PlacementEdit {
    std::uint64_t before = 0, after = 0;
    const X3DNode *parent = nullptr;
    std::optional<std::size_t> firstChild; // addChildren, otherwise Inline
    std::vector<const X3DNode *> retired;
    std::uint64_t generation = 0;
  };
  PlacementEdit placementEdit_;
  std::vector<const X3DNode *> placementEditPath() const;
  struct InlineMount {
    X3DNode *geometryParent;
    SFNode node;
    std::size_t end = 0;
  };
  bool canEditInlineTree(const Scene &scene) const;
  std::optional<std::size_t> inlineDepth(const X3DNode *mount) const;
  std::vector<X3DNode *> refreshInlineMounts(Scene &scene, std::vector<InlineMount> &mounts);
  bool appendInlineTrees(Scene &scene, std::vector<InlineMount> &mounts, InitialTree &tree);
  void removeInlineTree(Scene &scene, const SFNode &mount,
                        const std::unordered_set<const X3DNode *> &nodes);
  void finishInlineEdit(const Scene &scene);
  std::vector<X3DNode *> indexSceneTree(Scene &scene, InitialTree &tree);
  std::vector<X3DNode *> initializeSceneGraph(Scene &scene, std::string_view worldUrl,
                                             bool forSession);
  BridgeResult bridgeInitialTree(Scene &scene);
  void attachTreeOwners(InitialTree &tree);
  static void normalizeBridgeUnits(Scene &scene);
  bool captureUnitlessSubtree(Scene &scene, const SFNode &node, const X3DNode *parent,
                              std::size_t depth, InitialTree &tree, const X3DNode *mount = nullptr);
  void captureSceneNodes(Scene &scene, InitialTree *initialTree = nullptr);
  void indexStaticInstancePeers(const Scene &scene);
  ProtoPeersByPrimary orderedProtoPeers() const;
  void freezeStaticChildren(const X3DNode *node, std::unordered_set<const X3DNode *> &frozen) const;
  void rebuildStaticMembership(const std::unordered_set<const X3DNode *> &nodes);
  friend BridgeResult buildRoutes(Scene &scene, X3DExecutionContext &ctx);

  void rootNodesChanged(Scene &scene);

  // An SFNode/MFNode write made while removal events drain (a beforeDetach
  // handler or a ROUTE it fires) asks for another pass instead of re-entering:
  // the outer walk would otherwise report the same removals twice and then
  // overwrite the inner pass's sceneNodes_ with its own stale walk.
  void synchronizeSceneNodes();

  void synchronizeSceneNodesOnce();

  void flushDetachedNodes();

  /// Map a delivered field to dirty flags on its node.
  // A field was written (cascade delivery or writeField): feed dirty tracking,
  // then the Systems that react to inputOutput writes.
  void onFieldWritten(const FieldAddress &a, std::any retained, const std::any &value,
                      const FieldWriteEffects *effects = nullptr);
  bool hasFieldListeners() const;
  void notifyFieldListeners(const FieldAddress &a, const std::any &value);
  void indexProtoInterfaces(const Scene &scene);
  std::any readProtoOutputSource(const FieldAddress &source, X3DFieldType type) const;

  // `replaced`: the node values the write replaced, when known.
  void classifyDirty(const FieldAddress &a, const std::vector<const X3DNode *> *replaced,
                     const FieldWriteEffects *prepared);
  void updateChildReferences(const FieldAddress &a, const std::vector<const X3DNode *> *replaced);
  // A write to scene node `node` kept every node it replaced among its
  // children: add and attach the new subtrees and return true. Otherwise
  // change nothing and return false.
  bool attachAddedChildren(const X3DNode *node, const std::vector<const X3DNode *> &replaced);

  // Declare before every dependent system so the owner also survives their teardown.
  const std::shared_ptr<const geo::GeoProjection> geoProjection_ = geo::builtinProjectionOwner();
  std::shared_ptr<DynamicFieldStore> authorFields_ = std::make_shared<DynamicFieldStore>();
  mutable bool authorOwnerFixed_ = false;
  const Scene *scene_ = nullptr; // scene for services that need document topology
  Scene::InlineScenes inlineScenes_; // traversal snapshot, like sceneRoots_
  CallbackLifetime callbacks_; // revoked in destructor body before any members
  EventGraph graph_;
  EventCascade cascade_{graph_, authorFields_};
  // The bridge may insert an interaction system ahead of one it installed earlier.
  friend std::shared_ptr<NavigationSystem>
  attachInteraction(Scene &, X3DExecutionContext &, InteractionOptions,
                    std::function<void(const AnchorActivation &)>, std::string);
  // Owners of the nodes enrolled in systems_, held from attach until their
  // detach. Systems keep raw node pointers between those calls; this keeps
  // every such pointer valid whichever path dropped the scene's last owner.
  // Declared before systems_ so the nodes outlive the systems at teardown.
  OrderedNodeMap<const X3DNode, std::shared_ptr<X3DNode>> attachedOwners_;
  std::vector<std::shared_ptr<System>> systems_;
  std::vector<std::function<void()>> scriptShutdown_;
  std::vector<std::weak_ptr<X3DNode>> sceneRoots_;
  std::vector<std::shared_ptr<X3DNode>> retainedNodes_;
  std::unordered_set<const X3DNode *> sceneNodes_;
  NodeRefs nodeRefs_;      // owning references of sceneNodes_, from the last walk
  std::unordered_multimap<const X3DNode *, const X3DNode *> staticInstancePeers_;
  std::vector<Scene::ProtoPeerPlacement> protoPeerPlacements_;
  static constexpr int kMaxSceneSyncPasses = 64;
  bool synchronizingScene_ = false;
  bool resyncScene_ = false;
  NodeRefs parkedRoutes_;  // removed nodes whose ROUTEs stay until they die
  static constexpr std::size_t kParkedPurgeMin = 64;
  std::size_t parkedPurgeAt_ = 0; // parkedRoutes_ size that triggers the next scan
  std::size_t loosePurgeAt_ = 0;  // cascade_.loose_ size that triggers the next scan
  // A node at an address whose loose entry has expired starts clean.
  void clearDeadLoose(const X3DNode *node);
  std::unordered_set<const X3DNode *> pendingDetach_;
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> retiringBindingSources_;
  std::vector<std::any> retainedNodeValues_;
  std::uint64_t sceneTopologyRevision_ = 0;
  std::vector<std::function<void(X3DExecutionContext &)>> beforeInitialCascade_;
  std::array<std::vector<std::function<void(X3DExecutionContext &)>>, 3> postCascade_;
  DirtyTracker dirty_;
  DirtyTracker pendingDirty_;
  bool sceneGraphBuilt_ = false;
  TransformSystem transforms_{geoProjection_};
  BoundsSystem bounds_;
  BindingSystem bindings_;
  ForcedLodLevels forcedLodLevels_;
  PickSystem pick_{geoProjection_};
  PointerState pointer_;      // latest state, written by the host
  PointerState pointerTick_;  // the state this tick's systems see
  KeyState keys_;
  std::optional<Mat4> viewerWorldPose_; // host-owned absolute camera override
  HeadPose head_;                                          // head seam
  layout::Surface surface_;                                // §36 drawing surface
  // Private default cameras are created on demand by navigation. They have
  // no scene identity and never occupy a binding stack.
  std::unordered_map<const X3DNode *, std::unique_ptr<X3DNode>> defaultViewpoints_;
  std::unordered_map<const X3DNode *, ViewpointOffset> offsets_; // per-viewpoint user offset
  BindTransition lastVpTransition_ = BindTransition::None; //
  double now_ = 0.0;
  std::uint64_t tickGeneration_ = 0; // monotonic advance count; see tickGeneration()
  std::optional<std::uint64_t> viewpointJumpTick_;
  std::uint64_t viewpointLandingRevision_ = 0;
  std::optional<std::uint64_t> viewpointFrameTick_;
  const X3DNode *framedLayer_ = nullptr;
  // The last two generations whose tick ended with changes; see
  // droppedDirtyGeneration().
  std::uint64_t lastDirtyGeneration_ = 0;
  std::uint64_t previousDirtyGeneration_ = 0;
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
    bool protoOutput = false;
  };
  struct ProtoOutput {
    X3DFieldType type;
    std::vector<FieldAddress> sources;
    std::optional<double> time;
    std::any value;
  };
  std::unordered_map<FieldAddress, ProtoInterfaceField> protoInterfaces_;
  std::unordered_map<FieldAddress, ProtoOutput> protoOutputs_;
  std::unordered_map<FieldAddress, std::vector<FieldAddress>> protoOutputsBySource_;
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
