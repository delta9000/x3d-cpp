// X3DExecutionContext.hpp
#ifndef X3D_RUNTIME_EXECUTION_CONTEXT_HPP
#define X3D_RUNTIME_EXECUTION_CONTEXT_HPP

#include "Aabb.hpp"
#include "BindingStack.hpp"
#include "ChangeLog.hpp"
#include "CoreTypes.hpp"
#include "DynamicField.hpp"
#include "DirtyTracker.hpp"
#include "FieldValueFwd.hpp"
#include "FontMetrics.hpp"
#include "HeadPose.hpp"
#include "KeyState.hpp"
#include "Mat4.hpp"
#include "NodeIdentity.hpp"
#include "NurbsEval.hpp"
#include "OrderedNodeMap.hpp"
#include "PointerState.hpp"
#include "RenderItemRefs.hpp"
#include "PlacementEdit.hpp"
#include "RenderItemView.hpp"
#include "ViewpointMarks.hpp"
#include "ViewpointOffset.hpp"
#include "X3DEventCascadeDecl.hpp"
#include "X3DEventGraph.hpp"
#include "X3DFieldAddress.hpp"
#include "X3DScene.hpp"
#include "X3DSystem.hpp"

#include <any>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d { struct Budget; }

namespace x3d::runtime {

namespace extract { class SceneExtractor; }
namespace geo { class GeoProjection; }
namespace layering { class LayerIndex; }
namespace layout {
struct FrameSource;
struct Surface;
}
class TransformSystem;
class BoundsSystem;
class PickSystem;
struct AvatarSweep;
struct DrawnRegion;
struct PickLayer;
struct PickResult;
struct ExternProtoSplice;
struct BridgeResult;
struct SessionBuild;
struct AnchorActivation;
struct InteractionOptions;
class NavigationSystem;
class BrowserState;

struct ViewPixels { int width, height; };

/// World-space inputs for distance selection and viewer-aligned Billboards.
struct ViewEye {
  SFVec3f position{};
  SFVec3f up{0, 1, 0};
  bool operator==(const ViewEye &) const = default;
};

/// One host view: a wall, an eye or a viewport.
struct ViewVolume {
  Mat4 worldToClip;
  ClipDepth depth = ClipDepth::MinusOneToOne;
  std::optional<ViewEye> eye = {}; ///< Absent: a perspective matrix defines it.
  ViewPixels pixels{0, 0};         ///< 0 x 0: unknown.
};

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
const char *fieldWriteResultName(FieldWriteResult r);

/// A ViewpointGroup enclosing a viewpoint (§23.4.7).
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

/// Owns the route graph, cascade, active systems and simulation clock.
class X3DExecutionContext {
public:
  X3DExecutionContext();
  /// Bind the scene field owner and resolve null to the built-in backend once.
  explicit X3DExecutionContext(std::shared_ptr<DynamicFieldStore> fields,
                               std::shared_ptr<const geo::GeoProjection> projection = {},
                               extract::nurbs::NurbsWeightMode weightMode =
                                   extract::nurbs::NurbsWeightMode::Premultiplied);

  /// Immutable backend selection shared by all runtime paths in this context.
  const geo::GeoProjection &geoProjection() const;
  extract::nurbs::NurbsWeightMode nurbsWeightMode() const;

  /// Access fixes the field owner. Bind a parsed scene before the first access.
  DynamicFieldStore &authorFields() const;

  void bindSceneAuthorFields(const Scene &scene);
  // The cascade, scene bindings and handlers refer to this exact address.
  X3DExecutionContext(const X3DExecutionContext &) = delete;
  X3DExecutionContext &operator=(const X3DExecutionContext &) = delete;
  X3DExecutionContext(X3DExecutionContext &&) = delete;
  X3DExecutionContext &operator=(X3DExecutionContext &&) = delete;
  ~X3DExecutionContext();

  /// Retirement is terminal and idempotent. A call in flight returns false without
  /// revoking callbacks. Defer teardown until the operation returns.
  [[nodiscard]] bool retireCallbacks() noexcept;

  std::function<bool()> callbackLease() const;

  /// Handlers expire when either the activation or the behavior system retires.
  template <class F> auto guardCallback(System &owner, F callback) const {
    return callbacks_.guard(owner.callbacks_.guard(std::move(callback)));
  }

  template <class F> auto guardInputFilter(System &owner, F filter) const {
    return callbacks_.guardOr(owner.callbacks_.guardOr(std::move(filter), true), true);
  }

  /// Routes to nodes outside the scene expire with the supplied owners.
  void addRoute(const FieldAddress &from, const FieldAddress &to);
  void addRoute(const FieldAddress &from, const FieldAddress &to,
                const std::shared_ptr<X3DNode> &fromOwner,
                const std::shared_ptr<X3DNode> &toOwner);
  std::shared_ptr<X3DNode> sceneNodeRef(const X3DNode *node) const;
  void removeRoute(const FieldAddress &from, const FieldAddress &to);

  /// Resolve and validate DEF-named ROUTEs. X3DSceneBridge.hpp defines BridgeResult.
  BridgeResult buildFrom(Scene &scene);
  /// buildSceneGraph and buildFrom in one walk. RuntimeSession builds this way.
  SessionBuild buildForSession(Scene &scene, std::string_view worldUrl, const Budget &budget);
  /// The scene has to outlive the context's last tick, which can still read it.
  void buildSceneGraph(Scene &scene);
  void buildSceneGraph(Scene &scene, std::string_view worldUrl);
  void refreshSceneTopology(Scene &scene);

  void attachResolvedExterns(Scene &scene, const std::vector<ExternProtoSplice> &splices,
                             std::size_t firstBodyRoute);
  /// Insert a root node at `index` (past the end appends). False when the
  /// node is null, already a root, or not allowed at the root.
  bool addRootNode(Scene &scene, std::shared_ptr<X3DNode> node,
                   std::size_t index = static_cast<std::size_t>(-1));
  bool removeRootNode(Scene &scene, const X3DNode *node);
  /// Make `roots` the scene's root nodes, in that order. Roots that stay keep
  /// their state; a node addRootNode refuses is left out.
  void setRootNodes(Scene &scene, const std::vector<std::shared_ptr<X3DNode>> &roots);
  /// Call after editing Scene::rootNodes or Scene::protoPeerNodes directly.
  void rootNodesChanged(Scene &scene);
  /// Call after adding PROTO instances to Scene::expandedSources and
  /// protoRedirects without placing them.
  void addProtoInterfaces(const Scene &scene, const std::vector<const X3DNode *> &instances);
  /// Call after removing the entries of instances that no longer exist.
  void removeProtoInterfaces(const std::unordered_set<const X3DNode *> &instances);
  void attachNewSubtree(X3DNode *root);
  bool isStaticDescendant(const X3DNode *node) const;
  void collectSubtreeNodes(const X3DNode *root,
                           std::unordered_set<const X3DNode *> &nodes,
                           std::size_t depth = 0,
                           std::vector<const X3DNode *> *order = nullptr) const;

  /// Keep owned nodes' ROUTEs until destruction when eraseAuthorFields is false.
  void detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                   bool eraseAuthorFields = true);

  /// Retain departing bindables until the cascade delivers unbind.
  void retireResourceNodes(const std::unordered_set<const X3DNode *> &nodes);

  /// Call after direct topology edits that bypass field writes and the cascade.
  void markSceneTopologyChanged();
  std::uint64_t sceneTopologyRevision() const;
  /// The nodes whose child nodes changed at each sceneTopologyRevision(): an
  /// Inline when it loads or unloads its scene, and null for the root nodes.
  /// It does not reach back past a change that names no parent. An output that
  /// only reports nodes (PointPickSensor.pickedGeometry) is left out.
  const ChangeLog &structureChanges() const { return structureChanges_; }
  /// The last structural edit. It covers sceneTopologyRevision() only while
  /// its `after` equals that revision.
  const PlacementEdit &placementEdit() const { return placementEdit_; }
  /// The nodes from a root down to this one. Empty if a parent is shared, the
  /// node is not in the scene, or its fields are part of a geometry.
  std::vector<const X3DNode *> uniquePlacementPath(const X3DNode *node) const;
  /// The PROTO instances in Scene::protoPeerPlacements that left the scene. One
  /// whose own peers still name it has left too, though it is in sceneNodes().
  std::unordered_set<const X3DNode *> removedInstances(const Scene &scene);
  /// The PROTO instances of the document and its Inlines that left the scene
  /// since the last call, by the key they have in Scene::expandedSources.
  std::unordered_map<X3DNode *, std::weak_ptr<X3DNode>> takeDetachedInstances();
  /// Whether this context was built from this very Scene object.
  bool isSceneOf(const Scene &scene) const { return scene_ == &scene; }

  /// Whether the file `node` was read from declares X3D `version` or later.
  /// False for a node of a scene without a declared version.
  bool declaresVersion(const X3DNode &node, core::X3DVersion version) const;

  void clearRoutes();

  /// Systems update in registration order. Post-cascade hooks run in phase order.
  void addSystem(std::shared_ptr<System> system);
  template <class T> T *findSystem() const {
    for (const auto &system : systems_)
      if (auto *match = dynamic_cast<T *>(system.get())) return match;
    return nullptr;
  }
  enum class PostCascadePhase { Particles, Physics, Completion };
  void addPostCascadeHook(std::function<void(X3DExecutionContext &)> hook,
                          PostCascadePhase phase = PostCascadePhase::Completion);

  /// Script prepareEvents precedes the initial cascade and eventsProcessed follows it.
  template <class ScriptSystemT>
  void addScriptSystem(std::shared_ptr<ScriptSystemT> sys) {
    systems_.insert(systems_.begin(), sys);
    beforeInitialCascade_.insert(beforeInitialCascade_.begin(),
        [sys](X3DExecutionContext &ctx) { sys->update(ctx.now(), ctx); });
    scriptShutdown_.push_back([sys] { sys->shutdown(); });
    addPostCascadeHook(
        [sys](X3DExecutionContext &ctx) { sys->runEventsProcessed(ctx); });
    cascade_.addAuthorInputListener(
        [this, sys](const FieldAddress &addr, const FieldInfo &info,
                    const std::any &value) {
          sys->onAuthorInput(addr.node, info, value, *this);
        });
    cascade_.addUnsentListener(
        [sys](const FieldAddress &addr, const FieldInfo &info, const std::any &value) {
          sys->onUnsent(addr.node, info, value);
        });
  }

  /// Ok means queued. Filters run on delivery.
  FieldWriteResult postEvent(X3DNode *node, const std::string &field, std::any value);
  /// Queue the event and keep `node` alive until it is delivered or dropped. Scripts post to
  /// nodes they made, whose only other owner can be the Script itself.
  FieldWriteResult postEvent(const std::shared_ptr<X3DNode> &node, const std::string &field,
                             std::any value);
  FieldWriteResult postPhysicalEvent(X3DNode *node, const std::string &field, std::any value);
  std::optional<X3DFieldType> fieldType(const X3DNode *node, const std::string &field) const;
  /// Typed values must match the declared field type.
  FieldWriteResult postEvent(X3DNode *node, const std::string &field, const FieldValue &value);

  /// A PROTO instance interface field and its resolved storage or body targets.
  struct ProtoInterfaceField {
    std::string name;                 ///< declared interface field name
    X3DFieldType type;                ///< declared interface type
    AccessType access;                ///< declared interface access
    std::vector<FieldAddress> targets; ///< Resolved field addresses, in order
  };
  /// A ROUTE endpoint: a PROTO instance interface field, else the node's own
  /// or author field (`set_`/`_changed` aliases accepted). nullopt for an
  /// unknown field or a StaticGroup descendant. asSource selects the output alias.
  std::optional<ProtoInterfaceField> routeEndpoint(X3DNode &node, const std::string &field,
                                                   bool asSource) const;
  /// Resolve a PROTO interface before body fields. asSource selects the output alias.
  std::optional<ProtoInterfaceField> protoInterfaceField(const X3DNode *node,
                                                         const std::string &field,
                                                         bool asSource = false) const;
  /// The interface fields of PROTO instances that are connected to a field of
  /// one of their body nodes, in no order.
  std::vector<FieldAddress> interfaceFieldsOf(const FieldAddress &bodyField) const;
  /// The same for any field of `bodyNode`.
  std::vector<FieldAddress> interfaceFieldsOf(const X3DNode *bodyNode) const;
  std::optional<FieldInfo> protoFieldInfo(const X3DNode &node, const std::string &field) const;

  /// Queue before mutating storage. Only the first output per timestamp is admitted.
  void postOutputEvent(X3DNode *node, const std::string &field, std::any value);
  void addInputFilter(std::function<bool(const FieldAddress &, const std::any &)> filter);
  void addDeliveryTap(EventCascade::DeliveryTap tap);

  /// Apply writes and notify listeners immediately. Derived state settles at the next tick.
  [[nodiscard]] FieldWriteResult writeField(X3DNode *node, const std::string &field,
                                            const FieldValue &value);
  [[nodiscard]] FieldWriteResult writeField(X3DNode *node, const std::string &field, std::any value);
  [[nodiscard]] FieldWriteResult writePhysicalField(X3DNode *node, const std::string &field,
                                                    std::any value);

  struct TickTimings {
    double systemsAndCascadeMs = 0;
    double postCascadeMs = 0;
    double transformsMs = 0;
    double boundsMs = 0;
  };

  /// Update systems and drain the cascade to quiescence at a single timestamp.
  /// Non-finite times throw invalid_argument before advancing the clock.
  void tick(double now);
  using RetainedInput = EventCascade::RetainedInput;
  using IngressOutcome = EventCascade::IngressOutcome;
  /// Validate all retained inputs before storing any. Later failures can leave partial effects.
  void tick(double now, const std::vector<RetainedInput> &ingress);
  /// A null timings pointer avoids clock reads.
  void tick(double now, TickTimings *timings);
  void tick(double now, TickTimings *timings,
            const std::vector<RetainedInput> &ingress);
  /// Outcomes follow batch order.
  void tick(double now, TickTimings *timings,
            const std::vector<RetainedInput> &ingress,
            std::vector<IngressOutcome> *outcomes);

  /// Nested drains share the current timestamp guards.
  void process();
  /// Drain Script initialization events just before now(), then restore the clock.
  void processBeforeNow(const std::function<void()> &then = {});
  /// Send the isBound and bindTime events of the nodes the read bound (§7.2.2),
  /// in a cascade of their own stamped just before now(), then call `then`.
  /// Takes effect once. The first tick calls it if nothing has before; a caller
  /// must have attached every system and initialized the Scripts.
  void sendInitialBinds(const std::function<void()> &then = {});
  double now() const;
  /// Sets now() before the first tick. No effect after it.
  void startAt(double now);
  /// The time given to startAt(), 0 without it.
  double startedAt() const { return startedAt_; }
  /// Give the viewer `seconds` of its own beyond the scene's time, for a host that
  /// holds now() still while the user goes on navigating. Held keys, analog
  /// movement, WALK's fall and LOOKAT and viewpoint transitions follow the scene's
  /// time plus this; events keep the scene's. A value that is not positive and
  /// finite is ignored. Takes effect on the next tick.
  void advanceViewer(double seconds);
  /// The sum of advanceViewer().
  double viewerLead() const;
  /// Counts completed outer ticks, even when now() repeats.
  std::uint64_t tickGeneration() const;
  /// Most recent nonempty dirty generation before the current tick, or zero.
  std::uint64_t droppedDirtyGeneration() const;
  bool ticking() const;
  /// True while callbacks are live and no guarded call is in flight.
  bool callbacksIdle() const;

  const EventGraph &graph() const;
  /// The most recent tick’s per-node dirty set.
  const DirtyTracker &dirtyTracker() const;
  bool hasPendingFieldChanges() const;
  void markActiveChildChanged(X3DNode *n);
  const Scene::InlineScenes &inlineScenes() const;
  const std::unordered_map<extract::PathKey, int, extract::PathKeyHash> &forcedLodLevels(
      std::optional<std::size_t> view = std::nullopt) const;
  void publishForcedLodLevels(std::unordered_map<extract::PathKey, int, extract::PathKeyHash> levels,
                              std::optional<std::size_t> view = std::nullopt);
  void markContentRefreshed(const X3DNode *n);

  /// First-path transforms. The tracked variant reads context writes since propagation.
  Mat4 worldTransform(const X3DNode *n) const;
  Mat4 worldTransformAny(const X3DNode *n) const;
  /// The rotations alone along that path (TransformSystem::worldRotationAny).
  Mat4 worldRotationAny(const X3DNode *n) const;
  Mat4 worldTransformTracked(const X3DNode *n) const;
  Mat4 worldTransformUnder(const X3DNode *parent, const X3DNode *n) const;
  std::uint64_t transformRevision() const;
  std::uint64_t transformStructureRevision() const;
  const std::vector<const X3DNode *> &sceneRoots() const;
  Aabb localBounds(const X3DNode *n) const;
  /// Local bounds transformed through the parent index, including non-Transform nodes.
  Aabb worldBounds(const X3DNode *n) const;
  Aabb visibleSceneBounds() const;

  struct SoundPlacement {
    Mat4 world;
    const X3DNode *layer;
  };
  struct SoundInstance {
    extract::PathKey path;
    SoundPlacement placement;
  };
  /// Visible Sound and SpatialSound placements, or nullopt without a scene graph.
  std::optional<std::vector<SoundInstance>> visibleSoundInstances() const;

  /// Layer zero is null. Unqualified binding queries use the active navigation layer.
  const layering::LayerIndex &layerIndex() const;
  const X3DNode *layerOf(const X3DNode *n) const;
  const X3DNode *activeLayer() const;
  X3DNode *boundViewpoint() const;
  X3DNode *boundViewpoint(const X3DNode *layer) const;
  void removeBoundNode(X3DNode *node);
  X3DNode *boundNavigationInfo() const;
  X3DNode *boundNavigationInfo(const X3DNode *layer) const;
  X3DNode *boundBackground() const;
  X3DNode *boundBackground(const X3DNode *layer) const;
  X3DNode *boundFog() const;
  X3DNode *boundFog(const X3DNode *layer) const;

  bool bindViewpointFragment(const X3DNode *source, const std::string &fragment);
  bool postViewpointSelection(X3DNode *node);
  /// ISO/IEC 19775-2 6.3.23: select the first, last, next or previous usable
  /// viewpoint of a layer (0 the base layer, 1 on the LayerSet's; none: the
  /// active layer), wrapping around. It replaces the bound one, so the stack
  /// does not grow. A step counts from the last selection posted in this tick,
  /// also while the cascade has yet to deliver it. False for a layer the scene
  /// does not have.
  enum class ViewpointStep { First, Last, Next, Previous };
  bool stepViewpoint(ViewpointStep step, std::optional<int> layer = {});
  bool hasLayer(int id) const;

  /// The world's description, renderer properties and browser options.
  BrowserState &browser();
  const BrowserState &browser() const;

  /// Feed host pointer state between ticks. Layer rays are in bottom-to-top order,
  /// and stay until others are set or, with untilNextPointer, the next setPointer.
  void setPointer(const Ray &worldRay);
  void setPointerLayerRays(std::vector<PointerState::LayerRay> rays, bool untilNextPointer = false);
  void setPointerButton(bool down);
  void setPointerPresent(bool present);
  /// Normalized coordinates, rightward and upward.
  void setPointerScreen(float x, float y);
  void setPointerModifiers(unsigned modifiers);
  /// Puts `state` in place of the host's pointer in every tick, for a press that
  /// does not come from the host's own input, until nothing is given. The host may
  /// go on setting its pointer: ticks see it again afterwards, but not the button
  /// changes that it made and took back meanwhile. A button that is still down when
  /// the pointer is given back goes up in one last tick at the borrowed place.
  void borrowPointer(std::optional<PointerState> state);
  /// Whether that last tick is still to come. Another press waits for it, or the
  /// sensors never see the button go up.
  bool pointerReturning() const;
  bool pointerReservedForNavigation() const;
  /// During a tick, report the oldest pending button edge, otherwise the latest state.
  const PointerState &pointerState() const;

  /// Held keys for navigation and discrete events for KeySensor and
  /// StringSensor. The host writes them between ticks.
  KeyState &keys();
  const KeyState &keys() const;
  bool pointerConsumedBySensor() const;
  void setPointerConsumedBySensor(bool v);

  /// Canonical field write. The value is borrowed for the duration of the callback.
  /// For inputOnly fields it describes the occurrence, otherwise the stored value.
  struct FieldEvent {
    const FieldAddress &address; ///< Canonical (alias-resolved) address.
    X3DNode *node;
    std::string_view field;
    const std::any &value;
    double time;
    std::uint64_t turn;

    /// The static reflection entry, or null for an author (Script) field.
    const FieldInfo *info() const;
    X3DFieldType type() const;
    AccessType access() const;
    std::optional<FieldValue> fieldValue() const;
    operator const FieldAddress &() const;

    FieldEvent(const FieldAddress &a, const std::any &v, double t, std::uint64_t n,
               const DynamicFieldStore *author);
    FieldEvent(const FieldAddress &a, const std::any &v, double t, std::uint64_t n,
               X3DFieldType type);

  private:
    void resolve() const;
    const DynamicFieldStore *author_;
    mutable bool resolved_ = false;
    mutable const FieldInfo *info_ = nullptr;
    mutable X3DFieldType type_ = X3DFieldType::SFBool;
    mutable AccessType access_ = AccessType::InputOutput;
  };

  using ListenerId = std::uint64_t;
  using FieldListener = std::function<void(const FieldEvent &)>;
  /// Called for every admitted write. Owner-tagged listeners expire on detach.
  ListenerId addFieldWriteListener(FieldListener l);
  ListenerId addFieldWriteListener(const X3DNode *owner, FieldListener l);
  /// Only writes to the specified node.
  ListenerId addNodeFieldWriteListener(const X3DNode *node, FieldListener l);
  /// Observe a readable field by canonical name or alias. Invalid fields throw invalid_argument.
  ListenerId observe(const X3DNode *node, std::string_view field, FieldListener l);
  /// Removal takes effect even during dispatch. Unknown registrations return false.
  bool removeListener(ListenerId id);
  void removeFieldWriteListeners(const X3DNode *owner);
  /// Called before the node loses its identity and listeners.
  using NodeDetachListener = std::function<void(const X3DNode *)>;
  ListenerId addNodeDetachListener(NodeDetachListener fn);

  /// Identities stop resolving on detach or destruction. Raw pointers must be in sceneNodes().
  NodeId idOf(const X3DNode *node);
  NodeId idOf(const std::shared_ptr<X3DNode> &node);
  std::shared_ptr<X3DNode> lockById(NodeId id) const;
  X3DNode *nodeById(NodeId id) const;
  const std::unordered_set<const X3DNode *> &sceneNodes() const;

  /// worldOf(node) uses the first path. frameOf and layoutPathFrame include layout frames.
  Mat4 worldOf(const X3DNode *node) const;
  Mat4 frameOf(const X3DNode *node) const;
  Mat4 layoutPathFrame(const extract::PathKey &path, const X3DNode *node,
                       const ViewEye *eye = nullptr) const;
  Mat4 worldOf(const X3DNode *node, const extract::PathKey &viaPath) const;

  /// Process-wide diagnostic count of whole-scene picks.
  static std::atomic<std::uint64_t> pickCalls_;
  static std::uint64_t pickCallCount();
  void setParticlePickSource(
      std::function<std::shared_ptr<const extract::MeshData>(const X3DNode *)> source);
  std::shared_ptr<const extract::MeshData> particlePickMesh(const X3DNode *system) const;
  void setTextBoundsMetrics(extract::FontMetrics metrics, extract::FontShaper shaper = {});
  /// The file that holds a Text or FontLibrary (FontKey::scope), and the files
  /// whose Text can use a FontLibrary in `scope` (FontLibraryDesc::scopes).
  extract::FontScope fontScopeOf(const X3DNode *node) const;
  std::vector<extract::FontScope> fontScopeUsers(extract::FontScope scope) const;
  /// `metrics` or `shaper` told the file of each Text it is asked about. The
  /// result must not outlive this context.
  extract::FontMetrics scopedFonts(extract::FontMetrics metrics) const;
  extract::FontShaper scopedFonts(extract::FontShaper shaper) const;
  /// PickSystem::setMeshLimit() for this scene.
  void setPickMeshLimit(std::size_t positions);
  void setParticleBoundsSource(std::function<Aabb(const X3DNode *)> source);
  /// Schedule a bounds update without a field write.
  void markBoundsChanged(X3DNode *n);

  PickResult pick(const Ray &worldRay) const;
  /// `picture`: what the ray points into, if not the layer's camera and the surface.
  PickResult pick(const Ray &worldRay, const X3DNode *layer,
                  const extract::Picture *picture = nullptr) const;
  /// Pick the first hit in top-to-bottom layer order.
  PickResult pickPointer() const;
  PickResult pickPointerLayer(const PointerState::LayerRay &bearing) const;
  /// The pointer's ray in `layer`, for content drawn in `region`. Content of a
  /// Viewport node has a projection of its own, and so another ray. Nothing when
  /// the pointer has no position in the picture. `view`: the indexed view to
  /// stay in when the pointer has gone on to another.
  std::optional<Ray> pointerRay(const X3DNode *layer, const DrawnRegion &region,
                                std::optional<std::size_t> view = {}) const;
  /// Where the picture of the pointer draws the end of `path`.
  DrawnRegion pointerRegion(const X3DNode *layer, const extract::PathKey &path) const;
  /// Return the closest collision in the active layer and its enclosing Collision nodes.
  PickResult collide(const Ray &worldRay, float maxDist,
                     std::vector<X3DNode *> *groups = nullptr) const;
  /// Zero travel tests existing contact.
  PickResult collideAvatar(const AvatarSweep &sweep,
                           std::vector<X3DNode *> *groups = nullptr) const;

  extract::CameraDesc cameraOf(const X3DNode *layer, std::size_t view = 0) const;
  /// Validate an indexed draw and warn once when a second view lacks volumes.
  const ViewEye *drawViewEye(std::size_t index) const;
  /// Document order, with authored poses and the camera each binding would give.
  std::vector<ViewpointDesc> viewpoints(const X3DNode *layer);
  std::vector<ViewpointDesc> viewpoints();
  /// Every layer's viewpoints in scene document order: layer zero's list, with
  /// each LayerSet layer's list where the LayerSet stands among the roots.
  /// `bound` is each viewpoint's state in its own layer.
  std::vector<ViewpointDesc> sceneViewpoints();
  /// Outer to inner, preferring the first listed placement, then the first usable one.
  std::vector<ViewpointGroupDesc> viewpointGroupsOf(const X3DNode *vp);
  bool viewpointRetainsOffsets(const X3DNode *vp);
  static void applyViewpointProjection(extract::CameraDesc &cam, const X3DNode *vp,
                                       const X3DNode *nav);

  /// Update when the drawing surface size or pixel density changes.
  void setSurface(const layout::Surface &surface);
  const layout::Surface &surface() const;
  layout::Surface viewSurface(std::optional<std::size_t> index) const;
  layout::FrameSource frameSource(std::optional<std::size_t> index = {}) const;

  /// The active layer uses the host pose. Other layers use their own bound viewpoints.
  Mat4 viewMatrix(const X3DNode *layer) const;
  Mat4 cameraPose(const X3DNode *layer) const;
  SFVec3f cameraWorldPosition(const X3DNode *layer) const;
  SFVec3f cameraWorldUp(const X3DNode *layer) const;
  Mat4 viewMatrix() const;
  Mat4 cameraPose() const;
  static Mat4 defaultViewerPose();
  /// The layer's eye without head tracking or a host pose; the active layer by default.
  Mat4 viewerBasePose() const;
  Mat4 viewerBasePose(const X3DNode *layer) const;
  Mat4 boundViewpointWorldPose() const;
  Mat4 boundViewpointWorldPose(const X3DNode *layer) const;
  Mat4 viewpointLocalPose(const X3DNode &vp) const;
  const ViewpointOffset &viewpointOffset(const X3DNode *vp) const;
  void setViewpointOffset(X3DNode *vp, const ViewpointOffset &off);
  /// The viewpoint that navigation moves: the bound one, or else a default one
  /// this layer keeps outside the scene, created by the first call.
  X3DNode *navigationViewpoint();
  X3DNode *navigationViewpoint(const X3DNode *layer);
  /// Written and read by the bind, navigation and view-dependent systems.
  ViewpointMarks &viewpointMarks();

  /// A rigid camera-to-world override persists across binds. Invalid poses leave it unchanged.
  static constexpr float kViewerPoseTolerance = 1e-3f;
  bool setViewerWorldPose(const Mat4 &pose);
  void clearViewerWorldPose();
  /// Up to 16 views. An empty list restores the viewpoint frustum. Returns
  /// false, changing nothing, for too many views, a non-finite eye, a zero up
  /// vector, a size with one zero or negative side, or no view-dependent system.
  bool setViews(std::span<const ViewVolume> views);
  /// setViews from parallel lists: one depth range, and one eye and one
  /// positive size per matrix unless that list is empty.
  bool setViewVolumes(std::span<const Mat4> worldToClip, std::span<const ViewEye> eyes = {},
                      ClipDepth depth = ClipDepth::MinusOneToOne,
                      std::span<const ViewPixels> pixels = {});
  /// Null for an absent index or a matrix without a usable eye.
  const ViewEye *viewEye(std::size_t index) const;
  std::size_t viewCount() const; ///< views in the last accepted setViews
  /// Null for an absent index or a matrix without an inverse.
  const extract::HostProjection *viewProjection(std::size_t index) const;
  /// Pick the navigation layer with an indexed eye. Throws if the index has no eye.
  PickResult pickForView(const Ray &worldRay, std::size_t index) const;
  /// Every hit of a ray in one layer, for the bound camera or an indexed view.
  /// The visitor gets the hit, its placement path and the path's draw order,
  /// and returns the distance beyond which it needs no more hits. Returns true
  /// if the walk ran out of visits. Throws if the index has no eye.
  bool visitPicks(const Ray &worldRay, PickLayer layer, std::optional<std::size_t> view,
                  const std::function<float(PickResult &&, const extract::PathKey &, std::size_t)> &visit) const;
  /// Head tracking applies after navigation when no world override is active.
  void setHeadPose(const SFVec3f &pos, const SFRotation &ori);
  const HeadPose &headPose() const;
  SFVec3f cameraWorldPosition() const;
  SFVec3f cameraWorldUp() const;
  static std::optional<Mat4> rigidViewerPose(const Mat4 &pose);

  /// Keep unreachable nodes live without making them render roots.
  void retainNodes(const std::vector<std::shared_ptr<X3DNode>> &nodes);

  /// Whether a node of `value` (SFNode or MFNode) contains `node`, or is it. A
  /// Script field that names an ancestor does not count.
  bool wouldContain(const X3DNode &node, const std::any &value) const;
  /// The scene nodes that name `node` in a field, each once. The first call
  /// after a load reads the whole scene.
  std::vector<const X3DNode *> parentsOf(const X3DNode *node);

private:
  using NodeSet = std::unordered_set<const X3DNode *>;
  // What the host has on screen when it gives this ray. Its size is 0, for the
  // surface, unless it is that of an indexed view.
  std::shared_ptr<const extract::Picture> pictureNow(const X3DNode *layer, const Ray &ray) const;
  FieldWriteResult nodeWriteResult(const std::vector<FieldAddress> &targets, const std::any &value);
  FieldWriteResult nodeWriteResult(X3DNode *node, const std::string &field, const std::any &value);
  FieldAddress canonical(const FieldAddress &a) const;
  void installFieldWriteObserver();
  std::optional<FieldInfo> protoOutputField(const X3DNode &node, const std::string &field) const;
  bool isUnboundLayoutLayer(const X3DNode *layer) const;
  bool mayBecomeRoot(const Scene &scene, const std::shared_ptr<X3DNode> &node) const;
  /// The nodes that `value` adds to a field of `node`. All of `value` when the
  /// others have to be looked at too.
  std::any addedNodes(const X3DNode &node, const FieldInfo &field, const std::any &value) const;
  bool wouldCrossStaticGroup(const std::any &value, const NodeSet *stagedNodes = nullptr,
                             const NodeSet *stagedFrozen = nullptr) const;

  friend class EventCascade;
  friend class SceneStage;
  friend class X3DTimeDependentSystem;
  void addTimingFilter(std::function<bool(const FieldAddress &, const std::any &)> filter);
  void postElapsedTime(X3DNode *node, SFTime elapsed);
  friend class TimeSensorSystem;
  void postTimeSensorOutputs(X3DNode *node, SFTime time, SFFloat fraction);
  template<class, class> friend class InterpolatorSystem;
  template<class, class> friend class SplineInterpolatorSystem;
  friend class SquadOrientationInterpolatorSystem;
  friend class EaseInEaseOutSystem;
  // Queue the single output of a built-in interpolator without boxing it.
  // A node of a derived type takes postOutputEvent.
  template<class NodeT>
  void postInterpolatorOutput(NodeT *node, const char *field, const AnimationValue &value) {
    postInterpolatorOutput(node, field, value, typeid(*node) == typeid(NodeT));
  }
  void postInterpolatorOutput(X3DNode *node, const char *field, const AnimationValue &value, bool builtin);
  const X3DNode *defaultNavigationViewpoint(const X3DNode *layer) const;
  Mat4 defaultNavigationPose(const X3DNode *layer) const;

  using NodeRefs = std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>>;
  void collectSubtreeRefs(const SFNode &root, NodeSet &nodes, NodeRefs &refs,
                          std::vector<X3DNode *> &order, std::size_t depth = 0) const;
  void clearDeadLoose(const X3DNode *node);
  void purgeParkedRoutes();
  bool removedNode(const X3DNode *node);

  void retireResourceNodes(const NodeSet &nodes, const X3DNode *mount);
  /// How many of this context's traversal snapshots own a loaded Inline, and
  /// drop one that left the scene from them.
  long inlineSnapshotOwners(const X3DNode *inl) const;
  void dropInlineSnapshots(const X3DNode *inl);
  /// Follow a change of the nodes that loaded resources place in the scene.
  void resourceNodesChanged(Scene &scene);
  void detachNodes(const NodeSet &nodes, bool eraseAuthorFields, const X3DNode *mount);
  void noteDetachedInstances(const NodeSet &nodes);
  std::vector<const X3DNode *> detachOrder(const NodeSet &nodes,
                                          const X3DNode *mount = nullptr) const;
  void attachNode(X3DNode *node);
  using AttachmentLists = std::unordered_map<std::uint64_t, std::vector<System *>>;
  /// Attach only what `seen` does not hold yet, and add it there.
  void attachNewSubtree(X3DNode *root, std::unordered_set<const X3DNode *> &seen);
  void attachOwnedNode(X3DNode *node, AttachmentLists *lists = nullptr);

  struct InitialTree;
  friend class InlineRuntimeSystem;
  // What one write changed. The scene graph fills all but `replaced`.
  struct ChildEdit {
    std::vector<const X3DNode *> replaced;
    std::vector<const X3DNode *> dropped, retired, kept;
    std::vector<std::shared_ptr<X3DNode>> added; // new to the scene
    const X3DNode *parent = nullptr;             // null for the root list
    std::size_t steps = 0;  // further writes of this list while its removals drained
    std::vector<ChildEdit> deferred{}; // edits made while the removals drained or new nodes attached
    const NodeSet *arriving = nullptr; // new nodes that sceneNodes_ does not hold yet
    bool joined = false;    // one of those, applied after the first
    bool scoped = false;    // the whole scene was not walked
    bool echo = false;      // this write repeats the list of the edit before it
  };
  struct Deferring;
  ChildEdit *draining_ = nullptr; // the edit whose removals drain or whose nodes attach
  void recordChildEdit(const X3DNode *parent, const std::vector<const X3DNode *> &before, const MFNode &now,
                       std::uint64_t revision, ChildEdit &&edit);
  void recordPeerEdit(const Scene &scene, const std::vector<const X3DNode *> &peers,
                      std::uint64_t revision, ChildEdit &&edit);
  PlacementEdit placementEdit_;
  struct InlineMount {
    X3DNode *geometryParent;
    SFNode node;
    std::size_t end = 0;
  };
  bool canEditInlineTree(const Scene &scene) const;
  bool canEditInlineGraph(const Scene &scene) const;
  std::optional<std::size_t> inlineDepth(const X3DNode *mount) const;
  std::vector<X3DNode *> refreshInlineMounts(Scene &scene, std::vector<InlineMount> &mounts);
  bool appendInlineTrees(Scene &scene, std::vector<InlineMount> &mounts, InitialTree &tree);
  bool appendInlineGraphs(Scene &scene, std::vector<InlineMount> &mounts, InitialTree &tree);
  bool removeInlineGraph(Scene &scene, const SFNode &mount, const NodeSet &nodes);
  void syncInlineSites(const std::vector<const X3DNode *> &sites);
  bool ancestorsCurrent(std::vector<const X3DNode *> nodes) const;
  bool layersFollowEdits() const;
  void removeInlineTree(Scene &scene, const SFNode &mount, const NodeSet &nodes);
  void finishInlineEdit(const Scene &scene, const std::vector<InlineMount> &mounts);
  /// markSceneTopologyChanged for content that came to or left these Inlines.
  void markMountsChanged(const std::vector<InlineMount> &mounts);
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
  /// The nodes that lead to a viewpoint, or null for every node.
  const std::unordered_set<const X3DNode *> *viewpointPaths();
  void freezeStaticChildren(const X3DNode *node, NodeSet &frozen) const;
  void rebuildStaticMembership(const NodeSet &nodes);
  friend BridgeResult buildRoutes(Scene &scene, X3DExecutionContext &ctx);
  /// False when the scene still changes itself after a fixed number of passes.
  bool synchronizeSceneNodes();
  /// Run `change` while the scene edits that callbacks make in it only wait.
  /// True when there were any: synchronizeSceneNodes() then applies them.
  bool deferEdits(const std::function<void()> &change);
  void synchronizeSceneNodesOnce();
  void flushDetachedNodes();

  void onFieldWritten(const FieldAddress &a, std::any retained, const std::any &value,
                      const FieldWriteEffects *effects = nullptr);
  void notifyFieldListeners(const FieldAddress &a, const std::any &value);
  void indexProtoInterfaces(const Scene &scene);
  void classifyDirty(const FieldAddress &a, ChildEdit *edit,
                     const FieldWriteEffects *prepared);
  void updateChildReferences(const FieldAddress &a, ChildEdit *edit);
  // One node's child list, or `roots` for a null node, and what it held.
  struct ChildList {
    const X3DNode *node;
    std::vector<const X3DNode *> replaced;
    const MFNode *roots = nullptr;
  };
  // What a set of new child lists brings into the scene and takes out of it.
  struct ListChange {
    NodeSet arrived, removed;
  };
  std::optional<ListChange> planLists(std::span<const ChildList> lists, ChildEdit &edit);
  bool applyLists(ChildEdit &edit, const ListChange &change);
  bool editChildren(const X3DNode *node, ChildEdit &edit, const MFNode *roots = nullptr);
  // The root nodes and PROTO peers before and after an edit of the root lists.
  struct RootChange {
    std::vector<const X3DNode *> before;
    MFNode after, arrived;
    NodeSet departed;
    MFNode owners; // of the departed ones, alive until their removal is recorded
  };
  bool readRoots(const Scene &scene, RootChange &change) const;
  void finishRoots(const Scene &scene, RootChange &change, ChildEdit &edit, std::uint64_t revision);
  bool editRoots(const Scene &scene);
  void indexRoots(const Scene &scene, const MFNode &arrived, const NodeSet &departed, const MFNode &added);
  void settleChildLists();
  void rebuildRoots(Scene &scene);
  bool applyDeferredEdits(ChildEdit &edit);
  template <class F> void forEachReferencedNode(const X3DNode &node, F &&visit) const;
  bool indexParents(const std::vector<const X3DNode *> &dropped);
  NodeSet unreachableBelow(ChildEdit &edit) const;
  void endSceneNodes(const NodeSet &removed, const NodeRefs &refs);
  void releaseSceneNodes(const NodeSet &removed, const NodeRefs &refs);

  // Declare before every dependent system so the owner also survives their teardown.
  const std::shared_ptr<const geo::GeoProjection> geoProjection_;
  std::shared_ptr<DynamicFieldStore> authorFields_;
  mutable bool authorOwnerFixed_ = false;
  const Scene *scene_ = nullptr; // scene for services that need document topology
  Scene::InlineScenes inlineScenes_; // traversal snapshot, like sceneRoots_
  CallbackLifetime callbacks_; // revoked in destructor body before any members
  EventGraph graph_;
  EventCascade cascade_{graph_, authorFields_};
  friend std::shared_ptr<NavigationSystem>
  attachInteraction(Scene &, X3DExecutionContext &, InteractionOptions,
                    std::function<void(const AnchorActivation &)>, std::string);
  // Keep attached nodes alive through system teardown.
  OrderedNodeMap<const X3DNode, std::shared_ptr<X3DNode>> attachedOwners_;
  std::vector<std::shared_ptr<System>> systems_;
  std::vector<std::function<void()>> scriptShutdown_;
  std::vector<std::weak_ptr<X3DNode>> sceneRoots_;
  std::vector<std::shared_ptr<X3DNode>> retainedNodes_;
  NodeSet sceneNodes_;
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> retiringBindingSources_;
  std::vector<std::any> retainedNodeValues_;
  std::uint64_t sceneTopologyRevision_ = 0;
  ChangeLog structureChanges_;
  std::vector<std::function<void(X3DExecutionContext &)>> beforeInitialCascade_;
  std::array<std::vector<std::function<void(X3DExecutionContext &)>>, 3> postCascade_;
  DirtyTracker dirty_;
  DirtyTracker pendingDirty_;
  bool sceneGraphBuilt_ = false;
  double now_ = 0.0;
  double startedAt_ = 0.0;
  double viewerLead_ = 0.0;
  std::uint64_t tickGeneration_ = 0; // monotonic advance count; see tickGeneration()
  std::uint64_t lastDirtyGeneration_ = 0;
  std::uint64_t previousDirtyGeneration_ = 0;
  bool ticking_ = false; // reentrancy guard for tick()

  mutable std::uint64_t layersTopology_ = 0;

  struct State;
  std::unique_ptr<State> state_;
  // RuntimeSession::pickAll reads the same systems as the context's closest-hit queries.
  const TransformSystem &transforms_;
  const BoundsSystem &bounds_;
  const PickSystem &pick_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EXECUTION_CONTEXT_HPP
