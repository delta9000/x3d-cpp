// Bind the §15 layout engine to glyph meshes (TextSystem.hpp sends the Text
// output fields from the same layout).
// Text meshes are two-sided (§15.2.1.2). Pending glyphs are retried each frame;
// failed glyphs are skipped.
#ifndef X3D_RUNTIME_EXTRACT_TEXT_EXTRACT_HPP
#define X3D_RUNTIME_EXTRACT_TEXT_EXTRACT_HPP

#include "FontMetrics.hpp"
#include "GeometryBounds.hpp"
#include "GeometryFields.hpp"
#include "RenderItemMesh.hpp"
#include "TextLayout.hpp"
#include "FieldRead.hpp"
#include "Utf8.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <cstdint>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime::extract {


namespace text_detail {
using geombounds::utf8ToCodepoints;

struct GlyphDependencies {
  std::unordered_set<GlyphAtlasId> atlases;
  bool pending = false;
};
} // namespace text_detail

using geombounds::readFontStyleParams;
using geombounds::readTextParams;
using geombounds::makeLayoutMetricsAdapter;

// buildTextMesh — produce a glyph-quad MeshData for `textNode`.
//
// Layout (line baselines, bounds, origin) comes from computeTextLayout(); the
// per-line baseline origin gives the pen start, and each glyph advances the pen
// along the major axis (X for horizontal, Y for vertical) by advanceEm*size.
// length[]/maxExtent compression is applied by scaling the per-glyph advance so
// the rendered line fits its effective length (lineBounds[i].width for
// horizontal, .height for vertical).
//
// Ready glyphs use their explicit boxes when supplied. An advance-cell quad
// spans the scaled advance on the major axis and the line's descent to ascent
// relative to its baseline on the minor axis.
//
// `outLayout` (optional) receives the TextLayoutResult (TextSystem sends the
// Text outputs from it). `outGlyphs` receives the atlas and
// retry dependencies of the content glyphs.
inline MeshData buildTextMesh(const X3DNode &textNode, const FontMetrics &fm,
                              TextLayoutResult *outLayout = nullptr,
                              text_detail::GlyphDependencies *outGlyphs = nullptr,
                              const FontShaper &shaper = {}) {
  MeshData mesh;
  mesh.isGlyphMesh = true;
  mesh.topology = Topology::Triangles;
  // §15.4.2: Text.solid defaults FALSE (two-sided); TRUE allows back-face culling.
  mesh.solid = geombounds::getField<bool>(textNode, "solid", false);
  mesh.ccw = true;

  std::string family, style;
  std::vector<std::string> families;
  const FontStyleParams fs = readFontStyleParams(textNode, family, style, &families);
  family = resolveFontFamily(families, style, fm, kFontFamilyProbe,
                             fs.language, &textNode); // §15.4.1 fallback list
  const TextParams t = readTextParams(textNode);

  const auto shaped = geombounds::shapeTextLines(t, fs, family, style, shaper, &textNode);
  const auto stub = makeMonospaceStub();
  const bool useStub = !fm || fm.target_type() == stub.target_type();
  const auto stubGlyph = stub(FontKey{});
  FontKey key{family, style, 0, fs.language, &textNode};
  std::unordered_map<std::uint32_t, GlyphResult> glyphs;
  const auto lookup = [&](std::uint32_t cp) -> const GlyphResult & {
    auto [it, fresh] = glyphs.try_emplace(cp);
    if (fresh) {
      key.codepoint = cp;
      it->second = fm(key);
    }
    return it->second;
  };

  // Keep the measured glyph stream for mesh emission. The map owns the host
  // results and preserves their addresses across rehashes.
  const float size = (fs.size > 0.0f) ? fs.size : 1.0f;
  struct GlyphLine {
    std::size_t glyphEnd = 0;
    float naturalAdvance = 0.0f;
  };
  std::vector<GlyphLine> fallbackLines;
  fallbackLines.reserve(t.strings.size());
  std::vector<const GlyphResult *> readyGlyphs;
  std::size_t fallbackQuads = 0;
  text_detail::GlyphDependencies dependencies;
  const auto addDependency = [&](const GlyphResult &glyph) {
    dependencies.pending = dependencies.pending || glyph.pending();
    if (glyph.ready() && glyph.metrics.hasAtlasUv)
      dependencies.atlases.insert(glyph.metrics.atlas);
  };
  const auto measureFallback = [&](const std::string &s, float lineSize) {
    auto &line = fallbackLines.emplace_back();
    const GlyphResult *extents = &stubGlyph;
    if (useStub) {
      const auto count = x3d::codec::utf8::codepointCount(s);
      for (std::size_t i = 0; i < count; ++i)
        line.naturalAdvance += stubGlyph.metrics.advanceEm * lineSize;
      fallbackQuads += count;
    } else {
      extents = nullptr;
      for (std::uint32_t cp : text_detail::utf8ToCodepoints(s)) {
        const auto &g = lookup(cp);
        addDependency(g);
        if (!g.ready()) continue;
        if (!extents) extents = &g;
        line.naturalAdvance += g.metrics.advanceEm * lineSize;
        readyGlyphs.push_back(&g);
      }
      if (!extents) {
        // A probe can supply extents for an empty or unavailable line.
        // Only content glyphs contribute dependencies.
        const auto &probe = lookup(kFontFamilyProbe);
        extents = probe.ready() ? &probe : &stubGlyph;
      }
      fallbackQuads = readyGlyphs.size();
    }
    line.glyphEnd = fallbackQuads;
    return std::tuple{line.naturalAdvance, extents->metrics.ascent * lineSize,
                      extents->metrics.descent * lineSize};
  };
  auto layout = layoutTextLines(fs, t, measureFallback, shaped);
  for (const auto &run : shaped) {
    if (!run) continue;
    dependencies.pending = dependencies.pending || run->pending;
    for (const auto &glyph : run->glyphs) addDependency(glyph.glyph);
  }
  // A Text item exposes one atlas binding. Keep its layout outputs even when
  // conflicting atlas IDs prevent us from emitting the mesh.
  const bool mixedAtlases = dependencies.atlases.size() > 1;
  if (dependencies.atlases.size() == 1) mesh.atlas = *dependencies.atlases.begin();
  if (outGlyphs) *outGlyphs = std::move(dependencies);
  const auto publishLayout = [&] {
    if (!outLayout) return;
    includeShapedInk(fs, layout, shaped);
    *outLayout = std::move(layout);
  };
  if (mixedAtlases) {
    publishLayout();
    return mesh;
  }

  // Each Ready scalar glyph emits one quad. Shaped glyphs may be skipped by
  // the ink checks at placement, so reserve only the known fallback count.
  if (fallbackQuads <= std::min(mesh.positions.max_size() / 4, mesh.indices.max_size() / 6)) {
    mesh.positions.reserve(fallbackQuads * 4);
    mesh.texcoords.reserve(fallbackQuads * 4);
    mesh.normals.reserve(fallbackQuads * 4);
    mesh.indices.reserve(fallbackQuads * 6);
  }

  // Emit one CCW quad (two triangles) in the Z=0 plane.
  //   corners listed (x0,y0)=bottom-left, (x1,y0)=bottom-right,
  //                   (x1,y1)=top-right,  (x0,y1)=top-left.
  //   UVs: (u0,v0) bottom-left .. (u1,v1) top-right (GL convention).
  const auto emitQuad = [&](float x0, float y0, float x1, float y1, float u0,
                            float v0, float u1, float v1) {
    const auto base = static_cast<std::uint32_t>(mesh.positions.size());
    mesh.positions.push_back(SFVec3f{x0, y0, 0.0f});
    mesh.positions.push_back(SFVec3f{x1, y0, 0.0f});
    mesh.positions.push_back(SFVec3f{x1, y1, 0.0f});
    mesh.positions.push_back(SFVec3f{x0, y1, 0.0f});
    mesh.texcoords.push_back(SFVec2f{u0, v0});
    mesh.texcoords.push_back(SFVec2f{u1, v0});
    mesh.texcoords.push_back(SFVec2f{u1, v1});
    mesh.texcoords.push_back(SFVec2f{u0, v1});
    // Two CCW triangles: (0,1,2) + (0,2,3).
    mesh.indices.push_back(base);
    mesh.indices.push_back(base + 1);
    mesh.indices.push_back(base + 2);
    mesh.indices.push_back(base);
    mesh.indices.push_back(base + 2);
    mesh.indices.push_back(base + 3);
    // Text faces +Z (front of the Z=0 plane); two-sided so normal is +Z.
    for (int k = 0; k < 4; ++k) mesh.normals.push_back(SFVec3f{0, 0, 1});
  };

  const std::size_t N = t.strings.size();
  std::size_t fallbackLine = 0;
  std::size_t glyphIndex = 0;
  for (std::size_t i = 0; i < N; ++i) {
    if (i < shaped.size() && shaped[i]) {
      const auto placement = shapedGlyphPlacement(fs, layout, i, shaped[i]->advanceEm);
      for (const auto &glyph : shaped[i]->glyphs) {
        const auto ink = shapedGlyphExtent(glyph, placement);
        if (ink.empty) continue;
        const auto &m = glyph.glyph.metrics;
        emitQuad(ink.minX, ink.minY, ink.maxX, ink.maxY, m.u0, m.v0, m.u1, m.v1);
      }
      continue;
    }
    const float baseX = layout.lineBaselineOrigins[i][0];
    const float baseY = layout.lineBaselineOrigins[i][1];
    const auto [ascent, descent] = layout.lineExtents[i];

    // Effective (post-length/maxExtent) major extent for this line.
    const float effective = fs.horizontal ? layout.lineBounds[i].width
                                          : layout.lineBounds[i].height;

    // Natural (unscaled) major extent = sum of glyph advances at `size`.
    const auto &line = fallbackLines[fallbackLine++];
    const float natural = line.naturalAdvance;
    // Per-line glyph scale so the rendered advances sum to `effective`.
    const float glyphScale =
        (natural > 1e-9f) ? (effective / natural) : 1.0f;

    // Pen starts at the line baseline origin and advances along the major axis.
    float pen = fs.horizontal ? baseX : baseY;
    // Direction of advance along the major axis.
    const float dir =
        fs.horizontal ? (fs.leftToRight ? +1.0f : -1.0f)
                      : (fs.topToBottom ? -1.0f : +1.0f);

    for (; glyphIndex < line.glyphEnd; ++glyphIndex) {
      const auto &g = useStub ? stubGlyph : *readyGlyphs[glyphIndex];
      const float a = g.metrics.advanceEm * size * glyphScale;
      // Major-axis span of this glyph cell.
      float m0 = pen;
      float m1 = pen + dir * a;
      if (m1 < m0) std::swap(m0, m1); // keep x0<x1 / y0<y1 ordering.

      float u0 = 0.0f, v0 = 0.0f, u1 = 0.0f, v1 = 0.0f;
      if (g.metrics.hasAtlasUv) {
        u0 = g.metrics.u0; v0 = g.metrics.v0;
        u1 = g.metrics.u1; v1 = g.metrics.v1;
      }

      if (fs.horizontal) {
        if (g.metrics.hasGlyphBox) {
          // The direction sets the cell order. The bearing is measured from
          // the physical left edge, in the same orientation as the glyph UVs.
          const float x0 = m0 + g.metrics.bearingX * size * glyphScale;
          const float x1 = x0 + g.metrics.sizeX * size * glyphScale;
          const float y0 = baseY + (g.metrics.top - g.metrics.sizeY) * size;
          const float y1 = baseY + g.metrics.top * size;
          emitQuad(x0, y0, x1, y1, u0, v0, u1, v1);
        } else {
          emitQuad(m0, baseY + descent, m1, baseY + ascent,
                   u0, v0, u1, v1);
        }
      } else {
        if (g.metrics.hasGlyphBox) {
          const float x0 = baseX + g.metrics.bearingX * size;
          const float x1 = x0 + g.metrics.sizeX * size;
          // A reversed column still uses the physical top of each cell.
          const float y0 = m1 - g.metrics.top * size * glyphScale;
          const float y1 = y0 + g.metrics.sizeY * size * glyphScale;
          emitQuad(x0, y0, x1, y1, u0, v0, u1, v1);
        } else {
          emitQuad(baseX + descent, m0, baseX + ascent, m1,
                   u0, v0, u1, v1);
        }
      }
      pen += dir * a;
    }
  }

  if (!mesh.positions.empty()) {
    // §15.2.1.2: the first justified string sets the origin, and one em
    // is one texture unit along both local axes.
    const auto [originX, originY] = layout.lineBaselineOrigins.front();
    auto &appearance = mesh.texcoordSets.emplace_back();
    appearance.reserve(mesh.positions.size());
    for (const auto &position : mesh.positions)
      appearance.push_back({(position.x - originX) / size,
                            (position.y - originY) / size});
  }
  publishLayout();
  mesh.hasNormals = !mesh.normals.empty();
  mesh.hasColors = false;
  return mesh;
}

} // namespace x3d::runtime::extract
#endif // X3D_RUNTIME_EXTRACT_TEXT_EXTRACT_HPP
