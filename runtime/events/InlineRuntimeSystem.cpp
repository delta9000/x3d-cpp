#include "InlineRuntimeSystem.hpp"

#include "CoreTypes.hpp"
#include "DynamicFieldStore.hpp"
#include "GeoNodes.hpp"
#include "NodeKind.hpp"
#include "OrderedNodeMap.hpp"
#include "RecursionLimits.hpp"
#include "UrlRefreshSystem.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/InlineGeometry.hpp"

#include <algorithm>
#include <any>
#include <iterator>
#include <optional>
#include <set>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace x3d::runtime {
namespace {

// InlineGeometry.smooth is inputOutput (§9.4.3): a changed value reloads the
// geometry so applyInlineGeometryFields sets its normals again.
bool smoothOf(const X3DNode &n) {
  const auto *ig = dynamic_cast<const x3d::nodes::InlineGeometry *>(&n);
  return ig ? static_cast<bool>(ig->getSmooth()) : true;
}

} // namespace

namespace detail {
// Substitution leaves the original InlineGeometry outside the live graph.
// Visit each original at the position of its mounted geometry.
void forEachInlineGeometry(const Scene &scene,
                           const std::function<void(X3DNode *, const SFNode &)> &visit) {
  if (scene.expandedInlines.empty()) return;
  forEachNode(scene, [&](X3DNode *geometry) {
    if (auto it = scene.expandedInlines.find(geometry); it != scene.expandedInlines.end())
      visit(geometry, it->second);
  });
}
} // namespace detail

struct InlineRuntimeSystem::Tile {
  std::shared_ptr<Scene> scene;
  std::shared_ptr<X3DNode> group;
  std::optional<Scene::InlineFallbackCursor> fallback;
  std::set<std::pair<std::string, std::string>> reportedRejections;
  std::uint64_t lastAttempt = 0;
  bool everAttached = false;
};

struct InlineRuntimeSystem::GeoLodState {
  std::string baseUrl;
  // Authored rootNode content has no child Scene to retain its field entries.
  // Keep only that subgraph's entries while a URL tile is displayed.
  DynamicFieldStore authoredRootFields;
  Tile root;
  Tile children[4];
  int displayed = -1;
};

struct InlineRuntimeSystem::Loaded {
  SFNode original;
  SFNode geometry; // selected node in a substituted InlineGeometry slot
  std::vector<X3DNode *> parents; // placements of the substituted geometry
  MFString url;
  std::uint64_t generation = 0; // UrlRefreshSystem::generation at load
  bool smooth = true;           // InlineGeometry.smooth at load (§9.4.3)
  std::uint64_t urlWrites = 0;  // urlWrites() at load
};

struct InlineRuntimeSystem::State {
  BridgeResult lateRoutes;
  std::vector<X3DNode *> inlines;
  std::unordered_set<X3DNode *> seen;
  std::unordered_map<X3DNode *, MFString> attempted;
  std::unordered_map<X3DNode *, std::uint64_t> urlWrites; // url events received
  std::uint64_t lastPoll = ~std::uint64_t{0}; // tick of the last pending poll
  OrderedNodeMap<X3DNode, Loaded> loaded;
  OrderedNodeMap<X3DNode, GeoLodState> geoLods;
};

// Keep the selected geometry and every slot that must be restored on unload.
// The target may occur more than once under the same parent through USE.
struct InlineRuntimeSystem::GeometryPlacement {
  SFNode node;
  std::vector<X3DNode *> parents;
};

InlineRuntimeSystem::InlineRuntimeSystem(Scene &scene, InlineResolver resolver, std::string baseUrl)
    : scene_(scene), resolver_(std::move(resolver)), baseUrl_(std::move(baseUrl)),
      state_(std::make_unique<State>()) {
  if (!scene_.expandedInlineScenes.empty())
    detail::forEachNode(scene_, [&](X3DNode *node) {
      auto it = scene_.expandedInlineScenes.find(node);
      if (it != scene_.expandedInlineScenes.end() && !inline_detail::isInlineGeometry(node))
        state_->loaded[node] = {it->first, {}, {}, inline_detail::readUrl(*node), 0, true, 0};
    });
  detail::forEachInlineGeometry(scene_, [&](X3DNode *geometry, const SFNode &original) {
    auto [node, parents] = geometryPlacement(geometry);
    if (node && original)
      state_->loaded[original.get()] = {original, node, std::move(parents),
                                        inline_detail::readUrl(*original), 0, smoothOf(*original), 0};
  });
}

InlineRuntimeSystem::~InlineRuntimeSystem() { retireCallbacksBeforeDestruction(); }

void InlineRuntimeSystem::visitTiles(const std::function<void(X3DNode *, Scene &)> &visit) const {
  const auto emit = [&](const auto &tile) {
    if (tile.group && tile.scene) visit(tile.group.get(), *tile.scene);
  };
  for (const auto &[node, state] : state_->geoLods) {
    if (state.displayed == 0) emit(state.root);
    else if (state.displayed == 1)
      for (const auto &tile : state.children) emit(tile);
  }
}

void InlineRuntimeSystem::attach(X3DNode *node, X3DExecutionContext &ctx) {
  const auto kind = nodeKind(node);
  if (!(kind & (kKindInline | kKindGeoLOD)) || ctx.isStaticDescendant(node)) return;
  if ((kind & kKindInline) && state_->seen.insert(node).second) {
    state_->inlines.push_back(node);
    const auto mounted = scene_.expandedInlineScenes.find(node);
    if (mounted != scene_.expandedInlineScenes.end() && !inline_detail::isInlineGeometry(node))
      state_->loaded.try_emplace(node, Loaded{mounted->first, {}, {}, inline_detail::readUrl(*node),
                                              0, true, urlWrites(node)});
    // §9.4.2: a url set while loaded replaces the content, even when the
    // value is the one already loaded, so count every write.
    ctx.addNodeFieldWriteListener(
        node, ctx.guardCallback(*this, [this, node](const FieldAddress &a) {
          if (a.field == "url") ++state_->urlWrites[node];
        }));
  }
  if (auto *lod = dynamic_cast<x3d::nodes::GeoLOD *>(node);
      lod && (!lod->getRootUrl().empty() || !lod->getChild1Url().empty() ||
              !lod->getChild2Url().empty() || !lod->getChild3Url().empty() ||
              !lod->getChild4Url().empty()))
    if (auto [state, inserted] = state_->geoLods.try_emplace(lod); inserted) {
      state->second.baseUrl = baseUrl_;
      for (const auto &[owner, base] : scene_.nodeBaseUrls) {
        if (owner.lock().get() != lod) continue;
        state->second.baseUrl = base;
        break;
      }
    }
}

void InlineRuntimeSystem::detach(X3DNode *node, X3DExecutionContext &) {
  state_->geoLods.erase(node);
  if (!state_->seen.erase(node)) return;
  std::erase(state_->inlines, node);
  state_->attempted.erase(node);
  state_->urlWrites.erase(node);
  scene_.pendingInlines.erase(node);
  scene_.pendingInlineFallbacks.erase(node);
}

// expandInlines normally discovers sites by walking every placement. With
// one known top-level site, project just its source declarations and pending
// cursor. The resolver still sees the complete, unmodified host document.
void InlineRuntimeSystem::expandSite(const SFNode &node, const auto &expanded) {
  Scene site;
  site.rootNodes.push_back(node);
  site.sourceProfile = scene_.sourceProfile;
  site.sourceVersion = scene_.sourceVersion;
  site.sourceComponents = scene_.sourceComponents;
  site.authorFields = scene_.authorFields;
  site.pendingInlineFallbacks.insert(scene_.pendingInlineFallbacks.extract(node.get()));
  auto origin = scene_.nodeBaseUrls.find(node);
  auto retained = scene_.deferredInlineResolvers.find(node);
  expandInlines(site, retained == scene_.deferredInlineResolvers.end() ? resolver_ : retained->second,
                origin == scene_.nodeBaseUrls.end() ? baseUrl_ : origin->second,
                scene_.pendingInlineWarnings, expanded,
                [&](const X3DNode *candidate) { return candidate == node.get(); });

  scene_.pendingInlines.erase(node.get());
  scene_.pendingInlines.merge(site.pendingInlines);
  scene_.pendingInlineFallbacks.merge(site.pendingInlineFallbacks);
  scene_.nodeBaseUrls.merge(site.nodeBaseUrls);
  scene_.deferredInlineResolvers.merge(site.deferredInlineResolvers);
  scene_.expandedInlineScenes.merge(site.expandedInlineScenes);
  for (auto &[group, original] : site.expandedInlines)
    scene_.expandedInlines[group] = std::move(original);
  auto append = [](auto &to, auto &from) {
    to.insert(to.end(), std::make_move_iterator(from.begin()), std::make_move_iterator(from.end()));
  };
  append(scene_.resolvedInlineRoutes, site.resolvedInlineRoutes);
  append(scene_.deferredProtoRoutes, site.deferredProtoRoutes);
  append(scene_.protoPeerNodes, site.protoPeerNodes);
  append(scene_.protoPeerPlacements, site.protoPeerPlacements);
}

void InlineRuntimeSystem::update(double, X3DExecutionContext &ctx) {
  std::vector<X3DNode *> lods;
  lods.reserve(state_->geoLods.size());
  for (const auto &[node, _] : state_->geoLods) lods.push_back(node);
  for (auto *node : lods)
    if (auto it = state_->geoLods.find(node); it != state_->geoLods.end())
      updateGeoLod(node, it->second, ctx);
  // A parent unload can remove nested Inlines during this pass.
  const auto *refresh = ctx.findSystem<UrlRefreshSystem>();
  const auto generation = [refresh](const X3DNode *n) -> std::uint64_t {
    return refresh ? refresh->generation(n) : 0;
  };
  for (X3DNode *n : std::vector<X3DNode *>(state_->inlines)) {
    if (!state_->seen.count(n)) continue;
    auto it = state_->loaded.find(n);
    if (it != state_->loaded.end() &&
        (!inline_detail::readLoad(*n) || it->second.url != inline_detail::readUrl(*n) ||
         it->second.urlWrites != urlWrites(n) || it->second.generation != generation(n) ||
         it->second.smooth != smoothOf(*n)))
      unload(n, ctx);
  }

  // Inlines to (re)load this pass: new or changed urls, and, once per tick,
  // those whose content was pending.
  const bool poll = ctx.tickGeneration() != state_->lastPoll;
  state_->lastPoll = ctx.tickGeneration();
  std::unordered_set<const X3DNode *> due;
  for (X3DNode *n : state_->inlines) {
    if (state_->loaded.contains(n)) continue;
    if (!inline_detail::readLoad(*n)) {
      state_->attempted.erase(n);
      scene_.pendingInlines.erase(n);
      scene_.pendingInlineFallbacks.erase(n);
      continue;
    }
    const auto url = inline_detail::readUrl(*n);
    if (auto it = state_->attempted.find(n); it != state_->attempted.end() && it->second == url &&
        !(poll && scene_.pendingInlines.count(n)))
      continue;
    state_->attempted[n] = url;
    due.insert(n);
  }
  if (due.empty()) return;

  std::vector<X3DExecutionContext::InlineMount> expansions;
  const std::size_t oldRoutes = scene_.resolvedInlineRoutes.size();
  const std::size_t oldPeers = scene_.protoPeerNodes.size();
  std::vector<bool> routeBound;
  routeBound.reserve(scene_.routes.size());
  for (const Route &r : scene_.routes)
    routeBound.push_back(!r.from.expired() && !r.to.expired());

  const auto expanded = [&](X3DNode *parent, const SFNode &node) {
    expansions.push_back({parent, node});
  };
  const auto single = due.size() == 1 ? ctx.sceneNodeRef(*due.begin()) : nullptr;
  if (single && ctx.canEditInlineTree(scene_) && ctx.inlineDepth(single.get()) &&
      !scene_.expandedInlineScenes.contains(single))
    expandSite(single, expanded);
  else
    expandInlines(scene_, resolver_, baseUrl_, scene_.pendingInlineWarnings, expanded,
                  [&](const X3DNode *n) { return due.count(n) > 0; });
  if (expansions.empty()) return;

  wireInlineImports(scene_);
  scene_.resolveRoutes();
  const auto order = ctx.refreshInlineMounts(scene_, expansions);
  if (expansions.size() == 1 && !expansions.front().geometryParent) {
    const auto *site = expansions.front().node.get();
    const auto revision = ctx.sceneTopologyRevision();
    auto &edit = ctx.placementEdit_;
    // A URL replacement unloads and mounts the same site in one tick.
    if (edit.after == revision - 1 && edit.generation == ctx.tickGeneration() &&
        edit.parent == site && !edit.retired.empty())
      edit.after = revision;
    else
      edit = {revision - 1, revision, site, {}, {}, ctx.tickGeneration()};
  }
  X3DExecutionContext::AttachmentLists lists;
  std::size_t next = 0;
  for (const auto &[geometryParent, mounted, end] : expansions) {
    if (!geometryParent) {
      auto *node = mounted.get();
      state_->loaded[node] = {mounted, {}, {}, inline_detail::readUrl(*node), generation(node),
                              true, urlWrites(node)};
      if (!order.empty()) {
        while (next < end) ctx.attachOwnedNode(order[next++], &lists);
      } else {
        for (const auto &root : scene_.expandedInlineScenes.at(mounted)->rootNodes)
          ctx.attachNewSubtree(root.get());
      }
      continue;
    }
    auto original = scene_.expandedInlines.at(mounted.get());
    Loaded &entry = state_->loaded[original.get()];
    if (entry.geometry != mounted) {
      entry = {original, mounted, {}, inline_detail::readUrl(*original),
               generation(original.get()), smoothOf(*original), urlWrites(original.get())};
      ctx.attachNewSubtree(mounted.get());
    }
    entry.parents.push_back(geometryParent);
  }
  detail::forEachInlineGeometry(scene_, [&](X3DNode *geometry, const SFNode &original) {
    if (!original || state_->seen.count(original.get())) return;
    auto [node, parents] = geometryPlacement(geometry);
    if (node) {
      state_->loaded[original.get()] = {original, node, std::move(parents),
                                        inline_detail::readUrl(*original), generation(original.get()),
                                        smoothOf(*original), urlWrites(original.get())};
      attach(original.get(), ctx);
    }
  });
  for (std::size_t i = oldPeers; i < scene_.protoPeerNodes.size(); ++i)
    ctx.attachNewSubtree(scene_.protoPeerNodes[i].get());
  for (std::size_t i = oldRoutes; i < scene_.resolvedInlineRoutes.size(); ++i) {
    const auto &r = scene_.resolvedInlineRoutes[i];
    if (r.from && r.to) ctx.addRoute({r.from.get(), r.fromField}, {r.to.get(), r.toField});
  }
  // Scene ROUTEs this load bound (IMPORTed endpoints) get buildRoutes'
  // checks and PROTO interface resolution. Save rejections for takeLateRoutes().
  std::vector<std::size_t> bound;
  for (std::size_t i = 0; i < scene_.routes.size(); ++i) {
    if (i < routeBound.size() && routeBound[i]) continue;
    const Route &r = scene_.routes[i];
    if (!r.from.expired() && !r.to.expired()) bound.push_back(i);
  }
  if (!bound.empty()) detail::bridgeSceneRoutes(scene_, ctx, bound, state_->lateRoutes);
}

BridgeResult InlineRuntimeSystem::takeLateRoutes() { return std::exchange(state_->lateRoutes, {}); }

void InlineRuntimeSystem::loadTile(Tile &state, const MFString &urls, const char *field,
                                   const x3d::nodes::GeoLOD &lod, const Scene &source,
                                   const std::string &base, std::uint64_t generation) {
  if (urls.empty() || state.group || state.lastAttempt == generation) return;
  state.lastAttempt = generation;
  auto inl = std::make_shared<x3d::nodes::Inline>();
  inl->setUrl(urls);
  inl->setDEF(lod.getDEF());
  Scene tile;
  tile.sourceProfile = source.sourceProfile;
  tile.sourceVersion = source.sourceVersion;
  tile.sourceComponents = source.sourceComponents;
  tile.rootNodes.push_back(inl);
  if (state.fallback)
    tile.pendingInlineFallbacks.emplace(inl.get(), *state.fallback);
  extract::ResourceDiagnostic origin;
  origin.nodeType = "GeoLOD";
  origin.field = field;
  std::vector<InlineWarning> warnings;
  expandInlines(tile, resolver_, base, warnings, {}, {}, &origin);
  for (auto &warning : warnings) {
    const auto &resource = warning.resource;
    using Reason = extract::ResourceDiagnostic::Reason;
    if (resource.reason == Reason::InterfaceMismatch ||
        (resource.reason == Reason::CapabilityMismatch &&
         (resource.nodeType != "GeoLOD" ||
          state.reportedRejections.emplace(resource.url, warning.detail).second)))
      scene_.pendingInlineWarnings.push_back(std::move(warning));
  }
  auto cursor = tile.pendingInlineFallbacks.extract(inl.get());
  if (!cursor.empty()) state.fallback = std::move(cursor.mapped());
  else state.fallback.reset();
  auto child = tile.expandedInlineScenes.find(inl.get());
  if (child == tile.expandedInlineScenes.end()) return;
  state.scene = std::move(child->second);
  state.group = inline_detail::makeGroup(state.scene->rootNodes);
}

void InlineRuntimeSystem::retireTile(Tile &tile, X3DExecutionContext &ctx) {
  if (!tile.everAttached) { tile = {}; return; }
  std::unordered_set<const X3DNode *> nodes;
  auto collect = [&](X3DNode *n) { ctx.collectSubtreeNodes(n, nodes); };
  collect(tile.group.get());
  for (const auto &peer : tile.scene->protoPeerNodes) collect(peer.get());
  std::vector<X3DNode *> nested;
  for (const auto &[n, entry] : state_->loaded)
    if (nodes.contains(n) || std::any_of(entry.parents.begin(), entry.parents.end(),
                    [&](const X3DNode *p) { return p && nodes.count(p); }))
      nested.push_back(n);
  for (auto *n : nested) unload(n, ctx);
  nodes.clear();
  collect(tile.group.get());
  for (const auto &peer : tile.scene->protoPeerNodes) collect(peer.get());
  ctx.retireResourceNodes(nodes);
  scene_.resolvedInlineRoutes.erase(std::remove_if(scene_.resolvedInlineRoutes.begin(),
      scene_.resolvedInlineRoutes.end(), [&](const ResolvedProtoRoute &r) {
        return nodes.count(r.from.get()) || nodes.count(r.to.get());
      }), scene_.resolvedInlineRoutes.end());
  tile = {};
  std::erase_if(scene_.nodeBaseUrls, [](const auto &origin) { return origin.first.expired(); });
}

void InlineRuntimeSystem::showGeoLod(x3d::nodes::GeoLOD *lod, GeoLodState &state, int level,
                                     X3DExecutionContext &ctx) {
  if (state.displayed >= 0) {
    std::unordered_set<const X3DNode *> oldNodes;
    auto collect = [&](X3DNode *n) { ctx.collectSubtreeNodes(n, oldNodes); };
    for (const auto &n : lod->getChildren()) collect(n.get());
    auto collectPeers = [&](const Tile &tile) {
      if (tile.scene)
        for (const auto &peer : tile.scene->protoPeerNodes) collect(peer.get());
    };
    if (state.displayed == 0) collectPeers(state.root);
    else for (const auto &tile : state.children) collectPeers(tile);
    if (state.displayed == 0 && !lod->getRootNode().empty())
      state.authoredRootFields.importFrom(*scene_.authorFields, &oldNodes);
    ctx.retireResourceNodes(oldNodes);
    scene_.resolvedInlineRoutes.erase(std::remove_if(scene_.resolvedInlineRoutes.begin(),
        scene_.resolvedInlineRoutes.end(), [&](const ResolvedProtoRoute &r) {
          return oldNodes.count(r.from.get()) || oldNodes.count(r.to.get());
        }), scene_.resolvedInlineRoutes.end());
  }
  MFNode displayed;
  if (level == 0) {
    scene_.authorFields->importFrom(state.authoredRootFields);
    state.authoredRootFields.clear(); // the active Scene owns the entries again
    displayed = lod->getRootNode();
    if (displayed.empty() && state.root.group) displayed.push_back(state.root.group);
  } else {
    for (const Tile &tile : state.children)
      if (tile.group) displayed.push_back(tile.group);
  }
  lod->emitChildren(displayed);
  lod->emitLevel_changed(level);
  ctx.postPhysicalEvent(lod, "children", std::any(displayed));
  ctx.postPhysicalEvent(lod, "level_changed", std::any(static_cast<SFInt32>(level)));
  ctx.markActiveChildChanged(lod);
  auto addRoutes = [&](Tile &tile) {
    if (!tile.scene) return;
    scene_.expandedInlineScenes.insert(tile.scene->expandedInlineScenes.begin(),
                                       tile.scene->expandedInlineScenes.end());
    scene_.authorFields->importFrom(*tile.scene->authorFields);
    scene_.nodeBaseUrls.insert(tile.scene->nodeBaseUrls.begin(), tile.scene->nodeBaseUrls.end());
    const auto first = scene_.resolvedInlineRoutes.size();
    inline_detail::hoistChildRoutes(*tile.scene, scene_.resolvedInlineRoutes);
    for (std::size_t i = first; i < scene_.resolvedInlineRoutes.size(); ++i) {
      const auto &r = scene_.resolvedInlineRoutes[i];
      if (r.from && r.to)
        ctx.addRoute({r.from.get(), r.fromField}, {r.to.get(), r.toField});
    }
  };
  if (level == 0) addRoutes(state.root);
  else for (auto &tile : state.children) addRoutes(tile);
  ctx.refreshSceneTopology(scene_);
  ctx.markSceneTopologyChanged();
  for (const auto &node : displayed) {
    if (!node) continue;
    ctx.attachNewSubtree(node.get());
  }
  auto attachPeers = [&](const Tile &tile) {
    if (tile.scene)
      for (const auto &peer : tile.scene->protoPeerNodes)
        ctx.attachNewSubtree(peer.get());
  };
  if (level == 0) attachPeers(state.root);
  else for (const auto &tile : state.children) attachPeers(tile);
  if (level == 0) state.root.everAttached = static_cast<bool>(state.root.group);
  else for (auto &tile : state.children)
    if (tile.group) tile.everAttached = true;
  if (level == 0 && !lod->getRootNode().empty()) {
    std::unordered_set<const X3DNode *> active;
    auto collect = [&](X3DNode *n) { ctx.collectSubtreeNodes(n, active); };
    for (const auto &node : displayed) collect(node.get());
    for (const Route &r : scene_.routes) {
      auto from = r.from.lock(), to = r.to.lock();
      if (from && to && (active.count(from.get()) || active.count(to.get())))
        ctx.addRoute({from.get(), r.fromField}, {to.get(), r.toField});
    }
  }
  state.displayed = level;
}

void InlineRuntimeSystem::updateGeoLod(X3DNode *node, GeoLodState &state, X3DExecutionContext &ctx) {
  auto *lod = dynamic_cast<x3d::nodes::GeoLOD *>(node);
  if (!lod) return;
  SFVec3f center;
  if (!geo::toWorld(*lod, lod->getCenter(), center, ctx.geoProjection())) return;
  const SFVec3f eye = ctx.worldTransform(lod).inverse().transformPoint(ctx.cameraWorldPosition(ctx.layerOf(lod)));
  const bool near = vec3::length(vec3::sub(eye, center)) < lod->getRange();
  const int wasDisplayed = state.displayed;
  const auto author = ctx.sceneNodeRef(node);
  const auto &source = inline_detail::containingScene(scene_, author);
  const auto generation = ctx.tickGeneration();
  const bool rootPending = lod->getRootNode().empty() && !state.root.group;
  if (rootPending)
    loadTile(state.root, lod->getRootUrl(), "rootUrl", *lod, source, state.baseUrl, generation);
  bool childrenReady = false;
  if (near) {
    const MFString urls[4] = {lod->getChild1Url(), lod->getChild2Url(),
                              lod->getChild3Url(), lod->getChild4Url()};
    constexpr const char *fields[] = {"child1Url", "child2Url", "child3Url", "child4Url"};
    bool ready = true;
    bool requested = false;
    for (int i = 0; i < 4; ++i) {
      if (urls[i].empty()) continue;
      requested = true;
      loadTile(state.children[i], urls[i], fields[i], *lod, source, state.baseUrl, generation);
      ready &= static_cast<bool>(state.children[i].group);
    }
    childrenReady = requested && ready;
  } else {
    if (state.displayed == 1 &&
        (!lod->getRootNode().empty() || state.root.group))
      showGeoLod(lod, state, 0, ctx);
    if (state.displayed != 1)
      for (auto &tile : state.children) retireTile(tile, ctx);
  }
  if (state.displayed < 0)
    showGeoLod(lod, state, childrenReady ? 1 : 0, ctx);
  else if (childrenReady && state.displayed != 1)
    showGeoLod(lod, state, 1, ctx);
  else if (rootPending && state.root.group && wasDisplayed == 0)
    showGeoLod(lod, state, 0, ctx);
}

std::uint64_t InlineRuntimeSystem::urlWrites(const X3DNode *n) const {
  auto it = state_->urlWrites.find(const_cast<X3DNode *>(n));
  return it == state_->urlWrites.end() ? 0 : it->second;
}

InlineRuntimeSystem::GeometryPlacement
InlineRuntimeSystem::geometryPlacement(const X3DNode *target) const {
  GeometryPlacement result;
  std::unordered_set<const X3DNode *> seen;
  std::vector<std::pair<X3DNode *, SFNode>> pending;
  for (const auto *roots : {&scene_.rootNodes, &scene_.protoPeerNodes})
    for (const auto &root : *roots) pending.emplace_back(nullptr, root);
  while (!pending.empty()) {
    auto [parent, node] = std::move(pending.back());
    pending.pop_back();
    if (!node) continue;
    if (node.get() == target) {
      result.node = node;
      result.parents.push_back(parent);
    } else if (seen.insert(node.get()).second) {
      forEachSceneChild(scene_.expandedInlineScenes, *node, [&](const FieldInfo &, const SFNode &child) {
        pending.emplace_back(node.get(), child);
      });
    }
  }
  return result;
}

void InlineRuntimeSystem::unload(X3DNode *inlineNode, X3DExecutionContext &ctx) {
  auto it = state_->loaded.find(inlineNode);
  if (it == state_->loaded.end()) return;
  Loaded old = it->second; // retain ownership throughout detach
  std::unordered_set<const X3DNode *> nodes;
  auto collect = [&](X3DNode *n) { ctx.collectSubtreeNodes(n, nodes); };
  // Include nonvisual PROTO peers and substituted InlineGeometry originals
  // when retiring nodes owned by this child scene.
  std::vector<std::shared_ptr<X3DNode>> scopeRoots;
  if (auto child = scene_.expandedInlineScenes.find(inlineNode);
      child != scene_.expandedInlineScenes.end()) {
    scopeRoots = child->second->protoPeerNodes;
    if (old.geometry) scopeRoots.push_back(old.geometry);
    else scopeRoots.insert(scopeRoots.end(), child->second->rootNodes.begin(),
                           child->second->rootNodes.end());
    for (const auto &[group, original] : child->second->expandedInlines)
      scopeRoots.push_back(original);
  }
  for (const auto &root : scopeRoots) collect(root.get());
  std::vector<X3DNode *> nested;
  for (const auto &[n, entry] : state_->loaded)
    if (n != inlineNode && (nodes.count(entry.geometry.get()) || nodes.count(n)))
      nested.push_back(n);
  for (X3DNode *n : nested) unload(n, ctx);
  // Nested unload can retire nodes or restore an InlineGeometry slot.
  // Collect the surviving nodes for final detach.
  if (!nested.empty()) {
    nodes.clear();
    for (const auto &root : scopeRoots) collect(root.get());
  }

  // Check nested sites before detach, including pending or empty Inlines
  // which have no Loaded entry of their own.
  const bool singleSite = !old.geometry && nodes.size() <= kMaxGraphWalkVisits &&
      std::none_of(nodes.begin(), nodes.end(),
                   [](const auto *node) { return hasNodeKind(node, kKindInline); });
  ctx.retireResourceNodes(nodes, inlineNode);
  auto touches = [&](const ResolvedProtoRoute &r) {
    return nodes.count(r.from.get()) || nodes.count(r.to.get());
  };
  scene_.resolvedInlineRoutes.erase(std::remove_if(scene_.resolvedInlineRoutes.begin(),
      scene_.resolvedInlineRoutes.end(), touches), scene_.resolvedInlineRoutes.end());
  scene_.deferredProtoRoutes.erase(std::remove_if(scene_.deferredProtoRoutes.begin(),
      scene_.deferredProtoRoutes.end(), [&](const DeferredProtoRoute &r) {
        auto owner = r.owner.lock();
        return !owner || nodes.count(owner.get());
      }), scene_.deferredProtoRoutes.end());
  scene_.resolvedProtoRoutes.erase(std::remove_if(scene_.resolvedProtoRoutes.begin(),
      scene_.resolvedProtoRoutes.end(), touches), scene_.resolvedProtoRoutes.end());
  scene_.protoPeerNodes.erase(std::remove_if(scene_.protoPeerNodes.begin(),
      scene_.protoPeerNodes.end(), [&](const auto &p) {
        return p.get() != old.geometry.get() && nodes.count(p.get());
      }),
      scene_.protoPeerNodes.end());
  std::erase_if(scene_.protoPeerPlacements, [&](const Scene::ProtoPeerPlacement &placement) {
    const auto primary = placement.primary.lock();
    const auto peer = placement.peer.lock();
    return !primary || !peer || nodes.contains(primary.get()) || nodes.contains(peer.get());
  });
  for (auto def = scene_.defs.begin(); def != scene_.defs.end();) {
    bool imported = false;
    for (const Import &imp : scene_.imports)
      if (!imp.aliasConflict && scene_.resolve(imp.inlineDEF).get() == inlineNode &&
          def->first == imp.alias()) imported = true;
    if (imported && nodes.count(def->second.get())) def = scene_.defs.erase(def);
    else ++def;
  }
  for (auto p = scene_.protoRedirects.begin(); p != scene_.protoRedirects.end();)
    if (nodes.count(p->first)) p = scene_.protoRedirects.erase(p); else ++p;
  // Weak-keyed per-node maps merged in from the child scope: drop its nodes
  // (and any already destroyed) so reload cycles do not grow them.
  const auto prune = [&](auto &map) {
    for (auto p = map.begin(); p != map.end();) {
      const auto node = p->first.lock();
      if (!node || nodes.count(node.get())) p = map.erase(p); else ++p;
    }
  };
  prune(scene_.nodeBaseUrls);
  prune(scene_.protoInitialValueProfiles);
  prune(scene_.deferredInlineResolvers);
  prune(scene_.unitFieldSources);
  for (auto p = scene_.expandedSources.begin(); p != scene_.expandedSources.end();)
    if (nodes.count(p->first)) p = scene_.expandedSources.erase(p); else ++p;
  for (const auto &[_, scope] : scene_.expandedInlineScenes)
    if (scope) scope->expandedInlineScenes.erase(old.original);
  scene_.expandedInlineScenes.erase(old.original);
  if (old.geometry) scene_.expandedInlines.erase(old.geometry.get());
  for (X3DNode *parent : old.parents) {
    if (parent) inline_detail::replaceInParent(*parent, old.geometry.get(), old.original);
    else for (auto *roots : {&scene_.rootNodes, &scene_.protoPeerNodes})
      for (auto &root : *roots)
        if (root.get() == old.geometry.get()) root = old.original;
  }
  state_->loaded.erase(inlineNode);
  state_->attempted.erase(inlineNode);
  scene_.resolveRoutes();
  ctx.removeInlineTree(scene_, old.original, nodes);
  // An exported node can still be used outside this placement. Only
  // advertise a local removal if the entire child left the graph.
  if (singleSite &&
      std::none_of(nodes.begin(), nodes.end(),
                   [&](auto *node) { return ctx.sceneNodes().contains(node); })) {
    const auto revision = ctx.sceneTopologyRevision();
    ctx.placementEdit_ = {revision - 1, revision, inlineNode, {},
                          {nodes.begin(), nodes.end()}, ctx.tickGeneration()};
  }
}

} // namespace x3d::runtime
