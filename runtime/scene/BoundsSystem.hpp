// BoundsSystem.hpp — local-frame AABB per node + bottom-up bounds propagation.
// World bounds are a lazy query composing TransformSystem::worldTransform.
// Side table keyed by const X3DNode*. namespace x3d::runtime.
#ifndef X3D_RUNTIME_BOUNDS_SYSTEM_HPP
#define X3D_RUNTIME_BOUNDS_SYSTEM_HPP

#include "Aabb.hpp"
#include "ChangeLog.hpp"
#include "CoreTypes.hpp"
#include "FontMetrics.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <memory_resource>
#include <optional>
#include <span>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace x3d::runtime {

class DirtyTracker;
class TransformSystem;
struct SceneTreeEntry;

class BoundsSystem {
public:
  // Optional FontMetrics seam for the advance-cell bounds of the Text layout.
  // With the seam unset, Text uses its heuristic bounds.
  void setFontMetrics(extract::FontMetrics fm, extract::FontShaper shaper = {});

  /// §40: the local extent of a ParticleSystem's live particles. Its emitter,
  /// physics and template geometry are not part of it; without a source (no
  /// simulation, so no particles) the extent is empty.
  using ParticleSource = std::function<Aabb(const X3DNode *)>;
  void setParticleSource(ParticleSource source);
  /// The live particles' extent, whatever bboxSize says. Null without a source.
  std::optional<Aabb> particleBounds(const X3DNode *system) const;

  void buildBounds(const Scene &scene, const TransformSystem &ts);
  /// Follow a change of the scene's root nodes: `arrived` and `departed` are
  /// the new and the former ones, and `added` holds every node new to the scene.
  /// False when only buildBounds() can: a node below one of those roots also has
  /// another place.
  bool editRoots(const Scene &scene, std::span<const SFNode> arrived,
                 const std::unordered_set<const X3DNode *> &departed, std::span<const SFNode> added,
                 const TransformSystem &ts);
  bool indexes(const X3DNode *n) const;

  /// Monotonic revision — bumps whenever any node's local bound is (re)computed
  /// to a different value (buildBounds, or a propagate that actually changed a
  /// bound). A no-op tick leaves it unchanged. Cheap cache key for bound-derived
  /// consumer state (e.g. a pick index's world AABBs).
  std::uint64_t revision() const { return revision_; }

  /// The nodes whose local bound propagate() changed, by revision.
  const ChangeLog &changedBounds() const { return changedBounds_; }

  const Aabb &localBounds(const X3DNode *n) const;

  Aabb worldBounds(const X3DNode *n, const TransformSystem &ts) const;

  void propagate(DirtyTracker &dirty, const TransformSystem &ts);

private:
  friend class X3DExecutionContext;

  struct Entry;
  // An indexed neighbour. Table entries keep their address until they are
  // erased, and erasing one drops the edges to it, so propagation follows
  // an edge without a lookup.
  struct Edge {
    const X3DNode *node;
    Entry *entry;
  };

  // A typical Shape has an appearance and a geometry. Keep both edges
  // inline and move the whole list to a vector on the third edge.
  class Edges {
    using View = std::span<const Edge>;
    using Small = std::array<Edge, 2>;
    std::variant<Small, std::vector<Edge>> edges_{Small{}};

    View view() const;

  public:
    Edges() = default;
    explicit Edges(Edge first);
    void append(Edge next);
    void remove(const X3DNode *node);
    void remove(const std::unordered_set<const X3DNode *> &nodes);
    View::iterator begin() const;
    View::iterator end() const;
    std::size_t size() const;
  };

  struct BoundsKind {
    bool author;
    bool geometry;
    bool particles;
    bool baseChildrenOnly;
    bool collision;
    const FieldInfo *bboxSize = nullptr;
    bool names = false; // has fields that name nodes placed elsewhere
  };

  struct NodeTraits {
    BoundsKind bounds;
    std::uint64_t flags;
  };

  // Late nodes (an Inline's content, added children) sort just before the node
  // they arrived under, and before any earlier arrival there. No existing
  // postorder position moves on an edit.
  using Order = std::pair<std::size_t, std::size_t>;
  static constexpr auto kLast = std::numeric_limits<std::size_t>::max();
  static constexpr Order kUnvisited{kLast, kLast};
  static constexpr Order kInProgress{kLast, 0};
  struct Entry {
    Entry() = default;
    Entry(const SceneTreeEntry &placement, Entry *parent);

    std::weak_ptr<X3DNode> lifetime;
    Order order = kUnvisited;
    BoundsKind kind{};
    bool indexed = false;
    bool root = false;
    bool baseLeaf = false;
    bool transform = false;
    bool geoFrame = false;
    bool fieldsReadAbove = false;
    // The propagation that last queued this entry, and the one that last
    // compared its child list. fieldsChanged belongs to the queued update.
    std::uint64_t queuedBy = 0, checkedBy = 0;
    // The syncChildren that found it in the old child list, plus one once found
    // in the new list too.
    std::uint64_t listedBy = 0;
    bool fieldsChanged = false;
    bool placedCurrent = false; // `placed` follows from the box and the local matrix
    Edges parents, children;
    Aabb box;
    Aabb geometry;
    Aabb placed; // the box in a parent's frame, as the parents last read it
  };

  // Repeated animation writes often arrive in the same order. A root matrix
  // has no parent union to update. An otherwise inert leaf can only gain a
  // child through the two base fields, which must still be checked live.
  struct Independent {
    const X3DNode *node = nullptr;
    bool matrixOnly = false;
    std::weak_ptr<X3DNode> leaf;

    bool matches(const X3DNode *n, bool matrix) const {
      if (n != node || matrix != matrixOnly) return false;
      if (matrix) return true;
      // These two base field reads cannot call back into the owner. Check
      // the indexed lifetime without acquiring a shared owner per sample.
      return !leaf.expired() && !n->getIS() && !n->getMetadata();
    }
  };
  std::vector<Independent> independent_;

  void buildInitialBounds(const Scene &scene, const TransformSystem &ts,
                          const std::vector<SceneTreeEntry> *tree);
  Entry &buildSubtree(std::span<const SceneTreeEntry> &remaining, const TransformSystem &ts,
                      Entry *parent, bool fieldsReadAbove, std::size_t &nextOrder);
  void indexTree(std::span<const SceneTreeEntry> tree);
  void refreshAncestors(const X3DNode *node, const TransformSystem &ts);
  void addMount(const X3DNode *mount, std::span<const SceneTreeEntry> tree,
                const TransformSystem &ts);
  void finishMounts(const Scene::InlineScenes &scenes, const TransformSystem &ts);
  void removeMount(const X3DNode *mount, const std::unordered_set<const X3DNode *> &nodes,
                   const TransformSystem &ts);
  void rebuildDirty(DirtyTracker &dirty, const TransformSystem &ts);
  // Bring one node's child list up to date: drop what left, index what is new.
  // `built` receives the new nodes. False when only a rebuild can order the
  // result; the index is then incomplete.
  bool syncChildren(const X3DNode *n, const TransformSystem &ts,
                    std::vector<const X3DNode *> &built);
  void dropEdge(const X3DNode *parent, const X3DNode *child);
  std::size_t reserveLateOrders(std::size_t count) { return lateOrder_ -= count; }
  bool childrenChanged(const Entry &entry) const;
  void clearIndex();
  void rebuild(const TransformSystem &ts);
  void computeRoots(const TransformSystem &ts);
  void markFieldDependencies();
  void index(const std::shared_ptr<X3DNode> &node, std::size_t depth = 0);
  static BoundsKind classifyBounds(const X3DNode &n);
  void classify(const X3DNode &n, Entry &entry);
  bool authorBounds(const X3DNode *n, const BoundsKind &kind, Aabb &out) const;
  void buildLocal(const X3DNode *n, const TransformSystem &ts, std::size_t mountOrder = kLast);
  Aabb geometryBounds(const X3DNode &n, const TransformSystem &ts) const;
  void refresh(const X3DNode *n, Entry &entry, const TransformSystem &ts, bool fieldsChanged);

  std::vector<std::weak_ptr<X3DNode>> roots_;
  Scene::InlineScenes inlineScenes_;
  // Pool table nodes per index so retired Inline entries can be reused.
  std::pmr::unsynchronized_pool_resource entries_;
  std::pmr::unordered_map<const X3DNode *, Entry> local_{&entries_};
  // A min-heap by order: children refresh before their parents.
  struct Update {
    Order order;
    Edge target;
  };
  std::vector<Update> pending_;
  std::uint64_t propagation_ = 0, listing_ = 0;
  void schedule(const Edge &target, bool fieldsChanged);
  void scheduleParents(const Entry &entry, bool fieldsChanged);
  std::vector<const X3DNode *> postorder_;
  std::size_t lateOrder_ = kLast;
  bool hasCycle_ = false;
  std::unordered_map<const std::type_info *, NodeTraits> boundsKinds_;
  extract::FontMetrics fontMetrics_{};
  extract::FontShaper fontShaper_{};
  ParticleSource particleSource_;
  std::uint64_t revision_ = 0;
  ChangeLog changedBounds_;
};

} // namespace x3d::runtime
#endif // X3D_RUNTIME_BOUNDS_SYSTEM_HPP
