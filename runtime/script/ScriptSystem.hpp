// Owns Script lifecycle and event delivery under ISO/IEC 19775-1 §29.2.
// prepareEvents runs once per timestamp before ROUTE processing (§29.2.5);
// register this system before other sensors and the cascade drain.
// inputOnly handlers run in timestamp order (§29.2.2), and their output events
// carry the triggering event's timestamp. eventsProcessed runs after the batch,
// once per cascade for scripts that received an event (§29.2.4, §4.4.8.3).
// X3DExecutionContext wires prepareEvents before and eventsProcessed after the
// cascade drain. SaiContext gates cross-node writes on directOutput (§29.4.1).
// mustEvaluate=TRUE delivers eagerly; FALSE may defer delivery to batch flush.
#ifndef X3D_RUNTIME_SCRIPT_SYSTEM_HPP
#define X3D_RUNTIME_SCRIPT_SYSTEM_HPP

#include "BrowserHooks.hpp"
#include "BrowserServices.hpp"
#include "SaiContext.hpp"
#include "SceneFragment.hpp"
#include "ScriptEngine.hpp"

#include "AssetDocumentResolvers.hpp"
#include "AssetResolver.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/core/X3DReflection.hpp"
#include "X3DSystem.hpp"
#include "UrlRefreshSystem.hpp"

#include "x3d/nodes/Script.hpp"

#include <algorithm>
#include <any>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <cmath>
#include <iterator>
#include <utility>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


/**
 * @brief Drives x3d::nodes::Script-node lifecycle + event delivery through the cascade.
 * @details One ScriptSystem holds one or more language engines (the
 *          ScriptEngine seam) and picks one per Script from its url list; it enrolls x3d::nodes::Script nodes via attach() and owns their per-script SAI
 *          surface + load handle. It is a System so the context drives its
 *          prepareEvents phase each tick; the eventsProcessed phase is driven by
 *          the post-cascade hook installed by addScriptSystem().
 */
class ScriptSystem : public System {
public:
  /**
   * @brief Construct with the backend engine and browser identity.
   * @param engine The language backend (e.g. ECMAx3d::nodes::Script). Shared so a test can
   *        inspect the recorded calls and so the context can retain the system.
   * @param browserName Reported to scripts via SaiContext::getName().
   * @param browserVersion Reported via SaiContext::getVersion().
   * @param resolver The AssetResolver seam used to fetch a Script's external
   *        `url` entries and to re-fetch them on the
   *        `autoRefresh` interval. Defaults to the IO-free null stub
   *        (always Failed), so a default-configured ScriptSystem stays
   *        byte-identical and never does I/O. The SDK ships no concrete backend;
   *        an app injects one (e.g. the CLI wires io::file::makeFileResolver).
   */
  ScriptSystem(std::shared_ptr<ScriptEngine> engine, std::string browserName,
               std::string browserVersion,
               extract::AssetResolver resolver = nullptr)
      : name_(std::move(browserName)), version_(std::move(browserVersion)),
        resolver_(resolver ? std::move(resolver)
                           : extract::makeNullAssetResolver()) {
    addEngine(std::move(engine));
  }

  /**
   * @brief Fetch Script url entries with their source directory.
   * @details Replaces the plain resolver for fetches. Each call gets the
   *          authored entry, the asset kind (Script for a program, Inline for
   *          createX3DFromURL) and the Script's document directory: its
   *          non-empty Scene::nodeBaseUrls entry (a Script loaded by an
   *          Inline; see setScene), else `baseUrl`.
   */
  void setResolverWithBase(extract::AssetResolverWithBase resolver, std::string baseUrl) {
    resolverWithBase_ = std::move(resolver);
    baseUrl_ = std::move(baseUrl);
  }

  /// The document directory of a Script that no Inline loaded, for a host with
  /// a plain resolver. setResolverWithBase sets it too.
  void setBaseUrl(std::string baseUrl) { baseUrl_ = std::move(baseUrl); }

  /**
   * @brief The scene the Scripts run in: Browser.currentScene, and the source
   *        directory of each Script for fetches and world requests.
   * @details Borrowed; it must outlive this system. Null (the default): no
   *          currentScene, and every Script's directory is the base url.
   */
  void setScene(Scene *scene) { scene_ = scene; }

  /// The running world's document (currentScene.specificationVersion,
  /// profile, components and metadata). Borrowed; null (the default): none.
  void setDocument(X3DDocument *document) { document_ = document; }
  /** @brief Loads the EXTERNPROTOs Scripts make instances of. Null (the default) loads none. */
  void setProtoResolver(ProtoDeclarationResolver resolver) { protoResolver_ = std::move(resolver); }

  /// Browser.getWorldURL and currentScene.worldURL. Empty by default.
  void setWorldUrl(std::string url) { worldUrl_ = std::move(url); }

  /// Accept Browser.loadURL and replaceWorld; until then they throw in
  /// script code, since nothing would act on them.
  void acceptBrowserRequests(bool accept = true) { acceptRequests_ = accept; }

  /**
   * @brief Browser.loadURL and replaceWorld calls made since the last call,
   *        in call order (BrowserHooks.hpp).
   * @details The runtime acts on neither: the host loads the url or builds the
   *          next world, after the tick. RuntimeSession hands them to
   *          ScriptOptions::browserHandler. At most kMaxQueued are kept; later
   *          calls throw in script code.
   */
  std::vector<BrowserRequest> takeBrowserRequests() { return std::exchange(requests_, {}); }

  /// Bound on queued world requests and on pending createX3DFromURL fetches.
  static constexpr std::size_t kMaxQueued = 256;
  /// Bound on the url list, and on the parameter list, of one of them.
  static constexpr std::size_t kMaxRequestBytes = std::size_t{1} << 20;

  /**
   * @brief Register a further language engine.
   * @details Each entry of a Script's url list is offered to the engines in
   *          registration order (ScriptEngine::urlUse, acceptsSource); the
   *          first that loads it runs the Script. When none does (no engine
   *          takes the entry, the fetch fails, the program fails to load, or
   *          the engine is unavailable) the next entry is tried (§29.2.8).
   *          `Script.sourceCode` goes to the first engine that accepts and
   *          loads it. Register engines before enrolling Scripts.
   */
  void addEngine(std::shared_ptr<ScriptEngine> engine) {
    if (!engine) return;
    if (!scripts_.empty())
      throw std::logic_error("ScriptSystem: add engines before enrollment");
    engines_.push_back(std::move(engine));
  }

  /// The engine running `script`, or null while it is not loaded.
  ScriptEngine *engineFor(x3d::nodes::Script *script) {
    Entry *e = entryFor(script);
    return e && e->handle != kInvalidScriptHandle ? e->engine : nullptr;
  }

  /**
   * @brief Supply the parser behind Browser.createX3DFromString /
   *        createVrmlFromString for every script, enrolled now or later.
   * @details Without one those calls throw in script code. A host that links
   *          the parser passes codec::makeStringSceneFactory() (X3DParse.hpp).
   */
  void setSceneFactory(SaiContext::SceneFactory factory) {
    sceneFactory_ = std::move(factory);
    for (auto &entry : scripts_) entry->sai.setSceneFactory(sceneFactory_);
  }

  /**
   * @brief Cap the field values, nodes and names all Scripts together make the
   *        host hold (NativeMemory), in bytes. NativeMemory::kDefaultLimit by
   *        default.
   * @details Their engines' heap limits do not cover these. A write or a
   *          creation past the cap raises an error in the script. Takes effect
   *          at once.
   */
  void setNativeMemoryLimit(std::size_t bytes) { nativeMemory_->setLimit(bytes); }
  const NativeMemory &nativeMemory() const { return *nativeMemory_; }

  /**
   * @brief Cap the time all Scripts together run in one tick. Zero, the
   *        default: no cap beside each call's own ScriptEngine::callBudget().
   * @details Once a tick's calls have taken this long no further one starts, so
   *          a tick exceeds the cap by at most the calls of one Script in
   *          progress (a load runs its program and initialize()). What is left
   *          is kept for the next tick, which runs it first and starts at the
   *          Script this one stopped at: loads, url changes, refreshes,
   *          createX3DFromURL callbacks, and events with their
   *          eventsProcessed(), in order (kMaxCarried of them per Script).
   *          prepareEvents() is not kept. The Scripts of a new session share
   *          at least one call budget to start in. shutdown() always runs.
   */
  void setTickBudget(std::chrono::milliseconds budget) { tickBudget_ = budget; }
  std::chrono::milliseconds tickBudget() const { return tickBudget_; }
  /// Bound on the events one Script keeps for the next tick; the oldest go.
  static constexpr std::size_t kMaxCarried = 1024;

  /// Set native quotas before enrolling scripts, so top-level code is covered.
  void setResourceLimits(SaiContext::ResourceLimits limits) {
    if (!scripts_.empty())
      throw std::logic_error("ScriptSystem: set resource limits before enrollment");
    resourceLimits_ = limits;
  }

  /**
   * @brief Teardown: shut down every still-loaded script (§29.2.3).
   * @details Destroying the ScriptSystem (e.g. with its execution context) is
   *          the "world unloaded/replaced" case where each x3d::nodes::Script's shutdown()
   *          must run. Done before the engine member is destroyed.
   */
  ~ScriptSystem() {
    retireCallbacksBeforeDestruction();
    shutdown();
  }

  /// ISO/IEC 19775-1 §29.2.3: unload scripts while their context is alive. No
  /// program starts meanwhile: a shutdown() that adds Scripts with a shutdown()
  /// like its own would never end.
  void shutdown() {
    closing_ = true;
    {
      IterationGuard guard(*this);  // shutdown() handlers may re-enter attach/detach
      for (std::size_t i = 0; i < scripts_.size(); ++i) {
        Entry &e = *scripts_[i];
        if (e.handle == kInvalidScriptHandle) continue;
        try {
          runScript(e, [&] { e.engine->shutdown(std::exchange(e.handle, kInvalidScriptHandle)); });
        } catch (...) {
          // The world is going away, from a destructor: the other Scripts still shut down.
        }
      }
    }
    entries_.clear();
    scripts_.clear();
    closing_ = false;
  }

  // System interface.

  /**
   * @brief Register `system` with `ctx` and enroll the Scripts of `scene`.
   * @details Scripts initialize in scene order once the system is registered,
   *          so the nodes an initialize() adds to the scene are enrolled through
   *          the context, and a Script an earlier initialize() removed is
   *          skipped. Requires `ctx.buildSceneGraph(scene)`.
   * @return The number of Scripts the scene held.
   */
  static std::size_t attachTo(const std::shared_ptr<ScriptSystem> &system, Scene &scene,
                              X3DExecutionContext &ctx);

  /**
   * @brief Enroll a x3d::nodes::Script node; load + initialize it if load=TRUE.
   * @details Per §29.2.3, initialize() runs before the script's first event, so
   *          we load+initialize at enroll time when the x3d::nodes::Script's load field is
   *          TRUE (the default) and a usable url is present. load=FALSE defers
   *          loading until the author sends a set_load event with TRUE.
   */
  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    x3d::nodes::Script *script = dynamic_cast<x3d::nodes::Script *>(node);
    if (!script) return;
    Entry *e = entryFor(script);
    if (!e) {
      scripts_.push_back(std::make_unique<Entry>(ctx, *script, name_, version_));
      scripts_.back()->sai.setSceneFactory(sceneFactory_);
      scripts_.back()->sai.setSceneCapabilities([this, script, &ctx] {
        return sceneCapabilitiesFor(script, ctx);
      });
      scripts_.back()->sai.setResourceLimits(resourceLimits_);
      scripts_.back()->sai.setNativeMemory(nativeMemory_);
      scripts_.back()->sai.setBrowserHooks(hooksFor(script));
      e = scripts_.back().get();
      entries_[script] = e;
    }
    if (!urlListener_) {
      // §29.2.2: a url event replaces the program; the old one is shut down
      // and the new one initialized at that event's timestamp.
      urlListener_ = true;
      ctx.addFieldWriteListener(ctx.guardCallback(*this, [this, &ctx](const FieldAddress &a) {
        const bool load = a.field == "load" || a.field == "set_load";
        if (!load && a.field != "url" && a.field != "set_url") return;
        auto *target = dynamic_cast<x3d::nodes::Script *>(a.node);
        Entry *entry = target ? entryFor(target) : nullptr;
        if (!entry) return;
        if (load) loadChanged(*entry, ctx);
        else setUrl(target, target->getUrl(), ctx);
      }));
    }
    if (script->getLoad()) {
      IterationGuard guard(*this); // initialize() may remove the Script
      loadAndInitialize(*e, ctx);
    }
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    auto *script = dynamic_cast<x3d::nodes::Script *>(node);
    if (!script) return;
    Entry *e = entryFor(script);
    if (!e) return;
    // Hidden from entryFor at once; freed now or when the walk in progress ends.
    e->detached = true;
    e->script = nullptr;
    entries_.erase(script);
    e->deferred.clear();
    // A Script that removes itself is shut down when its function returns.
    if (e->running) return;
    if (e->handle != kInvalidScriptHandle)
      runScript(*e, [&] { e->engine->shutdown(std::exchange(e->handle, kInvalidScriptHandle)); });
    if (iterating_ == 0) purgeDetached();
  }

  /**
   * @brief Run prepareEvents for every loaded script (once per timestamp).
   * @details Runs before the cascade drain (§29.2.5). Implemented as update() so
   *          the context's per-tick System pass invokes it ahead of route
   *          processing when registered with X3DExecutionContext::addScriptSystem.
   *          Before that, two URL-driven phases run once per tick: a retry of any
   *          fetch that came back Pending, then the autoRefresh
   *          interval check.
   */
  void update(double now, X3DExecutionContext &ctx) override {
    const std::uint64_t gen = ctx.tickGeneration();
    if (lastUpdateGen_ != gen) {
      lastUpdateGen_ = gen;
      if (scene_) syncProtoPeers(ctx, *scene_);
      measureFrame(now, ctx);
      startTick();
      runPendingReloads();
      retryPendingLoads(ctx);
      runAutoRefresh(now, ctx);
      runUrlCreations();
    }
    runPrepareEvents(now, ctx);
  }

  // Explicit phase hooks (the context calls these around the cascade drain).

  /** @brief §29.2.5 prepareEvents() for each loaded script. */
  void runPrepareEvents(double now, X3DExecutionContext &ctx);

  /**
   * @brief Flush any deferred inputs, then §29.2.4 eventsProcessed().
   * @details For mustEvaluate=FALSE scripts, inputs may have been deferred; flush
   *          them now (invoke in arrival order) so their outputs still enter this
   *          cascade. Then call eventsProcessed() at most once per script that
   *          received >=1 event this cascade, with the timestamp of the last
   *          event it processed (§29.2.4). Outputs are drained by the context.
   *          Past the tick budget the rest waits for the next tick.
   */
  void runEventsProcessed(X3DExecutionContext &ctx);

  // Event delivery seam (called from the cascade / a x3d::nodes::Script inputOnly handler).

  /**
   * @brief Deliver one inputOnly author event to a x3d::nodes::Script (§29.2.2).
   * @details mustEvaluate=TRUE: invoke immediately (eager). mustEvaluate=FALSE:
   *          may be deferred to the batch flush (runEventsProcessed) — a
   *          permitted delay (§29.4.1). Either way the script is marked as having
   *          received an event so eventsProcessed() fires this cascade, and the
   *          last-event timestamp is tracked for eventsProcessed()'s outputs.
   *          While the script's program is still being fetched, the last event
   *          of each field waits for it.
   * @param script The receiving x3d::nodes::Script.
   * @param eventName The inputOnly author field name (the handler dispatched to).
   * @param value Boxed event value (concrete C++ type per `type`).
   * @param type The field's type tag (so the backend can marshal `value`).
   * @param timestamp The event's timestamp; the script's outputs carry it.
   */
  void deliverInputEvent(x3d::nodes::Script *script, const std::string &eventName,
                         std::any value, X3DFieldType type, double timestamp) {
    Entry *e = entryFor(script);
    if (!e) return;
    IterationGuard guard(*this); // the function may remove the Script
    if (e->handle == kInvalidScriptHandle) {
      awaitProgram(*e, DeferredEvent{eventName, std::move(value), type, timestamp});
      return;
    }
    // An event reaching a Script while one of its functions runs (a scene
    // edit it made drained the cascade) waits for the batch flush: a
    // function never starts inside another of the same Script.
    const bool wait = mustWait(*e);
    if (script->getMustEvaluate() && !e->running && !wait) {
      runEvent(*e, eventName, value, type, timestamp);
      e->receivedEventThisTick = true;
      e->lastEventTimestamp = timestamp;
    } else {
      e->deferred.push_back(DeferredEvent{eventName, std::move(value), type,
                                          timestamp});
      if (wait) carry(*e);
      if (overTime(*e)) noteOverTime(*e);
    }
  }

  /**
   * @brief Cascade listener: an event was delivered to an author inputOnly
   *        field (installed by X3DExecutionContext::addScriptSystem).
   * @details ISO/IEC 19775-1 §29.2: an event arriving at a Script's eventIn
   *          (inputOnly) invokes the script's function of that name with the
   *          value and the current timestamp. An event to an inputOutput author
   *          field updates the script's view of that field, so the script reads
   *          the new value and does not later write its stale copy back, then
   *          invokes the function set_<field> (ISO/IEC 19777-1 4.3.5.2.1). The
   *          script's own write to the field is not such an event. Ignores
   *          nodes that are not Scripts enrolled in this system (another
   *          language's system, or a shader's uniform).
   */
  void onAuthorInput(X3DNode *node, const FieldInfo &info,
                     const std::any &value, X3DExecutionContext &ctx) {
    auto *script = dynamic_cast<x3d::nodes::Script *>(node);
    Entry *e = script ? entryFor(script) : nullptr;
    if (!e) return;
    if (info.access == AccessType::InputOnly) {
      deliverInputEvent(script, info.x3dName, value, info.type, ctx.now());
    } else if (e->handle != kInvalidScriptHandle) {
      // The script's own write to the field arrives here as an event too; it
      // is not an event sent to the script, so no function runs for it.
      if (e->sai.takeSelfPost(info.x3dName, info.type, value)) return;
      if (e->running || mustWait(*e)) {
        e->deferred.push_back(DeferredEvent{"set_" + info.x3dName, value, info.type, ctx.now(),
                                            info.x3dName});
        if (mustWait(*e)) carry(*e);
        return;
      }
      e->engine->updateField(e->handle, info.x3dName, value, info.type);
      // ISO/IEC 19777-1 4.3.5.2.1: the function for an inputOutput field is
      // the field name with set_ prepended. A script without one ignores the
      // event (4.3.5.4).
      deliverInputEvent(script, "set_" + info.x3dName, value, info.type, ctx.now());
    } else {
      awaitProgram(*e, DeferredEvent{"set_" + info.x3dName, value, info.type, ctx.now(), info.x3dName});
    }
  }

  /**
   * @brief Cascade listener: a value of an author field came after the field's
   *        event of this timestamp, and was not sent.
   * @details ISO/IEC 19777-1 4.3.5.3: of several calls of a Script in one
   *          timestamp, only the first event of an output field is sent. Says so
   *          in the Script's log, once for each field. An outputOnly value equal to
   *          the one that was sent loses nothing and is not reported.
   */
  void onUnsent(X3DNode *node, const FieldInfo &info, const std::any &value);

  /**
   * @brief Deliver a set_url event: shutdown old, swap url, load + initialize.
   * @details §29.2.2/§29.2.3: changing url shuts the running script down then
   *          loads + initializes the new content. The url preference list is
   *          re-run from the top: inline entries decode, external entries go
   *          through the AssetResolver seam, and the autoRefresh
   *          window restarts from the new load.
   */
  void setUrl(x3d::nodes::Script *script, const MFString &newUrl,
              X3DExecutionContext &ctx) {
    Entry *e = entryFor(script);
    if (!e) {
      attach(script, ctx);
      e = entryFor(script);
    }
    script->setUrl(newUrl);
    if (!e) return;
    // The program is replaced when its running function returns, and at most
    // kMaxReloads times in one tick: a program that sets its own url as it
    // starts would otherwise reload without end inside one cascade.
    e->urlPending = true;
    IterationGuard guard(*this); // either program may remove the Script
    if (!e->running) finishCall(*e);
  }

  /** @brief Calls `f(script, sai)` for each enrolled Script, in enrolment order. `f` must not
   *         run script code or change the scene. */
  template <class F> void forEachScript(F &&f) const {
    for (const auto &e : scripts_)
      if (!e->detached) f(*e->script, e->sai);
  }

  /** @brief The SAI surface for a script (null if not enrolled). */
  SaiContext *saiFor(x3d::nodes::Script *script) {
    Entry *e = entryFor(script);
    return e ? &e->sai : nullptr;
  }

  /** @brief The load handle for a script (kInvalidScriptHandle if unloaded). */
  ScriptHandle handleFor(x3d::nodes::Script *script) {
    Entry *e = entryFor(script);
    return e ? e->handle : kInvalidScriptHandle;
  }

  /**
   * @brief Decode a single inline ecmascript:/javascript:/vrmlscript: url entry.
   * @details Returns the text after the scheme prefix, or empty if `entry` is
   *          not an inline script url.
   */
  static std::string decodeInlineUrl(const std::string &entry) {
    static const char *kSchemes[] = {"ecmascript:", "javascript:",
                                     "vrmlscript:"};
    for (const char *scheme : kSchemes) {
      const std::size_t n = std::char_traits<char>::length(scheme);
      if (entry.size() >= n && entry.compare(0, n, scheme) == 0) {
        return entry.substr(n);
      }
    }
    return {};
  }

  /** @brief True if `entry` carries its script body inline (no fetch needed). */
  static bool isInlineScheme(const std::string &entry) { return isInlineScriptUrl(entry); }

  /**
   * @brief Decode an inline ecmascript:/javascript: url to its source body.
   * @details Returns the text after the first recognized inline scheme prefix,
   *          or empty if no entry in the preference list is an inline script.
   *          The url is a preference-ordered list (§29.2.8): the first inline
   *          entry wins. External (non-inline) entries are not fetched here —
   *          that needs the AssetResolver seam and is done by resolveAndLoad().
   */
  static std::string decodeInlineSource(const MFString &url) {
    for (const std::string &entry : url) {
      if (isInlineScheme(entry)) return decodeInlineUrl(entry);
    }
    return {};
  }

  /**
   * @brief The script's IO-free body: sourceCode if non-empty, else inline url.
   * @details Readers write
   *          an inline `<![CDATA[...]]>` block / JSON source member / VRML body
   *          into x3d::nodes::Script.sourceCode, so prefer it. When sourceCode is empty (the
   *          programmatic / inline-url path) fall back to the url inline scheme
   *          decode (ecmascript:/javascript:/vrmlscript:). An external url yields
   *          empty here — resolveAndLoad() is the path that fetches those through
   *          the AssetResolver seam.
   */
  static std::string scriptSource(const x3d::nodes::Script &script) {
    const SFString &src = script.getSourceCode();
    if (!src.empty()) return src;
    return decodeInlineSource(script.getUrl());
  }

private:
  bool urlListener_ = false;
  struct DeferredEvent {
    std::string eventName;
    std::any value;
    X3DFieldType type;
    double timestamp;
    std::string updateField = {}; ///< inputOutput field to refresh before the call
  };

  /// Per-enrolled-script state: its SAI surface, load handle, and tick flags.
  struct Entry {
    Entry(X3DExecutionContext &ctx, x3d::nodes::Script &script, const std::string &name,
          const std::string &version)
        : script(&script), sai(ctx, script, name, version) {}

    x3d::nodes::Script *script;
    SaiContext sai;
    ScriptHandle handle = kInvalidScriptHandle;
    ScriptEngine *engine = nullptr; ///< the engine that minted `handle`
    bool receivedEventThisTick = false;
    double lastEventTimestamp = 0.0;
    std::optional<double> lastPrepareTime;
    std::vector<DeferredEvent> deferred;
    bool carried = false;       ///< `deferred` or `owesProcessed` is from an earlier tick
    bool owesProcessed = false; ///< an earlier tick's eventsProcessed() has not run
    bool dropped = false;       ///< "events dropped" printed
    std::unordered_set<std::string> unsentLogged; ///< fields onUnsent() has reported
    std::chrono::steady_clock::duration eventTime{}; ///< its event functions took this in tick `eventTick`
    std::uint64_t eventTick = 0;
    bool overTimeLogged = false;
    bool detached = false;  ///< detached during a walk; erased when it ends
    int running = 0;        ///< engine calls in progress (load or a function)
    bool urlPending = false; ///< url changed while running; reload on return
    bool reloading = false;  ///< finishCall is replacing the program
    std::uint64_t reloadGen = ~std::uint64_t{0}; ///< tick of the reload count
    int reloads = 0;         ///< program replacements in that tick

    // External-url fetch state
    std::size_t urlCandidate = 0;  ///< next url entry to try (preference order)
    bool pendingFetch = false;     ///< last resolver call was Pending -> retry
    bool urlFailureLogged = false; ///< "no url entry loaded" printed for this url
    /// autoRefresh clock: the window opens at the first load after attach or a
    /// url change, and `autoRefreshTimeLimit` is measured from there.
    UrlRefreshTimer refresh;
    std::uint64_t refreshTick = 0; ///< the refresh its url is fetched for (RefreshScope)

    // Only an ordinary Pending retry resumes at the current URL.
    void startFetch(std::uint64_t tick = 0) {
      urlCandidate = 0;
      pendingFetch = false;
      refreshTick = tick;
    }
  };

  /// Run one script function, then send its directOutput writes as input
  /// events (§29.2.6; ISO/IEC 19777-1 §4.3.5.2.2), also when it throws.
  /// Counts engine calls in progress on `e` (see finishCall). The outermost
  /// call also sets the deadline that bounds the scene parsing it asks for.
  struct Running {
    ScriptSystem &sys;
    Entry &e;
    Running(ScriptSystem &system, Entry &entry, const ScriptEngine &engine) : sys(system), e(entry) {
      if (sys.calls_++ == 0) sys.callsStart_ = std::chrono::steady_clock::now();
      if (e.running++ == 0 && engine.callBudget().count() > 0)
        e.sai.setCallDeadline(std::chrono::steady_clock::now() + engine.callBudget());
    }
    ~Running() {
      if (--e.running == 0) e.sai.setCallDeadline(std::nullopt);
      if (--sys.calls_ == 0) sys.spent_ += std::chrono::steady_clock::now() - sys.callsStart_;
    }
    Running(const Running &) = delete;
    Running &operator=(const Running &) = delete;
  };

  template <class Call> void runScript(Entry &e, Call &&call) {
    try {
      Running running(*this, e, *e.engine);
      try {
        call();
      } catch (...) {
        e.sai.commitDirectWrites();
        throw;
      }
      e.sai.commitDirectWrites();
    } catch (...) {
      if (!e.running) {
        try { finishCall(e); } catch (...) {}
      }
      throw;
    }
    if (!e.running) finishCall(e);
  }

  /// Apply what a Script asked for about itself while it ran, once its
  /// outermost call has returned: shut it down if it left the scene, load
  /// its new url if it changed.
  void finishCall(Entry &e) {
    if (e.detached) {
      if (e.handle != kInvalidScriptHandle)
        runScript(e, [&] { e.engine->shutdown(std::exchange(e.handle, kInvalidScriptHandle)); });
      return;
    }
    X3DExecutionContext &ctx = e.sai.context();
    if (scene_) syncProtoPeers(ctx, *scene_);
    if (!e.urlPending || e.reloading || closing_ || outOfTime()) return;
    e.reloading = true;
    while (e.urlPending && !e.detached) {
      const std::uint64_t gen = ctx.tickGeneration();
      if (e.reloadGen != gen) e.reloadGen = gen, e.reloads = 0;
      if (e.reloads >= kMaxReloads) break; // the rest waits for the next tick
      ++e.reloads;
      e.urlPending = false;
      // As a call, so that `e` survives a shutdown() that removes the Script.
      if (e.handle != kInvalidScriptHandle)
        runScript(e, [&] { e.engine->retire(std::exchange(e.handle, kInvalidScriptHandle)); });
      if (e.detached) break;
      // A url change re-runs the preference list from the top; the
      // autoRefresh window restarts from the new load.
      e.startFetch();
      e.urlFailureLogged = false;
      e.refresh.close();
      if (e.script->getLoad()) loadAndInitialize(e, ctx);
    }
    e.reloading = false;
    if (e.detached) finishCall(e);
  }
  /// Program replacements per Script per tick (url changes, §29.2.2).
  static constexpr int kMaxReloads = 8;

  /// Url changes held over from an earlier tick's reload limit.
  void runPendingReloads() {
    IterationGuard guard(*this);
    for (std::size_t i = 0; i < scripts_.size(); ++i) {
      Entry &e = *scripts_[i];
      if (outOfTime()) break;
      if (!e.detached && e.urlPending && !e.running) finishCall(e);
    }
  }

  Entry *entryFor(x3d::nodes::Script *script) {
    const auto it = entries_.find(script);
    return it == entries_.end() ? nullptr : it->second;
  }

  /// Load `source` with `engine` if it takes it; on success the Entry runs on it.
  bool tryLoad(Entry &e, ScriptEngine &engine, const std::string &source,
               const std::string &urlEntry) {
    if (!engine.acceptsSource(source)) return false;
    ScriptHandle h = kInvalidScriptHandle;
    {
      Running running(*this, e, engine);  // top-level code runs here
      h = engine.loadFromUrl(*e.script, source, e.sai, urlEntry);
    }
    if (h == kInvalidScriptHandle) return false;
    e.handle = h;
    e.engine = &engine;
    return true;
  }

  /**
   * @brief Load the Script from sourceCode, else from its url preference list.
   * @details `Script.sourceCode` (reader CDATA, JSON source, VRML body) goes to
   *          the first engine that accepts and loads it. Otherwise the url is
   *          walked in preference order (§29.2.8), each entry offered to the
   *          engines in registration order (ScriptEngine::urlUse):
   *            - Direct -> inline schemes are decoded, other entries passed as
   *                        written (`java:` class names);
   *            - Fetch  -> fetched once per entry through the AssetResolver:
   *                        Ready bytes go to each fetching engine that accepts
   *                        them; Pending remembers the position and retries on
   *                        a later tick; Failed moves on;
   *            - Skip   -> the next engine.
   *          An entry no engine loads (unclaimed, failed fetch, a program that
   *          fails to load, an engine that is unavailable) gives way to the
   *          next. Returns false while nothing is loaded; the Script stays
   *          inert, a permitted delay (§29.2.3).
   *          Top-level code runs here even in a program that then fails to
   *          load. When it removed the Script or changed its url, the rest of
   *          the list is dropped (see loadAndInitialize).
   */
  bool resolveAndLoad(Entry &e) {
    const auto superseded = [&e] { return e.detached || e.urlPending; };
    // Copies: top-level code can replace both fields.
    const SFString src = e.script->getSourceCode();
    if (!src.empty()) {
      for (auto &engine : engines_)
        if (superseded() || tryLoad(e, *engine, src, {})) return e.handle != kInvalidScriptHandle;
      return false;
    }
    const MFString url = e.script->getUrl();
    for (; e.urlCandidate < url.size() && !superseded(); ++e.urlCandidate) {
      const std::string &u = url[e.urlCandidate];
      if (u.empty()) continue;
      std::optional<std::string> fetched;
      bool fetchTried = false;
      for (auto &engine : engines_) {
        const ScriptEngine::UrlUse use = engine->urlUse(u);
        if (use == ScriptEngine::UrlUse::Skip) continue;
        if (use == ScriptEngine::UrlUse::Direct) {
          if (tryLoad(e, *engine, isInlineScheme(u) ? decodeInlineUrl(u) : u, u) || superseded()) break;
          continue;
        }
        if (!fetchTried) {
          fetchTried = true;
          try {
            const extract::RefreshScope refreshing(e.refreshTick);
            const auto r = fetchResource(e.script, u, extract::AssetKind::Script);
            if (r.pending()) {
              e.pendingFetch = true;
              return false; // retry this same candidate on a later tick
            }
            if (r.ready()) fetched.emplace(r.bytes.begin(), r.bytes.end());
          } catch (const std::bad_alloc &) {
            throw;
          } catch (const ParseResourceLimitError &) {
            throw;
          } catch (const std::exception &ex) {
            e.sai.print("Script.url: " + u + ": " + ex.what() + "\n");
          }
        }
        if (fetched && tryLoad(e, *engine, *fetched, u)) break;
        if (superseded()) break;
      }
      if (e.handle != kInvalidScriptHandle) {
        e.pendingFetch = false;
        return true;
      }
    }
    e.pendingFetch = false;
    logUrlFailure(e, url);
    return false;
  }

  /// §9.3.2 a write to load: TRUE reads a program that was deferred, and the
  /// refresh window opens afresh; FALSE stops the refreshes. A program that is
  /// already running keeps running.
  void loadChanged(Entry &e, X3DExecutionContext &ctx) {
    e.refresh.close();
    if (!e.script->getLoad()) {
      e.pendingFetch = false;
      return;
    }
    if (e.handle != kInvalidScriptHandle) {
      if (ctx.tickGeneration() != 0) e.refresh.loaded(ctx.now(), e.script->getAutoRefresh());
      return;
    }
    if (e.running || e.reloading) return;
    IterationGuard guard(*this); // initialize() may remove the Script
    e.startFetch();
    loadAndInitialize(e, ctx);
  }

  /// Say once, on the Script's log, that no url entry could be loaded.
  void logUrlFailure(Entry &e, const MFString &url) {
    if (e.detached || e.urlPending || e.urlFailureLogged) return;
    std::string tried;
    for (const auto &u : url) {
      if (u.empty()) continue;
      // Inline programs can be long; name the scheme only.
      tried += (tried.empty() ? "" : ", ") + (isInlineScheme(u) ? u.substr(0, u.find(':') + 1) + "..." : u);
      if (std::all_of(engines_.begin(), engines_.end(),
                      [&](const auto &engine) { return engine->urlUse(u) == ScriptEngine::UrlUse::Skip; }))
        tried += " (no engine in this host runs it)";
      if (tried.size() > 200) {
        tried += ", ...";
        break;
      }
    }
    if (tried.empty()) return;
    e.urlFailureLogged = true;
    e.sai.print("Script.url: no entry could be loaded: " + tried + "\n");
  }

  /**
   * @brief Load (resolveAndLoad) then initialize a Script.
   * @details No-op if already loaded. A Pending or absent source yields no
   *          handle (the script stays inert until content arrives).
   *          initialize() runs immediately after a successful load so it
   *          precedes the script's first event (§29.2.3).
   */
  void loadAndInitialize(Entry &e, X3DExecutionContext &ctx) {
    if (e.handle != kInvalidScriptHandle || closing_) return; // already loaded, or never to be
    if (outOfTime()) {
      e.pendingFetch = true; // retryPendingLoads, next tick
      return;
    }
    const bool loaded = resolveAndLoad(e);
    if (e.detached || e.urlPending) {
      finishCall(e); // its top-level code removed it or changed its url
      return;
    }
    if (!loaded) return; // pending fetch / no content -> inert
    runScript(e, [&] { e.engine->initialize(e.handle); });
    if (e.detached || e.handle == kInvalidScriptHandle) return;
    // The host's clock is known from the first tick on: runAutoRefresh opens
    // the window of a Script loaded before it.
    if (ctx.tickGeneration() != 0) e.refresh.loaded(ctx.now(), e.script->getAutoRefresh());
  }

  /**
   * @brief Retry any fetch that last came back Pending.
   * @details A Pending result is the resolver's "not ready yet — retry next
   *          frame" contract; a Pending fetch never blocks a frame. Retried here
   *          once per tick, at the same url candidate.
   */
  void retryPendingLoads(X3DExecutionContext &ctx) {
    IterationGuard guard(*this);
    for (std::size_t i = 0; i < scripts_.size(); ++i) {
      Entry &e = *scripts_[i];
      if (outOfTime()) break;
      if (e.detached) continue;
      if (e.handle != kInvalidScriptHandle || !e.pendingFetch) continue;
      if (!e.script->getLoad()) continue;
      loadAndInitialize(e, ctx);
      if (e.handle != kInvalidScriptHandle) e.pendingFetch = false;
    }
  }

  /**
   * @brief Run the autoRefresh interval for every script.
   * @details When `now` reaches the armed interval, the content is re-fetched and
   *          the script re-initialized: shutdown -> resolve+load -> initialize
   *          (§29.2.3, the same sequence as a url change). Refreshing stops once
   *          `autoRefreshTimeLimit` (measured from the load that opened the
   *          refresh window) has elapsed;
   *          a limit of 0 means no limit. A refresh whose fetch is Pending leaves
   *          the script unloaded and arms a retry, exactly like the initial load.
   */
  void runAutoRefresh(double now, X3DExecutionContext &ctx) {
    IterationGuard guard(*this);
    for (std::size_t i = 0; i < scripts_.size(); ++i) {
      Entry &e = *scripts_[i];
      if (outOfTime()) break;
      if (e.detached) continue;
      if (e.handle != kInvalidScriptHandle && !e.refresh.open)
        e.refresh.loaded(now, e.script->getAutoRefresh());
      if (!e.refresh.due(now, e.script->getAutoRefresh(),
                         e.script->getAutoRefreshTimeLimit()))
        continue;
      if (!e.script->getLoad()) continue;
      refresh(e, ctx);
    }
  }

  /**
   * @brief Shut down, re-resolve from url, and re-initialize a loaded script.
   * @details The refresh window is left open: autoRefreshTimeLimit bounds the
   *          whole refresh period, not an individual interval.
   */
  void refresh(Entry &e, X3DExecutionContext &ctx) {
    const auto reloadGen = e.reloadGen;
    const int reloads = e.reloads;
    if (e.handle != kInvalidScriptHandle)
      runScript(e, [&] { e.engine->retire(std::exchange(e.handle, kInvalidScriptHandle)); });
    // The retiring program can remove itself or select a replacement URL.
    if (e.detached || e.urlPending || e.reloadGen != reloadGen || e.reloads != reloads) return;
    ctx.authorFields().resetValues(*e.script); // §29.3.1, before the new program starts
    e.startFetch(ctx.tickGeneration());
    loadAndInitialize(e, ctx);
  }

  /// Registration order is the order url entries are offered in.
  std::vector<std::shared_ptr<ScriptEngine>> engines_;
  std::string name_;
  std::string version_;
  extract::AssetResolver resolver_;
  extract::AssetResolverWithBase resolverWithBase_;
  std::string baseUrl_;
  Scene *scene_ = nullptr;
  X3DDocument *document_ = nullptr;
  std::string worldUrl_;
  std::vector<BrowserRequest> requests_;
  bool acceptRequests_ = false;

  // Browser.createX3DFromURL in flight: the next url entry to fetch, retried
  // each tick while the resolver answers Pending.
  struct UrlCreation {
    x3d::nodes::Script *script;
    std::vector<std::string> url;
    std::weak_ptr<X3DNode> node;
    std::string field;
    std::optional<std::int32_t> callback{}; ///< call the Script with this id instead
    std::size_t next = 0;
  };
  std::int32_t nextSceneId_ = 1;
  std::vector<UrlCreation> creations_;

  // Browser.currentFrameRate / currentSpeed: the last frame's tick interval
  // and viewer travel.
  bool haveFrame_ = false;
  double lastFrameTime_ = 0.0;
  SFVec3f lastEye_{};
  double speed_ = 0.0;

  ModelCapabilities sceneCapabilitiesFor(const X3DNode *script, const X3DExecutionContext &ctx) const;

  /// Queued requests wait on the native heap, so their text is bounded.
  static void requireShort(const std::vector<std::string> &list) {
    std::size_t bytes = list.size() * sizeof(std::string);
    for (const auto &text : list) bytes += text.size();
    if (bytes > kMaxRequestBytes) throw std::length_error("Browser: a url or parameter list is over 1 MiB");
  }

  BrowserHooks hooksFor(x3d::nodes::Script *script) {
    BrowserHooks h;
    h.scene = [this] { return scene_; };
    h.document = [this] { return document_; };
    h.worldUrl = [this] { return worldUrl_; };
    h.currentSpeed = [this] { return speed_; };
    h.createFromUrl = [this, script](std::vector<std::string> url, const SFNode &node,
                                     std::string field) {
      if (creations_.size() >= kMaxQueued)
        throw std::length_error("createX3DFromURL: too many fetches in flight");
      requireShort(url);
      creations_.push_back({script, std::move(url), node, std::move(field)});
    };
    h.loadScene = [this, script](std::vector<std::string> url) {
      if (creations_.size() >= kMaxQueued)
        throw std::length_error("createX3DFromURL: too many fetches in flight");
      requireShort(url);
      const auto id = nextSceneId_++;
      creations_.push_back({script, std::move(url), {}, {}, id});
      return id;
    };
    h.fetchScene = [this, script](const std::vector<std::string> &url) {
      Entry *e = entryFor(script);
      std::size_t next = 0;
      MFNode nodes;
      if (!e || !fetchSceneFrom(*e, url, next, true, nodes))
        throw std::runtime_error(next < url.size() ? "URL_UNAVAILABLE: " + url[next] + " is still loading"
                                                   : "URL_UNAVAILABLE: no url could be loaded");
      return nodes;
    };
    h.adopt = [this, script](Scene &created) {
      if (Entry *e = entryFor(script); e && scene_) adoptFragment(e->sai.context(), *scene_, created);
    };
    h.references = [this, script] { return SceneTextFactory::References{protoResolver_, baseFor(script)}; };
    h.instantiate = [this, script](const proto_declarations::Declaration &declaration) {
      Entry *e = entryFor(script);
      if (!e || !scene_) throw std::logic_error("newInstance: this host provides no currentScene");
      return proto_declarations::instantiate(*scene_, declaration, protoResolver_, baseFor(script), e->sai.callBudget());
    };
    h.request = [this, script](BrowserRequest r) {
      if (!acceptRequests_)
        throw std::logic_error("Browser: this host takes no loadURL or replaceWorld requests");
      if (requests_.size() >= kMaxQueued)
        throw std::length_error("Browser: too many world requests in one tick");
      requireShort(r.url);
      requireShort(r.parameter);
      if (r.nodes.size() > resourceLimits_.createdRoots) throw std::length_error("replaceWorld: too many root nodes");
      r.baseUrl = baseFor(script);
      requests_.push_back(std::move(r));
    };
    return h;
  }

  void measureFrame(double now, X3DExecutionContext &ctx) {
    if (scripts_.empty()) return;
    const SFVec3f eye = ctx.cameraWorldPosition();
    if (haveFrame_ && now > lastFrameTime_) {
      const double dt = now - lastFrameTime_;
      const double dx = eye.x - lastEye_.x, dy = eye.y - lastEye_.y, dz = eye.z - lastEye_.z;
      speed_ = std::sqrt(dx * dx + dy * dy + dz * dz) / dt;
      for (auto &up : scripts_) up->sai.setCurrentFrameRate(1.0 / dt);
    }
    haveFrame_ = true;
    lastFrameTime_ = now;
    lastEye_ = eye;
  }

  // Fetch and parse the first url entry from `next` on that loads. False with
  // `next` at an entry the resolver answered Pending for, or past the end when
  // none loads. Failed and unparsable entries give way to the next one.
  // A call deadline moves by the time the host takes to fetch, which is not
  // the Script's.
  bool fetchSceneFrom(Entry &e, const std::vector<std::string> &urls, std::size_t &next,
                      bool acceptEmpty, MFNode &nodes) {
    for (; next < urls.size(); ++next) {
      const auto &url = urls[next];
      if (url.empty()) continue;
      try {
        const auto asked = std::chrono::steady_clock::now();
        const auto r = fetchResource(e.script, url, extract::AssetKind::Inline);
        if (const auto deadline = e.sai.callDeadline())
          e.sai.setCallDeadline(*deadline + (std::chrono::steady_clock::now() - asked));
        if (r.pending()) return false;
        if (!r.ready()) continue;
        namespace urls = x3d::codec::asset_document_detail;
        nodes = e.sai.createX3DFromString(
            std::string(r.bytes.begin(), r.bytes.end()), true,
            urls::documentBaseDir(r.finalUrl.empty() ? urls::resolveUrl(url, baseFor(e.script)) : r.finalUrl));
        if (nodes.empty() && !acceptEmpty) throw std::runtime_error("the file contains no nodes");
        return true;
      } catch (const std::bad_alloc &) {
        throw;
      } catch (const std::exception &ex) {
        e.sai.print("createX3DFromURL: " + url + ": " + ex.what() + "\n");
      }
    }
    return false;
  }

  // Continue each createX3DFromURL in flight once per tick. The roots go to
  // node.field as the Script's own write (§29.4.1 gates), or to the Script's
  // callback; the Script's log records a request that runs out of urls.
  void runUrlCreations() {
    IterationGuard guard(*this);  // a send may detach a Script; its Entry stays until the guard ends
    std::vector<UrlCreation> keep;
    for (auto &c : std::exchange(creations_, {})) {
      if (outOfTime()) {
        keep.push_back(std::move(c));
        continue;
      }
      Entry *e = entryFor(c.script);
      const auto node = c.node.lock();
      if (!e || (!node && !c.callback)) continue;
      MFNode nodes;
      bool done = false;
      {
        std::optional<Running> parsing; // bounds parsing by one call budget
        if (e->engine) parsing.emplace(*this, *e, *e->engine);
        done = fetchSceneFrom(*e, c.url, c.next, c.callback.has_value(), nodes);
        if (done && node) {
          e->sai.clearCreatedNames();
          try {
            e->sai.setField(node, c.field, std::move(nodes));
          } catch (const std::bad_alloc &) {
            throw;
          } catch (const std::exception &ex) {
            e->sai.print("createX3DFromURL: " + c.url[c.next] + ": " + ex.what() + "\n");
          }
        }
      }
      e->sai.commitDirectWrites(); // the roots go out now, as a function's writes do
      if (!e->running) finishCall(*e);
      if (!done && c.next < c.url.size()) {
        keep.push_back(std::move(c));
        continue;
      }
      if (!done) e->sai.print("createX3DFromURL: no url could be loaded\n");
      if (c.callback) callSceneLoaded(*e, *c.callback, done ? std::optional(std::move(nodes)) : std::nullopt);
    }
    // A creation started during this pass waits for the next tick.
    keep.insert(keep.end(), std::make_move_iterator(creations_.begin()),
                std::make_move_iterator(creations_.end()));
    creations_ = std::move(keep);
  }

  void callSceneLoaded(Entry &e, std::int32_t id, std::optional<MFNode> roots) {
    if (e.detached || e.handle == kInvalidScriptHandle) return;
    e.sai.setLoadedScene(std::move(roots));
    runScript(e, [&] {
      e.engine->invoke(e.handle, browser::kSceneLoadedName, std::any(SFInt32(id)), X3DFieldType::SFInt32,
                       e.sai.currentTime());
    });
    e.sai.setLoadedScene(std::nullopt);
    e.sai.clearCreatedNames();
  }

  // The Script's own document directory: a non-empty Scene::nodeBaseUrls entry
  // (a Script an Inline brought in), else the fallback base.
  std::string baseFor(const X3DNode *script) const {
    if (scene_)
      for (const auto &[node, base] : scene_->nodeBaseUrls)
        if (const auto owned = node.lock(); owned && owned.get() == script)
          return base.empty() ? baseUrl_ : base;
    return baseUrl_;
  }

  extract::AssetResult fetchResource(const X3DNode *script, const std::string &url,
                                     extract::AssetKind kind) {
    if (resolverWithBase_) return resolverWithBase_(url, kind, baseFor(script));
    return resolver_(url, kind);
  }
  SaiContext::SceneFactory sceneFactory_;
  ProtoDeclarationResolver protoResolver_;
  SaiContext::ResourceLimits resourceLimits_;
  std::shared_ptr<NativeMemory> nativeMemory_ = std::make_shared<NativeMemory>();
  std::vector<std::unique_ptr<Entry>> scripts_;
  /// The entry of each enrolled Script; detached ones are left out.
  std::unordered_map<const x3d::nodes::Script *, Entry *> entries_;
  // §29.2.5 once-per-timestamp guard for the prepareEvents phase.
  bool havePrepared_ = false;
  std::uint64_t preparedGen_ = 0;
  // Script callbacks can re-enter attach/detach (createX3DFromString +
  // insertion, a directOutput write). While a loop walks scripts_, detach marks
  // the entry and the outermost loop's guard erases it, so no Entry or
  // iterator a loop holds is freed under it. Loops walk by index, so entries
  // appended meanwhile are safe too.
  int iterating_ = 0;
  bool closing_ = false; ///< shutdown() is in progress
  struct IterationGuard {
    explicit IterationGuard(ScriptSystem &s) : sys(s) { ++sys.iterating_; }
    ~IterationGuard() {
      if (--sys.iterating_ == 0) sys.purgeDetached();
    }
    IterationGuard(const IterationGuard &) = delete;
    IterationGuard &operator=(const IterationGuard &) = delete;
    ScriptSystem &sys;
  };
  void purgeDetached() {
    scripts_.erase(std::remove_if(scripts_.begin(), scripts_.end(),
                                  [](const auto &entry) { return entry->detached && !entry->running; }),
                   scripts_.end());
  }
  // The tick budget: time the outermost calls of this tick have taken.
  std::chrono::milliseconds tickBudget_{0};
  std::chrono::steady_clock::duration spent_{};
  std::chrono::steady_clock::time_point callsStart_{};
  int calls_ = 0;          ///< engine calls in progress, all Scripts
  std::uint64_t ticks_ = 0; ///< 0 while a session is created
  bool carrying_ = false;  ///< some Entry is carried
  bool lateLogged_ = false;
  std::size_t first_ = 0;  ///< the Script this tick's walks start at
  std::optional<std::size_t> stopped_; ///< the one it stopped at, where the next starts

  bool outOfTime() const;
  /// The event functions of `e` have used a whole call budget in this tick. A
  /// function that adds nodes and ROUTEs back to its own Script could otherwise
  /// receive events forever: the limit of one event per field and timestamp
  /// (§4.4.8.3) only ends a loop between nodes that already exist.
  bool overTime(const Entry &e) const;
  void noteOverTime(Entry &e);
  void runEvent(Entry &e, const std::string &name, const std::any &value, X3DFieldType type, double timestamp);
  /// `e` has events waiting that the next one must not overtake.
  bool mustWait(const Entry &e) const { return e.carried || outOfTime() || overTime(e); }
  /// Entries in walk order: from first_ on, then the ones before it.
  std::size_t walkIndex(std::size_t i) const;
  void stopAt(std::size_t index);
  bool runDeferred(Entry &e, std::size_t index);
  void runLastProcessed(Entry &e);
  void carry(Entry &e);
  void awaitProgram(Entry &e, DeferredEvent event);
  void startTick();
  // Once-per-tick guard for the URL phases (retry-pending + autoRefresh).
  std::uint64_t lastUpdateGen_ = ~std::uint64_t{0};
};

struct ScriptSyntaxError {
  std::string message;
  std::uint32_t line = 0; ///< of the Script in the parsed file, 0 when unknown; the message names it
};

/// One error per Script program in `scene` that `engine` does not compile: "Script 'DEF':
/// <error> (line N)", with " url[i]" for an inline url entry. `x3d validate` and `x3d_doc_validate`
/// report them. Programs the engine does not accept are skipped; nothing runs.
std::vector<ScriptSyntaxError> scriptSyntaxErrors(const Scene &scene, ScriptEngine &engine);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCRIPT_SYSTEM_HPP
