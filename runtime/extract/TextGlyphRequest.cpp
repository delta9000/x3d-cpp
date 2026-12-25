#include "TextGlyphRequest.hpp"

#include "FontScopes.hpp"
#include "GeometryBounds.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/Text.hpp"

#include <unordered_set>
#include <utility>

namespace x3d::runtime::extract {

std::optional<TextGlyphRequest>
textGlyphRequest(const X3DNode &node, const FontMetrics &fontMetrics, FontScope scope) {
  if (!dynamic_cast<const x3d::nodes::Text *>(&node)) return std::nullopt;

  using geombounds::readFontStyleParams;
  using geombounds::readTextParams;
  using geombounds::utf8ToCodepoints;

  TextGlyphRequest request;
  request.node = &node;
  request.scope = scope;
  request.language = readFontStyleParams(node, request.resolvedFamily, request.style,
                                         &request.families)
                         .language;
  request.resolvedFamily = resolveFontFamily(
      request.families, request.style, fontMetrics, kFontFamilyProbe,
      request.language, &node, scope);

  std::unordered_set<std::uint32_t> seen;
  for (const auto &line : readTextParams(node).strings) {
    for (std::uint32_t codepoint : utf8ToCodepoints(line)) {
      if (seen.insert(codepoint).second) request.codepoints.push_back(codepoint);
    }
  }
  return request;
}

std::vector<TextGlyphRequest>
textGlyphRequests(const Scene &scene, const FontMetrics &fontMetrics) {
  std::vector<TextGlyphRequest> requests;
  FontScopes scopes;
  scopes.rebuild(scene);
  runtime::detail::forEachNode(scene, [&](const X3DNode *node) {
    if (auto request = textGlyphRequest(*node, fontMetrics, scopes.of(node)))
      requests.push_back(std::move(*request));
  });
  return requests;
}

} // namespace x3d::runtime::extract
