// RuntimeSessionEdits.cpp — live scene edits on a running session (ADR-0126):
// node creation from text, slot insert and remove, ROUTE add and remove, and
// several edits as one.

#include "RuntimeSession.hpp"
#include "FieldTypeMatch.hpp"
#include "JsonWriter.hpp"
#include "LiveDocument.hpp"
#include "RouteDiagnostics.hpp"
#include "SceneStage.hpp"
#include "VrmlWriter.hpp"
#include "X3DParse.hpp"
#include "XmlWriter.hpp"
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

void checkWritten(FieldWriteResult result, const X3DNode &parent, const FieldInfo &info) {
  switch (result) {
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

void refuseWrongRoot(const X3DNode &child) {
  using Registry = nodes::X3DInterfaceRegistry;
  if (!Registry::interfacesOf(child.nodeTypeName()).empty() && child.nodeTypeName() != "LayerSet" &&
      !Registry::nodeImplements(&child, nodes::InterfaceId::X3DChildNode))
    refuse(Kind::Refused, describe(child) + " cannot be a root node");
}

std::string containerField(const X3DExecutionContext &ctx, const X3DNode &parent, const X3DNode &child) {
  std::string field = child.defaultContainerField();
  if (field == "value" && !findEffectiveField(parent, ctx.authorFields(), field)) field = "metadata";
  return field;
}

// The value of `parent`.`info` with `child` in front of `at` (nodes, position).
template <class At>
std::any withChild(const X3DExecutionContext &ctx, X3DNode &parent, const FieldInfo &info,
                   const std::shared_ptr<X3DNode> &child, At &&at) {
  if (ctx.wouldContain(parent, std::any(child)))
    refuse(Kind::Contains, describe(*child) + " contains " + describe(parent));
  refuseWrongType(ctx, parent, info.x3dName, *child);
  auto nodes = currentNodes(parent, info);
  const auto index = at(nodes);
  if (info.type == X3DFieldType::SFNode) {
    if (!nodes.empty())
      refuse(Kind::Occupied, describe(parent) + "." + info.x3dName + " already holds a node; remove it first");
    return std::any(SFNode(child));
  }
  nodes.insert(nodes.begin() + static_cast<std::ptrdiff_t>(index), child);
  return std::any(std::move(nodes));
}

std::any withoutChild(const FieldInfo &info, MFNode nodes, std::size_t index) {
  if (info.type == X3DFieldType::SFNode) return std::any(SFNode{});
  nodes.erase(nodes.begin() + static_cast<std::ptrdiff_t>(index));
  return std::any(std::move(nodes));
}

std::size_t indexOf(const MFNode &nodes, const std::shared_ptr<X3DNode> &node) {
  const auto at = std::ranges::find(nodes, node);
  if (at == nodes.end()) refuse(Kind::NoNode, "the " + describe(*node) + " to insert before is not in that list");
  return static_cast<std::size_t>(at - nodes.begin());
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

std::string RuntimeSession::writeScene(codec::Encoding encoding, const std::shared_ptr<X3DNode> &at,
                                       std::vector<std::string> *omitted, std::size_t maxBytes) {
  const LiveDocument live(ctx_, doc_, at, maxBytes);
  if (omitted) *omitted = live.omitted();
  std::string text;
  switch (encoding) {
  case codec::Encoding::XML: text = codec::XmlWriter{}.writeDocument(live.document()); break;
  case codec::Encoding::ClassicVRML: text = codec::VrmlWriter{}.writeDocument(live.document()); break;
  case codec::Encoding::JSON: text = codec::JsonWriter{}.writeDocument(live.document()); break;
  default: throw std::invalid_argument("writeScene: the encoding is XML, ClassicVRML or JSON");
  }
  if (text.size() > maxBytes) throw std::length_error("the scene is longer than the text may be");
  return text;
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
    refuseWrongRoot(*child);
    if (!ctx_.addRootNode(scene, child, index))
      refuse(Kind::Refused, "the scene refuses " + describe(*child) + " as a root node");
  } else {
    const auto info = writableNodeField(ctx_, *parent, field.empty() ? containerField(ctx_, *parent, *child) : field);
    auto value = withChild(ctx_, *parent, info, child, [&](const MFNode &nodes) { return std::min(index, nodes.size()); });
    checkWritten(ctx_.writeField(parent, info.x3dName, std::move(value)), *parent, info);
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
  checkWritten(ctx_.writeField(parent, info.x3dName, withoutChild(info, std::move(nodes), index)), *parent, info);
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

namespace {

struct RouteTargets {
  std::vector<FieldAddress> from, to;
};

// The body ROUTEs of an existing ROUTE; empty when there is none.
RouteTargets boundRoute(X3DExecutionContext &ctx, X3DNode &from, const std::string &fromField, X3DNode &to,
                        const std::string &toField) {
  const auto source = ctx.routeEndpoint(from, fromField, true);
  const auto sink = ctx.routeEndpoint(to, toField, false);
  const auto routed = [&](const FieldAddress &out, const FieldAddress &in) {
    // The graph keys endpoints as X3DExecutionContext::addRoute stored them.
    const auto stored = resolveFieldAlias(in.node, ctx.authorFields(), in.field);
    const FieldAddress target{in.node, resolveFieldAlias(in.node, stored)};
    const auto &sinks = ctx.graph().sinks({out.node, resolveFieldAlias(out.node, ctx.authorFields(), out.field)});
    return std::find(sinks.begin(), sinks.end(), target) != sinks.end();
  };
  if (source && sink)
    for (const auto &out : source->targets)
      for (const auto &in : sink->targets)
        if (routed(out, in)) return {source->targets, sink->targets};
  return {};
}

void unbindRoute(X3DExecutionContext &ctx, const RouteTargets &route) {
  for (const auto &out : route.from)
    for (const auto &in : route.to) ctx.removeRoute(out, in);
}

[[noreturn]] void refuseMissingRoute(const X3DNode &from, const std::string &fromField, const X3DNode &to,
                                     const std::string &toField) {
  refuse(Kind::NoRoute, "no ROUTE from " + describe(from) + "." + fromField + " to " + describe(to) + "." + toField);
}

} // namespace

void RuntimeSession::removeRoute(X3DNode *from, const std::string &fromField, X3DNode *to,
                                 const std::string &toField) {
  if (!from || !to) throw std::invalid_argument("removeRoute: null node");
  const auto route = boundRoute(ctx_, *from, fromField, *to, toField);
  if (route.from.empty()) refuseMissingRoute(*from, fromField, *to, toField);
  unbindRoute(ctx_, route);
}

// The edits so far, and how each one reads and changes the staged scene.
class RuntimeSession::Batch {
public:
  explicit Batch(RuntimeSession &session)
      : ctx_(session.ctx_), scene_(session.doc_.scene), stage_(ctx_, scene_) {}

  SceneStage &stage() { return stage_; }

  std::vector<NodeSlot> placements(const std::shared_ptr<X3DNode> &node) {
    std::vector<NodeSlot> slots;
    for (std::size_t i = 0; i < scene_.rootNodes.size(); ++i)
      if (scene_.rootNodes[i] == node) slots.push_back({nullptr, {}, i});
    std::vector<const X3DNode *> parents = ctx_.parentsOf(node.get());
    for (const auto *written : stage_.written()) parents.push_back(written);
    if (!ctx_.sceneNodes().contains(node.get()))
      parents.insert(parents.end(), stage_.placed().begin(), stage_.placed().end());
    std::unordered_set<const X3DNode *> seen;
    for (const auto *parent : parents)
      if (seen.insert(parent).second)
        if (const auto owner = owned(parent)) slotsIn(owner, node, slots);
    return slots;
  }

  NodeSlot place(const SceneEdit &edit) {
    const auto &child = edit.node;
    auto parent = edit.into;
    auto field = edit.field;
    if (!parent && edit.before) {
      auto slots = placements(edit.before);
      std::erase_if(slots, [&](const NodeSlot &slot) { return !field.empty() && slot.field != field; });
      if (slots.empty()) refuse(Kind::NoNode, "the " + describe(*edit.before) + " to insert before is not in the scene");
      const auto &first = slots.front();
      if (std::ranges::any_of(slots, [&](const NodeSlot &slot) {
            return slot.parent != first.parent || slot.field != first.field;
          }))
        refuse(Kind::Ambiguous, "the " + describe(*edit.before) + " to insert before stands in several places");
      parent = first.parent;
      field = first.field;
    }
    std::size_t index = 0;
    const auto at = [&](const MFNode &nodes) { return index = edit.before ? indexOf(nodes, edit.before) : nodes.size(); };
    if (!parent) {
      if (!field.empty()) refuse(Kind::UnknownField, "the root nodes are in no field '" + field + "'");
      refuseWrongRoot(*child);
      auto roots = scene_.rootNodes;
      roots.insert(roots.begin() + static_cast<std::ptrdiff_t>(at(roots)), child);
      if (!stage_.setRoots(std::move(roots)))
        refuse(Kind::Refused, "the scene refuses " + describe(*child) + " as a root node");
      return {nullptr, {}, index};
    }
    const auto info = writableNodeField(ctx_, *parent, field.empty() ? containerField(ctx_, *parent, *child) : field);
    const auto value = withChild(ctx_, *parent, info, child, at);
    checkWritten(stage_.write(parent.get(), info.x3dName, value), *parent, info);
    parents_.push_back(parent);
    return {parent, info.x3dName, index};
  }

  NodeSlot leave(const SceneEdit &edit) {
    auto slots = placements(edit.node);
    if (edit.from)
      std::erase_if(slots, [&](const NodeSlot &slot) {
        return slot.parent != edit.from->parent || (!edit.from->field.empty() && slot.field != edit.from->field) ||
               (edit.from->index && slot.index != *edit.from->index);
      });
    if (slots.empty())
      refuse(Kind::NoNode, "the " + describe(*edit.node) + " is not " + (edit.from ? "in that place" : "in the scene"));
    if (slots.size() > 1 && edit.kind != SceneEdit::Kind::RemoveAll)
      refuse(Kind::Ambiguous, "the " + describe(*edit.node) + " stands in several places; name one");
    // From the back, so the indexes before stay right.
    for (auto slot = slots.rbegin(); slot != slots.rend(); ++slot) {
      if (!slot->parent) {
        auto roots = scene_.rootNodes;
        roots.erase(roots.begin() + static_cast<std::ptrdiff_t>(slot->index));
        stage_.setRoots(std::move(roots));
        continue;
      }
      const auto info = writableNodeField(ctx_, *slot->parent, slot->field);
      checkWritten(stage_.write(slot->parent.get(), info.x3dName,
                                withoutChild(info, currentNodes(*slot->parent, info), slot->index)),
                   *slot->parent, info);
    }
    return slots.front();
  }

private:
  std::shared_ptr<X3DNode> owned(const X3DNode *node) {
    if (auto known = ctx_.sceneNodeRef(node)) return known;
    if (auto placed = stage_.placedRef(node)) return placed;
    const auto known = std::ranges::find(parents_, node, [](const auto &parent) { return parent.get(); });
    return known == parents_.end() ? nullptr : *known;
  }

  void slotsIn(const std::shared_ptr<X3DNode> &parent, const std::shared_ptr<X3DNode> &node,
               std::vector<NodeSlot> &slots) const {
    for (const auto &info : effectiveFields(*parent, ctx_.authorFields())) {
      if (!info.isNode() || info.access == AccessType::OutputOnly || isStaticChildren(*parent, info.x3dName)) continue;
      const auto nodes = currentNodes(*parent, info);
      for (std::size_t i = 0; i < nodes.size(); ++i)
        if (nodes[i] == node) slots.push_back({parent, info.x3dName, i});
    }
  }

  X3DExecutionContext &ctx_;
  Scene &scene_;
  SceneStage stage_;
  MFNode parents_; // that got a node, in the scene or not
};

std::vector<NodeSlot> RuntimeSession::placements(const std::shared_ptr<X3DNode> &node) {
  return Batch(*this).placements(node);
}

std::vector<NodeSlot> RuntimeSession::editScene(std::span<const SceneEdit> edits) {
  using Edit = SceneEdit::Kind;
  std::vector<NodeSlot> slots(edits.size());
  std::vector<RouteTargets> removals;
  std::size_t at = 0;
  const auto isRoute = [](const SceneEdit &edit) {
    return edit.kind == Edit::AddRoute || edit.kind == Edit::RemoveRoute;
  };
  try {
    // Read who holds what before a staged list can be mistaken for the scene's.
    if (std::ranges::any_of(edits, [](const SceneEdit &edit) { return edit.kind != Edit::Insert || edit.before; }))
      ctx_.parentsOf(nullptr);
    Batch batch(*this);
    for (at = 0; at < edits.size(); ++at) {
      const auto &edit = edits[at];
      if (!edit.node || (isRoute(edit) && !edit.to)) throw std::invalid_argument("editScene: null node");
      if (isRoute(edit)) continue;
      if (edit.kind != Edit::Insert) slots[at] = batch.leave(edit);
      if (edit.kind == Edit::Insert || edit.kind == Edit::Move) slots[at] = batch.place(edit);
    }
    for (at = 0; at < edits.size(); ++at) {
      const auto &edit = edits[at];
      if (edit.kind == Edit::AddRoute) {
        for (const auto &end : {edit.node, edit.to})
          if (!batch.stage().holds(end.get())) refuse(Kind::Refused, describe(*end) + " is not in the scene");
        checkRoute(ctx_, *edit.node, edit.field, *edit.to, edit.toField);
      } else if (edit.kind == Edit::RemoveRoute) {
        removals.push_back(boundRoute(ctx_, *edit.node, edit.field, *edit.to, edit.toField));
        if (removals.back().from.empty()) refuseMissingRoute(*edit.node, edit.field, *edit.to, edit.toField);
      }
    }
    batch.stage().commit();
  } catch (SceneEditError &error) {
    error.edit = at;
    throw;
  }
  syncProtoPeers(ctx_, doc_.scene);
  for (const auto &route : removals) unbindRoute(ctx_, route);
  for (const auto &edit : edits)
    if (edit.kind == Edit::AddRoute)
      bindRoute(ctx_, *edit.node, edit.field, *edit.to, edit.toField,
                [&](const X3DNode *node) { return ctx_.sceneNodeRef(node); });
  return slots;
}

} // namespace x3d::runtime
