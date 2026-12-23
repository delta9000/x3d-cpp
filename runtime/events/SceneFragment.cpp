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

// An instance made at run time dies with its last holder. Its entries go before
// another node can take its address.
void dropDeadInstances(X3DExecutionContext &ctx, Scene &scene) {
  std::unordered_set<const X3DNode *> dead;
  std::erase_if(scene.runtimeInstances, [&](const auto &entry) {
    if (!entry.second.expired()) return false;
    scene.expandedSources.erase(entry.first);
    scene.protoRedirects.erase(entry.first);
    dead.insert(entry.first);
    return true;
  });
  if (!dead.empty()) ctx.removeProtoInterfaces(dead);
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

void bindRoute(X3DExecutionContext &ctx, X3DNode &from, const std::string &fromField, X3DNode &to,
               const std::string &toField, const NodeOwnerOf &ownerOf) {
  const auto source = ctx.routeEndpoint(from, fromField, true);
  if (!source) refuse(Kind::UnknownField, describe(from) + " has no field '" + fromField + "' that can send events");
  const auto sink = ctx.routeEndpoint(to, toField, false);
  if (!sink) refuse(Kind::UnknownField, describe(to) + " has no field '" + toField + "' that can receive events");
  if (!isSource(source->access))
    refuse(Kind::NotRouteable, describe(from) + "." + fromField + " is not an output");
  if (!isSink(sink->access))
    refuse(Kind::NotRouteable, describe(to) + "." + toField + " is not an input");
  if (!sameWireType(source->type, sink->type))
    refuse(Kind::TypeMismatch, "type mismatch routing '" + fromField + "' to '" + toField + "'");
  for (const auto &out : source->targets)
    for (const auto &in : sink->targets) ctx.addRoute(out, in, ownerOf(out.node), ownerOf(in.node));
}

void adoptFragment(X3DExecutionContext &ctx, Scene &scene, Scene &fragment) {
  dropDeadInstances(ctx, scene);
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
      scene.runtimeInstances.emplace_back(node, owner->second);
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

void joinProtoPeers(X3DExecutionContext &ctx, Scene &scene) {
  if (scene.pendingProtoPeers.empty()) return;
  bool joined = false;
  std::erase_if(scene.pendingProtoPeers, [&](const Scene::PendingProtoPeer &pending) {
    const auto primary = pending.primary.lock();
    if (!primary) return true;
    if (!ctx.sceneNodes().contains(primary.get())) return false;
    scene.protoPeerNodes.push_back(pending.peer);
    scene.protoPeerPlacements.push_back({primary, pending.peer});
    joined = true;
    return true;
  });
  if (joined) ctx.rootNodesChanged(scene);
}

} // namespace x3d::runtime
