#include "SceneFragment.hpp"

#include "DynamicField.hpp"
#include "FieldTypeMatch.hpp"
#include "RecursionLimits.hpp"
#include "UnitConversion.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"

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
  fragment.resolveRoutes();
  for (const Route &r : fragment.routes) {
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
