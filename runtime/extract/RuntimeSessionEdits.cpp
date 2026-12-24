// RuntimeSessionEdits.cpp — live scene edits on a running session (ADR-0126):
// node creation from text, slot insert and remove, ROUTE add and remove.

#include "RuntimeSession.hpp"
#include "FieldTypeMatch.hpp"
#include "RouteDiagnostics.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/StaticGroup.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"

#include <algorithm>
#include <iterator>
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

// ISO/IEC 19775-1 gives each node field the node types it holds.
void refuseWrongType(const X3DExecutionContext &ctx, X3DNode &parent, const std::string &field,
                     const X3DNode &child) {
  const auto check = [&](const X3DNode &holder, const std::string &name) {
    if (!nodes::X3DInterfaceRegistry::acceptsChild(holder, name, child))
      refuse(Kind::Refused, describe(parent) + "." + field + " does not take " + describe(child) + " nodes");
  };
  if (const auto iface = ctx.protoInterfaceField(&parent, field, false)) {
    for (const auto &target : iface->targets) check(*target.node, target.field);
  } else {
    check(parent, field);
  }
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

SceneOutline RuntimeSession::outline(const std::unordered_set<const X3DNode *> &open,
                                     std::size_t maxRows) const {
  SceneOutline result;
  const auto &mounts = doc_.scene.expandedInlineScenes;
  // Calls visit(field, nodes) until it returns false.
  const auto eachField = [&](const X3DNode &node, auto &&visit) {
    if (const auto *roots = inlineRoots(mounts, node))
      if (!visit(std::string(), *roots)) return;
    for (const auto &info : effectiveFields(node, ctx_.authorFields())) {
      if (!info.isNode() || info.access == AccessType::OutputOnly || isStaticChildren(node, info.x3dName)) continue;
      if (!visit(info.x3dName, currentNodes(node, info))) return;
    }
  };
  const auto list = [&](auto &self, const Scene &scope, const std::string &field, const MFNode &nodes,
                        std::size_t depth) -> bool {
    for (std::size_t i = 0; i < nodes.size(); ++i) {
      const auto &node = nodes[i];
      if (!node) continue;
      if (result.rows.size() >= maxRows) {
        result.truncated = true;
        return false;
      }
      const auto at = result.rows.size();
      result.rows.push_back({node, field, i, depth, false, false, {}});
      const Scene *inside = &scope;
      if (const auto mount = mounts.find(node); mount != mounts.end() && mount->second) {
        result.rows[at].mountsScene = true;
        inside = mount->second.get();
      }
      if (const auto proto = scope.expandedSources.find(node.get()); proto != scope.expandedSources.end())
        result.rows[at].protoName = proto->second.name;
      const bool descend = depth < kMaxNestingDepth && open.contains(node.get());
      bool more = true;
      eachField(*node, [&](const std::string &name, const MFNode &children) {
        const bool any = std::ranges::any_of(children, [](const auto &child) { return child != nullptr; });
        result.rows[at].hasChildren |= any;
        if (!descend) return !any;
        more = self(self, name.empty() ? *inside : scope, name, children, depth + 1);
        return more;
      });
      if (!more) return false;
    }
    return true;
  };
  list(list, doc_.scene, {}, doc_.scene.rootNodes, 0);
  return result;
}

MFNode RuntimeSession::createNodes(const std::string &text) {
  return createNodes(text, parseLimits_);
}

MFNode RuntimeSession::createNodes(const std::string &text, const codec::ParseLimits &limits,
                                   std::size_t maxRoots, std::vector<SceneTextProblem> *problems) {
  if (problems) problems->clear();
  Scene &scene = doc_.scene;
  X3DDocument made = codec::parseSceneText(
      text, limits, ModelCapabilities{scene.sourceProfile, scene.sourceVersion, scene.sourceComponents},
      createdText_);
  std::erase(made.scene.rootNodes, nullptr);
  if (made.scene.rootNodes.size() > maxRoots)
    refuse(Kind::TooManyRoots, "the text has " + std::to_string(made.scene.rootNodes.size()) + " root nodes, more than " +
                                   std::to_string(maxRoots));
  if (problems) {
    *problems = codec::sceneTextProblems(made);
    std::ranges::move(routeDiagnostics(made.scene), std::back_inserter(*problems));
  }
  return createNodes(std::move(made));
}

MFNode RuntimeSession::createNodes(X3DDocument made) {
  for (auto &warning : made.protoWarnings)
    if (warning.kind == ProtoWarning::Kind::UnresolvedExtern) doc_.protoWarnings.push_back(std::move(warning));
  adoptFragment(ctx_, doc_.scene, made.scene);
  MFNode roots = std::move(made.scene.rootNodes);
  std::erase(roots, nullptr);
  return roots;
}

void RuntimeSession::insertNode(X3DNode *parent, std::string field, std::size_t index,
                                std::shared_ptr<X3DNode> child) {
  if (!child) throw std::invalid_argument("insertNode: null child");
  Scene &scene = doc_.scene;
  if (!parent) {
    using Registry = nodes::X3DInterfaceRegistry;
    if (!Registry::interfacesOf(child->nodeTypeName()).empty() && child->nodeTypeName() != "LayerSet" &&
        !Registry::nodeImplements(child.get(), nodes::InterfaceId::X3DChildNode))
      refuse(Kind::Refused, describe(*child) + " cannot be a root node");
    if (!ctx_.addRootNode(scene, child, index))
      refuse(Kind::Refused, "the scene refuses " + describe(*child) + " as a root node");
  } else {
    if (field.empty()) {
      field = child->defaultContainerField();
      if (field == "value" && !findEffectiveField(*parent, ctx_.authorFields(), field)) field = "metadata";
    }
    const auto info = writableNodeField(ctx_, *parent, field);
    if (ctx_.wouldContain(*parent, std::any(child)))
      refuse(Kind::Contains, describe(*child) + " contains " + describe(*parent));
    refuseWrongType(ctx_, *parent, info.x3dName, *child);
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
  syncProtoPeers(ctx_, scene);
}

std::shared_ptr<X3DNode> RuntimeSession::removeNode(X3DNode *parent, const std::string &field,
                                                    std::size_t index) {
  Scene &scene = doc_.scene;
  if (!parent) {
    if (index >= scene.rootNodes.size() || !scene.rootNodes[index])
      refuse(Kind::NoNode, "no root node at index " + std::to_string(index));
    auto taken = scene.rootNodes[index];
    ctx_.removeRootNode(scene, taken.get());
    syncProtoPeers(ctx_, scene);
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
  syncProtoPeers(ctx_, scene);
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
