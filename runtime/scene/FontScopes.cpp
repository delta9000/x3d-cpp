#include "FontScopes.hpp"

#include "RecursionLimits.hpp"

#include <cstddef>
#include <utility>

namespace x3d::runtime {

using extract::FontScope;

void FontScopes::rebuild(const Scene &scene, bool hasLibraries) {
  files_.clear();
  parents_.clear();
  if (!hasLibraries) return;
  auto known = std::exchange(numbers_, {});
  // The scene lists every loaded Inline and InlineGeometry, nested ones too.
  for (const auto &[inl, file] : scene.expandedInlineScenes) {
    if (!inl || !file) continue;
    const auto old = known.find(inl.get());
    numbers_.emplace(inl.get(), old == known.end() ? ++last_ : old->second);
  }
  std::size_t visits = 0;
  for (const auto &entry : scene.expandedInlineScenes) {
    const auto &inl = entry.first; // Clang 14 captures no structured binding.
    const auto &file = entry.second;
    if (!inl || !file) continue;
    const FontScope scope = numbers_.at(inl.get());
    // An Inline's own nodes, without the content of the Inlines among them.
    auto visit = [&](auto &&self, const std::shared_ptr<X3DNode> &node, std::size_t depth) -> void {
      if (!node || depth >= kMaxNestingDepth || visits >= kMaxGraphWalkVisits) return;
      ++visits;
      // The geometry in an InlineGeometry's place is from that node's file.
      if (const auto geometry = scene.expandedInlines.find(node.get());
          geometry != scene.expandedInlines.end() && geometry->second != inl) {
        files_.try_emplace(geometry->second.get(), scope);
        return;
      }
      if (!files_.try_emplace(node.get(), scope).second) return;
      forEachChildNode(*node, [&](const auto &, const std::shared_ptr<X3DNode> &child) {
        self(self, child, depth + 1);
      });
    };
    for (const auto &root : file->rootNodes) visit(visit, root, 0);
  }
  for (const auto &[inl, scope] : numbers_) parents_.emplace(scope, of(inl));
}

FontScope FontScopes::of(const X3DNode *node) const {
  if (files_.empty()) return 0;
  const auto found = files_.find(node);
  return found == files_.end() ? 0 : found->second;
}

std::vector<FontScope> FontScopes::usersOf(FontScope scope) const {
  std::vector<FontScope> out;
  for (std::size_t depth = 0; scope && depth < kMaxNestingDepth; ++depth) {
    out.push_back(scope);
    const auto parent = parents_.find(scope);
    scope = parent == parents_.end() ? 0 : parent->second;
  }
  out.push_back(0);
  return out;
}

} // namespace x3d::runtime
