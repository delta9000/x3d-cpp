// NodePath.hpp — name a live node by where it sits in a Scene, and find it again.
// A path is either a name (a DEF or IMPORT AS name in some scene) or a
// position from the scene roots, optionally inside a chain of Inline contexts
// each named by its DEF. Paths are for people and tools; programs that keep a
// reference use NodeId (NodeIdentity.hpp), which survives edits that move a node.
#ifndef X3D_RUNTIME_NODE_PATH_HPP
#define X3D_RUNTIME_NODE_PATH_HPP

#include "FieldRead.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

/// One positional step below a node: the child at `index` of node field `field`.
/// For an SFNode field the index is 0.
struct NodePathStep {
  std::string field;
  std::size_t index = 0;
  bool operator==(const NodePathStep &) const = default;
};

/**
 * @brief Where a node sits in a Scene.
 * @details `contexts` names Inlines by DEF, outermost first; each one moves the
 *          lookup into that Inline's loaded scene. Then either `name` is a DEF
 *          or IMPORT AS name in that scene, or (when `name` is empty) `root`
 *          indexes the scene's root nodes and `steps` descends from there.
 */
struct NodePath {
  std::vector<std::string> contexts;
  std::string name;
  std::size_t root = 0;
  std::vector<NodePathStep> steps;
  bool operator==(const NodePath &) const = default;
};

namespace node_path_detail {

using NodePtr = std::shared_ptr<x3d::nodes::X3DNode>;

/// The loaded scene of the Inline DEF'd `name` in `scene`, or null.
inline const Scene *inlineScene(const Scene &scene, const std::string &name) {
  auto it = scene.defs.find(name);
  if (it == scene.defs.end() || !it->second) return nullptr;
  auto child = scene.expandedInlineScenes.find(it->second.get());
  return child == scene.expandedInlineScenes.end() ? nullptr : child->second.get();
}

/// The child at position `step` below `n`, or null.
inline x3d::nodes::X3DNode *childAt(const x3d::nodes::X3DNode &n, const NodePathStep &step) {
  using x3d::core::X3DFieldType;
  const auto *f = findField(n, step.field);
  if (!f) return nullptr;
  if (f->type == X3DFieldType::SFNode) {
    FieldRef<NodePtr> c(n, *f);
    return c && step.index == 0 ? c->get() : nullptr;
  }
  if (f->type == X3DFieldType::MFNode) {
    FieldRef<std::vector<NodePtr>> cs(n, *f);
    return cs && step.index < cs->size() ? (*cs)[step.index].get() : nullptr;
  }
  return nullptr;
}

/// Depth-first search for `target` below `n`, appending the steps taken.
inline bool positionOf(const x3d::nodes::X3DNode &n, const x3d::nodes::X3DNode *target,
                       std::vector<NodePathStep> &steps,
                       std::unordered_set<const x3d::nodes::X3DNode *> &seen) {
  using x3d::core::X3DFieldType;
  if (!seen.insert(&n).second) return false;
  auto visit = [&](const std::string &field, std::size_t i, const NodePtr &c) {
    if (!c) return false;
    steps.push_back({field, i});
    if (c.get() == target || positionOf(*c, target, steps, seen)) return true;
    steps.pop_back();
    return false;
  };
  for (const auto &f : n.fields()) {
    if (f.type == X3DFieldType::SFNode) {
      FieldRef<NodePtr> c(n, f);
      if (c && visit(f.x3dName, 0, *c)) return true;
    } else if (f.type == X3DFieldType::MFNode) {
      FieldRef<std::vector<NodePtr>> cs(n, f);
      if (!cs) continue;
      for (std::size_t i = 0; i < cs->size(); ++i)
        if (visit(f.x3dName, i, (*cs)[i])) return true;
    }
  }
  return false;
}

/// The smallest name that `scene` binds to `node`, or empty.
inline std::string nameIn(const Scene &scene, const x3d::nodes::X3DNode *node) {
  std::string best;
  for (const auto &[name, n] : scene.defs)
    if (n.get() == node && (best.empty() || name < best)) best = name;
  return best;
}

inline bool namedPath(const Scene &scene, const x3d::nodes::X3DNode *node, NodePath &path,
                      std::unordered_set<const Scene *> &seen) {
  if (!seen.insert(&scene).second) return false;
  if (auto name = nameIn(scene, node); !name.empty()) {
    path.name = std::move(name);
    return true;
  }
  // Inlines in name order, so the result does not depend on hash order.
  std::vector<std::string> inlines;
  for (const auto &[name, n] : scene.defs)
    if (n && scene.expandedInlineScenes.count(n.get())) inlines.push_back(name);
  std::sort(inlines.begin(), inlines.end());
  for (const auto &name : inlines) {
    const Scene *child = inlineScene(scene, name);
    if (!child) continue;
    path.contexts.push_back(name);
    if (namedPath(*child, node, path, seen)) return true;
    path.contexts.pop_back();
  }
  return false;
}

} // namespace node_path_detail

/// The node `path` names in `scene`, or null.
inline x3d::nodes::X3DNode *findByPath(const Scene &scene, const NodePath &path) {
  const Scene *s = &scene;
  for (const auto &name : path.contexts)
    if (!(s = node_path_detail::inlineScene(*s, name))) return nullptr;
  if (!path.name.empty()) {
    auto it = s->defs.find(path.name);
    return it == s->defs.end() ? nullptr : it->second.get();
  }
  if (path.root >= s->rootNodes.size()) return nullptr;
  x3d::nodes::X3DNode *n = s->rootNodes[path.root].get();
  for (const auto &step : path.steps) {
    if (!n) return nullptr;
    n = node_path_detail::childAt(*n, step);
  }
  return n;
}

/**
 * @brief A path that names `node` in `scene`, or nothing when it is not reachable.
 * @details Prefers a name: the smallest DEF or IMPORT AS name bound to the node
 *          in the root scene, then in loaded Inline scenes (contexts in name
 *          order, outermost first). A node with no name gets its first position
 *          from the root scene's roots, depth first in field-table order.
 */
inline std::optional<NodePath> pathOf(const Scene &scene, const x3d::nodes::X3DNode *node) {
  if (!node) return std::nullopt;
  NodePath path;
  std::unordered_set<const Scene *> scenes;
  if (node_path_detail::namedPath(scene, node, path, scenes)) return path;
  path = {};
  std::unordered_set<const x3d::nodes::X3DNode *> seen;
  for (std::size_t i = 0; i < scene.rootNodes.size(); ++i) {
    const auto &r = scene.rootNodes[i];
    if (!r) continue;
    path.root = i;
    if (r.get() == node || node_path_detail::positionOf(*r, node, path.steps, seen)) return path;
    path.steps.clear();
  }
  return std::nullopt;
}

/// `name` with the characters a path text reserves (: $ / % # [ ]) written as %XX.
std::string escapeNodePathName(std::string_view name);

/**
 * @brief The text form of `path`: `[context '::']* (name | /roots/n(/field/n)*)`.
 * @details Context and node names write the reserved characters as %XX
 *          (escapeNodePathName). X3DRC addresses and the C ABI use this form.
 */
std::string formatNodePath(const NodePath &path);

/// Read the text form; on failure return nothing and set `error`.
std::optional<NodePath> parseNodePath(std::string_view text, std::string &error);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_NODE_PATH_HPP
