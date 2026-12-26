// SceneBuilder.hpp
// Fluent, checked construction of an X3DDocument for authoring and export
// code. Part of the slim authoring surface (x3d/authoring.hpp).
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
#include "X3DDocument.hpp"
#include "x3d/core/X3DReflection.hpp"

#include <any>
#include <cstddef>
#include <memory>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace x3d::nodes {
class Appearance;
class Material;
class Shape;
class Sphere;
} // namespace x3d::nodes

namespace x3d::authoring {

class SceneBuilder;

namespace detail {

using x3d::core::FieldInfo;
using x3d::core::X3DFieldType;
using x3d::nodes::X3DNode;

const FieldInfo *findRouteField(const X3DNode &node, const std::string &name);
void setText(X3DNode &node, const std::string &field, const std::string &text);
const FieldInfo &writableField(const X3DNode &node, const std::string &field);
[[noreturn]] void wrongType(const X3DNode &node, const std::string &field);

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

  SceneBuilder();
  /// Continue authoring an existing document (one just parsed, say).
  explicit SceneBuilder(x3d::runtime::X3DDocument doc);

  /// Create a detached node: attach it with Node::add or addRoot.
  template <class T> Node<T> create();
  Node<X3DNode> create(const std::string &typeName);

  /// Create a node and make it a root of the scene.
  template <class T> Node<T> add();
  Node<X3DNode> add(const std::string &typeName);
  /// Make an existing node a root of the scene.
  SceneBuilder &addRoot(std::shared_ptr<X3DNode> node);

  /// A handle for a node already in the document, by DEF name. Throws if
  /// the name is unknown.
  Node<X3DNode> find(const std::string &defName);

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
                      const std::string &toField);

  /// Add a ROUTE without field checks: for fields reflection cannot see
  /// (Script and shader author fields, ProtoInstance interfaces). Both
  /// endpoints must still be in the document.
  SceneBuilder &routeUnchecked(const std::shared_ptr<X3DNode> &from,
                               const std::string &fromField,
                               const std::shared_ptr<X3DNode> &to,
                               const std::string &toField);

  /**
   * @brief Insert `child` at `index` of `parent.field`, or of the scene's
   *        root nodes when `parent` is null. `index` past the end (npos)
   *        appends; an SFNode slot ignores it. An empty `field` takes the
   *        child's containerField.
   * @throws std::invalid_argument as for Node::add, for an SFNode slot that
   *         already holds a node, and for a child that contains `parent`.
   */
  SceneBuilder &insert(const std::shared_ptr<X3DNode> &parent, std::string field,
                       std::size_t index, std::shared_ptr<X3DNode> child);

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
                                  const std::string &field, std::size_t index);

  /// Delete the ROUTE at `index` of the document's ROUTE list.
  SceneBuilder &unroute(std::size_t index);

  /**
   * @brief Drop `node`'s DEF name.
   * @throws std::invalid_argument while a ROUTE names it or the node is used
   *         in more than one place (the writers need the name for USE).
   */
  void undefine(const std::shared_ptr<X3DNode> &node);

  /// Bind `name` to `node` (Node::def calls this).
  void define(const std::shared_ptr<X3DNode> &node, const std::string &name);

  /// Register a DEF the node already carries (set through the typed API).
  void adoptDef(const std::shared_ptr<X3DNode> &node);

  /// Attach `child` to `parent.field` at `index` (default: append;
  /// Node::add calls this).
  void attach(X3DNode &parent, std::shared_ptr<X3DNode> child, std::string field,
              std::size_t index = static_cast<std::size_t>(-1));

  x3d::runtime::X3DDocument &document();
  const x3d::runtime::X3DDocument &document() const;

  /// Hand the finished document over; the builder is left empty.
  x3d::runtime::X3DDocument take();

private:
  void addNewRoot(const std::shared_ptr<X3DNode> &node);
  const detail::FieldInfo *nodeField(const X3DNode &parent, const std::string &field,
                                     const char *verb) const;

  // Whether `node` is `target` or holds it somewhere below.
  static bool contains(const std::shared_ptr<X3DNode> &node, const X3DNode *target);

  // How many node slots in the scene hold `node` (roots included).
  std::size_t uses(const std::shared_ptr<X3DNode> &node) const;

  // After `taken` left a slot: unbind the DEFs of the nodes under it that are
  // in the scene nowhere else, and delete the statements that name them. Nodes
  // under `kept`, which took the slot, stay named even in a detached parent.
  void forgetUnreachable(const std::shared_ptr<X3DNode> &taken,
                         const std::shared_ptr<X3DNode> &kept = nullptr);

  // A node attached a second time is shared: give it a DEF so the writers
  // emit DEF/USE and a reparse keeps one node.
  void share(const std::shared_ptr<X3DNode> &node);

  // Whether `node` is reachable from a root of the document. The set of
  // reachable nodes is cached and walked again on a miss, so a node attached
  // since the last walk is found.
  bool inDocument(const std::shared_ptr<X3DNode> &node);

  std::string ensureDef(const std::shared_ptr<X3DNode> &node);

  x3d::runtime::X3DDocument doc_;
  unsigned nextDef_ = 1;
  /// Nodes attached once already. Weak, so a freed node's address reused by
  /// a new node does not count as attached.
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> attached_;
  /// Nodes reachable from a root when inDocument last walked the scene.
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> reachable_;
};

template <class T> Node<T> SceneBuilder::create() {
  return Node<T>(*this, std::make_shared<T>());
}

template <class T> Node<T> SceneBuilder::add() {
  auto n = create<T>();
  addNewRoot(n.shared());
  return n;
}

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
  detail::setText(*node_, field, text);
  return *this;
}

template <class T>
template <class V, class>
Node<T> &Node<T>::set(const std::string &field, const V &value) {
  const auto &f = detail::writableField(*node_, field);
  try {
    f.set(*node_, std::any(value));
  } catch (const std::bad_any_cast &) {
    detail::wrongType(*node_, field);
  }
  return *this;
}

// The type-name API always returns Node<X3DNode>. Share its code and the
// common Shape construction path while keeping other node types open.
extern template class Node<x3d::nodes::X3DNode>;
extern template Node<x3d::nodes::Appearance> SceneBuilder::create<x3d::nodes::Appearance>();
extern template Node<x3d::nodes::Material> SceneBuilder::create<x3d::nodes::Material>();
extern template Node<x3d::nodes::Shape> SceneBuilder::create<x3d::nodes::Shape>();
extern template Node<x3d::nodes::Sphere> SceneBuilder::create<x3d::nodes::Sphere>();
extern template Node<x3d::nodes::Shape> SceneBuilder::add<x3d::nodes::Shape>();
extern template Node<x3d::nodes::Appearance>
Node<x3d::nodes::Shape>::add<x3d::nodes::Appearance>(const std::string &);
extern template Node<x3d::nodes::Material>
Node<x3d::nodes::Appearance>::add<x3d::nodes::Material>(const std::string &);
extern template Node<x3d::nodes::Sphere>
Node<x3d::nodes::Shape>::add<x3d::nodes::Sphere>(const std::string &);

} // namespace x3d::authoring

#endif // X3D_RUNTIME_SCENE_BUILDER_HPP
