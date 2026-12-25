// Which file each Text and FontLibrary of a scene comes from (ISO/IEC 19775-1
// 4.1 draft §15.4.1: FontLibrary fonts are scoped to their model; a scene sees
// those of its Inlines, and an Inline does not see those of its parent).
#ifndef X3D_RUNTIME_SCENE_FONT_SCOPES_HPP
#define X3D_RUNTIME_SCENE_FONT_SCOPES_HPP

#include "FontMetrics.hpp"
#include "X3DScene.hpp"

#include <unordered_map>
#include <vector>

namespace x3d::runtime {

/// The file that an InlineGeometry of `scene` took `geometry` from, or null.
const Scene *geometrySource(const Scene &scene, const X3DNode *geometry);

class FontScopes {
public:
  /// Read the files that the scene's Inlines hold. A file keeps its number for
  /// as long as it stays loaded. The numbers matter only to a scene with a
  /// FontLibrary, so a caller that knows there is none can pass false.
  void rebuild(const Scene &scene, bool hasLibraries = true);

  /// The file that holds `node`: 0 is the main world.
  extract::FontScope of(const X3DNode *node) const;

  /// The files whose Text can use a FontLibrary in the file `scope`: that file,
  /// then each one around it, out to the main world.
  std::vector<extract::FontScope> usersOf(extract::FontScope scope) const;

private:
  std::unordered_map<const X3DNode *, extract::FontScope> numbers_; // by Inline
  std::unordered_map<const X3DNode *, extract::FontScope> files_;   // by node
  std::unordered_map<extract::FontScope, extract::FontScope> parents_;
  extract::FontScope last_ = 0;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_FONT_SCOPES_HPP
