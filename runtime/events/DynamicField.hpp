// Author fields use a side table to preserve generated node layouts.
// Shared-pointer registrations expire with the node, preventing stale fields
// from being inherited by a new node at the same address.
#ifndef X3D_RUNTIME_DYNAMIC_FIELD_HPP
#define X3D_RUNTIME_DYNAMIC_FIELD_HPP

#include "x3d/nodes/X3DNode.hpp"
#include "x3d/core/X3DReflection.hpp"

#include <algorithm>
#include <any>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <stdexcept>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


// Validate the boxed value against its declared X3D field type.
inline bool anyMatchesFieldType(const std::any &value, X3DFieldType type) {
  switch (type) {
  case X3DFieldType::SFBool:       return value.type() == typeid(bool);
  case X3DFieldType::SFColor:      return value.type() == typeid(SFColor);
  case X3DFieldType::SFColorRGBA:  return value.type() == typeid(SFColorRGBA);
  case X3DFieldType::SFDouble:     return value.type() == typeid(double);
  case X3DFieldType::SFFloat:      return value.type() == typeid(float);
  case X3DFieldType::SFImage:      return value.type() == typeid(SFImage);
  case X3DFieldType::SFInt32:      return value.type() == typeid(int);
  case X3DFieldType::SFMatrix3d:   return value.type() == typeid(SFMatrix3d);
  case X3DFieldType::SFMatrix3f:   return value.type() == typeid(SFMatrix3f);
  case X3DFieldType::SFMatrix4d:   return value.type() == typeid(SFMatrix4d);
  case X3DFieldType::SFMatrix4f:   return value.type() == typeid(SFMatrix4f);
  case X3DFieldType::SFNode:       return value.type() == typeid(std::shared_ptr<X3DNode>);
  case X3DFieldType::SFRotation:   return value.type() == typeid(SFRotation);
  case X3DFieldType::SFString:     return value.type() == typeid(std::string);
  case X3DFieldType::SFTime:       return value.type() == typeid(double);
  case X3DFieldType::SFVec2d:      return value.type() == typeid(SFVec2d);
  case X3DFieldType::SFVec2f:      return value.type() == typeid(SFVec2f);
  case X3DFieldType::SFVec3d:      return value.type() == typeid(SFVec3d);
  case X3DFieldType::SFVec3f:      return value.type() == typeid(SFVec3f);
  case X3DFieldType::SFVec4d:      return value.type() == typeid(SFVec4d);
  case X3DFieldType::SFQuaternion: return value.type() == typeid(SFQuaternion);
  case X3DFieldType::SFVec4f:      return value.type() == typeid(SFVec4f);
  case X3DFieldType::MFBool:       return value.type() == typeid(std::vector<bool>);
  case X3DFieldType::MFColor:      return value.type() == typeid(std::vector<SFColor>);
  case X3DFieldType::MFColorRGBA:  return value.type() == typeid(std::vector<SFColorRGBA>);
  case X3DFieldType::MFDouble:     return value.type() == typeid(std::vector<double>);
  case X3DFieldType::MFFloat:      return value.type() == typeid(std::vector<float>);
  case X3DFieldType::MFImage:      return value.type() == typeid(std::vector<SFImage>);
  case X3DFieldType::MFInt32:      return value.type() == typeid(std::vector<int>);
  case X3DFieldType::MFMatrix3d:   return value.type() == typeid(std::vector<SFMatrix3d>);
  case X3DFieldType::MFMatrix3f:   return value.type() == typeid(std::vector<SFMatrix3f>);
  case X3DFieldType::MFMatrix4d:   return value.type() == typeid(std::vector<SFMatrix4d>);
  case X3DFieldType::MFMatrix4f:   return value.type() == typeid(std::vector<SFMatrix4f>);
  case X3DFieldType::MFNode:       return value.type() == typeid(std::vector<std::shared_ptr<X3DNode>>);
  case X3DFieldType::MFRotation:   return value.type() == typeid(std::vector<SFRotation>);
  case X3DFieldType::MFString:     return value.type() == typeid(std::vector<std::string>);
  case X3DFieldType::MFTime:       return value.type() == typeid(std::vector<double>);
  case X3DFieldType::MFVec2d:      return value.type() == typeid(std::vector<SFVec2d>);
  case X3DFieldType::MFVec2f:      return value.type() == typeid(std::vector<SFVec2f>);
  case X3DFieldType::MFVec3d:      return value.type() == typeid(std::vector<SFVec3d>);
  case X3DFieldType::MFVec3f:      return value.type() == typeid(std::vector<SFVec3f>);
  case X3DFieldType::MFVec4d:      return value.type() == typeid(std::vector<SFVec4d>);
  case X3DFieldType::MFQuaternion: return value.type() == typeid(std::vector<SFQuaternion>);
  case X3DFieldType::MFVec4f:      return value.type() == typeid(std::vector<SFVec4f>);
  case X3DFieldType::SFEnum:       return value.type() == typeid(std::string);
  case X3DFieldType::MFEnum:       return value.type() == typeid(std::vector<std::string>);
  default:                          return false;
  }
}

/**
 * @brief The boxed default value of an X3D field type (fieldTypes.md §5).
 * @details A field declared without a value holds its type's default, so a
 *          Script reads `""`, `0`, `[]`, `0 0 1 0` and so on rather than
 *          `undefined`. Matrices default to identity, SFRotation to `0 0 1 0`,
 *          SFImage to `0 0 0`, SFNode to NULL. The result matches
 *          anyMatchesFieldType() for every type it covers.
 */
inline std::any fieldTypeDefault(X3DFieldType type) {
  switch (type) {
  case X3DFieldType::SFBool:       return SFBool(false);
  case X3DFieldType::SFColor:      return SFColor{0, 0, 0};
  case X3DFieldType::SFColorRGBA:  return SFColorRGBA{0, 0, 0, 0};
  case X3DFieldType::SFDouble:     return SFDouble(0);
  case X3DFieldType::SFFloat:      return SFFloat(0);
  case X3DFieldType::SFImage:      return SFImage{0, 0, 0, {}};
  case X3DFieldType::SFInt32:      return SFInt32(0);
  case X3DFieldType::SFMatrix3d:   return SFMatrix3d{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  case X3DFieldType::SFMatrix3f:   return SFMatrix3f{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  case X3DFieldType::SFMatrix4d:
    return SFMatrix4d{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  case X3DFieldType::SFMatrix4f:
    return SFMatrix4f{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  case X3DFieldType::SFNode:       return std::shared_ptr<X3DNode>{};
  case X3DFieldType::SFRotation:   return SFRotation{0, 0, 1, 0};
  case X3DFieldType::SFString:     return SFString{};
  case X3DFieldType::SFTime:       return SFTime(-1);
  case X3DFieldType::SFVec2d:      return SFVec2d{0, 0};
  case X3DFieldType::SFVec2f:      return SFVec2f{0, 0};
  case X3DFieldType::SFVec3d:      return SFVec3d{0, 0, 0};
  case X3DFieldType::SFVec3f:      return SFVec3f{0, 0, 0};
  case X3DFieldType::SFVec4d:      return SFVec4d{0, 0, 0, 1};
  case X3DFieldType::SFVec4f:      return SFVec4f{0, 0, 0, 1};
  case X3DFieldType::SFQuaternion: return SFQuaternion{0, 0, 0, 0};
  case X3DFieldType::MFBool:       return MFBool{};
  case X3DFieldType::MFColor:      return MFColor{};
  case X3DFieldType::MFColorRGBA:  return MFColorRGBA{};
  case X3DFieldType::MFDouble:     return MFDouble{};
  case X3DFieldType::MFFloat:      return MFFloat{};
  case X3DFieldType::MFImage:      return MFImage{};
  case X3DFieldType::MFInt32:      return MFInt32{};
  case X3DFieldType::MFMatrix3d:   return MFMatrix3d{};
  case X3DFieldType::MFMatrix3f:   return MFMatrix3f{};
  case X3DFieldType::MFMatrix4d:   return MFMatrix4d{};
  case X3DFieldType::MFMatrix4f:   return MFMatrix4f{};
  case X3DFieldType::MFNode:       return std::vector<std::shared_ptr<X3DNode>>{};
  case X3DFieldType::MFRotation:   return MFRotation{};
  case X3DFieldType::MFString:     return MFString{};
  case X3DFieldType::MFTime:       return MFTime{};
  case X3DFieldType::MFVec2d:      return MFVec2d{};
  case X3DFieldType::MFVec2f:      return MFVec2f{};
  case X3DFieldType::MFVec3d:      return MFVec3d{};
  case X3DFieldType::MFVec3f:      return MFVec3f{};
  case X3DFieldType::MFVec4d:      return MFVec4d{};
  case X3DFieldType::MFVec4f:      return MFVec4f{};
  case X3DFieldType::MFQuaternion: return MFQuaternion{};
  case X3DFieldType::SFEnum:       return std::string{};
  case X3DFieldType::MFEnum:       return std::vector<std::string>{};
  default:                          return {};
  }
}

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
                       const std::vector<AuthorFieldDecl> &decls) {
    if (!node) return;
    std::lock_guard<std::mutex> lock(mutex_);
    std::shared_ptr<NodeEntry> entry = entryFor(node.get(), node);
    for (const AuthorFieldDecl &decl : decls) addOne(entry, decl);
  }

  /** @brief Add a single lifetime-tracked author field (last-writer-wins). */
  void addAuthorField(const std::shared_ptr<const X3DNode> &node,
                      const AuthorFieldDecl &decl) {
    if (!node) return;
    std::lock_guard<std::mutex> lock(mutex_);
    addOne(entryFor(node.get(), node), decl);
  }

  /**
   * @brief Add author fields to a node the caller keeps alive (untracked).
   * @details The entry never expires on its own: the caller must guarantee the
   *          node outlives it, or erase()/clear() it. Prefer the shared_ptr
   *          overload wherever the node is shared-owned.
   */
  void addAuthorFields(const X3DNode &node,
                       const std::vector<AuthorFieldDecl> &decls) {
    std::lock_guard<std::mutex> lock(mutex_);
    std::shared_ptr<NodeEntry> entry = entryFor(&node, nullptr);
    for (const AuthorFieldDecl &decl : decls) addOne(entry, decl);
  }

  /** @brief Add a single untracked author field (see the vector overload). */
  void addAuthorField(const X3DNode &node, const AuthorFieldDecl &decl) {
    std::lock_guard<std::mutex> lock(mutex_);
    addOne(entryFor(&node, nullptr), decl);
  }

  /**
   * @brief The node's author FieldInfo list (empty if the node has none).
   * @details Returns by value (a copy) so callers can concatenate it onto the
   *          static fields() table without holding the store lock. The thunks in
   *          each FieldInfo reach the live value store through a weak_ptr, so
   *          the copy stays functional while the entry lives and inert after.
   */
  std::vector<FieldInfo> authorFields(const X3DNode &node) const {
    std::shared_ptr<NodeEntry> entry = find(&node);
    if (!entry) return {};
    std::lock_guard<std::mutex> lock(entry->mutex);
    auto infos = entry->infos;
    // Imported entries share values, not diagnostics. A copied writable view
    // attributes rejected writes to the store through which it was obtained,
    // just like setValue() on that store.
    for (auto &info : infos) {
      if (!info.set) continue;
      std::weak_ptr<NodeEntry> weak = entry;
      info.set = [weak, name = info.x3dName, drops = drops_](
                     X3DNode &node, const std::any &value) {
        if (auto e = weak.lock(); e && e->identity == &node)
          writeValue(*e, *drops, name, value);
      };
    }
    return infos;
  }

  /** @brief True if `node` has at least one author field. */
  bool hasAuthorFields(const X3DNode &node) const {
    std::shared_ptr<NodeEntry> entry = find(&node);
    if (!entry) return false;
    std::lock_guard<std::mutex> lock(entry->mutex);
    return !entry->infos.empty();
  }

  /**
   * @brief Read a boxed author-field value by (node, name).
   * @details Empty std::any if the node/name is unknown or the field is
   *          write-only (inputOnly carries no persistent value). This is the
   *          direct store read; the synthesized FieldInfo::get thunk reads the
   *          same per-entry value store.
   */
  std::any getValue(const X3DNode &node, const std::string &name) const {
    std::shared_ptr<NodeEntry> entry = find(&node);
    if (!entry) return {};
    return readValue(*entry, name);
  }

  /**
   * @brief Write a boxed author-field value by (node, name). No-op if unknown.
   * @details The direct store write; the synthesized FieldInfo::set thunk
   *          applies the same checks. Writing an inputOnly field is permitted
   *          (an inputOnly field's set thunk records the last received event
   *          value here even though it has no get). Read-only fields have no
   *          set thunk. The cascade publishes admitted Script outputs here.
   */
  void setValue(const X3DNode &node, const std::string &name, std::any value) {
    std::shared_ptr<NodeEntry> entry = find(&node);
    if (!entry) return;
    writeValue(*entry, *drops_, name, std::move(value));
  }

  /// Restore authored defaults and discard previous input and output events.
  void resetValues(const X3DNode &node) {
    std::shared_ptr<NodeEntry> entry = find(&node);
    if (!entry) return;
    std::lock_guard<std::mutex> lock(entry->mutex);
    entry->values = entry->initialValues;
  }

  /** @brief Drop this owner's view of `node`. Copies become inert when the
   *         final owner drops the entry, or the tracked node expires. */
  void erase(const X3DNode &node) {
    std::lock_guard<std::mutex> lock(mutex_);
    table_.erase(&node);
  }

  /// Adopt entries for the same imported nodes, preserving shared value identity.
  /// Removing a parent view never destroys fields retained by the child Scene.
  /// A conflicting live entry is an ownership error, not a last-writer-wins merge.
  /// Optional identity selection retains only a temporarily inactive subgraph.
  void importFrom(const DynamicFieldStore &source,
                  const std::unordered_set<const X3DNode *> *nodes = nullptr) {
    if (this == &source) return;
    std::scoped_lock lock(mutex_, source.mutex_);
    for (const auto &[node, entry] : source.table_) {
      if ((nodes && !nodes->count(node)) || stale(*entry)) continue;
      const auto found = table_.find(node);
      if (found != table_.end() && !stale(*found->second) &&
          found->second != entry)
        throw std::logic_error("conflicting author-field owners for one node");
    }
    for (const auto &[node, entry] : source.table_)
      if ((!nodes || nodes->count(node)) && !stale(*entry)) table_[node] = entry;
  }

  /** @brief Drop this owner's entries, leaving other owners intact. */
  void clear() {
    std::lock_guard<std::mutex> lock(mutex_);
    table_.clear();
    sweepAt_ = kMinSweep;
    drops_->store(0);
  }

  /// Counts rejected writes through setValue() and synthesized setters; clear() resets it.
  std::size_t typeMismatchDrops() const { return drops_->load(); }

  /** @brief Number of table entries, stale ones included (sweep diagnostics). */
  std::size_t entryCount() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return table_.size();
  }

private:
  /// Per-node state: the live value store + the synthesized FieldInfos. Held by
  /// shared_ptr in the table; the thunks hold a weak_ptr (a shared_ptr would
  /// form a cycle through `infos` and keep erased entries alive).
  struct NodeEntry {
    const X3DNode *identity = nullptr; ///< immutable identity, never dereferenced
    std::weak_ptr<const X3DNode> owner; ///< set for lifetime-tracked entries
    bool tracked = false;
    mutable std::mutex mutex;           ///< guards the fields below
    std::unordered_map<std::string, std::any> values;  ///< live boxed values
    std::unordered_map<std::string, std::any> initialValues; ///< authored defaults for reload
    std::unordered_map<std::string, std::size_t> declared; ///< name -> infos idx
    std::vector<FieldInfo> infos;                      ///< synthesized reflection
  };

  using DropCounter = std::atomic<std::size_t>;
  static constexpr std::size_t kMinSweep = 64;

  static bool staleLocked(const NodeEntry &entry) {
    return entry.tracked && entry.owner.expired();
  }

  static bool stale(const NodeEntry &entry) {
    std::lock_guard<std::mutex> lock(entry.mutex);
    return staleLocked(entry);
  }

  // Look up a live entry; a stale (node destroyed) entry reads as absent and is
  // dropped so a node reallocated at the same address starts clean.
  std::shared_ptr<NodeEntry> find(const X3DNode *node) const {
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = table_.find(node);
    if (it == table_.end()) return nullptr;
    if (stale(*it->second)) {
      table_.erase(it);
      return nullptr;
    }
    return it->second;
  }

  // Caller holds mutex_. `owner` null registers an untracked entry.
  std::shared_ptr<NodeEntry> entryFor(const X3DNode *node,
                                      const std::shared_ptr<const X3DNode> &owner) {
    auto it = table_.find(node);
    if (it != table_.end() && !stale(*it->second)) {
      std::lock_guard<std::mutex> entryLock(it->second->mutex);
      if (owner && !it->second->tracked) {
        it->second->owner = owner;
        it->second->tracked = true;
      }
      return it->second;
    }
    if (it != table_.end()) table_.erase(it);
    if (table_.size() >= sweepAt_) sweep();
    auto entry = std::make_shared<NodeEntry>();
    entry->identity = node;
    if (owner) {
      entry->owner = owner;
      entry->tracked = true;
    }
    table_.emplace(node, entry);
    return entry;
  }

  // Caller holds mutex_. Drop every stale entry; amortized by doubling the
  // threshold so steady-state insertion stays O(1).
  void sweep() {
    for (auto it = table_.begin(); it != table_.end();) {
      if (stale(*it->second)) it = table_.erase(it);
      else ++it;
    }
    sweepAt_ = std::max(kMinSweep, table_.size() * 2);
  }

  static std::any readValue(const NodeEntry &entry, const std::string &name) {
    std::lock_guard<std::mutex> lock(entry.mutex);
    if (staleLocked(entry)) return {};
    auto vIt = entry.values.find(name);
    return vIt == entry.values.end() ? std::any{} : vIt->second;
  }

  // Reject mismatched boxed types before storage; count drops for diagnostics.
  static void writeValue(NodeEntry &entry, DropCounter &drops,
                         const std::string &name, std::any value) {
    std::lock_guard<std::mutex> lock(entry.mutex);
    if (staleLocked(entry)) return;
    auto declIt = entry.declared.find(name);
    if (declIt == entry.declared.end()) return;
    if (!anyMatchesFieldType(value, entry.infos[declIt->second].type)) {
      ++drops;
      return;
    }
    entry.values[name] = std::move(value);
  }

  // Synthesize one FieldInfo obeying the reflection contract and seed its value.
  // Caller holds mutex_; takes the entry mutex itself.
  void addOne(const std::shared_ptr<NodeEntry> &entry,
              const AuthorFieldDecl &decl) {
    const bool readable =
        decl.access == AccessType::OutputOnly ||
        decl.access == AccessType::InputOutput ||
        decl.access == AccessType::InitializeOnly;
    const bool writable =
        decl.access == AccessType::InputOnly ||
        decl.access == AccessType::InputOutput;

    FieldInfo info;
    info.x3dName = decl.x3dName;
    info.type = decl.type;
    info.access = decl.access;
    std::weak_ptr<NodeEntry> weak = entry;
    const std::string name = decl.x3dName;
    if (readable) {
      info.get = [weak, name](const X3DNode &node) -> std::any {
        std::shared_ptr<NodeEntry> e = weak.lock();
        return e && e->identity == &node ? readValue(*e, name) : std::any{};
      };
    }
    if (writable) {
      info.set = [weak, name, drops = drops_](X3DNode &node,
                                              const std::any &value) {
        if (std::shared_ptr<NodeEntry> e = weak.lock(); e && e->identity == &node)
          writeValue(*e, *drops, name, value);
      };
    }

    std::lock_guard<std::mutex> lock(entry->mutex);
    // Seed the live value store. inputOnly/outputOnly start with no persistent
    // value (empty std::any); initializeOnly/inputOutput take the boxed default.
    if (decl.access == AccessType::InitializeOnly ||
        decl.access == AccessType::InputOutput) {
      entry->values[decl.x3dName] = decl.initialValue;
      entry->initialValues[decl.x3dName] = decl.initialValue;
    } else {
      entry->values[decl.x3dName] = std::any{};
      entry->initialValues.erase(decl.x3dName);
    }
    auto dIt = entry->declared.find(decl.x3dName);
    if (dIt != entry->declared.end()) {
      entry->infos[dIt->second] = std::move(info);  // last-writer-wins
    } else {
      entry->declared[decl.x3dName] = entry->infos.size();
      entry->infos.push_back(std::move(info));
    }
  }

  mutable std::mutex mutex_;
  mutable std::unordered_map<const X3DNode *, std::shared_ptr<NodeEntry>> table_;
  std::size_t sweepAt_ = kMinSweep;
  /// Drop count; shared with the set thunks, which may outlive a
  /// clear() of the table.
  std::shared_ptr<DropCounter> drops_ = std::make_shared<DropCounter>(0);
};

/**
 * Returns the generated fields and this owner's author fields.
 * In an older Script, an authored field can have the same name as a field
 * introduced in a later X3D edition. Its authored declaration owns that name.
 */
inline FieldTable effectiveFields(const X3DNode &node,
                                  const DynamicFieldStore &store) {
  FieldTable table = node.fields();  // copy of the static table
  std::vector<FieldInfo> author = store.authorFields(node);
  if (!author.empty() && node.nodeTypeName() == "Script") {
    std::erase_if(table, [&](const FieldInfo &generated) {
      return generated.since > core::X3DVersion{3, 0} &&
             std::ranges::any_of(author, [&](const FieldInfo &declared) {
               return declared.x3dName == generated.x3dName;
             });
    });
  }
  table.insert(table.end(), std::make_move_iterator(author.begin()),
               std::make_move_iterator(author.end()));
  return table;
}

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
      auto author = store.authorFields(node);
      for (FieldInfo &declared : author)
        if (match(declared)) return std::move(declared);
      if (std::ranges::any_of(author, [&](const FieldInfo &declared) {
            return declared.x3dName == info.x3dName;
          }))
        continue;
    }
    return info;
  }
  for (FieldInfo &info : store.authorFields(node))
    if (match(info)) return std::move(info);
  return std::nullopt;
}

/** findEffectiveField() for the field named `name`. */
inline std::optional<FieldInfo> findEffectiveField(const X3DNode &node,
                                                   const DynamicFieldStore &store,
                                                   std::string_view name) {
  return findEffectiveField(node, store,
                            [name](const FieldInfo &info) { return info.x3dName == name; });
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_DYNAMIC_FIELD_HPP
