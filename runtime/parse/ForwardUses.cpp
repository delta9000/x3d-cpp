#include "ForwardUses.hpp"

#include "../ResourceBudget.hpp"
#include "FieldValueIO.hpp"
#include "NodeBuilder.hpp"
#include "OpenNodeScope.hpp"
#include "X3DDocument.hpp"
#include "X3DVersionFit.hpp"

#include <algorithm>
#include <stdexcept>
#include <typeinfo>

namespace x3d::codec::build {
namespace {

/// The strongly connected component of each vertex (Tarjan, without recursion:
/// the depth of the graph is the author's).
std::vector<std::size_t> components(const std::vector<std::vector<std::size_t>> &edges) {
  constexpr auto unseen = static_cast<std::size_t>(-1);
  const std::size_t count = edges.size();
  std::vector<std::size_t> order(count, unseen), low(count), component(count, unseen), open;
  std::vector<std::pair<std::size_t, std::size_t>> path; // vertex, next edge
  std::size_t seen = 0, found = 0;
  for (std::size_t root = 0; root < count; ++root) {
    if (order[root] != unseen) continue;
    path.emplace_back(root, 0);
    while (!path.empty()) {
      const auto [vertex, next] = path.back();
      if (next == 0) {
        order[vertex] = low[vertex] = seen++;
        open.push_back(vertex);
      }
      if (next < edges[vertex].size()) {
        ++path.back().second;
        const auto target = edges[vertex][next];
        if (order[target] == unseen) path.emplace_back(target, 0);
        else if (component[target] == unseen) low[vertex] = std::min(low[vertex], order[target]);
        continue;
      }
      path.pop_back();
      if (!path.empty()) low[path.back().first] = std::min(low[path.back().first], low[vertex]);
      if (low[vertex] != order[vertex]) continue;
      for (std::size_t member = unseen; member != vertex;) {
        member = open.back();
        open.pop_back();
        component[member] = found;
      }
      ++found;
    }
  }
  return component;
}

} // namespace

ForwardUses::Work ForwardUses::workSoFar() {
  const auto *meter = parse_meter::active();
  return {meter ? meter->counts.nodes : 0, valueDiagnosticCount()};
}

void ForwardUses::rewind(const Work &work) {
  if (auto *meter = parse_meter::active()) meter->counts.nodes = work.nodes;
  truncateValueDiagnostics(work.valueDiagnostics);
}

void ForwardUses::begin() {
  *this = {};
  noting_ = true;
}

void ForwardUses::setDocument(const runtime::X3DDocument &document) {
  const auto version = runtime::parseX3DVersion(document.version);
  anyOrder_ = document.versionDeclared && version && !(*version < X3DVersion{4, 1});
  noting_ = noting_ && anyOrder_;
}

std::size_t ForwardUses::declare(const std::string &name, std::size_t offset) {
  declarations_.push_back({name, scope_, offset, inside_, depth_, depth_, kNone, Kind::Node, {}, {}});
  return declarations_.size() - 1;
}

ForwardUses::Body::Body(ForwardUses &owner, const std::string &name, std::size_t offset)
    : owner_(owner), outer_(owner.inside_), depth_(owner.depth_) {
  if (!owner.noting_) return;
  if (name.empty()) {
    if (const auto depth = ++owner.depth_; outer_ != kNone)
      owner.declarations_[outer_].deepest = std::max(owner.declarations_[outer_].deepest, depth);
    return;
  }
  const bool open = !owner.declarations_.empty() && owner.declarations_.back().offset == offset;
  owner.inside_ = open ? owner.declarations_.size() - 1 : owner.declare(name, offset);
  if (!open) owner.instances_[offset] = owner.inside_;
  ++owner.depth_;
}

void ForwardUses::define(const std::string &name, std::size_t offset, const nodes::X3DNode &node) {
  if (!noting_ || name.empty()) return;
  const auto instance = instances_.find(offset);
  auto &declaration = declarations_[instance == instances_.end() ? declare(name, offset) : instance->second];
  declaration.definedAt = uses_.size();
  declaration.type = node.nodeTypeName();
  if (const auto *unknown = dynamic_cast<const runtime::UnknownNode *>(&node)) {
    declaration.kind = Kind::Unknown;
    declaration.containerField = unknown->containerField;
  } else if (const auto *made = dynamic_cast<const runtime::ProtoInstanceTemplate *>(&node)) {
    declaration.kind = Kind::Instance;
    declaration.type = made->instance.name;
    declaration.containerField = made->instance.containerField;
  }
}

std::shared_ptr<nodes::X3DNode> ForwardUses::makeEmpty(const Declaration &declaration) const {
  switch (declaration.kind) {
  case Kind::Unknown: {
    auto node = std::make_shared<runtime::UnknownNode>(declaration.type);
    node->containerField = declaration.containerField;
    return node;
  }
  case Kind::Instance: {
    runtime::ProtoInstance instance;
    instance.name = declaration.type;
    instance.containerField = declaration.containerField;
    return std::make_shared<runtime::ProtoInstanceTemplate>(std::move(instance));
  }
  case Kind::Node: break;
  }
  return beginNode(declaration.type);
}

std::shared_ptr<nodes::X3DNode> ForwardUses::take(std::size_t offset, bool unknown) {
  const auto made = made_.find(offset);
  if (made == made_.end()) return nullptr;
  const auto &node = *made->second;
  if ((typeid(node) == typeid(runtime::UnknownNode)) != unknown) return nullptr;
  auto taken = std::move(made->second);
  made_.erase(made);
  return taken;
}

std::shared_ptr<runtime::ProtoInstanceTemplate>
ForwardUses::makeInstance(runtime::ProtoInstance instance, std::size_t offset) {
  auto node = std::dynamic_pointer_cast<runtime::ProtoInstanceTemplate>(take(offset));
  if (node) {
    node->setDEF(instance.DEF);
    node->setSourceLine(instance.sourceLine);
    node->instance = std::move(instance);
  } else {
    node = std::make_shared<runtime::ProtoInstanceTemplate>(std::move(instance));
  }
  define(node->getDEF(), offset, *node);
  return node;
}

std::shared_ptr<nodes::X3DNode> ForwardUses::resolve(const runtime::Scene &scene, const std::string &name,
                                                     std::size_t offset, std::string_view nodeType,
                                                     std::vector<runtime::ReaderWarning> &warnings) {
  if (const auto planned = planned_.find(offset); planned != planned_.end()) {
    if (planned->second == kNone) {
      warnings.push_back({runtime::ReaderWarning::Kind::CyclicUse,
                          "USE '" + name + "' names a node that contains this place and was dropped "
                          "(a node cannot contain itself)"});
      return nullptr;
    }
    const auto &declaration = declarations_[planned->second];
    auto &node = made_[declaration.offset];
    if (!node) node = makeEmpty(declaration);
    return node;
  }
  auto node = scene.resolve(name);
  if (noting_ && !isOpenNode(node.get())) {
    uses_.push_back({name, scope_, offset, inside_, depth_, node != nullptr});
    unresolved_ = unresolved_ || !node;
  }
  if (!node) noteUnresolvedUse(warnings, nodeType, name, anyOrder_);
  return node;
}

// Every walk of a scene recurses into a node where it first meets it. A USE of an
// earlier node is met again and goes no deeper, but a chain of forward USEs nests
// as if each node were written at its USE, so the limit on nesting holds for it.
// `below` has, for each declaration, those it holds and how much deeper they are.
void ForwardUses::checkDepth(const Edges &below) const {
  std::vector<std::size_t> depth, above(declarations_.size()), ready;
  for (const auto &declaration : declarations_) depth.push_back(declaration.depth);
  for (const auto &edges : below)
    for (const auto &[target, levels] : edges) ++above[target];
  for (std::size_t i = 0; i < above.size(); ++i)
    if (above[i] == 0) ready.push_back(i);
  while (!ready.empty()) {
    const auto from = ready.back();
    ready.pop_back();
    if (depth[from] + declarations_[from].deepest - declarations_[from].depth > kMaxNestingDepth)
      throw std::runtime_error("USEs before their DEFs nest too deeply (limit " +
                               std::to_string(kMaxNestingDepth) + ")");
    for (const auto &[target, levels] : below[from]) {
      depth[target] = std::max(depth[target], depth[from] + levels);
      if (--above[target] == 0) ready.push_back(target);
    }
  }
}

bool ForwardUses::plan() {
  const bool needed = noting_ && unresolved_;
  noting_ = false;
  if (!needed) return false;

  // The declarations of each name, in the order the names were defined.
  std::unordered_map<std::string, std::vector<std::size_t>> named;
  const auto key = [](std::size_t scope, const std::string &name) { return std::to_string(scope) + ' ' + name; };
  for (std::size_t i = 0; i < declarations_.size(); ++i)
    if (const auto &d = declarations_[i]; d.definedAt != kNone) named[key(d.scope, d.name)].push_back(i);
  const auto definedBefore = [&](std::size_t declaration, std::size_t use) {
    return declarations_[declaration].definedAt <= use;
  };
  for (auto &[name, list] : named)
    std::ranges::stable_sort(list, {}, [&](std::size_t i) { return declarations_[i].definedAt; });

  // What contains what: a declaration written inside another, and a USE.
  std::vector<std::vector<std::size_t>> contains(declarations_.size());
  for (std::size_t i = 0; i < declarations_.size(); ++i)
    if (declarations_[i].inside != kNone) contains[declarations_[i].inside].push_back(i);
  std::vector<std::pair<std::size_t, std::size_t>> forward; // use, declaration
  for (std::size_t i = 0; i < uses_.size(); ++i) {
    const auto &use = uses_[i];
    const auto list = named.find(key(use.scope, use.name));
    if (list == named.end()) continue;
    const auto later = std::ranges::partition_point(list->second, [&](std::size_t d) { return definedBefore(d, i); });
    if (later == (use.resolved ? list->second.begin() : list->second.end())) continue;
    const auto target = use.resolved ? *std::prev(later) : *later;
    if (use.inside != kNone) contains[use.inside].push_back(target);
    if (!use.resolved) forward.emplace_back(i, target);
  }
  if (forward.empty()) return false;

  // A USE of an earlier node never closes a cycle (an enclosing node is not
  // noted), so every cycle goes through a forward USE. Dropping those that stay
  // within one component leaves none.
  const auto component = components(contains);
  Edges below(declarations_.size());
  for (std::size_t i = 0; i < declarations_.size(); ++i)
    if (const auto &d = declarations_[i]; d.inside != kNone)
      below[d.inside].emplace_back(i, d.depth - declarations_[d.inside].depth);
  for (const auto &[use, target] : forward) {
    const auto inside = uses_[use].inside;
    const bool cycle = inside != kNone && component[inside] == component[target];
    planned_[uses_[use].offset] = cycle ? kNone : target;
    if (inside != kNone && !cycle)
      below[inside].emplace_back(target, uses_[use].depth - declarations_[inside].depth);
  }
  checkDepth(below);
  uses_.clear();
  instances_.clear();
  inside_ = kNone;
  scope_ = scopes_ = 0;
  return true;
}

} // namespace x3d::codec::build
