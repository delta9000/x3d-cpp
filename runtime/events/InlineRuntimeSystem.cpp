#include "InlineRuntimeSystem.hpp"

#include "GeoNodes.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
#include "UnitConversion.hpp"
#include "UrlRefreshSystem.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/InlineGeometry.hpp"

#include <algorithm>
#include <any>
#include <iterator>
#include <map>
#include <utility>

namespace x3d::runtime {
namespace {

// Bound the number of placement prefixes a scoped walk has to compare.
constexpr std::size_t kMaxScopedInlineSites = 128;

// InlineGeometry.smooth is inputOutput (§9.4.3): a changed value reloads the
// geometry so applyInlineGeometryFields sets its normals again.
bool smoothOf(const X3DNode &n) {
  const auto *ig = dynamic_cast<const x3d::nodes::InlineGeometry *>(&n);
  return ig ? static_cast<bool>(ig->getSmooth()) : true;
}

} // namespace

// Keep the selected geometry and every slot that must be restored on unload.
// The target may occur more than once under the same parent through USE.
struct InlineRuntimeSystem::GeometryPlacement {
  SFNode node;
  std::vector<std::weak_ptr<X3DNode>> parents; // empty at the top of the scene
};

InlineRuntimeSystem::InlineRuntimeSystem(Scene &scene, InlineResolver resolver, std::string baseUrl)
    : scene_(scene), resolver_(std::move(resolver)), baseUrl_(std::move(baseUrl)) {
  if (!scene_.expandedInlineScenes.empty())
    detail::forEachNode(scene_, [&](X3DNode *node) {
      auto it = scene_.expandedInlineScenes.find(node);
      if (it != scene_.expandedInlineScenes.end() && !inline_detail::isInlineGeometry(node))
        loaded_[node] = {it->first, {}, {}, inline_detail::readUrl(*node), 0, true, 0};
    });
  detail::forEachInlineGeometry(scene_, [&](X3DNode *geometry, const SFNode &original) {
    auto [node, parents] = geometryPlacement(geometry);
    if (node && original)
      loaded_[original.get()] = {original, node, std::move(parents),
                                 inline_detail::readUrl(*original), 0, smoothOf(*original), 0};
  });
}

InlineRuntimeSystem::~InlineRuntimeSystem() { retireCallbacksBeforeDestruction(); }

void InlineRuntimeSystem::attach(X3DNode *node, X3DExecutionContext &ctx) {
  const auto kind = nodeKind(node);
  if (!(kind & (kKindInline | kKindGeoLOD)) || ctx.isStaticDescendant(node)) return;
  if ((kind & kKindInline) && seen_.insert(node).second) {
    removed_.erase(node);
    inlines_.push_back(node);
    const auto mounted = scene_.expandedInlineScenes.find(node);
    if (mounted != scene_.expandedInlineScenes.end() && !inline_detail::isInlineGeometry(node))
      loaded_.try_emplace(node, Loaded{mounted->first, {}, {}, inline_detail::readUrl(*node),
                                       0, true, urlWrites(node)});
    // The count starts again for an Inline that returns with its content.
    if (auto known = loaded_.find(node); known != loaded_.end())
      known->second.urlWrites = urlWrites(node);
    // §9.4.2: a url set while loaded replaces the content, even when the
    // value is the one already loaded, so count every write.
    ctx.addNodeFieldWriteListener(
        node, ctx.guardCallback(*this, [this, node](const FieldAddress &a) {
          if (a.field != "url") return;
          ++urlWrites_[node];
          // Start the preference list over even if the same urls were
          // written while a lower-priority candidate was pending.
          scene_.pendingInlineFallbacks.erase(node);
        }));
  }
  if (auto *lod = dynamic_cast<x3d::nodes::GeoLOD *>(node);
      lod && (!lod->getRootUrl().empty() || !lod->getChild1Url().empty() ||
              !lod->getChild2Url().empty() || !lod->getChild3Url().empty() ||
              !lod->getChild4Url().empty()))
    if (auto [state, inserted] = geoLods_.try_emplace(lod); inserted) {
      const auto base = scene_.nodeBaseUrls.find(ctx.sceneNodeRef(node));
      state->second.baseUrl = base == scene_.nodeBaseUrls.end() ? baseUrl_ : std::string(base->second);
    }
}

void InlineRuntimeSystem::detach(X3DNode *node, X3DExecutionContext &) {
  if (auto lod = geoLods_.find(node); lod != geoLods_.end()) {
    auto &state = lod->second;
    for (auto *tile : {&state.root, &state.children[0], &state.children[1], &state.children[2],
                       &state.children[3]})
      if (tile->group) departed_.push_back(std::move(*tile));
    geoLods_.erase(node);
  }
  // The original InlineGeometry stands outside the scene, so only the geometry
  // in its place shows that it left.
  if (const auto original = scene_.expandedInlines.find(node); original != scene_.expandedInlines.end())
    if (const auto entry = loaded_.find(original->second.get());
        entry != loaded_.end() && entry->second.geometry.get() == node)
      removed_[entry->first] = ~std::uint64_t{0};
  if (!seen_.erase(node)) return;
  inlines_.erase(std::remove(inlines_.begin(), inlines_.end(), node), inlines_.end());
  attempted_.erase(node);
  urlWrites_.erase(node);
  if (loaded_.contains(node)) removed_[node] = ~std::uint64_t{0};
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
  scene_.refusedInlines.merge(site.refusedInlines);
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
  finishReleases(ctx);
  const bool poll = ctx.tickGeneration() != lastPoll_; // once per tick
  lastPoll_ = ctx.tickGeneration();
  if (poll && !removed_.empty()) releaseRemoved(ctx);
  std::vector<X3DNode *> lods;
  lods.reserve(geoLods_.size());
  for (const auto &[node, _] : geoLods_) lods.push_back(node);
  for (auto *node : lods)
    if (auto it = geoLods_.find(node); it != geoLods_.end())
      updateGeoLod(node, it->second, ctx);
  // A parent unload can remove nested Inlines during this pass.
  const auto *refresh = ctx.findSystem<UrlRefreshSystem>();
  const auto generation = [refresh](const X3DNode *n) -> std::uint64_t {
    return refresh ? refresh->generation(n) : 0;
  };
  for (X3DNode *n : std::vector<X3DNode *>(inlines_)) {
    if (!seen_.count(n)) continue;
    auto it = loaded_.find(n);
    if (it != loaded_.end() &&
        (!inline_detail::readLoad(*n) || it->second.url != inline_detail::readUrl(*n) ||
         it->second.urlWrites != urlWrites(n) || it->second.generation != generation(n) ||
         it->second.smooth != smoothOf(*n))) {
      const Loaded entry = it->second; // unload() can drop the last owners
      unload(n, ctx);
      // An InlineGeometry whose geometry had left stands nowhere in the scene.
      if (entry.geometry && !ctx.sceneNodes().contains(n)) ctx.detachNodes({n});
    }
  }

  // Inlines to (re)load this pass: new or changed urls, and, once per tick,
  // those whose content was pending.
  std::unordered_set<const X3DNode *> due;
  for (X3DNode *n : inlines_) {
    if (loaded_.contains(n)) continue;
    if (!inline_detail::readLoad(*n)) {
      attempted_.erase(n);
      scene_.pendingInlines.erase(n);
      scene_.pendingInlineFallbacks.erase(n);
      continue;
    }
    // A cycle refused during document loading counts as the first attempt.
    // Preserve the write counter of any later refusal made by this system.
    if (!scene_.refusedInlines.empty())
      if (auto refused = scene_.refusedInlines.extract(ctx.sceneNodeRef(n)))
        attempted_.try_emplace(n, Attempt{std::move(refused.mapped()), 0});
    const Attempt attempt{inline_detail::readUrl(*n), urlWrites(n)};
    if (auto it = attempted_.find(n); it != attempted_.end() && it->second == attempt &&
        !(poll && scene_.pendingInlines.count(n)))
      continue;
    attempted_[n] = attempt;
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
  std::map<std::uint64_t, std::unordered_set<const X3DNode *>> byRefresh;
  for (const X3DNode *n : due) byRefresh[refresh ? refresh->refreshTick(n) : 0].insert(n);
  const auto single = due.size() == 1 ? ctx.sceneNodeRef(*due.begin()) : nullptr;
  if (single && ctx.canEditInlineGraph(scene_) && ctx.inlineDepth(single.get()) &&
      !scene_.expandedInlineScenes.contains(single)) {
    const extract::RefreshScope refreshing(byRefresh.begin()->first);
    expandSite(single, expanded);
  } else {
    for (const auto &group : byRefresh) {
      const extract::RefreshScope refreshing(group.first);
      expandInlines(scene_, resolver_, baseUrl_, scene_.pendingInlineWarnings, expanded,
                    [&](const X3DNode *n) { return group.second.contains(n); });
    }
  }
  if (expansions.empty()) return;

  wireInlineImports(scene_);
  scene_.resolveRoutes();
  const auto order = ctx.refreshInlineMounts(scene_, expansions);
  if (expansions.size() <= kMaxScopedInlineSites &&
      std::none_of(expansions.begin(), expansions.end(),
                   [](const auto &mount) { return mount.geometryParent; })) {
    const auto revision = ctx.sceneTopologyRevision();
    auto &edit = ctx.placementEdit_;
    // Only a single URL replacement can join an unload and a mount.
    // Otherwise one revision covers all mounts, so mixed edits fail the
    // extractor's exact revision interval check.
    if (expansions.size() == 1 && edit.after == revision - 1 &&
        edit.generation == ctx.tickGeneration() && !edit.retired.empty() &&
        edit.parents.size() == 1 && edit.parents.front() == expansions.front().node.get()) {
      edit.after = revision;
    } else {
      edit = {revision - 1, revision, {}, {}, {}, ctx.tickGeneration()};
      for (const auto &mount : expansions) edit.parents.push_back(mount.node.get());
    }
  }
  // An edit from an attach() waits until the whole mount is attached.
  const bool edited = ctx.deferEdits([&] {
    X3DExecutionContext::AttachmentLists lists;
    std::unordered_set<const X3DNode *> joined; // two roots can share nodes
    std::size_t next = 0;
    for (const auto &[geometryParent, mounted, end] : expansions) {
      if (!geometryParent) {
        auto *node = mounted.get();
        loaded_[node] = {mounted, {}, {}, inline_detail::readUrl(*node), generation(node),
                         true, urlWrites(node)};
        if (!order.empty()) {
          while (next < end) ctx.attachOwnedNode(order[next++], &lists);
        } else {
          for (const auto &root : scene_.expandedInlineScenes.at(mounted)->rootNodes)
            ctx.attachNewSubtree(root.get(), joined);
        }
        continue;
      }
      auto original = scene_.expandedInlines.at(mounted.get());
      Loaded &entry = loaded_[original.get()];
      if (entry.geometry != mounted) {
        entry = {original, mounted, {}, inline_detail::readUrl(*original),
                 generation(original.get()), smoothOf(*original), urlWrites(original.get())};
        ctx.attachNewSubtree(mounted.get(), joined);
      }
      entry.parents.push_back(ctx.sceneNodeRef(geometryParent));
    }
    enrollInlineGeometry(ctx);
    for (std::size_t i = oldPeers; i < scene_.protoPeerNodes.size(); ++i)
      ctx.attachNewSubtree(scene_.protoPeerNodes[i].get(), joined);
  });
  for (std::size_t i = oldRoutes; i < scene_.resolvedInlineRoutes.size(); ++i) {
    const auto &r = scene_.resolvedInlineRoutes[i];
    if (r.from && r.to) ctx.addRoute({r.from.get(), r.fromField}, {r.to.get(), r.toField});
  }
  if (edited) ctx.synchronizeSceneNodes();
  // Scene ROUTEs this load bound (IMPORTed endpoints) get buildRoutes'
  // checks and PROTO interface resolution; rejections reach lateRoutes_.
  std::vector<std::size_t> bound;
  for (std::size_t i = 0; i < scene_.routes.size(); ++i) {
    if (i < routeBound.size() && routeBound[i]) continue;
    const Route &r = scene_.routes[i];
    if (!r.from.expired() && !r.to.expired()) bound.push_back(i);
  }
  if (!bound.empty()) detail::bridgeSceneRoutes(scene_, ctx, bound, lateRoutes_);
}

std::optional<ChildStatus> InlineRuntimeSystem::loadStatus(const X3DNode *node) const {
  auto *const key = const_cast<X3DNode *>(node); // a map key only
  if (!seen_.contains(key)) return std::nullopt;
  if (!inline_detail::readLoad(*node)) return ChildStatus::NotStarted;
  const auto url = inline_detail::readUrl(*node);
  if (const auto it = loaded_.find(key); it != loaded_.end() && it->second.url == url)
    return ChildStatus::Ready;
  // A url not asked for yet is loaded by this tick's update.
  const auto tried = attempted_.find(key);
  if (tried == attempted_.end() || tried->second != Attempt{url, urlWrites(node)} || scene_.pendingInlines.contains(node))
    return ChildStatus::Loading;
  return ChildStatus::Failed;
}

BridgeResult InlineRuntimeSystem::takeLateRoutes() { return std::exchange(lateRoutes_, {}); }

// Follow the substituted InlineGeometry nodes that arrived inside other content.
void InlineRuntimeSystem::enrollInlineGeometry(X3DExecutionContext &ctx) {
  const auto *refresh = ctx.findSystem<UrlRefreshSystem>();
  detail::forEachInlineGeometry(scene_, [&](X3DNode *geometry, const SFNode &original) {
    if (!original || seen_.count(original.get())) return;
    auto [node, parents] = geometryPlacement(geometry);
    if (!node) return;
    loaded_[original.get()] = {original, node, std::move(parents), inline_detail::readUrl(*original),
                               refresh ? refresh->generation(original.get()) : 0, smoothOf(*original),
                               urlWrites(original.get())};
    attach(original.get(), ctx);
  });
}

// The document that a GeoLOD came from. A nested one came from a tile.
const Scene &InlineRuntimeSystem::tileSource(const SFNode &lod) const {
  for (const auto &[node, state] : geoLods_)
    for (const auto &tile : state.shown())
      if (tile.scene && tile.scene->nodeBaseUrls.contains(lod))
        return inline_detail::containingScene(std::as_const(*tile.scene), lod);
  return inline_detail::containingScene(std::as_const(scene_), lod);
}

void InlineRuntimeSystem::loadTile(Tile &state, const MFString &urls, const char *field,
                                   const x3d::nodes::GeoLOD &lod, const std::string &base,
                                   X3DExecutionContext &ctx) {
  const auto generation = ctx.tickGeneration();
  if (urls.empty() || state.group || state.lastAttempt == generation) return;
  state.lastAttempt = generation;
  const auto author = ctx.sceneNodeRef(&lod);
  const Scene &source = tileSource(author);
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
  // The loader of a nested GeoLOD knows the documents it stands in, and
  // refuses to load one of them again.
  const auto retained = scene_.deferredInlineResolvers.find(author);
  expandInlines(tile, retained == scene_.deferredInlineResolvers.end() ? resolver_ : retained->second,
                base, warnings, {}, {}, &origin);
  for (auto &warning : warnings) {
    const auto &resource = warning.resource;
    using Reason = extract::ResourceDiagnostic::Reason;
    const bool repeats = resource.reason == Reason::Cycle ||
        (resource.reason == Reason::CapabilityMismatch && resource.nodeType == "GeoLOD");
    if (resource.reason == Reason::InterfaceMismatch ||
        (resource.reason == Reason::CapabilityMismatch && !repeats) ||
        (repeats && state.reportedRejections.emplace(resource.url, warning.detail).second))
      scene_.pendingInlineWarnings.push_back(std::move(warning));
  }
  auto cursor = tile.pendingInlineFallbacks.extract(inl.get());
  if (!cursor.empty()) state.fallback = std::move(cursor.mapped());
  else state.fallback.reset();
  auto child = tile.expandedInlineScenes.find(inl.get());
  if (child == tile.expandedInlineScenes.end()) return;
  state.scene = std::move(child->second);
  normalizeRuntimeUnits(*state.scene); // by the UNIT statements of its own document
  state.group = inline_detail::makeGroup(state.scene->rootNodes);
  state.peers = state.scene->protoPeerNodes;
  state.placements = state.scene->protoPeerPlacements;
  inline_detail::hoistChildRoutes(*state.scene, state.routes);
}

// The nodes of a tile, with the PROTO peers of its Inlines but without the
// tiles that a nested GeoLOD displays.
std::unordered_set<const X3DNode *>
InlineRuntimeSystem::tileContent(const Tile &tile, const X3DExecutionContext &ctx) const {
  const auto collect = [&](const Tile &from) {
    std::unordered_set<const X3DNode *> nodes;
    ctx.collectSubtreeNodes(from.group.get(), nodes);
    for (const auto &peer : from.scene->protoPeerNodes) ctx.collectSubtreeNodes(peer.get(), nodes);
    for (std::size_t before = 0; before != nodes.size();) {
      before = nodes.size();
      for (const auto &[inl, child] : scene_.expandedInlineScenes)
        if (child && nodes.contains(inl.get()))
          for (const auto &peer : child->protoPeerNodes) ctx.collectSubtreeNodes(peer.get(), nodes);
    }
    return nodes;
  };
  auto nodes = collect(tile);
  for (const auto &[lod, state] : geoLods_)
    if (nodes.contains(lod))
      for (const auto &nested : state.shown())
        if (nested.group && &nested != &tile)
          for (const auto *node : collect(nested)) nodes.erase(node);
  return nodes;
}

void InlineRuntimeSystem::addToScene(Tile &tile) {
  if (!tile.scene) return;
  const Scene &child = *tile.scene;
  scene_.expandedInlineScenes.insert(child.expandedInlineScenes.begin(), child.expandedInlineScenes.end());
  scene_.expandedInlines.insert(child.expandedInlines.begin(), child.expandedInlines.end());
  scene_.authorFields->importFrom(*child.authorFields);
  scene_.nodeBaseUrls.insert(child.nodeBaseUrls.begin(), child.nodeBaseUrls.end());
  scene_.deferredInlineResolvers.insert(child.deferredInlineResolvers.begin(),
                                        child.deferredInlineResolvers.end());
  scene_.refusedInlines.insert(child.refusedInlines.begin(), child.refusedInlines.end());
  scene_.pendingInlines.insert(child.pendingInlines.begin(), child.pendingInlines.end());
  scene_.pendingInlineFallbacks.insert(child.pendingInlineFallbacks.begin(),
                                       child.pendingInlineFallbacks.end());
  const auto move = [](auto &from, auto &to) {
    to.insert(to.end(), std::make_move_iterator(from.begin()), std::make_move_iterator(from.end()));
    from.clear();
  };
  move(tile.peers, scene_.protoPeerNodes);
  move(tile.placements, scene_.protoPeerPlacements);
  scene_.resolvedInlineRoutes.insert(scene_.resolvedInlineRoutes.end(), tile.routes.begin(), tile.routes.end());
}

void InlineRuntimeSystem::takeFromScene(Tile &tile, const X3DExecutionContext &ctx) {
  if (!tile.scene) return;
  const auto nodes = tileContent(tile, ctx);
  const auto take = [](auto &from, auto &to, const auto &belongs) {
    const auto kept = std::stable_partition(from.begin(), from.end(),
                                            [&](const auto &entry) { return !belongs(entry); });
    to.insert(to.end(), std::make_move_iterator(kept), std::make_move_iterator(from.end()));
    from.erase(kept, from.end());
  };
  take(scene_.protoPeerNodes, tile.peers, [&](const SFNode &peer) { return nodes.contains(peer.get()); });
  take(scene_.protoPeerPlacements, tile.placements, [&](const Scene::ProtoPeerPlacement &placement) {
    const auto peer = placement.peer.lock();
    return peer && nodes.contains(peer.get());
  });
  tile.routes.clear();
  take(scene_.resolvedInlineRoutes, tile.routes, [&](const ResolvedProtoRoute &route) {
    return nodes.contains(route.from.get()) || nodes.contains(route.to.get());
  });
}

// Drop a hidden tile and what the loader knows about its Inlines. The caller
// then brings the context up to date.
void InlineRuntimeSystem::releaseTile(Tile &tile, X3DExecutionContext &ctx) {
  if (!tile.group) { tile = {}; return; }
  Released out;
  const auto nodes = tileContent(tile, ctx);
  out.nodes.reserve(nodes.size());
  for (const auto *node : nodes) {
    if (auto owner = ctx.sceneNodeRef(node)) out.nodes.push_back(owner);
    auto *live = const_cast<X3DNode *>(node);
    const auto forget = [&](const SFNode &inl) {
      if (auto child = scene_.expandedInlineScenes.find(inl); child != scene_.expandedInlineScenes.end()) {
        out.inlineScenes.push_back(std::move(child->second));
        scene_.expandedInlineScenes.erase(child);
      }
      loaded_.erase(inl.get());
      attempted_.erase(inl.get());
    };
    if (auto site = loaded_.find(live); site != loaded_.end()) forget(SFNode(site->second.original));
    if (auto geometry = scene_.expandedInlines.find(live); geometry != scene_.expandedInlines.end()) {
      const SFNode original = geometry->second;
      scene_.expandedInlines.erase(geometry);
      detach(original.get(), ctx);
      forget(original);
      out.nodes.push_back(original);
    }
  }
  out.tile = std::exchange(tile, {});
  released_.push_back(std::move(out));
}

void InlineRuntimeSystem::finishReleases(X3DExecutionContext &ctx) {
  if (released_.empty() && departed_.empty()) return;
  // An InlineGeometry that arrived before its geometry is still attached.
  std::unordered_set<const X3DNode *> attached;
  for (const auto &released : released_)
    for (const auto &weak : released.nodes)
      if (const auto node = weak.lock(); node && !ctx.sceneNodes().contains(node.get())) {
        if (ctx.attachedOwners_.contains(node.get())) attached.insert(node.get());
        scene_.authorFields->erase(*node);
      }
  if (!attached.empty()) ctx.detachNodes(attached);
  released_.clear();
  std::erase_if(scene_.nodeBaseUrls, [](const auto &entry) { return entry.first.expired(); });
  std::erase_if(scene_.deferredInlineResolvers, [](const auto &entry) { return entry.first.expired(); });
  std::erase_if(scene_.refusedInlines, [](const auto &entry) { return entry.first.expired(); });
  if (departed_.empty()) return;
  for (auto &tile : std::exchange(departed_, {})) {
    takeFromScene(tile, ctx);
    releaseTile(tile, ctx);
  }
  ctx.resourceNodesChanged(scene_);
}

// Whether something besides the loader's own records holds the geometry of an
// InlineGeometry, such as a Shape outside the scene or a Script's field.
bool InlineRuntimeSystem::geometryInUse(Loaded &entry) const {
  const SFNode &geometry = entry.geometry;
  long uses = 1; // Loaded::geometry
  if (geometry.use_count() == uses) return false;
  const auto names = [&](const ResolvedProtoRoute &r) { return (r.from == geometry) + (r.to == geometry); };
  for (const auto *routes : {&scene_.resolvedInlineRoutes, &scene_.resolvedProtoRoutes})
    for (const auto &r : *routes) uses += names(r);
  if (!entry.documentUses) {
    // The geometry stays in the document it came from, at its own place there.
    long named = 0;
    if (const auto mounted = scene_.expandedInlineScenes.find(entry.original);
        mounted != scene_.expandedInlineScenes.end() && mounted->second) {
      const Scene &document = *mounted->second;
      std::unordered_set<const X3DNode *> seen;
      std::vector<const X3DNode *> pending;
      const auto visit = [&](const SFNode &node) {
        if (node == geometry) ++named;
        if (node && seen.insert(node.get()).second) pending.push_back(node.get());
      };
      for (const auto *roots : {&document.rootNodes, &document.protoPeerNodes})
        for (const auto &root : *roots) visit(root);
      for (const auto &def : document.defs) visit(def.second);
      while (!pending.empty()) {
        const auto *node = pending.back();
        pending.pop_back();
        forEachSceneChild(document.expandedInlineScenes, *node,
                          [&](const FieldInfo &, const SFNode &child) { visit(child); });
        scene_.authorFields->forEachHeldNode(*node, visit);
      }
      for (const auto *routes : {&document.resolvedInlineRoutes, &document.resolvedProtoRoutes})
        for (const auto &r : *routes) named += names(r);
    }
    entry.documentUses = named;
  }
  return geometry.use_count() > uses + *entry.documentUses;
}

// An Inline that leaves the scene keeps its content while something else owns
// it, because it can return. Once only the loader's own records do, nothing can
// put it back: drop them, or each Inline that comes and goes stays in memory.
void InlineRuntimeSystem::releaseRemoved(X3DExecutionContext &ctx) {
  const auto revision = ctx.sceneTopologyRevision();
  std::vector<Loaded> released;
  std::vector<std::shared_ptr<Scene>> scopes; // their documents
  std::unordered_set<const X3DNode *> nodes, peerRoots, originals;
  X3DExecutionContext::NodeRefs refs;
  for (auto it = removed_.begin(); it != removed_.end();) {
    X3DNode *node = it->first;
    const auto entry = loaded_.find(node);
    if (entry == loaded_.end()) { it = removed_.erase(it); continue; }
    const SFNode &original = entry->second.original;
    const auto mounted = scene_.expandedInlineScenes.find(node);
    long owners = 1 + ctx.inlineSnapshotOwners(node); // Loaded::original
    if (mounted != scene_.expandedInlineScenes.end()) ++owners;
    const SFNode &geometry = entry->second.geometry; // a copy would count as an owner
    if (geometry) {
      if (ctx.sceneNodes().contains(geometry.get())) { it = removed_.erase(it); continue; } // it returned
      const auto placed = scene_.expandedInlines.find(geometry.get());
      if (placed != scene_.expandedInlines.end() && placed->second == original) ++owners;
      if (const auto held = ctx.attachedOwners_.find(node); held != ctx.attachedOwners_.end() && held->second) ++owners;
    }
    if (it->second == revision || original.use_count() > owners ||
        (geometry && geometryInUse(entry->second))) { ++it; continue; }
    if (mounted != scene_.expandedInlineScenes.end() && mounted->second) {
      std::unordered_set<const X3DNode *> content, peers;
      std::vector<X3DNode *> found;
      for (const auto &root : mounted->second->rootNodes) ctx.collectSubtreeRefs(root, content, refs, found);
      for (const auto &peer : mounted->second->protoPeerNodes) ctx.collectSubtreeRefs(peer, peers, refs, found);
      // An edit can have placed a node of the content elsewhere in the scene.
      // The hidden nodes of its PROTO instances are scene roots until now.
      if (std::ranges::any_of(content, [&](const auto *n) {
            return !peers.contains(n) && ctx.sceneNodes().contains(n);
          })) {
        it->second = revision;
        ++it;
        continue;
      }
      for (const auto &peer : mounted->second->protoPeerNodes) peerRoots.insert(peer.get());
      nodes.merge(content);
      nodes.merge(peers);
      scopes.push_back(mounted->second);
      scene_.expandedInlineScenes.erase(mounted);
    }
    if (geometry) {
      scene_.expandedInlines.erase(geometry.get());
      originals.insert(node);
    }
    nodes.insert(node);
    refs.emplace(node, original);
    ctx.dropInlineSnapshots(node);
    released.push_back(std::move(entry->second));
    loaded_.erase(node);
    it = removed_.erase(it);
  }
  if (released.empty()) return;

  const auto touches = [&](const ResolvedProtoRoute &r) {
    return nodes.contains(r.from.get()) || nodes.contains(r.to.get());
  };
  std::erase_if(scene_.resolvedInlineRoutes, touches);
  std::erase_if(scene_.resolvedProtoRoutes, touches);
  if (std::erase_if(scene_.protoPeerNodes, [&](const SFNode &peer) { return peerRoots.contains(peer.get()); }))
    ctx.resourceNodesChanged(scene_);
  if (!originals.empty()) ctx.detachNodes(originals); // the scene's own nodes were detached as they left
  released.clear();
  scopes.clear();
  // A node that something else still owns keeps what is known about it.
  const auto gone = [&](const auto &entry) {
    const auto ref = refs.find(entry.first);
    return ref != refs.end() && ref->second.expired();
  };
  std::erase_if(scene_.expandedSources, gone);
  std::erase_if(scene_.protoRedirects, gone);
  std::erase_if(scene_.expandedInlines, gone);
  std::erase_if(scene_.deferredProtoRoutes, [](const auto &r) { return r.owner.expired(); });
  std::erase_if(scene_.protoPeerPlacements,
                [](const auto &p) { return p.primary.expired() || p.peer.expired(); });
  const auto expired = [](const auto &entry) { return entry.first.expired(); };
  std::erase_if(scene_.nodeBaseUrls, expired);
  std::erase_if(scene_.protoInitialValueProfiles, expired);
  std::erase_if(scene_.deferredInlineResolvers, expired);
  std::erase_if(scene_.refusedInlines, expired);
  std::erase_if(scene_.unitFieldSources, expired);
}

void InlineRuntimeSystem::showGeoLod(x3d::nodes::GeoLOD *lod, GeoLodState &state, int level,
                                     X3DExecutionContext &ctx) {
  const std::span<Tile> children(state.children);
  if (state.displayed == 0) takeFromScene(state.root, ctx);
  else if (state.displayed == 1)
    for (auto &tile : children) takeFromScene(tile, ctx);
  // Leaving range releases the child tiles.
  if (level == 0)
    for (auto &tile : children) releaseTile(tile, ctx);
  state.displayed = level;

  MFNode displayed;
  if (level == 0) displayed = lod->getRootNode();
  std::vector<ResolvedProtoRoute> routes;
  const auto show = [&](Tile &tile) {
    if (!tile.group) return;
    displayed.push_back(tile.group);
    addToScene(tile);
    routes.insert(routes.end(), tile.routes.begin(), tile.routes.end());
  };
  if (level == 1) std::ranges::for_each(children, show);
  else if (displayed.empty()) show(state.root);
  lod->emitChildren(displayed);
  lod->emitLevel_changed(level);
  ctx.postPhysicalEvent(lod, "children", std::any(displayed));
  ctx.postPhysicalEvent(lod, "level_changed", std::any(static_cast<SFInt32>(level)));
  ctx.markActiveChildChanged(lod);
  // Nodes join and leave here. A system can edit the scene meanwhile, so
  // `state` is not used after it.
  ctx.resourceNodesChanged(scene_);
  enrollInlineGeometry(ctx);
  for (const auto &r : routes)
    if (r.from && r.to) ctx.addRoute({r.from.get(), r.fromField}, {r.to.get(), r.toField});
}

void InlineRuntimeSystem::updateGeoLod(X3DNode *node, GeoLodState &state, X3DExecutionContext &ctx) {
  auto *lod = dynamic_cast<x3d::nodes::GeoLOD *>(node);
  if (!lod) return;
  SFVec3f center;
  if (!geo::toWorld(*lod, lod->getCenter(), center, ctx.geoProjection())) return;
  const SFVec3f eye = ctx.worldTransform(lod).inverse().transformPoint(ctx.cameraWorldPosition(ctx.layerOf(lod)));
  const bool near = vec3::length(vec3::sub(eye, center)) < lod->getRange();
  const bool authored = !lod->getRootNode().empty();
  const bool rootPending = !authored && !state.root.group;
  if (rootPending) loadTile(state.root, lod->getRootUrl(), "rootUrl", *lod, state.baseUrl, ctx);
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
      loadTile(state.children[i], urls[i], fields[i], *lod, state.baseUrl, ctx);
      ready &= static_cast<bool>(state.children[i].group);
    }
    childrenReady = requested && ready;
  } else if (state.displayed != 1) {
    for (auto &tile : state.children) tile = {}; // loaded but never displayed
  }
  // Out of range, the children stay until the root can take their place.
  const bool rootReady = authored || state.root.group || lod->getRootUrl().empty();
  if (state.displayed < 0) showGeoLod(lod, state, childrenReady ? 1 : 0, ctx);
  else if (childrenReady && state.displayed != 1) showGeoLod(lod, state, 1, ctx);
  else if (!near && state.displayed == 1 && rootReady) showGeoLod(lod, state, 0, ctx);
  else if (rootPending && state.root.group && state.displayed == 0) showGeoLod(lod, state, 0, ctx);
}

std::uint64_t InlineRuntimeSystem::urlWrites(const X3DNode *n) const {
  auto it = urlWrites_.find(const_cast<X3DNode *>(n));
  return it == urlWrites_.end() ? 0 : it->second;
}

InlineRuntimeSystem::GeometryPlacement
InlineRuntimeSystem::geometryPlacement(const X3DNode *target) const {
  GeometryPlacement result;
  std::unordered_set<const X3DNode *> seen;
  std::vector<std::pair<SFNode, SFNode>> pending;
  for (const auto *roots : {&scene_.rootNodes, &scene_.protoPeerNodes})
    for (const auto &root : *roots) pending.emplace_back(nullptr, root);
  while (!pending.empty()) {
    const SFNode parent = std::move(pending.back().first);
    SFNode node = std::move(pending.back().second);
    pending.pop_back();
    if (!node) continue;
    if (node.get() == target) {
      result.node = node;
      result.parents.push_back(parent);
    } else if (seen.insert(node.get()).second) {
      forEachSceneChild(scene_.expandedInlineScenes, *node, [&](const FieldInfo &, const SFNode &child) {
        pending.emplace_back(node, child);
      });
    }
  }
  return result;
}

void InlineRuntimeSystem::unload(X3DNode *inlineNode, X3DExecutionContext &ctx) {
  auto it = loaded_.find(inlineNode);
  if (it == loaded_.end()) return;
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
  for (const auto &[n, entry] : loaded_)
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
  const bool edited = ctx.deferEdits([&] { ctx.retireResourceNodes(nodes, inlineNode); });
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
  prune(scene_.refusedInlines);
  prune(scene_.unitFieldSources);
  for (auto p = scene_.expandedSources.begin(); p != scene_.expandedSources.end();)
    if (nodes.count(p->first)) p = scene_.expandedSources.erase(p); else ++p;
  for (const auto &[_, scope] : scene_.expandedInlineScenes)
    if (scope) scope->expandedInlineScenes.erase(old.original);
  scene_.expandedInlineScenes.erase(old.original);
  if (old.geometry) scene_.expandedInlines.erase(old.geometry.get());
  for (const auto &placement : old.parents) {
    if (const auto parent = placement.lock()) inline_detail::replaceInParent(*parent, old.geometry.get(), old.original);
    else for (auto *roots : {&scene_.rootNodes, &scene_.protoPeerNodes})
      for (auto &root : *roots)
        if (root.get() == old.geometry.get()) root = old.original;
  }
  loaded_.erase(inlineNode);
  attempted_.erase(inlineNode);
  scene_.resolveRoutes();
  if (edited) {
    // The edits a detach() made can reach new nodes, but not the content that left.
    ctx.inlineScenes_.erase(old.original);
    if (old.geometry) ctx.sceneNodes_.insert(inlineNode); // attached all along
    ctx.synchronizeSceneNodes();
  }
  ctx.removeInlineTree(scene_, old.original, nodes);
  // An exported node can still be used outside this placement. Only
  // advertise a local removal if the entire child left the graph.
  if (singleSite &&
      std::none_of(nodes.begin(), nodes.end(),
                   [&](auto *node) { return ctx.sceneNodes().contains(node); })) {
    const auto revision = ctx.sceneTopologyRevision();
    auto &edit = ctx.placementEdit_;
    // Only consecutive verified unloads from this tick contribute one
    // revision per site. Keep retired identities opaque until every affected
    // path has been discarded, including dormant selections.
    if (edit.after == revision - 1 && edit.generation == ctx.tickGeneration() &&
        edit.after - edit.before == edit.parents.size() && !edit.retired.empty() &&
        !nodes.empty() && edit.parents.size() < kMaxScopedInlineSites &&
        nodes.size() <= kMaxGraphWalkVisits - edit.retired.size()) {
      edit.parents.push_back(inlineNode);
      edit.retired.insert(edit.retired.end(), nodes.begin(), nodes.end());
      edit.after = revision;
    } else {
      edit = {revision - 1, revision, {inlineNode}, {},
              {nodes.begin(), nodes.end()}, ctx.tickGeneration()};
    }
  }
}

} // namespace x3d::runtime
