// NativeMemory.hpp: the bytes a scene's Scripts make the host hold outside
// their own heaps: large field values they write, nodes they create, names and
// metadata they add. One script string can back a million array elements, so
// ScriptEngine's heap cap does not bound the values converted from it.
#ifndef X3D_RUNTIME_SCRIPT_NATIVE_MEMORY_HPP
#define X3D_RUNTIME_SCRIPT_NATIVE_MEMORY_HPP

#include "X3DFieldAddress.hpp"

#include <any>
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>

namespace x3d::runtime {

/// Shared by every SaiContext of a ScriptSystem. A field is charged for the
/// last value a Script wrote to it, so rewriting it costs nothing more.
class NativeMemory {
public:
  static constexpr std::size_t kDefaultLimit = std::size_t{512} << 20;
  /// A value of at most this many bytes is not charged.
  static constexpr std::size_t kSmallValue = 256;
  /// The charge for one created node.
  static constexpr std::size_t kNodeBytes = 1024;

  void setLimit(std::size_t bytes) { limit_ = bytes; }
  std::size_t limit() const { return limit_; }
  std::size_t used() const { return used_; }

  /// Approximate bytes of a boxed field value.
  static std::size_t bytesOf(const std::any &value);

  /// Charge what `field` of `node` holds after a write of `bytes`. The charge
  /// ends when `owner` expires; a null owner means it is not known.
  /// Throws std::length_error, changing nothing, when the limit is passed.
  void chargeField(X3DNode *node, const std::shared_ptr<X3DNode> &owner, const std::string &field,
                   std::size_t bytes);
  /// Charge a named entry that is no node's field (a DEF name, a <meta>).
  void chargeEntry(const std::string &key, std::size_t bytes) { chargeField(nullptr, nullptr, key, bytes); }
  /// What a name table entry costs: over kSmallValue, so each one counts.
  static std::size_t nameBytes(const std::string &name) { return kSmallValue + 2 * name.size() + 1; }
  void releaseEntry(const std::string &key);

  /// Charge `bytes` until release(bytes). Throws as chargeField does.
  void charge(std::size_t bytes);
  void release(std::size_t bytes) { used_ -= bytes; }

private:
  struct Held {
    std::size_t bytes = 0;
    std::weak_ptr<X3DNode> owner;
    bool owned = false;
  };
  bool fits(std::size_t growth);

  std::size_t limit_ = kDefaultLimit;
  std::size_t used_ = 0;
  std::unordered_map<FieldAddress, Held> fields_;
};

/// Bytes charged to an account until this goes. A copy starts at zero: what
/// they paid for is counted once.
class NativeCharge {
public:
  NativeCharge() = default;
  NativeCharge(const NativeCharge &other) : memory_(other.memory_) {}
  NativeCharge &operator=(const NativeCharge &) = delete;
  ~NativeCharge() { memory_->release(bytes_); }

  NativeMemory &memory() const { return *memory_; }
  /// Move the charge to another account.
  void setMemory(std::shared_ptr<NativeMemory> memory) {
    memory->charge(bytes_);
    memory_->release(bytes_);
    memory_ = std::move(memory);
  }
  void add(std::size_t bytes) {
    memory_->charge(bytes);
    bytes_ += bytes;
  }

private:
  std::shared_ptr<NativeMemory> memory_ = std::make_shared<NativeMemory>();
  std::size_t bytes_ = 0;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCRIPT_NATIVE_MEMORY_HPP
