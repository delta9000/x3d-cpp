#include "SceneBuilder.hpp"

#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "codecs/FieldValueIO.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <stdexcept>
#include <vector>

namespace x3d::authoring {

using x3d::nodes::X3DNode;

namespace detail {

using x3d::core::AccessType;
using x3d::runtime::findField;

namespace {

[[noreturn]] void fail(const std::string &what) {
  throw std::invalid_argument("SceneBuilder: " + what);
}

std::string describe(const X3DNode &node) {
  const std::string def = node.getDEF();
  return def.empty() ? node.nodeTypeName()
                     : node.nodeTypeName() + " '" + def + "'";
}

const FieldInfo &valueField(const X3DNode &node, const std::string &field) {
  const auto *f = findField(node, field);
  if (!f)
    fail("set: " + describe(node) + " has no field '" + field + "'");
  if (f->isNode())
    fail("set: " + describe(node) + "." + field + " holds nodes; use add()");
  return *f;
}

} // namespace

// A ROUTE may name an inputOutput field `f` as `set_f` or `f_changed`.
const FieldInfo *findRouteField(const X3DNode &node, const std::string &name) {
  if (const FieldInfo *f = findField(node, name)) return f;
  const FieldInfo *f = nullptr;
  if (name.rfind("set_", 0) == 0)
    f = findField(node, name.substr(4));
  else if (name.size() > 8 &&
           name.compare(name.size() - 8, 8, "_changed") == 0)
    f = findField(node, name.substr(0, name.size() - 8));
  return f && f->access == AccessType::InputOutput ? f : nullptr;
}

void setText(X3DNode &node, const std::string &field, const std::string &text) {
  const auto &f = valueField(node, field);
  if (f.isEnum()) {
    if (!f.setEnumString || !f.getEnumString)
      fail("set: " + describe(node) + "." + field + " is not writable");
    // The setter takes bare tokens; X3D text may quote them.
    f.setEnumString(node, x3d::codec::stripEnumQuotes(text));
    // setEnumString ignores a token it does not know; catch that by reading
    // the value back. An MFEnum is a list of tokens, each quoted or bare.
    std::vector<std::string> want;
    for (const std::string &token : x3d::codec::tokenize(text))
      want.push_back(
          x3d::core::canonicalEnumTokens(x3d::codec::stripEnumQuotes(token)));
    if (x3d::codec::tokenize(f.getEnumString(node)) != want)
      fail("set: '" + text + "' is not a value of " + describe(node) + "." + field);
    return;
  }
  if (!f.isWritable())
    fail("set: " + describe(node) + "." + field + " is not writable");
  if (auto problem = x3d::codec::checkValueSyntax(f.type, text))
    fail("set: " + describe(node) + "." + field + ": " + *problem);
  std::any value = x3d::codec::parseValue(f.type, text);
  if (!value.has_value())
    fail("set: " + describe(node) + "." + field + " cannot be set from text");
  f.set(node, value);
}

const FieldInfo &writableField(const X3DNode &node, const std::string &field) {
  const auto &f = valueField(node, field);
  if (!f.isWritable())
    fail("set: " + describe(node) + "." + field + " is not writable");
  return f;
}

[[noreturn]] void wrongType(const X3DNode &node, const std::string &field) {
  fail("set: wrong C++ type for " + describe(node) + "." + field);
}

} // namespace detail

SceneBuilder::SceneBuilder() = default;

SceneBuilder::SceneBuilder(x3d::runtime::X3DDocument doc) : doc_(std::move(doc)) {
  // Nodes already in the scene count as attached, so attaching one again
  // shares it (DEF/USE) instead of writing a copy.
  std::unordered_set<const X3DNode *> seen;
  auto mark = [this](const std::shared_ptr<X3DNode> &n) {
    attached_[n.get()] = n;
    reachable_[n.get()] = n;
  };
  for (const auto &root : doc_.scene.rootNodes)
    if (root) detail::walkNodes(root, seen, mark);
}

Node<X3DNode> SceneBuilder::create(const std::string &typeName) {
  auto node = x3d::nodes::X3DNodeFactory::create(typeName);
  if (!node) detail::fail("unknown node type '" + typeName + "'");
  return Node<X3DNode>(*this, std::move(node));
}

void SceneBuilder::addNewRoot(const std::shared_ptr<X3DNode> &node) {
  attached_[node.get()] = node;
  doc_.scene.rootNodes.push_back(node);
}

Node<X3DNode> SceneBuilder::add(const std::string &typeName) {
  auto n = create(typeName);
  addNewRoot(n.shared());
  return n;
}

SceneBuilder &SceneBuilder::addRoot(std::shared_ptr<X3DNode> node) {
  if (!node) detail::fail("addRoot: null node");
  share(node);
  doc_.scene.rootNodes.push_back(std::move(node));
  return *this;
}

Node<X3DNode> SceneBuilder::find(const std::string &defName) {
  auto node = doc_.scene.resolve(defName);
  if (!node) detail::fail("no node with DEF '" + defName + "'");
  return Node<X3DNode>(*this, std::move(node));
}

SceneBuilder &SceneBuilder::route(const std::shared_ptr<X3DNode> &from,
                                  const std::string &fromField,
                                  const std::shared_ptr<X3DNode> &to,
                                  const std::string &toField) {
  using detail::AccessType;
  if (!from || !to) detail::fail("route: null endpoint");
  const auto *src = detail::findRouteField(*from, fromField);
  if (!src)
    detail::fail("route: " + detail::describe(*from) + " has no field '" +
                 fromField + "'");
  const auto *dst = detail::findRouteField(*to, toField);
  if (!dst)
    detail::fail("route: " + detail::describe(*to) + " has no field '" +
                 toField + "'");
  if (src->access != AccessType::OutputOnly &&
      src->access != AccessType::InputOutput)
    detail::fail("route: " + detail::describe(*from) + "." + fromField +
                 " is not an output");
  if (dst->access != AccessType::InputOnly &&
      dst->access != AccessType::InputOutput)
    detail::fail("route: " + detail::describe(*to) + "." + toField +
                 " is not an input");
  if (!x3d::runtime::sameWireType(src->type, dst->type))
    detail::fail("route: " + detail::describe(*from) + "." + fromField +
                 " and " + detail::describe(*to) + "." + toField +
                 " have different field types");
  return routeUnchecked(from, fromField, to, toField);
}

SceneBuilder &SceneBuilder::routeUnchecked(const std::shared_ptr<X3DNode> &from,
                                           const std::string &fromField,
                                           const std::shared_ptr<X3DNode> &to,
                                           const std::string &toField) {
  if (!from || !to) detail::fail("route: null endpoint");
  for (const auto *end : {&from, &to})
    if (!inDocument(*end))
      detail::fail("route: " + detail::describe(**end) +
                   " is not in this builder's document (attach it first)");
  // Name the source before the sink: constructor-argument evaluation order
  // is unspecified (gcc and clang differ), and generated DEFs must not be.
  std::string fromDef = ensureDef(from);
  std::string toDef = ensureDef(to);
  x3d::runtime::Route r(std::move(fromDef), fromField, std::move(toDef), toField);
  r.from = from;
  r.to = to;
  doc_.scene.routes.push_back(std::move(r));
  return *this;
}

SceneBuilder &SceneBuilder::insert(const std::shared_ptr<X3DNode> &parent, std::string field,
                                   std::size_t index, std::shared_ptr<X3DNode> child) {
  if (!child) detail::fail("insert: null child");
  if (!parent) {
    share(child);
    auto &roots = doc_.scene.rootNodes;
    roots.insert(roots.begin() + static_cast<std::ptrdiff_t>(std::min(index, roots.size())),
                 std::move(child));
    return *this;
  }
  if (contains(child, parent.get()))
    detail::fail("insert: " + detail::describe(*child) + " contains " +
                 detail::describe(*parent));
  if (field.empty()) {
    field = child->defaultContainerField();
    if (field == "value" && !detail::findField(*parent, field)) field = "metadata";
  }
  if (const auto *f = detail::findField(*parent, field);
      f && f->isNode() && f->isReadable() && f->get && f->type == x3d::core::X3DFieldType::SFNode &&
      std::any_cast<x3d::core::SFNode>(f->get(*parent)))
    detail::fail("insert: " + detail::describe(*parent) + "." + field +
                 " already holds a node; remove it first");
  attach(*parent, std::move(child), std::move(field), index);
  return *this;
}

std::shared_ptr<X3DNode> SceneBuilder::remove(const std::shared_ptr<X3DNode> &parent,
                                              const std::string &field, std::size_t index) {
  std::shared_ptr<X3DNode> taken;
  if (!parent) {
    auto &roots = doc_.scene.rootNodes;
    if (index >= roots.size()) detail::fail("remove: no root node at index " + std::to_string(index));
    taken = roots[index];
    roots.erase(roots.begin() + static_cast<std::ptrdiff_t>(index));
  } else {
    const auto *f = nodeField(*parent, field, "remove");
    if (f->type == x3d::core::X3DFieldType::SFNode) {
      taken = std::any_cast<x3d::core::SFNode>(f->get(*parent));
      if (!taken || index != 0)
        detail::fail("remove: " + detail::describe(*parent) + "." + field + " holds no node at index " +
                     std::to_string(index));
      f->set(*parent, std::any(x3d::core::SFNode{}));
    } else {
      auto list = std::any_cast<x3d::core::MFNode>(f->get(*parent));
      if (index >= list.size())
        detail::fail("remove: " + detail::describe(*parent) + "." + field + " has no node at index " +
                     std::to_string(index));
      taken = list[index];
      list.erase(list.begin() + static_cast<std::ptrdiff_t>(index));
      f->set(*parent, std::any(std::move(list)));
    }
  }
  if (taken) forgetUnreachable(taken);
  return taken;
}

SceneBuilder &SceneBuilder::unroute(std::size_t index) {
  auto &routes = doc_.scene.routes;
  if (index >= routes.size()) detail::fail("unroute: no ROUTE at index " + std::to_string(index));
  routes.erase(routes.begin() + static_cast<std::ptrdiff_t>(index));
  return *this;
}

void SceneBuilder::undefine(const std::shared_ptr<X3DNode> &node) {
  if (!node) detail::fail("undefine: null node");
  const std::string def = node->getDEF();
  if (def.empty()) return;
  auto &defs = doc_.scene.defs;
  auto it = defs.find(def);
  const bool owned = it != defs.end() && it->second == node;
  for (const auto &r : doc_.scene.routes) {
    const auto from = r.from.lock(), to = r.to.lock();
    if (from == node || to == node || (owned && (r.fromNode == def || r.toNode == def)))
      detail::fail("undefine: a ROUTE names " + detail::describe(*node));
  }
  if (uses(node) > 1)
    detail::fail("undefine: " + detail::describe(*node) + " is used in more than one place");
  if (owned) defs.erase(it);
  node->setDEF("");
}

void SceneBuilder::define(const std::shared_ptr<X3DNode> &node, const std::string &name) {
  if (name.empty()) detail::fail("def: empty DEF name");
  if (!x3d::runtime::isValidDefName(name))
    detail::fail("def: '" + name + "' is not a valid DEF name (an XML Name: a letter, '_' or ':' first, then letters, digits, '_', ':', '.' or '-')");
  auto &defs = doc_.scene.defs;
  auto it = defs.find(name);
  if (it != defs.end() && it->second != node)
    detail::fail("def: '" + name + "' already names a " +
                 it->second->nodeTypeName());
  const std::string old = node->getDEF();
  if (!old.empty() && old != name) {
    auto prev = defs.find(old);
    // `old` is this node's name unless the table binds it to another node.
    const bool owned = prev == defs.end() || prev->second == node;
    // A route added here carries resolved endpoints; one read from a file
    // names its endpoints only, until resolveRoutes(). Follow both.
    for (auto &r : doc_.scene.routes) {
      const auto from = r.from.lock(), to = r.to.lock();
      if (from == node || (!from && owned && r.fromNode == old))
        r.fromNode = name;
      if (to == node || (!to && owned && r.toNode == old)) r.toNode = name;
    }
    if (prev != defs.end() && prev->second == node) defs.erase(prev);
  }
  node->setDEF(name);
  defs[name] = node;
}

void SceneBuilder::adoptDef(const std::shared_ptr<X3DNode> &node) {
  const std::string def = node->getDEF();
  if (!def.empty()) define(node, def);
}

void SceneBuilder::attach(X3DNode &parent, std::shared_ptr<X3DNode> child, std::string field,
                          std::size_t index) {
  if (!child) detail::fail("add: null child");
  if (field.empty()) {
    field = child->defaultContainerField();
    // A metadata node's "value" default applies only under a MetadataSet.
    if (field == "value" && !detail::findField(parent, field)) field = "metadata";
  }
  if (!detail::findField(parent, field))
    detail::fail("add: " + detail::describe(parent) + " has no field '" +
                 field + "' (for a " + child->nodeTypeName() + ")");
  const auto *f = nodeField(parent, field, "add");
  share(child);
  if (f->type == x3d::core::X3DFieldType::SFNode) {
    const auto replaced = std::any_cast<x3d::core::SFNode>(f->get(parent));
    f->set(parent, std::any(child));
    if (replaced && replaced != child) forgetUnreachable(replaced, child);
  } else {
    auto list = std::any_cast<x3d::core::MFNode>(f->get(parent));
    list.insert(list.begin() + static_cast<std::ptrdiff_t>(std::min(index, list.size())),
                std::move(child));
    f->set(parent, std::any(std::move(list)));
  }
  doc_.scene.recordChildField(&parent, field);
}

x3d::runtime::X3DDocument &SceneBuilder::document() { return doc_; }

const x3d::runtime::X3DDocument &SceneBuilder::document() const { return doc_; }

x3d::runtime::X3DDocument SceneBuilder::take() {
  x3d::runtime::X3DDocument out = std::move(doc_);
  doc_ = x3d::runtime::X3DDocument{};
  nextDef_ = 1;
  attached_.clear();
  reachable_.clear();
  return out;
}

const detail::FieldInfo *SceneBuilder::nodeField(const X3DNode &parent, const std::string &field,
                                                 const char *verb) const {
  const auto *f = detail::findField(parent, field);
  if (!f)
    detail::fail(std::string(verb) + ": " + detail::describe(parent) + " has no field '" + field + "'");
  if (!f->isNode() || !f->isWritable() || !f->isReadable())
    detail::fail(std::string(verb) + ": " + detail::describe(parent) + "." + field +
                 " does not hold nodes");
  return f;
}

bool SceneBuilder::contains(const std::shared_ptr<X3DNode> &node, const X3DNode *target) {
  bool found = false;
  std::unordered_set<const X3DNode *> seen;
  auto visit = [&](const std::shared_ptr<X3DNode> &n) { found = found || n.get() == target; };
  detail::walkNodes(node, seen, visit);
  return found;
}

std::size_t SceneBuilder::uses(const std::shared_ptr<X3DNode> &node) const {
  std::size_t count = 0;
  for (const auto &root : doc_.scene.rootNodes)
    if (root == node) ++count;
  std::unordered_set<const X3DNode *> seen;
  auto visit = [&](const std::shared_ptr<X3DNode> &n) {
    for (const auto &f : n->fields()) {
      if (!f.isNode() || !f.isReadable() || !f.get) continue;
      const std::any v = f.get(*n);
      if (f.type == x3d::core::X3DFieldType::SFNode) {
        if (std::any_cast<const x3d::core::SFNode &>(v) == node) ++count;
      } else {
        for (const auto &c : std::any_cast<const x3d::core::MFNode &>(v))
          if (c == node) ++count;
      }
    }
  };
  for (const auto &root : doc_.scene.rootNodes)
    if (root) detail::walkNodes(root, seen, visit);
  return count;
}

void SceneBuilder::forgetUnreachable(const std::shared_ptr<X3DNode> &taken,
                                     const std::shared_ptr<X3DNode> &kept) {
  std::unordered_set<const X3DNode *> under, stillUsed, seen;
  auto collect = [&](const std::shared_ptr<X3DNode> &n) { under.insert(n.get()); };
  detail::walkNodes(taken, seen, collect);
  reachable_.clear();
  seen.clear();
  auto mark = [this](const std::shared_ptr<X3DNode> &n) { reachable_[n.get()] = n; };
  for (const auto &root : doc_.scene.rootNodes)
    if (root) detail::walkNodes(root, seen, mark);
  if (kept) {
    seen.clear();
    auto keep = [&](const std::shared_ptr<X3DNode> &n) { stillUsed.insert(n.get()); };
    detail::walkNodes(kept, seen, keep);
  }
  const auto unused = [&](const X3DNode *n) {
    return under.count(n) && !reachable_.count(n) && !stillUsed.count(n);
  };
  std::unordered_set<std::string> gone;
  auto &defs = doc_.scene.defs;
  for (auto it = defs.begin(); it != defs.end();) {
    if (unused(it->second.get())) {
      gone.insert(it->first);
      it = defs.erase(it);
    } else {
      ++it;
    }
  }
  const auto left = [&](const std::weak_ptr<X3DNode> &end, const std::string &def) {
    if (const auto n = end.lock()) return unused(n.get());
    return gone.count(def) > 0;
  };
  std::erase_if(doc_.scene.routes, [&](const x3d::runtime::Route &r) {
    return left(r.from, r.fromNode) || left(r.to, r.toNode);
  });
  std::erase_if(doc_.scene.exports, [&](const auto &e) { return gone.count(e.localDEF) > 0; });
  std::erase_if(doc_.scene.imports, [&](const auto &i) { return gone.count(i.inlineDEF) > 0; });
}

void SceneBuilder::share(const std::shared_ptr<X3DNode> &node) {
  auto [it, fresh] = attached_.try_emplace(node.get(), node);
  if (!fresh && it->second.expired()) {
    it->second = node;
    fresh = true;
  }
  if (fresh) adoptDef(node);
  else ensureDef(node);
}

bool SceneBuilder::inDocument(const std::shared_ptr<X3DNode> &node) {
  const auto known = [&] {
    auto it = reachable_.find(node.get());
    return it != reachable_.end() && it->second.lock() == node;
  };
  if (known()) return true;
  reachable_.clear();
  std::unordered_set<const X3DNode *> seen;
  auto mark = [this](const std::shared_ptr<X3DNode> &n) { reachable_[n.get()] = n; };
  for (const auto &root : doc_.scene.rootNodes)
    if (root) detail::walkNodes(root, seen, mark);
  return known();
}

std::string SceneBuilder::ensureDef(const std::shared_ptr<X3DNode> &node) {
  if (node->getDEF().empty()) {
    std::string name;
    do {
      name = "_" + node->nodeTypeName() + std::to_string(nextDef_++);
    } while (doc_.scene.defs.count(name));
    define(node, name);
  } else {
    adoptDef(node);
  }
  return node->getDEF();
}

template class Node<x3d::nodes::X3DNode>;
template Node<x3d::nodes::Appearance> SceneBuilder::create<x3d::nodes::Appearance>();
template Node<x3d::nodes::Material> SceneBuilder::create<x3d::nodes::Material>();
template Node<x3d::nodes::Shape> SceneBuilder::create<x3d::nodes::Shape>();
template Node<x3d::nodes::Sphere> SceneBuilder::create<x3d::nodes::Sphere>();
template Node<x3d::nodes::Shape> SceneBuilder::add<x3d::nodes::Shape>();
template Node<x3d::nodes::Appearance>
Node<x3d::nodes::Shape>::add<x3d::nodes::Appearance>(const std::string &);
template Node<x3d::nodes::Material>
Node<x3d::nodes::Appearance>::add<x3d::nodes::Material>(const std::string &);
template Node<x3d::nodes::Sphere>
Node<x3d::nodes::Shape>::add<x3d::nodes::Sphere>(const std::string &);

} // namespace x3d::authoring
