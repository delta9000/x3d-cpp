// TextLayout.hpp — ISO/IEC 19775-1:2023 §15 Text layout engine (pure).
//
// namespace x3d::runtime::extract. Header-only. No scene/IO coupling; no X3D
// node types are referenced. Implements the complete §15.2.2.3 Direction and
// justification algorithm including:
//   - baseline_step = spacing × size
//   - horizontal / vertical axes with leftToRight / topToBottom direction flags
//   - justify[0] (major-axis, per-line) and justify[1] (minor-axis, whole block)
//     per Tables 15.2–15.5, including the `FIRST` special case (baseline at Y=0)
//   - Text.length[] per-line stretch/compress (§15.4.2)
//   - Text.maxExtent global compress-to-fit (§15.4.2)
//   - textBounds / lineBounds / origin output fields
//
// Font metrics are supplied via a caller-provided callback so this unit has zero
// IO dependency and is independently testable with a monospaced stub.
//
// References:
//   ISO/IEC 19775-1:2023 §15.2.2.3  Direction and justification
//   ISO/IEC 19775-1:2023 §15.4.1    FontStyle — size, spacing
//   ISO/IEC 19775-1:2023 §15.4.2    Text — length, maxExtent, bounds outputs
//   https://www.web3d.org/specifications/X3Dv4/ISO-IEC19775-1v4-is/Part01/components/text.html
#ifndef X3D_RUNTIME_EXTRACT_TEXTLAYOUT_HPP
#define X3D_RUNTIME_EXTRACT_TEXTLAYOUT_HPP

#include "FontMetrics.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

namespace x3d::runtime::extract {

// FontStyleParams — maps directly to X3D FontStyle node fields (§15.4.1).
struct FontStyleParams {
    float       size        = 1.0f; // nominal glyph height in local coords (> 0)
    float       spacing     = 1.0f; // line-spacing multiplier (>= 0)
    bool        horizontal  = true; // true => major axis X; false => major axis Y
    bool        leftToRight = true; // controls character or column order on X
    bool        topToBottom = true; // controls line or character order on Y

    // justify[0] = major-axis alignment per line; justify[1] = minor-axis alignment
    // for the whole block. "" is treated as the slot default:
    //   major default: "BEGIN"   minor default: "`FIRST`"
    std::string justifyMajor = "BEGIN";
    std::string justifyMinor = "FIRST";

    // §15.4.1 language tag (RFC 5646), passed to FontMetrics in FontKey.
    std::string language{};
};

// TextParams — maps to X3D Text node fields (§15.4.2).
struct TextParams {
    std::vector<std::string> strings;
    std::vector<float>       length;    // MFFloat [0,∞); 0 = unconstrained
    float                    maxExtent = 0.0f; // [0,∞); 0 = unconstrained
};

// Output types.
// 2D bounding box of one rendered line in local text space (Z=0 plane).
struct LineBounds {
    float width  = 0.0f;
    float height = 0.0f;
};

// Ascent and descent are offsets from the line baseline.
struct FontLineExtents {
    float ascent;
    float descent;
};

// Full layout result returned by computeTextLayout().
struct TextLayoutResult {
    // One entry per string in TextParams::strings.
    std::vector<LineBounds>          lineBounds;

    // 2D bounding box of all lines combined (local text space).
    float textBoundsX = 0.0f;
    float textBoundsY = 0.0f;

    // Upper-left corner of textBounds in local text space (Z = 0).
    // §15.4.2: "origin: SFVec3f — upper-left corner of textBounds"
    float originX = 0.0f;
    float originY = 0.0f;
    float originZ = 0.0f;

    // Per-line baseline start positions [X, Y] in local text coordinates.
    // These are the positions at which the first character of each line begins
    // on its baseline (Y for horizontal, X for vertical).
    std::vector<std::array<float, 2>> lineBaselineOrigins;

    // Minor-axis font offsets in local units, one entry per line/column.
    std::vector<FontLineExtents> lineExtents;
};

// FontMetrics callback type.
//
// Signature: (string s, float size) -> (natural_advance, ascender, descender)
//
//   natural_advance — total advance along the major axis for rendering s at
//                     the given nominal glyph height (size).
//   ascender        — offset from baseline to font ascent (>= 0).
//   descender       — offset from baseline to font descent (<= 0,
//                     stored as a negative number, e.g. -0.2 * size).
//
// A monospaced stub (e.g. advance = n_chars * size, ascender = 0.8*size,
// descender = -0.2*size) satisfies all unit tests without real font data.
using FontMetricsCallback =
    std::function<std::tuple<float, float, float>(const std::string&, float)>;

// Axis-aligned extent of a laid-out block in local text space (Z=0).
struct TextExtent2D {
    float minX = 0.0f;
    float minY = 0.0f;
    float maxX = 0.0f;
    float maxY = 0.0f;
    bool  empty = true;

    void include(float x, float y) {
        if (empty) { minX = maxX = x; minY = maxY = y; empty = false; return; }
        minX = std::min(minX, x); maxX = std::max(maxX, x);
        minY = std::min(minY, y); maxY = std::max(maxY, y);
    }
};

// The major span is the effective advance after length/maxExtent.
inline TextExtent2D textLineExtent(const FontStyleParams &fs, const TextLayoutResult &layout,
                                    std::size_t i) {
    TextExtent2D extent;
    const float size = (fs.size > 0.0f) ? fs.size : 1.0f;
    const auto [bx, by] = layout.lineBaselineOrigins[i];
    const auto [ascent, descent] = i < layout.lineExtents.size()
        ? layout.lineExtents[i]
        : FontLineExtents{kMonospaceAscentEm * size, kMonospaceDescentEm * size};
    const auto bounds = i < layout.lineBounds.size() ? layout.lineBounds[i] : LineBounds{};
    if (fs.horizontal) {
        const float endX = bx + (fs.leftToRight ? bounds.width : -bounds.width);
        extent.include(std::min(bx, endX), by + descent);
        extent.include(std::max(bx, endX), by + ascent);
    } else {
        const float endY = by + (fs.topToBottom ? -bounds.height : bounds.height);
        extent.include(bx + descent, std::min(by, endY));
        extent.include(bx + ascent, std::max(by, endY));
    }
    return extent;
}

inline TextExtent2D textLayoutExtent(const FontStyleParams &fs, const TextLayoutResult &layout) {
    TextExtent2D extent;
    for (std::size_t i = 0; i < layout.lineBaselineOrigins.size(); ++i) {
        const auto line = textLineExtent(fs, layout, i);
        extent.include(line.minX, line.minY);
        extent.include(line.maxX, line.maxY);
    }
    return extent;
}

// computeTextLayout() — §15 line placement and logical bounds.
inline TextLayoutResult computeTextLayout(
    const FontStyleParams& fs,
    const TextParams&      t,
    FontMetricsCallback    fontMetrics)
{
    TextLayoutResult result;
    const std::size_t N = t.strings.size();
    if (N == 0) return result;

    result.lineBounds.resize(N);
    result.lineBaselineOrigins.resize(N);
    result.lineExtents.resize(N);
    const float size = (fs.size > 0.0f) ? fs.size : 1.0f;
    const float spacing = (fs.spacing >= 0.0f) ? fs.spacing : 1.0f;
    const bool minorIncreasing = fs.horizontal ? !fs.topToBottom : fs.leftToRight;
    const bool majorIncreasing = fs.horizontal ? fs.leftToRight : !fs.topToBottom;
    const float minorStep = (minorIncreasing ? 1.0f : -1.0f) * spacing * size;

    // Measure lines and apply length[] followed by the global maxExtent scale.
    std::vector<float> target(N);
    float maxTarget = 0.0f;
    for (std::size_t i = 0; i < N; ++i) {
        const auto [advance, ascent, descent] = fontMetrics(t.strings[i], size);
        result.lineExtents[i] = {ascent, descent};
        target[i] = i < t.length.size() && t.length[i] > 0.0f ? t.length[i] : advance;
        maxTarget = std::max(maxTarget, target[i]);
    }
    const float scale = t.maxExtent > 0.0f && maxTarget > t.maxExtent && maxTarget >= 1e-12f
        ? t.maxExtent / maxTarget : 1.0f;

    // Tables 15.4–15.5 align the starting edge of the first line for BEGIN
    // and the finishing edge of the last line for END. Vertical FIRST is
    // equivalent to BEGIN. Horizontal FIRST leaves the first baseline at 0.
    const auto& minor = fs.justifyMinor;
    float firstBaseline = 0.0f;
    if (minor == "BEGIN" || (!fs.horizontal && (minor == "FIRST" || minor.empty()))) {
        const auto& first = result.lineExtents.front();
        firstBaseline = -(minorIncreasing ? first.descent : first.ascent);
    } else if (minor == "END") {
        const auto& last = result.lineExtents.back();
        firstBaseline = -static_cast<float>(N - 1) * minorStep
                        - (minorIncreasing ? last.ascent : last.descent);
    } else if (minor == "MIDDLE") {
        // With varying extents and overlapping lines, an interior line can
        // extend beyond the first or last line.
        float low = result.lineExtents.front().descent;
        float high = result.lineExtents.front().ascent;
        for (std::size_t i = 1; i < N; ++i) {
            const float baseline = static_cast<float>(i) * minorStep;
            low = std::min(low, baseline + result.lineExtents[i].descent);
            high = std::max(high, baseline + result.lineExtents[i].ascent);
        }
        firstBaseline = -(low + high) / 2.0f;
    }

    // Tables 15.2–15.3 align each line on its major axis using its effective
    // advance. FIRST, BEGIN, and the empty default start at 0.
    for (std::size_t i = 0; i < N; ++i) {
        const float effective = target[i] * scale;
        const float signedAdvance = majorIncreasing ? effective : -effective;
        float majorBaseline = 0.0f;
        if (fs.justifyMajor == "MIDDLE") majorBaseline = -signedAdvance / 2.0f;
        if (fs.justifyMajor == "END") majorBaseline = -signedAdvance;

        const float minorBaseline = firstBaseline + static_cast<float>(i) * minorStep;
        const auto [ascent, descent] = result.lineExtents[i];
        const float minorExtent = ascent - descent;
        if (fs.horizontal) {
            result.lineBounds[i] = {effective, minorExtent};
            result.lineBaselineOrigins[i] = {majorBaseline, minorBaseline};
        } else {
            result.lineBounds[i] = {minorExtent, effective};
            result.lineBaselineOrigins[i] = {minorBaseline, majorBaseline};
        }
    }

    // §15.4.2 uses the upper-left corner of the advance-cell extent as origin.
    const TextExtent2D extent = textLayoutExtent(fs, result);
    result.textBoundsX = extent.maxX - extent.minX;
    result.textBoundsY = extent.maxY - extent.minY;
    result.originX = extent.minX;
    result.originY = extent.maxY;
    return result;
}

using ShapedTextLines = std::vector<std::optional<ShapedTextLine>>;

inline TextLayoutResult layoutTextLines(const FontStyleParams &fs, const TextParams &text,
                                        FontMetricsCallback fallback,
                                        const ShapedTextLines &shaped) {
    std::size_t index = 0;
    return computeTextLayout(fs, text, [&](const std::string &line, float size) {
        const auto i = index++;
        if (i < shaped.size() && shaped[i]) {
            const auto &run = *shaped[i];
            return std::tuple{run.advanceEm * size, run.ascentEm * size, run.descentEm * size};
        }
        return fallback(line, size);
    });
}

struct ShapedGlyphPlacement {
    float x, y, sx, sy;
};

inline ShapedGlyphPlacement shapedGlyphPlacement(const FontStyleParams &fs,
                                                  const TextLayoutResult &layout,
                                                  std::size_t i, float advanceEm) {
    const auto [x, y] = layout.lineBaselineOrigins[i];
    const float size = fs.size > 0 ? fs.size : 1.0f;
    const float advance = advanceEm * size;
    const auto &bounds = layout.lineBounds[i];
    const float target = fs.horizontal ? bounds.width : bounds.height;
    const float scale = advance > 1e-9f ? target / advance : 1.0f;
    return {x, y, size * (fs.horizontal ? scale : 1.0f), size * (fs.horizontal ? 1.0f : scale)};
}

inline TextExtent2D shapedGlyphExtent(const ShapedGlyph &positioned,
                                      const ShapedGlyphPlacement &p) {
    TextExtent2D ink;
    const auto &g = positioned.glyph.metrics;
    if (!positioned.glyph.ready() || !g.hasGlyphBox || !(g.sizeX > 0 && g.sizeY > 0))
        return ink;
    const float left = p.x + (positioned.xEm + g.bearingX) * p.sx;
    const float top = p.y + (positioned.yEm + g.top) * p.sy;
    const float right = left + g.sizeX * p.sx;
    const float bottom = top - g.sizeY * p.sy;
    if (std::isfinite(left) && std::isfinite(right) && std::isfinite(top) && std::isfinite(bottom) &&
        left < right && bottom < top) {
        ink.include(left, bottom);
        ink.include(right, top);
    }
    return ink;
}

// Preserve advance-based anchors, then include each positioned ink box in
// lineBounds and textBounds. The geometry path uses the same placement.
inline void includeShapedInk(const FontStyleParams &fs, TextLayoutResult &layout,
                             const ShapedTextLines &shaped) {
    if (shaped.empty()) return;
    TextExtent2D block;
    for (std::size_t i = 0; i < shaped.size(); ++i) {
        auto line = textLineExtent(fs, layout, i);
        if (shaped[i]) {
            const auto placement = shapedGlyphPlacement(fs, layout, i, shaped[i]->advanceEm);
            for (const auto &glyph : shaped[i]->glyphs) {
                const auto ink = shapedGlyphExtent(glyph, placement);
                if (ink.empty) continue;
                line.include(ink.minX, ink.minY);
                line.include(ink.maxX, ink.maxY);
            }
            layout.lineBounds[i] = {line.maxX - line.minX, line.maxY - line.minY};
        }
        block.include(line.minX, line.minY);
        block.include(line.maxX, line.maxY);
    }
    layout.originX = block.minX;
    layout.originY = block.maxY;
    layout.textBoundsX = block.maxX - block.minX;
    layout.textBoundsY = block.maxY - block.minY;
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_TEXTLAYOUT_HPP
