// Owns the document, execution context and extractor together so their borrowed
// references remain valid for the session's lifetime. x3d/session.hpp shows the
// frame loop; docs/wiki/reference/runtime-session.md is the reference page.
#ifndef X3D_RUNTIME_SESSION_HPP
#define X3D_RUNTIME_SESSION_HPP

#include "AuthoredScene.hpp"
#include "BrowserState.hpp"
#include "AssetResolver.hpp"
#include "DisSystem.hpp"
#include "MeshBuilder.hpp"
#include "NodePath.hpp"
#include "ParseLimits.hpp"
#include "PhysicsSystem.hpp"
#include "PickSystem.hpp"
#include "ProfileFit.hpp"
#include "RecursionLimits.hpp"
#include "SceneExtractor.hpp"
#include "SceneFragment.hpp"
#include "ScriptSystem.hpp"
#include "TextureResolver.hpp"
#include "X3DProtoResolver.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace x3d::runtime {

/// §29 Script execution for a session. With at least one engine, create()
/// attaches one ScriptSystem that runs every Script in the scene, and those a
/// later Inline brings in.
struct ScriptOptions {
  /// Language engines in the order each Script url entry is offered to them
  /// (ScriptSystem::addEngine). Empty: Scripts do not run.
  std::vector<std::shared_ptr<ScriptEngine>> engines;
  /// Browser.getName() and getVersion().
  std::string browserName = "x3d-cpp";
  std::string browserVersion = "4.1";
  /// Fetches Script url entries (AssetKind::Script) with the authored entry.
  /// Null uses SessionOptions::assetResolverWithBase with the Script's document
  /// directory (Scene::nodeBaseUrls, else baseUrl), else assetResolver. A
  /// Pending answer retries on later ticks.
  extract::AssetResolver resolver;
  /// Parser behind Browser.createX3DFromString / createVrmlFromString,
  /// createX3DFromURL and createVrmlFromURL, usually
  /// codec::makeStringSceneFactory(). Null: those calls throw.
  SaiContext::SceneFactory sceneFactory;
  /// The loaded world's URL, for Browser.getWorldURL and currentScene.worldURL.
  /// Its #DEF can select the initial Viewpoint even without a Script engine.
  std::string worldUrl;
  /// Receives each Browser.loadURL and replaceWorld after the tick that made
  /// it, in call order. The runtime acts on neither; a host replaces the world
  /// by building a new session (codec::documentFromNodes for replaceWorld).
  /// Null: the calls throw in script code.
  std::function<void(BrowserRequest)> browserHandler;
  /// ScriptSystem::setTickBudget: the time all Scripts together run in one
  /// tick. Zero: no cap beside each engine's callBudget().
  std::chrono::milliseconds tickBudget{0};
};

/// How create() wires a session. The defaults run the scene's own behaviors and
/// do no I/O. Changing the options after create() has no effect.
struct SessionOptions {
  /// One constructor-fixed backend for transforms, geometry, camera and events.
  /// Null selects the stable built-in backend once, before any scene attachment.
  std::shared_ptr<const geo::GeoProjection> geoProjection;

  /// Attach the standard behavior systems: §8 TimeSensor, §19 interpolators,
  /// §39 followers, §30 event utilities, §22/§23 LOD/Billboard/Proximity/
  /// Visibility, §21 key-device sensors, §9 LoadSensor, §23.3.1 viewpoint bind,
  /// §31 shader selection events (with meshOptions.shaders).
  /// Enabled by default to drive authored behavior. Disable when the host
  /// supplies its own systems.
  bool standardRuntime = true;

  /// Tessellation density, fonts, shaders, external geometry and walk limits
  /// for extraction.
  extract::MeshBuildOptions meshOptions{};
  /// Supplies decoded pixels for url textures. The default answers Failed, so
  /// url textures arrive without pixels.
  extract::TextureResolver textureResolver = extract::makeNullTextureResolver();

  /// Host byte callback for §9 LoadSensor and external geometry. Without a
  /// callback, LoadSensor uses its Failed stub and the external geometry
  /// request carries an empty ResourceResolver.
  extract::AssetResolver assetResolver = nullptr;

  /// Enable deferred Inline loading and supply its fallback resolver. Nodes
  /// fetched by the asset-loader factory retain their source policy/ancestry
  /// and use that loader instead of this fallback when activated after parse.
  InlineResolver inlineResolver = {};
  /// Fallback source directory for Inline, textures, resource requests and Anchors.
  std::string baseUrl;

  /// Contextual callbacks, used instead of the URL-only resolvers above when set.
  /// URL stays authored; base is Scene::nodeBaseUrls, or baseUrl if not known.
  extract::TextureResolverWithBase textureResolverWithBase;
  extract::AssetResolverWithBase assetResolverWithBase; // LoadSensor and external geometry
  /// Independent SDK pointer systems, all off by default. Each selected system
  /// is installed once.
  InteractionOptions interaction{};

  /// Host policy for activated Anchors that reach a non-fragment URL.
  AnchorActivationHandler anchorActivationHandler;

  /// §28 DIS transport for the standard runtime's DisSystem. Null keeps every
  /// DIS node standAlone in effect (no PDUs are sent or received).
  std::shared_ptr<dis::Network> disNetwork;
  /// §28 DIS settings: entity timeout, exercise ID written and filtered, limits.
  DisOptions disOptions;

  /// Caller cancel flag and deadline (ADR-0099). create() checks it before and
  /// between the scene builds and runtime attachment, and tick() before the
  /// tick changes anything; a stop throws OperationCancelled. It also governs
  /// the extractor when `meshOptions.budget` is empty.
  Budget budget;

  /// Limits of each document the session loads while it runs: an Inline, a
  /// GeoLOD tile, a pending EXTERNPROTO and the PROTO instances it expands,
  /// and createNodes(text). `parseLimits.budget` is ignored: `budget` above
  /// governs the session. An Inline or EXTERNPROTO past a limit stays unloaded
  /// and is reported; it does not fail the tick.
  codec::ParseLimits parseLimits;

  /// §37 rigid-body physics. With a backend, create() attaches one
  /// PhysicsSystem for the scene's RigidBodyCollections after the standard
  /// runtime (see attachPhysics); physics() returns it. Null: no physics.
  PhysicsOptions physics;

  /// Host Systems, attached last, in vector order: each is offered every node
  /// of the scene (System::attach) and then added to the context, so it ticks
  /// after the standard runtime, physics and interaction systems.
  std::vector<std::shared_ptr<System>> systems;

  /// What the host draws with and the browser options it honours, for Scripts
  /// and through context().browser() afterwards.
  BrowserState browser;

  /// §29 Script execution. No engine: Scripts stay inert (scripts() is null).
  ScriptOptions scripts;

  /// Ordered external Anchor dispatch, preferred over anchorActivationHandler.
  /// Pending retries the same authored entry on a later tick until the host
  /// responds, the source detaches, or another Anchor click supersedes it.
  AnchorCandidateHandler anchorCandidateHandler;

  /// Resume pending EXTERNPROTO declarations during ticks. When empty, a
  /// session with an assetResolver uses it for the pending declarations.
  x3d::codec::ProtoDeclarationResolver protoResolver;

  /// context().now() until the first tick: the time a Script's initialize()
  /// reads. A host that ticks on the time of day starts there.
  double startTime = 0.0;

  /// Capabilities supplied by this configuration. When set, create() checks
  /// the document's edition-qualified profile and component declarations.
  /// An empty inventory advertises no capabilities. Disengaged selects the
  /// generic SDK session used for inspection and tolerant extraction.
  std::optional<HostCapabilities> hostCapabilities;
};

/// One occurrence on a pick path. An empty field indexes a scene's roots.
/// The Inline mount or expanded PROTO primary is itself the scope entry.
struct PickPathStep {
  const X3DNode *node = nullptr;
  std::string_view field;
  std::size_t index = 0;
  const Scene *inlineScene = nullptr;
  const ProtoInstance *protoInstance = nullptr;
};

/// One line of RuntimeSession::outline.
struct OutlineRow {
  std::shared_ptr<X3DNode> node;
  std::string field;     ///< The parent's field, empty for a root node.
  std::size_t index = 0; ///< In that field, or among the root nodes of its scene.
  std::size_t depth = 0;
  bool hasChildren = false;
  /// An Inline: rows without a field below it are the root nodes of its scene.
  bool mountsScene = false;
  std::string protoName; ///< Of the PROTO this node stands for, else empty.
};
struct SceneOutline {
  std::vector<OutlineRow> rows;
  bool truncated = false; ///< Rows past the limit are left out.
};

/// One edit of RuntimeSession::editScene.
struct SceneEdit {
  enum class Kind {
    Insert,      ///< place `node`, from createNodes or in the scene already (then shared)
    Move,        ///< take `node` out of one place and put it in another
    Remove,      ///< take `node` out of one place
    RemoveAll,   ///< take `node` out of every place
    AddRoute,    ///< `node`.`field` to `to`.`toField`
    RemoveRoute, ///< the same
  };
  Kind kind = Kind::Insert;
  std::shared_ptr<X3DNode> node{};
  /// Insert and Move: the new parent. Null: the parent of `before`, else the root nodes.
  std::shared_ptr<X3DNode> into{};
  /// Insert and Move: the field of the new parent, empty for the node's
  /// containerField. A ROUTE: the source field.
  std::string field{};
  /// Insert and Move: the sibling to stand in front of. Null: at the end.
  std::shared_ptr<X3DNode> before{};
  /// Move and Remove: which place to leave, needed when the node has several.
  /// An empty field takes any of that parent's.
  struct From {
    std::shared_ptr<X3DNode> parent{};
    std::string field{};
    std::optional<std::size_t> index{};
  };
  std::optional<From> from{};
  std::shared_ptr<X3DNode> to{}; ///< A ROUTE's destination.
  std::string toField{};
};

/// One place that RuntimeSession::editScene takes or leaves, told to the caller
/// while the batch can still be refused.
struct SceneEditStep {
  std::size_t edit;                     ///< Index of the edit.
  const std::shared_ptr<X3DNode> &node; ///< Holds its new content already.
  const NodeSlot &slot;
  bool placed; ///< False: the node leaves the slot.
  /// How often the parent stands in the scene, each way down to it counted, and
  /// the longest of those ways. 1 and 0 for the root nodes; 0 and 0 when the
  /// parent is not in the scene yet.
  std::size_t copies, depth;
};
/// Refuses the whole batch by throwing, and must not change the scene.
using SceneEditCheck = std::function<void(const SceneEditStep &)>;

/// One surface from RuntimeSession::pickAll or pickPixel.
struct PickHit : PickResult {
  /// The placement in the last extraction, else kInvalidRenderItemId.
  extract::RenderItemId itemId = extract::kInvalidRenderItemId;
  std::vector<PickPathStep> steps; ///< Same nodes as path, with slots and scopes.
};

struct PickHits {
  std::vector<PickHit> hits; ///< Nearest first, at most the requested capacity.
  std::size_t total = 0; ///< Includes hits beyond the requested capacity.
  bool budgetExceeded = false; ///< The walk stopped early; hits can be missing.
};

/// A running scene. Set inputs on context(), call tick(), then read delta().
/// One thread at a time drives a session and everything it returns.
class RuntimeSession {
public:
  /// Take ownership of `doc`, wire the runtime, and return a ready session.
  /// Throws std::invalid_argument when a configured component inventory
  /// cannot present the declared profile or a requested component level.
  /// The extractor borrows the context and scene stored in this object, so the
  /// session is heap-pinned and cannot move after construction.
  static std::unique_ptr<RuntimeSession> create(X3DDocument doc,
                                                SessionOptions options = {});

  /// The host must finish all native calls before destruction (including calls
  /// entered from a node handler). Retire before extractor/context teardown;
  /// ctx_'s own destructor also covers partially constructed sessions.
  ~RuntimeSession() { if (!ctx_.retireCallbacks()) std::terminate(); }

  RuntimeSession(const RuntimeSession &) = delete;
  RuntimeSession &operator=(const RuntimeSession &) = delete;
  RuntimeSession(RuntimeSession &&) = delete;
  RuntimeSession &operator=(RuntimeSession &&) = delete;

  /// Advance the behavior model to `now` (seconds, any monotonic clock).
  /// Append deferred Inline diagnostics to document().inlineWarnings.
  /// Hosts needing retained ingress or phase timings use the overloads below
  /// rather than context().tick(), which does not drain those diagnostics.
  void tick(double now) { tick(now, nullptr, {}); }
  void tick(double now,
            const std::vector<X3DExecutionContext::RetainedInput> &ingress);
  void tick(double now, X3DExecutionContext::TickTimings *timings,
            const std::vector<X3DExecutionContext::RetainedInput> &ingress = {});
  /// As above, reporting one IngressOutcome per ingress input (see
  /// X3DExecutionContext::tick). A batch that fails its check throws before
  /// the tick advances.
  void tick(double now, X3DExecutionContext::TickTimings *timings,
            const std::vector<X3DExecutionContext::RetainedInput> &ingress,
            std::vector<X3DExecutionContext::IngressOutcome> *outcomes);

  /// Register the host's views before ticking, each with its own matrix, depth
  /// range, eye and pixel size. See X3DExecutionContext::setViews.
  bool setViews(std::span<const ViewVolume> views) { return ctx_.setViews(views); }
  /// The same from parallel lists, with one depth range.
  bool setViewVolumes(std::span<const Mat4> matrices, std::span<const ViewEye> eyes = {},
                      ClipDepth depth = ClipDepth::MinusOneToOne,
                      std::span<const ViewPixels> pixels = {});

  /// Every item, all in `added` — the frame-0 upload. Also re-baselines the
  /// incremental channel, so a later delta() diffs against this walk.
  extract::RenderDelta fullSnapshot(std::optional<std::size_t> view = std::nullopt);

  /// This tick's incremental changes and any queued glyph atlas invalidations.
  /// Before the first snapshot, this returns a full snapshot. Pending
  /// between-tick writes defer both until the next tick. See
  /// SceneExtractor::delta().
  extract::RenderDelta delta(std::optional<std::size_t> view = std::nullopt);

  X3DExecutionContext &context() { return ctx_; }
  const X3DExecutionContext &context() const { return ctx_; }

  extract::SceneExtractor &extractor() { return extractor_; }
  const extract::SceneExtractor &extractor() const { return extractor_; }

  /// Compile and link every §31 shader again on the next tick, after the
  /// callbacks in SessionOptions::meshOptions.shaders changed their answer.
  void revalidateShaders();

  Scene &scene() { return doc_.scene; }
  const Scene &scene() const { return doc_.scene; }

  X3DDocument &document() { return doc_; }
  const X3DDocument &document() const { return doc_; }

  /// The node's identity (X3DExecutionContext::idOf); null outside the scene.
  NodeId idOf(const X3DNode *node) { return ctx_.idOf(node); }
  NodeId idOf(const std::shared_ptr<X3DNode> &node) { return ctx_.idOf(node); }
  /// The live node an identity names, or null after it was detached.
  X3DNode *nodeById(NodeId id) const { return ctx_.nodeById(id); }
  /// A name or position for the node in this session's scene (see NodePath.hpp).
  std::optional<NodePath> pathOf(const X3DNode *node) const {
    return x3d::runtime::pathOf(doc_.scene, node);
  }
  /// Whether the node is in the running scene. A removed node is not, although
  /// Scene::defs keeps its DEF name for a Script that puts it back.
  bool inScene(const X3DNode *node) const { return node && ctx_.sceneNodes().contains(node); }
  /// The node with this DEF or IMPORT AS name in the running scene, or null.
  /// Scene::resolve reads the name table alone, which also has removed nodes.
  std::shared_ptr<X3DNode> findDef(const std::string &name) const {
    auto node = doc_.scene.resolve(name);
    return inScene(node.get()) ? node : nullptr;
  }
  /// The node a path names in the running scene, or null.
  X3DNode *findByPath(const NodePath &path) const {
    auto *node = x3d::runtime::findByPath(doc_.scene, path);
    // Places are read from the scene itself, names from the table.
    const bool byPlace = path.name.empty() && path.contexts.empty();
    return byPlace || inScene(node) ? node : nullptr;
  }

  /// The nodes that a live placement of the last extraction comes from, from a
  /// root node to the Shape or other drawn node, as in PickHit::steps. An
  /// Inline on the way has `inlineScene`. A placement in a RenderedTexture
  /// starts at that node. Empty when one of the nodes has left the scene or
  /// moved since. Finding the indices reads the child lists on the way.
  std::vector<PickPathStep> itemPath(extract::RenderItemId item) const;

  /// Every surface under a pixel (lower-left origin) of a view registered with
  /// setViews, on the navigation layer. The pointer state does not change.
  /// Throws std::out_of_range when the view is missing or has no eye.
  PickHits pickPixel(std::size_t view, float x, float y,
                     std::size_t capacity = kMaxGraphWalkVisits) const;

  /// One surface per placement, nearest first. Without a ray, use the
  /// present pointer (the topmost hit layer for per-layer rays). Item IDs
  /// refer to the last extraction, or kInvalidRenderItemId for an unlisted
  /// placement. Nodes and scope information borrow the current scene.
  /// An indexed query tests the navigation layer from that view's eye.
  PickHits pickAll(std::optional<Ray> ray = std::nullopt,
                   std::size_t capacity = kMaxGraphWalkVisits,
                   std::optional<std::size_t> view = std::nullopt) const;

  /// Inline diagnostics appended since `cursor`, an index into
  /// document().inlineWarnings that the host keeps (start it at 0 to include
  /// the parse-time warnings). Advances `cursor` past the returned entries.
  /// Call after tick(): deferred Inline loads report there, not at parse time.
  /// The span is valid until the next tick().
  std::span<const InlineWarning> newInlineWarnings(std::size_t &cursor) const;

  /// The ROUTE-resolution result from construction: how many ROUTEs bound, and
  /// each one that did not, with a reason. Worth checking once after create() —
  /// a scene whose ROUTEs were all rejected parses and renders fine, and simply
  /// never animates. A ROUTE to an IMPORTed node binds when its Inline loads;
  /// tick() adds it here then (added or rejected, indexed into Scene::routes).
  const BridgeResult &routes() const { return bridge_; }

  /// The PhysicsSystem SessionOptions::physics attached, or null (no backend,
  /// or no RigidBodyCollection in the scene). Read body state with
  /// physics()->bodyState(body).
  const std::shared_ptr<PhysicsSystem> &physics() const { return physics_; }

  /// The ScriptSystem SessionOptions::scripts attached, or null (no engine).
  const std::shared_ptr<ScriptSystem> &scripts() const { return scripts_; }

  /// The SDK NavigationSystem selected at construction, or a null handle.
  const std::shared_ptr<NavigationSystem> &navigation() const { return nav_; }

  /// Enabled pointing sensors tied at the lowest scope of a current pick from
  /// this session's context. Empty on a miss or when no sensor applies. Uses the
  /// same resolver as press activation, without changing pointer/hover/grab state.
  /// This geometric query works even when sensor systems are not installed; it
  /// does not predict an existing grab or reserve a later press. Nodes are
  /// borrowed from the scene; discard picks/results before removing their nodes.
  std::vector<X3DNode *> pointingSensors(const PickResult &pick) const {
    return resolvePointingSensors(ctx_, pick);
  }

  /// Candidates for a fresh press at this pick. A sensor grab wins over the
  /// Anchor (§20.2.1). The query leaves pointer, hover and grab state untouched.
  /// Nodes are borrowed from the scene; discard picks/results before removal.
  InteractionTargets interactionTargets(const PickResult &pick) const {
    return resolveInteractionTargets(ctx_, pick);
  }

  /// Missed in-scene #Viewpoint candidates, in activation order.
  const std::vector<extract::ResourceDiagnostic> &anchorDiagnostics() const;

  /// What a host needs for its own navigation and its navigation menu. The
  /// first three fields hold the NavigationInfo defaults when none is bound.
  struct NavigationState {
    float speed = 1;                              ///< metres per second
    float avatarSize[3] = {0.25f, 1.6f, 0.75f};   ///< collision distance, eye height, step height
    float visibilityLimit = 0;                    ///< 0: unlimited
    float nearDistance = -1, farDistance = -1;    ///< the bound viewpoint's; -1: not set
    unsigned offered = 0;    ///< navigationModeBit() of each mode NavigationInfo.type allows
    int boundViewpoint = -1; ///< index in context().sceneViewpoints(); -1: none
  };
  NavigationState navigationState();

  /// What a press at the present pointer would act on, for a cursor or tooltip.
  struct PointerTarget {
    bool hit = false;    ///< the pointer is over geometry
    bool sensor = false; ///< a pointing sensor would take the press
    bool anchor = false; ///< an Anchor would activate; with `sensor` when the sensor is directly in it
    SFVec3f point{};     ///< world-space hit point
    std::string description; ///< the sensor's or the Anchor's description
  };
  PointerTarget pointerTarget() const;

  /// The pointer as a window reports it.
  struct WindowPointer {
    float x = 0, y = 0;   ///< pixels of the surface (setSurface), from its top left corner
    bool present = true;  ///< over the surface, or dragging from it
    bool button = false;  ///< the primary button is held
    unsigned modifiers = 0; ///< kModifierShift, kModifierCtrl, kModifierAlt
  };
  /// Sets every pointer input of context() for the next tick: the ray through
  /// the pixel with the camera of each layer as it stands, the position for
  /// navigation, and the button. Call it for each press and release as it
  /// happens; a tick takes one. Throws std::invalid_argument for a position
  /// that is not finite.
  void setPointer(const WindowPointer &pointer);

  // Live scene edits (ADR-0126). Each call changes the scene when it is made;
  // transforms, bounds, sensors and the render feed follow at the next tick().
  // A failed call throws SceneEditError and leaves the scene as it was. Call
  // between ticks, not from a callback during one.

  /// The nodes in node field `field` of `parent` (an SFNode field gives zero
  /// or one), or the root nodes for a null parent. A PROTO instance answers
  /// for its interface fields.
  MFNode childNodes(const X3DNode *parent, const std::string &field) const;

  /// The scene as an indented list: the root nodes, and below each node of
  /// `open` its children in every node field and, for an Inline, its loaded
  /// scene. A PROTO instance shows the body it became. A node placed twice
  /// has a row in each place. StaticGroup children are left out.
  SceneOutline outline(const std::unordered_set<const X3DNode *> &open, std::size_t maxRows) const;

  /// The scene as its author can edit it, for reading trees, places and ROUTEs
  /// (AuthoredScene.hpp). Good until the next tick or edit.
  AuthoredScene authored() { return {ctx_, doc_.scene}; }

  /// The scene as it is now, as text that loads back into the same scene: with
  /// the edits, field writes and ROUTEs of anyone since the document loaded.
  /// With `at`, that node, the ROUTEs below it and the PROTO declarations it
  /// needs, in a document of their own. Comments and layout are lost, an
  /// animated value is saved as it stands, and a node that a Script built is
  /// saved like any other. A DEF name that two nodes share gets a number, and
  /// so does the name of a PROTO that differs from another of that name.
  /// A 4.0 document whose content now needs X3D 4.1 is written as 4.1.
  /// `omitted`, when given, receives a sentence for each thing the text cannot
  /// say. Throws std::length_error when the text is longer than `maxBytes`.
  /// `encoding` is XML, ClassicVRML or JSON.
  std::string writeScene(codec::Encoding encoding = codec::Encoding::XML, const std::shared_ptr<X3DNode> &at = nullptr,
                         std::vector<std::string> *omitted = nullptr,
                         std::size_t maxBytes = static_cast<std::size_t>(-1));

  /// Parse scene text (codec::parseSceneText, within the scene's declared
  /// profile and components) into new root nodes outside the scene. The
  /// text's PROTO instances, ROUTEs and author fields (Script, shader) work in
  /// this session once the nodes are placed with insertNode; its DEF names stay
  /// local to the text. `limits` (SessionOptions::parseLimits when omitted)
  /// bounds the parse as for a scene file. Its EXTERNPROTOs load through
  /// SessionOptions::protoResolver (one still pending resumes once placed) and
  /// its relative urls resolve against SessionOptions::baseUrl. A ROUTE to an
  /// IMPORTed node binds when the Inline has loaded.
  /// Text with more than `maxRoots` root nodes is refused (Kind::TooManyRoots)
  /// before anything joins the session. `problems`, when given, receives what
  /// the reader dropped or replaced (codec::sceneTextProblems) and each ROUTE of
  /// the text that does not bind; the rest of the text still becomes nodes.
  MFNode createNodes(const std::string &text);
  MFNode createNodes(const std::string &text, const codec::ParseLimits &limits,
                     std::size_t maxRoots = static_cast<std::size_t>(-1),
                     std::vector<SceneTextProblem> *problems = nullptr);
  /// The same with the root nodes of a document of the host's own making,
  /// whatever its profile. Its PROTO instances must be expanded.
  MFNode createNodes(X3DDocument made);
  /// The first half of createNodes(text): the document, for the caller to look
  /// at before createNodes(document) makes it part of this session. Without
  /// `loadProtos` no EXTERNPROTO is fetched.
  X3DDocument readNodes(const std::string &text, const codec::ParseLimits &limits,
                        std::size_t maxRoots = static_cast<std::size_t>(-1),
                        std::vector<SceneTextProblem> *problems = nullptr, bool loadProtos = true) const;
  /// SessionOptions::baseUrl.
  const std::string &baseUrl() const { return createdText_.baseUrl; }

  /// Put `child` into node field `field` of `parent` at `index` (past the
  /// end appends), or into the root nodes for a null parent. An empty field
  /// takes the child's containerField. A node already in the scene is shared
  /// (DEF/USE). An SFNode field must be empty first. A node of a type that the
  /// field does not take (ISO/IEC 19775-1), such as a Box in `children`, is
  /// refused; nodes of a type registered by the host are not checked.
  void insertNode(X3DNode *parent, std::string field, std::size_t index,
                  std::shared_ptr<X3DNode> child);

  /// Take the node at `index` out of a node field of `parent`, or out of the
  /// root nodes for a null parent. A node left with no placement leaves the
  /// scene with its subtree: its ROUTEs go and its identity ends.
  std::shared_ptr<X3DNode> removeNode(X3DNode *parent, const std::string &field,
                                      std::size_t index);

  /// Where a node of the scene stands: each slot of a node field, StaticGroup
  /// children left out, and of the root nodes (null parent). A slot in a PROTO
  /// body that an interface field stands for is that field of the instance.
  std::vector<NodeSlot> placements(const std::shared_ptr<X3DNode> &node);

  /// Make several edits as one change of the scene, or none: a refused edit
  /// throws SceneEditError, whose `edit` is its index, and leaves the scene as
  /// it was. Each edit is checked against the scene that the ones before it
  /// leave; ROUTEs are bound last and need both ends in the scene. A node that
  /// moves never leaves the scene, so its clocks run on, a bound Viewpoint
  /// stays bound, and its ROUTEs and identity last. Host input filters can be
  /// asked about a batch that is refused afterwards. Returns where each edit put
  /// its node, or took it from. `check` hears of each place as it is taken or left.
  std::vector<NodeSlot> editScene(std::span<const SceneEdit> edits, const SceneEditCheck &check = {});
  /// Throws what editScene would throw now, and changes nothing.
  void checkEdits(std::span<const SceneEdit> edits, const SceneEditCheck &check = {});

  /// Add a ROUTE with the rules of a document ROUTE: an output to an input of
  /// the same type, `set_`/`_changed` aliases accepted, PROTO interfaces
  /// followed. Both nodes must be in the scene; the ROUTE goes when either
  /// leaves it.
  void addRoute(X3DNode *from, const std::string &fromField, X3DNode *to,
                const std::string &toField);
  /// Delete a ROUTE. Throws SceneEditError::Kind::NoRoute when there is none.
  void removeRoute(X3DNode *from, const std::string &fromField, X3DNode *to,
                   const std::string &toField);

private:
  class Batch;
  std::vector<NodeSlot> applyEdits(std::span<const SceneEdit> edits, const SceneEditCheck &check, bool commit);
  PickHits collectPicks(std::optional<Ray> ray, std::size_t capacity,
                        std::optional<std::size_t> view, float limit) const;

  // X3D 4.1 ImageTexture width/height/colorDepth: the extractor's resolved
  // surfaces become output events, delivered on the next tick().
  void reportTextureLoads() {
    extract::reportTextureLoads(ctx_, extractor_.takeTextureLoads());
  }

  RuntimeSession(X3DDocument doc, SessionOptions options);

  static extract::MeshBuildOptions withBudget(extract::MeshBuildOptions mesh,
                                              const Budget &budget);

  X3DDocument doc_;
  Budget budget_; // SessionOptions::budget
  SceneTextFactory::References createdText_; // what createNodes text may load
  codec::ParseLimits parseLimits_; // SessionOptions::parseLimits without its budget
  bool inlinesRetried_ = false; // the first tick has asked again for unloaded Inlines
  X3DExecutionContext ctx_;
  BridgeResult bridge_;
  std::shared_ptr<NavigationSystem> nav_;
  std::shared_ptr<PhysicsSystem> physics_;
  std::shared_ptr<ScriptSystem> scripts_;
  std::function<void(BrowserRequest)> browserHandler_;
  extract::SceneExtractor extractor_; // Must stay last: borrows ctx_ and doc_.scene.
};

} // namespace x3d::runtime
#endif
