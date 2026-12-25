#include "SceneFragment.hpp"

#include "DynamicField.hpp"
#include "FieldTypeMatch.hpp"
#include "RecursionLimits.hpp"
#include "UnitConversion.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {
namespace {

using Kind = SceneEditError::Kind;

[[noreturn]] void refuse(Kind kind, const std::string &what) { throw SceneEditError(kind, what); }

std::string describe(const X3DNode &node) { return std::string(node.nodeTypeName()); }

std::optional<FieldInfo> physicalEndpoint(const X3DExecutionContext &ctx, X3DNode &node,
                                          const std::string &field) {
  return findEffectiveField(node, ctx.authorFields(), resolveFieldAlias(&node, ctx.authorFields(), field));
}

bool isSource(AccessType access) {
  return access == AccessType::OutputOnly || access == AccessType::InputOutput;
}

bool isSink(AccessType access) {
  return access == AccessType::InputOnly || access == AccessType::InputOutput;
}

// Every node reachable from `roots`, by address, with its owning pointer.
std::unordered_map<const X3DNode *, SFNode> ownersBelow(const Scene &scene, const MFNode &roots) {
  std::unordered_map<const X3DNode *, SFNode> owners;
  std::function<void(const SFNode &, std::size_t)> walk = [&](const SFNode &node, std::size_t depth) {
    if (!node || depth >= kMaxNestingDepth || !owners.emplace(node.get(), node).second) return;
    forEachSceneChild(scene.expandedInlineScenes, *node,
                      [&](const FieldInfo &, const SFNode &child) { walk(child, depth + 1); });
    for (const auto &field : scene.authorFields->authorFields(*node)) {
      if (!field.get || !field.isNode()) continue;
      const std::any value = field.get(*node);
      if (const auto *one = std::any_cast<SFNode>(&value)) walk(*one, depth + 1);
      if (const auto *list = std::any_cast<MFNode>(&value))
        for (const auto &child : *list) walk(child, depth + 1);
    }
  };
  for (const auto &root : roots) walk(root, 0);
  return owners;
}

// What an instance made at run time leads to from outside the scene: its nodes, the
// peers waiting for it, and those of the instances inside it.
struct InstanceGroup {
  std::unordered_map<const X3DNode *, long> held; // owning references from the group and its tables
  std::unordered_set<const X3DNode *> nodes;
  std::vector<SFNode> alive; // the same nodes, taken after their owners were counted
  bool outside = false; // something else owns one of the nodes
};

// The waiting peers of each primary, borrowed from Scene::pendingProtoPeers.
using PeersOf = std::unordered_map<const X3DNode *, std::vector<const SFNode *>>;

InstanceGroup groupOf(const Scene &scene, const PeersOf &peersOf, const SFNode &primary) {
  InstanceGroup group;
  std::vector<const X3DNode *> pending;
  std::unordered_map<const X3DNode *, long> owners;
  const auto enter = [&](const SFNode &node) {
    if (!group.nodes.insert(node.get()).second) return;
    owners[node.get()] = node.use_count();
    group.alive.push_back(node);
    pending.push_back(node.get());
  };
  const auto hold = [&](const SFNode &node) {
    ++group.held[node.get()];
    enter(node);
  };
  enter(primary);
  --owners[primary.get()]; // the caller's own reference
  while (!pending.empty()) {
    const auto *node = pending.back();
    pending.pop_back();
    forEachChildNode(*node, [&](const FieldInfo &, const SFNode &child) { hold(child); });
    scene.authorFields->forEachHeldNode(*node, hold);
    if (const auto found = peersOf.find(node); found != peersOf.end())
      for (const auto *peer : found->second) hold(*peer);
    auto *key = const_cast<X3DNode *>(node);
    if (const auto found = scene.protoRedirects.find(key); found != scene.protoRedirects.end())
      for (const auto &[_, targets] : found->second)
        for (const auto &target : targets)
          if (target.targetNode) hold(target.targetNode);
    if (const auto found = scene.expandedSources.find(key); found != scene.expandedSources.end())
      for (const auto &field : found->second.fieldValues)
        for (const auto &value : field.nodeValue)
          if (value) hold(value);
  }
  for (const auto &[node, count] : owners) group.outside |= count > group.held[node];
  return group;
}

// The tables below keep the body nodes of an instance alive, its primary among
// them, and a body Script often names the primary too. Let go of the removed
// instances that nothing else owns. Looks once their number has doubled.
void releaseUnownedInstances(X3DExecutionContext &ctx, Scene &scene) {
  constexpr std::size_t kMinInstances = 16;
  if (scene.runtimeInstances.size() < std::max(kMinInstances, scene.runtimeInstancesScanAt)) return;
  PeersOf peersOf;
  for (const auto &pending : scene.pendingProtoPeers)
    if (const auto primary = pending.primary.lock(); primary && pending.peer)
      peersOf[primary.get()].push_back(&pending.peer);
  std::unordered_set<const X3DNode *> released;
  std::vector<SFNode> alive; // until no table names them
  for (const auto &[key, instance] : scene.runtimeInstances) {
    const auto primary = instance.lock();
    if (!primary || released.contains(primary.get()) || ctx.sceneNodes().contains(primary.get())) continue;
    const auto group = groupOf(scene, peersOf, primary);
    if (group.outside) continue;
    released.insert(group.nodes.begin(), group.nodes.end());
    alive.insert(alive.end(), group.alive.begin(), group.alive.end());
  }
  if (!released.empty()) {
    ctx.removeProtoInterfaces(released);
    std::erase_if(scene.runtimeInstances, [&](const auto &entry) { return released.contains(entry.first); });
    std::erase_if(scene.pendingProtoPeers, [&](const Scene::PendingProtoPeer &pending) {
      return released.contains(pending.primary.lock().get());
    });
    for (const auto *node : released) {
      scene.protoRedirects.erase(const_cast<X3DNode *>(node));
      scene.expandedSources.erase(const_cast<X3DNode *>(node));
      scene.authorFields->erase(*node);
    }
  }
  scene.runtimeInstancesScanAt = 2 * scene.runtimeInstances.size();
}

// An instance outside the scene dies with its last holder. Its entries go before
// another node that takes its address could pass for it.
void dropDeadInstances(X3DExecutionContext &ctx, Scene &scene) {
  std::unordered_set<const X3DNode *> dead;
  std::erase_if(scene.runtimeInstances, [&](const auto &entry) {
    if (!entry.second.expired()) return false;
    scene.expandedSources.erase(entry.first);
    scene.protoRedirects.erase(entry.first);
    dead.insert(entry.first);
    return true;
  });
  if (dead.empty()) return;
  for (const auto &[_, child] : scene.expandedInlineScenes)
    if (child && !child->expandedSources.empty())
      for (const auto *node : dead) {
        child->expandedSources.erase(const_cast<X3DNode *>(node));
        child->protoRedirects.erase(const_cast<X3DNode *>(node));
      }
  ctx.removeProtoInterfaces(dead);
}

// Take over the instances that left the scene since the last call. False when none did.
bool trackRemovedInstances(X3DExecutionContext &ctx, Scene &scene) {
  auto removed = ctx.takeDetachedInstances();
  for (auto &[node, instance] : removed) {
    auto &entry = scene.runtimeInstances[node];
    if (entry.expired()) entry = std::move(instance); // else a newer instance has the address
  }
  return !removed.empty();
}

// The IMPORT statements of a text. Their names belong to the text, so they
// never enter the running scene's DEF names.
class ImportedNames {
public:
  explicit ImportedNames(const Scene &fragment) {
    for (const Import &import : fragment.imports) {
      if (import.aliasConflict || fragment.defs.contains(import.alias())) continue;
      if (const auto inlined = fragment.resolve(import.inlineDEF))
        names_.try_emplace(import.alias(), inlined, &import);
    }
  }
  const std::pair<SFNode, const Import *> *find(const std::string &name) const {
    const auto found = names_.find(name);
    return found == names_.end() ? nullptr : &found->second;
  }

private:
  std::unordered_map<std::string, std::pair<SFNode, const Import *>> names_;
};

// A ROUTE to or from an imported node binds when the Inline it names loads
// (wireInlineImports), as a ROUTE of a PROTO body does.
void deferRoute(X3DExecutionContext &ctx, Scene &scene, const Scene &fragment, const ImportedNames &imported,
                const Route &route, const NodeOwnerOf &ownerOf) {
  DeferredProtoRoute deferred;
  const auto endpoint = [&](const std::string &name, const std::string &field, bool asSource) {
    DeferredProtoEndpoint out;
    if (const auto *from = imported.find(name)) {
      out.inlineNode = from->first;
      out.exportedName = from->second->importedDEF;
      out.field = field;
      deferred.owner = from->first;
    } else if (const auto node = fragment.resolve(name)) {
      const auto local = ctx.routeEndpoint(*node, field, asSource);
      if (!local || !(asSource ? isSource(local->access) : isSink(local->access))) return out;
      out.nominalType = local->type;
      for (const auto &target : local->targets)
        out.targets.emplace_back(ownerOf(target.node), target.field);
    }
    return out;
  };
  deferred.source = endpoint(route.fromNode, route.fromField, true);
  deferred.sink = endpoint(route.toNode, route.toField, false);
  scene.deferredProtoRoutes.push_back(std::move(deferred));
}

} // namespace

namespace {
using Endpoint = X3DExecutionContext::ProtoInterfaceField;
std::pair<Endpoint, Endpoint> routeEnds(X3DExecutionContext &ctx, X3DNode &from, const std::string &fromField,
                                        X3DNode &to, const std::string &toField) {
  auto source = ctx.routeEndpoint(from, fromField, true);
  if (!source) refuse(Kind::UnknownField, describe(from) + " has no field '" + fromField + "' that can send events");
  auto sink = ctx.routeEndpoint(to, toField, false);
  if (!sink) refuse(Kind::UnknownField, describe(to) + " has no field '" + toField + "' that can receive events");
  if (!isSource(source->access))
    refuse(Kind::NotRouteable, describe(from) + "." + fromField + " is not an output");
  if (!isSink(sink->access))
    refuse(Kind::NotRouteable, describe(to) + "." + toField + " is not an input");
  if (!sameWireType(source->type, sink->type))
    refuse(Kind::TypeMismatch, "type mismatch routing '" + fromField + "' to '" + toField + "'");
  return {std::move(*source), std::move(*sink)};
}
} // namespace

void bindRoute(X3DExecutionContext &ctx, X3DNode &from, const std::string &fromField, X3DNode &to,
               const std::string &toField, const NodeOwnerOf &ownerOf) {
  const auto ends = routeEnds(ctx, from, fromField, to, toField);
  for (const auto &out : ends.first.targets)
    for (const auto &in : ends.second.targets) ctx.addRoute(out, in, ownerOf(out.node), ownerOf(in.node));
}

void checkRoute(X3DExecutionContext &ctx, X3DNode &from, const std::string &fromField, X3DNode &to,
                const std::string &toField) {
  routeEnds(ctx, from, fromField, to, toField);
}

void adoptFragment(X3DExecutionContext &ctx, Scene &scene, Scene &fragment) {
  trackRemovedInstances(ctx, scene);
  releaseUnownedInstances(ctx, scene);
  dropDeadInstances(ctx, scene);
  scene.dropDeadNodeRecords();
  normalizeRuntimeUnits(fragment);
  MFNode reachable = fragment.rootNodes;
  reachable.insert(reachable.end(), fragment.protoPeerNodes.begin(), fragment.protoPeerNodes.end());
  const auto owners = ownersBelow(fragment, reachable);
  const NodeOwnerOf ownerOf = [&](const X3DNode *node) {
    const auto found = owners.find(node);
    return found == owners.end() ? ctx.sceneNodeRef(node) : found->second;
  };

  // Instances whose EXTERNPROTO is still loading resume once they are placed.
  for (auto &pending : fragment.pendingExternInstances) {
    pending.unplaced = true;
    if (std::ranges::find(scene.pendingExternProtos, pending.pendingUrl) == scene.pendingExternProtos.end())
      scene.pendingExternProtos.push_back(pending.pendingUrl);
    scene.pendingExternInstances.push_back(std::move(pending));
  }
  fragment.pendingExternInstances.clear();

  // The nodes are new, so no entry is replaced.
  scene.authorFields->importFrom(*fragment.authorFields);
  scene.nodeBaseUrls.insert(fragment.nodeBaseUrls.begin(), fragment.nodeBaseUrls.end());
  std::vector<const X3DNode *> instances;
  for (auto &[node, instance] : fragment.expandedSources) {
    if (const auto owner = owners.find(node); owner != owners.end())
      scene.runtimeInstances.insert_or_assign(node, owner->second);
    instances.push_back(node);
    scene.expandedSources.insert_or_assign(node, std::move(instance));
  }
  for (auto &[node, redirects] : fragment.protoRedirects)
    scene.protoRedirects.insert_or_assign(node, std::move(redirects));
  fragment.expandedSources.clear();
  fragment.protoRedirects.clear();
  for (const auto &placement : fragment.protoPeerPlacements)
    if (auto peer = placement.peer.lock())
      scene.pendingProtoPeers.push_back({placement.primary, std::move(peer)});
  ctx.addProtoInterfaces(scene, instances);

  // ROUTEs the scene rules reject are left out, as the bridge leaves them out
  // of a parsed scene.
  for (const auto &r : fragment.resolvedProtoRoutes) {
    if (!r.from || !r.to) continue;
    const auto source = physicalEndpoint(ctx, *r.from, r.fromField);
    const auto sink = physicalEndpoint(ctx, *r.to, r.toField);
    if (source && sink && isSource(source->access) && isSink(sink->access) &&
        sameWireType(source->type, sink->type))
      ctx.addRoute({r.from.get(), source->x3dName}, {r.to.get(), sink->x3dName}, r.from, r.to);
  }
  std::erase_if(scene.deferredProtoRoutes, [](const auto &route) { return route.owner.expired(); });
  scene.deferredProtoRoutes.insert(scene.deferredProtoRoutes.end(), fragment.deferredProtoRoutes.begin(),
                                   fragment.deferredProtoRoutes.end());
  fragment.resolveRoutes();
  const ImportedNames imported(fragment);
  for (const Route &r : fragment.routes) {
    if (imported.find(r.fromNode) || imported.find(r.toNode)) {
      deferRoute(ctx, scene, fragment, imported, r, ownerOf);
      continue;
    }
    auto from = r.from.lock(), to = r.to.lock();
    if (!from || !to) continue;
    try {
      bindRoute(ctx, *from, r.fromField, *to, r.toField, ownerOf);
    } catch (const SceneEditError &) {
    }
  }
}

void syncProtoPeers(X3DExecutionContext &ctx, Scene &scene) {
  if (trackRemovedInstances(ctx, scene)) dropDeadInstances(ctx, scene);
  std::unordered_set<const X3DNode *> removed;
  const auto inScene = [&](const SFNode &node) {
    return node && ctx.sceneNodes().contains(node.get()) && !removed.contains(node.get());
  };
  bool changed = false;
  if (!scene.protoPeerPlacements.empty() && scene.protoPeersCheckedAt != ctx.sceneTopologyRevision()) {
    removed = ctx.removedInstances(scene);
    std::unordered_set<const X3DNode *> leaving;
    std::erase_if(scene.protoPeerPlacements, [&](const Scene::ProtoPeerPlacement &placement) {
      auto primary = placement.primary.lock();
      auto peer = placement.peer.lock();
      if (!peer || inScene(primary)) return !peer;
      leaving.insert(peer.get());
      if (primary) scene.pendingProtoPeers.push_back({std::move(primary), std::move(peer)});
      return true;
    });
    if (!leaving.empty()) {
      std::erase_if(scene.protoPeerNodes, [&](const SFNode &peer) { return leaving.contains(peer.get()); });
      changed = true;
    }
  }
  std::erase_if(scene.pendingProtoPeers, [&](const Scene::PendingProtoPeer &pending) {
    const auto primary = pending.primary.lock();
    if (!primary) return true;
    if (!inScene(primary)) return false;
    scene.protoPeerNodes.push_back(pending.peer);
    scene.protoPeerPlacements.push_back({primary, pending.peer});
    changed = true;
    return true;
  });
  if (changed) ctx.rootNodesChanged(scene);
  scene.protoPeersCheckedAt = ctx.sceneTopologyRevision();
}

} // namespace x3d::runtime
