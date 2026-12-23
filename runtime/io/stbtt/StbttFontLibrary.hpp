// stb_truetype loading of FontLibrary fonts (X3D 4.1 Text component).
// Font library headers stay private; see ADR-0025 and FontLibrary.hpp.
//
//   StbttFontLibrary fonts(builtinFaces, fetch, 64);   // 64: also bake an atlas
//   meshOptions.fontMetrics = fonts.metrics();          // stable across updates
//   ...each frame, after delta():
//   if (fonts.update(extractor.fontLibraries())) extractor.invalidateText();
#ifndef X3D_RUNTIME_IO_STBTT_STBTT_FONT_LIBRARY_HPP
#define X3D_RUNTIME_IO_STBTT_STBTT_FONT_LIBRARY_HPP

#include "AssetResolver.hpp"     // ResourceResolver, ResourceDiagnostic
#include "FontLibrary.hpp"       // FontLibraryDesc
#include "FontMetrics.hpp"
#include "StbttFontMetrics.hpp"  // FontFaceMap, FontFaces
#include "StbttGlyphAtlas.hpp"   // GlyphAtlas

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace x3d::runtime::io::stbtt {

class StbttFontLibrary {
public:
  /// `builtin` maps families such as SERIF/SANS/TYPEWRITER to font files, as
  /// for makeStbttFontMetrics. `fetch` reads a FontLibrary's url candidates
  /// (AssetKind::Font); a null resolver leaves every library loading.
  /// `atlasEmPx` > 0 also bakes a glyph atlas (makeStbttFaceAtlas) at that
  /// resolution, and metrics() then carries its UVs.
  StbttFontLibrary(FontFaceMap builtin, x3d::runtime::extract::ResourceResolver fetch,
                   int atlasEmPx = 0);

  /// Load the fonts `libraries` name (SceneExtractor::fontLibraries()). A
  /// library keeps its result until its description changes; one still
  /// loading is asked again on each call. Returns true when the fonts that
  /// metrics() serves changed: the caller then lays Text out again
  /// (SceneExtractor::invalidateText()) and, with an atlas, uploads atlas().
  bool update(const std::vector<x3d::runtime::extract::FontLibraryDesc> &libraries);

  /// Glyph metrics over the library fonts, then the builtin ones; the first
  /// font for a (family, style) wins. A family a library's `family` names while
  /// its font is loading answers Pending. The function stays valid and follows
  /// later updates, so it must not run while another thread calls update().
  x3d::runtime::extract::FontMetrics metrics() const;

  /// The current atlas (empty without `atlasEmPx`); `atlasRevision()` changes
  /// with it.
  const GlyphAtlas &atlas() const;
  std::uint64_t atlasRevision() const;

  /// The families the loaded libraries provide: each `family` alias and each
  /// family name read from the font files.
  std::vector<std::string> families() const;

  /// One report per library whose candidates all failed (Unresolved) or whose
  /// bytes are not a font (Malformed).
  std::vector<x3d::runtime::extract::ResourceDiagnostic> diagnostics() const;

private:
  struct State;
  std::shared_ptr<State> state_;
};

}  // namespace x3d::runtime::io::stbtt

#endif  // X3D_RUNTIME_IO_STBTT_STBTT_FONT_LIBRARY_HPP
