#include "structure.hpp"

#include "AuthoredScene.hpp"
#include "FieldRead.hpp"
#include "FieldValueVisit.hpp"
#include "RecursionLimits.hpp"
#include "X3DEventGraph.hpp"

#include <algorithm>
#include <functional>
#include <new>
#include <stdexcept>
#include <utility>

namespace x3d::x3drc {

using core::FieldInfo;
using core::X3DFieldType;
using nodes::X3DNode;
using runtime::DynamicFieldStore;
using runtime::RuntimeSession;
using runtime::SceneEdit;
using runtime::SceneEditError;

namespace {

constexpr std::size_t kProblems = 50, kProblemBytes = 400;
constexpr std::size_t kMany = std::size_t{1} << 30;

std::string typeOf(const X3DNode &node) { return std::string(node.nodeTypeName()); }

/// Calls visit(child) for each node below `node`, stored lists included.
template <class Visit> void eachChild(const X3DNode &node, const DynamicFieldStore &fields, Visit &&visit) {
  runtime::forEachChildNode(node, [&](const FieldInfo &field, const NodeRef &child) {
    if (!runtime::reportsOnly(field)) visit(child);
  });
  if (fields.hasAuthorFields(node)) {
    std::vector<NodeRef> held;
    fields.forEachHeldNode(node, [&](const NodeRef &child) { held.push_back(child); });
    for (const auto &child : held)
      if (child) visit(child);
  }
}

/// How often the nodes of a subtree stand in it, each way down counted, and
/// how deep it is.
struct Extent {
  std::size_t placements = 0, height = 0;
};
using Extents = std::unordered_map<const X3DNode *, Extent>;

Extent extentOf(const X3DNode &node, const DynamicFieldStore &fields, Extents &known, std::size_t depth = 0) {
  if (depth >= kMaxNestingDepth) throw resourceLimit("nesting", "nodes are nested more than 1000 deep");
  if (const auto found = known.find(&node); found != known.end()) return found->second;
  Extent all{1, 0};
  eachChild(node, fields, [&](const NodeRef &child) {
    const auto below = extentOf(*child, fields, known, depth + 1);
    all.placements = std::min(kMany, all.placements + below.placements);
    all.height = std::max(all.height, below.height + 1);
  });
  return known[&node] = all;
}

std::size_t bytesOf(const X3DNode &node) {
  std::size_t bytes = 0;
  for (const auto &field : node.fields()) {
    if (!field.get || field.isNode()) continue;
    if (runtime::FieldValue(field.type).isMF() || field.type == X3DFieldType::SFString ||
        field.type == X3DFieldType::SFImage)
      bytes += runtime::boxedFieldDataBytes(field.get(node));
  }
  return bytes;
}

/// New text knows its own names only: how to reach the node of the scene that
/// `message` found no node of the text for.
std::string howToReach(RuntimeSession &rt, const std::string &message) {
  const bool use = message.find("names no earlier node") != std::string::npos ||
                   message.find("names no node in its scope") != std::string::npos;
  constexpr std::string_view kNoNode = "no node is DEF'd as '";
  const auto route = message.find(kNoNode);
  if (!use && route == std::string::npos) return {};
  const auto start = use ? message.find('\'') + 1 : route + kNoNode.size(), end = message.find('\'', start);
  if (end == std::string::npos || !rt.scene().resolve(message.substr(start, end - start))) return {};
  return use ? "; the text cannot USE a node of the scene: insert that one with node, in an edit of its own"
             : "; a ROUTE in the text joins nodes of the text: use an addRoute edit for one to the scene";
}

Fail badText(RuntimeSession &rt, std::vector<runtime::SceneTextProblem> problems) {
  Arr list;
  for (std::size_t i = 0; i < std::min(problems.size(), kProblems); ++i) {
    auto &[line, message, route] = problems[i];
    (void)route;
    // The function that reads the text, what a loader does about it, and the line once more.
    if (constexpr std::string_view reader = "createX3DFromString: "; message.starts_with(reader)) message.erase(0, reader.size());
    if (const auto at = message.find(" kept as opaque content"); at != std::string::npos) message.resize(at);
    for (const std::string &tail : {" (line " + std::to_string(line) + ")", std::string(" discarded"), std::string(" skipped"),
          std::string(" and was dropped")})
      if (message.ends_with(tail)) message.resize(message.size() - tail.size());
    const std::string hint = howToReach(rt, message);
    if (message.size() > kProblemBytes) message.replace(kProblemBytes, std::string::npos, "...");
    message += hint;
    Obj one;
    if (line > 0) one.num("line", line);
    list.raw(one.str("message", message).done());
  }
  auto fail = err(code::InvalidSceneText, "invalid_scene_text",
                  "the scene text has " + (problems.size() == 1 ? "a problem" : std::to_string(problems.size()) + " problems, the first") +
                      (problems[0].line > 0 ? " in line " + std::to_string(problems[0].line) : "") + ": " + problems[0].message)
                  .with("problems", list.done());
  if (problems.size() > kProblems) fail.with("more", "true");
  return fail;
}

/// What an editor's text may hold, after PROTO expansion.
void checkContent(const X3DNode &node, const Policy &policy, const std::string &base) {
  const auto where = [&] {
    return node.sourceLine() > 0 ? " (line " + std::to_string(node.sourceLine()) + ")" : std::string();
  };
  if (addsReach(node)) throw denied("a node of type " + typeOf(node) + " needs the admin role" + where());
  for (const auto &field : node.fields()) {
    if (!isUrlField(field.x3dName) || !field.get) continue;
    const auto value = field.get(node);
    core::MFString urls;
    if (const auto *many = std::any_cast<core::MFString>(&value)) urls = *many;
    else if (const auto *one = std::any_cast<core::SFString>(&value)) urls = {*one};
    std::erase(urls, "");
    if (!urls.empty() && !urlsAllowed(policy.urls, node, field.x3dName, urls, base))
      throw denied(typeOf(node) + "." + field.x3dName + " needs the admin role" +
                   (policy.urls.empty() ? "" : ", or a url that the policy allows") + where());
  }
}

/// An end that ROUTEs of new text reach.
struct Sink {
  NodeRef node;
  std::string field;
};

Fail refused(const SceneEditError &error, bool route) {
  using Kind = SceneEditError::Kind;
  const std::string what = error.what();
  switch (error.kind) {
  case Kind::UnknownField: return notFound(what);
  case Kind::NotNodeField: return err(code::TypeMismatch, "type_mismatch", what);
  case Kind::NotWritable: return accessError(what);
  case Kind::NoNode: return placementChanged("not_there", what);
  case Kind::Ambiguous: return placementChanged("several_places", what);
  case Kind::Occupied: return err(code::Occupied, "occupied", what);
  case Kind::Contains: return err(code::ContainmentCycle, "containment_cycle", what);
  case Kind::NotRouteable:
  case Kind::TypeMismatch:
  case Kind::NoRoute: return err(code::InvalidRoute, "invalid_route", what);
  case Kind::Refused:
  case Kind::TooManyRoots: break;
  }
  return route ? err(code::InvalidRoute, "invalid_route", what) : err(code::Refused, "refused", what);
}

} // namespace

// --- what clients have added -------------------------------------------------

void ClientContent::recount() {
  bytes_ = routes_ = 0;
  std::erase_if(made_, [](const auto &entry) { return entry.second.node.expired(); });
  for (auto &[node, made] : made_) {
    made.bytes = bytesOf(*node);
    bytes_ += made.bytes;
    routes_ += made.routes;
  }
  std::erase_if(wires_, [](const Wire &wire) { return wire.from.expired() || wire.to.expired(); });
  routes_ += wires_.size();
  if (atFirst_) placements_ = std::min(placements_, inScene() - *atFirst_);
  sweepAt_ = std::max(kMinSweep, 2 * (made_.size() + wires_.size()));
}

void ClientContent::sweep() {
  if (made_.size() + wires_.size() >= sweepAt_) recount();
}

std::int64_t ClientContent::inScene() const {
  Extents known;
  std::size_t all = 0;
  for (const auto &root : rt_.scene().rootNodes)
    if (root) all = std::min(kMany, all + extentOf(*root, rt_.context().authorFields(), known).placements);
  return static_cast<std::int64_t>(all);
}

void ClientContent::add(const NewNodes &made) {
  std::size_t bytes = 0;
  for (const auto &node : made.all) bytes += bytesOf(*node);
  const auto over = [&]() -> const char * {
    if (made_.size() + made.all.size() > limits_.maxClientNodes) return "maxClientNodes";
    if (bytes_ + bytes > limits_.maxClientBytes) return "maxClientBytes";
    if (routes_ + made.routes > limits_.maxClientRoutes) return "maxClientRoutes";
    return nullptr;
  };
  sweep();
  if (over()) recount();
  if (const auto *limit = over()) throw resourceLimit(limit, "clients have added all that this server takes; remove something first");
  for (const auto &node : made.all) {
    const auto size = bytesOf(*node);
    made_.insert_or_assign(node.get(), Made{node, size, 0});
    bytes_ += size;
  }
  if (!made.all.empty()) made_.at(made.all.front().get()).routes = made.routes;
  routes_ += made.routes;
}

void ClientContent::checkRoutes(std::size_t more) {
  if (routes_ + more > limits_.maxClientRoutes) recount();
  if (routes_ + more > limits_.maxClientRoutes)
    throw resourceLimit("maxClientRoutes", "clients have added all the ROUTEs that this server takes");
}

void ClientContent::addRoute(const NodeRef &from, const NodeRef &to) {
  sweep();
  wires_.push_back({from, to});
  ++routes_;
}

void ClientContent::write(const X3DNode *node, const runtime::FieldValue &value) {
  const auto known = made_.find(node);
  if (known == made_.end() || known->second.node.expired()) return;
  const auto bytes = runtime::boxedFieldDataBytes(value.toAny());
  if (bytes_ + bytes > limits_.maxClientBytes) recount();
  if (bytes_ + bytes > limits_.maxClientBytes)
    throw resourceLimit("maxClientBytes", "clients have added all the data that this server takes");
  bytes_ += bytes; // the value it replaces goes at the next recount
}

void ClientContent::checkPlacements(std::int64_t more) {
  if (!atFirst_) atFirst_ = inScene();
  const auto limit = static_cast<std::int64_t>(std::min(limits_.maxClientPlacements, kMany));
  if (more > 0 && placements_ + more > limit) recount();
  if (more > 0 && placements_ + more > limit)
    throw resourceLimit("maxClientPlacements", "the scene shows as many nodes added by clients as this server takes");
}

// --- new nodes ----------------------------------------------------------------

NewNodes createNodes(RuntimeSession &rt, const std::string &text, std::size_t nodes, Role role, const Policy &policy) {
  codec::ParseLimits limits;
  limits.maxNodes = nodes;
  limits.maxProtoInstances = nodes;
  limits.maxFieldElements = std::max<std::size_t>(text.size(), 1024);
  limits.maxClonedFieldBytes = 4u << 20;
  std::vector<runtime::SceneTextProblem> problems;
  runtime::X3DDocument document;
  const bool admin = role == Role::Admin;
  try {
    document = rt.readNodes(text, limits, static_cast<std::size_t>(-1), &problems, admin);
  } catch (const ParseResourceLimitError &e) {
    throw resourceLimit("maxEditNodes", std::string("the text is too much for one request: ") + e.what());
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const runtime::SceneTextFactory::NoNodes &) {
    throw badText(rt, {{0, "it makes no nodes; an insert with node instead of text puts a node of the scene in one more place", false}});
  } catch (const ParseError &e) {
    throw badText(rt, {{e.line(), e.what(), false}});
  } catch (const std::exception &e) {
    throw badText(rt, {{0, e.what(), false}});
  }
  if (!admin && !document.scene.externProtoDeclarations.empty()) throw denied("EXTERNPROTO needs the admin role");
  for (const auto &warning : document.protoWarnings)
    if (warning.kind == runtime::ProtoWarning::Kind::UnresolvedExtern) {
      if (!admin) throw denied("EXTERNPROTO needs the admin role");
      problems.push_back({warning.line, "EXTERNPROTO " + warning.instanceName + " could not be loaded: " + warning.detail, false});
    }
  if (!problems.empty()) throw badText(rt, std::move(problems));

  auto &scene = document.scene;
  NewNodes made;
  made.roots = scene.rootNodes;
  made.names.insert(scene.defs.begin(), scene.defs.end());
  std::erase_if(made.names, [](const auto &entry) { return !entry.second; });

  // Every node: the text's, those that PROTO bodies hold beside their first
  // one, and values given to instances whose body does not use them.
  std::unordered_set<const X3DNode *> seen;
  std::function<void(const NodeRef &, std::size_t)> look = [&](const NodeRef &node, std::size_t depth) {
    if (!node || !seen.insert(node.get()).second) return;
    if (depth >= kMaxNestingDepth) throw resourceLimit("nesting", "nodes are nested more than 1000 deep");
    if (!admin) checkContent(*node, policy, rt.baseUrl());
    made.all.push_back(node);
    if (made.all.size() > nodes) throw resourceLimit("maxEditNodes", "the text makes too many nodes for one request");
    eachChild(*node, *scene.authorFields, [&](const NodeRef &child) { look(child, depth + 1); });
  };
  for (const auto &root : made.roots) look(root, 0);
  for (const auto &peer : scene.protoPeerNodes) look(peer, 0);
  for (const auto &[node, instance] : scene.expandedSources)
    for (const auto &field : instance.fieldValues)
      for (const auto &value : field.nodeValue) look(value, 0);

  std::vector<Sink> sinks;
  scene.resolveRoutes();
  for (const auto &route : scene.routes)
    if (auto to = route.to.lock()) sinks.push_back({std::move(to), route.toField});
  for (const auto &route : scene.resolvedProtoRoutes)
    if (route.to) sinks.push_back({route.to, route.toField});

  rt.createNodes(std::move(document));
  for (const auto &sink : sinks) {
    const auto end = rt.context().routeEndpoint(*sink.node, sink.field, false);
    if (!end) continue;
    made.routes += end->targets.size();
    if (!admin)
      for (const auto &target : end->targets)
        if (reachesOutside(*target.node, target.field))
          throw denied("a ROUTE to " + typeOf(*target.node) + "." + target.field + " needs the admin role");
  }
  return made;
}

std::unordered_set<const X3DNode *> subtreeOf(const RuntimeSession &rt, const X3DNode &node) {
  std::unordered_set<const X3DNode *> all{&node};
  std::vector<const X3DNode *> open{&node};
  while (!open.empty()) {
    const auto *at = open.back();
    open.pop_back();
    eachChild(*at, rt.context().authorFields(), [&](const NodeRef &child) {
      if (all.insert(child.get()).second) open.push_back(child.get());
    });
  }
  return all;
}

// --- edits ----------------------------------------------------------------------

Fail placementChanged(const char *reason, std::string message) {
  return err(code::PlacementChanged, "placement_changed", std::move(message)).with("reason", quote(reason));
}

NodeRef EditPlan::find(const std::string &name, const std::string &def) const {
  const auto edit = named.find(name);
  if (edit == named.end()) return nullptr;
  const auto &made = edits[edit->second].made;
  if (def.empty()) return made.roots.front();
  const auto node = made.names.find(def);
  if (node == made.names.end()) throw notFound("the text of $" + name + " has no DEF " + def);
  return node->second;
}

void checkEditable(RuntimeSession &rt, const NodeRef &node) {
  auto authored = rt.authored();
  if (const auto *instance = authored.bodyOf(node.get())) {
    const auto *source = authored.instanceOf(*instance);
    throw err(code::Refused, "refused",
              "the " + typeOf(*node) + " belongs to the body of a PROTO instance" +
                  (source ? " of " + source->name : "") + "; only the interface of the instance can change it");
  }
  if (authored.mountOf(node.get()))
    throw err(code::Refused, "refused", "the " + typeOf(*node) + " belongs to the file that an Inline loads; it cannot be edited");
}

namespace {

/// An instance is changed through its interface, not through the fields of the
/// body node that stands for it.
void checkInterface(RuntimeSession &rt, X3DNode &node, const std::string &field, std::optional<bool> asSource) {
  const auto *instance = rt.authored().instanceOf(node);
  if (!instance) return;
  const bool known = asSource ? rt.context().protoInterfaceField(&node, field, *asSource).has_value()
                              : rt.context().protoFieldInfo(node, field).has_value();
  if (!known) throw notFound("PROTO " + instance->name + " has no interface field " + field);
}

void checkSlot(RuntimeSession &rt, const runtime::NodeSlot &slot, Role role) {
  if (!slot.parent) return;
  checkInterface(rt, *slot.parent, slot.field, std::nullopt);
  if (role == Role::Admin) return;
  const auto check = [](const X3DNode &node) {
    if (holdsPrivateNodes(node)) throw denied("changing the nodes of a " + typeOf(node) + " needs the admin role");
  };
  if (const auto iface = rt.context().protoInterfaceField(slot.parent.get(), slot.field, false))
    for (const auto &target : iface->targets) check(*target.node);
  else check(*slot.parent);
}

} // namespace

void checkRouteEdits(RuntimeSession &rt, const EditPlan &plan, Role role) {
  RouteWalk walk;
  for (std::size_t i = 0; i < plan.steps.size(); ++i) {
    const auto &step = plan.steps[i];
    const bool add = step.kind == SceneEdit::Kind::AddRoute;
    if (!add && step.kind != SceneEdit::Kind::RemoveRoute) continue;
    try {
      checkInterface(rt, *step.node, step.field, true);
      checkInterface(rt, *step.to, step.toField, false);
      if (role == Role::Admin) continue;
      const auto end = rt.context().routeEndpoint(*step.to, step.toField, false);
      if (!end) continue; // editScene says so
      for (const auto &target : end->targets) {
        auto hit = reachesOutside(*target.node, target.field)
                       ? std::optional(typeOf(*target.node) + "." + target.field)
                       : std::nullopt;
        if (!hit && add && !holdsCode(*target.node)) hit = leadsOutside(rt.context(), target.node, target.field, walk);
        if (hit) throw denied("a ROUTE that leads to " + *hit + " needs the admin role");
      }
    } catch (Fail &fail) {
      throw fail.with("list", quote("edits")).with("op", number(plan.editOf[i]));
    }
  }
}

std::int64_t runEdits(RuntimeSession &rt, const EditPlan &plan, Role role, const Limits &limits, ClientContent &content,
                      bool commit, std::vector<runtime::NodeSlot> *slots) {
  if (const auto routes = std::ranges::count(plan.steps, SceneEdit::Kind::AddRoute, &SceneEdit::kind))
    content.checkRoutes(static_cast<std::size_t>(routes));
  const auto &fields = rt.context().authorFields();
  std::int64_t added = 0;
  std::size_t left = 0, leftDepth = 0; // by the first half of a move
  const auto check = [&](const runtime::SceneEditStep &step) {
    try {
      checkSlot(rt, step.slot, role);
      const auto kind = plan.steps[step.edit].kind;
      if (kind == SceneEdit::Kind::Move && !step.placed) {
        left = step.copies;
        leftDepth = step.depth;
        return;
      }
      auto change = static_cast<std::int64_t>(step.copies);
      std::size_t depth = step.depth;
      if (kind == SceneEdit::Kind::Move) {
        change -= static_cast<std::int64_t>(left);
        if (depth <= leftDepth) depth = 0;
      }
      if (!step.placed) change = -change;
      if (!change && !depth) return; // moved to where it counts the same
      Extents known;
      const auto extent = extentOf(*step.node, fields, known);
      if (step.placed && depth + extent.height >= kMaxNestingDepth)
        throw resourceLimit("nesting", "nodes would be nested more than 1000 deep");
      const auto most = static_cast<std::int64_t>(kMany);
      const auto each = static_cast<std::int64_t>(extent.placements);
      added += change > most / each ? most : change < -most / each ? -most : change * each;
      if (added > static_cast<std::int64_t>(limits.maxEditPlacements))
        throw resourceLimit("maxEditPlacements", "the request adds " + std::string(each >= most ? "too many" : std::to_string(added)) +
                                                     " placements of nodes; shared nodes count at each place");
      content.checkPlacements(added);
    } catch (Fail &fail) {
      throw fail.with("list", quote("edits")).with("op", number(plan.editOf[step.edit]));
    }
  };
  try {
    if (commit) {
      auto done = rt.editScene(plan.steps, check);
      if (slots) *slots = std::move(done);
    } else {
      rt.checkEdits(plan.steps, check);
    }
  } catch (const SceneEditError &error) {
    const auto &step = plan.steps[error.edit];
    const bool route = step.kind == SceneEdit::Kind::AddRoute || step.kind == SceneEdit::Kind::RemoveRoute;
    auto fail = refused(error, route).with("list", quote("edits")).with("op", number(plan.editOf[error.edit]));
    if (!route && !step.field.empty()) fail.with("field", quote(step.field));
    throw fail;
  }
  return added;
}

} // namespace x3d::x3drc
