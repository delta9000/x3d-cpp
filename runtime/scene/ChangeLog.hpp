// A bounded log of the nodes that changed at each revision of a scene index,
// so a cache built at an older revision can refresh only what they touch.
#ifndef X3D_RUNTIME_CHANGE_LOG_HPP
#define X3D_RUNTIME_CHANGE_LOG_HPP

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {

class ChangeLog {
public:
  static constexpr std::size_t kCapacity = 8192;

  /// `node` changes what a reader at any revision before `revision` cached.
  void add(std::uint64_t revision, const x3d::nodes::X3DNode *node) {
    if (entries_.size() == kCapacity) reset(entries_.back().revision);
    entries_.push_back({revision, node});
  }

  /// Something changed that the log cannot name: readers before `revision`
  /// have to refresh everything.
  void reset(std::uint64_t revision) {
    floor_ = revision;
    entries_.clear();
  }

  /// Like since(), but only ask whether the reader might need a refresh.
  bool changedSince(std::uint64_t revision) const {
    return revision < floor_ || (!entries_.empty() && entries_.back().revision > revision);
  }

  /// Visit the nodes changed after `revision`. False when the log no longer
  /// reaches that far back. Visited pointers are keys only: a node may be gone.
  template <class Visit> bool since(std::uint64_t revision, Visit &&visit) const {
    if (revision < floor_) return false;
    auto it = std::upper_bound(entries_.begin(), entries_.end(), revision,
        [](std::uint64_t value, const Entry &entry) { return value < entry.revision; });
    for (; it != entries_.end(); ++it) visit(it->node);
    return true;
  }

private:
  struct Entry {
    std::uint64_t revision;
    const x3d::nodes::X3DNode *node;
  };
  std::vector<Entry> entries_;
  std::uint64_t floor_ = 0;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_CHANGE_LOG_HPP
