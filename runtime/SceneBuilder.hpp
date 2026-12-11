// SceneBuilder.hpp
// Fluent, checked construction of an X3DDocument for authoring and export
// code. Part of the slim authoring surface (x3d/authoring.hpp): header-only,
// and it needs only the node bindings, reflection and FieldValueIO.
//
//   x3d::authoring::SceneBuilder b;
//   auto spin = b.add<Transform>().def("Spin");
//   spin.add<Shape>().add<Sphere>();              // slot from containerField
//   auto clock = b.add<TimeSensor>().set("loop", "true");
//   auto turn = b.add("OrientationInterpolator")  // by type name
//                   .set("key", "0 1").set("keyValue", "0 1 0 0 0 1 0 3.14");
//   b.route(clock, "fraction_changed", turn, "set_fraction");
//   b.route(turn, "value_changed", spin, "rotation");
//   X3DDocument doc = b.take();
//
// The same builder edits a parsed document: insert() and remove() move nodes
// in and out of any node slot or the scene's root list, unroute() deletes a
// ROUTE and undefine() drops a DEF name. Removing the last use of a node also
// deletes the ROUTEs, EXPORTs and IMPORTs that name it.
//
// What the builder checks, each by throwing std::invalid_argument at the call
// that got it wrong (so a bad scene fails where it is written, not when a
// browser loads the file):
//   - a child is attached to a field the parent really has, and that field
//     holds nodes;
//   - set() names a real, writable field, and text values are well formed
//     for the field's type (arity and number syntax; enum tokens);
//   - a ROUTE joins two nodes already in the document, names real fields,
//     runs from an output to an input, and joins fields of one type;
//   - a DEF name is bound to one node only;
//   - an inserted node is not the parent or one of its ancestors (no cycle),
//     and an SFNode slot is empty before a node goes into it.
// Not checked: whether a child's node type is legal in the slot (the bindings
// keep node slots untyped) and value ranges (run
// x3d::runtime::collectRangeWarnings on the result; x3d::authoring and x3d::sdk
// re-export it).
#ifndef X3D_RUNTIME_SCENE_BUILDER_HPP
#define X3D_RUNTIME_SCENE_BUILDER_HPP

#include "DefName.hpp"
#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "X3DDocument.hpp"
#include "codecs/FieldValueIO.hpp"
#include "x3d/core/X3DReflection.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <cstddef>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::authoring {

class SceneBuilder;

namespace detail {

using x3d::core::AccessType;
using x3d::core::FieldInfo;
using x3d::core::X3DFieldType;
using x3d::nodes::X3DNode;

[[noreturn]] inline void fail(const std::string &what) {
  throw std::invalid_argument("SceneBuilder: " + what);
}

inline std::string describe(const X3DNode &node) {
  const std::string def = node.getDEF();
  return def.empty() ? node.nodeTypeName()
                     : node.nodeTypeName() + " '" + def + "'";
}

using x3d::runtime::findField; // the one shared lookup (FieldRead.hpp)

// A ROUTE may name an inputOutput field `f` as `set_f` or `f_changed`.
inline const FieldInfo *findRouteField(const X3DNode &node,
                                       const std::string &name) {
  if (const FieldInfo *f = findField(node, name)) return f;
  const FieldInfo *f = nullptr;
  if (name.rfind("set_", 0) == 0)
    f = findField(node, name.substr(4));
  else if (name.size() > 8 &&
           name.compare(name.size() - 8, 8, "_changed") == 0)
    f = findField(node, name.substr(0, name.size() - 8));
  return f && f->access == AccessType::InputOutput ? f : nullptr;
}

// Every node reachable from `node` through its node fields, each once.
template <class Visit>
void walkNodes(const std::shared_ptr<X3DNode> &node, std::unordered_set<const X3DNode *> &seen,
               Visit &visit) {
  if (!seen.insert(node.get()).second) return;
  visit(node);
  for (const FieldInfo &f : node->fields()) {
    if (!f.isNode() || !f.isReadable() || !f.get) continue;
    const std::any v = f.get(*node);
    if (f.type == X3DFieldType::SFNode) {
      if (const auto &child = std::any_cast<const x3d::core::SFNode &>(v))
        walkNodes(child, seen, visit);
    } else {
      for (const auto &child : std::any_cast<const x3d::core::MFNode &>(v))
        if (child) walkNodes(child, seen, visit);
    }
  }
}

} // namespace detail

/**
 * @brief A node being authored: a typed shared_ptr plus the builder it
 *        belongs to. Cheap to copy; every mutator returns the handle so calls
 *        chain. `T` is X3DNode for nodes created by type name.
 */
template <class T> class Node {
public:
  Node(SceneBuilder &builder, std::shared_ptr<T> node)
      : builder_(&builder), node_(std::move(node)) {}

  T *operator->() const { return node_.get(); }
  T &operator*() const { return *node_; }
  const std::shared_ptr<T> &shared() const { return node_; }
  operator std::shared_ptr<x3d::nodes::X3DNode>() const { return node_; }

  /// Bind a DEF name. Throws if the name already names a different node.
  Node &def(const std::string &name);

  /// Create a `C` and attach it. `field` defaults to C's containerField.
  template <class C> Node<C> add(const std::string &field = {});

  /// Create a node by X3D type name and attach it.
  Node<x3d::nodes::X3DNode> add(const std::string &typeName,
                                const std::string &field);

  /// Attach an existing node (a second attach of one node is a USE).
  template <class C>
  Node &add(const Node<C> &child, const std::string &field = {});
  Node &add(std::shared_ptr<x3d::nodes::X3DNode> child,
            const std::string &field = {});

  /// Set a field from X3D text, as it would appear in an XML attribute.
  Node &set(const std::string &field, const std::string &text);
  Node &set(const std::string &field, const char *text) {
    return set(field, std::string(text));
  }

  /// Set a field from a typed value; `V` must be the field's exact C++ type
  /// (SFVec3f for an SFVec3f field, and so on).
  template <class V,
            class = std::enable_if_t<
                !std::is_convertible_v<const V &, std::string>>>
  Node &set(const std::string &field, const V &value);

  /// Run `fn(T&)`: the place for the typed setters (`setRadius(2)`).
  template <class Fn> Node &with(Fn &&fn) {
    std::forward<Fn>(fn)(*node_);
    return *this;
  }

private:
  SceneBuilder *builder_;
  std::shared_ptr<T> node_;
};

/**
 * @brief Builds one X3DDocument. See the file comment for what is checked.
 */
class SceneBuilder {
public:
  using X3DNode = x3d::nodes::X3DNode;

  SceneBuilder() = default;
  /// Continue authoring an existing document (one just parsed, say).
  explicit SceneBuilder(x3d::runtime::X3DDocument doc) : doc_(std::move(doc)) {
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

  /// Create a detached node: attach it with Node::add or addRoot.
  template <class T> Node<T> create() {
    return Node<T>(*this, std::make_shared<T>());
  }
  Node<X3DNode> create(const std::string &typeName) {
    auto node = x3d::nodes::X3DNodeFactory::create(typeName);
    if (!node) detail::fail("unknown node type '" + typeName + "'");
    return Node<X3DNode>(*this, std::move(node));
  }

  /// Create a node and make it a root of the scene.
  template <class T> Node<T> add() {
    auto n = create<T>();
    attached_[n.shared().get()] = n.shared();
    doc_.scene.rootNodes.push_back(n.shared());
    return n;
  }
  Node<X3DNode> add(const std::string &typeName) {
    auto n = create(typeName);
    attached_[n.shared().get()] = n.shared();
    doc_.scene.rootNodes.push_back(n.shared());
    return n;
  }
  /// Make an existing node a root of the scene.
  SceneBuilder &addRoot(std::shared_ptr<X3DNode> node) {
    if (!node) detail::fail("addRoot: null node");
    share(node);
    doc_.scene.rootNodes.push_back(std::move(node));
    return *this;
  }

  /// A handle for a node already in the document, by DEF name. Throws if
  /// the name is unknown.
  Node<X3DNode> find(const std::string &defName) {
    auto node = doc_.scene.resolve(defName);
    if (!node) detail::fail("no node with DEF '" + defName + "'");
    return Node<X3DNode>(*this, std::move(node));
  }

  /**
   * @brief Add a checked ROUTE. An endpoint without a DEF gets a generated
   *        one, since an encoded ROUTE can only name its endpoints.
   * @throws std::invalid_argument for an endpoint that is not in this
   *         builder's document (not reachable from a root), an unknown field,
   *         a source that is not an output, a destination that is not an
   *         input, or a type mismatch.
   */
  SceneBuilder &route(const std::shared_ptr<X3DNode> &from,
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

  /// Add a ROUTE without field checks: for fields reflection cannot see
  /// (Script and shader author fields, ProtoInstance interfaces). Both
  /// endpoints must still be in the document.
  SceneBuilder &routeUnchecked(const std::shared_ptr<X3DNode> &from,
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

  /**
   * @brief Insert `child` at `index` of `parent.field`, or of the scene's
   *        root nodes when `parent` is null. `index` past the end (npos)
   *        appends; an SFNode slot ignores it. An empty `field` takes the
   *        child's containerField.
   * @throws std::invalid_argument as for Node::add, for an SFNode slot that
   *         already holds a node, and for a child that contains `parent`.
   */
  SceneBuilder &insert(const std::shared_ptr<X3DNode> &parent, std::string field,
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

  /**
   * @brief Take the node at `index` of `parent.field` (or of the root nodes
   *        when `parent` is null) out of the scene and return it.
   * @details A node that is no longer in the scene anywhere loses its DEF
   *          binding (the node keeps the name, so inserting it again binds it
   *          again), and the ROUTEs, EXPORTs and IMPORTs naming it are deleted.
   * @throws std::invalid_argument for an unknown or non-node field and an
   *         index with no node.
   */
  std::shared_ptr<X3DNode> remove(const std::shared_ptr<X3DNode> &parent,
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

  /// Delete the ROUTE at `index` of the document's ROUTE list.
  SceneBuilder &unroute(std::size_t index) {
    auto &routes = doc_.scene.routes;
    if (index >= routes.size()) detail::fail("unroute: no ROUTE at index " + std::to_string(index));
    routes.erase(routes.begin() + static_cast<std::ptrdiff_t>(index));
    return *this;
  }

  /**
   * @brief Drop `node`'s DEF name.
   * @throws std::invalid_argument while a ROUTE names it or the node is used
   *         in more than one place (the writers need the name for USE).
   */
  void undefine(const std::shared_ptr<X3DNode> &node) {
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

  /// Bind `name` to `node` (Node::def calls this).
  void define(const std::shared_ptr<X3DNode> &node, const std::string &name) {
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

  /// Register a DEF the node already carries (set through the typed API).
  void adoptDef(const std::shared_ptr<X3DNode> &node) {
    const std::string def = node->getDEF();
    if (!def.empty()) define(node, def);
  }

  /// Attach `child` to `parent.field` (Node::add calls this).
  /// Attach `child` to `parent.field` at `index` (default: append;
  /// Node::add calls this).
  void attach(X3DNode &parent, std::shared_ptr<X3DNode> child, std::string field,
              std::size_t index = static_cast<std::size_t>(-1)) {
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
      f->set(parent, std::any(x3d::core::SFNode(std::move(child))));
    } else {
      auto list = std::any_cast<x3d::core::MFNode>(f->get(parent));
      list.insert(list.begin() + static_cast<std::ptrdiff_t>(std::min(index, list.size())),
                  std::move(child));
      f->set(parent, std::any(std::move(list)));
    }
    doc_.scene.recordChildField(&parent, field);
  }

  x3d::runtime::X3DDocument &document() { return doc_; }
  const x3d::runtime::X3DDocument &document() const { return doc_; }

  /// Hand the finished document over; the builder is left empty.
  x3d::runtime::X3DDocument take() {
    x3d::runtime::X3DDocument out = std::move(doc_);
    doc_ = x3d::runtime::X3DDocument{};
    nextDef_ = 1;
    attached_.clear();
    reachable_.clear();
    return out;
  }

private:
  const detail::FieldInfo *nodeField(const X3DNode &parent, const std::string &field,
                                     const char *verb) const {
    const auto *f = detail::findField(parent, field);
    if (!f)
      detail::fail(std::string(verb) + ": " + detail::describe(parent) + " has no field '" + field + "'");
    if (!f->isNode() || !f->isWritable() || !f->isReadable())
      detail::fail(std::string(verb) + ": " + detail::describe(parent) + "." + field +
                   " does not hold nodes");
    return f;
  }

  // Whether `node` is `target` or holds it somewhere below.
  static bool contains(const std::shared_ptr<X3DNode> &node, const X3DNode *target) {
    bool found = false;
    std::unordered_set<const X3DNode *> seen;
    auto visit = [&](const std::shared_ptr<X3DNode> &n) { found = found || n.get() == target; };
    detail::walkNodes(node, seen, visit);
    return found;
  }

  // How many node slots in the scene hold `node` (roots included).
  std::size_t uses(const std::shared_ptr<X3DNode> &node) const {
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

  // After `taken` left a slot: unbind the DEFs of the nodes under it that are
  // in the scene nowhere else, and delete the statements that name them.
  void forgetUnreachable(const std::shared_ptr<X3DNode> &taken) {
    std::unordered_set<const X3DNode *> under, seen;
    auto collect = [&](const std::shared_ptr<X3DNode> &n) { under.insert(n.get()); };
    detail::walkNodes(taken, seen, collect);
    reachable_.clear();
    seen.clear();
    auto mark = [this](const std::shared_ptr<X3DNode> &n) { reachable_[n.get()] = n; };
    for (const auto &root : doc_.scene.rootNodes)
      if (root) detail::walkNodes(root, seen, mark);
    std::unordered_set<std::string> gone;
    auto &defs = doc_.scene.defs;
    for (auto it = defs.begin(); it != defs.end();) {
      const X3DNode *n = it->second.get();
      if (under.count(n) && !reachable_.count(n)) {
        gone.insert(it->first);
        it = defs.erase(it);
      } else {
        ++it;
      }
    }
    const auto left = [&](const std::weak_ptr<X3DNode> &end, const std::string &def) {
      if (const auto n = end.lock()) return under.count(n.get()) && !reachable_.count(n.get());
      return gone.count(def) > 0;
    };
    std::erase_if(doc_.scene.routes, [&](const x3d::runtime::Route &r) {
      return left(r.from, r.fromNode) || left(r.to, r.toNode);
    });
    std::erase_if(doc_.scene.exports, [&](const auto &e) { return gone.count(e.localDEF) > 0; });
    std::erase_if(doc_.scene.imports, [&](const auto &i) { return gone.count(i.inlineDEF) > 0; });
  }

  // A node attached a second time is shared: give it a DEF so the writers
  // emit DEF/USE and a reparse keeps one node.
  void share(const std::shared_ptr<X3DNode> &node) {
    auto [it, fresh] = attached_.try_emplace(node.get(), node);
    if (!fresh && it->second.expired()) {
      it->second = node;
      fresh = true;
    }
    if (fresh) adoptDef(node);
    else ensureDef(node);
  }

  // Whether `node` is reachable from a root of the document. The set of
  // reachable nodes is cached and walked again on a miss, so a node attached
  // since the last walk is found.
  bool inDocument(const std::shared_ptr<X3DNode> &node) {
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

  std::string ensureDef(const std::shared_ptr<X3DNode> &node) {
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

  x3d::runtime::X3DDocument doc_;
  unsigned nextDef_ = 1;
  /// Nodes attached once already. Weak, so a freed node's address reused by
  /// a new node does not count as attached.
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> attached_;
  /// Nodes reachable from a root when inDocument last walked the scene.
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> reachable_;
};

// ---- Node<T> members that need the complete SceneBuilder ----

template <class T> Node<T> &Node<T>::def(const std::string &name) {
  builder_->define(node_, name);
  return *this;
}

template <class T>
template <class C>
Node<C> Node<T>::add(const std::string &field) {
  auto child = builder_->template create<C>();
  builder_->attach(*node_, child.shared(), field);
  return child;
}

template <class T>
Node<x3d::nodes::X3DNode> Node<T>::add(const std::string &typeName,
                                       const std::string &field) {
  auto child = builder_->create(typeName);
  builder_->attach(*node_, child.shared(), field);
  return child;
}

template <class T>
template <class C>
Node<T> &Node<T>::add(const Node<C> &child, const std::string &field) {
  builder_->attach(*node_, child.shared(), field);
  return *this;
}

template <class T>
Node<T> &Node<T>::add(std::shared_ptr<x3d::nodes::X3DNode> child,
                      const std::string &field) {
  builder_->attach(*node_, std::move(child), field);
  return *this;
}

template <class T>
Node<T> &Node<T>::set(const std::string &field, const std::string &text) {
  const auto *f = detail::findField(*node_, field);
  if (!f)
    detail::fail("set: " + detail::describe(*node_) + " has no field '" +
                 field + "'");
  if (f->isNode())
    detail::fail("set: " + detail::describe(*node_) + "." + field +
                 " holds nodes; use add()");
  if (f->isEnum()) {
    if (!f->setEnumString || !f->getEnumString)
      detail::fail("set: " + detail::describe(*node_) + "." + field +
                   " is not writable");
    // The setter takes bare tokens; X3D text may quote them.
    f->setEnumString(*node_, x3d::codec::stripEnumQuotes(text));
    // setEnumString ignores a token it does not know; catch that by reading
    // the value back. An MFEnum is a list of tokens, each quoted or bare.
    std::vector<std::string> want;
    for (const std::string &token : x3d::codec::tokenize(text))
      want.push_back(
          x3d::core::canonicalEnumTokens(x3d::codec::stripEnumQuotes(token)));
    if (x3d::codec::tokenize(f->getEnumString(*node_)) != want)
      detail::fail("set: '" + text + "' is not a value of " +
                   detail::describe(*node_) + "." + field);
    return *this;
  }
  if (!f->isWritable())
    detail::fail("set: " + detail::describe(*node_) + "." + field +
                 " is not writable");
  if (auto problem = x3d::codec::checkValueSyntax(f->type, text))
    detail::fail("set: " + detail::describe(*node_) + "." + field + ": " +
                 *problem);
  std::any value = x3d::codec::parseValue(f->type, text);
  if (!value.has_value())
    detail::fail("set: " + detail::describe(*node_) + "." + field +
                 " cannot be set from text");
  f->set(*node_, value);
  return *this;
}

template <class T>
template <class V, class>
Node<T> &Node<T>::set(const std::string &field, const V &value) {
  const auto *f = detail::findField(*node_, field);
  if (!f)
    detail::fail("set: " + detail::describe(*node_) + " has no field '" +
                 field + "'");
  if (f->isNode())
    detail::fail("set: " + detail::describe(*node_) + "." + field +
                 " holds nodes; use add()");
  if (!f->isWritable())
    detail::fail("set: " + detail::describe(*node_) + "." + field +
                 " is not writable");
  try {
    f->set(*node_, std::any(value));
  } catch (const std::bad_any_cast &) {
    detail::fail("set: wrong C++ type for " + detail::describe(*node_) + "." +
                 field);
  }
  return *this;
}

} // namespace x3d::authoring

#endif // X3D_RUNTIME_SCENE_BUILDER_HPP
