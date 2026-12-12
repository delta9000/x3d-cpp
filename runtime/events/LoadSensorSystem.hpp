// LoadSensorSystem.hpp
// §9.4.3 Networking — LoadSensor as a live X3DNetworkSensorNode. A time-driven
// System observes each LoadSensor's watched X3DUrlObject children per tick,
// resolving their load state through the injected extract::AssetResolver seam,
// and emits isActive / isLoaded / loadTime / progress per the spec. Per-sensor
// state lives here in a map, never on the node (the node model stays pure data).
// IO-free: the system is pure over the seam and ships no concrete backend. The
// default resolver is the null stub (Failed); an app injects a real backend —
// e.g. the CLI wires io::file::makeFileResolver (path-confined local files; ADR-0038),
// which stays out of the public SDK headers.
// Design: x3d-cpp@db23737:docs/superpowers/specs/2026-07-17-loadsensor-design.md.
#ifndef X3D_RUNTIME_LOAD_SENSOR_SYSTEM_HPP
#define X3D_RUNTIME_LOAD_SENSOR_SYSTEM_HPP

#include "OrderedNodeMap.hpp"
#include "X3DSystem.hpp"
#include "NodeKind.hpp"
#include "FieldRead.hpp"
#include "RecursionLimits.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "AssetResolver.hpp"
#include "x3d/nodes/LoadSensor.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/Anchor.hpp"
#include "x3d/nodes/Inline.hpp"

#include <algorithm>
#include <any>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include "CoreTypes.hpp"

namespace x3d::runtime {


namespace detail_loadsensor {
// A loaded Inline is ready when every nested Inline with a requested URL is
// ready. An unresolved request is pending or failed in the owning scene.
enum class NestedLoad { Loaded, Pending, Failed };
inline NestedLoad nestedInlineState(const X3DNode &n, const Scene *scene,
                                    std::size_t depth = 0) {
  if (depth >= kMaxNestingDepth) return NestedLoad::Loaded;
  NestedLoad state = NestedLoad::Loaded;
  const auto visit = [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
    if (state == NestedLoad::Failed) return;
    if (dynamic_cast<const x3d::nodes::Inline *>(c.get()) &&
        !(scene && scene->expandedInlineScenes.contains(c.get()))) {
      auto *uo = dynamic_cast<const x3d::nodes::X3DUrlObject *>(c.get());
      // An empty url names nothing to load, so it cannot have failed.
      if (uo && (!uo->getLoad() || uo->getUrl().empty())) return;
      state = scene && scene->pendingInlines.count(c.get()) ? NestedLoad::Pending
                                                            : NestedLoad::Failed;
      return;
    }
    const NestedLoad inner = nestedInlineState(*c, scene, depth + 1);
    if (inner != NestedLoad::Loaded) state = inner;
  };
  if (scene) forEachSceneChild(scene->expandedInlineScenes, n, visit);
  else forEachChildNode(n, visit);
  return state;
}
// Embedded schemes carry their bytes in the URL string itself, so they resolve
// Ready without any resolver call.
inline bool isEmbeddedScheme(const std::string &u) {
  auto starts = [&](const char *p) { return u.rfind(p, 0) == 0; };
  return starts("ecmascript:") || starts("javascript:") || starts("data:");
}
// AssetKind for a watched child (advisory to current backends; picks the
// intent branch per the two AssetResolver invocation contracts).
inline extract::AssetKind kindForNode(X3DNode *c) {
  const std::string t = c->nodeTypeName();
  if (t == "MovieTexture" || t == "AudioClip")
    return extract::AssetKind::Movie; // streamed-media first-frame rule
  if (t == "Inline")
    return extract::AssetKind::Inline;
  if (t == "GeoMetadata")
    return extract::AssetKind::Metadata;
  if (t.find("Texture") != std::string::npos)
    return extract::AssetKind::Texture;
  return extract::AssetKind::Inline; // generic bytes
}
// Anchor default policy: an intra-scene "#Name" fragment is "loaded" iff a
// Viewpoint DEF'd `name` exists in the scene (the viewpoint-bind Anchor case).
inline bool isViewpointDef(const Scene &scene, const std::string &name) {
  auto n = scene.resolve(name);
  return n && x3d::nodes::X3DInterfaceRegistry::nodeImplements(
                  n.get(), x3d::nodes::InterfaceId::X3DViewpointNode);
}
} // namespace detail_loadsensor

// Per-child resolution status the system tracks across ticks.
enum class ChildStatus { NotStarted, Loading, Ready, Failed };

// A headed embedder's per-child ruling. `watch=false` drops the child from the
// watch set entirely; `vacuousReady=true` treats it as instantly loaded without
// any resolver call (e.g. an Anchor whose target is an in-scene DEF). `kind`
// selects the AssetResolver intent branch.
struct ChildLoadPlan {
  bool watch = true;
  bool vacuousReady = false;
  extract::AssetKind kind = extract::AssetKind::Inline;
};
using ChildLoadPolicy = std::function<ChildLoadPlan(X3DNode *child, const Scene &)>;

// Annex I.3.3 separates source loading from readiness for shader activity.
struct ShaderLoadReport {
  ChildStatus source;
  bool compiled;
  std::uint64_t refreshGeneration;
};

class LoadSensorSystem : public System {
public:
  explicit LoadSensorSystem(extract::AssetResolver resolver = nullptr,
                            extract::AssetResolverWithBase resolverWithBase = {},
                            std::string baseUrl = {})
      : resolver_(resolver ? std::move(resolver)
                           : extract::makeNullAssetResolver()),
        resolverWithBase_(std::move(resolverWithBase)), baseUrl_(std::move(baseUrl)) {}

  void setScene(const Scene *s) { scene_ = s; }
  void setChildLoadPolicy(ChildLoadPolicy p) { policy_ = std::move(p); }
  void setShaderLoadProbe(std::function<std::optional<ShaderLoadReport>(const X3DNode *)> probe) {
    shaderLoadProbe_ = std::move(probe);
  }
  void setSensorHook(std::function<void(X3DNode *, bool, double)> h) {
    sensorHook_ = std::move(h);
  }
  void setChildStateHook(std::function<void(X3DNode *, X3DNode *, ChildStatus)> h) {
    childHook_ = std::move(h);
  }

  void attach(X3DNode *node, X3DExecutionContext &) override {
    if (!hasNodeKind(node, kKindLoadSensor)) return;
    if (auto *ls = dynamic_cast<x3d::nodes::LoadSensor *>(node))
      state_.try_emplace(ls);
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (auto *ls = dynamic_cast<x3d::nodes::LoadSensor *>(node)) state_.erase(ls);
    for (auto &[_, sensor] : state_) sensor.children.erase(node);
  }

  // `inline` at the declaration point keeps update() from becoming the class's
  // Itanium-ABI key function — otherwise the vtable (and its node-lib typeinfo /
  // nodeImplements references) would be emitted in every TU that merely includes
  // this header, breaking the headers-only x3d_cpp_all_headers link.
  inline void update(double now, X3DExecutionContext &ctx) override;
  inline void endTick(double now, X3DExecutionContext &ctx) override;

private:
  inline void evaluate(double now, X3DExecutionContext &ctx, bool afterShaderStaging);

  struct ChildState {
    ChildStatus status = ChildStatus::NotStarted;
    std::size_t candidate = 0;       // next MFString index to try
    MFString lastUrl;
    bool lastLoad = true;
    std::weak_ptr<Scene> content;
    bool preseeded = false;          // parse-time expanded Inline (already Ready)
    std::uint64_t shaderRefreshGeneration = 0;
  };
  struct SensorState {
    std::unordered_map<X3DNode *, ChildState> children;
    bool active = false;
    bool terminal = false;           // burst emitted; idle until a watched-child reset
    bool everEvaluated = false;      // R7 first-evaluation
    double activatedAt = 0.0;
    float lastProgress = -1.0f;
    std::uint64_t lastGen = 0;       // tick this sensor was last processed
    std::optional<double> shaderPendingSince;
  };

  template <typename T>
  void emit(X3DExecutionContext &ctx, X3DNode *n, const char *field, T v) {
    ctx.postPhysicalEvent(n, field, std::any(v));
  }

  // Transition a child's status, firing the childHook on change only.
  void setChildStatus(ChildState &cs, X3DNode *child,
                      x3d::nodes::LoadSensor *sensor, ChildStatus s) {
    if (cs.status == s)
      return;
    cs.status = s;
    if (childHook_)
      childHook_(sensor, child, s);
  }

  extract::AssetResolver resolver_;
  extract::AssetResolverWithBase resolverWithBase_;
  std::string baseUrl_;
  const Scene *scene_ = nullptr;
  ChildLoadPolicy policy_;
  std::function<std::optional<ShaderLoadReport>(const X3DNode *)> shaderLoadProbe_;
  std::function<void(X3DNode *, bool, double)> sensorHook_;
  std::function<void(X3DNode *, X3DNode *, ChildStatus)> childHook_;
  OrderedNodeMap<x3d::nodes::LoadSensor, SensorState> state_;
  std::unordered_set<std::string> readyMemo_; // ADR-0045: memo Ready only.
};

// Per-tick algorithm (design §2/§3): refresh the watch set, poll each still-
// loading child through the resolver (≤1 call per child per tick), aggregate,
// and emit the isActive/isLoaded/loadTime/progress edges. Per-sensor state lives
// in state_; the node stays pure data.
inline void LoadSensorSystem::update(double now, X3DExecutionContext &ctx) {
  evaluate(now, ctx, false);
}

inline void LoadSensorSystem::endTick(double now, X3DExecutionContext &ctx) {
  if (shaderLoadProbe_) evaluate(now, ctx, true);
}

inline void LoadSensorSystem::evaluate(double now, X3DExecutionContext &ctx, bool afterShaderStaging) {
  // tick() re-invokes update() in a settle loop until the cascade quiesces, so
  // the per-tick work (resolver polls, state transitions, bursts) must run at
  // most once per tick. Gate on tickGeneration(); re-invocations within the same
  // tick emit nothing new, quiescing the loop (TimeSensorSystem idempotency
  // pattern — it recomputes from `now`; we cannot, since the resolver has side
  // effects and Failed advances a candidate).
  const std::uint64_t gen = ctx.tickGeneration();
  for (auto &entry : state_) {
    x3d::nodes::LoadSensor *ls = entry.first;
    SensorState &st = entry.second;
    if (st.lastGen == gen)
      continue;
    // A routed URL edit can arrive in a later cascade turn of this tick.
    // Sample shader watchers after staging has consumed those edits.
    const bool watchesShader = shaderLoadProbe_ && std::ranges::any_of(ls->getChildren(), [&](const auto &node) {
      return node && shaderLoadProbe_(node.get()).has_value();
    });
    if (watchesShader != afterShaderStaging) continue;
    st.lastGen = gen;

    // 1. enabled gate: a disabled sensor deactivates and resets so a later
    //    re-enable starts a fresh monitoring cycle (design §3 last row).
    if (!ls->getEnabled()) {
      if (st.active) {
        emit(ctx, ls, "isActive", SFBool{false});
        if (sensorHook_)
          sensorHook_(ls, false, now);
      }
      st = SensorState{};
      st.lastGen = gen; // keep the gate closed for this tick's re-invocations
      continue;
    }

    bool restartTimeout = false;

    // 2. Refresh the watch set from children (unique by pointer — R5 USE dedup),
    //    seeding new entries and diffing url/load for watched-child resets.
    std::vector<X3DNode *> watched;
    std::unordered_set<X3DNode *> present;
    std::unordered_map<const X3DNode *, ShaderLoadReport> shaderLoads;
    // Owning handles for Scene::nodeBaseUrls lookups (keyed by ownership).
    std::unordered_map<X3DNode *, std::shared_ptr<X3DNode>> owners;
    for (const auto &childAny : ls->getChildren()) {
      X3DNode *c = childAny.get();
      if (!c || present.count(c))
        continue;
      if (resolverWithBase_ && scene_) owners.emplace(c, childAny);

      std::shared_ptr<Scene> content;
      if (scene_) {
        const auto it = scene_->expandedInlineScenes.find(c);
        if (it != scene_->expandedInlineScenes.end()) content = it->second;
      }
      const bool pre = content || (scene_ && scene_->expandedInlines.contains(c));
      ChildLoadPlan plan;
      if (!pre) {
        if (!x3d::nodes::X3DInterfaceRegistry::nodeImplements(
                c, x3d::nodes::InterfaceId::X3DUrlObject))
          continue; // non-X3DUrlObject children are ignored per spec.
        if (policy_ && scene_)
          plan = policy_(c, *scene_);
        if (!plan.watch)
          continue;
      }

      present.insert(c);
      watched.push_back(c);

      auto [it, inserted] = st.children.try_emplace(c, ChildState{});
      ChildState &cs = it->second;
      if (shaderLoadProbe_) {
        if (const auto shader = shaderLoadProbe_(c)) {
          shaderLoads.emplace(c, *shader);
          if (!inserted && cs.shaderRefreshGeneration != shader->refreshGeneration) {
            st.terminal = false;
            restartTimeout = true;
            setChildStatus(cs, c, ls, ChildStatus::NotStarted);
          }
          cs.shaderRefreshGeneration = shader->refreshGeneration;
        }
      }
      auto *uo = dynamic_cast<x3d::nodes::X3DUrlObject *>(c);
      const bool anchor = dynamic_cast<const x3d::nodes::Anchor *>(c) != nullptr;
      // A stable Inline can acquire, replace or release its child scene.
      if (inserted || pre != cs.preseeded || content != cs.content.lock()) {
        cs = ChildState{};
        cs.content = content;
        cs.preseeded = pre;
        const auto nested = pre ? detail_loadsensor::nestedInlineState(*c, scene_)
                                : detail_loadsensor::NestedLoad::Loaded;
        if (nested == detail_loadsensor::NestedLoad::Failed)
          setChildStatus(cs, c, ls, ChildStatus::Failed); // nested failed
        else if (nested == detail_loadsensor::NestedLoad::Pending)
          setChildStatus(cs, c, ls, ChildStatus::Loading); // nested content still on its way
        else if (pre || plan.vacuousReady)
          setChildStatus(cs, c, ls, ChildStatus::Ready);
        if (!pre && uo) {
          cs.lastUrl = uo->getUrl();
          cs.lastLoad = anchor ? true : uo->getLoad();
        }
        // A newly watched child that still needs loading reopens a terminal
        // sensor (membership growth is a watched-child reset) and restarts the window.
        // An unloaded Inline (load FALSE) loads nothing (§9.4.2), so
        // it reopens nothing.
        const bool idle = !pre && uo && !anchor && !uo->getLoad();
        if (cs.status != ChildStatus::Ready && !idle) {
          st.terminal = false;
          restartTimeout = true;
        } else if (pre && st.everEvaluated) {
          // §9.4.3: a new child scene restarts monitoring of the same Inline.
          st.terminal = false;
          restartTimeout = true;
        }
      } else if (!pre && uo) {
        // poll-and-diff on the inputOutput url/load fields.
        MFString curUrl = uo->getUrl();
        const bool curLoad = anchor ? true : uo->getLoad();
        // §9.4.2: a url set while load is FALSE loads nothing, and load going
        // FALSE unloads; neither begins a load, so neither reopens the sensor.
        if (curUrl != cs.lastUrl) {
          cs.candidate = 0;
          cs.lastUrl = curUrl;
          if (curLoad) {
            setChildStatus(cs, c, ls, ChildStatus::Loading);
            restartTimeout = true;
            st.terminal = false;
          } else {
            setChildStatus(cs, c, ls, ChildStatus::NotStarted);
          }
        }
        if (curLoad != cs.lastLoad) {
          setChildStatus(cs, c, ls, ChildStatus::NotStarted);
          cs.candidate = 0;
          cs.lastLoad = curLoad;
          if (curLoad) st.terminal = false;
        }
        if (plan.vacuousReady)
          setChildStatus(cs, c, ls, ChildStatus::Ready);
      }
    }

    // Membership diff: drop state for children that left the watch set.
    for (auto it = st.children.begin(); it != st.children.end();) {
      if (!present.count(it->first))
        it = st.children.erase(it);
      else
        ++it;
    }

    // 3. Terminal sensors idle until a watched-child reset above clears the flag.
    if (st.terminal) {
      st.everEvaluated = true;
      continue;
    }

    // 4. Poll each still-loading child: at most one resolver call per child.
    for (X3DNode *c : watched) {
      ChildState &cs = st.children[c];
      if (cs.preseeded && cs.status == ChildStatus::Loading) {
        switch (detail_loadsensor::nestedInlineState(*c, scene_)) {
        case detail_loadsensor::NestedLoad::Loaded:
          setChildStatus(cs, c, ls, ChildStatus::Ready);
          break;
        case detail_loadsensor::NestedLoad::Failed:
          setChildStatus(cs, c, ls, ChildStatus::Failed);
          break;
        case detail_loadsensor::NestedLoad::Pending: break;
        }
      }
      if (cs.preseeded || cs.status == ChildStatus::Ready ||
          cs.status == ChildStatus::Failed)
        continue;
      auto *uo = dynamic_cast<x3d::nodes::X3DUrlObject *>(c);
      const bool anchor = dynamic_cast<const x3d::nodes::Anchor *>(c) != nullptr;
      const bool load = uo && !anchor ? static_cast<bool>(uo->getLoad()) : true;
      if (!load) {
        setChildStatus(cs, c, ls, ChildStatus::NotStarted); // load=`FALSE` holds the child idle
        continue;
      }
      if (const auto shader = shaderLoads.find(c); shader != shaderLoads.end()) {
        setChildStatus(cs, c, ls, shader->second.source);
        continue;
      }
      MFString urls = uo ? uo->getUrl() : MFString{};
      if (urls.empty()) {
        setChildStatus(cs, c, ls, ChildStatus::Ready); // R3: empty url is vacuous
        continue;
      }
      setChildStatus(cs, c, ls, ChildStatus::Loading);
      const extract::AssetKind kind = detail_loadsensor::kindForNode(c);
      std::string base = baseUrl_;
      if (resolverWithBase_ && scene_) {
        // O(log n) ownership lookup, not a scan of every recorded node.
        auto owner = owners.find(c);
        if (owner != owners.end()) {
          auto origin = scene_->nodeBaseUrls.find(std::weak_ptr<X3DNode>(owner->second));
          if (origin != scene_->nodeBaseUrls.end()) base = origin->second;
        }
      }
      bool called = false;
      while (cs.candidate < urls.size()) {
        const std::string &u = urls[cs.candidate];
        if (anchor && !u.empty() && u[0] == '#') {
          if (scene_ && detail_loadsensor::isViewpointDef(*scene_, u.substr(1))) {
            // §9.4.3: a same-scene Anchor target loads when bound.
            if (ctx.boundViewpoint() == scene_->resolve(u.substr(1)).get())
              setChildStatus(cs, c, ls, ChildStatus::Ready);
            else
              setChildStatus(cs, c, ls, ChildStatus::NotStarted);
            break;
          }
        }
        const std::string key = resolverWithBase_
            ? std::to_string(static_cast<int>(kind)) + ":" +
                  std::to_string(base.size()) + ":" + base + u : u;
        if (detail_loadsensor::isEmbeddedScheme(u) || readyMemo_.count(key)) {
          setChildStatus(cs, c, ls, ChildStatus::Ready);
          break;
        }
        if (called)
          break; // ≤1 resolver call/tick: remaining candidates wait for next tick
        const extract::AssetResult r = resolverWithBase_
            ? resolverWithBase_(u, kind, base) : resolver_(u, kind);
        called = true;
        if (r.ready()) {
          readyMemo_.insert(key);
          setChildStatus(cs, c, ls, ChildStatus::Ready);
          break;
        }
        if (r.pending()) {
          setChildStatus(cs, c, ls, ChildStatus::Loading);
          break;
        }
        ++cs.candidate; // Failed: advance to the next candidate.
      }
      if (cs.candidate >= urls.size() && cs.status != ChildStatus::Ready)
        setChildStatus(cs, c, ls, ChildStatus::Failed); // all candidates failed
    }

    // 5. A child (re)entering Loading restarts the timeout window.
    if (restartTimeout)
      st.activatedAt = now;

    bool activityAllowed = true;
    for (const auto &[_, shader] : shaderLoads)
      activityAllowed &= shader.compiled;

    // 6. Aggregate over the unique watch set and emit the transition edges.
    const std::size_t total = watched.size();
    std::size_t readyCount = 0, failedCount = 0, loadingCount = 0;
    for (X3DNode *c : watched) {
      switch (st.children[c].status) {
      case ChildStatus::Ready:
        ++readyCount;
        break;
      case ChildStatus::Failed:
        ++failedCount;
        break;
      case ChildStatus::Loading:
        ++loadingCount;
        break;
      case ChildStatus::NotStarted:
        break;
      }
    }

    auto successBurst = [&]() {
      emit(ctx, ls, "isLoaded", SFBool{true});
      emit(ctx, ls, "loadTime", SFTime{now});
      emit(ctx, ls, "progress", SFFloat{1.0f});
      if (st.active) {
        emit(ctx, ls, "isActive", SFBool{false});
        if (sensorHook_)
          sensorHook_(ls, false, now);
      }
      st.active = false;
      st.terminal = true;
      st.lastProgress = 1.0f;
    };
    auto failureBurst = [&]() {
      emit(ctx, ls, "isLoaded", SFBool{false}); // loadTime is not sent on failure
      if (st.active) {
        emit(ctx, ls, "isActive", SFBool{false});
        if (sensorHook_)
          sensorHook_(ls, false, now);
      }
      st.active = false;
      st.terminal = true;
    };

    if (total == 0) {
      if (!st.everEvaluated)
        successBurst(); // R6: empty watch set is a vacuous first-eval success
    } else if (failedCount > 0) {
      if (activityAllowed && st.everEvaluated && !st.active) {
        // §9.4.3: a load that began and failed between two evaluations still
        // began, so isActive TRUE goes out now and the failure next time.
        st.active = true;
        if (!restartTimeout)
          st.activatedAt = now;
        emit(ctx, ls, "isActive", SFBool{true});
        if (sensorHook_)
          sensorHook_(ls, true, now);
      } else {
        failureBurst();
      }
    } else if (readyCount == total) {
      if (activityAllowed && (st.everEvaluated || !shaderLoads.empty()) && !st.active) {
        // §9.4.3: a load that began and finished between two evaluations still
        // begins and ends. isActive TRUE goes out now, the completion events
        // at the next evaluation, so isActive carries one event per timestamp.
        st.active = true;
        if (!restartTimeout)
          st.activatedAt = now;
        emit(ctx, ls, "isActive", SFBool{true});
        if (sensorHook_)
          sensorHook_(ls, true, now);
      } else {
        successBurst();
      }
    } else if (loadingCount > 0 && activityAllowed) {
      const float progress =
          static_cast<float>(readyCount) / static_cast<float>(total);
      if (!st.active) {
        st.active = true;
        if (!restartTimeout)
          st.activatedAt = now;
        emit(ctx, ls, "isActive", SFBool{true});
        emit(ctx, ls, "progress", SFFloat{progress});
        st.lastProgress = progress;
        if (sensorHook_)
          sensorHook_(ls, true, now);
      } else if (progress != st.lastProgress) {
        emit(ctx, ls, "progress", SFFloat{progress});
        st.lastProgress = progress;
      }
    }
    // else: nothing loading, none failed, not all ready (e.g. load=`FALSE`
    // children) — the sensor idles until a child begins loading.

    // 7. timeOut deadline: measured from activation, re-read live, 0 = forever.
    if (!activityAllowed && loadingCount > 0 && !st.terminal) {
      if (restartTimeout || !st.shaderPendingSince) st.shaderPendingSince = now;
    } else {
      st.shaderPendingSince.reset();
    }
    const auto start = st.active ? std::optional<double>(st.activatedAt) : st.shaderPendingSince;
    if (start && ls->getTimeOut() > 0 && now - *start > ls->getTimeOut())
      failureBurst();

    // 8.
    st.everEvaluated = true;
  }
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_LOAD_SENSOR_SYSTEM_HPP
