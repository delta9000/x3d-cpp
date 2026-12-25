// Consumer-supplied glyph metrics; see ADR-0025.
// namespace x3d::runtime::extract. Header-only, std-only, leaf.
//
// IO contract: the SDK never opens font files or calls a rasterizer. The consumer
// supplies this callback for glyph lookups and font-family probes. A Pending
// glyph has no quad until a later extraction reports it Ready.
//
// Units: advanceEm is in EM units (advance / em-size). The layout engine scales by
// the FontStyle.size field to get local-coordinate advance. For horizontal text
// this is advance width; for vertical text this is advance height (§15.2.2.3).
// atlas UV (u0,v0)-(u1,v1) is normalized [0,1] texture coordinates into an
// embedder-managed atlas texture, bottom-left origin (GL convention).
//
// Key formulas (for the layout engine consuming FontMetrics):
//
//   // Line pitch (baseline-to-baseline distance) per §15.4.1:
//   float linePitch = fontStyle.spacing * fontStyle.size;
//
//   // Per-character pen advance (horizontal text, leftToRight=TRUE):
//   GlyphResult g = fontMetrics({family, style, cp});
//   if (g.ready())
//       penX += g.metrics.advanceEm * fontStyle.size;   // local coords
//
#ifndef X3D_RUNTIME_EXTRACT_FONT_METRICS_HPP
#define X3D_RUNTIME_EXTRACT_FONT_METRICS_HPP

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime::extract {

// Default vertical proportions of the monospace stub in em units.
inline constexpr float kMonospaceAscentEm = 0.8f;
inline constexpr float kMonospaceDescentEm = -0.2f;

// The file a Text or FontLibrary comes from: 0 is the main world, and each
// loaded Inline has its own number for as long as it stays loaded.
using FontScope = std::uint64_t;

//
// family    — resolved font family string: one of FontStyle.family[] after
//             browser-mapping; the layout engine passes the first matched
//             family. Well-known values: "SERIF", "SANS", "TYPEWRITER".
// style     — one of "PLAIN", "BOLD", "ITALIC", "BOLDITALIC"
//             (§15.4.1 FontStyle.style values; empty string → "PLAIN").
// codepoint — UTF-32 codepoint. The layout engine iterates the UTF-8
//             Text.string[] array and converts to UTF-32 before each call.
// language  — FontStyle.language (§15.4.1): an RFC 5646 language tag such as
//             "en" or "zh-Hant"; empty when unspecified. A backend may use it
//             to pick language-specific glyph variants.
// node      — the Text node the glyph is for; null when there is none.
// scope     — the file that holds the Text. A family of a FontLibrary is
//             supported only when FontLibraryDesc::scopes holds this number.
//             Set for the FontMetrics of a RuntimeSession or SceneExtractor.
struct FontKey {
  std::string   family;     // e.g. "SERIF", "SANS", "TYPEWRITER", or a named family.
  std::string   style;      // "PLAIN" | "BOLD" | "ITALIC" | "BOLDITALIC"
  std::uint32_t codepoint;  // UTF-32
  std::string   language{}; // FontStyle.language; empty = unspecified
  const x3d::nodes::X3DNode *node = nullptr;
  FontScope     scope = 0;
};

// Host-defined atlas identity. Zero names the legacy implicit atlas.
using GlyphAtlasId = std::uint64_t;

// GlyphMetrics — per-glyph result payload. advanceEm is always meaningful on
// Ready. hasAtlasUv marks a usable atlas binding and UV rectangle. Otherwise
// the glyph quad carries zero UVs.
struct GlyphMetrics {
  float advanceEm = 0.0f;  // advance / em — multiply by FontStyle.size for local units.
  bool  hasAtlasUv = false;
  float u0 = 0.0f, v0 = 0.0f; // atlas UV bottom-left corner (GL convention).
  float u1 = 0.0f, v1 = 0.0f; // atlas UV top-right corner.
  float bearingX = 0.0f;    // glyph box left from pen, in em units.
  float sizeX = 0.6f;       // glyph box width, in em units.
  float sizeY = 1.0f;       // glyph box height, in em units.
  float top = kMonospaceAscentEm;     // glyph box top above baseline, in em units.
  float ascent = kMonospaceAscentEm;  // font ascent in em units (>= 0).
  float descent = kMonospaceDescentEm; // font descent in em units (<= 0).
  bool hasGlyphBox = false; // false keeps the legacy advance-cell quad.
  GlyphAtlasId atlas = 0;   // Only used when hasAtlasUv is true.
};

// Pending means glyph data is still being prepared. The extractor skips a
// Pending content glyph and retries it on a later scene tick.
enum class GlyphStatus { Ready, Pending, Failed };

// GlyphResult — status + metrics. Named factory helpers mirror AssetResult
// and TexturePixelResult conventions.
struct GlyphResult {
  GlyphStatus  status  = GlyphStatus::Failed;
  GlyphMetrics metrics;

  bool ready()   const { return status == GlyphStatus::Ready;   }
  bool pending() const { return status == GlyphStatus::Pending; }
  bool failed()  const { return status == GlyphStatus::Failed;  }

  static GlyphResult makeReady(GlyphMetrics m) {
    return GlyphResult{GlyphStatus::Ready, m};
  }
  static GlyphResult makePending() {
    return GlyphResult{GlyphStatus::Pending, {}};
  }
  static GlyphResult makeFailed() {
    return GlyphResult{GlyphStatus::Failed, {}};
  }
};

//
// Copyable value type (std::function) — same threading contract as
// AssetResolver and TextureResolver: owned by the consumer; the SDK never
// opens files or calls a font API; zero-overhead default (null) is illegal
// to call, so use makeMonospaceStub() as the SDK-internal default.
// Backend adapter contract; see ADR-0025.
// Backend metrics follow these rules:
//   1. Read metrics unscaled (no hinting/grid-fitting): the advance is the raw
//      `hmtx` advance in font units.
//   2. Read `unitsPerEm` as the raw uint16 from the `head` table and return
//      advanceEm = float(advance) / float(unitsPerEm). (Do not derive em-size
//      from a float pixel-scale reciprocal — that inserts a rounding step and
//      breaks bit-exact parity across backends.)
//   3. Return makeFailed() when the codepoint maps to glyph index 0 (.notdef):
//      glyph 0 carries a valid advance, so without this rule a missing glyph
//      would read as Ready instead of Failed.
//   4. Metrics-only backends leave hasAtlasUv false. Atlas backends also
//      supply the atlas ID and normalized UVs for each textured glyph.
using FontMetrics = std::function<GlyphResult(const FontKey&)>;

/// A line of validated UTF-8, its resolved face, and the authored writing
/// directions. The views belong to the caller and are valid only during shaping.
struct TextShapingRequest {
  std::string_view text, family, style, language;
  bool horizontal, leftToRight, topToBottom;
  const x3d::nodes::X3DNode *node = nullptr; ///< as FontKey::node
  FontScope scope = 0;                       ///< as FontKey::scope
};

/// Glyph origin relative to the line start, in em units on the text's X/Y axes.
/// A Ready glyph with hasGlyphBox supplies unmirrored bearings and dimensions.
/// Its UVs, when present, are relative to the supplied atlas. Whitespace can
/// contribute to the line advance without supplying a glyph box.
struct ShapedGlyph {
  float xEm = 0, yEm = 0;
  GlyphResult glyph;
};

struct ShapedTextLine {
  float advanceEm = 0; // Nonnegative distance along the authored major axis.
  float ascentEm = kMonospaceAscentEm;
  float descentEm = kMonospaceDescentEm;
  std::vector<ShapedGlyph> glyphs;
  bool pending = false; // Shaping or atlas work is still in progress.
};

/// Return a positioned line in its authored direction. nullopt requests
/// per-scalar fallback for this line. As for FontMetrics, results are stable
/// until the host reports pending work complete or invalidates its fonts.
using FontShaper = std::function<std::optional<ShapedTextLine>(const TextShapingRequest &)>;

inline constexpr std::uint32_t kFontFamilyProbe = U'A';

// resolveFontFamily — ISO 19775-1 §15.4.1 FontStyle.family: "search the
// MFString value for the first font family name matching a supported font
// family"; if none match, "the default font family 'SERIF' shall be used". A
// family is supported when the backend resolves a probe glyph in it (Ready or
// Pending). With no backend injected nothing can be probed, so the first
// listed family is kept (SERIF when the list is empty).
inline std::string resolveFontFamily(const std::vector<std::string> &families,
                                     const std::string &style, const FontMetrics &fm,
                                     std::uint32_t probe = kFontFamilyProbe,
                                     const std::string &language = {},
                                     const x3d::nodes::X3DNode *node = nullptr,
                                     FontScope scope = 0) {
  if (!fm) return families.empty() ? std::string("SERIF") : families.front();
  for (const std::string &f : families)
    if (fm(FontKey{f, style, probe, language, node, scope}).status != GlyphStatus::Failed) return f;
  return "SERIF";
}

// makeMonospaceStub() — default FontMetrics: always Ready, advanceEm = 0.6f,
// ascent/descent use the defaults above, and hasAtlasUv is false.
//
// 0.6 is a reasonable fixed-pitch approximation for a typical sans-serif
// em-advance ratio.  It is not a spec value — it is an explicitly documented
// stub constant, chosen so layout math (line pitch, maxExtent compression,
// per-line length) is numerically testable without any real font data.
//
// The layout engine uses this as the default when no FontMetrics is wired.
inline FontMetrics makeMonospaceStub() {
  return [](const FontKey&) -> GlyphResult {
    GlyphMetrics metrics;
    metrics.advanceEm = 0.6f;
    return GlyphResult::makeReady(metrics);
  };
}

} // namespace x3d::runtime::extract
#endif // X3D_RUNTIME_EXTRACT_FONT_METRICS_HPP
