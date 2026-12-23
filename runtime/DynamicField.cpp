#include "DynamicField.hpp"

#include <algorithm>
#include <iterator>
#include <stdexcept>
#include <utility>

namespace x3d::runtime {

bool anyMatchesFieldType(const std::any &value, X3DFieldType type) {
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

std::any fieldTypeDefault(X3DFieldType type) {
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

/// Per-node state: the live value store + the synthesized FieldInfos. Held by
/// shared_ptr in the table; the thunks hold a weak_ptr (a shared_ptr would
/// form a cycle through `infos` and keep erased entries alive).
struct DynamicFieldStore::NodeEntry {
  const X3DNode *identity = nullptr; ///< immutable identity, never dereferenced
  std::weak_ptr<const X3DNode> owner; ///< set for lifetime-tracked entries
  bool tracked = false;
  mutable std::mutex mutex;           ///< guards the fields below
  std::unordered_map<std::string, std::any> values;  ///< live boxed values
  std::unordered_map<std::string, std::any> initialValues; ///< authored defaults for reload
  std::unordered_map<std::string, std::size_t> declared; ///< name -> infos idx
  std::vector<FieldInfo> infos;                      ///< synthesized reflection
  /// authorFieldList() as the store counting in `listDrops` last built it.
  std::shared_ptr<const std::vector<FieldInfo>> list;
  std::shared_ptr<DropCounter> listDrops;
};

DynamicFieldStore::DynamicFieldStore() : drops_(std::make_shared<DropCounter>(0)) {}

DynamicFieldStore::~DynamicFieldStore() = default;

void DynamicFieldStore::addAuthorFields(const std::shared_ptr<const X3DNode> &node,
                                        const std::vector<AuthorFieldDecl> &decls) {
  if (!node) return;
  std::lock_guard<std::mutex> lock(mutex_);
  std::shared_ptr<NodeEntry> entry = entryFor(node.get(), node);
  for (const AuthorFieldDecl &decl : decls) addOne(entry, decl);
}

void DynamicFieldStore::addAuthorField(const std::shared_ptr<const X3DNode> &node,
                                       const AuthorFieldDecl &decl) {
  if (!node) return;
  std::lock_guard<std::mutex> lock(mutex_);
  addOne(entryFor(node.get(), node), decl);
}

void DynamicFieldStore::addAuthorFields(const X3DNode &node,
                                        const std::vector<AuthorFieldDecl> &decls) {
  std::lock_guard<std::mutex> lock(mutex_);
  std::shared_ptr<NodeEntry> entry = entryFor(&node, nullptr);
  for (const AuthorFieldDecl &decl : decls) addOne(entry, decl);
}

void DynamicFieldStore::addAuthorField(const X3DNode &node, const AuthorFieldDecl &decl) {
  std::lock_guard<std::mutex> lock(mutex_);
  addOne(entryFor(&node, nullptr), decl);
}

std::vector<FieldInfo> DynamicFieldStore::authorFields(const X3DNode &node) const {
  return *authorFieldList(node);
}

std::shared_ptr<const std::vector<FieldInfo>>
DynamicFieldStore::authorFieldList(const X3DNode &node) const {
  static const auto none = std::make_shared<const std::vector<FieldInfo>>();
  std::shared_ptr<NodeEntry> entry = find(&node);
  if (!entry) return none;
  std::lock_guard<std::mutex> lock(entry->mutex);
  if (entry->list && entry->listDrops == drops_) return entry->list;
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
  entry->list = std::make_shared<const std::vector<FieldInfo>>(std::move(infos));
  entry->listDrops = drops_;
  return entry->list;
}

bool DynamicFieldStore::hasAuthorFields(const X3DNode &node) const {
  std::shared_ptr<NodeEntry> entry = find(&node);
  if (!entry) return false;
  std::lock_guard<std::mutex> lock(entry->mutex);
  return !entry->infos.empty();
}

std::any DynamicFieldStore::getValue(const X3DNode &node, const std::string &name) const {
  std::shared_ptr<NodeEntry> entry = find(&node);
  if (!entry) return {};
  return readValue(*entry, name);
}

void DynamicFieldStore::setValue(const X3DNode &node, const std::string &name, std::any value) {
  std::shared_ptr<NodeEntry> entry = find(&node);
  if (!entry) return;
  writeValue(*entry, *drops_, name, std::move(value));
}

void DynamicFieldStore::resetValues(const X3DNode &node) {
  std::shared_ptr<NodeEntry> entry = find(&node);
  if (!entry) return;
  std::lock_guard<std::mutex> lock(entry->mutex);
  entry->values = entry->initialValues;
}

void DynamicFieldStore::erase(const X3DNode &node) {
  std::lock_guard<std::mutex> lock(mutex_);
  table_.erase(&node);
}

void DynamicFieldStore::importFrom(const DynamicFieldStore &source,
                                   const std::unordered_set<const X3DNode *> *nodes) {
  if (this == &source) return;
  std::scoped_lock lock(mutex_, source.mutex_);
  for (const auto &[node, entry] : source.table_) {
    if ((nodes && !nodes->count(node)) || stale(*entry)) continue;
    const auto found = table_.find(node);
    if (found != table_.end() && !stale(*found->second) &&
        found->second != entry)
      throw std::logic_error("conflicting author-field owners for one node");
  }
  if (table_.size() >= sweepAt_) sweep();
  for (const auto &[node, entry] : source.table_)
    if ((!nodes || nodes->count(node)) && !stale(*entry)) table_[node] = entry;
}

void DynamicFieldStore::clear() {
  std::lock_guard<std::mutex> lock(mutex_);
  table_.clear();
  sweepAt_ = kMinSweep;
  drops_->store(0);
}

std::size_t DynamicFieldStore::typeMismatchDrops() const { return drops_->load(); }

void DynamicFieldStore::forEachHeldNode(
    const X3DNode &node, const std::function<void(const std::shared_ptr<X3DNode> &)> &visit) const {
  const auto entry = find(&node);
  if (!entry) return;
  std::lock_guard<std::mutex> lock(entry->mutex);
  for (const auto *values : {&entry->values, &entry->initialValues})
    for (const auto &[_, value] : *values) {
      if (const auto *one = std::any_cast<SFNode>(&value); one && *one) visit(*one);
      if (const auto *list = std::any_cast<MFNode>(&value))
        for (const auto &child : *list)
          if (child) visit(child);
    }
}

std::size_t DynamicFieldStore::entryCount() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return table_.size();
}

bool DynamicFieldStore::hasNodeFields() const {
  std::lock_guard<std::mutex> lock(mutex_);
  for (const auto &[node, entry] : table_) {
    std::lock_guard<std::mutex> entryLock(entry->mutex);
    for (const auto &info : entry->infos)
      if (info.isNode()) return true;
  }
  return false;
}

bool DynamicFieldStore::staleLocked(const NodeEntry &entry) {
  return entry.tracked && entry.owner.expired();
}

bool DynamicFieldStore::stale(const NodeEntry &entry) {
  std::lock_guard<std::mutex> lock(entry.mutex);
  return staleLocked(entry);
}

// Look up a live entry; a stale (node destroyed) entry reads as absent and is
// dropped so a node reallocated at the same address starts clean.
std::shared_ptr<DynamicFieldStore::NodeEntry> DynamicFieldStore::find(const X3DNode *node) const {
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
std::shared_ptr<DynamicFieldStore::NodeEntry>
DynamicFieldStore::entryFor(const X3DNode *node, const std::shared_ptr<const X3DNode> &owner) {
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
void DynamicFieldStore::sweep() {
  for (auto it = table_.begin(); it != table_.end();) {
    if (stale(*it->second)) it = table_.erase(it);
    else ++it;
  }
  sweepAt_ = std::max(kMinSweep, table_.size() * 2);
}

std::any DynamicFieldStore::readValue(const NodeEntry &entry, const std::string &name) {
  std::lock_guard<std::mutex> lock(entry.mutex);
  if (staleLocked(entry)) return {};
  auto vIt = entry.values.find(name);
  return vIt == entry.values.end() ? std::any{} : vIt->second;
}

// Reject mismatched boxed types before storage; count drops for diagnostics.
void DynamicFieldStore::writeValue(NodeEntry &entry, DropCounter &drops,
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
void DynamicFieldStore::addOne(const std::shared_ptr<NodeEntry> &entry,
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
  entry->list.reset();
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

FieldTable effectiveFields(const X3DNode &node,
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

std::optional<FieldInfo> findEffectiveField(const X3DNode &node,
                                            const DynamicFieldStore &store,
                                            std::string_view name) {
  return findEffectiveField(node, store,
                            [name](const FieldInfo &info) { return info.x3dName == name; });
}

} // namespace x3d::runtime
