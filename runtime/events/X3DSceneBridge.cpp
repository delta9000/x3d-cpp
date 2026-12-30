// X3DSceneBridge.cpp — ROUTE bridging and the standard system wiring declared in
// X3DSceneBridge.hpp. Compiled once into x3d_cpp_runtime so that including the
// bridge does not pull every system header into the consumer's TU.
#include "X3DSceneBridge.hpp"
#include "execution_context/X3DExecutionContextDetail.hpp"
#include "NodeKind.hpp"
#include "ProtoNameMaps.hpp"

#include "AnchorSystem.hpp"
#include "DynamicField.hpp"
#include "EventUtilitySystem.hpp"
#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "FollowerRegistration.hpp"
#include "GeneratedCubeMapSystem.hpp"
#include "RenderedTextureSystem.hpp"
#include "InlineExpand.hpp"
#include "InlineRuntimeSystem.hpp"
#include "validate/ProfileFit.hpp"
#include "InterpolatorRegistration.hpp"
#include "KeyDeviceSensorSystem.hpp"
#include "LoadSensorSystem.hpp"
#include "MediaTimeSystem.hpp"
#include "NavigationSystem.hpp"
#include "ParticleSystemSim.hpp"
#include "DisSystem.hpp"
#include "PickSensorSystem.hpp"
#include "PointingSensorSystem.hpp"
#include "ShaderSystem.hpp"
#include "SoundTimeSystem.hpp"
#include "TextSystem.hpp"
#include "TextureProjectorSystem.hpp"
#include "TimeSensorSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "ViewDependentSystem.hpp"
#include "ViewpointBindSystem.hpp"
#include "../hanim/HAnimMotionSystem.hpp"
#include "../hanim/HAnimPoseSystem.hpp"
#include "x3d/nodes/BooleanSequencer.hpp"
#include "x3d/nodes/IntegerSequencer.hpp"

#include <algorithm>
#include <memory_resource>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

namespace detail {

std::optional<FieldInfo> findEndpoint(const X3DNode &node,
                                             const std::string &x3dName,
                                             bool asSource,
                                             const DynamicFieldStore &store) {
  if (auto exact = findEffectiveField(node, store, x3dName)) return exact;
  std::string base;
  if (!asSource && x3dName.rfind("set_", 0) == 0)
    base = x3dName.substr(4);
  else if (asSource && x3dName.size() > 8 &&
           x3dName.compare(x3dName.size() - 8, 8, "_changed") == 0)
    base = x3dName.substr(0, x3dName.size() - 8);
  if (base.empty()) return std::nullopt;
  auto field = findEffectiveField(node, store, base);
  if (field && field->access == AccessType::InputOutput) return field;
  return std::nullopt;
}

bool isRoutableSource(AccessType a) {
  return a == AccessType::OutputOnly || a == AccessType::InputOutput;
}

bool isRoutableSink(AccessType a) {
  return a == AccessType::InputOnly || a == AccessType::InputOutput;
}

} // namespace detail

namespace {

// The scene that holds `node`'s PROTO expansion: `scene` itself, or the child
// scene of an Inline (an IMPORTed instance stays in its Inline's scene).
const Scene *expansionScope(const Scene &scene, X3DNode *node) {
  if (scene.expandedSources.contains(node)) return &scene;
  for (const auto &[inl, child] : scene.expandedInlineScenes)
    if (child && child->expandedSources.contains(node)) return child.get();
  return nullptr;
}

// buildRoutes, or with `only` set, just those scene ROUTEs (bound later).
void bridgeRoutes(Scene &scene, X3DExecutionContext &ctx, BridgeResult &result,
                  const std::vector<std::size_t> *only) {
  if (!only) {
    ctx.bindSceneAuthorFields(scene);
    ctx.clearRoutes();
    ctx.markSceneTopologyChanged(); // Includes replacement of private PROTO ROUTEs.
    scene.resolveRoutes();
  }
  using Scope = RouteError::Scope;
  auto reject = [&](std::size_t index, Scope scope, std::string reason) {
    result.rejected.push_back({index, std::move(reason), scope});
  };

  // These endpoints are already physical nodes. Never reinterpret them through
  // the PROTO redirect map: nested interfaces can share a primary pointer.
  auto addPhysical = [&](const std::shared_ptr<X3DNode> &from,
                         const std::string &fromName,
                         const std::shared_ptr<X3DNode> &to,
                         const std::string &toName, std::size_t index,
                         Scope scope,
                         std::optional<X3DFieldType> nominalSource,
                         std::optional<X3DFieldType> nominalSink) {
    if (!from || !to) return;
    if (ctx.isStaticDescendant(from.get()) || ctx.isStaticDescendant(to.get())) {
      reject(index, scope, "StaticGroup descendants cannot send or receive events");
      return;
    }
    auto source = detail::findEndpoint(*from, fromName, true, ctx.authorFields());
    auto sink = detail::findEndpoint(*to, toName, false, ctx.authorFields());
    if (!source) {
      reject(index, scope, "unknown source field '" + fromName + "'");
    } else if (!sink) {
      reject(index, scope, "unknown sink field '" + toName + "'");
    } else if (!detail::isRoutableSource(source->access)) {
      reject(index, scope, "source field '" + fromName +
                               "' is not routable as an event source "
                               "(must be outputOnly or inputOutput)");
    } else if (!detail::isRoutableSink(sink->access)) {
      reject(index, scope, "sink field '" + toName +
                               "' is not routable as an event sink "
                               "(must be inputOnly or inputOutput)");
    } else if ((nominalSource && !sameWireType(source->type, *nominalSource)) ||
               (nominalSink && !sameWireType(sink->type, *nominalSink))) {
      reject(index, scope, "interface type mismatch with physical ROUTE target");
    } else if (!sameWireType(source->type, sink->type)) {
      reject(index, scope, "type mismatch routing '" + fromName + "' (" +
                               codec::fieldTypeName(source->type) + ") to '" + toName + "' (" +
                               codec::fieldTypeName(sink->type) + ")");
    } else {
      ctx.addRoute({from.get(), source->x3dName},
                   {to.get(), sink->x3dName});
      ++result.routesAdded;
    }
  };

  for (std::size_t i = 0; !only && i < scene.resolvedProtoRoutes.size(); ++i) {
    const auto &r = scene.resolvedProtoRoutes[i];
    addPhysical(r.from, r.fromField, r.to, r.toField, i, Scope::ProtoBody,
                std::nullopt, std::nullopt);
  }
  for (std::size_t i = 0; !only && i < scene.resolvedInlineRoutes.size(); ++i) {
    const auto &r = scene.resolvedInlineRoutes[i];
    addPhysical(r.from, r.fromField, r.to, r.toField, i, Scope::Inline,
                std::nullopt, std::nullopt);
  }

  struct Endpoint {
    X3DFieldType type;
    AccessType access;
    std::vector<ProtoRedirect> targets;
    bool direct = false;
  };
  auto resolveSceneEndpoint = [&](const std::shared_ptr<X3DNode> &node,
                                  const std::string &field,
                                  const std::string &def, bool asSource,
                                  std::size_t index)
      -> std::optional<Endpoint> {
    const std::string side = asSource ? "source" : "sink";
    const Scene &scope = [&]() -> const Scene & {
      const Scene *found = expansionScope(scene, node.get());
      return found ? *found : scene;
    }();
    auto source = scope.expandedSources.find(node.get());
    if (source != scope.expandedSources.end() &&
        (source->second.declaration || source->second.externDeclaration)) {
      // Every PROTO instance inherits metadata even though authors cannot
      // redeclare it. Its current storage is the expanded primary node.
      if (field == "metadata" || (!asSource && field == "set_metadata") ||
          (asSource && field == "metadata_changed")) {
        auto metadata = detail::findEndpoint(*node, field, asSource, ctx.authorFields());
        if (metadata && metadata->x3dName == "metadata")
          return Endpoint{metadata->type, metadata->access,
                          {{node, metadata->x3dName}}};
      }
      const auto &instance = source->second;
      const auto &fields = instance.externDeclaration
                               ? instance.externDeclaration->interface
                               : instance.declaration->interface;
      const ProtoField *interface =
          findProtoRouteField(fields, field, asSource);
      if (!interface) {
        reject(index, Scope::Scene, "unknown " + side + " interface field '" +
                                        field + "' on node '" + def + "'");
        return std::nullopt;
      }
      auto nIt = scope.protoRedirects.find(node.get());
      if (nIt != scope.protoRedirects.end() &&
          nIt->second.contains(interface->name) &&
          !nIt->second.at(interface->name).empty())
        return Endpoint{interface->type, interface->access,
                        nIt->second.at(interface->name)};
      // No is target: the interface field is still a real endpoint on the
      // instance (independent storage registered at expansion), so resolve it
      // physically — an inputOutput field echoes a set value as its _changed
      // event through the ordinary route graph.
      if (auto own = findEffectiveField(*node, ctx.authorFields(), interface->name))
        return Endpoint{interface->type, interface->access, {{node, own->x3dName}}};
      reject(index, Scope::Scene, "interface field '" + def + "." + field +
                                      "' has no IS route target");
      return std::nullopt;
    }
    auto reflected = detail::findEndpoint(*node, field, asSource, ctx.authorFields());
    if (!reflected) {
      reject(index, Scope::Scene, "unknown " + side + " field '" + field +
                                      "' on node '" + def + "'");
      return std::nullopt;
    }
    return Endpoint{reflected->type, reflected->access,
                    {{node, reflected->x3dName}}, true};
  };

  const std::size_t count = only ? only->size() : scene.routes.size();
  for (std::size_t k = 0; k < count; ++k) {
    const std::size_t i = only ? (*only)[k] : k;
    if (i >= scene.routes.size()) continue;
    const Route &route = scene.routes[i];
    auto from = route.from.lock();
    auto to = route.to.lock();
    if (!from || !to) continue;
    // Test the authored endpoints before IS redirects them to body peers.
    if (ctx.isStaticDescendant(from.get()) || ctx.isStaticDescendant(to.get())) {
      reject(i, Scope::Scene, "StaticGroup descendants cannot send or receive events");
      continue;
    }
    auto source = resolveSceneEndpoint(from, route.fromField, route.fromNode,
                                       true, i);
    if (!source) continue;
    auto sink = resolveSceneEndpoint(to, route.toField, route.toNode, false, i);
    if (!sink) continue;
    if (!detail::isRoutableSource(source->access)) {
      reject(i, Scope::Scene, "source field '" + route.fromNode + "." +
                                  route.fromField +
                                  "' is not routable as an event source "
                                  "(must be outputOnly or inputOutput)");
      continue;
    }
    if (!detail::isRoutableSink(sink->access)) {
      reject(i, Scope::Scene, "sink field '" + route.toNode + "." +
                                  route.toField +
                                  "' is not routable as an event sink "
                                  "(must be inputOnly or inputOutput)");
      continue;
    }
    if (!sameWireType(source->type, sink->type)) {
      reject(i, Scope::Scene, "type mismatch routing '" + route.fromNode +
                                  "." + route.fromField + "' (" +
                                  codec::fieldTypeName(source->type) + ") to '" +
                                  route.toNode + "." + route.toField + "' (" +
                                  codec::fieldTypeName(sink->type) + ")");
      continue;
    }
    // Ordinary DEF endpoints already passed the physical field checks above.
    if (source->direct && sink->direct) {
      ctx.addRoute({from.get(), source->targets.front().targetField},
                   {to.get(), sink->targets.front().targetField});
      ++result.routesAdded;
      continue;
    }
    for (const auto &physicalSource : source->targets)
      for (const auto &physicalSink : sink->targets)
        addPhysical(physicalSource.targetNode, physicalSource.targetField,
                    physicalSink.targetNode, physicalSink.targetField, i,
                    Scope::Scene, source->type, sink->type);
  }
}

} // namespace

BridgeResult buildRoutes(Scene &scene, X3DExecutionContext &ctx) {
  if (!ctx.sceneGraphBuilt_) {
    // Validation binds routes without creating a live scene or activating nodes.
    ctx.inlineScenes_ = scene.expandedInlineScenes;
    ctx.bindSceneAuthorFields(scene);
    std::unordered_set<const X3DNode *> nodes;
    for (const auto &root : scene.rootNodes) ctx.collectSubtreeNodes(root.get(), nodes);
    for (const auto &peer : scene.protoPeerNodes) ctx.collectSubtreeNodes(peer.get(), nodes);
    ctx.indexStaticInstancePeers(scene);
    ctx.rebuildStaticMembership(nodes);
  }
  BridgeResult result;
  bridgeRoutes(scene, ctx, result, nullptr);
  return result;
}

namespace detail {
void bridgeSceneRoutes(Scene &scene, X3DExecutionContext &ctx,
                       const std::vector<std::size_t> &indices, BridgeResult &result) {
  bridgeRoutes(scene, ctx, result, &indices);
}
} // namespace detail

namespace detail {

void forEachNode(const Scene &scene, const std::function<void(X3DNode *)> &f) {
  // Pre-order, each node once, with an explicit stack so that a deep authored
  // nesting cannot exhaust the call stack.
  std::pmr::monotonic_buffer_resource arena;
  std::pmr::unordered_set<const X3DNode *> seen(&arena);
  seen.reserve(scene.rootNodes.size() + scene.protoPeerNodes.size());
  std::vector<X3DNode *> stack;
  const bool authorNodes = scene.authorFields && scene.authorFields->hasNodeFields();
  auto walk = [&](X3DNode *root) {
    stack.push_back(root);
    while (!stack.empty()) {
      X3DNode *n = stack.back();
      stack.pop_back();
      if (!n || !seen.insert(n).second) continue;
      f(n);
      const auto firstChild = stack.size();
      forEachSceneChild(scene.expandedInlineScenes, *n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
        stack.push_back(c.get());
      });
      if (authorNodes)
        forEachShaderFieldNode(*scene.authorFields, *n, [&](const std::shared_ptr<X3DNode> &c) {
          stack.push_back(c.get());
        });
      std::reverse(stack.begin() + firstChild, stack.end());
    }
  };
  for (const auto &r : scene.rootNodes) walk(r.get());
  for (const auto &p : scene.protoPeerNodes) walk(p.get());
}

namespace {
thread_local SceneNodeListScope *activeNodeList = nullptr;
}

SceneNodeListScope::SceneNodeListScope(const Scene &scene, const X3DExecutionContext &ctx)
    : scene_(scene), ctx_(ctx), previous_(activeNodeList) {
  activeNodeList = this;
}

SceneNodeListScope::SceneNodeListScope(const Scene &scene, const X3DExecutionContext &ctx,
                                       std::vector<X3DNode *> initial)
    : SceneNodeListScope(scene, ctx) {
  if (initial.empty()) return;
  nodes_ = std::move(initial);
  for (auto *node : nodes_) kinds_ |= nodeKind(node);
  revision_ = ctx.sceneTopologyRevision();
  roots_ = scene.rootNodes.size();
  peers_ = scene.protoPeerNodes.size();
  valid_ = true;
}

SceneNodeListScope::~SceneNodeListScope() { activeNodeList = previous_; }

const std::vector<X3DNode *> *SceneNodeListScope::nodes(const Scene &scene,
                                                        const X3DExecutionContext &ctx,
                                                        std::uint64_t requiredKinds) {
  if (&scene != &scene_ || &ctx != &ctx_) return nullptr;
  if (previous_ && &previous_->scene_ == &scene && &previous_->ctx_ == &ctx)
    return previous_->nodes(scene, ctx, requiredKinds); // a nested scope shares the outer list
  if (!valid_ || revision_ != ctx.sceneTopologyRevision() ||
      roots_ != scene.rootNodes.size() || peers_ != scene.protoPeerNodes.size()) {
    nodes_.clear();
    kinds_ = 0;
    forEachNode(scene, [this](X3DNode *node) {
      nodes_.push_back(node);
      kinds_ |= nodeKind(node);
    });
    revision_ = ctx.sceneTopologyRevision();
    roots_ = scene.rootNodes.size();
    peers_ = scene.protoPeerNodes.size();
    valid_ = true;
  }
  // A system whose candidates are absent has no nodes to enroll.
  static const std::vector<X3DNode *> empty;
  return requiredKinds && !(requiredKinds & kinds_) ? &empty : &nodes_;
}

static void forEachLiveNode(const Scene &scene, const X3DExecutionContext &ctx,
                            std::uint64_t requiredKinds, const std::function<void(X3DNode *)> &f) {
  if (activeNodeList)
    if (const auto *nodes = activeNodeList->nodes(scene, ctx, requiredKinds)) {
      // Copied: an attach may run a nested pass that retakes the list.
      const std::vector<X3DNode *> visit = *nodes;
      for (X3DNode *node : visit)
        if (!ctx.isStaticDescendant(node)) f(node);
      return;
    }
  forEachNode(scene, [&](X3DNode *node) {
    if (!ctx.isStaticDescendant(node)) f(node);
  });
}

void forEachLiveNode(const Scene &scene, const X3DExecutionContext &ctx,
                     const std::function<void(X3DNode *)> &f) {
  forEachLiveNode(scene, ctx, 0, f);
}

} // namespace detail

void setAttachmentKinds(System &system, std::uint64_t kinds) {
  system.attachmentKinds_ = kinds;
}

namespace {

void attachNodes(const Scene &scene, X3DExecutionContext &ctx, System &system,
                 std::uint64_t kinds) {
  setAttachmentKinds(system, kinds);
  detail::forEachLiveNode(scene, ctx, kinds, [&](X3DNode *n) {
    if (hasNodeKind(n, kinds)) system.attach(n, ctx);
  });
}

} // namespace

void attachViewDependent(Scene &scene, X3DExecutionContext &ctx) {
  auto vds = std::make_shared<ViewDependentSystem>();
  detail::forEachLiveNode(scene, ctx, [&](X3DNode *n) { vds->attach(n, ctx); });
  ctx.addSystem(vds);
}

namespace {

// Attaching these systems leaves the scene topology unchanged, so they can
// share a candidate list while keeping the original system-major order.
void attachSystemGroup(Scene &scene, X3DExecutionContext &ctx,
                       std::vector<std::shared_ptr<System>> systems, NodeKindBits kind) {
  std::vector<X3DNode *> candidates;
  detail::forEachLiveNode(scene, ctx, kind, [&](X3DNode *node) {
    if (hasNodeKind(node, kind)) candidates.push_back(node);
  });
  for (auto &system : systems) {
    setAttachmentKinds(*system, kind);
    for (X3DNode *node : candidates) system->attach(node, ctx);
    ctx.addSystem(std::move(system));
  }
}

} // namespace

void attachInterpolators(Scene &scene, X3DExecutionContext &ctx) {
  attachSystemGroup(scene, ctx, makeInterpolatorSystems(), kKindInterpolator);
}

void attachFollowers(Scene &scene, X3DExecutionContext &ctx) {
  attachSystemGroup(scene, ctx, makeFollowerSystems(), kKindFollower);
}

void attachEventUtilities(Scene &scene, X3DExecutionContext &ctx) {
  std::vector<std::shared_ptr<System>> systems;
  systems.reserve(7);
  systems.push_back(std::make_shared<BooleanTriggerSystem>());
  systems.push_back(std::make_shared<IntegerTriggerSystem>());
  systems.push_back(std::make_shared<TimeTriggerSystem>());
  systems.push_back(std::make_shared<BooleanFilterSystem>());
  systems.push_back(std::make_shared<BooleanToggleSystem>());
  systems.push_back(std::make_shared<SequencerSystem<x3d::nodes::BooleanSequencer, SFBool>>());
  systems.push_back(std::make_shared<SequencerSystem<x3d::nodes::IntegerSequencer, SFInt32>>());
  attachSystemGroup(scene, ctx, std::move(systems), kKindEventUtility);
}

void attachKeyDeviceSensors(Scene &scene, X3DExecutionContext &ctx) {
  auto sys = std::make_shared<KeyDeviceSensorSystem>();
  attachNodes(scene, ctx, *sys, kKindKeyDeviceSensor);
  ctx.addSystem(sys);
}

std::shared_ptr<LoadSensorSystem>
attachLoadSensors(Scene &scene, X3DExecutionContext &ctx,
                  extract::AssetResolver resolver,
                  extract::AssetResolverWithBase resolverWithBase,
                  std::string baseUrl) {
  auto sys = std::make_shared<LoadSensorSystem>(
      std::move(resolver), std::move(resolverWithBase), std::move(baseUrl));
  sys->setScene(&scene);
  attachNodes(scene, ctx, *sys, kKindLoadSensor);
  ctx.addSystem(sys);
  return sys;
}

std::shared_ptr<ShaderSystem>
attachShaders(Scene &scene, X3DExecutionContext &ctx,
              extract::ShaderOptions options) {
  auto sys = std::make_shared<ShaderSystem>(std::move(options));
  attachNodes(scene, ctx, *sys, kKindShaderAttachment);
  ctx.addSystem(sys);
  return sys;
}

std::shared_ptr<TextureProjectorSystem>
attachTextureProjectors(Scene &scene, X3DExecutionContext &ctx) {
  auto sys = std::make_shared<TextureProjectorSystem>();
  attachNodes(scene, ctx, *sys, kKindTextureProjector);
  ctx.addSystem(sys);
  return sys;
}

std::shared_ptr<TextSystem> attachText(Scene &scene, X3DExecutionContext &ctx,
                                       extract::FontMetrics metrics) {
  auto sys = std::make_shared<TextSystem>(std::move(metrics));
  attachNodes(scene, ctx, *sys, kKindText);
  ctx.addSystem(sys);
  return sys;
}

std::shared_ptr<GeneratedCubeMapSystem>
attachGeneratedCubeMaps(Scene &scene, X3DExecutionContext &ctx) {
  auto sys = std::make_shared<GeneratedCubeMapSystem>();
  attachNodes(scene, ctx, *sys, kKindGeneratedCubeMap);
  ctx.addSystem(sys);
  return sys;
}

std::shared_ptr<RenderedTextureSystem>
attachRenderedTextures(Scene &scene, X3DExecutionContext &ctx) {
  auto sys = std::make_shared<RenderedTextureSystem>();
  attachNodes(scene, ctx, *sys, kKindRenderedTexture);
  ctx.addSystem(sys);
  return sys;
}

std::shared_ptr<UrlRefreshSystem> attachUrlRefresh(Scene &scene, X3DExecutionContext &ctx) {
  auto sys = std::make_shared<UrlRefreshSystem>();
  attachNodes(scene, ctx, *sys, kKindUrlObject);
  detail::forEachInlineGeometry(scene, [&](X3DNode *, const SFNode &original) {
    sys->attach(original.get(), ctx);
  });
  ctx.addSystem(sys);
  return sys;
}

std::shared_ptr<ParticleSystemSim>
attachParticleSystems(Scene &scene, X3DExecutionContext &ctx) {
  auto sys = std::make_shared<ParticleSystemSim>();
  attachNodes(scene, ctx, *sys, kKindParticleSystem);
  installParticleSystems(sys, ctx);
  return sys;
}

std::shared_ptr<DisSystem>
attachDis(Scene &scene, X3DExecutionContext &ctx, std::shared_ptr<dis::Network> network) {
  auto sys = std::make_shared<DisSystem>(std::move(network), DisOptions{}, &scene);
  attachNodes(scene, ctx, *sys, kKindDis);
  ctx.addSystem(sys);
  return sys;
}

void attachStandardRuntime(Scene &scene, X3DExecutionContext &ctx,
                           extract::AssetResolver assetResolver,
                           InlineResolver inlineResolver,
                           std::string baseUrl,
                           extract::ShaderOptions shaderOptions,
                           extract::AssetResolverWithBase assetResolverWithBase) {
  // Share the ordered node list and its set of candidate kinds across systems.
  const detail::SceneNodeListScope nodeList(scene, ctx);
  auto tss = std::make_shared<TimeSensorSystem>();        // §8 Time — the clock
  attachNodes(scene, ctx, *tss, kKindTimeSensor);
  ctx.addSystem(tss);
  attachUrlRefresh(scene, ctx);      // §9.3.2 autoRefresh, ahead of the loaders
  auto media = std::make_shared<MediaTimeSystem>(); // §8.2.4 AudioClip/MovieTexture timing
  attachNodes(scene, ctx, *media, kKindMediaTime);
  ctx.addSystem(media);
  auto soundTime = std::make_shared<SoundTimeSystem>(); // §16 source/processor timing
  attachNodes(scene, ctx, *soundTime, kKindSoundTime);
  ctx.addSystem(soundTime);
  auto motions = std::make_shared<hanim::HAnimMotionSystem>(); // §26 H-Anim motion
  attachNodes(scene, ctx, *motions, kKindHAnimMotion | kKindHAnimHumanoid);
  ctx.addSystem(motions);
  auto poses = std::make_shared<hanim::HAnimPoseSystem>(); // X3D 4.1 HAnimPose
  attachNodes(scene, ctx, *poses, kKindHAnimHumanoid);
  ctx.addSystem(poses);
  attachInterpolators(scene, ctx);    // §19 keyframe animation
  attachFollowers(scene, ctx);        // §39 damper/chaser smoothing
  attachEventUtilities(scene, ctx);   // §30 trigger/sequencer/filter logic
  // §23.3.1 viewpoint bind rules, ahead of the viewer readers and post-cascade.
  ctx.addSystem(attachViewpointBind(ctx));
  attachViewDependent(scene, ctx);    // §22/§23 LOD/Billboard/Proximity/Visibility
  attachKeyDeviceSensors(scene, ctx); // §21 KeySensor/StringSensor
  auto picks = std::make_shared<PickSensorSystem>(&scene); // §38 pick sensors
  attachNodes(scene, ctx, *picks, kKindPickSensor);
  ctx.addSystem(picks);
  const bool compilesShaders = static_cast<bool>(shaderOptions.compiler);
  const auto shaders = attachShaders(scene, ctx, std::move(shaderOptions)); // §31 isSelected/isValid
  attachGeneratedCubeMaps(scene, ctx); // §34.4.2 `NEXT_FRAME_ONLY` reset
  attachRenderedTextures(scene, ctx);  // §18.4.7 capture schedule, isActive
  attachTextureProjectors(scene, ctx); // §42 aspectRatio
  attachText(scene, ctx);              // §15.4.2 origin, lineBounds, textBounds
  attachParticleSystems(scene, ctx);   // §40 particle simulation
  attachDis(scene, ctx);               // §28 DIS (network via DisSystem::setNetwork)
  std::shared_ptr<InlineRuntimeSystem> inlines;
  if (inlineResolver) {
    inlines = std::make_shared<InlineRuntimeSystem>(scene, std::move(inlineResolver), baseUrl);
    attachNodes(scene, ctx, *inlines, kKindInline | kKindGeoLOD);
    detail::forEachInlineGeometry(scene, [&](X3DNode *, const SFNode &original) {
      inlines->attach(original.get(), ctx);
    });
    ctx.addSystem(inlines);
  }
  // §9 LoadSensor, after the loaders whose outcome it reports.
  const auto loaders = attachLoadSensors(scene, ctx, std::move(assetResolver),
                                         std::move(assetResolverWithBase), std::move(baseUrl));
  if (inlines)
    loaders->setInlineLoadProbe([weak = std::weak_ptr(inlines)](const X3DNode *node)
                                    -> std::optional<ChildStatus> {
      const auto system = weak.lock();
      return system ? system->loadStatus(node) : std::nullopt;
    });
  // A compiler-backed LoadSensor samples the shader system's stage status.
  if (compilesShaders)
    loaders->setShaderLoadProbe([weak = std::weak_ptr(shaders)](const X3DNode *part)
                                    -> std::optional<ShaderLoadReport> {
      const auto system = weak.lock();
      if (!system) return std::nullopt;
      const auto report = system->partLoad(part);
      if (!report) return std::nullopt;
      using extract::shader_detail::SourceState;
      ChildStatus source = ChildStatus::Failed;
      if (report->source == SourceState::Ready) source = ChildStatus::Ready;
      else if (report->source == SourceState::Pending) source = ChildStatus::Loading;
      return ShaderLoadReport{source, report->compiled, report->refreshGeneration};
    });
}

std::shared_ptr<NavigationSystem>
attachInteraction(Scene &scene, X3DExecutionContext &ctx, InteractionOptions options,
                  AnchorActivationHandler anchorHandler, std::string baseUrl) {
  auto &systems = ctx.systems_;
  const auto positionOf = [&](const System *system) {
    return std::find_if(systems.begin(), systems.end(),
                       [system](const auto &entry) { return entry.get() == system; });
  };
  auto *nav = ctx.findSystem<NavigationSystem>();
  auto *anchors = ctx.findSystem<AnchorSystem>();
  // With navigation, interaction runs ahead of the systems that read the
  // viewer (LOD, Billboard and the environmental sensors), so a navigation
  // move is seen in the timestamp it happens (§22.4.1, §23.4.3), not a tick
  // late. Without it, pointing stays after them and picks this tick's LOD
  // level. An interaction system an earlier call placed after them keeps
  // navigation behind it, so the pointer is still offered to sensors first.
  const System *viewReaders = nullptr;
  if (options.navigation && !nav) {
    auto *vds = ctx.findSystem<ViewDependentSystem>();
    const auto *pointing = ctx.findSystem<PointingSensorSystem>();
    const auto after = [&](const System *s) { return s && positionOf(s) > positionOf(vds); };
    if (vds && !after(pointing) && !after(anchors)) viewReaders = vds;
  }

  if (options.pointingSensors && !ctx.findSystem<PointingSensorSystem>()) {
    auto sensors = std::make_shared<PointingSensorSystem>();
    // Inventory once so scenes with no sensors skip the per-tick pick.
    detail::forEachLiveNode(scene, ctx, [&](X3DNode *n) { sensors->attach(n, ctx); });
    const System *next = anchors ? static_cast<System *>(anchors)
                         : nav   ? static_cast<System *>(nav)
                                 : viewReaders;
    systems.insert(positionOf(next), std::move(sensors));
  }
  if (options.anchors && !anchors) {
    auto system = std::make_shared<AnchorSystem>();
    system->setAnchorActivationHandler(std::move(anchorHandler));
    system->setBaseUrlResolver(
        [&scene, baseUrl = std::move(baseUrl)](const X3DNode &node) -> std::string {
          // The map is keyed by shared ownership; the picked node is borrowed.
          // Read the live map so deferred Inline loads supply their own source.
          for (const auto &[owner, base] : scene.nodeBaseUrls)
            if (owner.lock().get() == &node) return base.known() ? base.str() : baseUrl;
          return baseUrl;
        });
    system->setWorldCompatibility([&scene](const auto &anchor, const Scene &model) {
      const auto &source = inline_detail::containingScene(scene, anchor);
      return modelComponentShortfalls(source, model).empty();
    });
    attachNodes(scene, ctx, *system, kKindAnchor);
    systems.insert(positionOf(nav ? static_cast<System *>(nav) : viewReaders), std::move(system));
  }
  if (!options.navigation) return {};
  if (nav) return std::static_pointer_cast<NavigationSystem>(*positionOf(nav));

  auto system = std::make_shared<NavigationSystem>();
  systems.insert(positionOf(viewReaders), system);
  return system;
}

BridgeResult X3DExecutionContext::buildFrom(Scene &scene) {
  if (scene_ != &scene) state_->protoInterfaces_.clearOutputs();
  bindSceneAuthorFields(scene);
  scene_ = &scene;
  normalizeBridgeUnits(scene);
  indexProtoInterfaces(scene);
  return buildRoutes(scene, *this);
}

SessionBuild X3DExecutionContext::buildForSession(Scene &scene, std::string_view worldUrl,
                                                 const Budget &budget) {
  static constexpr auto where = "RuntimeSession::create";
  SessionBuild built;
  budget.check(where);
  built.order = initializeSceneGraph(scene, worldUrl, true);
  budget.check(where);
  built.bridge = built.order.empty() ? buildFrom(scene) : bridgeInitialTree(scene);
  budget.check(where);
  return built;
}

BridgeResult X3DExecutionContext::bridgeInitialTree(Scene &scene) {
  // Membership already recorded the authored unit marks. Only ROUTEs
  // change here, so the layer index still describes the new revision.
  auto result = buildRoutes(scene, *this);
  layersTopology_ = sceneTopologyRevision_;
  return result;
}

std::vector<X3DNode *> resolvePointingSensors(const X3DExecutionContext &ctx,
                                              const PickResult &pick) {
  return PointingSensorSystem::resolve(ctx, pick);
}

InteractionTargets resolveInteractionTargets(const X3DExecutionContext &ctx,
                                             const PickResult &pick) {
  InteractionTargets out;
  if (ctx.findSystem<PointingSensorSystem>()) out.sensors = resolvePointingSensors(ctx, pick);
  if (ctx.findSystem<AnchorSystem>()) out.anchor = resolveAnchor(pick);
  return out;
}

} // namespace x3d::runtime
