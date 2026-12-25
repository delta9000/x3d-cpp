#include "FontScopes.hpp"

#include "InlineExpand.hpp"
#include "RecursionLimits.hpp"

#include <cstddef>
#include <memory>
#include <unordered_set>
#include <utility>

namespace x3d::runtime {

using extract::FontScope;

const Scene *geometrySource(const Scene &scene, const X3DNode *geometry) {
  const auto placed = scene.expandedInlines.find(const_cast<X3DNode *>(geometry)); // a map key only
  if (placed == scene.expandedInlines.end()) return nullptr;
  const auto file = scene.expandedInlineScenes.find(placed->second);
  return file == scene.expandedInlineScenes.end() ? nullptr : file->second.get();
}

void FontScopes::rebuild(const Scene &scene, bool hasLibraries) {
  files_.clear();
  parents_.clear();
  if (!hasLibraries) return;
  auto known = std::exchange(numbers_, {});
  // The scene lists every loaded Inline and InlineGeometry, nested ones too,
  // except those in the part of an InlineGeometry's file that is not placed.
  // That file lists them, and an InlineGeometry that is the geometry the file gives.
  struct File {
    const Scene *in; // the scene that lists it
    std::shared_ptr<X3DNode> inl;
    const Scene *content;
  };
  std::vector<File> files;
  std::unordered_set<const Scene *> listed;
  const auto list = [&](const Scene &in) {
    if (!listed.insert(&in).second) return;
    std::unordered_set<const X3DNode *> placed;
    for (const auto &[geometry, original] : in.expandedInlines) placed.insert(original.get());
    for (const auto &[inl, file] : in.expandedInlineScenes) {
      if (!inl || !file || numbers_.contains(inl.get()) ||
          (inline_detail::isInlineGeometry(inl.get()) && !placed.contains(inl.get())))
        continue;
      const auto old = known.find(inl.get());
      numbers_.emplace(inl.get(), old == known.end() ? ++last_ : old->second);
      files.push_back({&in, inl, file.get()});
    }
  };
  list(scene);
  for (std::size_t i = 0; i < files.size(); ++i)
    if (inline_detail::isInlineGeometry(files[i].inl.get())) list(*files[i].content);
  std::size_t visits = 0;
  for (const auto &[in, inl, file] : files) {
    const Scene *const around = in, *const content = file;
    const X3DNode *const site = inl.get(); // Clang 14 captures no structured binding.
    const FontScope scope = numbers_.at(site);
    // An Inline's own nodes, without the content of the Inlines among them.
    auto visit = [&](auto &&self, const std::shared_ptr<X3DNode> &node, std::size_t depth) -> void {
      if (!node || depth >= kMaxNestingDepth || visits >= kMaxGraphWalkVisits) return;
      ++visits;
      // The geometry in an InlineGeometry's place is from that node's file.
      for (const Scene *lists : {content, around})
        if (const auto geometry = lists->expandedInlines.find(node.get());
            geometry != lists->expandedInlines.end() && geometry->second.get() != site) {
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
