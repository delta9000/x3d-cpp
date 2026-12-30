// RuntimeSession.cpp — out-of-line definitions for RuntimeSession.hpp.
// Owns the document, execution context and extractor together.

#include "RuntimeSession.hpp"
#include "SceneFragment.hpp"
#include "AssetDocumentResolvers.hpp"
#include "InlineRuntimeSystem.hpp"
#include "LoadSensorSystem.hpp"
#include "ProfileFit.hpp"
#include "ShaderSystem.hpp"
#include "GeometryBounds.hpp"
#include "NavigationMode.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DVersionFit.hpp"
#include "TextSystem.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace x3d::runtime {
namespace {

void checkHostCapabilities(X3DDocument &doc, const HostCapabilities &supported) {
  if (!doc.profileRaw.empty() && !isKnownProfileToken(doc.profileRaw))
    throw std::invalid_argument("Unsupported X3D profile " + doc.profileRaw);
  const auto version = parseX3DVersion(doc.version);
  if (doc.profileRaw.empty() && doc.scene.sourceVersion && version && version->major >= 4)
    throw std::invalid_argument("Missing X3D profile declaration");
  const auto check = [&](ModelCapabilities model, const std::string &description) {
    const auto missing = hostComponentShortfalls(supported, model);
    if (missing.empty()) return;
    std::string message = "Unsupported components for " + description;
    for (const auto &[name, level, nodes] : missing) {
      message += " " + name + ":" + std::to_string(level);
      if (!nodes.empty()) message += " (" + nodes.front() + ")";
    }
    throw std::invalid_argument(message);
  };
  const ModelCapabilities root{doc.profile, version, doc.head.components};
  check(root, "X3D " + doc.version + " " + doc.profileName());
  for (const auto &[_, child] : doc.scene.expandedInlineScenes) {
    if (!child) continue;
    const ModelCapabilities model{child->sourceProfile, child->sourceVersion, child->sourceComponents};
    check(model, "loaded Inline");
    if (!modelComponentShortfalls(root, model).empty())
      throw std::invalid_argument("Loaded Inline exceeds the containing X3D declarations");
  }

  // Later Inline resolution uses the root document declarations as its limit.
  doc.scene.sourceProfile = doc.profile;
  doc.scene.sourceVersion = version;
  doc.scene.sourceComponents = doc.head.components;
}

class PendingExternSystem final : public System {
public:
  PendingExternSystem(X3DDocument &document, x3d::codec::ProtoDeclarationResolver resolver,
                      std::string base)
      : document_(document), resolver_(std::move(resolver)), base_(std::move(base)) {}

  void attach(X3DNode *, X3DExecutionContext &) override {}

  void update(double, X3DExecutionContext &ctx) override {
    if (generation_ == ctx.tickGeneration()) return;
    generation_ = ctx.tickGeneration();
    auto &root = document_.scene;
    if (resolver_ && !root.pendingExternInstances.empty()) retry(root, resolver_, ctx);
    std::vector<std::shared_ptr<Scene>> pending;
    for (const auto &[_, child] : root.expandedInlineScenes)
      if (child && child->pendingProtoResolver && !child->pendingExternInstances.empty())
        pending.push_back(child);
    for (const auto &child : pending)
      if (!child->pendingExternInstances.empty()) retry(*child, child->pendingProtoResolver, ctx);
  }

private:
  void retry(Scene &scope, const x3d::codec::ProtoDeclarationResolver &resolver,
             X3DExecutionContext &ctx) {
    auto &root = document_.scene;
    const auto firstBodyRoute = root.resolvedProtoRoutes.size();
    const auto scopeRoutes = scope.resolvedProtoRoutes.size();
    const auto scopePeers = scope.protoPeerNodes.size();
    const auto scopePlacements = scope.protoPeerPlacements.size();
    // The instances expand outside any parse, so they need a meter of their own.
    const parse_meter::MeterScope meter(codec::meterFor(codec::LoadLimitsScope::current()));
    auto splices = retryPendingExterns(scope, resolver, base_, document_.protoWarnings,
                                      [&](const auto *node) { return ctx.sceneNodes().contains(node); });
    if (splices.empty()) return;
    if (&scope != &root) {
      root.authorFields->importFrom(*scope.authorFields);
      root.nodeBaseUrls.insert(scope.nodeBaseUrls.begin(), scope.nodeBaseUrls.end());
      root.protoPeerNodes.insert(root.protoPeerNodes.end(), scope.protoPeerNodes.begin() + scopePeers,
                                 scope.protoPeerNodes.end());
      root.protoPeerPlacements.insert(root.protoPeerPlacements.end(),
          scope.protoPeerPlacements.begin() + scopePlacements, scope.protoPeerPlacements.end());
      root.resolvedProtoRoutes.insert(root.resolvedProtoRoutes.end(),
          scope.resolvedProtoRoutes.begin() + scopeRoutes, scope.resolvedProtoRoutes.end());
      spliceExternPlacements(root, splices);
    }
    for (const auto &[_, child] : root.expandedInlineScenes)
      if (child && child.get() != &scope) spliceExternPlacements(*child, splices);
    ctx.attachResolvedExterns(root, splices, firstBodyRoute);
  }

  X3DDocument &document_;
  x3d::codec::ProtoDeclarationResolver resolver_;
  std::string base_;
  std::uint64_t generation_ = 0;
};

} // namespace

std::unique_ptr<RuntimeSession> RuntimeSession::create(X3DDocument doc,
                                                       SessionOptions options) {
  if (options.hostCapabilities) checkHostCapabilities(doc, *options.hostCapabilities);
  if (!doc.scene.sourceVersion && doc.versionDeclared)
    doc.scene.sourceVersion = parseX3DVersion(doc.version);
  return std::unique_ptr<RuntimeSession>(
      new RuntimeSession(std::move(doc), std::move(options)));
}

void RuntimeSession::tick(double now,
                          const std::vector<X3DExecutionContext::RetainedInput> &ingress) {
  tick(now, nullptr, ingress);
}

void RuntimeSession::tick(double now, X3DExecutionContext::TickTimings *timings,
                          const std::vector<X3DExecutionContext::RetainedInput> &ingress) {
  tick(now, timings, ingress, nullptr);
}

void RuntimeSession::tick(double now, X3DExecutionContext::TickTimings *timings,
                          const std::vector<X3DExecutionContext::RetainedInput> &ingress,
                          std::vector<X3DExecutionContext::IngressOutcome> *outcomes) {
  budget_.check("RuntimeSession::tick");
  const codec::LoadLimitsScope loadLimits(parseLimits_);
  syncProtoPeers(ctx_, doc_.scene); // follows writes of node fields since the last tick
  ctx_.tick(now, timings, ingress, outcomes);
  if (auto *inlines = ctx_.findSystem<InlineRuntimeSystem>()) {
    auto late = inlines->takeLateRoutes();
    bridge_.routesAdded += late.routesAdded;
    // A reloaded Inline binds the same ROUTE again: report each failure once.
    for (auto &error : late.rejected)
      if (std::none_of(bridge_.rejected.begin(), bridge_.rejected.end(), [&](const RouteError &e) {
            return e.index == error.index && e.scope == error.scope && e.reason == error.reason;
          }))
        bridge_.rejected.push_back(std::move(error));
  }
  auto &pending = doc_.scene.pendingInlineWarnings;
  // The first tick asks again for what the load could not get, with the
  // session's resolver. The same answer is the same problem, reported once.
  if (!std::exchange(inlinesRetried_, true))
    std::erase_if(pending, [&](const InlineWarning &again) {
      return std::any_of(doc_.inlineWarnings.begin(), doc_.inlineWarnings.end(), [&](const auto &w) {
        return w.kind == again.kind && w.line == again.line && w.inlineDEF == again.inlineDEF &&
               w.detail == again.detail && w.resource.sourceUrl == again.resource.sourceUrl;
      }) || std::any_of(doc_.inlineWarnings.begin(), doc_.inlineWarnings.end(), [&](const auto &w) {
        // A failure inside an Inlined file came with that file in front.
        return w.kind == InlineWarning::Kind::SourceWarning &&
               w.resource.reason == again.resource.reason && w.resource.nodeType == again.resource.nodeType &&
               w.resource.nodeDEF == again.resource.nodeDEF && w.resource.url == again.resource.url &&
               w.resource.sourceUrl == again.resource.sourceUrl && w.detail.ends_with(": " + again.detail);
      });
    });
  doc_.inlineWarnings.insert(doc_.inlineWarnings.end(), pending.begin(),
                             pending.end());
  pending.clear();
  if (scripts_ && browserHandler_)
    for (auto &request : scripts_->takeBrowserRequests()) browserHandler_(std::move(request));
}

bool RuntimeSession::setViewVolumes(std::span<const Mat4> matrices, std::span<const ViewEye> eyes, ClipDepth depth,
                                         std::span<const ViewPixels> pixels) {
  return ctx_.setViewVolumes(matrices, eyes, depth, pixels);
}

extract::RenderDelta RuntimeSession::fullSnapshot(std::optional<std::size_t> view) {
  auto out = extractor_.fullSnapshot(view);
  reportTextureLoads();
  return out;
}

extract::RenderDelta RuntimeSession::delta(std::optional<std::size_t> view) {
  auto out = extractor_.delta(view);
  reportTextureLoads();
  return out;
}

namespace {

// Recover positions from the actual picked edges, never from the first
// occurrence of the leaf. Index each parent once even for a wide set of hits.
using ChildSlots = std::unordered_map<const X3DNode *, PickPathStep>;

void indexPickSlots(ChildSlots &slots, const Scene &scene, const X3DNode *parent) {
  auto remaining = slots.size();
  const auto record = [&](const X3DNode *node, std::string_view field, std::size_t index) {
    auto it = slots.find(node);
    if (it == slots.end() || it->second.node) return;
    it->second = {node, field, index};
    --remaining;
  };
  const auto indexList = [&](std::string_view field, const MFNode &nodes) {
    for (std::size_t i = 0; remaining && i < nodes.size(); ++i)
      record(nodes[i].get(), field, i);
  };
  if (!parent) return indexList({}, scene.rootNodes);
  if (const auto *roots = inlineRoots(scene.expandedInlineScenes, *parent))
    indexList({}, *roots);
  for (const auto &field : parent->fields()) {
    if (!remaining) break;
    if (field.access == core::AccessType::OutputOnly) continue;
    if (field.type == X3DFieldType::SFNode) {
      const FieldRef<SFNode> child(*parent, field);
      if (child) record(child->get(), field.x3dName, 0);
    } else if (field.type == X3DFieldType::MFNode) {
      const FieldRef<MFNode> children(*parent, field);
      if (children) indexList(field.x3dName, *children);
    }
  }
}

// The PROTO instance and the Inline scene that each step down a path enters.
class PathScopes {
public:
  explicit PathScopes(const Scene &scene) : root_(scene), scope_(&scene) {}
  void enter(PickPathStep &step) {
    const auto proto = scope_->expandedSources.find(const_cast<X3DNode *>(step.node));
    if (proto != scope_->expandedSources.end()) step.protoInstance = &proto->second;
    const auto mount = root_.expandedInlineScenes.find(step.node);
    if (mount == root_.expandedInlineScenes.end() || !mount->second) return;
    step.inlineScene = scope_ = mount->second.get();
  }

private:
  const Scene &root_;
  const Scene *scope_;
};

} // namespace

std::vector<PickPathStep> RuntimeSession::itemPath(extract::RenderItemId item) const {
  std::vector<PickPathStep> steps;
  const auto &placement = extractor_.item(item);
  PathScopes scopes(scene());
  const X3DNode *parent = nullptr;
  for (const auto *node : placement.path) {
    // The scene may have changed since the extraction: `node` is read only
    // once it is found below its parent.
    ChildSlots slot{{node, {}}};
    indexPickSlots(slot, scene(), parent);
    auto &step = slot.at(node);
    if (!step.node && !parent && placement.renderedTexture == node && inScene(node)) step.node = node;
    if (!step.node) return {};
    scopes.enter(steps.emplace_back(step));
    parent = node;
  }
  return steps;
}

void RuntimeSession::setPointer(const WindowPointer &pointer) {
  if (!std::isfinite(pointer.x) || !std::isfinite(pointer.y))
    throw std::invalid_argument("pointer position must be finite");
  const auto surface = ctx_.surface();
  const extract::ViewportRegion whole{0, 0, surface.width, surface.height};
  const float x = pointer.x, y = static_cast<float>(surface.height) - pointer.y;
  // Navigation and the pointer ray use the active layer's camera and region.
  const auto steer = [&](const extract::ViewportRegion &region, const Ray &ray) {
    ctx_.setPointerScreen((x - static_cast<float>(region.x)) / static_cast<float>(region.width),
                          (y - static_cast<float>(region.y)) / static_cast<float>(region.height));
    ctx_.setPointer(ray);
  };
  std::vector<PointerState::LayerRay> rays;
  bool steered = false;
  for (const auto &layer : extractor_.layers()) {
    const auto region = extract::viewportRegion(layer.viewport, surface.width, surface.height);
    if (region.empty()) continue;
    float range = 0; // a host projection sets it
    const auto ray = extract::cameraRay(layer.camera, region, x, y, &range);
    if (range == 0) {
      const float depth = -layer.camera.viewMatrix.transformDirection(ray.direction).z;
      range = layer.camera.farLimited && depth > 0 ? layer.camera.farPlane / depth
                                                   : std::numeric_limits<float>::infinity();
    }
    // Rows count down from the top, so the top edge is inside and the bottom one is not.
    const bool inside = x >= static_cast<float>(region.x) && y > static_cast<float>(region.y) &&
                        x < static_cast<float>(region.x + region.width) &&
                        y <= static_cast<float>(region.y + region.height);
    // Outside its viewport a layer keeps the ray for a drag in progress.
    rays.push_back({layer.node, ray, inside && layer.pickable ? range : 0});
    if (!layer.active) continue;
    steer(region, ray);
    steered = true;
  }
  if (!steered) steer(whole, extract::cameraRay(extractor_.camera(), whole, x, y));
  ctx_.setPointerLayerRays(std::move(rays), true);
  ctx_.setPointerModifiers(pointer.modifiers & (kModifierShift | kModifierCtrl | kModifierAlt));
  // The button change is queued with the state so far, presence included.
  ctx_.setPointerPresent(pointer.present);
  ctx_.setPointerButton(pointer.button);
}

RuntimeSession::NavigationState RuntimeSession::navigationState() {
  NavigationState state;
  const auto *info = dynamic_cast<const x3d::nodes::NavigationInfo *>(ctx_.boundNavigationInfo());
  state.offered = offeredNavigationModes(info);
  if (info) {
    state.speed = info->getSpeed();
    const auto &avatar = info->getAvatarSize();
    std::copy_n(avatar.begin(), std::min<std::size_t>(avatar.size(), 3), state.avatarSize);
    state.visibilityLimit = info->getVisibilityLimit();
  }
  if (const auto *vp = ctx_.boundViewpoint()) {
    state.nearDistance = geombounds::getField<float>(*vp, "nearDistance", -1);
    state.farDistance = geombounds::getField<float>(*vp, "farDistance", -1);
    const auto viewpoints = ctx_.sceneViewpoints();
    for (std::size_t i = 0; i < viewpoints.size(); ++i)
      if (viewpoints[i].node == vp) state.boundViewpoint = static_cast<int>(i);
  }
  return state;
}

RuntimeSession::PointerTarget RuntimeSession::pointerTarget() const {
  PointerTarget result;
  if (!ctx_.pointerState().present) return result;
  const auto pick = ctx_.pickPointer();
  if (!pick.hit) return result;
  result.hit = true;
  result.point = pick.point;
  if (ctx_.pointerReservedForNavigation()) return result;
  const auto targets = interactionTargets(pick);
  result.sensor = !targets.sensors.empty();
  result.anchor = targets.anchor &&
                  (!result.sensor || PointingSensorSystem::tiedAnchor(ctx_, pick) == targets.anchor);
  if (result.sensor)
    result.description = geombounds::getField<std::string>(*targets.sensors.front(), "description", {});
  if (result.anchor && result.description.empty())
    result.description = geombounds::getField<std::string>(*targets.anchor, "description", {});
  return result;
}

PickHits RuntimeSession::pickPixel(std::size_t view, float x, float y, std::size_t capacity) const {
  if (!ctx_.viewEye(view)) throw std::out_of_range("view has no eye");
  const auto surface = ctx_.viewSurface(view);
  const auto camera = ctx_.cameraOf(ctx_.activeLayer(), view);
  float range = std::numeric_limits<float>::infinity();
  const auto ray = extract::cameraRay(camera, {0, 0, surface.width, surface.height}, x, y, &range);
  return collectPicks(ray, capacity, view, range);
}

PickHits RuntimeSession::pickAll(std::optional<Ray> ray, std::size_t capacity,
                                 std::optional<std::size_t> view) const {
  return collectPicks(ray, capacity, view, std::numeric_limits<float>::infinity());
}

PickHits RuntimeSession::collectPicks(std::optional<Ray> ray, std::size_t capacity,
                                      std::optional<std::size_t> view, float range) const {
  const auto *selected = view ? ctx_.viewEye(*view) : nullptr;
  if (view && !selected) throw std::out_of_range("view has no eye");
  PickHits result;
  const auto &pointer = ctx_.pointerState();
  if (!ray && !pointer.present) return result;

  // Keep a bounded heap of borrowed placements. Even a sizing call tests
  // every candidate, but only returned hits need paths and feed lookups.
  struct Match {
    PickResult hit;
    const extract::PathKey *path;
    std::size_t order;
  };
  const auto nearer = [](const Match &a, const Match &b) {
    return a.hit.distance != b.hit.distance ? a.hit.distance < b.hit.distance : a.order < b.order;
  };
  std::vector<Match> matches;
  const auto collect = [&](const Ray &bearing, PickLayer layer, float limit) {
    if (!(limit > 0)) return;
    if (selected) {
      if (layer.restrict && layer.layer != ctx_.activeLayer()) return;
      layer = {true, ctx_.activeLayer(), &ctx_.forcedLodLevels(view), layer.picture, layer.pictured};
    }
    result.budgetExceeded |= ctx_.visitPicks(bearing, layer, view,
        [&](PickResult hit, const extract::PathKey &path, std::size_t order) {
          if (!std::isfinite(hit.distance) || hit.distance > limit) return limit;
          ++result.total;
          if (!capacity) return limit;
          Match match{std::move(hit), &path, order};
          if (matches.size() == capacity) {
            if (!nearer(match, matches.front())) return limit;
            std::pop_heap(matches.begin(), matches.end(), nearer);
            matches.pop_back();
          }
          matches.push_back(std::move(match));
          std::push_heap(matches.begin(), matches.end(), nearer);
          return limit;
        });
  };
  if (ray || pointer.layerRays.empty()) {
    PickLayer all;
    if (!ray) {
      all.picture = pointer.picture.get();
      all.pictured = pointer.pictured;
    }
    collect(ray ? *ray : pointer.ray, all, range);
  } else {
    for (auto it = pointer.layerRays.rbegin(); it != pointer.layerRays.rend(); ++it) {
      collect(it->ray, {true, it->layer, nullptr, it->picture.get(), it->layer}, it->pickDistance);
      if (result.total) break;
    }
  }

  std::sort_heap(matches.begin(), matches.end(), nearer);
  // Only retain slots for returned paths, even with millions of siblings.
  std::unordered_map<const X3DNode *, ChildSlots> slots;
  for (const auto &match : matches) {
    const X3DNode *parent = nullptr;
    for (const auto *node : *match.path) {
      slots[parent].try_emplace(node);
      parent = node;
    }
  }
  for (auto &[parent, children] : slots) indexPickSlots(children, scene(), parent);

  result.hits.reserve(matches.size());
  for (auto &match : matches) {
    auto &hit = result.hits.emplace_back();
    static_cast<PickResult &>(hit) = std::move(match.hit);
    hit.path = *match.path;
    hit.budgetExceeded = result.budgetExceeded;
    if (const auto item = extractor_.placement(hit.path)) hit.itemId = *item;

    PathScopes scopes(scene());
    const X3DNode *parent = nullptr;
    hit.steps.reserve(hit.path.size());
    for (const auto *node : hit.path) {
      scopes.enter(hit.steps.emplace_back(slots.at(parent).at(node)));
      parent = node;
    }
  }
  return result;
}

void RuntimeSession::revalidateShaders() {
  if (const auto shaders = ctx_.findSystem<ShaderSystem>()) shaders->revalidate();
}

std::span<const InlineWarning> RuntimeSession::newInlineWarnings(std::size_t &cursor) const {
  const auto &all = doc_.inlineWarnings;
  const std::size_t from = std::min(cursor, all.size());
  cursor = all.size();
  return {all.data() + from, all.size() - from};
}

const std::vector<extract::ResourceDiagnostic> & RuntimeSession::anchorDiagnostics() const {
  if (const auto *anchors = ctx_.findSystem<AnchorSystem>())
    return anchors->resourceDiagnostics();
  static const std::vector<extract::ResourceDiagnostic> empty;
  return empty;
}

RuntimeSession::RuntimeSession(X3DDocument doc, SessionOptions options)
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
  parseLimits_ = options.parseLimits;
  parseLimits_.budget = {};
  const codec::LoadLimitsScope loadLimits(parseLimits_);
  // The standard runtime and interaction take these by move; Scripts fetch
  // through the same host callbacks.
  extract::AssetResolver scriptResolver =
      options.scripts.resolver ? std::move(options.scripts.resolver)
                               : options.assetResolver;
  extract::AssetResolverWithBase scriptResolverWithBase =
      options.scripts.resolver ? nullptr : options.assetResolverWithBase;
  const std::string scriptBase = options.baseUrl;
  codec::ProtoDeclarationResolver scriptProtoResolver;
  if (options.meshOptions.fontMetrics || options.meshOptions.fontShaper)
    ctx_.setTextBoundsMetrics(options.meshOptions.fontMetrics, options.meshOptions.fontShaper);
  ctx_.setPickMeshLimit(options.meshOptions.maxSceneVertices);
  ctx_.browser() = std::move(options.browser);
  ctx_.startAt(options.startTime);
  auto build = ctx_.buildForSession(doc_.scene, options.scripts.worldUrl, budget_);
  bridge_ = std::move(build.bridge);
  // Keep the captured order only through attachment. A later full snapshot
  // must see even direct edits to the document made after create returns.
  const detail::SceneNodeListScope nodeList(doc_.scene, ctx_, std::move(build.order));
  if (options.standardRuntime) {
    auto resolver = std::move(options.protoResolver);
    if (!resolver && options.assetResolver)
      resolver = x3d::codec::assetResolversFrom(options.assetResolver).proto;
    // The document loader resolves each url against its document's base.
    scriptProtoResolver = resolver || !options.assetResolverWithBase
        ? resolver
        : x3d::codec::assetResolversFrom([fetch = options.assetResolverWithBase](
              const std::string &url, extract::AssetKind kind) { return fetch(url, kind, ""); }).proto;
    attachStandardRuntime(doc_.scene, ctx_, std::move(options.assetResolver),
                          std::move(options.inlineResolver),
                          options.baseUrl,
                          // The shader system shares linked programs between
                          // §31 events and extraction.
                          options.meshOptions.shaders,
                          std::move(options.assetResolverWithBase));
    createdText_ = {scriptProtoResolver, options.baseUrl};
    // Inline updates may remove or mount a source before it is polled.
    ctx_.addSystem(std::make_shared<PendingExternSystem>(doc_, std::move(resolver), options.baseUrl));
    // §9.4.3: with a texture resolver, a LoadSensor's texture loads when it
    // decodes, through the extractor's memo, not when its bytes arrive.
    if (auto loads = ctx_.findSystem<LoadSensorSystem>())
      loads->setTextureDecodeProbe(
          [this](const std::shared_ptr<X3DNode> &texture, const std::string &url) {
            return extractor_.probeTextureDecode(texture, url);
          });
  }
  if (options.standardRuntime)
    if (auto text = ctx_.findSystem<TextSystem>())
      text->setFontMetrics(ctx_.scopedFonts(options.meshOptions.fontMetrics),
                           ctx_.scopedFonts(options.meshOptions.fontShaper));
  if (options.standardRuntime)
    if (auto dis = ctx_.findSystem<DisSystem>()) {
      dis->setOptions(options.disOptions);
      if (options.disNetwork) dis->setNetwork(std::move(options.disNetwork));
    }
  physics_ = attachPhysics(doc_.scene, ctx_, std::move(options.physics));
  nav_ = attachInteraction(doc_.scene, ctx_, options.interaction,
                           std::move(options.anchorActivationHandler),
                           std::move(options.baseUrl));
  if (auto *anchors = ctx_.findSystem<AnchorSystem>())
    anchors->setAnchorCandidateHandler(std::move(options.anchorCandidateHandler));
  for (auto &system : options.systems) {
    if (!system) continue;
    detail::forEachLiveNode(doc_.scene, ctx_, [&](X3DNode *n) { system->attach(n, ctx_); });
    ctx_.addSystem(std::move(system));
  }
  extractor_.configureTextureRefresh();
  if (!options.scripts.engines.empty()) {
    auto &so = options.scripts;
    scripts_ = std::make_shared<ScriptSystem>(
        so.engines.front(), std::move(so.browserName),
        std::move(so.browserVersion), std::move(scriptResolver));
    if (scriptResolverWithBase)
      scripts_->setResolverWithBase(std::move(scriptResolverWithBase), scriptBase);
    else
      scripts_->setBaseUrl(scriptBase);
    scripts_->setTickBudget(so.tickBudget);
    scripts_->setScene(&doc_.scene);
    scripts_->setDocument(&doc_);
    scripts_->setProtoResolver(createdText_.protos);
    scripts_->setWorldUrl(std::move(so.worldUrl));
    browserHandler_ = std::move(so.browserHandler);
    scripts_->acceptBrowserRequests(bool(browserHandler_));
    for (std::size_t i = 1; i < so.engines.size(); ++i)
      scripts_->addEngine(so.engines[i]);
    if (so.sceneFactory)
      scripts_->setSceneFactory(std::move(so.sceneFactory));
    // Registered last but run first: addScriptSystem puts its §29.2.5
    // prepareEvents ahead of every other System.
    ScriptSystem::attachTo(scripts_, doc_.scene, ctx_);
    // Without Scripts of its own the session leaves this to the first tick, as
    // the host may still attach some.
    ctx_.sendInitialBinds([this] { scripts_->runEventsProcessed(ctx_); });
  }
}

extract::MeshBuildOptions RuntimeSession::withBudget(extract::MeshBuildOptions mesh,
                                                     const Budget &budget) {
  if (!mesh.budget.active()) mesh.budget = budget;
  return mesh;
}

} // namespace x3d::runtime
