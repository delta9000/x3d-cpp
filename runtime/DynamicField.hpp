// Author fields use a side table to preserve generated node layouts.
// Shared-pointer registrations expire with the node, preventing stale fields
// from being inherited by a new node at the same address.
#ifndef X3D_RUNTIME_DYNAMIC_FIELD_HPP
#define X3D_RUNTIME_DYNAMIC_FIELD_HPP

#include "CoreTypes.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <any>
#include <atomic>
#include <cstddef>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

// Validate the boxed value against its declared X3D field type.
bool anyMatchesFieldType(const std::any &value, X3DFieldType type);

/**
 * @brief The boxed default value of an X3D field type (fieldTypes.md §5).
 * @details A field declared without a value holds its type's default, so a
 *          Script reads `""`, `0`, `[]`, `0 0 1 0` and so on rather than
 *          `undefined`. Matrices default to identity, SFRotation to `0 0 1 0`,
 *          SFImage to `0 0 0`, SFNode to NULL. The result matches
 *          anyMatchesFieldType() for every type it covers.
 */
std::any fieldTypeDefault(X3DFieldType type);

/**
 * @brief One author-declared field, encoding-agnostic.
 * @details Readers parse `<field name accessType type value>` (XML) /
 *          `field SFFloat x 0.5` (VRML) / a JSON field member into this neutral
 *          struct, decoupling the four codecs from the storage model. The four
 *          access keywords map: XML `accessType` attribute verbatim; VRML
 *          `field`->InitializeOnly (or InputOutput per context), `eventIn`->
 *          InputOnly, `eventOut`->OutputOnly.
 */
struct AuthorFieldDecl {
  std::string x3dName;       ///< e.g. "fraction", "on"
  X3DFieldType type{};       ///< SFFloat, MFVec3f, ...
  AccessType access{};       ///< InputOnly | OutputOnly | InitializeOnly | InputOutput
  std::any initialValue;     ///< boxed default; empty for inputOnly/outputOnly
};

/**
 * @brief Per-node side-table of synthesized author FieldInfos + values.
 * @details Keyed by node identity (const X3DNode*). For each node it holds:
 *            - the live boxed std::any value store (one entry per author field),
 *            - a vector of synthesized FieldInfo entries whose get/set thunks
 *              read/write that boxed value store.
 *          The synthesized FieldInfo obeys the existing reflection contract
 *          exactly (X3DReflection.hpp FieldInfo): `get` is empty for inputOnly,
 *          `set` is empty for read-only (initializeOnly/outputOnly); the cascade
 *          and ROUTE wiring treat author fields exactly like generated ones.
 *
 *          Lifetime: register through the shared_ptr overloads (the readers
 *          do) and the entry tracks its node with a weak_ptr. Once that node is
 *          destroyed the entry is stale: lookups treat it as absent (so a new
 *          node allocated at the same address never inherits the old node's
 *          fields) and it is swept from the table on a later insertion, so the
 *          table does not grow for the life of a long-running embedder. The
 *          `const X3DNode&` overloads register an untracked entry — the caller
 *          guarantees the node outlives it or calls erase()/clear().
 *
 *          Ownership: each Scene or standalone execution context owns a store.
 *          Inline adoption may share entries with its retained child Scene.
 *          The table is guarded by the store mutex and each
 *          node's value store by its own entry mutex (lock order: store, then
 *          entry; the thunks take only the entry mutex). The synthesized get/set
 *          thunks hold a weak_ptr to their entry, so a FieldInfo copied out by
 *          authorFields() stays safe after erase()/clear(): it is inert once no
 *          store retains the entry, or its tracked node expires. The set thunk enforces the
 *          same type check as setValue(), so the event cascade cannot
 *          bypass it.
 */
class DynamicFieldStore {
public:
  DynamicFieldStore();
  ~DynamicFieldStore();

  /**
   * @brief Add author fields to `node` from a vector of decls, tracking the
   *        node's lifetime (the entry expires with the node).
   * @details Idempotent per (node, x3dName): re-adding a name overwrites that
   *          node's existing entry (last writer wins) rather than duplicating
   *          it, so a reader may call this incrementally. Synthesizes one
   *          FieldInfo per decl with get/set thunks bound to the per-node value
   *          store. The boxed initialValue seeds the value store (empty std::any
   *          for inputOnly/outputOnly, which have no persistent value).
   */
  void addAuthorFields(const std::shared_ptr<const X3DNode> &node,
                       const std::vector<AuthorFieldDecl> &decls);

  /** @brief Add a single lifetime-tracked author field (last-writer-wins). */
  void addAuthorField(const std::shared_ptr<const X3DNode> &node,
                      const AuthorFieldDecl &decl);

  /**
   * @brief Add author fields to a node the caller keeps alive (untracked).
   * @details The entry never expires on its own: the caller must guarantee the
   *          node outlives it, or erase()/clear() it. Prefer the shared_ptr
   *          overload wherever the node is shared-owned.
   */
  void addAuthorFields(const X3DNode &node,
                       const std::vector<AuthorFieldDecl> &decls);

  /** @brief Add a single untracked author field (see the vector overload). */
  void addAuthorField(const X3DNode &node, const AuthorFieldDecl &decl);

  /**
   * @brief The node's author FieldInfo list (empty if the node has none).
   * @details Returns by value (a copy) so callers can concatenate it onto the
   *          static fields() table without holding the store lock. The thunks in
   *          each FieldInfo reach the live value store through a weak_ptr, so
   *          the copy stays functional while the entry lives and inert after.
   */
  std::vector<FieldInfo> authorFields(const X3DNode &node) const;

  /// The same list, shared instead of copied. Never null. Later author-field
  /// declarations make a new list and leave this one as it was.
  std::shared_ptr<const std::vector<FieldInfo>> authorFieldList(const X3DNode &node) const;

  /** @brief True if `node` has at least one author field. */
  bool hasAuthorFields(const X3DNode &node) const;

  /**
   * @brief Read a boxed author-field value by (node, name).
   * @details Empty std::any if the node/name is unknown or the field is
   *          write-only (inputOnly carries no persistent value). This is the
   *          direct store read; the synthesized FieldInfo::get thunk reads the
   *          same per-entry value store.
   */
  std::any getValue(const X3DNode &node, const std::string &name) const;

  /**
   * @brief Write a boxed author-field value by (node, name). No-op if unknown.
   * @details The direct store write; the synthesized FieldInfo::set thunk
   *          applies the same checks. Writing an inputOnly field is permitted
   *          (an inputOnly field's set thunk records the last received event
   *          value here even though it has no get). Read-only fields have no
   *          set thunk. The cascade publishes admitted Script outputs here.
   */
  void setValue(const X3DNode &node, const std::string &name, std::any value);

  /// Restore authored defaults and discard previous input and output events.
  void resetValues(const X3DNode &node);

  /** @brief Drop this owner's view of `node`. Copies become inert when the
   *         final owner drops the entry, or the tracked node expires. */
  void erase(const X3DNode &node);

  /// Adopt entries for the same imported nodes, preserving shared value identity.
  /// Removing a parent view never destroys fields retained by the child Scene.
  /// A conflicting live entry is an ownership error, not a last-writer-wins merge.
  /// Optional identity selection retains only a temporarily inactive subgraph.
  void importFrom(const DynamicFieldStore &source,
                  const std::unordered_set<const X3DNode *> *nodes = nullptr);

  /** @brief Drop this owner's entries, leaving other owners intact. */
  void clear();

  /// Counts rejected writes through setValue() and synthesized setters; clear() resets it.
  std::size_t typeMismatchDrops() const;

  /** @brief True if any entry, stale ones included, declares an SFNode or
   *         MFNode field, the only author fields that add graph edges. */
  bool hasNodeFields() const;

  /// Every owning reference to a node that `node`'s author fields hold, the
  /// authored defaults included. `visit` must not call back into this store.
  void forEachHeldNode(const X3DNode &node,
                       const std::function<void(const std::shared_ptr<X3DNode> &)> &visit) const;

  /** @brief Number of table entries, stale ones included (sweep diagnostics). */
  std::size_t entryCount() const;

private:
  struct NodeEntry;
  using DropCounter = std::atomic<std::size_t>;
  static constexpr std::size_t kMinSweep = 64;

  static bool staleLocked(const NodeEntry &entry);
  static bool stale(const NodeEntry &entry);
  std::shared_ptr<NodeEntry> find(const X3DNode *node) const;
  std::shared_ptr<NodeEntry> entryFor(const X3DNode *node,
                                      const std::shared_ptr<const X3DNode> &owner);
  void sweep();

  static std::any readValue(const NodeEntry &entry, const std::string &name);
  static void writeValue(NodeEntry &entry, DropCounter &drops,
                         const std::string &name, std::any value);
  void addOne(const std::shared_ptr<NodeEntry> &entry,
              const AuthorFieldDecl &decl);

  mutable std::mutex mutex_;
  mutable std::unordered_map<const X3DNode *, std::shared_ptr<NodeEntry>> table_;
  std::size_t sweepAt_ = kMinSweep;
  /// Drop count; shared with the set thunks, which may outlive a
  /// clear() of the table.
  std::shared_ptr<DropCounter> drops_;
};

/**
 * Returns the generated fields and this owner's author fields.
 * In an older Script, an authored field can have the same name as a field
 * introduced in a later X3D edition. Its authored declaration owns that name.
 */
FieldTable effectiveFields(const X3DNode &node,
                           const DynamicFieldStore &store);

// A newer Script built-in can be shadowed by a declared field. Other
// exact reflected matches already identify the effective field.
inline bool isEffectiveReflectedField(const X3DNode &node, const FieldInfo &field) {
  return field.since <= core::X3DVersion{3, 0} || node.nodeTypeName() != "Script";
}

/**
 * Returns the first matching generated or authored field, preferring an authored
 * Script declaration when the generated interface also has that name.
 * The generated table is read in place to keep per-event lookups inexpensive.
 */
template <class Match>
  requires std::is_invocable_r_v<bool, Match &, const FieldInfo &>
std::optional<FieldInfo> findEffectiveField(const X3DNode &node,
                                            const DynamicFieldStore &store,
                                            Match &&match) {
  for (const FieldInfo &info : node.fields()) {
    if (!match(info)) continue;
    if (node.nodeTypeName() == "Script" && info.since > core::X3DVersion{3, 0}) {
      const auto author = store.authorFieldList(node);
      for (const FieldInfo &declared : *author)
        if (match(declared)) return declared;
      if (std::ranges::any_of(*author, [&](const FieldInfo &declared) {
            return declared.x3dName == info.x3dName;
          }))
        continue;
    }
    return info;
  }
  const auto author = store.authorFieldList(node);
  for (const FieldInfo &info : *author)
    if (match(info)) return info;
  return std::nullopt;
}

/** findEffectiveField() for the field named `name`. */
std::optional<FieldInfo> findEffectiveField(const X3DNode &node,
                                            const DynamicFieldStore &store,
                                            std::string_view name);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DYNAMIC_FIELD_HPP
