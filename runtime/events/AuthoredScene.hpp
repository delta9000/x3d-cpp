// AuthoredScene.hpp — a running scene in the terms its author wrote it in:
// PROTO instances with the nodes of their interface fields in place of the body
// they became, ROUTEs between authored nodes, and the content of Inlines.
#ifndef X3D_RUNTIME_AUTHORED_SCENE_HPP
#define X3D_RUNTIME_AUTHORED_SCENE_HPP

#include "Aabb.hpp"
#include "CoreTypes.hpp"
#include "X3DFieldAddress.hpp"

#include <any>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

class ProtoInstance;
class Scene;
class X3DExecutionContext;
struct Unit;

/// A place that holds a node: a slot of a node field, or of the root nodes for
/// a null parent. With an empty field, `parent` is an Inline and the node is a
/// root node of its scene.
struct NodeSlot {
  std::shared_ptr<X3DNode> parent;
  std::string field;
  std::size_t index = 0;
};

/// Where a node stands (AuthoredScene::placeOf).
struct NodePlace {
  std::vector<NodeSlot> slots;
  /// The PROTO instance whose body holds the node, the outermost of several.
  /// A body node has no slots: only the interface of its instance can change it.
  std::shared_ptr<X3DNode> instance;
};

struct SceneTreeRow {
  std::shared_ptr<X3DNode> node;
  std::string field;     ///< The parent's field, empty for a root node.
  std::size_t index = 0; ///< In that field, or among the root nodes of its scene.
  std::size_t depth = 0;
  bool more = false;        ///< The node has children that were not asked for.
  bool mountsScene = false; ///< An Inline: rows without a field below it are the root nodes of its scene.
  const ProtoInstance *instance = nullptr;
};

/// A ROUTE between nodes the author named: the end inside a PROTO body is the
/// interface field of its instance.
struct SceneRoute {
  std::shared_ptr<X3DNode> from;
  std::string fromField;
  std::shared_ptr<X3DNode> to;
  std::string toField;
  std::shared_ptr<X3DNode> mount; ///< The Inline whose content holds both ends, if one does.
};

/// Where the world has a node (AuthoredScene::worldBoxes).
struct WorldBoxes {
  std::vector<Aabb> boxes;
  bool more = false; ///< there can be places without a box here: `most` or the limit of the search was reached
};

/// Reads the scene as it stands. Good until the next edit of the scene.
class AuthoredScene {
public:
  AuthoredScene(X3DExecutionContext &ctx, const Scene &scene) : ctx_(ctx), scene_(scene) {}

  /// Calls visit(field, nodes) for each field of `node` that holds nodes, null
  /// entries included, until it returns false. An Inline starts with the root
  /// nodes of its scene, under an empty name. Left out: the fields of a PROTO
  /// body, the children of a StaticGroup and outputs.
  using VisitField = std::function<bool(const std::string &field, const MFNode &nodes)>;
  void eachField(const X3DNode &node, const VisitField &visit);

  /// Rows in document order: `at` or the root nodes, then `depth` levels below
  /// them, starting at `after` (empty: at the start). A node that stands in
  /// two places has a row in each. Stops where `visit` returns false and
  /// returns the position of that row for a later call, empty at the end.
  /// Throws std::invalid_argument for a position it did not make.
  std::string tree(const std::shared_ptr<X3DNode> &at, std::size_t depth, const std::string &after,
                   const std::function<bool(const SceneTreeRow &)> &visit);

  NodePlace placeOf(const std::shared_ptr<X3DNode> &node);
  /// The box around the node and what is below it in world coordinates, once for
  /// each place where the world has it: a node below a reused one has as many as
  /// that. Empty when nothing there has a size.
  WorldBoxes worldBoxes(const X3DNode &node, std::size_t most);
  /// The instance whose PROTO body holds the node, or null. An edit can put a
  /// body node in several; it is then one of them.
  const X3DNode *bodyOf(const X3DNode *node);
  /// The Inline whose content holds the node, the innermost of several, or null.
  const X3DNode *mountOf(const X3DNode *node);
  /// The instance `node` stands for, in the scene or in an Inline.
  const ProtoInstance *instanceOf(const X3DNode &node);

  /// The nodes whose rows below them tree() may list differently than at that
  /// sceneTopologyRevision(), null for the root nodes; nothing when the
  /// changes since cannot be named, so that all of it may differ.
  std::optional<std::vector<const X3DNode *>> changedSince(std::uint64_t revision) const;

  /// Every ROUTE but those inside PROTO bodies, in a fixed order.
  std::vector<SceneRoute> routes();
  /// The authored end that a field of the event graph stands for.
  std::optional<FieldAddress> authoredEnd(const FieldAddress &address, bool asSource);

private:
  struct Edge {
    const X3DNode *parent; // null: a root node
    std::string field;
    std::size_t index = 0;
    bool peer = false;  // a body node beside `parent`, which is the primary
    bool fixed = false; // a child of a StaticGroup, which has no place for an author
  };
  /// The children of one parent; `edges` is filled at the second question.
  struct Held {
    int asks = 0;
    std::unordered_map<const X3DNode *, std::vector<Edge>> edges;
  };
  void edgesIn(const X3DNode *parent, const X3DNode *node, std::vector<Edge> &edges);
  std::vector<Edge> edgesOf(const X3DNode *node);
  std::vector<FieldAddress> exposing(const Edge &edge) const;
  const X3DNode *climb(const X3DNode *node, std::unordered_set<const X3DNode *> &within);

  X3DExecutionContext &ctx_;
  const Scene &scene_;
  std::unordered_map<const X3DNode *, const X3DNode *> bodies_;
  std::unordered_set<const X3DNode *> outside_; // a way up from them ends at a root node, outside of PROTO bodies
  std::unordered_map<const X3DNode *, const X3DNode *> above_; // the one instance that all ways up lead to first, or null for none
  std::unordered_map<const X3DNode *, Held> held_; // by parent, null for the root nodes
  std::unordered_multimap<const X3DNode *, const X3DNode *> peers_; // body node -> the primary it stands beside
  bool readPeers_ = false;
  std::unordered_map<const X3DNode *, const ProtoInstance *> mounted_; // instances inside Inlines
  bool readMounted_ = false;
};

/// `source` with the values its interface fields have now, without those still
/// at their default. With `units`, dimensional values are converted back to them.
ProtoInstance liveInstance(const X3DExecutionContext &ctx, const ProtoInstance &source, const X3DNode &node,
                           const std::vector<Unit> *units = nullptr);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_AUTHORED_SCENE_HPP
