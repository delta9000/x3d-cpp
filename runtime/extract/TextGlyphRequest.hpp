// The glyphs that Text nodes need, for a host that builds its atlas ahead.
#ifndef X3D_RUNTIME_EXTRACT_TEXT_GLYPH_REQUEST_HPP
#define X3D_RUNTIME_EXTRACT_TEXT_GLYPH_REQUEST_HPP

#include "CoreTypes.hpp"
#include "FontMetrics.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace x3d::runtime { class Scene; }

namespace x3d::runtime::extract {

struct TextGlyphRequest {
  const X3DNode *node = nullptr;         ///< Borrowed Text node identity.
  std::vector<std::string> families;     ///< FontStyle.family fallback list.
  std::string style;                     ///< Effective FontStyle.style.
  std::string resolvedFamily;            ///< Family used in FontKey.
  std::string language{};                ///< FontStyle.language, as FontKey::language.
  FontScope scope = 0;                   ///< The file that holds it, as FontKey::scope.
  std::vector<std::uint32_t> codepoints; ///< Unique, in first appearance order.
};

/// Read the current glyph request for one Text node. Returns nullopt for other
/// node types. Pass the extraction FontMetrics for the same family support
/// probes. With no backend, selection matches the default monospace stub.
/// `scope` is the file that holds the Text (X3DExecutionContext::fontScopeOf).
std::optional<TextGlyphRequest>
textGlyphRequest(const X3DNode &node, const FontMetrics &fontMetrics = {}, FontScope scope = 0);

/// Collect one request per reachable Text in forEachNode order, including
/// inactive branches. Keep the scene stable while collecting requests.
std::vector<TextGlyphRequest>
textGlyphRequests(const Scene &scene, const FontMetrics &fontMetrics = {});

} // namespace x3d::runtime::extract

#endif
