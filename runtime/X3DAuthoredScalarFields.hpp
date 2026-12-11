#ifndef X3D_RUNTIME_AUTHORED_SCALAR_FIELDS_HPP
#define X3D_RUNTIME_AUTHORED_SCALAR_FIELDS_HPP

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {

// Field presence belongs to a node's shared identity, not its address: a
// temporary node may be destroyed and a later node may reuse that address.
// Weak keys keep the marks queryable while the graph owns the node without
// extending the graph's lifetime.
class AuthoredScalarFields {
public:
  void record(const std::shared_ptr<nodes::X3DNode> &node,
              const std::string &field) {
    if (node && !field.empty()) {
      names_.insert(field);
      nameLengths_ |= lengthBit(field);
      auto [entry, inserted] = fields_.try_emplace(node, field);
      if (!inserted && entry->second.first != field)
        entry->second.additional.insert(field);
    }
  }

  bool contains(const std::shared_ptr<nodes::X3DNode> &node,
                const std::string &field) const {
    if (!node || !(nameLengths_ & lengthBit(field)) || !names_.contains(field))
      return false;
    const auto it = fields_.find(node);
    return it != fields_.end() &&
           (it->second.first == field || it->second.additional.contains(field));
  }

  void copyClonesTo(
      const std::unordered_map<const nodes::X3DNode *,
                               std::shared_ptr<nodes::X3DNode>> &clones,
      AuthoredScalarFields &destination) const {
    for (const auto &[weakNode, names] : fields_) {
      const auto source = weakNode.lock();
      if (!source) continue;
      const auto clone = clones.find(source.get());
      if (clone == clones.end()) continue;
      destination.record(clone->second, names.first);
      for (const auto &field : names.additional)
        destination.record(clone->second, field);
    }
  }

private:
  // A node with one authored scalar needs only its owner-tree entry.
  struct Names {
    explicit Names(const std::string &field) : first(field) {}
    std::string first;
    std::unordered_set<std::string> additional;
  };
  // Validation probes every reflected scalar. Reject absent lengths before
  // comparing names. Lengths that share a bit still get the exact name check.
  static std::uint64_t lengthBit(const std::string &field) {
    return std::uint64_t{1} << (field.size() % 64);
  }
  std::uint64_t nameLengths_ = 0;
  std::unordered_set<std::string> names_;
  std::map<std::weak_ptr<nodes::X3DNode>, Names, std::owner_less<>> fields_;
};

} // namespace x3d::runtime

#endif
