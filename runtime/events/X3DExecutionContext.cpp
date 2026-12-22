// Context lifetime, scene capture, spatial indexes and bindable nodes.

#include "execution_context/X3DExecutionContextDetail.hpp"
#include "CycleBreaker.hpp"
#include "FieldRead.hpp"
#include "GeoNodes.hpp"
#include "GeometryFields.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
#include "SceneEdge.hpp"
#include "UnitConversion.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/GeoViewpoint.hpp"
#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <charconv>
#include <exception>
#include <memory_resource>
#include <stdexcept>
#include <typeinfo>

namespace x3d::runtime {

using execution_context_detail::canCaptureUnits;

namespace {

std::string viewpointFragment(std::string_view url) {
  const auto hash = url.find('#');
  if (hash == std::string_view::npos) return {};
  const auto encoded = url.substr(hash + 1);
  std::string name;
  name.reserve(encoded.size());
  for (std::size_t i = 0; i < encoded.size(); ++i) {
    if (encoded[i] != '%') {
      name.push_back(encoded[i]);
      continue;
    }
    if (encoded.size() - i < 3) return {};
    unsigned byte = 0;
    const char *begin = encoded.data() + i + 1;
    const auto result = std::from_chars(begin, begin + 2, byte, 16);
    if (result.ec != std::errc{} || result.ptr != begin + 2) return {};
    name.push_back(static_cast<char>(byte));
    i += 2;
  }
  return name;
}

} // namespace

X3DExecutionContext::State::State(const std::shared_ptr<const geo::GeoProjection> &projection,
                                  extract::nurbs::NurbsWeightMode weightMode)
    : transforms_(projection), pick_(projection, weightMode) {}

X3DExecutionContext::X3DExecutionContext()
    : geoProjection_(geo::builtinProjectionOwner()),
      authorFields_(std::make_shared<DynamicFieldStore>()),
      state_(std::make_unique<State>(geoProjection_, extract::nurbs::NurbsWeightMode::Premultiplied)),
      transforms_(state_->transforms_), bounds_(state_->bounds_), pick_(state_->pick_) {
  installFieldWriteObserver();
}

X3DExecutionContext::X3DExecutionContext(std::shared_ptr<DynamicFieldStore> fields,
                                         std::shared_ptr<const geo::GeoProjection> projection,
                                         extract::nurbs::NurbsWeightMode weightMode)
    : geoProjection_(projection ? std::move(projection) : geo::builtinProjectionOwner()),
      authorFields_(std::move(fields)), authorOwnerFixed_(true),
      state_(std::make_unique<State>(geoProjection_, weightMode)),
      transforms_(state_->transforms_), bounds_(state_->bounds_), pick_(state_->pick_) {
  state_->pick_.setForcedLodLevels(&state_->forcedLodLevels_);
  installFieldWriteObserver();
}

X3DExecutionContext::~X3DExecutionContext() {
  if (!retireCallbacks()) std::terminate();
}

std::function<bool()> X3DExecutionContext::callbackLease() const {
  return callbacks_.guardOr([] { return true; }, false);
}

const geo::GeoProjection &X3DExecutionContext::geoProjection() const {
  return *geoProjection_;
}

extract::nurbs::NurbsWeightMode X3DExecutionContext::nurbsWeightMode() const {
  return pick_.nurbsWeightMode();
}

DynamicFieldStore & X3DExecutionContext::authorFields() const {
  authorOwnerFixed_ = true;
  return *authorFields_;
}

void X3DExecutionContext::bindSceneAuthorFields(const Scene &scene) {
  if (!scene.authorFields) throw std::invalid_argument("null Scene author-field owner");
  if (authorFields_ == scene.authorFields) { authorOwnerFixed_ = true; return; }
  if (authorOwnerFixed_ || authorFields_->entryCount() != 0 ||
      tickGeneration_ != 0 || !cascade_.pending_.empty())
    throw std::logic_error("execution context already has another author-field owner");
  authorFields_ = scene.authorFields;
  cascade_.bindAuthorFields(authorFields_);
  authorOwnerFixed_ = true;
}

bool X3DExecutionContext::retireCallbacks() noexcept {
  if (!callbacks_.canRetire() || !state_->bindings_.canRetireCallbacks()) return false;
  {
    auto invocation = callbacks_.enter();
    flushDetachedNodes();
    if (!scriptShutdown_.empty()) {
      // Events still queued would never have been delivered, and a host may
      // already have destroyed their nodes: drop them, then deliver only what
      // shutdown() sends (its outputs and directOutput events) while every
      // System can still take them (§29.2.3).
      cascade_.pending_.clear();
      for (const auto &shutdown : scriptShutdown_) shutdown();
      scriptShutdown_.clear();
      try {
        cascade_.process();
      } catch (...) {
        // Teardown cannot report a failed delivery; the context is going away.
      }
    }
  }
  (void)callbacks_.retire();
  (void)state_->bindings_.retireCallbacks();
  return true;
}

bool X3DExecutionContext::callbacksIdle() const {
  return callbacks_.canRetire() && !callbacks_.retired();
}

void X3DExecutionContext::markSceneTopologyChanged() {
  ++sceneTopologyRevision_;
  state_->discardParents();
}

std::uint64_t X3DExecutionContext::sceneTopologyRevision() const {
  return sceneTopologyRevision_;
}

void X3DExecutionContext::buildSceneGraph(Scene &scene) {
  buildSceneGraph(scene, {});
}

void X3DExecutionContext::buildSceneGraph(Scene &scene, std::string_view worldUrl) {
  initializeSceneGraph(scene, worldUrl, false);
}

std::vector<X3DNode *> X3DExecutionContext::initializeSceneGraph(
    Scene &scene, std::string_view worldUrl, bool forSession) {
  state_->forcedLodLevels_.clear();
  for (auto &view : views_) view.levels.clear();
  protoOutputs_.clear();
  bindSceneAuthorFields(scene);
  scene_ = &scene;
  cascade_.removed_.clear();
  InitialTree tree;
  tree.reusable = forSession;
  auto ordered = indexSceneTree(scene, tree);
  state_->bindings_.setLayerResolver([this](const X3DNode *n) { return layerOf(n); },
                                     [this] { return activeLayer(); });
  state_->bindings_.setViewpointSelectionResolver(
      [this] { return cascade_.deliveringViewpointSelection(); },
      [this](X3DNode *node) {
        if (!viewpointRetainsOffsets(node)) setViewpointOffset(node, ViewpointOffset{});
      });
  const auto name = viewpointFragment(worldUrl);
  const auto initialViewpoint = name.empty() ? nullptr : scene.resolve(name);
  state_->bindings_.enrollScene(scene,
      [this](X3DNode *n, const std::string &f, std::any v) {
        if (f != "isBound") {
          postPhysicalEvent(n, f, std::move(v));
          return;
        }
        // A stack can move twice before its first output drains. Keep
        // stack membership current and publish its value at delivery, once
        // per timestamp. Any later stack transition still updates readback.
        if (postPhysicalEvent(n, f, {}) == FieldWriteResult::Ok)
          findField(*n, f)->set(*n, v);
      },
      [this] { return now(); },
      [this](BindTransition transition) {
        if (transition == BindTransition::Push && cascade_.deliveringViewpointUrlBind()) {
          const auto *nav = dynamic_cast<const x3d::nodes::NavigationInfo *>(boundNavigationInfo());
          const auto types = nav ? nav->getType() : MFString{};
          const bool restricted = std::find(types.begin(), types.end(), "ANY") == types.end() &&
              std::any_of(types.begin(), types.end(), [](const std::string &type) {
                return type == "WALK" || type == "FLY" || type == "EXAMINE" || type == "NONE";
              });
          transition = restricted ? BindTransition::UrlJump : BindTransition::UrlPush;
        }
        state_->viewpointMarks_.setPendingBind(transition);
      },
      [this](const X3DNode *n) { return isStaticDescendant(n); },
      initialViewpoint.get(), ordered.empty() || !tree.bindables ? nullptr : &*tree.bindables);
  state_->bindings_.bindDefaults();
  state_->pick_.build(scene);
  state_->vpWorldValid_ = false;
  return ordered;
}

std::vector<X3DNode *> X3DExecutionContext::indexSceneTree(Scene &scene, InitialTree &tree) {
  captureSceneNodes(scene, &tree);
  indexProtoInterfaces(scene);
  const auto *placements = tree.placements.empty() ? nullptr : &tree.placements;
  state_->transforms_.buildInitialIndex(scene, placements);
  state_->bounds_.buildInitialBounds(scene, transforms_, placements);
  state_->layersValid_ = false;
  // Layer zero and session attachment use the same preorder as membership.
  std::vector<X3DNode *> ordered;
  if (placements && tree.reusable && scene.expandedSources.empty() &&
      scene.expandedInlines.empty() && state_->protoPeerPlacements_.empty()) {
    ordered.reserve(placements->size());
    for (const auto &entry : *placements) ordered.push_back(entry.node.get());
    if (std::none_of(scene.rootNodes.begin(), scene.rootNodes.end(),
                     [](const auto &root) { return layering::isLayerSet(root.get()); })) {
      state_->layers_.buildLayerZero(ordered);
      layersTopology_ = sceneTopologyRevision_;
      state_->layersValid_ = true;
    }
  }
  return ordered;
}

void X3DExecutionContext::refreshSceneTopology(Scene &scene) {
  bindSceneAuthorFields(scene);
  normalizeRuntimeUnits(scene);
  captureSceneNodes(scene);
  indexProtoInterfaces(scene);
  state_->transforms_.buildIndex(scene);
  state_->bounds_.buildBounds(scene, transforms_);
  state_->layersValid_ = false;
  state_->pick_.build(scene);
  state_->vpWorldValid_ = false;
}

namespace {
// Generated slots provide a borrowed view. Only synthesized slots need a
// FieldRef to own a boxed value while the child is visited.
template<class T, class Visit>
void visitFieldValue(const X3DNode &node, const FieldInfo &field, Visit &&visit) {
  if (field.view) {
    if (const T *value = fieldPtr<T>(node, field)) visit(*value);
  } else if (const FieldRef<T> value(node, field); value) {
    visit(*value);
  }
}

// Identity conversions only mark authored scalar fields. Read child slots in
// the same field-table pass; extensions without a borrowed view still use get.
template<class Visit>
void visitUnitlessFields(Scene &scene, const SFNode &node, Visit &&visit) {
  for (const auto &field : node->fields()) {
    if (field.type == X3DFieldType::SFNode) {
      visitFieldValue<SFNode>(*node, field, [&](const SFNode &child) {
        if (child) visit(field, child);
      });
    } else if (field.type == X3DFieldType::MFNode) {
      visitFieldValue<MFNode>(*node, field, [&](const MFNode &children) {
        for (const auto &child : children)
          if (child) visit(field, child);
      });
    } else if (field.get && field.set && scene.authoredScalarFields.contains(node, field.x3dName)) {
      scene.normalizedUnitFields.record(node, field.x3dName);
    }
  }
}

// PROTO expansion records each body and IS field's source units, usually none.
// Only an actual UNIT statement makes any conversion other than identity.
bool identityFieldUnits(const Scene &scene) {
  return std::ranges::all_of(scene.unitFieldSources, [](const auto &node) {
    return std::ranges::all_of(node.second, [](const auto &field) { return field.second.empty(); });
  });
}

bool hasImplicitUnits(const Scene &scene) {
  return scene.sourceUnits.empty() && scene.expandedInlineScenes.empty() &&
         identityFieldUnits(scene);
}

// Custom fields, text measurement and geographic projections can call host
// code between membership capture and the route bridge.
bool reusableType(const X3DNode &node) {
  const auto name = node.nodeTypeName();
  const auto builtin = nodes::createX3DNode(name);
  const auto *generated = builtin.get();
  return generated && typeid(*generated) == typeid(node) && name != "Text" &&
         name != "EspduTransform" && !name.starts_with("Geo");
}
} // namespace

// In a flat mount each implicit edge enters exactly one source document.
// Nested indexes, substituted geometry and peers need the general source walk.
bool execution_context_detail::canCaptureUnits(const Scene &scene) {
  if (scene.expandedInlineScenes.empty()) return hasImplicitUnits(scene);
  if (!scene.sourceUnits.empty() || !identityFieldUnits(scene) ||
      !scene.expandedInlines.empty() || !scene.protoPeerNodes.empty()) return false;
  for (const auto &[node, child] : scene.expandedInlineScenes)
    if (!node || node->nodeTypeName() != "Inline" || !child || !hasImplicitUnits(*child) ||
        !child->protoPeerNodes.empty() || !child->expandedSources.empty() ||
        !child->expandedInlines.empty()) return false;
  return true;
}

void X3DExecutionContext::normalizeBridgeUnits(Scene &scene) {
  if (!hasImplicitUnits(scene)) {
    normalizeRuntimeUnits(scene);
    return;
  }
  // buildFrom also accepts a directly edited graph. Inspect its current roots
  // and fields, including nodes outside this context's previous membership.
  std::pmr::monotonic_buffer_resource arena;
  std::pmr::unordered_set<const X3DNode *> seen(&arena);
  seen.reserve(scene.rootNodes.size() + scene.protoPeerNodes.size());
  const auto walk = [&](auto &self, const SFNode &node, std::size_t depth) -> void {
    if (!node || depth >= kMaxNestingDepth || !seen.insert(node.get()).second) return;
    visitUnitlessFields(scene, node, [&](const FieldInfo &, const SFNode &child) {
      self(self, child, depth + 1);
    });
  };
  for (const auto &root : scene.rootNodes) walk(walk, root, 0);
  for (const auto &peer : scene.protoPeerNodes) walk(walk, peer, 0);
}

// Capture a DAG with implicit (identity) units. A visited node without a completed
// reference is an ancestor on the current path. On a back-edge or depth limit,
// let the iterative cycle breaker repair the graph before indexing it.
bool X3DExecutionContext::captureUnitlessSubtree(Scene &scene, const SFNode &node,
                                                const X3DNode *parent, std::size_t depth,
                                                InitialTree &tree, const X3DNode *mount) {
  if (!node) return true;
  if (depth >= kMaxNestingDepth) return false;
  if (tree.incremental) {
    const auto &n = *node;
    if (tree.checkedTypes.insert(&typeid(n)).second &&
        (!reusableType(n) || hasNodeKind(&n, kKindLayerSet | kKindRenderedTexture |
                                           kKindInline | kKindStaticGroup))) return false;
  }
  if (!sceneNodes_.insert(node.get()).second) {
    tree.spatialForest = false;
    return !tree.incremental && state_->nodeRefs_.contains(node.get());
  }
  tree.order.push_back(node.get());
  if (tree.spatialForest) tree.placements.push_back({node, parent, mount});
  bool acyclic = true;
  visitUnitlessFields(scene, node, [&](const FieldInfo &field, const SFNode &child) {
    // Named and reported nodes require the spatial walk's order and filters.
    const SceneEdge edge = sceneEdge(*node, field);
    if (edge == SceneEdge::Named || edge == SceneEdge::Reported) tree.spatialForest = false;
    if (acyclic) acyclic = captureUnitlessSubtree(scene, child, node.get(), depth + 1, tree, mount);
  });
  // Match forEachSceneChild order but record unit marks in the source Scene.
  if (acyclic && !scene.expandedInlineScenes.empty()) {
    auto mount = scene.expandedInlineScenes.find(node);
    if (mount != scene.expandedInlineScenes.end()) {
      ++tree.mounts;
      Scene &source = *mount->second;
      for (const auto &root : source.rootNodes)
        if (!captureUnitlessSubtree(source, root, node.get(), depth + 1, tree, node.get())) return false;
    }
  }
  if (acyclic) state_->nodeRefs_.emplace(node.get(), node);
  return acyclic;
}

// Install ownership in traversal order while the strong references are at hand.
// Bindables retain preorder. RenderedTexture scene fields require the
// field-aware binding walk to exclude their private content.
void X3DExecutionContext::attachTreeOwners(InitialTree &tree) {
  cascade_.frozen_.clear();
  for (const auto &placement : tree.placements) {
    const auto &node = placement.node;
    attachedOwners_.try_emplace(node.get(), node);
    const X3DNode &n = *node;
    if (tree.reusable && tree.checkedTypes.insert(&typeid(n)).second)
      tree.reusable = reusableType(n);
    const auto kinds = nodeKind(&n);
    if (kinds & kKindStaticGroup) freezeStaticChildren(&n, cascade_.frozen_);
    if (kinds & kKindRenderedTexture) tree.bindables.reset();
    if (tree.bindables && (kinds & kKindBindable)) tree.bindables->push_back(node.get());
  }
}

void X3DExecutionContext::captureSceneNodes(Scene &scene, InitialTree *initialTree) {
  inlineScenes_ = scene.expandedInlineScenes;
  state_->discardParents();
  bool captured = false;
  std::vector<X3DNode *> refreshed;
  auto &order = initialTree ? initialTree->order : refreshed;
  if (initialTree) {
    // Inline and PROTO sources can use different units. Node-valued author
    // fields hold live nodes outside the edges this capture follows; other
    // author fields add no edges and cost the general walk nothing.
    if ((initialTree->mounting || (sceneNodes_.empty() && state_->nodeRefs_.empty())) &&
        retainedNodes_.empty() && !authorFields_->hasNodeFields() && canCaptureUnits(scene)) {
      sceneNodes_.clear();
      state_->nodeRefs_.clear();
      // URL provenance already has one entry per parsed node, including
      // mounted content. It is a size hint only, never a membership test.
      const auto hint = std::max(scene.rootNodes.size() + scene.protoPeerNodes.size(),
                                 std::min(scene.nodeBaseUrls.size(), kMaxGraphWalkVisits));
      sceneNodes_.reserve(hint);
      state_->nodeRefs_.reserve(hint);
      order.reserve(hint);
      initialTree->spatialForest = scene.protoPeerNodes.empty();
      if (initialTree->spatialForest) initialTree->placements.reserve(hint);
      const auto capture = [&](const SFNode &root) {
        return captureUnitlessSubtree(scene, root, nullptr, 0, *initialTree);
      };
      captured = std::all_of(scene.rootNodes.begin(), scene.rootNodes.end(), capture) &&
                 std::all_of(scene.protoPeerNodes.begin(), scene.protoPeerNodes.end(), capture) &&
                 initialTree->mounts == scene.expandedInlineScenes.size() &&
                 (initialTree->mounts == 0 || initialTree->spatialForest);
      if (!captured || !initialTree->spatialForest) initialTree->placements.clear();
    }
    if (!captured) {
      normalizeRuntimeUnits(scene);
      if (!initialTree->mounting) breakContainmentCycles(scene);
    }
  }
  sceneGraphBuilt_ = true;
  sceneRoots_.clear();
  sceneRoots_.reserve(scene.rootNodes.size() + scene.protoPeerNodes.size());
  for (const auto &root : scene.rootNodes) sceneRoots_.push_back(root);
  for (const auto &peer : scene.protoPeerNodes) sceneRoots_.push_back(peer);
  if (!captured) {
    sceneNodes_.clear();
    state_->nodeRefs_.clear();
    order.clear();
    for (const auto &root : sceneRoots_)
      if (const auto node = root.lock()) collectSubtreeRefs(node, sceneNodes_, state_->nodeRefs_, order);
  }
  for (const auto &node : retainedNodes_) collectSubtreeRefs(node, sceneNodes_, state_->nodeRefs_, order);
  if (attachedOwners_.size() < state_->nodeRefs_.size()) attachedOwners_.reserve(state_->nodeRefs_.size());
  indexStaticInstancePeers(scene);
  if (initialTree && !initialTree->placements.empty() && retainedNodes_.empty()) {
    if (!initialTree->mounting && initialTree->reusable) initialTree->bindables.emplace();
    attachTreeOwners(*initialTree);
  } else {
    for (auto *node : order)
      if (auto owner = sceneNodeRef(node)) attachedOwners_.try_emplace(node, std::move(owner));
    rebuildStaticMembership(sceneNodes_);
  }
  std::unordered_set<const X3DNode *> unattached;
  for (const auto *node : pendingDirty_.changedNodes())
    if (!sceneNodes_.count(node)) unattached.insert(node);
  pendingDirty_.removeNodes(unattached);
}

const layering::LayerIndex & X3DExecutionContext::layerIndex() const {
  if (!state_->layersValid_ || layersTopology_ != sceneTopologyRevision_) {
    std::vector<const X3DNode *> roots;
    for (const auto &weak : sceneRoots_)
      if (auto root = weak.lock()) roots.push_back(root.get());
    state_->layers_.build(roots, orderedProtoPeers(), inlineScenes());
    layersTopology_ = sceneTopologyRevision_;
    state_->layersValid_ = true;
  }
  return state_->layers_;
}

const X3DNode *X3DExecutionContext::layerOf(const X3DNode *n) const {
  return layerIndex().layerOf(n);
}

const X3DNode *X3DExecutionContext::activeLayer() const {
  return layering::activeLayer(layerIndex().layerSet());
}

X3DNode *X3DExecutionContext::boundBindable(const std::string &category) const {
  return state_->bindings_.bound(category);
}

X3DNode *X3DExecutionContext::boundBindable(const std::string &category, const X3DNode *layer) const {
  return state_->bindings_.bound(category, layer);
}

X3DNode *X3DExecutionContext::boundViewpoint() const { return state_->bindings_.bound("Viewpoint"); }

X3DNode *X3DExecutionContext::boundViewpoint(const X3DNode *layer) const {
  return state_->bindings_.bound("Viewpoint", layer);
}

void X3DExecutionContext::removeBoundNode(X3DNode *node) { state_->bindings_.removeNode(node); }

X3DNode *X3DExecutionContext::boundNavigationInfo() const {
  return state_->bindings_.bound("NavigationInfo");
}

X3DNode *X3DExecutionContext::boundNavigationInfo(const X3DNode *layer) const {
  return state_->bindings_.bound("NavigationInfo", layer);
}

X3DNode *X3DExecutionContext::boundBackground() const { return state_->bindings_.bound("Background"); }

X3DNode *X3DExecutionContext::boundBackground(const X3DNode *layer) const {
  return state_->bindings_.bound("Background", layer);
}

X3DNode *X3DExecutionContext::boundFog() const { return state_->bindings_.bound("Fog"); }

X3DNode *X3DExecutionContext::boundFog(const X3DNode *layer) const {
  return state_->bindings_.bound("Fog", layer);
}

bool X3DExecutionContext::postViewpointSelection(X3DNode *node) {
  if (!dynamic_cast<const x3d::nodes::X3DViewpointNode *>(node) ||
      removedNode(node) || isStaticDescendant(node)) return false;
  cascade_.postViewpointSelection(node);
  return true;
}

bool X3DExecutionContext::bindViewpointFragment(const X3DNode *source,
                                                const std::string &fragment) {
  if (!scene_ || fragment.size() < 2 || fragment.front() != '#') return false;
  const std::string name = viewpointFragment(fragment);
  if (name.empty()) return false;
  const auto scopeOf = [&](const X3DNode *node) {
    if (scene_->expandedInlineScenes.empty()) return scene_;
    std::vector<const X3DNode *> parents; // nearest parent first
    pick_.worldOf(node, &parents);
    for (const X3DNode *parent : parents) {
      const auto child = scene_->expandedInlineScenes.find(parent);
      if (child != scene_->expandedInlineScenes.end() && child->second)
        return static_cast<const Scene *>(child->second.get());
    }
    return scene_;
  };
  const Scene *scope = scopeOf(source);
  const auto bind = [&](X3DNode *node) {
    if (!dynamic_cast<x3d::nodes::X3DViewpointNode *>(node) ||
        removedNode(node) || isStaticDescendant(node))
      return false;
    cascade_.postViewpointUrlBind(node);
    return true;
  };
  if (auto named = scope->resolve(name)) return bind(named.get());
  // Programmatic scenes may use setDEF without populating Scene::defs.
  for (const X3DNode *layer : layerIndex().layers())
    for (X3DNode *candidate : state_->bindings_.enrolled("Viewpoint", layer))
      if (candidate->getDEF() == name && scopeOf(candidate) == scope) return bind(candidate);
  return false;
}

Mat4 X3DExecutionContext::boundViewpointWorldPose() const {
  X3DNode *vp = boundViewpoint();
  if (!vp) return Mat4::identity();
  const Mat4 pose = viewpointLocalPose(*vp);
  // worldOf walks the scene to find the viewpoint's first path; camera
  // queries come many times per tick (every pick, every Switch/LOD/Billboard
  // consumer). Hold the result until one of its transform ancestors is written,
  // the binding changes, or the topology does.
  const std::uint64_t topology = sceneTopologyRevision();
  if (!state_->vpWorldValid_ || state_->vpWorldNode_ != vp || state_->vpWorldTopology_ != topology) {
    state_->vpWorld_ = pick_.worldOf(vp, &state_->vpWorldAncestors_);
    state_->vpWorldNode_ = vp;
    state_->vpWorldTopology_ = topology;
    state_->vpWorldValid_ = true;
  }
  return state_->vpWorld_ * pose;
}

Mat4 X3DExecutionContext::viewpointLocalPose(const X3DNode &vp) const {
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

} // namespace x3d::runtime
