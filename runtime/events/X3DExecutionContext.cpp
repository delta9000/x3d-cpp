// X3DExecutionContext.cpp — out-of-line definitions for X3DExecutionContext.hpp.
// Route graph, event cascade, active-node registry and clock.

#include "X3DExecutionContext.hpp"
#include "BindingSystem.hpp"
#include "BoundsSystem.hpp"
#include "CycleBreaker.hpp"
#include "NavigationMode.hpp"
#include "UnitConversion.hpp"
#include "NodeKind.hpp"
#include "AppearanceFieldTypes.hpp"
#include "x3d/nodes/AcousticProperties.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/X3DTexture2DNode.hpp"
#include "x3d/nodes/X3DTextureProjectorNode.hpp"
#include "X3DEventCascade.hpp"
#include "X3DScene.hpp"
#include "X3DProtoExpand.hpp"

#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "FieldValue.hpp"
#include "FieldValueIO.hpp"
#include "HAnimFieldConstraints.hpp"
#include "HAnimJointPlacement.hpp"
#include "HAnimMotionLayout.hpp"
#include "InlineExpand.hpp"
#include "LODSelection.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "NavigationSystem.hpp"
#include "PickSystem.hpp"
#include "RecursionLimits.hpp"
#include "SceneExtractor.hpp"
#include "SoundFieldConstraints.hpp"
#include "TransformSensorTarget.hpp"
#include "TransformSystem.hpp"
#include "ViewDependentSystem.hpp"

#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/GeoViewpoint.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimHumanoid.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/HAnimMotion.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/LineProperties.hpp"
#include "x3d/nodes/NavigationInfo.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/StaticGroup.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/TransformSensor.hpp"
#include "x3d/nodes/Viewpoint.hpp"
#include "x3d/nodes/X3DFontStyleNode.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory_resource>
#include <stdexcept>
#include <typeinfo>
#include <unordered_map>
#include <variant>

namespace x3d::runtime {

bool EventCascade::normalizeEnumList(const X3DNode &node, const FieldInfo &field, std::any &value) {
  const auto *list = std::any_cast<MFString>(&value);
  if (!list || field.type != X3DFieldType::MFEnum) return true;
  auto wire = x3d::codec::enumInputTokens(x3d::codec::formatValue(X3DFieldType::MFString, value),
                                        node.nodeTypeName(), field.x3dName);
  // The token setter accepts several separators, but one X3D MFString
  // element must stay one token. Only codec field defaults may replace an
  // empty element, such as FontStyle.justify's two default axes.
  if (!std::ranges::equal(*list, parseEnumTokens(wire), [](const auto &item, const auto &token) {
        return item.empty() || item == token;
      }))
    return false;
  value = std::move(wire);
  return true;
}

const std::string &EventCascade::normalizedEnumInput(const X3DNode &node, const FieldInfo &field,
                                                    const std::string &tokens,
                                                    std::string &normalized) {
  if (field.x3dName != "justify" || tokens.find("\"\"") == std::string::npos)
    return tokens;
  normalized = x3d::codec::enumInputTokens(tokens, node.nodeTypeName(), field.x3dName);
  return normalized;
}

namespace {

// Copy-on-write: a dispatch in progress holds a snapshot (a second
// reference), and only then does a registration copy the list. Otherwise
// it is changed in place, so registering n listeners costs O(n), not O(n^2).
template <class T> T &writable(std::shared_ptr<T> &p) {
  if (p.use_count() > 1) p = std::make_shared<T>(*p);
  return *p;
}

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

struct X3DExecutionContext::InitialTree {
  bool spatialForest = true;
  bool mounting = false;
  bool incremental = false;
  bool reusable = false;
  std::unordered_set<const std::type_info *> checkedTypes;
  std::size_t mounts = 0;
  std::vector<SceneTreeEntry> placements;
  std::optional<std::vector<X3DNode *>> bindables;
  std::vector<X3DNode *> order;
};

const char * fieldWriteResultName(FieldWriteResult r) {
  switch (r) {
  case FieldWriteResult::Ok:           return "Ok";
  case FieldWriteResult::NullNode:     return "NullNode";
  case FieldWriteResult::DetachedNode: return "DetachedNode";
  case FieldWriteResult::UnknownField: return "UnknownField";
  case FieldWriteResult::NotWritable:  return "NotWritable";
  case FieldWriteResult::TypeMismatch: return "TypeMismatch";
  case FieldWriteResult::Filtered:     return "Filtered";
  }
  return "?";
}

// The systems share the context's projection and the picker borrows its forced LOD table.
struct X3DExecutionContext::State {
  State(const std::shared_ptr<const geo::GeoProjection> &projection,
        extract::nurbs::NurbsWeightMode weightMode);

  NodeRefs nodeRefs_;      // weak references from the last membership walk
  std::unordered_multimap<const X3DNode *, const X3DNode *> staticInstancePeers_;
  std::vector<Scene::ProtoPeerPlacement> protoPeerPlacements_;
  bool synchronizingScene_ = false;
  bool resyncScene_ = false;
  NodeRefs parkedRoutes_;  // removed nodes whose ROUTEs stay until they die
  std::size_t parkedPurgeAt_ = 0; // parkedRoutes_ size that triggers the next scan
  std::size_t loosePurgeAt_ = 0;  // cascade_.loose_ size that triggers the next scan
  std::unordered_set<const X3DNode *> pendingDetach_;

  TransformSystem transforms_;
  BoundsSystem bounds_;
  BindingSystem bindings_;
  ForcedLodLevels forcedLodLevels_;
  PickSystem pick_;
  PointerState pointer_;      // latest state, written by the host
  PointerState pointerTick_;  // the state this tick's systems see
  KeyState keys_;
  std::optional<Mat4> viewerWorldPose_; // host-owned absolute camera override
  HeadPose head_;
  layout::Surface surface_; // §36 drawing surface
  // Private default cameras are created on demand by navigation. They have
  // no scene identity and never occupy a binding stack.
  std::unordered_map<const X3DNode *, std::unique_ptr<X3DNode>> defaultViewpoints_;
  std::unordered_map<const X3DNode *, ViewpointOffset> offsets_; // per-viewpoint user offset
  BindTransition lastVpTransition_ = BindTransition::None;
  std::optional<std::uint64_t> viewpointJumpTick_;
  std::uint64_t viewpointLandingRevision_ = 0;
  std::optional<std::uint64_t> viewpointFrameTick_;
  const X3DNode *framedLayer_ = nullptr;
  bool pointerConsumedBySensor_ = false; // per-tick nav/sensor arbitration flag

  layering::LayerIndex layers_;
  bool layersValid_ = false;
  // First-path cache for boundViewpointWorldPose().
  const X3DNode *vpWorldNode_ = nullptr;
  Mat4 vpWorld_ = Mat4::identity();
  std::uint64_t vpWorldTopology_ = 0;
  bool vpWorldValid_ = false;
  std::vector<const X3DNode *> vpWorldAncestors_;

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
  struct DetachListener {
    ListenerId id;
    NodeDetachListener fn;
  };
  enum class ListenerKind : std::uint8_t { Global, Node, Field, Detach };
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

std::atomic<std::uint64_t> X3DExecutionContext::pickCalls_{0};

std::uint64_t X3DExecutionContext::pickCallCount() {
  return pickCalls_.load(std::memory_order_relaxed);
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

std::shared_ptr<X3DNode> X3DExecutionContext::sceneNodeRef(const X3DNode *node) const {
  const auto it = state_->nodeRefs_.find(node);
  return it == state_->nodeRefs_.end() ? nullptr : it->second.lock();
}

void X3DExecutionContext::removeRoute(const FieldAddress &from, const FieldAddress &to) {
  graph_.removeRoute(canonical(from), canonical(to));
}

bool X3DExecutionContext::isStaticDescendant(const X3DNode *node) const {
  return !cascade_.frozen_.empty() && cascade_.frozen_.contains(node);
}

void X3DExecutionContext::markSceneTopologyChanged() { ++sceneTopologyRevision_; }

std::uint64_t X3DExecutionContext::sceneTopologyRevision() const {
  return sceneTopologyRevision_;
}

void X3DExecutionContext::clearRoutes() { graph_.clear(); }

FieldAddress X3DExecutionContext::canonical(const FieldAddress &a) const {
  return FieldAddress{a.node, resolveFieldAlias(a.node, *authorFields_, a.field)};
}

void X3DExecutionContext::addRoute(const FieldAddress &from, const FieldAddress &to) {
  addRoute(from, to, nullptr, nullptr);
}

void X3DExecutionContext::addRoute(const FieldAddress &from, const FieldAddress &to,
                                   const std::shared_ptr<X3DNode> &fromOwner,
                                   const std::shared_ptr<X3DNode> &toOwner) {
  clearDeadLoose(from.node);
  clearDeadLoose(to.node);
  if (removedNode(from.node) || removedNode(to.node) ||
      isStaticDescendant(from.node) || isStaticDescendant(to.node)) return;
  for (const auto &[node, owner] : {std::pair{from.node, &fromOwner}, std::pair{to.node, &toOwner}})
    if (node && *owner && owner->get() == node && !sceneNodes_.count(node))
      cascade_.loose_[node] = *owner;
  graph_.addRoute(canonical(from), canonical(to));
}

void X3DExecutionContext::clearDeadLoose(const X3DNode *node) {
  if (cascade_.loose_.empty()) return;
  if (auto loose = cascade_.loose_.find(node); loose != cascade_.loose_.end() && loose->second.expired()) {
    graph_.removeNodes({node});
    cascade_.forgetDispatchHistory({node});
    cascade_.loose_.erase(loose);
  }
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
        state_->lastVpTransition_ = transition;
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

void X3DExecutionContext::attachResolvedExterns(
    Scene &scene, const std::vector<ExternProtoSplice> &splices, std::size_t firstBodyRoute) {
  if (splices.empty()) return;
  std::unordered_map<const X3DNode *, X3DNode *> replacements;
  std::unordered_set<const X3DNode *> retired;
  for (const auto &splice : splices) {
    replacements.emplace(splice.placeholder.get(), splice.primary.get());
    retired.insert(splice.placeholder.get());
    state_->identity_.replace(splice.placeholder.get(), splice.primary);
  }
  // The resolved instances are in the scene before their live routes and
  // observers are spliced. Index them so the splice can resolve public names.
  indexProtoInterfaces(scene);
  const auto endpoints = [&](const FieldAddress &address, bool asSource) -> std::vector<FieldAddress> {
    auto entry = replacements.find(address.node);
    if (entry == replacements.end()) return {address};
    auto *node = entry->second;
    const auto declared = findEffectiveField(*address.node, *authorFields_, address.field);
    if (!declared) return {};
    std::vector<FieldAddress> targets{{node, address.field}};
    if (const auto field = protoInterfaceField(node, address.field, asSource))
      targets = field->targets;
    std::erase_if(targets, [&](const FieldAddress &target) {
      const auto endpoint = canonical(target);
      const auto reflected = findEffectiveField(*endpoint.node, *authorFields_, endpoint.field);
      return !reflected || !sameWireType(declared->type, reflected->type);
    });
    return targets;
  };
  std::vector<std::pair<FieldAddress, FieldAddress>> routes;
  graph_.forEachRoute([&](const FieldAddress &from, const FieldAddress &to) {
    if (!retired.contains(from.node) && !retired.contains(to.node)) return;
    for (const auto &source : endpoints(from, true))
      for (const auto &sink : endpoints(to, false))
        routes.emplace_back(source, sink);
  });
  // Hoisted Inline ROUTEs also retain their endpoints for unload and later
  // scene builds. Rebase those records along with the live event graph.
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> owners;
  std::unordered_set<Scene *> scopes{&scene};
  for (const auto &[_, child] : scene.expandedInlineScenes)
    if (child) scopes.insert(child.get());
  for (const auto &splice : splices) {
    owners.emplace(splice.primary.get(), splice.primary);
    for (const auto *scope : scopes) {
      auto found = scope->protoRedirects.find(splice.primary.get());
      if (found == scope->protoRedirects.end()) continue;
      for (const auto &[_, targets] : found->second)
        for (const auto &target : targets)
          if (target.targetNode) owners.emplace(target.targetNode.get(), target.targetNode);
    }
  }
  const auto remapRoutes = [&](std::vector<ResolvedProtoRoute> &records) {
    if (!std::ranges::any_of(records, [&](const auto &route) {
          return retired.contains(route.from.get()) || retired.contains(route.to.get());
        })) return;
    auto previous = std::exchange(records, {});
    for (auto &route : previous) {
      if (!retired.contains(route.from.get()) && !retired.contains(route.to.get())) {
        records.push_back(std::move(route));
        continue;
      }
      for (const auto &from : endpoints({route.from.get(), route.fromField}, true))
        for (const auto &to : endpoints({route.to.get(), route.toField}, false))
          records.push_back({from.node == route.from.get() ? route.from : owners.at(from.node), from.field,
                             to.node == route.to.get() ? route.to : owners.at(to.node), to.field});
    }
  };
  std::vector<ResolvedProtoRoute> newBodyRoutes(scene.resolvedProtoRoutes.begin() + firstBodyRoute,
                                                scene.resolvedProtoRoutes.end());
  remapRoutes(newBodyRoutes);
  for (auto *scope : scopes) {
    remapRoutes(scope->resolvedInlineRoutes);
    remapRoutes(scope->resolvedProtoRoutes);
    for (auto &[_, fields] : scope->protoRedirects) {
      for (auto &[_, targets] : fields) {
        if (!std::ranges::any_of(targets, [&](const auto &target) {
              return retired.contains(target.targetNode.get());
            })) continue;
        auto previous = std::exchange(targets, {});
        for (auto &target : previous) {
          if (!retired.contains(target.targetNode.get())) {
            targets.push_back(std::move(target));
            continue;
          }
          const auto field = findEffectiveField(*target.targetNode, *authorFields_, target.targetField);
          if (!field) continue;
          for (const auto &resolved : endpoints({target.targetNode.get(), target.targetField},
                                                field->access != AccessType::InputOnly))
            targets.push_back({owners.at(resolved.node), resolved.field});
        }
      }
    }
  }
  auto &observers = writable(state_->fieldObservers_);
  for (const auto &splice : splices) {
    auto previous = observers.extract(splice.placeholder.get());
    if (previous.empty()) continue;
    for (auto &observer : previous.mapped()) {
      if (const auto iface = protoInterfaceField(splice.primary.get(), observer.field, true);
          iface && iface->access == AccessType::OutputOnly) {
        state_->listenerIndex_.at(observer.id).second = splice.primary.get();
        observer.field = iface->name;
        observer.protoOutput = true;
        observers[splice.primary.get()].push_back(std::move(observer));
        continue;
      }
      const auto targets = endpoints({splice.placeholder.get(), observer.field}, true);
      if (targets.empty()) {
        state_->listenerIndex_.erase(observer.id);
        continue;
      }
      const auto target = canonical(targets.front());
      state_->listenerIndex_.at(observer.id).second = target.node;
      observer.field = target.field;
      observers[target.node].push_back(std::move(observer));
    }
  }
  const auto previousNodes = sceneNodes_;
  detachNodes(retired);
  refreshSceneTopology(scene);
  std::vector<X3DNode *> added;
  for (const auto &[node, owner] : attachedOwners_)
    if (!previousNodes.contains(node) && sceneNodes_.contains(node))
      added.push_back(const_cast<X3DNode *>(node));
  for (auto *node : added) attachNode(node);
  for (const auto &[from, to] : routes) addRoute(from, to);
  for (const auto &route : newBodyRoutes) {
    addRoute({route.from.get(), route.fromField}, {route.to.get(), route.toField});
  }
  markSceneTopologyChanged();
}

bool X3DExecutionContext::addRootNode(Scene &scene, std::shared_ptr<X3DNode> node) {
  if (!node || wouldCrossStaticGroup(std::any(node))) return false;
  if (scene.sourceVersion == core::X3DVersion{4, 0} &&
      dynamic_cast<const nodes::HAnimJoint *>(node.get())) return false;
  for (const auto &root : scene.rootNodes)
    if (root == node) return false;
  scene.rootNodes.push_back(std::move(node));
  rootNodesChanged(scene);
  return true;
}

bool X3DExecutionContext::removeRootNode(Scene &scene, const X3DNode *node) {
  const auto it = std::find_if(scene.rootNodes.begin(), scene.rootNodes.end(),
                               [&](const auto &root) { return root.get() == node; });
  if (!node || it == scene.rootNodes.end()) return false;
  const std::shared_ptr<X3DNode> removed = *it; // alive until its removal is recorded
  scene.rootNodes.erase(it);
  rootNodesChanged(scene);
  return true;
}

void X3DExecutionContext::attachNewSubtree(X3DNode *root) {
  std::unordered_set<const X3DNode *> seen;
  std::vector<const X3DNode *> order;
  collectSubtreeNodes(root, seen, 0, &order);
  for (const auto *n : order)
    if (hasNodeKind(n, kKindStaticGroup)) freezeStaticChildren(n, cascade_.frozen_);
  for (const auto *n : order) attachNode(const_cast<X3DNode *>(n));
}

void X3DExecutionContext::collectSubtreeNodes(const X3DNode *root,
                                              std::unordered_set<const X3DNode *> &nodes,
                                              std::size_t depth,
                                              std::vector<const X3DNode *> *order) const {
  if (!root || depth >= kMaxNestingDepth || !nodes.insert(root).second) return;
  if (order) order->push_back(root);
  forEachSceneChild(inlineScenes(), *root, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
    collectSubtreeNodes(child.get(), nodes, depth + 1, order);
  });
  for (const auto &field : authorFields_->authorFields(*root)) {
    if (!field.get) continue;
    if (field.type == X3DFieldType::SFNode) {
      const auto value = field.get(*root);
      if (const auto *child = std::any_cast<SFNode>(&value))
        collectSubtreeNodes(child->get(), nodes, depth + 1, order);
    } else if (field.type == X3DFieldType::MFNode) {
      const auto value = field.get(*root);
      if (const auto *children = std::any_cast<MFNode>(&value))
        for (const auto &child : *children)
          collectSubtreeNodes(child.get(), nodes, depth + 1, order);
    }
  }
}

void X3DExecutionContext::retireResourceNodes(const std::unordered_set<const X3DNode *> &nodes) {
  retireResourceNodes(nodes, nullptr);
}

void X3DExecutionContext::retireResourceNodes(const std::unordered_set<const X3DNode *> &nodes,
                                              const X3DNode *mount) {
  auto immediate = nodes;
  std::erase_if(immediate, [&](const auto *node) { return retiringBindingSources_.contains(node); });
  decltype(retiringBindingSources_) departing;
  state_->bindings_.removeNodes(immediate, [&](X3DNode *node) {
    auto owner = sceneNodeRef(node);
    if (!owner || isStaticDescendant(node)) return false;
    departing.emplace(node, std::move(owner));
    return true;
  });
  for (const auto &[node, _] : departing) immediate.erase(node);
  retiringBindingSources_.merge(departing);
  detachNodes(immediate, true, mount);
}

// A batch can deliver beforeDetach events and run Script shutdown handlers.
// Snapshot the order before callbacks can change the live set.
std::vector<const X3DNode *> X3DExecutionContext::detachOrder(
    const std::unordered_set<const X3DNode *> &nodes, const X3DNode *mount) const {
  if (nodes.size() <= 1) return {nodes.begin(), nodes.end()};
  std::vector<const X3DNode *> order;
  order.reserve(nodes.size());
  // The compact forest is already in attachment order. A departing bound
  // node can be absent from this first detach while its outputs drain.
  if (mount) {
    auto it = transforms_.mountedEdges_.find(mount);
    if (it != transforms_.mountedEdges_.end()) {
      for (const auto &edge : it->second)
        if (nodes.contains(edge.node)) order.push_back(edge.node);
      if (order.size() == nodes.size()) return order;
      order.clear();
    }
  }
  for (const auto &[node, owner] : attachedOwners_)
    if (nodes.contains(node)) order.push_back(node);
  // Direct callers can also remove nodes never enrolled by the context.
  if (order.size() != nodes.size())
    for (const auto *node : nodes)
      if (!attachedOwners_.contains(node)) order.push_back(node);
  return order;
}

void X3DExecutionContext::detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                                      bool eraseAuthorFields) {
  detachNodes(nodes, eraseAuthorFields, nullptr);
}

void X3DExecutionContext::detachNodes(const std::unordered_set<const X3DNode *> &nodes,
                                      bool eraseAuthorFields, const X3DNode *mount) {
  std::erase_if(protoInterfaces_, [&](const auto &entry) { return nodes.contains(entry.first.node); });
  for (auto &[_, iface] : protoInterfaces_)
    std::erase_if(iface.targets, [&](const auto &target) { return nodes.contains(target.node); });
  std::erase_if(protoOutputs_, [&](const auto &entry) { return nodes.contains(entry.first.node); });
  for (auto &[_, output] : protoOutputs_)
    std::erase_if(output.sources, [&](const auto &source) { return nodes.contains(source.node); });
  for (auto it = protoOutputsBySource_.begin(); it != protoOutputsBySource_.end();) {
    std::erase_if(it->second, [&](const auto &output) { return nodes.contains(output.node); });
    if (nodes.contains(it->first.node) || it->second.empty())
      it = protoOutputsBySource_.erase(it);
    else
      ++it;
  }
  std::erase_if(state_->forcedLodLevels_, [&](const auto &entry) {
    return std::any_of(entry.first.begin(), entry.first.end(),
                       [&](const X3DNode *node) { return nodes.contains(node); });
  });
  std::unordered_set<const X3DNode *> unrouted;
  for (const X3DNode *n : nodes)
    if (eraseAuthorFields || !state_->parkedRoutes_.count(n)) {
      unrouted.insert(n);
      state_->parkedRoutes_.erase(n);
    }
  graph_.removeNodes(unrouted);
  cascade_.suspendNodes(nodes);
  cascade_.forgetDispatchHistory(unrouted);
  dirty_.removeNodes(nodes);
  pendingDirty_.removeNodes(nodes);
  state_->bindings_.removeNodes(nodes);
  // Released only after every node in `nodes` is detached: dropping one owner
  // can destroy others in the set (its descendants).
  std::vector<std::shared_ptr<X3DNode>> released;
  for (const X3DNode *n : detachOrder(nodes, mount)) {
    auto *node = const_cast<X3DNode *>(n);
    if (const auto owned = attachedOwners_.find(n); owned != attachedOwners_.end()) {
      released.push_back(std::move(owned->second));
      attachedOwners_.erase(n);
    }
    for (const auto &s : systems_) s->detach(node, *this);
    if (!state_->detachListeners_->empty()) {
      const auto listeners = state_->detachListeners_;
      for (const auto &l : *listeners) l.fn(n);
    }
    // Per-node listeners capture `node` by raw pointer; they must not outlive
    // it. detachNodes is the last gate before the caller drops the node's
    // shared_ptr (e.g. InlineRuntimeSystem tile retirement).
    removeFieldWriteListeners(n);
    state_->identity_.release(n);
    if (eraseAuthorFields) authorFields_->erase(*node);
    sceneNodes_.erase(n);
    cascade_.frozen_.erase(n);
    state_->pendingDetach_.erase(n);
    state_->offsets_.erase(node);
    if (const auto implicit = state_->defaultViewpoints_.find(node); implicit != state_->defaultViewpoints_.end()) {
      state_->offsets_.erase(implicit->second.get());
      state_->defaultViewpoints_.erase(implicit);
    }
  }
  cascade_.suspendNodes(nodes); // discard unbind events addressed to removed nodes
  released.clear();
}

namespace {
// True when `value` holds what the field's setter takes: its C++ storage type,
// or token text for an enum field (the cascade checks the tokens). An empty
// value is a re-read request.
bool valueFitsField(const X3DNode &node, const FieldInfo &info, const std::any &value) {
  if (!value.has_value()) return true; // a re-read: delivers the field as it stands
  if (info.isEnum() && value.type() == typeid(std::string)) return true;
  if (info.type == X3DFieldType::MFEnum && value.type() == typeid(MFString)) return true;
  if (anyMatchesFieldType(value, info.type)) return true;
  return info.get && info.get(node).type() == value.type();
}

bool acceptsAppearanceInput(const X3DNode &node, std::string_view field, const std::any &value) {
  if ((value.type() != typeid(SFNode) && value.type() != typeid(MFNode)) ||
      !dynamic_cast<const nodes::Appearance *>(&node))
    return true;
  const auto accepts = [&](const SFNode &child) {
    return !child || incompatibleAppearanceChild(field, *child).empty();
  };
  if (const auto *child = std::any_cast<SFNode>(&value)) return accepts(*child);
  return std::ranges::all_of(std::any_cast<const MFNode &>(value), accepts);
}

bool acceptsProjectorTextureInput(const X3DNode &node, std::string_view field,
                                  const std::any &value) {
  const auto *texture = std::any_cast<SFNode>(&value);
  return field != "texture" || !texture || !*texture ||
         !dynamic_cast<const nodes::X3DTextureProjectorNode *>(&node) ||
         dynamic_cast<const nodes::X3DTexture2DNode *>(texture->get());
}

bool acceptsTransformSensorInput(const X3DNode &node, std::string_view field, const std::any &value) {
  const auto *target = std::any_cast<SFNode>(&value);
  return field != "targetObject" || !target || !*target ||
         !dynamic_cast<const nodes::TransformSensor *>(&node) || isTransformSensorTarget(**target);
}

bool hasX3D40Source(const X3DExecutionContext &ctx, const Scene *scene, const X3DNode &node) {
  if (!scene) return false;
  if (scene->expandedInlineScenes.empty()) return scene->sourceVersion == core::X3DVersion{4, 0};
  const auto owner = ctx.sceneNodeRef(&node);
  return inline_detail::containingScene(*scene, owner).sourceVersion == core::X3DVersion{4, 0};
}

bool acceptsHAnimJointArrayInput(const X3DExecutionContext &ctx, const Scene *scene,
                                const X3DNode &node, std::string_view field, const std::any &value) {
  const bool hint = field == "llimit" || field == "ulimit" || field == "stiffness";
  if ((!hint && field != "skinCoordIndex" && field != "skinCoordWeight") ||
      !dynamic_cast<const nodes::HAnimJoint *>(&node))
    return true;
  if (const auto *indices = std::any_cast<MFInt32>(&value); indices && field == "skinCoordIndex")
    return hanim::validCoordinateIndices(*indices) || !hasX3D40Source(ctx, scene, node);
  const auto *values = std::any_cast<MFFloat>(&value);
  const bool valid = !values ||
      ((!hint || hanim::validJointHintLength(*values)) &&
       ((field != "stiffness" && field != "skinCoordWeight") || hanim::validJointUnitValues(*values)));
  return valid || !hasX3D40Source(ctx, scene, node);
}

// ISO/IEC 19774-2 §6.3. Field setters, observers and ROUTEs must see the
// bounded selection, even before a playback publishes its first frameCount.
void normalizeMotionFrame(const FieldAddress &address, std::any &value) {
  const std::string_view field = address.field;
  if (field != "frameIndex" && field != "startFrame" && field != "endFrame") return;
  auto *index = std::any_cast<SFInt32>(&value);
  const auto *motion = dynamic_cast<const nodes::HAnimMotion *>(address.node);
  if (!index || !motion) return;
  if (*index <= 0) {
    if (field == "frameIndex") *index = 0;
    return;
  }
  const int count = hanim::motionFrameCount(*motion);
  if (count || field == "frameIndex")
    *index = std::min(*index, std::max(0, count - 1));
}

bool acceptsHAnimMotionInput(const X3DExecutionContext &ctx, const Scene *scene,
                             const X3DNode &node, std::string_view field, const std::any &value) {
  if (field != "startFrame" && field != "endFrame" && field != "loa" &&
      field != "frameDuration" && field != "values")
    return true;
  if (!dynamic_cast<const nodes::HAnimMotion *>(&node)) return true;

  bool valid = true;
  if (const auto *index = std::any_cast<SFInt32>(&value))
    valid = field == "loa" ? *index >= -1 && *index <= hanim::maxLoa40 : *index >= 0;
  else if (const auto *duration = std::any_cast<SFTime>(&value))
    valid = std::isfinite(*duration) && *duration > 0;
  else if (const auto *values = std::any_cast<MFFloat>(&value))
    valid = std::ranges::all_of(*values, [](float sample) { return std::isfinite(sample); });
  return valid || !hasX3D40Source(ctx, scene, node);
}

bool acceptsHAnimHumanoidValue(const X3DExecutionContext &ctx, const Scene *scene,
                               const X3DNode &node, std::string_view field, const std::any &value) {
  if ((field != "loa" && field != "version" && field != "jointBindingScales") ||
      !dynamic_cast<const nodes::HAnimHumanoid *>(&node))
    return true;
  bool valid = true;
  if (field == "loa") {
    if (const auto *level = std::any_cast<SFInt32>(&value))
      valid = *level >= -1 && *level <= hanim::maxLoa40;
  } else if (field == "jointBindingScales") {
    if (const auto *scales = std::any_cast<MFVec3f>(&value))
      valid = hanim::validJointBindingScales(*scales);
  } else if (const auto *version = std::any_cast<core::HanimVersionChoices>(&value)) {
    valid = *version == core::HanimVersionChoices::_2_0;
  } else if (const auto *token = std::any_cast<SFString>(&value)) {
    valid = *token != "2.1"; // Unrecognized tokens are checked by the enum setter.
  }
  return valid || !hasX3D40Source(ctx, scene, node);
}

bool acceptsHAnimGeometryInput(const X3DExecutionContext &ctx, const Scene *scene,
                               const X3DNode &node, std::string_view field, const std::any &value) {
  const auto nonnegative = [](float number) { return std::isfinite(number) && number >= 0; };
  const auto finite = [](const SFVec3f &v) {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
  };
  bool valid = true;
  if ((field == "mass" || field == "momentsOfInertia" || field == "centerOfMass") &&
      dynamic_cast<const nodes::HAnimSegment *>(&node)) {
    if (const auto *mass = std::any_cast<SFFloat>(&value); field == "mass" && mass)
      valid = nonnegative(*mass);
    if (const auto *tensor = std::any_cast<MFFloat>(&value); field == "momentsOfInertia" && tensor)
      valid = hanim::validSegmentInertiaSize(*tensor) && std::ranges::all_of(*tensor, nonnegative);
    if (const auto *center = std::any_cast<SFVec3f>(&value); field == "centerOfMass" && center)
      valid = finite(*center);
  } else if ((field == "coordIndex" || field == "displacements" || field == "weight") &&
             dynamic_cast<const nodes::HAnimDisplacer *>(&node)) {
    if (const auto *indices = std::any_cast<MFInt32>(&value); field == "coordIndex" && indices)
      valid = hanim::validCoordinateIndices(*indices);
    if (const auto *offsets = std::any_cast<MFVec3f>(&value); field == "displacements" && offsets)
      valid = std::ranges::all_of(*offsets, finite);
    if (const auto *weight = std::any_cast<SFFloat>(&value); field == "weight" && weight)
      valid = std::isfinite(*weight);
  }
  return valid || !hasX3D40Source(ctx, scene, node);
}

bool acceptsHAnimInput(const X3DExecutionContext &ctx, const Scene *scene, const X3DNode &node,
                       const FieldInfo &field, const std::any &value) {
  if (!scene || !field.isNode()) return true;
  const auto &name = field.x3dName;
  const auto *one = std::any_cast<SFNode>(&value);
  const auto *list = std::any_cast<MFNode>(&value);
  if (!one && !list) return true;

  // §26.3.3 constrains all three MFNode inputs. §10.2.1 prohibits
  // duplicates in children, and the add/remove operations ignore repeats.
  bool legal = true;
  if (list && (name == "children" || name == "addChildren" || name == "removeChildren") &&
      dynamic_cast<const nodes::HAnimJoint *>(&node)) {
    std::unordered_set<const X3DNode *> seen;
    legal = std::ranges::all_of(*list, [&](const auto &child) {
      if (!child) return true;
      if (!dynamic_cast<const nodes::HAnimJoint *>(child.get()) &&
          !dynamic_cast<const nodes::HAnimSegment *>(child.get()))
        return false;
      return name != "children" || seen.insert(child.get()).second;
    });
  } else if (name != "removeChildren" && field.access != AccessType::OutputOnly) {
    const auto isJoint = [](const SFNode &child) {
      return dynamic_cast<const nodes::HAnimJoint *>(child.get()) != nullptr;
    };
    legal = (one ? !isJoint(*one) : std::ranges::none_of(*list, isJoint)) ||
            hanim::allowsJointInField(node, name);
  }
  if (legal && dynamic_cast<const nodes::HAnimHumanoid *>(&node)) {
    const auto validReference = [&](const auto &child) {
      return !child || hanim::validHumanoidReference(name, *child);
    };
    legal = one ? validReference(*one) : std::ranges::all_of(*list, validReference);
  }
  return legal || !hasX3D40Source(ctx, scene, node);
}

// §12.4.1: all four acoustic coefficients are finite and lie in [0, 1].
bool acceptsAcousticInput(const X3DNode &node, std::string_view field, const std::any &value) {
  if (field != "absorption" && field != "diffuse" && field != "refraction" && field != "specular")
    return true;
  const auto *coefficient = std::any_cast<SFFloat>(&value);
  if (!coefficient || !dynamic_cast<const nodes::AcousticProperties *>(&node))
    return true;
  return *coefficient >= 0.0f && *coefficient <= 1.0f;
}

bool acceptsSoundInput(const X3DNode &node, std::string_view field, const std::any &value) {
  if (field == "pitch" && dynamic_cast<const nodes::AudioClip *>(&node)) {
    const auto *pitch = std::any_cast<SFFloat>(&value);
    return !pitch || (std::isfinite(*pitch) && *pitch > 0.0f);
  }
  if (field == "source" && dynamic_cast<const nodes::Sound *>(&node)) {
    const auto *source = std::any_cast<SFNode>(&value);
    return !source || !*source || isClassicSoundSource(**source);
  }
  if (field != "tailTime") return true;
  const auto *tail = std::any_cast<SFTime>(&value);
  return !tail || *tail == 0 || !fixedZeroTailProcessor(node);
}

// §12.4.4: values above 5 can name host-supported optional line styles.
bool acceptsLineInput(const X3DNode &node, std::string_view field, const std::any &value) {
  if (field != "linetype") return true;
  const auto *style = std::any_cast<SFInt32>(&value);
  return !style || *style >= 1 ||
         !dynamic_cast<const nodes::LineProperties *>(&node);
}

// §15.4.1, §15.4.2 and §36.4.4. Reader reflection may retain invalid
// authored values for diagnostics. Live inputs must stay within these ranges.
bool acceptsTextInput(const X3DNode &node, std::string_view field, const std::any &value) {
  const auto nonnegative = [](float number) { return std::isfinite(number) && number >= 0; };
  if (field == "size" || field == "pointSize" || field == "spacing" || field == "maxExtent") {
    const auto *number = std::any_cast<SFFloat>(&value);
    if (!number) return true;
    if ((field == "size" && dynamic_cast<const nodes::FontStyle *>(&node)) ||
        (field == "pointSize" && dynamic_cast<const nodes::ScreenFontStyle *>(&node)))
      return std::isfinite(*number) && *number > 0;
    if ((field == "spacing" && (dynamic_cast<const nodes::FontStyle *>(&node) ||
                               dynamic_cast<const nodes::ScreenFontStyle *>(&node))) ||
        (field == "maxExtent" && dynamic_cast<const nodes::Text *>(&node)))
      return nonnegative(*number);
  }
  if (field == "length" && dynamic_cast<const nodes::Text *>(&node))
    if (const auto *lengths = std::any_cast<MFFloat>(&value))
      return std::ranges::all_of(*lengths, nonnegative);
  if (field == "fontStyle" && dynamic_cast<const nodes::Text *>(&node))
    if (const auto *font = std::any_cast<SFNode>(&value))
      return !*font || dynamic_cast<const nodes::X3DFontStyleNode *>(font->get());
  return true;
}

// Only node-valued inputs can introduce containment edges or change a
// projector, appearance or sensor reference.
bool carriesNodes(const std::any &value) {
  const auto &type = value.type();
  return type == typeid(SFNode) || type == typeid(MFNode);
}

bool acceptsFieldValue(const X3DExecutionContext &ctx, const Scene *scene, const X3DNode &node,
                       std::string_view field, const std::any &value, bool nodeValue) {
  if (nodeValue && (!acceptsAppearanceInput(node, field, value) ||
                    !acceptsProjectorTextureInput(node, field, value) ||
                    !acceptsTransformSensorInput(node, field, value))) return false;
  return acceptsTextInput(node, field, value) &&
         acceptsHAnimJointArrayInput(ctx, scene, node, field, value) &&
         acceptsHAnimMotionInput(ctx, scene, node, field, value) &&
         acceptsHAnimHumanoidValue(ctx, scene, node, field, value) &&
         acceptsHAnimGeometryInput(ctx, scene, node, field, value) &&
         acceptsAcousticInput(node, field, value) &&
         acceptsSoundInput(node, field, value) &&
         acceptsLineInput(node, field, value);
}

bool isStaticGroupField(const X3DNode *node, std::string_view field) {
  return (field == "children" || field == "bboxCenter" || field == "bboxSize") &&
      dynamic_cast<const x3d::nodes::StaticGroup *>(node) != nullptr;
}

// A value for an interface field: its declared type, or token text where the
// body field may be an enum.
bool interfaceAccepts(const X3DExecutionContext::ProtoInterfaceField &iface,
                      const std::any &value) {
  if (anyMatchesFieldType(value, iface.type)) return true;
  return value.type() == typeid(std::string) &&
         (iface.type == X3DFieldType::SFString || iface.type == X3DFieldType::MFString);
}
} // namespace

auto X3DExecutionContext::protoInterfaceField(const X3DNode *node, const std::string &field,
                                              bool asSource) const
    -> std::optional<ProtoInterfaceField> {
  if (protoInterfaces_.empty() || !node) return std::nullopt;
  auto *key = const_cast<X3DNode *>(node);
  if (const auto exact = protoInterfaces_.find({key, field}); exact != protoInterfaces_.end())
    return exact->second.targets.empty() ? std::nullopt : std::optional{exact->second};

  std::string_view base = field;
  if (asSource && base.ends_with("_changed")) base.remove_suffix(8);
  else if (!asSource && base.starts_with("set_")) base.remove_prefix(4);
  else return std::nullopt;
  const auto alias = protoInterfaces_.find({key, std::string(base)});
  if (alias != protoInterfaces_.end() && alias->second.access == AccessType::InputOutput &&
      !alias->second.targets.empty())
    return alias->second;
  return std::nullopt;
}

void X3DExecutionContext::indexProtoInterfaces(const Scene &scene) {
  protoInterfaces_.clear();
  auto previous = std::exchange(protoOutputs_, {});
  protoOutputsBySource_.clear();
  const auto index = [&](const Scene &scope) {
    for (const auto &[node, instance] : scope.expandedSources) {
      const auto *fields = instance.externDeclaration ? &instance.externDeclaration->interface
          : instance.declaration ? &instance.declaration->interface : nullptr;
      if (!fields || removedNode(node)) continue;
      const auto redirects = scope.protoRedirects.find(node);
      const auto owned = authorFields_->authorFields(*node);
      for (const auto &field : *fields) {
        const FieldAddress endpoint{node, field.name};
        ProtoInterfaceField iface{field.name, field.type, field.access, {}};
        bool mapped = false;
        if (redirects != scope.protoRedirects.end()) {
          if (auto found = redirects->second.find(field.name); found != redirects->second.end()) {
            mapped = true;
            for (const auto &target : found->second)
              if (target.targetNode && !removedNode(target.targetNode.get())) {
                const auto address = canonical({target.targetNode.get(), target.targetField});
                if (std::ranges::find(iface.targets, address) == iface.targets.end())
                  iface.targets.push_back(address);
              }
          }
        }
        if (!mapped && std::ranges::any_of(owned, [&](const auto &info) {
              return info.x3dName == field.name && info.access == field.access &&
                     sameWireType(info.type, field.type);
            }))
          iface.targets.push_back(endpoint);
        const auto [definition, inserted] = protoInterfaces_.try_emplace(endpoint, std::move(iface));
        if (!inserted || !mapped || field.access != AccessType::OutputOnly ||
            definition->second.targets.empty())
          continue;

        ProtoOutput output{field.type, definition->second.targets, {}, {}};
        for (const auto &source : output.sources)
          protoOutputsBySource_[source].push_back(endpoint);
        if (auto old = previous.find(endpoint); old != previous.end() && old->second.type == field.type) {
          output.time = old->second.time;
          output.value = std::move(old->second.value);
        }
        protoOutputs_.emplace(endpoint, std::move(output));
      }
    }
  };
  index(scene);
  for (const auto &[_, child] : scene.expandedInlineScenes)
    if (child) index(*child);

  // Different PROTO instances can observe one physical output. Keep the
  // declaration order within an instance and order the instances by attachment.
  std::unordered_map<const X3DNode *, std::size_t> positions;
  for (auto &[source, outputs] : protoOutputsBySource_) {
    if (outputs.size() < 2) continue;
    if (positions.empty())
      for (const auto &[node, owner] : attachedOwners_) positions.emplace(node, positions.size());
    const auto position = [&](const FieldAddress &address) {
      auto it = positions.find(address.node);
      return it == positions.end() ? positions.size() : it->second;
    };
    std::stable_sort(outputs.begin(), outputs.end(), [&](const auto &a, const auto &b) {
      return position(a) < position(b);
    });
  }
}

std::any X3DExecutionContext::readProtoOutputSource(const FieldAddress &source, X3DFieldType type) const {
  const auto field = findEffectiveField(*source.node, *authorFields_, source.field);
  if (!field || !field->get) return {};
  if (field->getEnumString) {
    if (type == X3DFieldType::SFString && field->type == X3DFieldType::SFEnum)
      return field->getEnumString(*source.node);
    if (type == X3DFieldType::MFString && field->type == X3DFieldType::MFEnum)
      return parseEnumTokens(field->getEnumString(*source.node));
  }
  return field->get(*source.node);
}

std::optional<FieldInfo> X3DExecutionContext::protoOutputField(
    const X3DNode &node, const std::string &field) const {
  const FieldAddress address{const_cast<X3DNode *>(&node), field};
  const auto state = protoOutputs_.find(address);
  if (state == protoOutputs_.end()) return std::nullopt;
  FieldInfo info{};
  info.x3dName = field;
  info.type = state->second.type;
  info.access = AccessType::OutputOnly;
  info.get = [this, address](const X3DNode &) -> std::any {
    const auto found = protoOutputs_.find(address);
    if (found == protoOutputs_.end()) return {};
    const auto &output = found->second;
    if (output.value.has_value()) return output.value;
    if (output.sources.empty()) return fieldTypeDefault(output.type);
    auto value = readProtoOutputSource(output.sources.front(), output.type);
    return value.has_value() ? std::move(value) : fieldTypeDefault(output.type);
  };
  return info;
}

std::optional<FieldInfo> X3DExecutionContext::protoFieldInfo(
    const X3DNode &node, const std::string &field) const {
  if (auto output = protoOutputField(node, field)) return output;
  auto iface = protoInterfaceField(&node, field, false);
  if (!iface) iface = protoInterfaceField(&node, field, true);
  if (!iface) return std::nullopt;
  if (auto output = protoOutputField(node, iface->name)) return output;
  const auto &target = iface->targets.front();
  auto info = findEffectiveField(*target.node, *authorFields_, target.field);
  if (!info) return std::nullopt;
  info->x3dName = iface->name;
  info->access = iface->access;
  info->view = nullptr;
  if (iface->access == AccessType::InputOnly) {
    info->get = nullptr;
    info->getEnumString = nullptr;
  } else {
    if (info->get)
      info->get = [get = info->get, at = target.node](const X3DNode &) { return get(*at); };
    if (info->getEnumString)
      info->getEnumString = [get = info->getEnumString, at = target.node](const X3DNode &) { return get(*at); };
  }
  // Consumers check the capabilities in this descriptor and send writes
  // through the execution context, which delivers to every target.
  if (info->set)
    info->set = [set = info->set, at = target.node](X3DNode &, const std::any &value) { set(*at, value); };
  if (info->setEnumString)
    info->setEnumString = [set = info->setEnumString, at = target.node](X3DNode &, const std::string &value) {
      set(*at, value);
    };
  return info;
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

FieldWriteResult X3DExecutionContext::postEvent(X3DNode *node, const std::string &field, std::any value) {
  const auto iface = protoInterfaceField(node, field, false);
  if (!iface) return postPhysicalEvent(node, field, std::move(value));
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  if (!interfaceAccepts(*iface, value)) return FieldWriteResult::TypeMismatch;
  FieldWriteResult result = FieldWriteResult::Ok;
  for (const FieldAddress &target : iface->targets)
    if (auto r = postPhysicalEvent(target.node, target.field, value); r != FieldWriteResult::Ok)
      result = r;
  return result;
}

void X3DExecutionContext::addSystem(std::shared_ptr<System> system) {
  systems_.push_back(std::move(system));
}

void X3DExecutionContext::addPostCascadeHook(
    std::function<void(X3DExecutionContext &)> hook, PostCascadePhase phase) {
  postCascade_[static_cast<std::size_t>(phase)].push_back(std::move(hook));
}

void X3DExecutionContext::addInputFilter(std::function<bool(const FieldAddress &, const std::any &)> filter) {
  cascade_.addInputFilter(std::move(filter));
}

void X3DExecutionContext::addDeliveryTap(EventCascade::DeliveryTap tap) {
  cascade_.addDeliveryTap(std::move(tap));
}

void X3DExecutionContext::addTimingFilter(std::function<bool(const FieldAddress &, const std::any &)> filter) {
  // Keep registration order with general filters. This predicate is always
  // neutral on the typed animation channels, even when the clock is active.
  cascade_.inputFilters_.push_back([filter = std::move(filter)](const FieldAddress &a, const std::any &value) {
    return (a.field != "startTime" && a.field != "stopTime") || filter(a, value);
  });
}

void X3DExecutionContext::postElapsedTime(X3DNode *node, SFTime elapsed) {
  if (typeid(*node) != typeid(nodes::TimeSensor)) {
    postPhysicalEvent(node, "elapsedTime", elapsed);
    return;
  }
  if (removedNode(node) || isStaticDescendant(node)) return;
  cascade_.pending_.emplace_back(cascade_.endpoints_.animation(node, "elapsedTime", FieldWriteEffects::Slot::ElapsedTime),
                                 EventCascade::Origin::Seed, elapsed);
}

void X3DExecutionContext::postTimeSensorOutputs(X3DNode *node, SFTime time, SFFloat fraction) {
  if (typeid(*node) != typeid(nodes::TimeSensor)) {
    postPhysicalEvent(node, "time", time);
    postPhysicalEvent(node, "fraction_changed", fraction);
    return;
  }
  if (removedNode(node) || isStaticDescendant(node)) return;
  // The built-in clock supplies both scalars with their declared types.
  // Queue ordinary seeds so each still passes the delivery-time input filters.
  cascade_.pending_.emplace_back(cascade_.endpoints_.animation(node, "time", FieldWriteEffects::Slot::Time),
                                 EventCascade::Origin::Seed, time);
  cascade_.pending_.emplace_back(cascade_.endpoints_.animation(node, "fraction_changed", FieldWriteEffects::Slot::Fraction),
                                 EventCascade::Origin::Seed, fraction);
}

void X3DExecutionContext::postInterpolatorOutput(X3DNode *node, const EventCascade::AnimationValue &value) {
  if (typeid(*node) != typeid(nodes::PositionInterpolator) && typeid(*node) != typeid(nodes::OrientationInterpolator)) {
    postOutputEvent(node, "value_changed", EventCascade::box(value));
    return;
  }
  if (removedNode(node) || isStaticDescendant(node)) return;
  const auto slot = std::holds_alternative<SFVec3f>(value)
      ? FieldWriteEffects::Slot::PositionOutput : FieldWriteEffects::Slot::OrientationOutput;
  cascade_.pending_.emplace_back(cascade_.endpoints_.animation(node, "value_changed", slot),
                                 EventCascade::Origin::Output, value);
}

FieldWriteResult X3DExecutionContext::postPhysicalEvent(
    X3DNode *node, const std::string &field, std::any value) {
  if (!node) return FieldWriteResult::NullNode;
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  // Reuse a previous delivery's binding only for the same generated type
  // at this address. Keep every occurrence as a seed so filters, observers
  // and ROUTEs still run at delivery.
  const auto *next = cascade_.endpoints_.nextPost(node, field);
  if (next && next->binding != EventCascade::noIndex) {
    const auto &binding = cascade_.generated_[next->binding];
    if (binding.effects.animationValue && binding.builtin == &typeid(*node) &&
        anyMatchesFieldType(value, binding.field->type)) {
      cascade_.pending_.emplace_back(cascade_.endpoints_.takeNext(*next), std::move(value),
                                     EventCascade::Origin::Seed);
      return FieldWriteResult::Ok;
    }
  }
  // Check the value now: a wrong type queued here would throw out of the
  // cascade at the next tick.
  const auto *reflected = findField(*node, field);
  std::string resolved;
  if (!reflected) resolved = resolveFieldAlias(node, *authorFields_, field);
  const auto &canonical = reflected ? field : resolved;
  if (isStaticGroupField(node, canonical)) return FieldWriteResult::Filtered;
  const auto *info = reflected;
  std::optional<FieldInfo> effective;
  if (!info || !isEffectiveReflectedField(*node, *info)) {
    effective = findEffectiveField(*node, *authorFields_, [&](const FieldInfo &f) {
      return f.x3dName == canonical || f.x3dName == field;
    });
    info = effective ? &*effective : nullptr;
  }
  if (!info) return FieldWriteResult::UnknownField;
  if (!valueFitsField(*node, *info, value)) return FieldWriteResult::TypeMismatch;
  const auto *physical = info->isNode() ? (reflected ? reflected : findField(*node, canonical)) : nullptr;
  if (!acceptsFieldValue(*this, scene_, *node, canonical, value, carriesNodes(value)) ||
      (physical && !acceptsHAnimInput(*this, scene_, *node, *physical, value)))
    return FieldWriteResult::Filtered;
  return cascade_.postEvent(node, field, std::move(value))
      ? FieldWriteResult::Ok : FieldWriteResult::TypeMismatch;
}

std::optional<X3DFieldType> X3DExecutionContext::fieldType(const X3DNode *node, const std::string &field) const {
  if (!node) return std::nullopt;
  for (const bool asSource : {false, true})
    if (const auto iface = protoInterfaceField(node, field, asSource)) return iface->type;
  const std::string canonical = resolveFieldAlias(node, *authorFields_, field);
  const auto info = findEffectiveField(*node, *authorFields_, [&](const FieldInfo &f) {
    return f.x3dName == canonical || f.x3dName == field;
  });
  if (info) return info->type;
  return std::nullopt;
}

FieldWriteResult X3DExecutionContext::postEvent(X3DNode *node, const std::string &field, const FieldValue &value) {
  if (auto declared = fieldType(node, field); declared && !sameWireType(*declared, value.type()))
    return FieldWriteResult::TypeMismatch;
  if (value.type() == X3DFieldType::MFEnum)
    return postEvent(node, field, std::any(*value.get<MFString>()));
  return postEvent(node, field, value.toAny());
}

FieldWriteResult X3DExecutionContext::writeField(X3DNode *node, const std::string &field,
                                                 const FieldValue &value) {
  if (auto declared = fieldType(node, field); declared && !sameWireType(*declared, value.type()))
    return FieldWriteResult::TypeMismatch;
  if (value.type() == X3DFieldType::MFEnum)
    return writeField(node, field, std::any(*value.get<MFString>()));
  return writeField(node, field, value.toAny());
}

void X3DExecutionContext::postOutputEvent(X3DNode *node, const std::string &field, std::any value) {
  if (removedNode(node) || isStaticDescendant(node)) return;
  cascade_.postOutputEvent(node, field, std::move(value));
}

FieldWriteResult X3DExecutionContext::writeField(X3DNode *node,
                                                 const std::string &field,
                                                 std::any value) {
  const auto iface = protoInterfaceField(node, field, false);
  if (!iface) return writePhysicalField(node, field, std::move(value));
  auto invocation = callbacks_.enter();
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  if (iface->access == AccessType::OutputOnly) return FieldWriteResult::NotWritable;
  if (!interfaceAccepts(*iface, value)) return FieldWriteResult::TypeMismatch;
  FieldWriteResult result = FieldWriteResult::Ok;
  for (const FieldAddress &target : iface->targets)
    if (auto r = writePhysicalField(target.node, target.field, value); r != FieldWriteResult::Ok)
      result = r;
  return result;
}

FieldWriteResult X3DExecutionContext::writePhysicalField(
    X3DNode *node, const std::string &field, std::any value) {
  auto invocation = callbacks_.enter();
  if (!node) return FieldWriteResult::NullNode;
  if (removedNode(node)) return FieldWriteResult::DetachedNode;
  if (isStaticDescendant(node)) return FieldWriteResult::Filtered;
  FieldAddress address{node, field};
  const auto *info = findField(*node, field);
  FieldTable authorFields;
  if (!info) {
    authorFields = authorFields_->authorFields(*node);
    const auto named = [&](const FieldInfo &candidate) { return candidate.x3dName == field; };
    if (std::none_of(authorFields.begin(), authorFields.end(), named)) {
      address.field = resolveFieldAlias(node, field);
      info = findField(*node, address.field);
    }
  }
  if (info) {
    if (info->access == AccessType::OutputOnly || !info->set)
      return FieldWriteResult::NotWritable;
    if (!cascade_.acceptsInput(address, value)) return FieldWriteResult::Filtered;
    normalizeMotionFrame(address, value);
    std::any retained = info->get && info->isNode() ? info->get(*node) : std::any{};
    // add/remove MFNode inputs edit the stored list; retain what they drop.
    if (info->access == AccessType::InputOnly && info->type == X3DFieldType::MFNode)
      retained = cascade_.editNodeList(address, value, false);
    bool wroteEnumTokens = false;
    if (info->isEnum() && EventCascade::carriesEnumTokens(value)) {
      auto normalized = value;
      if (!EventCascade::normalizeEnumList(*node, *info, normalized))
        return FieldWriteResult::TypeMismatch;
      if (const auto *tokens = std::any_cast<std::string>(&normalized)) {
        if (!EventCascade::acceptsEnumString(*node, *info, *tokens))
          return FieldWriteResult::TypeMismatch;
        EventCascade::setEnumInput(*node, *info, *tokens);
        wroteEnumTokens = true;
      }
    }
    if (!wroteEnumTokens) {
      try {
        info->set(*node, value);
      } catch (const std::bad_any_cast &) {
        // The generated setter casts before changing storage.
        return FieldWriteResult::TypeMismatch;
      }
    }
    onFieldWritten(address, std::move(retained), value);
    // As a routed delivery does: set_spine replaces spine, and so on.
    if (!wroteEnumTokens)
      cascade_.replaceInitialValue(address, *info, value);
    return FieldWriteResult::Ok;
  }
  address.field = resolveFieldAlias(authorFields, field);
  for (const auto &authored : authorFields) {
    if (authored.x3dName != address.field) continue;
    if (authored.access == AccessType::OutputOnly) return FieldWriteResult::NotWritable;
    if (!cascade_.acceptsInput(address, value)) return FieldWriteResult::Filtered;
    if (!anyMatchesFieldType(value, authored.type)) return FieldWriteResult::TypeMismatch;
    std::any retained = authored.get && authored.isNode() ? authored.get(*node) : std::any{};
    authorFields_->setValue(*node, address.field, value);
    onFieldWritten(address, std::move(retained), value);
    return FieldWriteResult::Ok;
  }
  return FieldWriteResult::UnknownField;
}

void X3DExecutionContext::tick(double now) { tick(now, nullptr); }

void X3DExecutionContext::tick(double now, const std::vector<RetainedInput> &ingress) {
  tick(now, nullptr, ingress);
}

void X3DExecutionContext::tick(double now, TickTimings *timings) { tick(now, timings, {}); }

double X3DExecutionContext::now() const { return now_; }

std::uint64_t X3DExecutionContext::tickGeneration() const { return tickGeneration_; }

std::uint64_t X3DExecutionContext::droppedDirtyGeneration() const {
  return lastDirtyGeneration_ == tickGeneration_ ? previousDirtyGeneration_
                                                 : lastDirtyGeneration_;
}

bool X3DExecutionContext::ticking() const { return ticking_; }

bool X3DExecutionContext::callbacksIdle() const {
  return callbacks_.canRetire() && !callbacks_.retired();
}

const EventGraph &X3DExecutionContext::graph() const { return graph_; }

const DirtyTracker &X3DExecutionContext::dirtyTracker() const { return dirty_; }

bool X3DExecutionContext::hasPendingFieldChanges() const {
  return !pendingDirty_.changedNodes().empty();
}

void X3DExecutionContext::markActiveChildChanged(X3DNode *n) {
  if (n) dirty_.markDirty(n, DirtyActiveChild);
}

const Scene::InlineScenes &X3DExecutionContext::inlineScenes() const { return inlineScenes_; }

const ForcedLodLevels &X3DExecutionContext::forcedLodLevels() const {
  return state_->forcedLodLevels_;
}

void X3DExecutionContext::publishForcedLodLevels(ForcedLodLevels levels) {
  state_->forcedLodLevels_ = std::move(levels);
}

void X3DExecutionContext::markContentRefreshed(const X3DNode *n) {
  if (n) dirty_.markDirty(n, DirtyField);
}

NodeId X3DExecutionContext::idOf(const X3DNode *node) {
  return node && sceneNodes_.count(node) ? state_->identity_.idOf(node) : NodeId{};
}

NodeId X3DExecutionContext::idOf(const std::shared_ptr<X3DNode> &node) {
  return state_->identity_.idOf(node);
}

std::shared_ptr<X3DNode> X3DExecutionContext::lockById(NodeId id) const {
  return state_->identity_.lock(id);
}

X3DNode *X3DExecutionContext::nodeById(NodeId id) const { return state_->identity_.resolve(id); }

const std::unordered_set<const X3DNode *> &X3DExecutionContext::sceneNodes() const {
  return sceneNodes_;
}

void X3DExecutionContext::tick(double now, TickTimings *timings,
                               const std::vector<RetainedInput> &ingress) {
  tick(now, timings, ingress, nullptr);
}

void X3DExecutionContext::tick(double now, TickTimings *timings,
                               const std::vector<RetainedInput> &ingress,
                               std::vector<IngressOutcome> *outcomes) {
  if (outcomes) outcomes->clear();
  if (!std::isfinite(now)) throw std::invalid_argument("tick time must be finite");
  // An IS-connected inputOutput PROTO interface field stages on its body
  // fields. `owner` maps each staged input back to its batch index.
  std::vector<RetainedInput> expanded;
  std::vector<std::size_t> owner;
  bool redirected = false;
  for (std::size_t i = 0; i < ingress.size(); ++i) {
    const auto &a = ingress[i].target;
    if (a.node)
      if (auto iface = protoInterfaceField(a.node, a.field, false);
          iface && iface->name == a.field && iface->access == AccessType::InputOutput) {
        if (!redirected) {
          expanded.assign(ingress.begin(), ingress.begin() + static_cast<std::ptrdiff_t>(i));
          for (std::size_t j = 0; j < i; ++j) owner.push_back(j);
          redirected = true;
        }
        for (const FieldAddress &target : iface->targets) {
          expanded.push_back({target, ingress[i].value});
          owner.push_back(i);
        }
        continue;
      }
    if (redirected) {
      expanded.push_back(ingress[i]);
      owner.push_back(i);
    }
  }
  const std::vector<RetainedInput> &batch = redirected ? expanded : ingress;
  // Check before the re-entrancy guard and the tick counter: a rejected
  // batch is not an advance.
  for (std::size_t i = 0; i < batch.size(); ++i)
    if (auto why = EventCascade::checkRetained(batch[i], authorFields_.get()); !why.empty())
      throw std::invalid_argument("retained ingress input " +
                                  std::to_string(redirected ? owner[i] : i) + ": " + why);
  auto invocation = callbacks_.enter();
  // Guard against re-entrant tick() (e.g. a System calling tick() from
  // update()).  A recursive tick would clobber the outer tick's timestamp
  // state (now_, dirty_, produced_/fired_ guards) and consume pending
  // events belonging to the outer tick.  Silent no-op is the safest
  // recovery — callers that need nested evaluation should use process().
  if (ticking_) return;
  struct Guard {
    bool &ref;
    Guard(bool &r) : ref(r) { ref = true; }
    ~Guard() { ref = false; }
  } guard{ticking_};

  // Count completed advances independently of simulation time, which may repeat.
  // Increment after the re-entrancy guard so a nested no-op creates no advance.
  ++tickGeneration_;

  using Clock = std::chrono::steady_clock;
  auto phaseStart = timings ? Clock::now() : Clock::time_point{};
  if (timings) *timings = {};
  const auto finishPhase = [&](double TickTimings::*phase) {
    if (!timings) return;
    const auto end = Clock::now();
    timings->*phase = std::chrono::duration<double, std::milli>(end - phaseStart).count();
    phaseStart = end;
  };
  now_ = now;
  purgeParkedRoutes();                  // destroyed removed nodes lose ROUTEs
  state_->pointerConsumedBySensor_ = false; // reset per-tick arbitration flag
  // §4.4.8.3: a field sends at most one event per timestamp, so a press and a
  // release queued between two ticks take one tick each, oldest first.
  if (state_->pointer_.edges.empty()) {
    state_->pointerTick_ = state_->pointer_;
  } else {
    state_->pointerTick_ = std::move(state_->pointer_.edges.front());
    state_->pointer_.edges.erase(state_->pointer_.edges.begin());
  }
  dirty_.clear();                       // drop last tick's changed-set
  std::swap(dirty_, pendingDirty_);     // carry marks from between ticks
  cascade_.beginTimestamp();            // open the tick's single timestamp
  for (const auto &s : systems_) s->beginTick(now, *this);
  bool placedStaticChildren = false;
  if (!batch.empty()) {
    // Keep a provisional inventory of nodes placed by earlier entries. The
    // cascade still installs the whole batch before any observer runs.
    std::unordered_set<const X3DNode *> stagedNodes, stagedFrozen;
    auto staged = cascade_.stageRetained(batch,
        [&](const FieldAddress &target, const std::any &value) {
          if (stagedFrozen.contains(target.node)) return false;
          return stagedNodes.empty() || !wouldCrossStaticGroup(value, &stagedNodes, &stagedFrozen);
        }, [&](const FieldAddress &target, const std::any &value) {
          if (!sceneNodes_.contains(target.node) && !stagedNodes.contains(target.node)) return;
          std::unordered_set<const X3DNode *> nodes;
          if (const auto *one = std::any_cast<SFNode>(&value)) collectSubtreeNodes(one->get(), nodes);
          else if (const auto *list = std::any_cast<MFNode>(&value))
            for (const auto &child : *list) collectSubtreeNodes(child.get(), nodes);
          for (const auto *node : nodes)
            if (!sceneNodes_.contains(node) && stagedNodes.insert(node).second)
              freezeStaticChildren(node, stagedFrozen);
        });
    if (outcomes && redirected) {
      // One outcome per batch input: Applied when any of its body fields took it.
      outcomes->assign(ingress.size(), IngressOutcome::Filtered);
      for (std::size_t i = 0; i < staged.size(); ++i)
        if (staged[i] == IngressOutcome::Applied) (*outcomes)[owner[i]] = IngressOutcome::Applied;
    } else if (outcomes) {
      *outcomes = std::move(staged);
    }
    placedStaticChildren = !stagedFrozen.empty();
    cascade_.frozen_.merge(stagedFrozen);
  }

  // §29.2.5 prepareEvents joins queued input and previous-frame sensor
  // reports in the initial cascade. Camera and sensor updates can then read
  // the Viewpoint and scene changes that cascade delivered (§4.4.8.3).
  for (const auto &prepare : beforeInitialCascade_) prepare(*this);

  // Continuous changes must be current when a discrete input is handled
  // (§8.2.3). Drain the clock samples and their ROUTEs before either the
  // pending inputs or the later sensor passes can deliver discrete events.
  cascade_.sampleBeforePending([&] {
    for (const auto &system : systems_) system->sampleContinuous(now, *this);
    cascade_.process(/*freshTimestamp=*/false);
  });
  if (placedStaticChildren) rebuildStaticMembership(sceneNodes_);
  flushDetachedNodes();

  // §4.4.8.3 re-evaluate systems + drain until quiescence.
  const auto settle = [&] {
    std::size_t productions;
    do {
      for (const auto &s : systems_) {
        s->update(now, *this);
      }
      productions = cascade_.process(/*freshTimestamp=*/false);
      flushDetachedNodes();
    } while (productions != 0);
  };
  settle();
  for (const auto &s : systems_) s->endTick(now, *this);
  const std::size_t late = cascade_.process(/*freshTimestamp=*/false);
  flushDetachedNodes();
  if (late != 0) settle();
  finishPhase(&TickTimings::systemsAndCascadeMs);
  // Particles run before physics. Each simulation hook drains its output
  // routes in the current timestamp, so the next phase can use those values.
  for (const auto &phase : postCascade_)
    for (const auto &hook : phase) {
      hook(*this);
      flushDetachedNodes();
    }
  finishPhase(&TickTimings::postCascadeMs);
  state_->transforms_.propagate(dirty_);        // dirtied locals -> world transforms
  finishPhase(&TickTimings::transformsMs);
  state_->bounds_.propagate(dirty_, transforms_); // dirtied geometry -> bounds
  finishPhase(&TickTimings::boundsMs);
  if (!dirty_.changedNodes().empty()) {
    previousDirtyGeneration_ = lastDirtyGeneration_;
    lastDirtyGeneration_ = tickGeneration_;
  }
}

void X3DExecutionContext::setHeadPose(const SFVec3f &pos, const SFRotation &ori) {
  for (const float v : {pos.x, pos.y, pos.z, ori.x, ori.y, ori.z, ori.angle})
    if (!std::isfinite(v)) throw std::invalid_argument("head pose must be finite");
  state_->head_.set(pos, ori);
}

void X3DExecutionContext::process() {
  auto invocation = callbacks_.enter();
  cascade_.process(/*freshTimestamp=*/!ticking_);
  if (!ticking_) flushDetachedNodes();
}

void X3DExecutionContext::processBeforeNow(const std::function<void()> &then) {
  if (ticking_) {
    process();
    if (then) then();
    return;
  }
  struct Restore {
    double &now;
    double saved;
    ~Restore() { now = saved; }
  } restore{now_, now_};
  now_ = std::nextafter(now_, -std::numeric_limits<double>::infinity());
  process();
  if (then) then();
}

Mat4 X3DExecutionContext::worldTransform(const X3DNode *n) const {
  return transforms_.worldTransform(n);
}

Mat4 X3DExecutionContext::worldTransformAny(const X3DNode *n) const {
  return transforms_.worldTransformAny(n);
}

Mat4 X3DExecutionContext::worldTransformTracked(const X3DNode *n) const {
  return transforms_.worldTransformAny(n, &dirty_);
}

Mat4 X3DExecutionContext::worldTransformUnder(const X3DNode *parent, const X3DNode *n) const {
  return transforms_.worldTransformUnder(parent, n);
}

std::uint64_t X3DExecutionContext::transformRevision() const { return transforms_.revision(); }

std::uint64_t X3DExecutionContext::transformStructureRevision() const {
  return transforms_.structureRevision();
}

const std::vector<const X3DNode *> &X3DExecutionContext::sceneRoots() const {
  return transforms_.sceneRoots();
}

Aabb X3DExecutionContext::localBounds(const X3DNode *n) const {
  return bounds_.localBounds(n);
}

Aabb X3DExecutionContext::worldBounds(const X3DNode *n) const {
  return bounds_.localBounds(n).transformed(transforms_.worldTransformAny(n));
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

BindTransition X3DExecutionContext::lastViewpointBindTransition() const {
  return state_->lastVpTransition_;
}

void X3DExecutionContext::setLastViewpointBindTransition(BindTransition k) {
  state_->lastVpTransition_ = k;
}

void X3DExecutionContext::markViewpointJump() { state_->viewpointJumpTick_ = tickGeneration_; }

bool X3DExecutionContext::viewpointJumped(const X3DNode *layer) const {
  return layer == activeLayer() && state_->viewpointJumpTick_ == tickGeneration_;
}

void X3DExecutionContext::markViewpointLanding() { ++state_->viewpointLandingRevision_; }

std::uint64_t X3DExecutionContext::viewpointLandingRevision() const {
  return state_->viewpointLandingRevision_;
}

void X3DExecutionContext::markViewpointFramed() {
  state_->framedLayer_ = activeLayer();
  state_->viewpointFrameTick_ = tickGeneration_;
}

bool X3DExecutionContext::viewpointFramed(const X3DNode *layer) const {
  return layer == state_->framedLayer_ && state_->viewpointFrameTick_ == tickGeneration_;
}

void X3DExecutionContext::setPointer(const Ray &worldRay) { state_->pointer_.setRay(worldRay); }

void X3DExecutionContext::setPointerLayerRays(std::vector<PointerState::LayerRay> rays) {
  state_->pointer_.setLayerRays(std::move(rays));
}

void X3DExecutionContext::setPointerButton(bool down) { state_->pointer_.setButtonDown(down); }

void X3DExecutionContext::setPointerPresent(bool present) { state_->pointer_.setPresent(present); }

void X3DExecutionContext::setPointerScreen(float x, float y) { state_->pointer_.setScreen(x, y); }

void X3DExecutionContext::setPointerModifiers(unsigned modifiers) {
  state_->pointer_.setModifiers(modifiers);
}

const PointerState &X3DExecutionContext::pointerState() const {
  return ticking_ ? state_->pointerTick_ : state_->pointer_;
}

void X3DExecutionContext::setKey(int code, bool down) { state_->keys_.setKey(code, down); }

void X3DExecutionContext::pushKeyCharacter(const std::string &c, bool down) {
  state_->keys_.pushCharacter(c, down);
}

void X3DExecutionContext::pushActionKey(int code, bool down) {
  state_->keys_.pushActionKey(code, down);
}

void X3DExecutionContext::pushModifierKey(int which, bool down) {
  state_->keys_.pushModifierKey(which, down);
}

void X3DExecutionContext::pushStringTerminator() { state_->keys_.pushTerminator(); }

void X3DExecutionContext::pushStringDeletion() { state_->keys_.pushDeletion(); }

void X3DExecutionContext::clearKeyEvents() { state_->keys_.clearEvents(); }

const KeyState &X3DExecutionContext::keyState() const { return state_->keys_; }

bool X3DExecutionContext::pointerConsumedBySensor() const { return state_->pointerConsumedBySensor_; }

void X3DExecutionContext::setPointerConsumedBySensor(bool v) { state_->pointerConsumedBySensor_ = v; }

Mat4 X3DExecutionContext::worldOf(const X3DNode *node) const { return pick_.worldOf(node); }

void X3DExecutionContext::setParticlePickSource(PickSystem::ParticleSource source) {
  state_->pick_.setParticleSource(std::move(source));
}

std::shared_ptr<const extract::MeshData> X3DExecutionContext::particlePickMesh(const X3DNode *system) const {
  return pick_.particleMesh(system);
}

void X3DExecutionContext::setTextBoundsMetrics(extract::FontMetrics metrics, extract::FontShaper shaper) {
  state_->bounds_.setFontMetrics(std::move(metrics), std::move(shaper));
}

void X3DExecutionContext::setParticleBoundsSource(BoundsSystem::ParticleSource source) {
  state_->bounds_.setParticleSource(std::move(source));
}

void X3DExecutionContext::markBoundsChanged(X3DNode *n) {
  if (n) dirty_.markDirty(n, DirtyBounds);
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

bool X3DExecutionContext::pointerReservedForNavigation() const {
  if (!(pointerState().modifiers & kModifierShift)) return false;
  const auto *info = dynamic_cast<const x3d::nodes::NavigationInfo *>(boundNavigationInfo());
  const auto *navigation = findSystem<NavigationSystem>();
  const auto mode = navigation ? navigation->effectiveMode(info) : resolveNavigationMode(info);
  return mode == NavigationMode::Explore;
}

const FieldInfo *X3DExecutionContext::FieldEvent::info() const {
  resolve();
  return info_;
}

X3DFieldType X3DExecutionContext::FieldEvent::type() const {
  resolve();
  return type_;
}

AccessType X3DExecutionContext::FieldEvent::access() const {
  resolve();
  return access_;
}

std::optional<FieldValue> X3DExecutionContext::FieldEvent::fieldValue() const {
  return FieldValue::fromAny(type(), value);
}

X3DExecutionContext::FieldEvent::operator const FieldAddress &() const { return address; }

X3DExecutionContext::FieldEvent::FieldEvent(
    const FieldAddress &a, const std::any &v, double t, std::uint64_t n, const DynamicFieldStore *author)
    : address(a), node(a.node), field(a.field), value(v), time(t), turn(n), author_(author) {}

X3DExecutionContext::FieldEvent::FieldEvent(
    const FieldAddress &a, const std::any &v, double t, std::uint64_t n, X3DFieldType type)
    : address(a), node(a.node), field(a.field), value(v), time(t), turn(n), author_(nullptr),
      resolved_(true), type_(type), access_(AccessType::OutputOnly) {}

X3DExecutionContext::ListenerId X3DExecutionContext::addFieldWriteListener(FieldListener l) {
  return addFieldWriteListener(nullptr, std::move(l));
}

void X3DExecutionContext::FieldEvent::resolve() const {
  if (resolved_) return;
  resolved_ = true;
  if (!node) return;
  if ((info_ = findField(*node, field))) {
    type_ = info_->type;
    access_ = info_->access;
    return;
  }
  if (author_)
    for (const auto &f : author_->authorFields(*node))
      if (f.x3dName == field) { type_ = f.type; access_ = f.access; return; }
}

auto X3DExecutionContext::addFieldWriteListener(const X3DNode *owner, FieldListener l) -> ListenerId {
  const ListenerId id = state_->nextListenerId_++;
  writable(state_->fieldWriteListeners_).push_back({id, owner, std::move(l)});
  state_->listenerIndex_[id] = {State::ListenerKind::Global, owner};
  return id;
}

auto X3DExecutionContext::addNodeFieldWriteListener(const X3DNode *node, FieldListener l) -> ListenerId {
  const ListenerId id = state_->nextListenerId_++;
  writable(state_->nodeFieldWriteListeners_)[node].push_back({id, std::move(l)});
  state_->listenerIndex_[id] = {State::ListenerKind::Node, node};
  return id;
}

auto X3DExecutionContext::observe(const X3DNode *node, std::string_view field, FieldListener l) -> ListenerId {
  if (!node || !l) throw std::invalid_argument("observe needs a node and a callback");
  std::string canonical = resolveFieldAlias(node, *authorFields_, std::string(field));
  if (auto output = protoOutputField(*node, canonical)) {
    const ListenerId id = state_->nextListenerId_++;
    writable(state_->fieldObservers_)[node].push_back({id, canonical, std::move(l), true});
    state_->listenerIndex_[id] = {State::ListenerKind::Field, node};
    return id;
  }
  // An inputOutput interface observes the first connected body field.
  if (const auto iface = protoInterfaceField(node, std::string(field), true)) {
    if (iface->access != AccessType::InputOutput && iface->access != AccessType::OutputOnly)
      throw std::invalid_argument("observe needs a readable field: " + iface->name);
    node = iface->targets.front().node;
    canonical = resolveFieldAlias(node, *authorFields_, iface->targets.front().field);
  }
  bool found = false;
  for (const auto &info : effectiveFields(*node, *authorFields_)) {
    if (info.x3dName != canonical) continue;
    if ((info.access != AccessType::InputOutput && info.access != AccessType::OutputOnly) ||
        !info.get)
      throw std::invalid_argument("observe needs a readable field: " + canonical);
    found = true;
    break;
  }
  if (!found) throw std::invalid_argument("observe: unknown field " + canonical);
  const ListenerId id = state_->nextListenerId_++;
  writable(state_->fieldObservers_)[node].push_back({id, canonical, std::move(l)});
  state_->listenerIndex_[id] = {State::ListenerKind::Field, node};
  return id;
}

bool X3DExecutionContext::removeListener(ListenerId id) {
  auto it = state_->listenerIndex_.find(id);
  if (it == state_->listenerIndex_.end()) return false;
  const auto [kind, node] = it->second;
  state_->listenerIndex_.erase(it);
  ++state_->listenerRemovals_;
  auto drop = [id](auto &v) {
    v.erase(std::remove_if(v.begin(), v.end(), [id](const auto &e) { return e.id == id; }), v.end());
  };
  switch (kind) {
  case State::ListenerKind::Global: drop(writable(state_->fieldWriteListeners_)); break;
  case State::ListenerKind::Node: {
    auto &map = writable(state_->nodeFieldWriteListeners_);
    if (auto f = map.find(node); f != map.end()) { drop(f->second); if (f->second.empty()) map.erase(f); }
    break;
  }
  case State::ListenerKind::Field: {
    auto &map = writable(state_->fieldObservers_);
    if (auto f = map.find(node); f != map.end()) { drop(f->second); if (f->second.empty()) map.erase(f); }
    break;
  }
  case State::ListenerKind::Detach: drop(writable(state_->detachListeners_)); break;
  }
  return true;
}

void X3DExecutionContext::removeFieldWriteListeners(const X3DNode *owner) {
  ++state_->listenerRemovals_;
  auto owned = [owner](const State::GlobalListener &e) { return e.owner == owner; };
  if (owner && std::any_of(state_->fieldWriteListeners_->begin(), state_->fieldWriteListeners_->end(), owned)) {
    auto &list = writable(state_->fieldWriteListeners_);
    for (const auto &e : list) if (e.owner == owner) state_->listenerIndex_.erase(e.id);
    list.erase(std::remove_if(list.begin(), list.end(), owned), list.end());
  }
  if (auto f = state_->nodeFieldWriteListeners_->find(owner); f != state_->nodeFieldWriteListeners_->end()) {
    for (const auto &e : f->second) state_->listenerIndex_.erase(e.id);
    writable(state_->nodeFieldWriteListeners_).erase(owner);
  }
  if (auto f = state_->fieldObservers_->find(owner); f != state_->fieldObservers_->end()) {
    for (const auto &e : f->second) state_->listenerIndex_.erase(e.id);
    writable(state_->fieldObservers_).erase(owner);
  }
}

auto X3DExecutionContext::addNodeDetachListener(NodeDetachListener fn) -> ListenerId {
  const ListenerId id = state_->nextListenerId_++;
  writable(state_->detachListeners_).push_back({id, std::move(fn)});
  state_->listenerIndex_[id] = {State::ListenerKind::Detach, nullptr};
  return id;
}

namespace {
FieldWriteEffects prepareField(const X3DNode &, const FieldInfo &);
}

void X3DExecutionContext::installFieldWriteObserver() {
  cascade_.context_ = this;
  cascade_.prepareField_ = prepareField;
  cascade_.normalizeInput_ = normalizeMotionFrame;
  cascade_.observer_ = [this](const FieldAddress &a, std::any retained, const std::any &value,
                              const FieldWriteEffects *effects) {
    onFieldWritten(a, std::move(retained), value, effects);
  };
  // A node is never its own ancestor (§4.3.2): a node-field write that would
  // make it one (a Script adding a Group's ancestor to its children) is
  // refused, as the load-time CycleBreaker severs such an edge.
  cascade_.fieldFilter_ = [this](const FieldAddress &a, const std::any &value, const FieldWriteEffects *effects) {
    if (!a.node) return true;
    if (retiringBindingSources_.contains(a.node))
      return a.field == "isBound" || a.field == "bindTime";
    const bool nodeValue = carriesNodes(value);
    if (effects && effects->animationValue && !nodeValue) return true;
    if (isStaticGroupField(a.node, a.field)) return false;
    if (!acceptsFieldValue(*this, scene_, *a.node, a.field, value, nodeValue)) return false;
    if (!nodeValue) return true;
    if (a.field != "removeChildren" && wouldCrossStaticGroup(value)) return false;
    // The field must be a containment field of the node itself.
    const FieldInfo *f = findField(*a.node, a.field);
    if (!f || !f->isNode() || reportsOnly(*f)) return true;
    return acceptsHAnimInput(*this, scene_, *a.node, *f, value) && !wouldContain(*a.node, value);
  };
}

bool X3DExecutionContext::wouldCrossStaticGroup(const std::any &value,
    const std::unordered_set<const X3DNode *> *stagedNodes,
    const std::unordered_set<const X3DNode *> *stagedFrozen) const {
  using Placement = std::pair<const X3DNode *, const X3DNode *>;
  std::vector<Placement> pending;
  const auto push = [&](const std::any &nodes, const X3DNode *scope) {
    if (const auto *one = std::any_cast<SFNode>(&nodes)) {
      if (*one) pending.emplace_back(one->get(), scope);
    } else if (const auto *list = std::any_cast<MFNode>(&nodes)) {
      for (const auto &entry : *list)
        if (entry) pending.emplace_back(entry.get(), scope);
    }
  };
  push(value, nullptr);
  const auto placed = [&](const X3DNode *node) {
    return sceneNodes_.contains(node) || (stagedNodes && stagedNodes->contains(node));
  };
  const auto frozen = [&](const X3DNode *node) {
    return isStaticDescendant(node) || (stagedFrozen && stagedFrozen->contains(node));
  };
  std::unordered_map<const X3DNode *, const X3DNode *> placements;
  while (!pending.empty()) {
    // Not bound: clang 14 cannot capture structured bindings in the lambdas below.
    const X3DNode *const node = pending.back().first;
    const X3DNode *const scope = pending.back().second;
    pending.pop_back();
    const auto [first, fresh] = placements.try_emplace(node, scope);
    if (!fresh) {
      if (first->second != scope) return true;
      continue;
    }
    const bool inScene = placed(node);
    if (scope) {
      // A newly inserted StaticGroup cannot capture a node already in use.
      // A group already in the scene may be reused with its whole subtree.
      if (inScene && (!placed(scope) || !frozen(node)))
        return true;
    } else if (frozen(node)) {
      return true;
    }
    if (inScene) continue;
    const bool isGroup = dynamic_cast<const x3d::nodes::StaticGroup *>(node) != nullptr;
    forEachSceneChild(inlineScenes(), *node, [&](const FieldInfo &field, const auto &child) {
      if (!reportsOnly(field))
        pending.emplace_back(child.get(), isGroup && field.x3dName == "children" ? node : scope);
    });
    for (const auto &field : authorFields_->authorFields(*node))
      if (field.get && field.isNode() && !reportsOnly(field)) push(field.get(*node), scope);
  }
  return false;
}

bool X3DExecutionContext::wouldContain(const X3DNode &node, const std::any &value) const {
  std::vector<const X3DNode *> pending;
  if (const auto *one = std::any_cast<SFNode>(&value)) {
    if (*one) pending.push_back(one->get());
  } else if (const auto *list = std::any_cast<MFNode>(&value)) {
    for (const auto &n : *list)
      if (n) pending.push_back(n.get());
  }
  if (pending.empty()) return false;
  // Only containment fields count, as for CycleBreaker: a Script's SFNode
  // field may name its ancestor.
  std::unordered_set<const X3DNode *> seen;
  while (!pending.empty()) {
    const X3DNode *n = pending.back();
    pending.pop_back();
    if (n == &node) return true;
    if (!seen.insert(n).second) continue;
    forEachSceneChild(inlineScenes(), *n, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &child) {
      if (!reportsOnly(f)) pending.push_back(child.get());
    });
  }
  return false;
}

Mat4 X3DExecutionContext::frameOf(const X3DNode *node) const {
  if (!layerIndex().hasScreenNodes()) return worldOf(node);
  std::vector<const X3DNode *> ancestors; // parent first
  const Mat4 plain = pick_.worldOf(node, &ancestors);
  if (!std::any_of(ancestors.begin(), ancestors.end(),
                   [](const X3DNode *n) { return layout::isLayoutFrame(n); }))
    return plain;
  extract::PathKey path(ancestors.rbegin(), ancestors.rend());
  path.push_back(node);
  return layoutPathFrame(path, node);
}

Aabb X3DExecutionContext::visibleSceneBounds() const {
  return extract::SceneExtractor::visibleGeometryBounds(*this);
}

std::optional<X3DExecutionContext::SoundPlacements> X3DExecutionContext::visibleSoundPlacements() const {
  if (!scene_) return std::nullopt;
  return extract::SceneExtractor::visibleSoundPlacements(*this);
}

std::optional<std::vector<X3DExecutionContext::SoundInstance>>
X3DExecutionContext::visibleSoundInstances() const {
  if (!scene_) return std::nullopt;
  return extract::SceneExtractor::visibleSoundInstances(*this);
}

Mat4 X3DExecutionContext::layoutPathFrame(const extract::PathKey &path, const X3DNode *node) const {
  const X3DNode *layer = layering::layerOfPath(path);
  const layout::FrameSource frames = frameSource();
  Mat4 m = pick_.liveWorld(path, cameraWorldPosition(layer), cameraWorldUp(layer), &frames);
  if (TransformSystem::isTransform(node)) m = m * TransformSystem::localMatrix(node, geoProjection());
  return m;
}

Mat4 X3DExecutionContext::worldOf(const X3DNode *node, const extract::PathKey &viaPath) const {
  for (std::size_t i = viaPath.size(); i-- > 0;) {
    bool parent = false;
    forEachSceneChild(inlineScenes(), *viaPath[i], [&](const x3d::core::FieldInfo &,
                                      const std::shared_ptr<X3DNode> &c) {
      parent = parent || c.get() == node;
    });
    if (!parent) continue;
    extract::PathKey prefix(viaPath.begin(), viaPath.begin() + static_cast<std::ptrdiff_t>(i + 1));
    prefix.push_back(node);
    return layoutPathFrame(prefix, node);
  }
  return worldOf(node);
}

PickResult X3DExecutionContext::pick(const Ray &worldRay) const {
  pickCalls_.fetch_add(1, std::memory_order_relaxed);
  const layout::FrameSource frames = frameSource();
  return pick_.pickClosest(worldRay, bounds_, cameraWorldPosition(), cameraWorldUp(),
                           x3d::kMaxGraphWalkVisits, &transforms_, PickLayer{}, &frames);
}

PickResult X3DExecutionContext::pick(const Ray &worldRay, const X3DNode *layer) const {
  pickCalls_.fetch_add(1, std::memory_order_relaxed);
  const layout::FrameSource frames = frameSource();
  return pick_.pickClosest(worldRay, bounds_, cameraWorldPosition(layer),
                           cameraWorldUp(layer), x3d::kMaxGraphWalkVisits, &transforms_,
                           PickLayer{true, layer}, &frames);
}

PickResult X3DExecutionContext::pickPointer() const {
  const PointerState &ps = pointerState();
  if (ps.layerRays.empty()) return pick(ps.ray);
  for (auto it = ps.layerRays.rbegin(); it != ps.layerRays.rend(); ++it) {
    PickResult hit = pickPointerLayer(*it);
    if (hit.hit) return hit;
  }
  return {};
}

PickResult X3DExecutionContext::pickPointerLayer(const PointerState::LayerRay &bearing) const {
  if (!(bearing.pickDistance > 0)) return {};
  PickResult hit = pick(bearing.ray, bearing.layer);
  return hit.distance <= bearing.pickDistance ? hit : PickResult{};
}

PickResult X3DExecutionContext::collide(const Ray &worldRay, float maxDist,
                                        std::vector<X3DNode *> *groups) const {
  return pick_.castCollidable(worldRay, maxDist, groups, kMaxGraphWalkVisits, activeLayer());
}

PickResult X3DExecutionContext::collideAvatar(const AvatarSweep &sweep,
                                              std::vector<X3DNode *> *groups) const {
  return pick_.castCollidable(sweep.centerPath, sweep.travel, groups, kMaxGraphWalkVisits,
                              activeLayer(), &sweep);
}

bool X3DExecutionContext::isUnboundLayoutLayer(const X3DNode *layer) const {
  return layer && layer->nodeTypeName() == "LayoutLayer" && !boundViewpoint(layer);
}

Mat4 X3DExecutionContext::layoutLayerView() { return Mat4::translation(SFVec3f{0, 0, -10}); }

std::vector<ViewpointDesc> X3DExecutionContext::viewpoints() {
  return viewpoints(activeLayer());
}

void X3DExecutionContext::setSurface(const layout::Surface &surface) { state_->surface_ = surface; }

const layout::Surface &X3DExecutionContext::surface() const { return state_->surface_; }

layout::FrameSource X3DExecutionContext::frameSource() const {
  return {[this](const X3DNode *layer) { return cameraOf(layer); }, state_->surface_};
}

Mat4 X3DExecutionContext::viewMatrix(const X3DNode *layer) const {
  return cameraPose(layer).inverse();
}

SFVec3f X3DExecutionContext::cameraWorldPosition(const X3DNode *layer) const {
  return cameraPose(layer).transformPoint(SFVec3f{0, 0, 0});
}

SFVec3f X3DExecutionContext::cameraWorldUp(const X3DNode *layer) const {
  return cameraPose(layer).transformDirection(SFVec3f{0, 1, 0});
}

Mat4 X3DExecutionContext::viewMatrix() const { return cameraPose().inverse(); }

Mat4 X3DExecutionContext::defaultViewerPose() { return Mat4::translation(SFVec3f{0, 0, 10}); }

void X3DExecutionContext::setViewpointOffset(X3DNode *vp, const ViewpointOffset &off) {
  state_->offsets_[vp] = off;
}

void X3DExecutionContext::clearViewerWorldPose() { state_->viewerWorldPose_.reset(); }

const HeadPose &X3DExecutionContext::headPose() const { return state_->head_; }

SFVec3f X3DExecutionContext::cameraWorldPosition() const {
  return cameraPose().transformPoint(SFVec3f{0, 0, 0});
}

SFVec3f X3DExecutionContext::cameraWorldUp() const {
  return cameraPose().transformDirection(SFVec3f{0, 1, 0});
}

extract::CameraDesc X3DExecutionContext::cameraOf(const X3DNode *layer) const {
  extract::CameraDesc cam;
  cam.viewMatrix = viewMatrix(layer);
  const auto *vp = boundViewpoint(layer);
  if (!vp) vp = defaultNavigationViewpoint(layer);
  applyViewpointProjection(cam, vp, boundNavigationInfo(layer));
  if (!vp && isUnboundLayoutLayer(layer)) {
    cam.ortho = true;
    cam.orthoFieldOfView = {-1, -1, 1, 1};
  }
  return cam;
}

namespace {

ViewpointGroupDesc describeViewpointGroup(X3DExecutionContext &ctx, const X3DNode &group,
                                          const Mat4 &world, const SFVec3f &eye) {
  ViewpointGroupDesc desc;
  desc.id = ctx.idOf(&group);
  desc.node = &group;
  desc.description = geombounds::getField<std::string>(group, "description", {});
  desc.displayed = geombounds::getField<bool>(group, "displayed", true);
  desc.retainUserOffsets = geombounds::getField<bool>(group, "retainUserOffsets", false);
  // §23.4.7 uses the ProximitySensor box in the group's placement frame,
  // with an explicit always-usable exception for an all-zero size.
  const SFVec3f size = geombounds::getField<SFVec3f>(group, "size", {0, 0, 0});
  if (size == SFVec3f{0, 0, 0}) return desc;
  desc.inRange = false;
  if (!(size.x > 0 && size.y > 0 && size.z > 0)) return desc;
  if (const auto inv = world.tryInverse()) {
    const SFVec3f local = inv->transformPoint(eye);
    const auto center = geombounds::getField<SFVec3f>(group, "center", {0, 0, 0});
    desc.inRange = std::fabs(local.x - center.x) <= size.x * 0.5f &&
                   std::fabs(local.y - center.y) <= size.y * 0.5f &&
                   std::fabs(local.z - center.z) <= size.z * 0.5f;
  }
  return desc;
}

enum class GroupEligibility { Outside, Hidden, Listed };

struct GroupPlacement {
  std::vector<ViewpointGroupDesc> groups;
  GroupEligibility eligibility;
  std::size_t documentOrder;
};

using GroupChains = std::unordered_map<const X3DNode *, GroupPlacement>;

GroupChains groupChains(X3DExecutionContext &ctx, const X3DNode *layer,
                        const std::vector<std::weak_ptr<X3DNode>> &roots,
                        const ProtoPeersByPrimary &peers, const X3DNode *viewpoint = nullptr) {
  GroupChains out;
  std::unordered_set<const X3DNode *> activePeerPlacements;
  std::vector<ViewpointGroupDesc> groups;
  extract::PathKey path;
  WalkBudget budget(kMaxGraphWalkVisits);
  const auto eye = ctx.cameraWorldPosition(layer);
  const auto walk = [&](auto &self, const X3DNode *node, const Mat4 &parentWorld,
                        GroupEligibility parentEligibility, bool parentInLayout) -> void {
    if (!node || !budget.spend() || path.size() + activePeerPlacements.size() >= kMaxNestingDepth ||
        std::find(path.begin(), path.end(), node) != path.end() ||
        activePeerPlacements.contains(node))
      return;
    auto eligibility = parentEligibility;
    if (dynamic_cast<const x3d::nodes::X3DViewpointNode *>(node) &&
        (!viewpoint || viewpoint == node)) {
      const auto found = out.find(node);
      if (found == out.end()) {
        out.emplace(node, GroupPlacement{groups, eligibility, out.size()});
      } else if (found->second.eligibility < eligibility) {
        found->second.groups = groups;
        found->second.eligibility = eligibility;
      }
    }

    path.push_back(node);
    const bool inLayout = parentInLayout || layout::isLayoutFrame(node);
    Mat4 world = parentWorld;
    if (inLayout) world = ctx.layoutPathFrame(path, node);
    else if (TransformSystem::isTransform(node))
      world = world * TransformSystem::localMatrix(node, ctx.geoProjection());

    const bool isGroup = node->nodeTypeName() == "ViewpointGroup";
    if (isGroup) {
      groups.push_back(describeViewpointGroup(ctx, *node, world, eye));
      const auto &desc = groups.back();
      const auto own = !desc.inRange ? GroupEligibility::Outside
                    : desc.displayed ? GroupEligibility::Listed : GroupEligibility::Hidden;
      eligibility = std::min(eligibility, own);
    }
    forEachSceneChild(ctx.inlineScenes(), *node, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &child) {
      if (f.x3dName != "metadata" && !reportsOnly(f))
        self(self, child.get(), world, eligibility, inLayout);
    });
    if (isGroup) groups.pop_back();
    path.pop_back();

    const auto placement = peers.find(node);
    if (placement != peers.end()) {
      activePeerPlacements.insert(node);
      for (const auto *peer : placement->second)
        self(self, peer, parentWorld, parentEligibility, parentInLayout);
      activePeerPlacements.erase(node);
    }
  };

  // Each layer has its own viewpoint list and its own viewer. Begin at the
  // explicit layer node or at the roots belonging to layer zero.
  if (layer) {
    if (const auto *set = ctx.layerIndex().layerSet()) path.push_back(set);
    walk(walk, layer, Mat4::identity(), GroupEligibility::Listed, false);
  } else {
    std::unordered_set<const X3DNode *> placed;
    for (const auto &[primary, secondaries] : peers)
      placed.insert(secondaries.begin(), secondaries.end());
    for (const auto &slot : roots)
      if (const auto root = slot.lock(); root && !layering::isLayerSet(root.get()) &&
          !placed.contains(root.get()))
        walk(walk, root.get(), Mat4::identity(), GroupEligibility::Listed, false);
  }
  return out;
}

} // namespace

std::vector<ViewpointGroupDesc> X3DExecutionContext::viewpointGroupsOf(const X3DNode *vp) {
  if (!vp) return {};
  auto chains = groupChains(*this, layerOf(vp), sceneRoots_, orderedProtoPeers(), vp);
  const auto it = chains.find(vp);
  return it == chains.end() ? std::vector<ViewpointGroupDesc>{} : std::move(it->second.groups);
}

bool X3DExecutionContext::viewpointRetainsOffsets(const X3DNode *vp) {
  if (!vp) return false;
  if (geombounds::getField<bool>(*vp, "retainUserOffsets", false)) return true;
  const auto groups = viewpointGroupsOf(vp);
  return std::any_of(groups.begin(), groups.end(), [](const ViewpointGroupDesc &group) {
    return group.retainUserOffsets;
  });
}

std::vector<ViewpointDesc> X3DExecutionContext::viewpoints(const X3DNode *layer) {
  std::vector<ViewpointDesc> out;
  const X3DNode *nav = boundNavigationInfo(layer);
  const X3DNode *bound = boundViewpoint(layer);
  auto chains = groupChains(*this, layer, sceneRoots_, orderedProtoPeers());
  auto viewpoints = state_->bindings_.enrolled("Viewpoint", layer);
  // The bind stack tracks enrollment. The optional list tracks scene order
  // (§23.2.5), including when an earlier Inline finishes loading later.
  const auto orderOf = [&](const X3DNode *vp) {
    const auto found = chains.find(vp);
    return found == chains.end() ? chains.size() : found->second.documentOrder;
  };
  std::stable_sort(viewpoints.begin(), viewpoints.end(), [&](const X3DNode *a, const X3DNode *b) {
    return orderOf(a) < orderOf(b);
  });
  for (X3DNode *vp : viewpoints) {
    const auto placement = chains.find(vp);
    if (sceneGraphBuilt_ && placement == chains.end()) continue;
    ViewpointDesc d;
    d.id = idOf(vp);
    d.node = vp;
    d.description = geombounds::getField<std::string>(*vp, "description", {});
    d.worldPose = pick_.worldOf(vp) * viewpointLocalPose(*vp);
    d.camera.viewMatrix = d.worldPose.inverse();
    applyViewpointProjection(d.camera, vp, nav);
    d.bound = vp == bound;
    if (placement != chains.end()) {
      d.groups = std::move(placement->second.groups);
      d.usable = placement->second.eligibility != GroupEligibility::Outside;
      d.listed = placement->second.eligibility == GroupEligibility::Listed;
    }
    out.push_back(std::move(d));
  }
  return out;
}

void X3DExecutionContext::applyViewpointProjection(extract::CameraDesc &cam, const X3DNode *vp,
                                                   const X3DNode *nav) {
  float nearD = -1.0f, farD = -1.0f;
  if (vp) {
    if (vp->nodeTypeName() == "OrthoViewpoint") {
      cam.ortho = true;
      cam.orthoFieldOfView = layering::read<std::vector<float>>(*vp, "fieldOfView", {});
    } else {
      cam.fieldOfView = layering::read<float>(*vp, "fieldOfView", 0.7854f);
    }
    nearD = layering::read<float>(*vp, "nearDistance", -1.0f);
    farD = layering::read<float>(*vp, "farDistance", -1.0f);
  }
  const auto usableDistance = [](float value) { return value > 0.0f && std::isfinite(value); };
  if (nav) {
    if (!usableDistance(nearD)) {
      const auto avatar = layering::read<std::vector<float>>(*nav, "avatarSize", {});
      if (!avatar.empty() && avatar.front() > 0.0f) nearD = 0.5f * avatar.front();
    }
    if (!usableDistance(farD)) farD = layering::read<float>(*nav, "visibilityLimit", 0.0f);
  }
  if (usableDistance(nearD)) cam.nearPlane = nearD;
  cam.farLimited = usableDistance(farD);
  if (cam.farLimited) {
    cam.farPlane = farD;
  } else if (cam.nearPlane >= cam.farPlane) {
    // With no scene limit the projection still needs a finite far plane.
    constexpr double maxDistance = std::numeric_limits<float>::max();
    cam.farPlane = static_cast<float>(std::min(2.0 * cam.nearPlane, maxDistance));
  }
  // Incompatible authored distances are diagnosed by validation. Keep the
  // effective camera usable for tolerant loading and later ROUTE writes.
  if (cam.nearPlane >= cam.farPlane) {
    cam.nearPlane = 0.5f * cam.farPlane;
    if (cam.nearPlane == 0.0f) {
      cam.nearPlane = cam.farPlane;
      cam.farPlane = std::nextafter(cam.farPlane, 1.0f);
    }
  }
}

Mat4 X3DExecutionContext::cameraPose(const X3DNode *layer) const {
  if (layer == activeLayer()) return cameraPose();
  X3DNode *vp = boundViewpoint(layer);
  if (!vp) return defaultNavigationPose(layer);
  return viewpointOffset(vp).worldEye(pick_.worldOf(vp) * viewpointLocalPose(*vp));
}

Mat4 X3DExecutionContext::cameraPose() const {
  if (state_->viewerWorldPose_) return *state_->viewerWorldPose_;
  return viewerBasePose() *
         (Mat4::translation(state_->head_.position) * Mat4::rotation(state_->head_.orientation));
}

Mat4 X3DExecutionContext::viewerBasePose() const {
  X3DNode *vp = boundViewpoint();
  return vp ? viewpointOffset(vp).worldEye(boundViewpointWorldPose())
            : defaultNavigationPose(activeLayer());
}

X3DNode *X3DExecutionContext::navigationViewpoint() {
  if (auto *vp = boundViewpoint()) return vp;
  const auto *layer = activeLayer();
  if (const auto found = state_->defaultViewpoints_.find(layer); found != state_->defaultViewpoints_.end())
    return found->second.get();
  std::unique_ptr<X3DNode> implicit;
  if (isUnboundLayoutLayer(layer)) implicit = std::make_unique<nodes::OrthoViewpoint>();
  else implicit = std::make_unique<nodes::Viewpoint>();
  return state_->defaultViewpoints_.emplace(layer, std::move(implicit)).first->second.get();
}

const X3DNode *X3DExecutionContext::defaultNavigationViewpoint(const X3DNode *layer) const {
  const auto found = state_->defaultViewpoints_.find(layer);
  return found == state_->defaultViewpoints_.end() ? nullptr : found->second.get();
}

Mat4 X3DExecutionContext::defaultNavigationPose(const X3DNode *layer) const {
  const auto *vp = defaultNavigationViewpoint(layer);
  return vp ? viewpointOffset(vp).worldEye(viewpointLocalPose(*vp)) : defaultViewerPose();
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

const ViewpointOffset & X3DExecutionContext::viewpointOffset(const X3DNode *vp) const {
  static const ViewpointOffset kIdentity{};
  auto it = state_->offsets_.find(vp);
  return it == state_->offsets_.end() ? kIdentity : it->second;
}

bool X3DExecutionContext::setViewerWorldPose(const Mat4 &pose) {
  auto rigid = rigidViewerPose(pose);
  if (!rigid) return false;
  state_->viewerWorldPose_ = *rigid;
  return true;
}

bool X3DExecutionContext::setViewVolumes(std::span<const Mat4> worldToClip) {
  auto *system = findSystem<ViewDependentSystem>();
  return system && system->setViewVolumes(worldToClip);
}

std::optional<Mat4> X3DExecutionContext::rigidViewerPose(const Mat4 &pose) {
  for (float v : pose.m)
    if (!std::isfinite(v)) return std::nullopt;
  const float tol = kViewerPoseTolerance;
  if (std::fabs(pose.m[3]) > tol || std::fabs(pose.m[7]) > tol ||
      std::fabs(pose.m[11]) > tol || std::fabs(pose.m[15] - 1.0f) > tol)
    return std::nullopt;
  using V = std::array<double, 3>;
  auto col = [&](int c) { return V{pose.m[c * 4], pose.m[c * 4 + 1], pose.m[c * 4 + 2]}; };
  auto dot = [](const V &a, const V &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
  const V x = col(0), y = col(1), z = col(2);
  for (const V &c : {x, y, z})
    if (std::fabs(dot(c, c) - 1.0) > 2.0 * tol) return std::nullopt;
  if (std::fabs(dot(x, y)) > tol || std::fabs(dot(y, z)) > tol ||
      std::fabs(dot(x, z)) > tol)
    return std::nullopt;
  const V cr{x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2],
             x[0] * y[1] - x[1] * y[0]};
  if (dot(cr, z) <= 0.0) return std::nullopt; // reflection
  // Gram-Schmidt: keep x's direction, then y's plane; z completes the frame.
  auto norm = [&](V v) {
    const double l = std::sqrt(dot(v, v));
    return V{v[0] / l, v[1] / l, v[2] / l};
  };
  const V nx = norm(x);
  const double d = dot(nx, y);
  const V ny = norm(V{y[0] - d * nx[0], y[1] - d * nx[1], y[2] - d * nx[2]});
  const V nz{nx[1] * ny[2] - nx[2] * ny[1], nx[2] * ny[0] - nx[0] * ny[2],
             nx[0] * ny[1] - nx[1] * ny[0]};
  Mat4 out = pose;
  for (int r = 0; r < 3; ++r) {
    out.m[r] = static_cast<float>(nx[r]);
    out.m[4 + r] = static_cast<float>(ny[r]);
    out.m[8 + r] = static_cast<float>(nz[r]);
  }
  out.m[3] = out.m[7] = out.m[11] = 0.0f;
  out.m[15] = 1.0f;
  return out;
}

void X3DExecutionContext::retainNodes(const std::vector<std::shared_ptr<X3DNode>> &nodes) {
  std::unordered_set<const X3DNode *> retained;
  std::vector<X3DNode *> order;
  for (const auto &node : nodes) {
    if (!node) continue;
    retainedNodes_.push_back(node);
    collectSubtreeRefs(node, sceneNodes_, state_->nodeRefs_, order);
    collectSubtreeNodes(node.get(), retained);
  }
  for (auto *node : order) attachedOwners_.try_emplace(node, sceneNodeRef(node));
  for (const auto *node : retained) freezeStaticChildren(node, cascade_.frozen_);
}

void X3DExecutionContext::collectSubtreeRefs(const std::shared_ptr<X3DNode> &root,
                                             std::unordered_set<const X3DNode *> &nodes, NodeRefs &refs,
                                             std::vector<X3DNode *> &order, std::size_t depth) const {
  if (!root || depth >= kMaxNestingDepth || !nodes.insert(root.get()).second) return;
  refs[root.get()] = root;
  order.push_back(root.get());
  forEachSceneChild(inlineScenes(), *root, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
    collectSubtreeRefs(child, nodes, refs, order, depth + 1);
  });
  for (const auto &field : authorFields_->authorFields(*root)) {
    if (!field.get) continue;
    if (field.type == X3DFieldType::SFNode) {
      const auto value = field.get(*root);
      if (const auto *child = std::any_cast<SFNode>(&value))
        collectSubtreeRefs(*child, nodes, refs, order, depth + 1);
    } else if (field.type == X3DFieldType::MFNode) {
      const auto value = field.get(*root);
      if (const auto *children = std::any_cast<MFNode>(&value))
        for (const auto &child : *children) collectSubtreeRefs(child, nodes, refs, order, depth + 1);
    }
  }
}

bool X3DExecutionContext::removedNode(const X3DNode *node) {
  if (cascade_.loose_.empty() && retiringBindingSources_.empty() && cascade_.removed_.empty())
    return false;
  clearDeadLoose(node);
  if (retiringBindingSources_.contains(node)) return true;
  if (!cascade_.removed_.count(node)) return false;
  // A new node at a destroyed parked node's address starts clean, even
  // before the amortized purge reaches that entry.
  if (auto parked = state_->parkedRoutes_.find(node);
      parked != state_->parkedRoutes_.end() && parked->second.expired()) {
    graph_.removeNodes({node});
    cascade_.forgetDispatchHistory({node});
    state_->parkedRoutes_.erase(parked);
    cascade_.removed_.erase(node);
    return false;
  }
  return true;
}

void X3DExecutionContext::purgeParkedRoutes() {
  constexpr std::size_t kParkedPurgeMin = 64;
  // Amortized past kParkedPurgeMin entries: scan once the parked set has
  // doubled since the last scan, so a host that retains many removed nodes
  // does not pay for them on every edit. removedNode() and attachNode() clear
  // a destroyed entry whose address is reused before that.
  if (cascade_.loose_.size() < kParkedPurgeMin || cascade_.loose_.size() >= state_->loosePurgeAt_) {
    std::unordered_set<const X3DNode *> deadLoose;
    for (const auto &[node, ref] : cascade_.loose_)
      if (ref.expired()) deadLoose.insert(node);
    if (!deadLoose.empty()) {
      graph_.removeNodes(deadLoose);
      cascade_.forgetDispatchHistory(deadLoose);
    }
    for (const X3DNode *n : deadLoose) cascade_.loose_.erase(n);
    state_->loosePurgeAt_ = std::max<std::size_t>(kParkedPurgeMin, 2 * cascade_.loose_.size());
  }
  if (state_->parkedRoutes_.size() >= kParkedPurgeMin &&
      state_->parkedRoutes_.size() < state_->parkedPurgeAt_) return;
  std::unordered_set<const X3DNode *> dead;
  for (const auto &[node, ref] : state_->parkedRoutes_)
    if (ref.expired()) dead.insert(node);
  if (dead.empty()) {
    state_->parkedPurgeAt_ = std::max<std::size_t>(kParkedPurgeMin, 2 * state_->parkedRoutes_.size());
    return;
  }
  graph_.removeNodes(dead);
  cascade_.forgetDispatchHistory(dead);
  for (const X3DNode *n : dead) {
    state_->parkedRoutes_.erase(n);
    cascade_.removed_.erase(n);
  }
  state_->parkedPurgeAt_ = std::max<std::size_t>(kParkedPurgeMin, 2 * state_->parkedRoutes_.size());
}

void X3DExecutionContext::attachNode(X3DNode *node) {
  auto entry = attachedOwners_.try_emplace(node).first;
  if (auto owner = sceneNodeRef(node)) entry->second = std::move(owner);
  attachOwnedNode(node);
}

void X3DExecutionContext::attachOwnedNode(X3DNode *node, AttachmentLists *lists) {
  clearDeadLoose(node);
  cascade_.loose_.erase(node); // now tracked as a scene node
  if (auto parked = state_->parkedRoutes_.find(node); parked != state_->parkedRoutes_.end()) {
    // A new node at a destroyed node's address must not inherit its ROUTEs.
    if (parked->second.expired()) {
      graph_.removeNodes({node});
      cascade_.forgetDispatchHistory({node});
    }
    state_->parkedRoutes_.erase(parked);
  }
  cascade_.removed_.erase(node);
  if (state_->pendingDetach_.erase(node) || retiringBindingSources_.erase(node)) {
    if (!isStaticDescendant(node) && dynamic_cast<X3DBindableNode *>(node))
      state_->bindings_.enrollAdditional(node);
    return;
  }
  if (isStaticDescendant(node)) return;
  const auto kinds = nodeKind(node);
  const auto accepts = [kinds](const System &system) {
    return !system.attachmentKinds_ || (kinds & system.attachmentKinds_);
  };
  if (lists) {
    // Filter once per kind in this batch, retaining registration order even
    // for unfiltered host systems. Dispatch remains node-major.
    auto [it, first] = lists->try_emplace(kinds);
    if (first)
      for (const auto &system : systems_)
        if (accepts(*system)) it->second.push_back(system.get());
    for (auto *system : it->second) system->attach(node, *this);
  } else {
    for (const auto &system : systems_)
      if (accepts(*system)) system->attach(node, *this);
  }
  if (kinds & kKindBindable) state_->bindings_.enrollAdditional(node);
}

void X3DExecutionContext::indexStaticInstancePeers(const Scene &scene) {
  state_->staticInstancePeers_.clear();
  state_->protoPeerPlacements_.clear();
  for (const auto &[group, original] : scene.expandedInlines)
    state_->staticInstancePeers_.emplace(group, original.get());
  for (const auto &[primary, peers] : protoPeersInSceneOrder(scene)) {
    const auto primaryRef = sceneNodeRef(primary);
    for (const auto *peer : peers) {
      if (primary) state_->staticInstancePeers_.emplace(primary, peer);
      if (const auto peerRef = sceneNodeRef(peer))
        state_->protoPeerPlacements_.push_back({primaryRef, peerRef});
    }
  }
}

ProtoPeersByPrimary X3DExecutionContext::orderedProtoPeers() const {
  ProtoPeersByPrimary out;
  for (const auto &placement : state_->protoPeerPlacements_) {
    const auto primary = placement.primary.lock();
    const auto peer = placement.peer.lock();
    if (peer) out[primary.get()].push_back(peer.get());
  }
  return out;
}

void X3DExecutionContext::freezeStaticChildren(const X3DNode *node,
                                                std::unordered_set<const X3DNode *> &frozen) const {
  const auto *group = dynamic_cast<const x3d::nodes::StaticGroup *>(node);
  if (!group) return;
  std::vector<const X3DNode *> pending;
  auto push = [&](const std::shared_ptr<X3DNode> &child) {
    if (child) pending.push_back(child.get());
  };
  for (const auto &child : group->getChildren()) push(child);
  while (!pending.empty()) {
    const auto *child = pending.back();
    pending.pop_back();
    if (!frozen.insert(child).second) continue;
    const auto [first, last] = state_->staticInstancePeers_.equal_range(child);
    for (auto peer = first; peer != last; ++peer) pending.push_back(peer->second);
    forEachSceneChild(inlineScenes(), *child, [&](const FieldInfo &field, const auto &value) {
      if (!reportsOnly(field)) push(value);
    });
    for (const auto &field : authorFields_->authorFields(*child)) {
      if (!field.get || !field.isNode() || reportsOnly(field)) continue;
      const auto value = field.get(*child);
      if (const auto *one = std::any_cast<SFNode>(&value)) push(*one);
      else if (const auto *list = std::any_cast<MFNode>(&value))
        for (const auto &entry : *list) push(entry);
    }
  }
}

void X3DExecutionContext::rebuildStaticMembership(const std::unordered_set<const X3DNode *> &nodes) {
  cascade_.frozen_.clear();
  for (const auto *node : nodes) freezeStaticChildren(node, cascade_.frozen_);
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

bool hasImplicitUnits(const Scene &scene) {
  return scene.sourceUnits.empty() && scene.unitFieldSources.empty() &&
         scene.expandedInlineScenes.empty();
}

// In a flat mount each implicit edge enters exactly one source document.
// Nested indexes, substituted geometry and peers need the general source walk.
bool canCaptureUnits(const Scene &scene) {
  if (scene.expandedInlineScenes.empty()) return hasImplicitUnits(scene);
  if (!scene.sourceUnits.empty() || !scene.unitFieldSources.empty() ||
      !scene.expandedInlines.empty() || !scene.protoPeerNodes.empty()) return false;
  for (const auto &[node, child] : scene.expandedInlineScenes)
    if (!node || node->nodeTypeName() != "Inline" || !child || !hasImplicitUnits(*child) ||
        !child->protoPeerNodes.empty() || !child->expandedSources.empty() ||
        !child->expandedInlines.empty()) return false;
  return true;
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

bool X3DExecutionContext::canEditInlineTree(const Scene &scene) const {
  if (scene_ != &scene || !state_->layersValid_ || layersTopology_ != sceneTopologyRevision_ ||
      !state_->layers_.hasLayerZeroTree() || transforms_.initialEdges_.empty() || !retainedNodes_.empty() ||
      authorFields_->entryCount() || !scene.expandedSources.empty() ||
      !scene.protoPeerPlacements.empty() || !scene.protoPeerNodes.empty() ||
      !canCaptureUnits(scene) || scene.rootNodes.size() != sceneRoots_.size()) return false;
  if (!std::equal(scene.rootNodes.begin(), scene.rootNodes.end(), transforms_.roots_.begin(),
                  transforms_.roots_.end(), [](const auto &root, const auto *old) {
                    return root.get() == old;
                  })) return false;
  for (const auto *n : dirty_.changedNodes())
    if (dirty_.flags(n) & (DirtyChildren | DirtyActiveChild | DirtyBounds | DirtyLocalTransform))
      return false;
  return true;
}

// The bounds index holds the complete containment path, including nodes
// that inherit their transform. Selection and private scopes use the full walk.
std::optional<std::size_t> X3DExecutionContext::inlineDepth(const X3DNode *mount) const {
  if (!mount || mount->nodeTypeName() != "Inline" || !sceneNodes_.contains(mount))
    return std::nullopt;
  std::size_t depth = 0;
  for (const auto *n = mount; n;) {
    if (depth >= kMaxNestingDepth ||
        hasNodeKind(n, kKindLOD | kKindGeoLOD | kKindSwitch | kKindStaticGroup |
                       kKindRenderedTexture | kKindLayerSet) ||
        (n != mount && hasNodeKind(n, kKindInline))) return std::nullopt;
    const auto it = bounds_.local_.find(n);
    if (it == bounds_.local_.end() || it->second.fieldsReadAbove ||
        it->second.parents.size() > 1) return std::nullopt;
    // A resolver may have edited a containing transform directly, without
    // going through the cascade. Never inherit its old frame in that case.
    if (it->second.transform &&
        transforms_.world_.at(n).local != TransformSystem::localMatrix(n, geoProjection()))
      return std::nullopt;
    if (it->second.parents.size() == 0) break;
    const auto *parent = *it->second.parents.begin();
    const auto &children = bounds_.local_.at(parent).children;
    auto expected = children.begin();
    bool changed = false;
    forEachChildNode(*parent, [&](const FieldInfo &, const SFNode &child) {
      if (expected == children.end() || *expected++ != child.get()) changed = true;
    });
    if (changed || expected != children.end()) return std::nullopt;
    n = parent;
    ++depth;
  }
  return depth;
}

bool X3DExecutionContext::appendInlineTrees(Scene &scene, std::vector<InlineMount> &mounts,
                                            InitialTree &tree) {
  if (!canEditInlineTree(scene) || sceneNodes_.size() != state_->nodeRefs_.size() ||
      scene.expandedInlineScenes.size() != inlineScenes_.size() + mounts.size()) return false;
  for (const auto &[node, old] : inlineScenes_) {
    const auto live = scene.expandedInlineScenes.find(node);
    if (live == scene.expandedInlineScenes.end() || live->second != old) return false;
  }
  tree.incremental = true;
  const auto hint = std::min(scene.nodeBaseUrls.size(), kMaxGraphWalkVisits);
  if (hint > sceneNodes_.size()) {
    tree.order.reserve(hint - sceneNodes_.size());
    tree.placements.reserve(hint - sceneNodes_.size());
    sceneNodes_.reserve(hint);
    state_->nodeRefs_.reserve(hint);
  }
  for (auto &mount : mounts) {
    const auto *node = mount.node.get();
    const auto depth = inlineDepth(node);
    auto site = scene.expandedInlineScenes.find(node);
    if (mount.geometryParent || !depth || site == scene.expandedInlineScenes.end() ||
        inlineScenes_.contains(node)) return false;
    // Appending transform edges is valid only at the end of a serving
    // transform's existing children. Earlier insertions need the DFS order.
    if (const auto *ancestor = transforms_.servingTransformOf(node)) {
      auto kids = transforms_.children_.find(ancestor);
      if (kids != transforms_.children_.end() && !kids->second.empty() &&
          bounds_.local_.at(kids->second.back()).order > bounds_.local_.at(node).order)
        return false;
    }
    auto &child = *site->second;
    for (const auto &root : child.rootNodes)
      if (!captureUnitlessSubtree(child, root, node, *depth + 1, tree, node) ||
          !tree.spatialForest) return false;
    mount.end = tree.order.size();
  }

  // All sites have passed the same forest checks as the initial walk. Install
  // every owner and index before the first system can observe the batch.
  const auto size = sceneNodes_.size();
  attachedOwners_.reserve(size);
  state_->transforms_.nearestTransform_.reserve(size);
  state_->bounds_.local_.reserve(size);
  state_->layers_.reserveLayerZero(size);
  std::size_t first = 0;
  for (const auto &mount : mounts) {
    const auto entries = std::span(tree.placements).subspan(first, mount.end - first);
    for (const auto &entry : entries) {
      attachedOwners_.try_emplace(entry.node.get(), entry.node);
      state_->layers_.addLayerZero(entry.node.get());
    }
    state_->transforms_.mountedEdges_[mount.node.get()].reserve(entries.size());
    state_->transforms_.indexTree(entries);
    state_->bounds_.addMount(mount.node.get(), entries, transforms_);
    first = mount.end;
  }
  inlineScenes_ = scene.expandedInlineScenes;
  state_->transforms_.inlineScenes_ = inlineScenes_;
  ++state_->transforms_.structureRevision_;
  ++state_->transforms_.revision_;
  state_->bounds_.finishMounts(inlineScenes_, transforms_);
  return true;
}

void X3DExecutionContext::finishInlineEdit(const Scene &scene) {
  state_->pick_.refreshInlineScenes(scene);
  state_->vpWorldValid_ = false;
  markSceneTopologyChanged();
  layersTopology_ = sceneTopologyRevision_;
}

std::vector<const X3DNode *> X3DExecutionContext::placementEditPath() const {
  std::vector<const X3DNode *> path;
  for (auto *node = placementEdit_.parent; node;) {
    const auto it = bounds_.local_.find(node);
    if (it == bounds_.local_.end() || it->second.parents.size() > 1 ||
        it->second.fieldsReadAbove || path.size() >= kMaxNestingDepth)
      return {};
    path.push_back(node);
    node = it->second.parents.size() ? *it->second.parents.begin() : nullptr;
  }
  std::reverse(path.begin(), path.end());
  return path;
}

std::vector<X3DNode *> X3DExecutionContext::refreshInlineMounts(
    Scene &scene, std::vector<InlineMount> &mounts) {
  bindSceneAuthorFields(scene);
  InitialTree tree;
  if (appendInlineTrees(scene, mounts, tree)) {
    finishInlineEdit(scene);
    return std::move(tree.order);
  }
  // A rejected prefix may have inserted membership and identity unit marks.
  // Recapture from the live roots, retaining the existing stacks and routes.
  tree = {};
  tree.mounting = true;
  tree.reusable = true;
  indexSceneTree(scene, tree);
  state_->pick_.build(scene);
  state_->vpWorldValid_ = false;
  markSceneTopologyChanged();
  layersTopology_ = sceneTopologyRevision_;
  return {};
}

void X3DExecutionContext::removeInlineTree(
    Scene &scene, const SFNode &mount, const std::unordered_set<const X3DNode *> &nodes) {
  // A direct edit to a child document can change what unload collected.
  // Never patch one index with a different node set from the other.
  const auto edges = transforms_.mountedEdges_.find(mount.get());
  const bool sameNodes = edges == transforms_.mountedEdges_.end() ? nodes.empty() :
      edges->second.size() == nodes.size() && std::ranges::all_of(edges->second,
          [&](const auto &edge) { return nodes.contains(edge.node); });
  if (!canEditInlineTree(scene) || !inlineDepth(mount.get()) ||
      !sameNodes || !inlineScenes_.contains(mount) ||
      scene.expandedInlineScenes.size() + 1 != inlineScenes_.size()) {
    refreshSceneTopology(scene);
    markSceneTopologyChanged();
    return;
  }
  state_->transforms_.removeMount(mount.get());
  state_->bounds_.removeMount(mount.get(), nodes, transforms_);
  for (const auto *node : nodes) {
    state_->layers_.removeLayerZero(node);
    sceneNodes_.erase(node);
    state_->nodeRefs_.erase(node);
  }
  inlineScenes_.erase(mount);
  finishInlineEdit(scene);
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
    // Humanoid placement aliases and reported nodes require the spatial walk's filters.
    if (reportsOnly(field) || field.x3dName == "joints" || field.x3dName == "segments" ||
        field.x3dName == "sites" || field.x3dName == "viewpoints") tree.spatialForest = false;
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
  bool captured = false;
  std::vector<X3DNode *> refreshed;
  auto &order = initialTree ? initialTree->order : refreshed;
  if (initialTree) {
    // Inline and PROTO sources can use different units. Dynamic fields can
    // contain live nodes outside the edges inspected by the cycle breaker.
    if ((initialTree->mounting || (sceneNodes_.empty() && state_->nodeRefs_.empty())) &&
        retainedNodes_.empty() && authorFields_->entryCount() == 0 && canCaptureUnits(scene)) {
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

void X3DExecutionContext::rootNodesChanged(Scene &scene) {
  sceneRoots_.clear();
  for (const auto &root : scene.rootNodes) sceneRoots_.push_back(root);
  for (const auto &peer : scene.protoPeerNodes) sceneRoots_.push_back(peer);
  synchronizeSceneNodes();
  indexProtoInterfaces(scene);
  state_->transforms_.buildIndex(scene);
  state_->bounds_.buildBounds(scene, transforms_);
  state_->layersValid_ = false;
  state_->pick_.build(scene);
  state_->vpWorldValid_ = false;
  markSceneTopologyChanged();
}

void X3DExecutionContext::synchronizeSceneNodes() {
  if (state_->synchronizingScene_) { state_->resyncScene_ = true; return; }
  state_->synchronizingScene_ = true;
  struct Reset {
    bool &flag;
    ~Reset() { flag = false; }
  } reset{state_->synchronizingScene_};
  // Each pass reports only nodes that left since the previous one; a scene
  // that keeps rewiring itself from its own removal events stops here and
  // is caught up by the next structural write or scene build.
  constexpr int kMaxSceneSyncPasses = 64;
  for (int pass = 0; pass < kMaxSceneSyncPasses; ++pass) {
    state_->resyncScene_ = false;
    synchronizeSceneNodesOnce();
    if (!state_->resyncScene_) return;
  }
}

void X3DExecutionContext::synchronizeSceneNodesOnce() {
  // A destroyed node's ROUTEs go before any new node can reuse its address.
  purgeParkedRoutes();
  std::unordered_set<const X3DNode *> reachable;
  NodeRefs refs;
  std::vector<X3DNode *> order;
  order.reserve(sceneNodes_.size());
  for (const auto &root : sceneRoots_)
    if (const auto node = root.lock()) collectSubtreeRefs(node, reachable, refs, order);
  for (const auto &node : retainedNodes_) collectSubtreeRefs(node, reachable, refs, order);
  std::unordered_set<const X3DNode *> removed;
  for (const auto *node : sceneNodes_)
    if (!reachable.count(node)) {
      removed.insert(node);
      // Keep its ROUTEs while something still owns it.
      if (auto known = state_->nodeRefs_.find(node); known != state_->nodeRefs_.end())
        state_->parkedRoutes_[node] = known->second;
    }
  const NodeRefs previousRefs = std::exchange(state_->nodeRefs_, std::move(refs));
  // Systems report what the removal ends (§22.4.3) while the nodes and
  // their ROUTEs are still live; the events drain in this timestamp.
  if (!removed.empty()) {
    state_->pick_.invalidateMeshes();
    state_->bindings_.removeNodes(removed, [](const auto *) { return true; });
    for (const X3DNode *n : detachOrder(removed))
      for (const auto &s : systems_) s->beforeDetach(const_cast<X3DNode *>(n), *this);
    cascade_.process(/*freshTimestamp=*/!ticking_);
  }
  const auto previous = std::move(sceneNodes_);
  sceneNodes_ = std::move(reachable);
  rebuildStaticMembership(sceneNodes_);
  if (ticking_ || cascade_.processDepth_ != 0) {
    // §4.4.3: a removed node lives until the detach that follows the drain,
    // even when the edit dropped its last owner.
    for (const X3DNode *n : removed)
      if (auto known = previousRefs.find(n); known != previousRefs.end())
        if (auto owner = known->second.lock()) retainedNodeValues_.emplace_back(std::move(owner));
    state_->pendingDetach_.insert(removed.begin(), removed.end());
    cascade_.suspendNodes(removed);
  } else {
    detachNodes(removed, false);
  }
  for (auto *node : order)
    if (!previous.contains(node) && sceneNodes_.contains(node)) attachNode(node);
}

void X3DExecutionContext::flushDetachedNodes() {
  if (cascade_.processDepth_ != 0) return;
  while (!state_->pendingDetach_.empty() || !retiringBindingSources_.empty()) {
    auto nodes = std::exchange(state_->pendingDetach_, {});
    auto retained = std::exchange(retainedNodeValues_, {});
    auto departing = std::exchange(retiringBindingSources_, {});
    std::unordered_set<const X3DNode *> resourceNodes;
    for (const auto &[node, _] : departing) resourceNodes.insert(node);
    if (!resourceNodes.empty()) detachNodes(resourceNodes);
    if (!nodes.empty()) detachNodes(nodes, false);
  }
  retainedNodeValues_.clear();
}

void X3DExecutionContext::onFieldWritten(const FieldAddress &a, std::any retained, const std::any &value,
                                         const FieldWriteEffects *effects) {
  // The nodes the write replaced: when all are still children of the node,
  // the write only added nodes (see classifyDirty).
  std::vector<const X3DNode *> replaced;
  const auto before = sceneTopologyRevision_;
  std::optional<std::size_t> firstChild;
  bool echo = false;
  bool known = false;
  if (retained.has_value()) {
    if (const auto *one = std::any_cast<SFNode>(&retained)) {
      known = true;
      if (*one) replaced.push_back(one->get());
    } else if (const auto *list = std::any_cast<MFNode>(&retained)) {
      known = true;
      if (a.field == "addChildren") firstChild = list->size();
      // A routed addChildren queues a second write of the final children
      // list. Only fold that publication into an unchanged append.
      if (a.field == "children" && placementEdit_.parent == a.node &&
          placementEdit_.firstChild && placementEdit_.after == before)
        if (const auto *current = std::any_cast<MFNode>(&value)) echo = *current == *list;
      for (const auto &n : *list)
        if (n) replaced.push_back(n.get());
    }
    // ISO/IEC 19775-1 §4.4.3: retain removed nodes until their callbacks return.
    if (ticking_ || cascade_.processDepth_ != 0)
      retainedNodeValues_.push_back(std::move(retained));
  }
  classifyDirty(a, known ? &replaced : nullptr, effects);
  if (sceneTopologyRevision_ == before + 1) {
    if (echo)
      placementEdit_.after = sceneTopologyRevision_;
    else if (firstChild)
      placementEdit_ = {before, sceneTopologyRevision_, a.node, firstChild, {}, tickGeneration_};
  }
  if (hasFieldListeners()) notifyFieldListeners(a, value);
}

bool X3DExecutionContext::hasFieldListeners() const {
  return !state_->fieldWriteListeners_->empty() || !state_->nodeFieldWriteListeners_->empty() ||
         !state_->fieldObservers_->empty() || !protoOutputsBySource_.empty();
}

// Only the first arrival at a known generated slot is eligible. A filter
// or tap gets the ordinary boxed delivery, including its pre-admission
// side effects. Recheck on every pop: callbacks can install either one.
std::size_t EventCascade::processAnimation() {
  std::size_t produced = 0;
  X3DNode *lastMarked = nullptr;
  while (!pending_.empty()) {
    const auto &d = pending_.front();
    const auto *payload = std::get_if<AnimationValue>(&d.payload);
    if (!payload || !deliveryTaps_.empty()) break;
    // These non-node channels have no domain constraint or normalization.
    // Preserve the context filter's retirement check and all host filters.
    if (d.origin != Origin::Output &&
        (hasGeneralFilters_ || !context_->retiringBindingSources_.empty())) break;
    const auto index = d.target;
    auto &target = endpoints_.dispatch(index);
    auto *n = target.node;
    if ((!removed_.empty() && removed_.contains(n)) ||
        (!frozen_.empty() && frozen_.contains(n)) || destroyed(n)) break;
    // Same order as AnimationValue. Incompatible programmatic ROUTEs
    // retain the reflected setter's type checks and error behaviour.
    constexpr X3DFieldType types[] = {X3DFieldType::SFTime, X3DFieldType::SFFloat,
                                      X3DFieldType::SFVec3f, X3DFieldType::SFRotation};
    if (target.produced == timestamp_ || target.binding == noIndex ||
        !target.routes.revision || target.routes.revision != graph_.revision_) break;
    const auto &binding = generated_[target.binding];
    const auto *list = std::get_if<BoundRoutes::Short>(&target.routes.value.list);
    if (!list || binding.effects.slot == Slot::Generic || binding.builtin != &typeid(*n) ||
        binding.field->type != types[payload->index()]) break;

    // Snapshot the short fan-out before a callback can replace the binding.
    const auto value = *payload;
    const auto effect = binding.effects;
    const auto slot = effect.slot;
    const auto flags = effect.flags;
    const auto edges = *list;
    markProduced(target);
    ++produced;
    OriginGuard guard{deliveryOrigin_, deliveryOrigin_};
    deliveryOrigin_ = d.origin;
    pending_.pop_front();
    auto &node = *n;
    // Call the installed input handler, which may itself post, drain,
    // replace a handler or edit ROUTEs. Outputs still wait for their turn.
    using x3d::core::nodeCast;
    switch (slot) {
    case Slot::ElapsedTime: nodeCast<nodes::TimeSensor>(node).emitElapsedTime(std::get<SFTime>(value)); break;
    case Slot::Time: nodeCast<nodes::TimeSensor>(node).emitTime(std::get<SFTime>(value)); break;
    case Slot::Fraction: nodeCast<nodes::TimeSensor>(node).emitFraction_changed(std::get<SFFloat>(value)); break;
    case Slot::PositionInput: nodeCast<nodes::PositionInterpolator>(node).onSet_fraction(std::get<SFFloat>(value)); break;
    case Slot::OrientationInput: nodeCast<nodes::OrientationInterpolator>(node).onSet_fraction(std::get<SFFloat>(value)); break;
    case Slot::PositionOutput: nodeCast<nodes::PositionInterpolator>(node).emitValue_changed(std::get<SFVec3f>(value)); break;
    case Slot::OrientationOutput: nodeCast<nodes::OrientationInterpolator>(node).emitValue_changed(std::get<SFRotation>(value)); break;
    case Slot::Translation: nodeCast<nodes::Transform>(node).setTranslation(std::get<SFVec3f>(value)); break;
    case Slot::Rotation: nodeCast<nodes::Transform>(node).setRotation(std::get<SFRotation>(value)); break;
    case Slot::Generic: break;
    }
    // Consecutive clock outputs (or transform writes) mark the same
    // dirty bit. Only reuse a mark across plain setters with no observers.
    if (slot == Slot::PositionInput || slot == Slot::OrientationInput) lastMarked = nullptr;
    if (n != lastMarked) {
      if (context_->ticking_ && !(flags == DirtyLocalTransform && context_->state_->vpWorldValid_)) {
        context_->dirty_.markDirty(n, flags);
        lastMarked = n;
      } else {
        // Between-tick marks and viewpoint invalidation need the full observer.
        context_->classifyDirty(endpoints_[index].address, nullptr, &effect);
        lastMarked = nullptr;
      }
      if (context_->hasFieldListeners()) {
        lastMarked = nullptr;
        context_->notifyFieldListeners(endpoints_[index].address, box(value));
      }
    }
    for (const auto i : edges) {
      if (i == noIndex) break;
      auto &edge = boundEdges_[i];
      if (fire(edge)) pending_.emplace_back(edge.target, Origin::Route, value);
    }
  }
  return produced;
}

void X3DExecutionContext::notifyFieldListeners(const FieldAddress &a, const std::any &value) {
  // Snapshots: a listener may add or remove listeners while it runs. The
  // write is offered to the set registered before it, less any removed
  // since (checked only once a removal has happened during this dispatch).
  const auto listeners = state_->fieldWriteListeners_;
  const std::uint64_t removals = state_->listenerRemovals_;
  auto live = [&](ListenerId id) {
    return state_->listenerRemovals_ == removals || state_->listenerIndex_.count(id) != 0;
  };
  const bool nodeLive = a.node && !cascade_.removed_.count(a.node);
  std::shared_ptr<State::NodeFieldWriteListeners> nodes;
  std::shared_ptr<State::FieldObserverMap> observers;
  if (nodeLive && !state_->nodeFieldWriteListeners_->empty()) nodes = state_->nodeFieldWriteListeners_;
  if (nodeLive && !state_->fieldObservers_->empty()) observers = state_->fieldObservers_;
  struct ProtoDelivery { FieldAddress address; X3DFieldType type; std::any value; };
  std::vector<ProtoDelivery> outputs;
  if (nodeLive && !protoOutputsBySource_.empty())
    if (const auto mapped = protoOutputsBySource_.find(a); mapped != protoOutputsBySource_.end())
      for (const auto &address : mapped->second) {
        auto &output = protoOutputs_.at(address);
        const bool tracksTimestamp = output.sources.size() > 1 || output.time.has_value();
        const bool observed = observers && observers->contains(address.node);
        if (!tracksTimestamp && !observed) continue;
        // For several IS sources, retain the newest event value even if an
        // older timestamp is processed later. Equal timestamps are undefined.
        if (output.time && now_ <= *output.time) continue;
        auto delivered = anyMatchesFieldType(value, output.type)
            ? value : readProtoOutputSource(a, output.type);
        if (tracksTimestamp) {
          output.time = now_;
          output.value = delivered;
        }
        if (observed)
          outputs.push_back({address, output.type, std::move(delivered)});
      }
  if (listeners->empty() && !nodes && !observers) return;
  const FieldEvent event(a, value, now_, tickGeneration_, authorFields_.get());
  for (const auto &l : *listeners)
    if ((!l.owner || !cascade_.removed_.count(l.owner)) && live(l.id)) l.fn(event);
  if (nodes)
    if (auto found = nodes->find(a.node); found != nodes->end())
      for (const auto &l : found->second)
        if (live(l.id)) l.fn(event);
  if (observers)
    if (auto found = observers->find(a.node); found != observers->end())
      for (const auto &o : found->second)
        if (!o.protoOutput && o.field == a.field && live(o.id)) o.fn(event);
  for (const auto &output : outputs) {
    const FieldEvent interfaceEvent(output.address, output.value, now_, tickGeneration_, output.type);
    for (const auto &observer : observers->at(output.address.node))
      if (observer.protoOutput && observer.field == output.address.field && live(observer.id))
        observer.fn(interfaceEvent);
  }
}

bool X3DExecutionContext::attachAddedChildren(const X3DNode *node,
                                              const std::vector<const X3DNode *> &replaced) {
  std::vector<std::shared_ptr<X3DNode>> children;
  const auto take = [&](const std::shared_ptr<X3DNode> &child) {
    if (child) children.push_back(child);
  };
  forEachSceneChild(inlineScenes(), *node, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) { take(child); });
  for (const auto &field : authorFields_->authorFields(*node)) {
    if (!field.get || !field.isNode()) continue;
    const auto value = field.get(*node);
    if (const auto *one = std::any_cast<SFNode>(&value)) take(*one);
    else if (const auto *list = std::any_cast<MFNode>(&value))
      for (const auto &child : *list) take(child);
  }
  if (!replaced.empty()) {
    std::unordered_set<const X3DNode *> current;
    for (const auto &child : children) current.insert(child.get());
    for (const X3DNode *old : replaced)
      if (!current.count(old)) return false; // something may have left the scene
  }
  // Only additions: walk the subtrees new to the scene, then attach them as
  // a full synchronization would, without walking the whole scene.
  std::vector<X3DNode *> added;
  const std::function<void(const std::shared_ptr<X3DNode> &, std::size_t)> walk =
      [&](const std::shared_ptr<X3DNode> &n, std::size_t depth) {
        if (!n || depth >= kMaxNestingDepth || !sceneNodes_.insert(n.get()).second) return;
        state_->nodeRefs_[n.get()] = n;
        added.push_back(n.get());
        forEachSceneChild(inlineScenes(), *n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
          walk(child, depth + 1);
        });
        for (const auto &field : authorFields_->authorFields(*n)) {
          if (!field.get || !field.isNode()) continue;
          const auto value = field.get(*n);
          if (const auto *one = std::any_cast<SFNode>(&value)) walk(*one, depth + 1);
          else if (const auto *list = std::any_cast<MFNode>(&value))
            for (const auto &child : *list) walk(child, depth + 1);
        }
      };
  for (const auto &child : children) walk(child, 1);
  for (const auto *n : added) freezeStaticChildren(n, cascade_.frozen_);
  for (X3DNode *n : added) attachNode(n);
  return true;
}

namespace {
FieldWriteEffects dirtyEffect(std::string_view field, std::uint64_t kind, bool isNodeField) {
  // X3D 4.1 load reports describe the loaded image without changing what is drawn.
  if ((kind & kKindTextureLoad) &&
      (field == "width" || field == "height" || field == "depth" ||
       field == "colorDepth" || field == "hasSound"))
    return {DirtyNone, false, false, bool(kind & kKindTransform), bool(kind & kKindPickMeshSource)};
  static constexpr std::string_view kTRS[] = {
      "translation", "rotation", "scale", "center", "scaleOrientation"};
  static constexpr std::string_view kChildren[] = {"children", "addChildren", "removeChildren"};
  unsigned flags = DirtyField;
  bool nodeReferencesChanged = false;
  const bool isTransformNode = kind & kKindTransform;
  for (std::string_view f : kChildren)
    if (field == f) { flags = DirtyChildren; nodeReferencesChanged = true; }
  // Every node-valued field participates in the scene indexes, not just
  // grouping children. Shape.geometry and geometry.coord replacements can
  // release their old node immediately and must refresh both indexes.
  if (isNodeField) {
    flags |= DirtyChildren;
    nodeReferencesChanged = true;
  }
  // Switch selection changes preserve node references and the transform
  // index. A PROTO/Script field that happens to be named whichChoice is an
  // ordinary field write and keeps DirtyField.
  if ((kind & kKindSwitch) && field == "whichChoice")
    flags = DirtyActiveChild;
  // visible changes active traversal even when the hidden branch emitted no
  // RenderItems, so it must invalidate the extraction baseline.
  if (field == "visible") flags |= DirtyChildren;
  // ISO/IEC 19775-1 §35.4.2: order selects the rendered Layer placements.
  if ((kind & kKindLayerSet) && field == "order")
    flags |= DirtyChildren;
  if (isTransformNode)
    for (std::string_view f : kTRS)
      if (field == f) flags = DirtyLocalTransform;
  if ((kind & kKindHAnimJoint) &&
      (field == "llimit" || field == "ulimit" ||
       field == "limitOrientation" || field == "stiffness"))
    flags = DirtyHint;
  if (isTransformNode && (field == "geoCoords" || field == "geoCenter"))
    flags = DirtyLocalTransform; // §25.3.3 / §25.3.10 dynamic tangent anchors
  // geoSystem selects the frame's spatial reference, so it changes the local
  // matrix too; TransformSystem's cached local matrix refreshes only on this bit.
  if (isTransformNode && field == "geoSystem") flags |= DirtyLocalTransform;

  static constexpr std::string_view kBounds[] = {"size", "radius", "height", "bottomRadius",
      "point", "coord", "controlPoint", "crossSection", "spine", "scale",
      "geometry", "bboxSize", "string", "maxExtent"};
  for (std::string_view f : kBounds)
    if (field == f) { flags |= DirtyBounds; break; }
  if (flags & DirtyChildren) flags |= DirtyBounds;
  return {flags, isNodeField, nodeReferencesChanged, isTransformNode, bool(kind & kKindPickMeshSource)};
}

FieldWriteEffects prepareField(const X3DNode &node, const FieldInfo &info) {
  const auto kind = nodeKind(&node);
  auto effects = dirtyEffect(info.x3dName, kind, info.isNode());
  // These native animation channels have a value setter, no paired
  // initializeOnly field, and no domain-specific input constraint.
  if (info.set && !info.isNode() && !info.isEnum()) {
    const auto &name = info.x3dName;
    effects.animationValue =
        ((kind & kKindTimeSensor) && info.access == AccessType::OutputOnly) ||
        ((kind & kKindInterpolator) && (name == "set_fraction" || name == "value_changed")) ||
        (typeid(node) == typeid(nodes::Transform) && effects.flags == DirtyLocalTransform) ||
        ((kind & kKindCollidable) && (name == "translation" || name == "rotation")) ||
        (typeid(node) == typeid(nodes::RigidBody) &&
         (name == "position" || name == "orientation" ||
          name == "linearVelocity" || name == "angularVelocity"));
    using Slot = FieldWriteEffects::Slot;
    if (typeid(node) == typeid(nodes::TimeSensor)) {
      if (name == "elapsedTime") effects.slot = Slot::ElapsedTime;
      if (name == "time") effects.slot = Slot::Time;
      if (name == "fraction_changed") effects.slot = Slot::Fraction;
    } else if (typeid(node) == typeid(nodes::PositionInterpolator)) {
      if (name == "set_fraction") effects.slot = Slot::PositionInput;
      if (name == "value_changed") effects.slot = Slot::PositionOutput;
    } else if (typeid(node) == typeid(nodes::OrientationInterpolator)) {
      if (name == "set_fraction") effects.slot = Slot::OrientationInput;
      if (name == "value_changed") effects.slot = Slot::OrientationOutput;
    } else if (typeid(node) == typeid(nodes::Transform)) {
      if (name == "translation") effects.slot = Slot::Translation;
      if (name == "rotation") effects.slot = Slot::Rotation;
    }
  }
  return effects;
}

FieldWriteEffects fieldDirtyEffect(const FieldAddress &a, const DynamicFieldStore &authorFields) {
  const auto *type = &typeid(*a.node);
  // A few fields recur across thousands of instances. Check the type and
  // full name on a hit so collisions only cost another reflection lookup.
  struct RecentField {
    const std::type_info *type = nullptr;
    std::string_view name;
    FieldWriteEffects effect;
  };
  thread_local std::array<RecentField, 64> recent{};
  auto &hint = recent[((reinterpret_cast<std::uintptr_t>(type) >> 3) + a.field.size()) % recent.size()];
  if (hint.type == type && hint.name == a.field) return hint.effect;
  const auto kind = nodeKind(a.node);
  const auto *info = findField(*a.node, a.field);
  if (info && isEffectiveReflectedField(*a.node, *info)) {
    const auto effect = dirtyEffect(a.field, kind, info->isNode());
    // Only the factory's concrete types have an immutable table. The hint
    // borrows its canonical name and never holds a node or an authored field.
    if (isGeneratedType(*a.node)) hint = {type, info->x3dName, effect};
    return effect;
  }
  const auto effective = findEffectiveField(*a.node, authorFields, a.field);
  return dirtyEffect(a.field, kind, effective && effective->isNode());
}
} // namespace

void X3DExecutionContext::classifyDirty(const FieldAddress &a,
                                        const std::vector<const X3DNode *> *replaced,
                                        const FieldWriteEffects *prepared) {
  if (!a.node) return;
  // An unattached node can be edited immediately without its lifetime
  // extending to the next scene tick.
  const bool track = ticking_ || !sceneGraphBuilt_ || sceneNodes_.contains(a.node);
  FieldWriteEffects effect;
  if (prepared) {
    effect = *prepared;
  } else if (track) {
    effect = fieldDirtyEffect(a, *authorFields_);
  } else {
    const auto kind = nodeKind(a.node);
    effect.transform = kind & kKindTransform;
    effect.pickMesh = kind & kKindPickMeshSource;
  }
  if (track && effect.flags != DirtyNone) {
    if (effect.nodeField) markSceneTopologyChanged();
    dirty_.markDirty(a.node, effect.flags);
    if (!ticking_) pendingDirty_.markDirty(a.node, effect.flags);
    if (effect.referencesChanged) updateChildReferences(a, replaced);
  }
  if (state_->vpWorldValid_ && effect.transform &&
      std::find(state_->vpWorldAncestors_.begin(), state_->vpWorldAncestors_.end(), a.node) !=
          state_->vpWorldAncestors_.end())
    state_->vpWorldValid_ = false;
  if (effect.pickMesh) state_->pick_.invalidateMeshes();
}

void X3DExecutionContext::updateChildReferences(const FieldAddress &a,
                                                const std::vector<const X3DNode *> *replaced) {
  // A write to a node outside the scene cannot change what the scene reaches,
  // and one that only adds nodes needs only the new subtrees: a Script that
  // builds thousands of nodes in one callback stays linear (issue 348).
  if (state_->synchronizingScene_ || !sceneGraphBuilt_) {
    synchronizeSceneNodes();
  } else if (!sceneNodes_.count(a.node)) {
    return;
  } else if (!replaced || !attachAddedChildren(a.node, *replaced)) {
    synchronizeSceneNodes();
  }
}

} // namespace x3d::runtime
