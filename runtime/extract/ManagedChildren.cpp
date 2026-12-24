#include "ManagedChildren.hpp"

#include "RuntimeSession.hpp"

#include <algorithm>
#include <unordered_set>

namespace x3d::runtime {

void ManagedChildren::show(RuntimeSession &session, X3DNode &parent, std::span<const Entry> entries) {
  std::unordered_set<const void *> wanted, present;
  for (const auto &entry : entries) wanted.insert(entry.key.get());
  for (std::size_t i = 0; i < shown_.size();) {
    auto &[key, nodes] = shown_[i];
    if (wanted.contains(key.get())) {
      present.insert(key.get());
      ++i;
      continue;
    }
    for (; !nodes.empty(); nodes.pop_back()) {
      const auto children = session.childNodes(&parent, "children");
      // The host or a Script may have taken it out.
      if (const auto at = std::ranges::find(children, nodes.back()); at != children.end())
        (void)session.removeNode(&parent, "children", static_cast<std::size_t>(at - children.begin()));
    }
    shown_.erase(shown_.begin() + static_cast<std::ptrdiff_t>(i));
  }
  for (const auto &entry : entries) {
    if (!present.insert(entry.key.get()).second) continue;
    auto made = session.createNodes(entry.make());
    auto &nodes = shown_.emplace_back(entry.key, MFNode{}).second;
    for (auto &node : made) {
      session.insertNode(&parent, "children", static_cast<std::size_t>(-1), node);
      nodes.push_back(std::move(node));
    }
  }
}

} // namespace x3d::runtime
