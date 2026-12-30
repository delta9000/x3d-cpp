// Snapshot readable non-node fields because dirty tracking owns the cascade observer slot.
// Names: the DEF, else "<Type>#<index>", counted in document order. A node in the
// body of a PROTO instance is "<instance>/<name>", its name being the body's DEF or
// "<Type>#<index>" counted in that body; an instance without a DEF is
// "<PROTO name>#<index>". Content of an Inline is "<Inline>::<name>". Names that
// would repeat more than kLongestPrefix bytes are left out of the names below them.
#ifndef X3D_SIM_TRACER_HPP
#define X3D_SIM_TRACER_HPP

#include "DynamicField.hpp"      // x3d::runtime::effectiveFields
#include "FieldValueIO.hpp"      // x3d::codec::formatValue
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/core/X3DReflection.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::sim {

using core::FieldInfo;
using core::X3DFieldType;
using x3d::nodes::X3DNode;

/// One traced field change in a tick.
struct FieldChange {
  std::string node;   ///< trace name, as described above
  std::string field;  ///< X3D field name
  std::string value;  ///< formatValue() of the new value
};

/// All changes observed in one tick.
struct TickTrace {
  int tick = 0;
  double t = 0.0;
  std::vector<FieldChange> changes;
};

/// Captures per-tick field-value snapshots and diffs them into FieldChanges.
/// Construct over a Scene (fixes the node set + names), then call snapshot()
/// once before ticking (baseline) and diff(tick, t) after each ctx.tick().
class FieldTracer {
public:
  /// `watch`: if non-empty, restrict tracing to these "Node.field" specs;
  /// otherwise trace every readable non-node field (broad mode). Node
  /// fields join the trace after traceNodeFields(true).
  /// `authorFields`: when given, author-declared fields (a Script's <field>
  /// children) are traced as well as the node's own.
  explicit FieldTracer(const x3d::runtime::Scene &scene,
                       std::vector<std::string> watch = {},
                       const x3d::runtime::DynamicFieldStore *authorFields = nullptr)
      : authorFields_(authorFields), watchAll_(watch.empty()) {
    buildNodeIndex(scene);
    // Resolve the watch list once. Keep the full node index for event names,
    // sends and node-valued fields, even when only a few values are sampled.
    if (!watchAll_) {
      std::sort(watch.begin(), watch.end());
      for (auto &rec : nodes_) {
        const auto prefix = rec.name + ".";
        auto it = std::lower_bound(watch.begin(), watch.end(), prefix);
        for (; it != watch.end() && it->starts_with(prefix); ++it)
          rec.watched.push_back(it->substr(prefix.size()));
      }
    }
  }

  /// Also trace SFNode and MFNode fields, as the trace names of their nodes.
  /// Call before baseline().
  void traceNodeFields(bool on) { traceNodeFields_ = on; }

  /// Take the baseline snapshot (call once, before the first tick).
  void baseline() { capture(prev_); }

  /// The traced fields' values in the latest snapshot, in trace order.
  std::vector<FieldChange> values() const {
    std::vector<FieldChange> out;
    for (const NodeRec &rec : nodes_) {
      auto it = prev_.find(rec.node);
      if (it == prev_.end()) continue;
      for (const auto &fv : it->second)
        out.push_back({rec.name, fv.first, fv.second});
    }
    return out;
  }

  /// The trace name of `node`, or "" when the
  /// node was not in the scene when the tracer was built.
  std::string nameOf(const X3DNode *node) const {
    for (const NodeRec &rec : nodes_)
      if (rec.node == node) return rec.name;
    return {};
  }

  /// The node traced under `name`, or null.
  const X3DNode *nodeNamed(const std::string &name) const {
    for (const NodeRec &rec : nodes_)
      if (rec.name == name) return rec.node;
    return nullptr;
  }

  /// The node that "Node.rest" starts with, and the rest. A node name can hold
  /// dots, and so can the rest ("Script.loadURL.parameter"): the longest name wins.
  std::pair<const X3DNode *, std::string> splitSpec(const std::string &spec) const {
    for (auto dot = spec.rfind('.'); dot != std::string::npos && dot > 0; dot = spec.rfind('.', dot - 1))
      if (const auto *node = nodeNamed(spec.substr(0, dot))) return {node, spec.substr(dot + 1)};
    return {nullptr, {}};
  }

  /// Diff the current field values against the previous snapshot; returns the
  /// changes and advances the baseline. Deterministic ordering: nodes in
  /// document order, fields in alphabetical order (std::map key order).
  TickTrace diff(int tick, double t) {
    TickTrace tr;
    tr.tick = tick;
    tr.t = t;
    Snapshot cur;
    capture(cur);
    for (const NodeRec &rec : nodes_) {
      auto curIt = cur.find(rec.node);
      if (curIt == cur.end()) continue;
      auto prevIt = prev_.find(rec.node);
      for (const auto &fv : curIt->second) {
        if (prevIt != prev_.end()) {
          auto pf = prevIt->second.find(fv.first);
          if (pf != prevIt->second.end() && pf->second == fv.second)
            continue;  // unchanged
        }
        tr.changes.push_back({rec.name, fv.first, fv.second});
      }
    }
    prev_ = std::move(cur);
    return tr;
  }

private:
  struct NodeRec {
    const X3DNode *node;
    std::string name;
    // Keeps a traced node alive after the scene drops it (an Inline whose url
    // changed releases its old content); its fields then simply stop changing.
    std::shared_ptr<const X3DNode> keep;
    std::vector<std::string> watched;
  };
  // node ptr -> (fieldName -> formatted value)
  using Snapshot =
      std::unordered_map<const X3DNode *,
                         std::map<std::string, std::string>>;

  void capture(Snapshot &snap) const {
    snap.clear();
    for (const NodeRec &rec : nodes_) {
      if (!watchAll_ && rec.watched.empty()) continue;
      // Borrow the generated table unless this node has live author fields.
      if (authorFields_ && authorFields_->hasAuthorFields(*rec.node))
        captureFields(snap, rec, x3d::runtime::effectiveFields(*rec.node, *authorFields_));
      else
        captureFields(snap, rec, rec.node->fields());
    }
  }

  void captureFields(Snapshot &snap, const NodeRec &rec,
                     const core::FieldTable &fields) const {
    auto &m = snap[rec.node];
    for (const auto &f : fields) {
      if (!f.isReadable()) continue;
      if (!watchAll_ && std::ranges::find(rec.watched, f.x3dName) == rec.watched.end())
        continue;
      if (f.isNode()) {
        if (traceNodeFields_ && f.get) m[f.x3dName] = nodeNames(f, *rec.node);
      } else if (f.isEnum()) {
        m[f.x3dName] = f.getEnumString ? f.getEnumString(*rec.node) : "";
      } else {
        m[f.x3dName] = safeFormat(f, *rec.node);
      }
    }
  }

  // An SFNode or MFNode value as trace names: "NULL" or one name, or the
  // names separated by spaces (empty for an empty list). A node that joined
  // the scene after the tracer was built shows as its type name.
  std::string nodeNames(const FieldInfo &f, const X3DNode &n) const {
    const auto label = [&](const X3DNode *child) {
      const std::string name = nameOf(child);
      return name.empty() ? child->nodeTypeName() : name;
    };
    std::any v = f.get(n);
    if (f.type == X3DFieldType::SFNode) {
      const auto *p = std::any_cast<std::shared_ptr<X3DNode>>(&v);
      return p && *p ? label(p->get()) : std::string("NULL");
    }
    std::string out;
    if (const auto *p = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(&v))
      for (const auto &child : *p)
        if (child) out += (out.empty() ? "" : " ") + label(child.get());
    return out;
  }

  static std::string safeFormat(const FieldInfo &f,
                                const X3DNode &n) {
    try {
      return x3d::codec::formatValue(f.type, f.get(n));
    } catch (const std::exception &) {
      return "";  // never let a bad-any-cast crash the tracer
    }
  }

  // Every node below an instance or Inline repeats its name.
  static constexpr std::size_t kLongestPrefix = 256;

  static const std::string &noName() {
    static const std::string none;
    return none;
  }

  // PROTO instances and Inline contents, of the scene and of its Inlines.
  class NodeScopes {
  public:
    explicit NodeScopes(const x3d::runtime::Scene &scene) : contents_(scene.expandedInlineScenes) {
      add(scene);
      for (const auto &[_, child] : scene.expandedInlineScenes)
        if (child) add(*child);
    }
    const x3d::runtime::ProtoInstance *instanceOf(const X3DNode *n) const {
      const auto it = instances_.find(n);
      return it == instances_.end() ? nullptr : it->second;
    }
    const x3d::runtime::Scene *contentOf(const X3DNode *n) const {
      const auto it = contents_.find(n);
      return it == contents_.end() ? nullptr : it->second.get();
    }
    std::vector<std::shared_ptr<X3DNode>> peersOf(const X3DNode *n) const {
      const auto it = peers_.find(n);
      return it == peers_.end() ? std::vector<std::shared_ptr<X3DNode>>{} : it->second;
    }
    // Whether the DEF of `n` is a name of `scene`.
    static bool names(const x3d::runtime::Scene &scene, const X3DNode *n) {
      const auto it = scene.defs.find(n->getDEF());
      return it != scene.defs.end() && it->second.get() == n;
    }

  private:
    void add(const x3d::runtime::Scene &scene) {
      for (const auto &[primary, instance] : scene.expandedSources) instances_.emplace(primary, &instance);
      for (const auto &placement : scene.protoPeerPlacements)
        if (auto peer = placement.peer.lock())
          if (const auto primary = placement.primary.lock()) peers_[primary.get()].push_back(std::move(peer));
    }
    const x3d::runtime::Scene::InlineScenes &contents_;
    std::unordered_map<const X3DNode *, const x3d::runtime::ProtoInstance *> instances_;
    std::unordered_map<const X3DNode *, std::vector<std::shared_ptr<X3DNode>>> peers_;
  };

  // Document-order DFS over the scene that names each node (FieldTracer's comment).
  void buildNodeIndex(const x3d::runtime::Scene &scene) {
    // node ptr -> DEF name: iterate defs in sorted key order so the
    // lexicographically smallest DEF name wins for nodes with multiple names.
    // (scene.defs is an unordered_map; iteration order is nondeterministic, so
    // we must not use emplace/first-insert-wins directly.)
    std::unordered_map<const X3DNode *, std::string> defOf;
    {
      std::vector<std::pair<std::string, const X3DNode *>> sorted;
      sorted.reserve(scene.defs.size());
      for (const auto &kv : scene.defs)
        if (kv.second) sorted.emplace_back(kv.first, kv.second.get());
      // Sort ascending then emplace (first-insert-wins) → the lexicographically
      // smallest DEF name wins for nodes with multiple DEF aliases.
      std::sort(sorted.begin(), sorted.end(),
                [](const auto &a, const auto &b) { return a.first < b.first; });
      for (const auto &kv : sorted)
        defOf.emplace(kv.second, kv.first);  // smallest key wins
    }

    const NodeScopes scopes(scene);
    std::map<std::pair<std::string, std::string>, int> counters; // (prefix, type) -> next index
    std::unordered_set<std::string> used;
    for (const auto &[_, name] : defOf) used.insert(name);
    // The names below one node: the start of theirs, and the scene whose DEF
    // names count there (null in a PROTO body, whose nodes keep their own).
    struct Below {
      std::string prefix;
      const x3d::runtime::Scene *scene;
    };
    struct Item {
      std::shared_ptr<X3DNode> node;
      std::shared_ptr<const Below> in;
    };
    std::unordered_set<const X3DNode *> seen;
    // Iterative pre-order walk (an explicit stack, so a deep scene graph cannot
    // overflow the native stack); children are pushed in reverse so they pop
    // in document order, and `seen` is checked on pop as a recursive walk would.
    std::vector<Item> stack, kids;
    const auto top = std::make_shared<const Below>(Below{{}, &scene});
    auto rec = [&](const std::shared_ptr<X3DNode> &start) {
      stack.push_back({start, top});
      while (!stack.empty()) {
        const auto [owned, in] = std::move(stack.back());
        stack.pop_back();
        const X3DNode *n = owned.get();
        if (!n || !seen.insert(n).second) continue;
        const auto *instance = scopes.instanceOf(n);
        NodeRec r;
        r.node = n;
        r.keep = owned;
        if (auto dIt = defOf.find(n); dIt != defOf.end()) {
          r.name = dIt->second;
        } else {
          const std::string &def = in->scene && !scopes.names(*in->scene, n) ? noName() : n->getDEF();
          if (!def.empty() && def.size() <= kLongestPrefix && in != top) r.name = in->prefix + def;
          if (r.name.empty() || used.contains(r.name)) {
            const std::string kind = instance && instance->name.size() <= kLongestPrefix ? instance->name : n->nodeTypeName();
            do r.name = in->prefix + kind + "#" + std::to_string(counters[{in->prefix, kind}]++);
            while (used.contains(r.name));
          }
          used.insert(r.name);
        }
        const std::string way = r.name.size() <= kLongestPrefix ? r.name : std::string();
        const auto below = instance ? std::make_shared<const Below>(Below{way.empty() ? way : way + "/", nullptr}) : in;
        kids.clear();
        const auto fields = authorFields_
                                ? x3d::runtime::effectiveFields(*n, *authorFields_)
                                : n->fields();
        for (const auto &f : fields) {
          if (!f.get) continue;
          if (f.type == X3DFieldType::SFNode) {
            // Pointer-form any_cast: a type mismatch is skipped, not thrown.
            std::any v = f.get(*n);
            const auto *p = std::any_cast<std::shared_ptr<X3DNode>>(&v);
            if (p && *p) kids.push_back({*p, below});
          } else if (f.type == X3DFieldType::MFNode) {
            std::any v = f.get(*n);
            const auto *p = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(&v);
            if (p)
              for (const auto &c : *p)
                if (c) kids.push_back({c, below});
          }
        }
        if (const auto *content = scopes.contentOf(n)) {
          const auto inside = std::make_shared<const Below>(Below{way.empty() ? way : way + "::", content});
          x3d::runtime::forEachInlineChild(scene.expandedInlineScenes, *n,
              [&](const FieldInfo &, const auto &child) { kids.push_back({child, inside}); });
        }
        // The other nodes of a PROTO body, such as its sensors and Scripts.
        for (const auto &peer : scopes.peersOf(n)) kids.push_back({peer, below});
        nodes_.push_back(std::move(r));
        stack.insert(stack.end(), kids.rbegin(), kids.rend());
      }
    };
    for (const auto &root : scene.rootNodes) rec(root);
    // A detached DEF can still be addressed by name.
    {
      std::map<std::string, std::shared_ptr<X3DNode>> byName;
      for (const auto &kv : scene.defs)
        if (kv.second) byName.emplace(kv.first, kv.second);
      for (const auto &kv : byName) rec(kv.second);
    }
  }

  const x3d::runtime::DynamicFieldStore *authorFields_ = nullptr;
  bool watchAll_;
  bool traceNodeFields_ = false;
  std::vector<NodeRec> nodes_;
  Snapshot prev_;
};

}  // namespace x3d::sim

#endif  // X3D_SIM_TRACER_HPP
