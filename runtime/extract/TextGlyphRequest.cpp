#include "x3d/extract.hpp"

#include "GeometryBounds.hpp"
#include "x3d/nodes/Text.hpp"

#include <unordered_set>
#include <utility>

namespace x3d::sdk {

std::optional<TextGlyphRequest>
textGlyphRequest(const X3DNode &node, const FontMetrics &fontMetrics) {
  if (!dynamic_cast<const x3d::nodes::Text *>(&node)) return std::nullopt;

  using x3d::runtime::geombounds::readFontStyleParams;
  using x3d::runtime::geombounds::readTextParams;
  using x3d::runtime::geombounds::utf8ToCodepoints;

  TextGlyphRequest request;
  request.node = &node;
  request.language = readFontStyleParams(node, request.resolvedFamily, request.style,
                                         &request.families)
                         .language;
  request.resolvedFamily = x3d::runtime::extract::resolveFontFamily(
      request.families, request.style, fontMetrics, x3d::runtime::extract::kFontFamilyProbe,
      request.language);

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
  forEachNode(scene, [&](const X3DNode *node) {
    if (auto request = textGlyphRequest(*node, fontMetrics))
      requests.push_back(std::move(*request));
  });
  return requests;
}

} // namespace x3d::sdk
