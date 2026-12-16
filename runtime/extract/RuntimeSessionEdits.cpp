// RuntimeSessionEdits.cpp — live scene edits on a running session (ADR-0126):
// node creation from text, slot insert and remove, ROUTE add and remove.

#include "RuntimeSession.hpp"
#include "FieldTypeMatch.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/StaticGroup.hpp"

#include <algorithm>
#include <functional>
#include <unordered_map>
#include <unordered_set>

namespace x3d::runtime {
namespace {

using Kind = SceneEditError::Kind;

[[noreturn]] void refuse(Kind kind, const std::string &what) { throw SceneEditError(kind, what); }

std::string describe(const X3DNode &node) { return std::string(node.nodeTypeName()); }

bool isStaticChildren(const X3DNode &node, const std::string &field) {
  return field == "children" && dynamic_cast<const nodes::StaticGroup *>(&node);
}

// A node field of `parent`: a PROTO interface field, else its own or author field.
FieldInfo nodeField(const X3DExecutionContext &ctx, const X3DNode &parent, const std::string &field) {
  std::optional<FieldInfo> info = ctx.protoFieldInfo(parent, field);
  if (!info) info = findEffectiveField(parent, ctx.authorFields(), field);
  if (!info) refuse(Kind::UnknownField, describe(parent) + " has no field '" + field + "'");
  if (!info->isNode()) refuse(Kind::NotNodeField, describe(parent) + "." + field + " holds no nodes");
  return std::move(*info);
}

FieldInfo writableNodeField(const X3DExecutionContext &ctx, const X3DNode &parent,
                            const std::string &field) {
  auto info = nodeField(ctx, parent, field);
  if (info.access != AccessType::InputOutput || !info.get || isStaticChildren(parent, info.x3dName))
    refuse(Kind::NotWritable, describe(parent) + "." + field + " cannot be changed while the scene runs");
  return info;
}

MFNode currentNodes(const X3DNode &parent, const FieldInfo &info) {
  if (!info.get) return {};
  const std::any value = info.get(parent);
  if (const auto *one = std::any_cast<SFNode>(&value)) return *one ? MFNode{*one} : MFNode{};
  if (const auto *list = std::any_cast<MFNode>(&value)) return *list;
  return {};
}

void write(X3DExecutionContext &ctx, X3DNode &parent, const FieldInfo &info, std::any value) {
  switch (ctx.writeField(&parent, info.x3dName, std::move(value))) {
  case FieldWriteResult::Ok: return;
  case FieldWriteResult::NotWritable:
    refuse(Kind::NotWritable, describe(parent) + "." + info.x3dName + " cannot be written");
  default:
    refuse(Kind::Refused, "the scene refuses this node in " + describe(parent) + "." + info.x3dName);
  }
}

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

using OwnerOf = std::function<SFNode(const X3DNode *)>;

// Bind a ROUTE with the rules of a document ROUTE. `ownerOf` names the owner
// of each physical endpoint, so a ROUTE to a node outside the scene goes when
// the node does.
void bindRoute(X3DExecutionContext &ctx, X3DNode &from, const std::string &fromField, X3DNode &to,
               const std::string &toField, const OwnerOf &ownerOf) {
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

} // namespace

MFNode RuntimeSession::childNodes(const X3DNode *parent, const std::string &field) const {
  if (!parent) {
    MFNode roots;
    for (const auto &root : doc_.scene.rootNodes)
      if (root) roots.push_back(root);
    return roots;
  }
  const auto info = nodeField(ctx_, *parent, field);
  if (!info.get) refuse(Kind::NotNodeField, describe(*parent) + "." + field + " holds no value");
  if (isStaticChildren(*parent, info.x3dName)) return {};
  return currentNodes(*parent, info);
}

MFNode RuntimeSession::createNodes(const std::string &text) {
  return createNodes(text, codec::ParseLimits{});
}

MFNode RuntimeSession::createNodes(const std::string &text, const codec::ParseLimits &limits,
                                   std::size_t maxRoots) {
  Scene &scene = doc_.scene;
  X3DDocument made = codec::parseSceneText(
      text, limits, ModelCapabilities{scene.sourceProfile, scene.sourceVersion, scene.sourceComponents});
  Scene &fragment = made.scene;
  MFNode roots;
  for (const auto &root : fragment.rootNodes)
    if (root) roots.push_back(root);
  if (roots.size() > maxRoots)
    refuse(Kind::TooManyRoots, "the text has " + std::to_string(roots.size()) + " root nodes, more than " +
                                   std::to_string(maxRoots));

  // Author fields (Script, shader, PROTO-body nodes) and PROTO interfaces join
  // this session's tables; their nodes are new, so no entry is replaced.
  scene.authorFields->importFrom(*fragment.authorFields);
  const bool instances = !fragment.expandedSources.empty();
  for (auto &[node, instance] : fragment.expandedSources) scene.expandedSources.insert_or_assign(node, std::move(instance));
  for (auto &[node, redirects] : fragment.protoRedirects) scene.protoRedirects.insert_or_assign(node, std::move(redirects));
  for (const auto &placement : fragment.protoPeerPlacements)
    if (auto peer = placement.peer.lock()) pendingPeers_.push_back({placement.primary, std::move(peer)});
  if (instances) ctx_.rootNodesChanged(scene); // index the new PROTO interfaces

  // The text's own ROUTEs bind as a document's would; ones the scene rules
  // reject are left out, as the bridge leaves them out of a parsed scene.
  MFNode reachable = roots;
  reachable.insert(reachable.end(), fragment.protoPeerNodes.begin(), fragment.protoPeerNodes.end());
  const auto owners = ownersBelow(fragment, reachable);
  const OwnerOf ownerOf = [&](const X3DNode *node) {
    const auto found = owners.find(node);
    return found == owners.end() ? ctx_.sceneNodeRef(node) : found->second;
  };
  for (const auto &r : fragment.resolvedProtoRoutes) {
    if (!r.from || !r.to) continue;
    const auto source = physicalEndpoint(ctx_, *r.from, r.fromField);
    const auto sink = physicalEndpoint(ctx_, *r.to, r.toField);
    if (source && sink && isSource(source->access) && isSink(sink->access) &&
        sameWireType(source->type, sink->type))
      ctx_.addRoute({r.from.get(), source->x3dName}, {r.to.get(), sink->x3dName}, r.from, r.to);
  }
  fragment.resolveRoutes();
  for (const Route &r : fragment.routes) {
    auto from = r.from.lock(), to = r.to.lock();
    if (!from || !to) continue;
    try {
      bindRoute(ctx_, *from, r.fromField, *to, r.toField, ownerOf);
    } catch (const SceneEditError &) {
    }
  }
  return roots;
}

void RuntimeSession::insertNode(X3DNode *parent, std::string field, std::size_t index,
                                std::shared_ptr<X3DNode> child) {
  if (!child) throw std::invalid_argument("insertNode: null child");
  Scene &scene = doc_.scene;
  if (!parent) {
    if (!ctx_.addRootNode(scene, child, index))
      refuse(Kind::Refused, "the scene refuses " + describe(*child) + " as a root node");
  } else {
    if (field.empty()) {
      field = child->defaultContainerField();
      if (field == "value" && !findEffectiveField(*parent, ctx_.authorFields(), field)) field = "metadata";
    }
    const auto info = writableNodeField(ctx_, *parent, field);
    std::unordered_set<const X3DNode *> below;
    ctx_.collectSubtreeNodes(child.get(), below);
    if (below.contains(parent))
      refuse(Kind::Contains, describe(*child) + " contains " + describe(*parent));
    auto nodes = currentNodes(*parent, info);
    if (info.type == X3DFieldType::SFNode) {
      if (!nodes.empty())
        refuse(Kind::Occupied, describe(*parent) + "." + info.x3dName + " already holds a node; remove it first");
      write(ctx_, *parent, info, std::any(SFNode(std::move(child))));
    } else {
      nodes.insert(nodes.begin() + static_cast<std::ptrdiff_t>(std::min(index, nodes.size())), std::move(child));
      write(ctx_, *parent, info, std::any(std::move(nodes)));
    }
  }
  // PROTO body peers start running once their instance is in the scene.
  bool joined = false;
  std::erase_if(pendingPeers_, [&](PendingPeer &pending) {
    const auto primary = pending.primary.lock();
    if (!primary) return true;
    if (!ctx_.sceneNodes().contains(primary.get())) return false;
    scene.protoPeerNodes.push_back(pending.peer);
    scene.protoPeerPlacements.push_back({primary, pending.peer});
    joined = true;
    return true;
  });
  if (joined) ctx_.rootNodesChanged(scene);
}

std::shared_ptr<X3DNode> RuntimeSession::removeNode(X3DNode *parent, const std::string &field,
                                                    std::size_t index) {
  Scene &scene = doc_.scene;
  if (!parent) {
    if (index >= scene.rootNodes.size() || !scene.rootNodes[index])
      refuse(Kind::NoNode, "no root node at index " + std::to_string(index));
    auto taken = scene.rootNodes[index];
    ctx_.removeRootNode(scene, taken.get());
    return taken;
  }
  const auto info = writableNodeField(ctx_, *parent, field);
  auto nodes = currentNodes(*parent, info);
  if (index >= nodes.size())
    refuse(Kind::NoNode, describe(*parent) + "." + info.x3dName + " has no node at index " + std::to_string(index));
  auto taken = nodes[index];
  if (info.type == X3DFieldType::SFNode) {
    write(ctx_, *parent, info, std::any(SFNode{}));
  } else {
    nodes.erase(nodes.begin() + static_cast<std::ptrdiff_t>(index));
    write(ctx_, *parent, info, std::any(std::move(nodes)));
  }
  return taken;
}

void RuntimeSession::addRoute(X3DNode *from, const std::string &fromField, X3DNode *to,
                              const std::string &toField) {
  if (!from || !to) throw std::invalid_argument("addRoute: null node");
  for (const X3DNode *end : {from, to})
    if (!ctx_.sceneNodes().contains(end))
      refuse(Kind::Refused, describe(*end) + " is not in the scene");
  bindRoute(ctx_, *from, fromField, *to, toField,
            [&](const X3DNode *node) { return ctx_.sceneNodeRef(node); });
}

void RuntimeSession::removeRoute(X3DNode *from, const std::string &fromField, X3DNode *to,
                                 const std::string &toField) {
  if (!from || !to) throw std::invalid_argument("removeRoute: null node");
  const auto source = ctx_.routeEndpoint(*from, fromField, true);
  const auto sink = ctx_.routeEndpoint(*to, toField, false);
  const auto routed = [&](const FieldAddress &out, const FieldAddress &in) {
    // The graph keys endpoints as X3DExecutionContext::addRoute stored them.
    const auto stored = resolveFieldAlias(in.node, ctx_.authorFields(), in.field);
    const FieldAddress target{in.node, resolveFieldAlias(in.node, stored)};
    const auto &sinks = ctx_.graph().sinks({out.node, resolveFieldAlias(out.node, ctx_.authorFields(), out.field)});
    return std::find(sinks.begin(), sinks.end(), target) != sinks.end();
  };
  bool found = false;
  if (source && sink)
    for (const auto &out : source->targets)
      for (const auto &in : sink->targets) found = found || routed(out, in);
  if (!found)
    refuse(Kind::NoRoute, "no ROUTE from " + describe(*from) + "." + fromField + " to " +
                              describe(*to) + "." + toField);
  for (const auto &out : source->targets)
    for (const auto &in : sink->targets) ctx_.removeRoute(out, in);
}

} // namespace x3d::runtime
