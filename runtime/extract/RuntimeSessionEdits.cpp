// RuntimeSessionEdits.cpp — live scene edits on a running session (ADR-0126):
// node creation from text, slot insert and remove, ROUTE add and remove, and
// several edits as one.

#include "RuntimeSession.hpp"
#include "AuthoredScene.hpp"
#include "FieldRead.hpp"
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
#include <string_view>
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

std::string containerField(const X3DExecutionContext &ctx, const X3DNode &parent, const X3DNode &child) {
  std::string field = child.defaultContainerField();
  if (field == "value" && !findEffectiveField(parent, ctx.authorFields(), field)) field = "metadata";
  return field;
}

// The node that a node of a type without a place of its own belongs in.
std::string usualParent(const std::string &field) {
  static constexpr std::string_view kAppearance[] = {"material", "backMaterial", "texture", "textureTransform",
                                                     "lineProperties", "pointProperties", "fillProperties", "shaders"};
  if (std::ranges::find(kAppearance, field) != std::end(kAppearance)) return "; it belongs in an Appearance";
  if (field == "appearance" || field == "geometry") return "; it belongs in a Shape";
  if (field == "coord" || field == "color" || field == "normal" || field == "texCoord")
    return "; it belongs in a geometry node";
  return field == "fontStyle" ? "; it belongs in a Text" : "";
}

// The field of `parent` that a node of `child`'s type goes into when the edit names none.
std::string usualField(const X3DExecutionContext &ctx, const X3DNode &parent, const X3DNode &child) {
  auto field = containerField(ctx, parent, child);
  if (!ctx.protoFieldInfo(parent, field) && !findEffectiveField(parent, ctx.authorFields(), field))
    refuse(Kind::UnknownField, "a node of type " + describe(child) + " goes into a field '" + field + "', and " +
                                   describe(parent) + " has none" + usualParent(field));
  return field;
}

MFNode currentNodes(const X3DNode &parent, const FieldInfo &info) {
  if (info.type == X3DFieldType::MFNode) {
    const FieldRef<MFNode> list(parent, info);
    return list ? *list : MFNode{};
  }
  const FieldRef<SFNode> one(parent, info);
  return one && *one ? MFNode{*one} : MFNode{};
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

void refuseChild(const X3DExecutionContext &ctx, X3DNode &parent, const FieldInfo &info,
                 const std::shared_ptr<X3DNode> &child) {
  if (ctx.wouldContain(parent, std::any(child)))
    refuse(Kind::Contains, "a node cannot go inside itself: the " + describe(*child) + " holds the " + describe(parent) +
                               " it would go into");
  refuseWrongType(ctx, parent, info.x3dName, *child);
}

// The value of `parent`.`info` with `child` in front of `at` (nodes, position).
template <class At>
std::any withChild(const X3DExecutionContext &ctx, X3DNode &parent, const FieldInfo &info,
                   const std::shared_ptr<X3DNode> &child, At &&at) {
  refuseChild(ctx, parent, info, child);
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
  return createNodes(readNodes(text, limits, maxRoots, problems));
}

X3DDocument RuntimeSession::readNodes(const std::string &text, const codec::ParseLimits &limits, std::size_t maxRoots,
                                      std::vector<SceneTextProblem> *problems, bool loadProtos) const {
  if (problems) problems->clear();
  const Scene &scene = doc_.scene;
  SceneTextFactory::References references{nullptr, createdText_.baseUrl};
  if (loadProtos) references.protos = createdText_.protos;
  X3DDocument made = codec::parseSceneText(
      text, limits, ModelCapabilities{scene.sourceProfile, scene.sourceVersion, scene.sourceComponents}, references);
  std::erase(made.scene.rootNodes, nullptr);
  if (made.scene.rootNodes.size() > maxRoots)
    refuse(Kind::TooManyRoots, "the text has " + std::to_string(made.scene.rootNodes.size()) + " root nodes, more than " +
                                   std::to_string(maxRoots));
  if (problems) {
    *problems = codec::sceneTextProblems(made);
    std::ranges::move(routeDiagnostics(made.scene), std::back_inserter(*problems));
  }
  return made;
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
    const auto info = writableNodeField(ctx_, *parent, field.empty() ? usualField(ctx_, *parent, *child) : field);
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
  explicit Batch(RuntimeSession &session, const SceneEditCheck *check = nullptr)
      : ctx_(session.ctx_), scene_(session.doc_.scene), stage_(ctx_, scene_), check_(check) {}

  SceneStage &stage() { return stage_; }

  // As the author sees them: a slot of a PROTO body is the interface field that
  // stands for it, once however many body fields that one feeds.
  std::vector<NodeSlot> placements(const std::shared_ptr<X3DNode> &node) {
    std::vector<NodeSlot> shown;
    AuthoredScene authored(ctx_, scene_);
    for (auto &slot : storedPlacements(node)) {
      if (slot.parent) {
        const auto fields = ctx_.interfaceFieldsOf({slot.parent.get(), slot.field});
        // An interface field can feed that of an instance inside the body.
        for (const auto &field : fields)
          if (auto owner = owned(field.node); owner && !authored.bodyOf(field.node)) {
            slot.parent = std::move(owner);
            slot.field = field.field;
            break;
          }
      }
      if (std::ranges::none_of(shown, [&](const NodeSlot &known) {
            return known.parent == slot.parent && known.field == slot.field && known.index == slot.index;
          }))
        shown.push_back(std::move(slot));
    }
    return shown;
  }

  std::vector<NodeSlot> storedPlacements(const std::shared_ptr<X3DNode> &node) {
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

  // Makes the inserts from edits[at] on that go to one list with one write, since
  // every write reads the whole list. Returns how many, or 0 when they are few or
  // the first of them has to be looked at alone. `at` ends on the last one.
  std::size_t placeTogether(std::span<const SceneEdit> edits, std::size_t &at, std::vector<NodeSlot> &slots) {
    const auto &first = edits[at];
    std::size_t count = 1;
    for (; at + count < edits.size(); ++count) {
      const auto &next = edits[at + count];
      if (next.kind != first.kind || !next.node || next.into != first.into || next.field != first.field ||
          next.before != first.before)
        break;
    }
    if (count < 2) return 0;
    auto [parent, field] = placeOf(first);
    if (!parent) return 0;
    if (field.empty()) {
      field = usualField(ctx_, *parent, *first.node);
      std::size_t same = 1;
      while (same < count && containerField(ctx_, *parent, *edits[at + same].node) == field) ++same;
      count = same;
    }
    const auto info = writableNodeField(ctx_, *parent, field);
    if (info.type != X3DFieldType::MFNode) return 0;
    for (; count > 1; count /= 2) {
      const auto some = edits.subspan(at, count);
      std::size_t index = 0;
      try {
        for (const auto &edit : some) refuseChild(ctx_, *parent, info, edit.node);
        auto nodes = currentNodes(*parent, info);
        index = first.before ? indexOf(nodes, first.before) : nodes.size();
        MFNode added;
        for (const auto &edit : some) added.push_back(edit.node);
        nodes.insert(nodes.begin() + static_cast<std::ptrdiff_t>(index), added.begin(), added.end());
        if (stage_.write(parent.get(), info.x3dName, std::any(std::move(nodes))) != FieldWriteResult::Ok) continue;
      } catch (const SceneEditError &) {
        continue;
      }
      parents_.push_back(parent);
      const auto standing = standingOf({parent, info.x3dName, index});
      for (std::size_t i = 0; i < count; ++i) {
        if (i) ++at;
        slots[at] = tell(edits[at], at, {parent, info.x3dName, index + i}, true, standing);
      }
      return count;
    }
    return 0;
  }

  // The parent and field that an edit names, or that its `before` stands in.
  std::pair<std::shared_ptr<X3DNode>, std::string> placeOf(const SceneEdit &edit) {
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
        refuse(Kind::Ambiguous, "the " + describe(*edit.before) + " to insert before stands in several places; name the parent with into");
      parent = first.parent;
      field = first.field;
    }
    return {std::move(parent), std::move(field)};
  }

  NodeSlot place(const SceneEdit &edit, std::size_t number) {
    const auto &child = edit.node;
    const auto [parent, field] = placeOf(edit);
    std::size_t index = 0;
    const auto at = [&](const MFNode &nodes) { return index = edit.before ? indexOf(nodes, edit.before) : nodes.size(); };
    if (!parent) {
      if (!field.empty()) refuse(Kind::UnknownField, "the root nodes are in no field '" + field + "'");
      refuseWrongRoot(*child);
      if (!stage_.insertRoot(at(scene_.rootNodes), child))
        refuse(Kind::Refused, "the scene refuses " + describe(*child) + " as a root node");
      return tell(edit, number, {nullptr, {}, index}, true);
    }
    const auto info = writableNodeField(ctx_, *parent, field.empty() ? usualField(ctx_, *parent, *child) : field);
    const auto value = withChild(ctx_, *parent, info, child, at);
    checkWritten(stage_.write(parent.get(), info.x3dName, value), *parent, info);
    parents_.push_back(parent);
    return tell(edit, number, {parent, info.x3dName, index}, true);
  }

  NodeSlot leave(const SceneEdit &edit, std::size_t number) {
    auto slots = placements(edit.node);
    if (edit.from)
      std::erase_if(slots, [&](const NodeSlot &slot) {
        return slot.parent != edit.from->parent || (!edit.from->field.empty() && slot.field != edit.from->field) ||
               (edit.from->index && slot.index != *edit.from->index);
      });
    if (slots.empty())
      refuse(Kind::NoNode, "the " + describe(*edit.node) + " is not " + (edit.from ? "in that place" : "in the scene"));
    if (slots.size() > 1 && edit.kind != SceneEdit::Kind::RemoveAll)
      refuse(Kind::Ambiguous, "the " + describe(*edit.node) + " stands in several places; say which one with from");
    // From the back, so the indexes before stay right.
    for (auto slot = slots.rbegin(); slot != slots.rend(); ++slot) {
      if (!slot->parent) {
        stage_.removeRoot(slot->index);
        tell(edit, number, *slot, false);
        continue;
      }
      const auto info = writableNodeField(ctx_, *slot->parent, slot->field);
      checkWritten(stage_.write(slot->parent.get(), info.x3dName,
                                withoutChild(info, currentNodes(*slot->parent, info), slot->index)),
                   *slot->parent, info);
      tell(edit, number, *slot, false);
    }
    return slots.front();
  }

private:
  struct Standing {
    std::size_t copies = 0, depth = 0;
  };

  NodeSlot tell(const SceneEdit &edit, std::size_t number, NodeSlot slot, bool placed) {
    const auto standing = standingOf(slot);
    return tell(edit, number, std::move(slot), placed, standing);
  }

  NodeSlot tell(const SceneEdit &edit, std::size_t number, NodeSlot slot, bool placed, const Standing &parent) {
    if (check_ && *check_) (*check_)({number, edit.node, slot, placed, parent.copies, parent.depth});
    return slot;
  }

  // How the parent of a slot stands in the scene. Only `check_` asks.
  Standing standingOf(const NodeSlot &slot) {
    Standing parent{1, 0};
    if (!check_ || !*check_) return parent;
    if (slot.parent) {
      parent = {};
      std::unordered_map<const X3DNode *, Standing> known;
      const auto iface = ctx_.protoInterfaceField(slot.parent.get(), slot.field, false);
      if (iface) {
        for (const auto &target : iface->targets)
          if (const auto body = owned(target.node)) join(parent, standing(body, known));
      } else {
        parent = standing(slot.parent, known);
      }
    }
    return parent;
  }

  static void join(Standing &all, const Standing &one) {
    constexpr std::size_t kMany = std::size_t{1} << 30;
    all.copies = std::min(kMany, all.copies + one.copies);
    all.depth = std::max(all.depth, one.depth);
  }

  Standing standing(const std::shared_ptr<X3DNode> &node, std::unordered_map<const X3DNode *, Standing> &known) {
    if (const auto found = known.find(node.get()); found != known.end()) return found->second;
    Standing all;
    for (const auto &slot : storedPlacements(node)) {
      auto above = slot.parent ? standing(slot.parent, known) : Standing{1, 0};
      if (above.copies) join(all, {above.copies, above.depth + 1});
    }
    return known[node.get()] = all;
  }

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
      if (info.type == X3DFieldType::SFNode) {
        if (const FieldRef<SFNode> one(*parent, info); one && *one == node) slots.push_back({parent, info.x3dName, 0});
        continue;
      }
      const FieldRef<MFNode> nodes(*parent, info);
      for (std::size_t i = 0; nodes && i < nodes->size(); ++i)
        if ((*nodes)[i] == node) slots.push_back({parent, info.x3dName, i});
    }
  }

  X3DExecutionContext &ctx_;
  Scene &scene_;
  SceneStage stage_;
  const SceneEditCheck *check_;
  MFNode parents_; // that got a node, in the scene or not
};

std::vector<NodeSlot> RuntimeSession::placements(const std::shared_ptr<X3DNode> &node) {
  return Batch(*this).placements(node);
}

std::vector<NodeSlot> RuntimeSession::editScene(std::span<const SceneEdit> edits, const SceneEditCheck &check) {
  return applyEdits(edits, check, true);
}

void RuntimeSession::checkEdits(std::span<const SceneEdit> edits, const SceneEditCheck &check) {
  applyEdits(edits, check, false);
}

std::vector<NodeSlot> RuntimeSession::applyEdits(std::span<const SceneEdit> edits, const SceneEditCheck &check,
                                                 bool commit) {
  using Edit = SceneEdit::Kind;
  budget_.check("RuntimeSession::editScene");
  std::vector<NodeSlot> slots(edits.size());
  std::vector<RouteTargets> removals;
  std::size_t at = 0;
  const auto isRoute = [](const SceneEdit &edit) {
    return edit.kind == Edit::AddRoute || edit.kind == Edit::RemoveRoute;
  };
  try {
    // Read who holds what before a staged list can be mistaken for the scene's.
    if (check || std::ranges::any_of(edits, [](const SceneEdit &edit) { return edit.kind != Edit::Insert || edit.before; }))
      ctx_.parentsOf(nullptr);
    Batch batch(*this, &check);
    for (at = 0; at < edits.size(); ++at) {
      const auto &edit = edits[at];
      if (!edit.node || (isRoute(edit) && !edit.to)) throw std::invalid_argument("editScene: null node");
      if (isRoute(edit)) continue;
      if (edit.kind == Edit::Insert && batch.placeTogether(edits, at, slots)) continue;
      if (edit.kind != Edit::Insert) slots[at] = batch.leave(edit, at);
      if (edit.kind == Edit::Insert || edit.kind == Edit::Move) slots[at] = batch.place(edit, at);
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
    if (!commit) return slots;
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
