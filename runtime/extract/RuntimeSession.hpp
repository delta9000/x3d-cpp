// Owns the document, execution context and extractor together so their borrowed
// references remain valid for the session's lifetime.
//
//   auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3dv"));
// sdk::RenderDelta f0 = session->fullSnapshot();
//   while (running) {
//     session->tick(now);
// sdk::RenderDelta d = session->delta();
//   }
#ifndef X3D_RUNTIME_SESSION_HPP
#define X3D_RUNTIME_SESSION_HPP

#include "AssetResolver.hpp"
#include "DisSystem.hpp"
#include "MeshBuilder.hpp"
#include "NodePath.hpp"
#include "PhysicsSystem.hpp"
#include "SceneExtractor.hpp"
#include "ScriptSystem.hpp"
#include "TextureResolver.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <span>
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
  /// Browser.getWorldURL and currentScene.worldURL.
  std::string worldUrl;
  /// Receives each Browser.loadURL and replaceWorld after the tick that made
  /// it, in call order. The runtime acts on neither; a host replaces the world
  /// by building a new session (codec::documentFromNodes for replaceWorld).
  /// Null: the calls throw in script code.
  std::function<void(BrowserRequest)> browserHandler;
};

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

  /// Compatibility shortcut: enables all three `interaction` options.
  bool interactive = false;

  /// Compatibility callback for host-handled Anchors. Used when
  /// `anchorActivationHandler` is empty.
  AnchorSystem::AnchorHandler anchorHandler;

  /// Forwarded verbatim to SceneExtractor, defaulted identically. The session
  /// introduces no hidden I/O: with the default resolver the SDK decodes nothing.
  extract::MeshBuildOptions meshOptions{};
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

  /// Optional contextual callbacks, preferred over their legacy counterparts.
  /// URL stays authored; base is Scene::nodeBaseUrls, or baseUrl if absent.
  extract::TextureResolverWithBase textureResolverWithBase;
  extract::AssetResolverWithBase assetResolverWithBase; // LoadSensor and external geometry
  /// Compatibility shortcut: enables `interaction.pointingSensors`.
  bool pointingSensors = false;

  /// Independent SDK pointer systems, all off by default. The compatibility
  /// flags can only enable options. Each selected system is installed once.
  InteractionOptions interaction{};

  /// Host policy for activated Anchors that reach a non-fragment URL.
  /// The handler takes precedence over `anchorHandler` when provided.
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

  /// §37 rigid-body physics. With a backend, create() attaches one
  /// PhysicsSystem for the scene's RigidBodyCollections after the standard
  /// runtime (see attachPhysics); physics() returns it. Null: no physics.
  PhysicsOptions physics;

  /// Host Systems, attached last, in vector order: each is offered every node
  /// of the scene (System::attach) and then added to the context, so it ticks
  /// after the standard runtime, physics and interaction systems.
  std::vector<std::shared_ptr<System>> systems;

  /// §29 Script execution. No engine: Scripts stay inert (scripts() is null).
  ScriptOptions scripts;
};

class RuntimeSession {
public:
  /// Take ownership of `doc`, wire the runtime, and return a ready session.
  /// The extractor borrows the context and scene stored in this object, so the
  /// session is heap-pinned and cannot move after construction.
  static std::unique_ptr<RuntimeSession> create(X3DDocument doc,
                                                SessionOptions options = {}) {
    return std::unique_ptr<RuntimeSession>(
        new RuntimeSession(std::move(doc), std::move(options)));
  }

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
            const std::vector<X3DExecutionContext::RetainedInput> &ingress) {
    tick(now, nullptr, ingress);
  }
  void tick(double now, X3DExecutionContext::TickTimings *timings,
            const std::vector<X3DExecutionContext::RetainedInput> &ingress = {}) {
    tick(now, timings, ingress, nullptr);
  }
  /// As above, reporting one IngressOutcome per ingress input (see
  /// X3DExecutionContext::tick). A batch that fails its check throws before
  /// the tick advances.
  void tick(double now, X3DExecutionContext::TickTimings *timings,
            const std::vector<X3DExecutionContext::RetainedInput> &ingress,
            std::vector<X3DExecutionContext::IngressOutcome> *outcomes) {
    budget_.check("RuntimeSession::tick");
    ctx_.tick(now, timings, ingress, outcomes);
    auto &pending = doc_.scene.pendingInlineWarnings;
    doc_.inlineWarnings.insert(doc_.inlineWarnings.end(), pending.begin(),
                               pending.end());
    pending.clear();
    if (scripts_ && browserHandler_)
      for (auto &request : scripts_->takeBrowserRequests()) browserHandler_(std::move(request));
  }

  /// Every item, all in `added` — the frame-0 upload. Also re-baselines the
  /// incremental channel, so a later delta() diffs against this walk.
  extract::RenderDelta fullSnapshot() {
    auto out = extractor_.fullSnapshot();
    reportTextureLoads();
    return out;
  }

  /// This tick's incremental changes and any queued glyph atlas invalidations.
  /// Before the first snapshot, this returns a full snapshot. Pending
  /// between-tick writes defer both until the next tick. See
  /// SceneExtractor::delta().
  extract::RenderDelta delta() {
    auto out = extractor_.delta();
    reportTextureLoads();
    return out;
  }

  X3DExecutionContext &context() { return ctx_; }
  const X3DExecutionContext &context() const { return ctx_; }

  extract::SceneExtractor &extractor() { return extractor_; }
  const extract::SceneExtractor &extractor() const { return extractor_; }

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
  /// The node a path names in this session's scene, or null.
  X3DNode *findByPath(const NodePath &path) const {
    return x3d::runtime::findByPath(doc_.scene, path);
  }

  /// Inline diagnostics appended since `cursor`, an index into
  /// document().inlineWarnings that the host keeps (start it at 0 to include
  /// the parse-time warnings). Advances `cursor` past the returned entries.
  /// Call after tick(): deferred Inline loads report there, not at parse time.
  /// The span is valid until the next tick().
  std::span<const InlineWarning> newInlineWarnings(std::size_t &cursor) const {
    const auto &all = doc_.inlineWarnings;
    const std::size_t from = std::min(cursor, all.size());
    cursor = all.size();
    return {all.data() + from, all.size() - from};
  }

  /// The ROUTE-resolution result from construction: how many ROUTEs bound, and
  /// each one that did not, with a reason. Worth checking once after create() —
  /// a scene whose ROUTEs were all rejected parses and renders fine, and simply
  /// never animates.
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
    return resolvePointingSensors(pick);
  }

  /// Candidates for a fresh press at this pick. A sensor grab wins over the
  /// Anchor (§20.2.1). The query leaves pointer, hover and grab state untouched.
  /// Nodes are borrowed from the scene; discard picks/results before removal.
  InteractionTargets interactionTargets(const PickResult &pick) const {
    return resolveInteractionTargets(ctx_, pick);
  }

  /// Missed in-scene #Viewpoint candidates, in activation order.
  const std::vector<extract::ResourceDiagnostic> &anchorDiagnostics() const {
    if (const auto *anchors = ctx_.findSystem<AnchorSystem>())
      return anchors->resourceDiagnostics();
    static const std::vector<extract::ResourceDiagnostic> empty;
    return empty;
  }

private:
  // X3D 4.1 ImageTexture width/height/colorDepth: the extractor's resolved
  // surfaces become output events, delivered on the next tick().
  void reportTextureLoads() {
    extract::reportTextureLoads(ctx_, extractor_.takeTextureLoads());
  }

  RuntimeSession(X3DDocument doc, SessionOptions options)
      // Member order is the contract: doc_ first (ctx_ and extractor_ both refer
      // into its scene), then ctx_, then extractor_ last (it captures both by
      // reference). Declaration order below fixes this; do not reorder.
      : doc_(std::move(doc)),
        ctx_(doc_.scene.authorFields, std::move(options.geoProjection), options.meshOptions.nurbsWeightMode),
        extractor_(ctx_, doc_.scene, withBudget(options.meshOptions, options.budget),
                   std::move(options.textureResolver),
                   std::move(options.textureResolverWithBase), options.baseUrl,
                   options.assetResolverWithBase
                       ? extract::resourceResolverFrom(options.assetResolverWithBase)
                       : extract::resourceResolverFrom(options.assetResolver)) {
    budget_ = options.budget;
    // The standard runtime and interaction take these by move; Scripts fetch
    // through the same host callbacks.
    extract::AssetResolver scriptResolver =
        options.scripts.resolver ? std::move(options.scripts.resolver)
                                 : options.assetResolver;
    extract::AssetResolverWithBase scriptResolverWithBase =
        options.scripts.resolver ? nullptr : options.assetResolverWithBase;
    const std::string scriptBase = options.baseUrl;
    budget_.check("RuntimeSession::create");
    ctx_.buildSceneGraph(doc_.scene);
    budget_.check("RuntimeSession::create");
    bridge_ = ctx_.buildFrom(doc_.scene);
    budget_.check("RuntimeSession::create");
    // Systems are attached after both builds and before any tick(), which is the
    // one ordering here that is real: attachStandardRuntime walks the scene the
    // buildSceneGraph pass just sanitized, and a System added after the first
    // tick() misses that tick's update.
    if (options.standardRuntime)
      attachStandardRuntime(doc_.scene, ctx_, std::move(options.assetResolver),
                            std::move(options.inlineResolver),
                            options.baseUrl,
                            // The extractor's copy selects the bound program;
                            // this one drives the matching §31 events.
                            options.meshOptions.shaders,
                            std::move(options.assetResolverWithBase));
    if (options.standardRuntime)
      if (auto dis = ctx_.findSystem<DisSystem>()) {
        dis->setOptions(options.disOptions);
        if (options.disNetwork) dis->setNetwork(std::move(options.disNetwork));
      }
    InteractionOptions interaction = options.interaction;
    if (options.interactive) interaction = {true, true, true};
    if (options.pointingSensors) interaction.pointingSensors = true;
    auto handler = std::move(options.anchorActivationHandler);
    if (!handler) handler = AnchorSystem::adaptAnchorHandler(std::move(options.anchorHandler));
    physics_ = attachPhysics(doc_.scene, ctx_, std::move(options.physics));
    nav_ = attachInteraction(doc_.scene, ctx_, interaction, std::move(handler),
                             std::move(options.baseUrl));
    for (auto &system : options.systems) {
      if (!system) continue;
      detail::forEachNode(doc_.scene, [&](X3DNode *n) { system->attach(n, ctx_); });
      ctx_.addSystem(std::move(system));
    }
    if (!options.scripts.engines.empty()) {
      auto &so = options.scripts;
      scripts_ = std::make_shared<ScriptSystem>(
          so.engines.front(), std::move(so.browserName),
          std::move(so.browserVersion), std::move(scriptResolver));
      if (scriptResolverWithBase)
        scripts_->setResolverWithBase(std::move(scriptResolverWithBase), scriptBase);
      scripts_->setScene(&doc_.scene);
      scripts_->setWorldUrl(std::move(so.worldUrl));
      browserHandler_ = std::move(so.browserHandler);
      scripts_->acceptBrowserRequests(bool(browserHandler_));
      for (std::size_t i = 1; i < so.engines.size(); ++i)
        scripts_->addEngine(so.engines[i]);
      if (so.sceneFactory)
        scripts_->setSceneFactory(std::move(so.sceneFactory));
      detail::forEachNode(doc_.scene, [&](X3DNode *n) {
        if (dynamic_cast<const nodes::Script *>(n))
          scripts_->attach(n, ctx_);
      });
      // Registered last but run first: addScriptSystem puts its §29.2.5
      // prepareEvents ahead of every other System.
      ctx_.addScriptSystem(scripts_);
    }
  }

  static extract::MeshBuildOptions withBudget(extract::MeshBuildOptions mesh,
                                              const Budget &budget) {
    if (!mesh.budget.active()) mesh.budget = budget;
    return mesh;
  }

  X3DDocument doc_;
  Budget budget_; // SessionOptions::budget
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
