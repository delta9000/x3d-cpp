// The optional raster helper must supply actual, unclipped glyph coverage,
// not just a Ready status. This oracle rasterizes each fixture glyph separately
// and compares it to the atlas rectangle, including its bottom-up orientation.
#include "StbttFontMetrics.hpp"
#include "StbttGlyphAtlas.hpp"
#include "TextExtract.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/Text.hpp"
#include "doctest/doctest.h"
#include "StbttFace.hpp" // stb_truetype declarations; test-private raster oracle
#ifdef X3D_TEST_HARFBUZZ
#include <hb.h>
#include <hb-ot.h>
#endif

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::runtime::extract;
using namespace x3d::runtime::io::stbtt;

namespace {
FontFaceMap faces() {
  const std::string dir = FIXTURES_DIR;
  return {{"SERIF", dir + "/LiberationSerif-Regular.ttf"},
          {"SANS", dir + "/LiberationSans-Regular.ttf"},
          {"TYPEWRITER", dir + "/LiberationMono-Regular.ttf"}};
}

bool supported(std::uint32_t cp) {
  return (cp >= 0x20 && cp <= 0x7e) || (cp >= 0xa0 && cp <= 0xff);
}

std::size_t inkCount(const std::vector<std::uint8_t>& bitmap) {
  return std::count_if(bitmap.begin(), bitmap.end(), [](auto p) { return p != 0; });
}

using Bytes = std::vector<unsigned char>;
void put(Bytes& out, std::initializer_list<int> values) { // big-endian 16-bit
  for (const int v : values) {
    out.push_back(static_cast<unsigned char>(v >> 8));
    out.push_back(static_cast<unsigned char>(v));
  }
}

// A one-family TrueType file whose glyphs 1, 2, ... serve 'A', 'B', ...
Bytes trueType(const std::vector<Bytes>& glyphs, int unitsPerEm = 1000) {
  Bytes glyf, loca;
  put(loca, {0, 0});
  for (const Bytes& g : glyphs) {
    glyf.insert(glyf.end(), g.begin(), g.end());
    glyf.resize((glyf.size() + 1) / 2 * 2);
    put(loca, {static_cast<int>(glyf.size() / 2)});
  }
  const int n = static_cast<int>(glyphs.size());
  Bytes cmap, head, hhea(36), hmtx, maxp, name;
  // One format 4 segment for the letters, one closing it.
  put(cmap, {0, 1, 3, 1, 0, 12, 4, 32, 0, 4, 4, 1, 0, 64 + n, 0xFFFF, 0, 65, 0xFFFF, 1 - 65, 1, 0, 0});
  put(head, {1, 0, 0, 0, 0, 0, 0x5F0F, 0x3CF5, 0, unitsPerEm, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1000, 1000, 0, 8, 2, 0, 0, 0});
  hhea[35] = static_cast<unsigned char>(n + 1);
  for (int i = 0; i <= n; ++i) put(hmtx, {500, 0});
  put(maxp, {1, 0, n + 1});
  put(name, {0, 1, 18, 3, 1, 0x409, 1, 2, 0, 'T'});
  const std::pair<const char*, const Bytes*> tables[] = {
      {"cmap", &cmap}, {"glyf", &glyf}, {"head", &head}, {"hhea", &hhea},
      {"hmtx", &hmtx}, {"loca", &loca}, {"maxp", &maxp}, {"name", &name}};
  Bytes file, data;
  put(file, {1, 0, 8, 0, 0, 0});
  for (const auto& [tag, table] : tables) {
    file.insert(file.end(), tag, tag + 4);
    const int at = static_cast<int>(12 + 16 * std::size(tables) + data.size());
    put(file, {0, 0, at >> 16, at, 0, static_cast<int>(table->size())});
    data.insert(data.end(), table->begin(), table->end());
  }
  file.insert(file.end(), data.begin(), data.end());
  return file;
}

Bytes compound(int count, int glyph) {
  Bytes out;
  put(out, {-1, 0, 0, 1000, 1000});
  for (int i = 0; i < count; ++i) put(out, {i + 1 < count ? 0x22 : 0x02, glyph, 0});
  return out;
}

Bytes triangle(int box) {
  Bytes out;
  put(out, {1, 0, 0, box, box, 2, 0, 0x0101});
  out.push_back(1);
  put(out, {0, 1000, 0, 0, 0, 1000}); // x deltas, then y deltas
  return out;
}
} // namespace

TEST_CASE("glyph_atlas_malformed_fonts") {
  // Metrics and atlas of every glyph of a font given as bytes.
  const auto load = [](Bytes bytes) {
    auto shared = std::make_shared<const Bytes>(std::move(bytes));
    FontFaces found = stbttFacesOf(shared);
    if (found.empty()) return GlyphAtlasResult{};
    const auto metrics = makeStbttFaceMetrics(found);
    for (std::uint32_t cp = 0; cp < 128; ++cp) (void)metrics({found[0].family, "PLAIN", cp});
    return makeStbttFaceAtlas(found, 64);
  };
  const auto sound = load(trueType({triangle(1000)}));
  REQUIRE(sound.atlas.ok);
  CHECK(sound.fontMetrics({"T", "PLAIN", 'A'}).metrics.sizeX == doctest::Approx(1.0));
  CHECK(inkCount(sound.atlas.coverage) > 1000);

  // A glyph made of itself, and nesting that would expand to 30^12 components.
  CHECK(load(trueType({compound(1, 1)})).atlas.ok);
  std::vector<Bytes> nested;
  for (int i = 0; i < 12; ++i) nested.push_back(compound(30, i + 2));
  nested.push_back(triangle(1000));
  CHECK(load(trueType(nested)).atlas.ok);

  // Glyph boxes of 32767 units: at 1 unit per em the atlas would take
  // terabytes, and OpenType allows no fewer than 16.
  CHECK_FALSE(load(trueType({triangle(32767)}, 1)).atlas.ok);
  const auto huge = load(trueType({triangle(32767)}, 16));
  REQUIRE(huge.atlas.ok);
  CHECK(inkCount(huge.atlas.coverage) == 0);

  // A contour of one off-curve point: its successor lies past the outline.
  Bytes offCurve;
  put(offCurve, {1, 0, 0, 1000, 1000, 0, 0, 0, 5, 5});
  CHECK(load(trueType({offCurve})).atlas.ok);

  // 9000 edges crossing the glyph's whole height outside its box.
  Bytes zigzag;
  put(zigzag, {1, 0, 0, 1000, 1000, 8999, 0});
  zigzag.insert(zigzag.end(), 9000, 1);
  for (int i = 0; i < 9000; ++i) put(zigzag, {i % 2 ? -900 : 900});
  for (int i = 0; i < 9000; ++i) put(zigzag, {i % 2 ? -9000 : 9000});
  CHECK(load(trueType(std::vector<Bytes>(5, zigzag))).atlas.ok);

  // Every table offset past the end of the file, one at a time, and every
  // truncation; a collection that claims 50000 fonts.
  const Bytes font = trueType({triangle(1000)});
  for (std::size_t table = 0; table < 8; ++table) {
    Bytes bad = font;
    bad[12 + 16 * table + 8] = 0x7F;
    load(bad);
  }
  for (std::size_t size = 0; size < font.size(); ++size)
    load(Bytes(font.begin(), font.begin() + static_cast<std::ptrdiff_t>(size)));
  Bytes collection{'t', 't', 'c', 'f'};
  put(collection, {1, 0, 0, 50000});
  CHECK_FALSE(load(collection).atlas.ok);
}

TEST_CASE("glyph_atlas_latin1_coverage_and_metrics") {
  const auto fontFaces = faces();
  const auto metrics = makeStbttFontMetrics(fontFaces);
  for (const int requestedEm : {0, 17, 64}) {
    const int emPx = std::max(8, requestedEm);
    CAPTURE(emPx);
    const auto result = makeStbttGlyphAtlas(fontFaces, requestedEm);
    REQUIRE(result.atlas.ok);
    REQUIRE(static_cast<bool>(result.fontMetrics));
    const auto& atlas = result.atlas;
    REQUIRE(atlas.coverage.size() == static_cast<std::size_t>(atlas.width) * atlas.height);
    std::size_t totalInk = 0;
    for (const auto& face : fontFaces) {
      const auto &family = face.first, &path = face.second; // not a structured binding: clang 14 cannot capture them
      CAPTURE(family);
      std::ifstream file(path, std::ios::binary);
      const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(file), {}};
      REQUIRE(!bytes.empty());
      const detail::FontBytes scope(bytes);
      stbtt_fontinfo info{};
      REQUIRE(stbtt_InitFont(&info, bytes.data(), stbtt_GetFontOffsetForIndex(bytes.data(), 0)));
      const float scale = stbtt_ScaleForMappingEmToPixels(&info, static_cast<float>(emPx));
      for (std::uint32_t cp = 0x20; cp <= 0xff; ++cp) {
        if (!supported(cp)) continue;
        CAPTURE(cp);
        const auto reference = metrics({family, "PLAIN", cp});
        const auto glyph = result.fontMetrics({family, "PLAIN", cp});
        REQUIRE(reference.ready()); // all of this repertoire exists in the fixtures
        REQUIRE(glyph.ready());
        const auto& gm = glyph.metrics;
        CHECK(gm.advanceEm == reference.metrics.advanceEm);
        CHECK(gm.hasAtlasUv);
        CHECK(gm.hasGlyphBox);
        CHECK(gm.ascent == reference.metrics.ascent);
        CHECK(gm.descent == reference.metrics.descent);
        CHECK(gm.u0 >= 0.0f);
        CHECK(gm.v0 >= 0.0f);
        CHECK(gm.u1 <= 1.0f);
        CHECK(gm.v1 <= 1.0f);
        int x0, y0, x1, y1;
        const int index = stbtt_FindGlyphIndex(&info, static_cast<int>(cp));
        REQUIRE(index != 0);
        stbtt_GetGlyphBitmapBox(&info, index, scale, scale, &x0, &y0, &x1, &y1);
        const int width = x1 - x0, height = y1 - y0;
        // Raster bounds include the fractional outline's edge pixels. Geometry
        // must map that same pixel rectangle back into em units without stretch.
        CHECK(gm.bearingX == static_cast<float>(x0) / emPx);
        CHECK(gm.top == static_cast<float>(-y0) / emPx);
        CHECK(gm.sizeX == static_cast<float>(width) / emPx);
        CHECK(gm.sizeY == static_cast<float>(height) / emPx);
        const int left = static_cast<int>(std::lround(gm.u0 * atlas.width));
        const int bottom = static_cast<int>(std::lround(gm.v0 * atlas.height));
        CHECK(static_cast<int>(std::lround(gm.u1 * atlas.width)) - left == width);
        CHECK(static_cast<int>(std::lround(gm.v1 * atlas.height)) - bottom == height);
        REQUIRE(left >= 0);
        REQUIRE(bottom >= 0);
        REQUIRE(left + width <= atlas.width);
        REQUIRE(bottom + height <= atlas.height);
        if (width == 0 || height == 0) {
          CHECK((cp == 0x20 || cp == 0xa0)); // space and non-breaking space
          CHECK(gm.advanceEm > 0.0f);
          continue;
        }
        std::vector<std::uint8_t> expected(static_cast<std::size_t>(width) * height);
        stbtt_MakeGlyphBitmap(&info, expected.data(), width, height, width, scale, scale, index);
        const std::size_t ink = inkCount(expected);
        CHECK(ink > 0);
        totalInk += ink;
        bool pixelsEqual = true;
        for (int row = 0; row < height; ++row)
          for (int col = 0; col < width; ++col)
            pixelsEqual &= expected[static_cast<std::size_t>(row) * width + col] ==
                atlas.coverage[static_cast<std::size_t>(bottom + height - 1 - row) * atlas.width + left + col];
        CHECK(pixelsEqual);
      }
    }
    // No glyph collisions, lost pixels, or stray ink outside the glyph rectangles.
    CHECK(inkCount(atlas.coverage) == totalInk);
  }
}

TEST_CASE("glyph_atlas_bounded_repertoire_and_failures") {
  const auto result = makeStbttGlyphAtlas(faces());
  REQUIRE(result.atlas.ok);
  for (const std::uint32_t cp : {0x20u, 0x7eu, 0xa0u, 0xa1u, 0xe9u, 0xffu}) {
    CAPTURE(cp);
    CHECK(result.fontMetrics({"SERIF", "PLAIN", cp}).ready());
  }
  for (const std::uint32_t cp : {0u, 0x1fu, 0x7fu, 0x80u, 0x9fu, 0x100u, 0x1f600u}) {
    CAPTURE(cp);
    CHECK(result.fontMetrics({"SERIF", "PLAIN", cp}).failed());
  }
  CHECK(result.fontMetrics({"UNMAPPED", "PLAIN", 'A'}).failed());
  // Preserve the helper's documented style fallback; this is not a style renderer.
  CHECK(result.fontMetrics({"SERIF", "BOLD", 0xe9}).ready());
  const auto empty = makeStbttGlyphAtlas({});
  CHECK_FALSE(empty.atlas.ok);
  CHECK_FALSE(static_cast<bool>(empty.fontMetrics));
  const auto missing = makeStbttGlyphAtlas({{"SERIF", "no-such-font.ttf"}});
  CHECK_FALSE(missing.atlas.ok);
  CHECK_FALSE(static_cast<bool>(missing.fontMetrics));
  CHECK(missing.atlas.coverage.empty());
}

TEST_CASE("glyph_atlas_utf8_text_geometry") {
  const auto result = makeStbttGlyphAtlas(faces());
  REQUIRE(result.atlas.ok);
  x3d::nodes::Text text;
  text.setString({"A\xc3\xa9\xc3\x85\xc3\xbf\xc2\xa0Z"}); // AéÅÿ NBSP Z
  TextLayoutResult layout;
  const auto mesh = buildTextMesh(text, result.fontMetrics, &layout);
  const std::uint32_t codepoints[] = {'A', 0xe9, 0xc5, 0xff, 0xa0, 'Z'};
  REQUIRE(mesh.positions.size() == 4 * std::size(codepoints));
  REQUIRE(mesh.texcoords.size() == mesh.positions.size());
  REQUIRE(mesh.indices.size() == 6 * std::size(codepoints));
  REQUIRE(layout.lineBaselineOrigins.size() == 1);
  float pen = layout.lineBaselineOrigins[0][0];
  const float baseline = layout.lineBaselineOrigins[0][1];
  for (std::size_t i = 0; i < std::size(codepoints); ++i) {
    CAPTURE(codepoints[i]);
    const auto glyph = result.fontMetrics({"SERIF", "PLAIN", codepoints[i]});
    REQUIRE(glyph.ready());
    const auto& gm = glyph.metrics;
    const auto& bottomLeft = mesh.positions[4 * i];
    const auto& topRight = mesh.positions[4 * i + 2];
    CHECK(bottomLeft.x == doctest::Approx(pen + gm.bearingX));
    CHECK(bottomLeft.y == doctest::Approx(baseline + gm.top - gm.sizeY));
    CHECK(topRight.x == doctest::Approx(pen + gm.bearingX + gm.sizeX));
    CHECK(topRight.y == doctest::Approx(baseline + gm.top));
    CHECK(mesh.texcoords[4 * i].x == gm.u0);
    CHECK(mesh.texcoords[4 * i].y == gm.v0);
    CHECK(mesh.texcoords[4 * i + 2].x == gm.u1);
    CHECK(mesh.texcoords[4 * i + 2].y == gm.v1);
    pen += gm.advanceEm;
  }
}


TEST_CASE("Real glyphs follow the Text justification and direction cross-hairs") {
  // X3D 4.0 Tables 15.6 and 15.7, using the three strings in the figures.
  using Justify = x3d::core::JustifyChoices;
  const auto atlas = makeStbttGlyphAtlas(faces());
  REQUIRE(atlas.atlas.ok);
  const std::vector<std::string> strings{"Read", "some text", "today!"};
  const auto probe = atlas.fontMetrics({"SERIF", "PLAIN", 'R'});
  REQUIRE(probe.ready());
  const float ascent = probe.metrics.ascent, descent = probe.metrics.descent;
  const auto values = {Justify::FIRST, Justify::BEGIN, Justify::MIDDLE, Justify::END};
  const auto near = [](float expected) { return doctest::Approx(expected).epsilon(0.0001); };

  auto font = std::make_shared<x3d::nodes::FontStyle>();
  x3d::nodes::Text text;
  text.setFontStyle(font);
  text.setString(strings);
  for (const bool horizontal : {true, false})
    for (const bool leftToRight : {true, false})
      for (const bool topToBottom : {true, false})
        for (const auto major : values)
          for (const auto minor : values) {
            CAPTURE(horizontal);
            CAPTURE(leftToRight);
            CAPTURE(topToBottom);
            CAPTURE(static_cast<int>(major));
            CAPTURE(static_cast<int>(minor));
            font->setHorizontal(horizontal);
            font->setLeftToRight(leftToRight);
            font->setTopToBottom(topToBottom);
            font->setJustify({major, minor});

            const std::size_t majorAxis = horizontal ? 0 : 1;
            const std::size_t minorAxis = 1 - majorAxis;
            const bool majorIncreasing = horizontal ? leftToRight : !topToBottom;
            const bool minorIncreasing = horizontal ? !topToBottom : leftToRight;
            const float majorSign = majorIncreasing ? 1.0f : -1.0f;
            TextLayoutResult layout;
            const auto mesh = buildTextMesh(text, atlas.fontMetrics, &layout);
            REQUIRE(layout.lineBounds.size() == strings.size());
            REQUIRE(layout.lineBaselineOrigins.size() == strings.size());

            const float first = layout.lineBaselineOrigins.front()[minorAxis];
            const float last = layout.lineBaselineOrigins.back()[minorAxis];
            const auto minorEnds = std::minmax(first, last);
            const float minorLow = minorEnds.first + descent;
            const float minorHigh = minorEnds.second + ascent;
            if (minor == Justify::FIRST && horizontal)
              CHECK(first == near(0));
            else if (minor == Justify::FIRST || minor == Justify::BEGIN)
              CHECK((minorIncreasing ? minorLow : minorHigh) == near(0));
            else if (minor == Justify::MIDDLE)
              CHECK((minorLow + minorHigh) == near(0));
            else
              CHECK((minorIncreasing ? minorHigh : minorLow) == near(0));

            float majorLow = 0, majorHigh = 0;
            std::size_t vertex = 0;
            for (std::size_t line = 0; line < strings.size(); ++line) {
              const auto start = layout.lineBaselineOrigins[line];
              float advance = 0;
              for (const unsigned char cp : strings[line]) {
                const auto glyph = atlas.fontMetrics({"SERIF", "PLAIN", cp});
                REQUIRE(glyph.ready());
                advance += glyph.metrics.advanceEm;
              }
              const float end = start[majorAxis] + majorSign * advance;
              const float expectedOrigin = major == Justify::END ? end :
                  major == Justify::MIDDLE ? (start[majorAxis] + end) / 2 : start[majorAxis];
              CHECK(expectedOrigin == near(0));
              majorLow = std::min({majorLow, start[majorAxis], end});
              majorHigh = std::max({majorHigh, start[majorAxis], end});

              float pen = start[majorAxis];
              for (const unsigned char cp : strings[line]) {
                const auto gm = atlas.fontMetrics({"SERIF", "PLAIN", cp}).metrics;
                const float next = pen + majorSign * gm.advanceEm;
                const auto cell = std::minmax(pen, next);
                const float left = (horizontal ? cell.first : start[minorAxis]) + gm.bearingX;
                const float top = horizontal ? start[minorAxis] + gm.top
                                             : cell.second - gm.top + gm.sizeY;
                REQUIRE(vertex + 3 < mesh.positions.size());
                CHECK(mesh.positions[vertex].x == near(left));
                CHECK(mesh.positions[vertex].y == near(top - gm.sizeY));
                CHECK(mesh.positions[vertex + 2].x == near(left + gm.sizeX));
                CHECK(mesh.positions[vertex + 2].y == near(top));
                CHECK(mesh.texcoords[vertex].x == gm.u0);
                CHECK(mesh.texcoords[vertex].y == gm.v0);
                CHECK(mesh.texcoords[vertex + 2].x == gm.u1);
                CHECK(mesh.texcoords[vertex + 2].y == gm.v1);
                vertex += 4;
                pen = next;
              }
            }
            CHECK(vertex == mesh.positions.size());
            CHECK(layout.originX == near(horizontal ? majorLow : minorLow));
            CHECK(layout.originY == near(horizontal ? minorHigh : majorHigh));
          }
}

#ifdef X3D_TEST_HARFBUZZ
TEST_CASE("HarfBuzz shapes a decomposed accent into the same Text ink as the precomposed glyph") {
  const auto path = faces().at("SERIF");
  const std::unique_ptr<hb_blob_t, decltype(&hb_blob_destroy)>
      data(hb_blob_create_from_file_or_fail(path.c_str()), hb_blob_destroy);
  REQUIRE(data);
  const std::unique_ptr<hb_face_t, decltype(&hb_face_destroy)>
      face(hb_face_create(data.get(), 0), hb_face_destroy);
  REQUIRE(hb_face_get_glyph_count(face.get()) > 0);
  const std::unique_ptr<hb_font_t, decltype(&hb_font_destroy)>
      font(hb_font_create(face.get()), hb_font_destroy);
  hb_ot_font_set_funcs(font.get());
  const int upem = static_cast<int>(hb_face_get_upem(face.get()));
  REQUIRE(upem > 0);
  hb_font_set_scale(font.get(), upem, upem);
  const auto em = [upem](hb_position_t position) { return static_cast<float>(position) / upem; };
  const FontShaper shaper = [&](const TextShapingRequest &request) -> std::optional<ShapedTextLine> {
    REQUIRE(request.family == "SERIF");
    REQUIRE(request.horizontal);
    REQUIRE(request.leftToRight);
    const std::unique_ptr<hb_buffer_t, decltype(&hb_buffer_destroy)>
        buffer(hb_buffer_create(), hb_buffer_destroy);
    const int length = static_cast<int>(request.text.size());
    hb_buffer_add_utf8(buffer.get(), request.text.data(), length, 0, length);
    hb_buffer_set_direction(buffer.get(), HB_DIRECTION_LTR);
    if (!request.language.empty())
      hb_buffer_set_language(buffer.get(),
          hb_language_from_string(request.language.data(), static_cast<int>(request.language.size())));
    hb_buffer_guess_segment_properties(buffer.get());
    hb_shape(font.get(), buffer.get(), nullptr, 0);

    unsigned count = 0;
    const auto *info = hb_buffer_get_glyph_infos(buffer.get(), &count);
    const auto *positions = hb_buffer_get_glyph_positions(buffer.get(), nullptr);
    ShapedTextLine line;
    hb_font_extents_t extents{};
    REQUIRE(hb_font_get_h_extents(font.get(), &extents));
    line.ascentEm = em(extents.ascender);
    line.descentEm = em(extents.descender);
    hb_position_t x = 0;
    for (unsigned i = 0; i < count; ++i) {
      REQUIRE(info[i].codepoint != 0);
      hb_glyph_extents_t ext{};
      REQUIRE(hb_font_get_glyph_extents(font.get(), info[i].codepoint, &ext));
      GlyphMetrics metrics;
      metrics.hasGlyphBox = true;
      metrics.bearingX = em(ext.x_bearing);
      metrics.top = em(ext.y_bearing);
      metrics.sizeX = em(ext.width);
      metrics.sizeY = em(-ext.height);
      line.glyphs.push_back({em(x + positions[i].x_offset), em(positions[i].y_offset),
                             GlyphResult::makeReady(metrics)});
      x += positions[i].x_advance;
    }
    line.advanceEm = em(x);
    return line;
  };

  const auto fm = makeStbttFontMetrics(faces());
  x3d::nodes::Text text;
  text.setString({"e\xCC\x81" "Z"});
  TextLayoutResult decomposedLayout;
  const auto decomposed = buildTextMesh(text, fm, &decomposedLayout, nullptr, shaper);
  text.setString({"éZ"});
  TextLayoutResult composedLayout;
  const auto composed = buildTextMesh(text, fm, &composedLayout, nullptr, shaper);

  REQUIRE(decomposed.positions.size() == 8);
  CHECK(decomposed.positions == composed.positions);
  CHECK(decomposedLayout.textBoundsX > 0.0f);
  CHECK(decomposedLayout.textBoundsY > 0.0f);
  CHECK(decomposedLayout.textBoundsX == doctest::Approx(composedLayout.textBoundsX));
  CHECK(decomposedLayout.textBoundsY == doctest::Approx(composedLayout.textBoundsY));
  CHECK(decomposedLayout.originX == doctest::Approx(composedLayout.originX));
  CHECK(decomposedLayout.originY == doctest::Approx(composedLayout.originY));
}
#endif
