// runtime/io/stbtt/StbttGlyphAtlas.cpp — see StbttGlyphAtlas.hpp. Rasterizes a
// Basic Latin + Latin-1 Supplement atlas via stb_truetype and returns it with
// ready FontMetrics (advances + glyph boxes + UVs). stb_truetype.h is included without the implementation define
// — StbttFontMetrics.cpp is the one TU that defines STB_TRUETYPE_IMPLEMENTATION;
// this TU links against those symbols within the x3d_stbtt lib. The public
// header stays decoder-free, so no stb header leaks to consumers.
#include "StbttGlyphAtlas.hpp"
#include "../ReadFile.hpp"
#include "RecursionLimits.hpp"  // kMaxDecompressedBytes
#include "StbttFace.hpp"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <utility>
#include <memory>
#include <string>
#include <vector>

namespace x3d::runtime::io::stbtt {
namespace {

using x3d::runtime::extract::FontKey;
using x3d::runtime::extract::FontMetrics;
using x3d::runtime::extract::GlyphMetrics;
using x3d::runtime::extract::GlyphResult;

constexpr std::uint32_t kFirstCp = 0x20;  // space
constexpr std::uint32_t kLastCp = 0xff;   // Latin-1 Supplement end
constexpr int kAtlasWidth = 512;
constexpr int kPad = 2;

using detail::FontBytes;
using detail::unitsPerEm;

// A font's glyph boxes and outlines are untrusted. Ink larger than this many em
// on a side is left out, and so is the ink of a font file past its work limit
// (edge-pixels per square em pixel), far above what real fonts need.
constexpr int kMaxInkEm = 8;
constexpr double kMaxRasterWork = 1 << 17;

struct Free {
  void operator()(stbtt_vertex* v) const { std::free(v); }
};

// Whether the curve from a to b with control point c stays within [lo, hi].
// Cubic outlines (CFF) need no check: their glyph box is that of the control points.
bool within(int a, int c, int b, bool curve, int lo, int hi) {
  if (b < lo || b > hi) return false;
  if (!curve || (c >= lo && c <= hi)) return true;
  const double extreme = a - double(a - c) * (a - c) / (a - 2.0 * c + b);
  return extreme >= lo && extreme <= hi;
}

// Estimated cost of drawing a glyph in its w x h box. An edge costs the
// scanlines and pixels it crosses, but one outside the box makes stb_truetype
// test every pixel of the box.
double rasterWork(const stbtt_fontinfo& font, int glyph, int w, int h) {
  stbtt_vertex* raw = nullptr;
  const int count = stbtt_GetGlyphShape(&font, glyph, &raw);
  const std::unique_ptr<stbtt_vertex, Free> vertices(raw);
  int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
  stbtt_GetGlyphBox(&font, glyph, &x0, &y0, &x1, &y1);
  bool inside = true;
  for (int i = 0, x = 0, y = 0; i < count && inside; ++i) {
    const stbtt_vertex& v = raw[i];
    const bool curve = v.type == STBTT_vcurve;
    inside = within(x, v.cx, v.x, curve, x0, x1) && within(y, v.cy, v.y, curve, y0, y1);
    x = v.x;
    y = v.y;
  }
  return count * (64.0 + (inside ? double(w) + h : double(w) * h));
}

// One glyph slated for packing.
struct Cell {
  std::string family;
  std::string style;
  std::uint32_t cp = 0;
  int fontIdx = 0;
  float advanceEm = 0.0f;
  float ascent = 0.0f, descent = 0.0f;  // font metrics (em)
  int ix0 = 0, iy0 = 0;  // glyph bbox vs baseline (px, top-down)
  int gw = 0, gh = 0;    // glyph bitmap size (px)
  int x = 0, yTop = 0;   // assigned atlas origin (top-down)
};

}  // namespace

GlyphAtlasResult makeStbttGlyphAtlas(FontFaceMap faces, int emPx) {
  FontFaces loaded;
  for (auto& [family, path] : faces) {
    auto bytes = std::make_shared<std::vector<unsigned char>>();
    if (!::x3d::runtime::io::detail::readFile(path, *bytes) || bytes->empty()) continue;
    FontFace face;
    face.family = family;
    face.bytes = std::move(bytes);
    loaded.push_back(std::move(face));
  }
  return makeStbttFaceAtlas(loaded, emPx);
}

GlyphAtlasResult makeStbttFaceAtlas(const FontFaces& faces, int emPx) {
  GlyphAtlasResult result;
  if (emPx < 8) emPx = 8;
  std::map<const void*, double> work;  // spent per font file

  // Parse every face; the shared byte buffers outlive the bake (each
  // stbtt_fontinfo points into its buffer). The first face per (family, style)
  // wins.
  std::vector<stbtt_fontinfo> fonts;
  std::vector<std::span<const unsigned char>> fontBytes;
  std::vector<std::string> families, styles;
  std::set<std::pair<std::string, std::string>> seenFaces;
  for (const FontFace& face : faces) {
    if (!face.bytes) continue;
    const std::string style = face.style.empty() ? "PLAIN" : face.style;
    if (!seenFaces.emplace(face.family, style).second) continue;
    stbtt_fontinfo fi{};
    if (!detail::initFace(*face.bytes, face.index, fi)) continue;
    fonts.push_back(fi);
    fontBytes.push_back(*face.bytes);
    families.push_back(face.family);
    styles.push_back(style);
  }
  if (fonts.empty()) return result;  // atlas.ok false, fontMetrics null

  // Gather + measure every (family, codepoint) cell.
  std::vector<Cell> cells;
  for (std::size_t f = 0; f < fonts.size(); ++f) {
    stbtt_fontinfo& fi = fonts[f];
    const FontBytes scope(fontBytes[f]);
    const float scalePx = stbtt_ScaleForMappingEmToPixels(&fi, static_cast<float>(emPx));
    const float upm = static_cast<float>(unitsPerEm(fi));
    int ascent = 0, descent = 0, lineGap = 0;
    stbtt_GetFontVMetrics(&fi, &ascent, &descent, &lineGap);
    for (std::uint32_t cp = kFirstCp; cp <= kLastCp; ++cp) {
      if (cp >= 0x7f && cp < 0xa0) continue;  // DEL + C1 controls have no display cells
      const int glyph = stbtt_FindGlyphIndex(&fi, static_cast<int>(cp));
      if (glyph == 0) continue;  //.notdef → Failed (no cell, no entry)
      int adv = 0, lsb = 0;
      stbtt_GetGlyphHMetrics(&fi, glyph, &adv, &lsb);  // unscaled
      Cell c;
      c.family = families[f];
      c.style = styles[f];
      c.cp = cp;
      c.fontIdx = static_cast<int>(f);
      c.advanceEm = static_cast<float>(adv) / upm;     // raw int / raw uint16
      c.ascent = static_cast<float>(ascent) / upm;
      c.descent = static_cast<float>(descent) / upm;
      int ix0, iy0, ix1, iy1;
      stbtt_GetGlyphBitmapBox(&fi, glyph, scalePx, scalePx, &ix0, &iy0, &ix1, &iy1);
      c.ix0 = ix0;
      c.iy0 = iy0;
      c.gw = (std::max)(0, ix1 - ix0);
      c.gh = (std::max)(0, iy1 - iy0);
      const long long maxInk = static_cast<long long>(kMaxInkEm) * emPx;
      double& spent = work[fi.data];
      if (c.gw > maxInk || c.gh > maxInk || spent > kMaxRasterWork * emPx * emPx ||
          (spent += rasterWork(fi, glyph, c.gw, c.gh)) > kMaxRasterWork * emPx * emPx)
        c.gw = c.gh = 0;
      cells.push_back(c);
    }
  }
  if (cells.empty()) return result;

  // Pack the actual bitmap boxes, not advance-width by one-em cells. Accents
  // can rise above 0.8 em and glyphs can overhang their advance on either side.
  // A transparent border keeps adjacent glyphs separate under linear sampling.
  int atlasW = kAtlasWidth;
  for (const Cell& c : cells) atlasW = (std::max)(atlasW, c.gw + 2 * kPad);
  int x = kPad, yTop = kPad, rowH = 0;
  for (Cell& c : cells) {
    const std::size_t bottom = static_cast<std::size_t>(yTop) + rowH + c.gh + 2 * kPad;
    if (bottom * atlasW > kMaxDecompressedBytes) c.gw = c.gh = 0;
    const int cellW = (std::max)(1, c.gw);
    const int cellH = (std::max)(1, c.gh);
    if (x + cellW + kPad > atlasW) {
      x = kPad;
      yTop += rowH + kPad;
      rowH = 0;
    }
    c.x = x;
    c.yTop = yTop;
    x += cellW + kPad;
    rowH = (std::max)(rowH, cellH);
  }
  const int atlasH = yTop + rowH + kPad;

  // Rasterize into a top-down buffer, then flip to bottom-up for GL upload.
  std::vector<std::uint8_t> top(static_cast<std::size_t>(atlasW) * atlasH, 0);
  for (const Cell& c : cells) {
    if (c.gw == 0 || c.gh == 0) continue;  // space / blank glyph
    stbtt_fontinfo& fi = fonts[c.fontIdx];
    const FontBytes scope(fontBytes[c.fontIdx]);
    const float scalePx = stbtt_ScaleForMappingEmToPixels(&fi, static_cast<float>(emPx));
    const int glyph = stbtt_FindGlyphIndex(&fi, static_cast<int>(c.cp));
    stbtt_MakeGlyphBitmap(&fi, top.data() + static_cast<std::size_t>(c.yTop) * atlasW + c.x,
                          c.gw, c.gh, atlasW, scalePx, scalePx, glyph);
  }

  GlyphAtlas& atlas = result.atlas;
  atlas.width = atlasW;
  atlas.height = atlasH;
  atlas.coverage.assign(static_cast<std::size_t>(atlasW) * atlasH, 0);
  for (int r = 0; r < atlasH; ++r) {  // vertical flip: top-down -> bottom-up
    std::copy_n(top.data() + static_cast<std::size_t>(atlasH - 1 - r) * atlasW,
                atlasW, atlas.coverage.data() + static_cast<std::size_t>(r) * atlasW);
  }
  atlas.ok = true;

  // Per-(family, style, codepoint) GlyphMetrics with bottom-up UVs.
  using Glyphs = std::map<std::uint32_t, GlyphMetrics>;
  auto table = std::make_shared<std::map<std::string, std::vector<std::pair<std::string, Glyphs>>>>();
  for (std::size_t f = 0; f < fonts.size(); ++f)
    (*table)[families[f]].emplace_back(styles[f], Glyphs{});
  auto glyphsOf = [&](const std::string& family, const std::string& style) -> Glyphs& {
    for (auto& [s, glyphs] : (*table)[family])
      if (s == style) return glyphs;
    return (*table)[family].front().second;  // unreachable: every face has a slot
  };
  const float W = static_cast<float>(atlasW), H = static_cast<float>(atlasH);
  for (const Cell& c : cells) {
    GlyphMetrics gm;
    gm.advanceEm = c.advanceEm;
    gm.hasAtlasUv = true;
    gm.u0 = static_cast<float>(c.x) / W;
    gm.u1 = static_cast<float>(c.x + c.gw) / W;
    gm.v0 = 1.0f - static_cast<float>(c.yTop + c.gh) / H;
    gm.v1 = 1.0f - static_cast<float>(c.yTop) / H;
    // Match the rasterized rectangle (including fractional-outline edge pixels)
    // to its true baseline-relative position. Blank glyphs keep their advance
    // but have zero-size boxes/UV rectangles and therefore contribute no ink.
    const float pxPerEm = static_cast<float>(emPx);
    gm.bearingX = static_cast<float>(c.ix0) / pxPerEm;
    gm.top = static_cast<float>(-c.iy0) / pxPerEm;
    gm.sizeX = static_cast<float>(c.gw) / pxPerEm;
    gm.sizeY = static_cast<float>(c.gh) / pxPerEm;
    gm.ascent = c.ascent;
    gm.descent = c.descent;
    gm.hasGlyphBox = true;
    glyphsOf(c.family, c.style)[c.cp] = gm;
  }

  // Style choice as in makeStbttFaceMetrics: the key's style, else
  // the family's PLAIN face, else its first face.
  result.fontMetrics = [table](const FontKey& k) -> GlyphResult {
    const auto fit = table->find(k.family);
    if (fit == table->end() || fit->second.empty()) return GlyphResult::makeFailed();
    const std::string want = k.style.empty() ? "PLAIN" : k.style;
    const Glyphs* glyphs = nullptr;
    for (const auto& [style, g] : fit->second)
      if (style == want) { glyphs = &g; break; }
    if (!glyphs)
      for (const auto& [style, g] : fit->second)
        if (style == "PLAIN") { glyphs = &g; break; }
    if (!glyphs) glyphs = &fit->second.front().second;
    const auto git = glyphs->find(k.codepoint);
    if (git == glyphs->end()) return GlyphResult::makeFailed();
    return GlyphResult::makeReady(git->second);
  };
  return result;
}

}  // namespace x3d::runtime::io::stbtt
