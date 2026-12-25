// FontLibrary.hpp — the fonts a scene's FontLibrary nodes add (ISO/IEC
// 19775-1 v4.1 Text component, FontLibrary). namespace x3d::runtime::extract.
//
// The SDK opens no font file (ADR-0025): SceneExtractor::fontLibraries() lists
// each FontLibrary with its authored url candidates and base url, and the
// consumer's font backend fetches and registers them (the stb_truetype backend
// does this in StbttFontLibrary). A registered font serves FontStyle.family
// values that name its family, or the FontLibrary's `family` alias, through the
// FontMetrics seam, for Text in its own file and in the files around it. While a font is loading the backend answers Pending, so Text
// that names it is laid out again when it arrives.
#ifndef X3D_RUNTIME_EXTRACT_FONT_LIBRARY_HPP
#define X3D_RUNTIME_EXTRACT_FONT_LIBRARY_HPP

#include "FieldRead.hpp"
#include "FontMetrics.hpp"
#include "FontScopes.hpp"
#include "RecursionLimits.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/FontLibrary.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

namespace x3d::runtime::extract {

// One FontLibrary whose `load` is TRUE.
struct FontLibraryDesc {
  const x3d::nodes::X3DNode *node = nullptr;
  std::string family;            // the alias; empty: only the file's own family names
  std::vector<std::string> urls; // authored candidates, in order (ADR-0079)
  std::string baseUrl;           // directory of the document that authored `url`
  // §9.3.2 autoRefresh: refreshes of this FontLibrary so far
  // (UrlRefreshSystem::generation). A change makes the descriptor differ, so
  // the font backend fetches the file again.
  std::uint64_t refreshGeneration = 0;
  // §15.4.1: the files whose Text can use the font, as FontKey::scope numbers
  // them. Those of the file that holds the FontLibrary and of each file around
  // it, out to the main world (0). A scene uses the fonts of its Inlines; an
  // Inline does not see those of its parent.
  std::vector<FontScope> scopes{0};

  bool operator==(const FontLibraryDesc &) const = default;
};

// Every FontLibrary reachable from the scene roots (any SFNode/MFNode field,
// RenderedTexture scenes included), in depth-first discovery order, with those
// of each file an InlineGeometry took its geometry from: the rest of that file
// is not placed, but the geometry's Text uses its fonts. A family two libraries
// both provide is served by the first.
inline std::vector<const x3d::nodes::X3DNode *> collectFontLibraries(const Scene &scene) {
  std::vector<const x3d::nodes::X3DNode *> out;
  std::unordered_set<const x3d::nodes::X3DNode *> seen;
  std::size_t visits = 0;
  const bool authorNodes = scene.authorFields && scene.authorFields->hasNodeFields();
  auto visit = [&](auto &&self, const Scene &file, const x3d::nodes::X3DNode *n, std::size_t depth) -> void {
    if (!n || depth >= x3d::kMaxNestingDepth || !seen.insert(n).second ||
        ++visits > x3d::kMaxGraphWalkVisits)
      return;
    if (dynamic_cast<const x3d::nodes::FontLibrary *>(n)) out.push_back(n);
    forEachSceneChild(file.expandedInlineScenes, *n, [&](const x3d::core::FieldInfo &,
                             const std::shared_ptr<x3d::nodes::X3DNode> &c) {
      self(self, file, c.get(), depth + 1);
    });
    if (authorNodes)
      forEachShaderFieldNode(*scene.authorFields, *n, [&](const std::shared_ptr<x3d::nodes::X3DNode> &c) {
        self(self, file, c.get(), depth + 1);
      });
    // That file can have taken the geometry from another one in turn.
    const Scene *source = geometrySource(file, n);
    for (std::size_t files = depth; source && files < x3d::kMaxNestingDepth; ++files) {
      for (const auto &root : source->rootNodes) self(self, *source, root.get(), files + 1);
      source = geometrySource(*source, n);
    }
  };
  for (const auto &root : scene.rootNodes) visit(visit, scene, root.get(), 0);
  return out;
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_FONT_LIBRARY_HPP
