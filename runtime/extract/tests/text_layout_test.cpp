// text_layout_test.cpp — Unit tests for TextLayout.hpp (§15 layout engine).
//
// Uses a monospaced stub for font metrics:
//   natural_advance = n_chars * size   (each glyph is exactly one 'em' wide)
//   ascender        = 0.8f * size
//   descender       = -0.2f * size
//
// Tests are purely geometric — they verify the computed baseline origins,
// lineBounds, textBounds and origin against analytically derived values.
//
#include "TextLayout.hpp"

#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <algorithm>
#include <string>
#include <tuple>
#include <vector>

using namespace x3d::runtime::extract;
using x3d::test::feq;

// Monospaced stub: advance = n_chars * size, ascender = 0.8*size, desc = -0.2*size
static FontMetricsCallback monoMetrics() {
    return [](const std::string& s, float sz) -> std::tuple<float, float, float> {
        float advance   = static_cast<float>(s.size()) * sz;
        float ascender  = 0.8f * sz;
        float descender = -0.2f * sz;
        return {advance, ascender, descender};
    };
}

// Tolerance for float comparisons.

// Test 1: Single line, default params (horizontal, BEGIN/`FIRST`, size=1).
//
// With size=1, spacing=1, string "abc" (3 chars):
//   natural_advance = 3.0
//   ascender = 0.8, descender = -0.2
//   baselineStep = 1.0 * 1.0 = 1.0
//   minor `FIRST` → firstBaselineMinor = 0.0  (baseline at Y=0)
//   major BEGIN, leftToRight=T → baselineX = 0.0
//   → lineBaselineOrigins[0] = {0, 0}
//   lineBounds[0] = {3.0, 1.0}
//   textBounds = {3.0, 1.0}  (totalBlockExtent = 0*step + size = 1.0)
//   upper-left corner: left = 0, top = 0 + 0.8 = 0.8
//   origin = {0, 0.8, 0}
TEST_CASE("text layout: single line defaults") {
  FontStyleParams fs; // all defaults
  TextParams t;
  t.strings = {"abc"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((r.lineBounds.size() == 1),      "single: lineBounds count");
  CHECK_MESSAGE((feq(r.lineBounds[0].width, 3.0f)),  "single: lineBounds width");
  CHECK_MESSAGE((feq(r.lineBounds[0].height, 1.0f)), "single: lineBounds height");
  CHECK_MESSAGE((feq(r.textBoundsX, 3.0f)),      "single: textBoundsX");
  CHECK_MESSAGE((feq(r.textBoundsY, 1.0f)),      "single: textBoundsY");
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][0], 0.0f)), "single: baselineX");
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][1], 0.0f)), "single: baselineY");
  // origin = upper-left = (0, ascender=0.8, 0)
  CHECK_MESSAGE((feq(r.originX, 0.0f)),  "single: originX");
  CHECK_MESSAGE((feq(r.originY, 0.8f)),  "single: originY");
  CHECK_MESSAGE((feq(r.originZ, 0.0f)),  "single: originZ");
}

// Test 2: Two lines, `FIRST`/`FIRST` minor (baseline of first line at Y=0).
//
// strings = {"ab", "cd"}, size=1, spacing=1.5, topToBottom=true
//   advance[0]=2, advance[1]=2
//   baselineStep = 1.5
//   minor `FIRST` → firstBaselineMinor = 0
//   line[0].baselineY = 0
//   line[1].baselineY = 0 + 1*(−1.5) = −1.5   (topToBottom=T → sign is −)
//   textBoundsY = (N-1)*step + size = 1*1.5 + 1.0 = 2.5
TEST_CASE("text layout: two lines first minor") {
  FontStyleParams fs;
  fs.spacing = 1.5f;
  TextParams t;
  t.strings = {"ab", "cd"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((r.lineBounds.size() == 2), "two FIRST: count");
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][1], 0.0f)),  "two FIRST: line0 baselineY");
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[1][1], -1.5f)), "two FIRST: line1 baselineY");
  CHECK_MESSAGE((feq(r.textBoundsY, 2.5f)), "two FIRST: textBoundsY");
}

// Test 3: Minor axis BEGIN, topToBottom=true.
//
// strings = {"a"}, size=1, spacing=1, minor="BEGIN", topToBottom=T
//   Table 15.4: top edge of the first line at Y=0, the block hanging below it
//   → first baseline = -ascender = -0.8; baselineOrigins[0] = {0, -0.8}
TEST_CASE("text layout: minor begin top to bottom") {
  FontStyleParams fs;
  fs.justifyMinor = "BEGIN";
  TextParams t;
  t.strings = {"a"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][1], -0.8f)), "BEGIN/tTB: baseline Y");
  // origin upper-left: Y = baseline + ascender = -0.8 + 0.8 = 0 (top edge)
  CHECK_MESSAGE((feq(r.originY, 0.0f)), "BEGIN/tTB: originY");
}

// Test 4: Minor axis BEGIN, topToBottom=false.
//
// strings = {"a"}, size=1, topToBottom=F, minor="BEGIN"
//   firstBaselineMinor = -descender = 0.2  (bottom of first line at Y=0)
//   line[0].baselineY = 0.2
//   upper-left Y = 0.2 + 0.8 = 1.0
TEST_CASE("text layout: minor begin bottom to top") {
  FontStyleParams fs;
  fs.topToBottom = false;
  fs.justifyMinor = "BEGIN";
  TextParams t;
  t.strings = {"a"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][1], 0.2f)), "BEGIN/bTT: baseline Y");
  CHECK_MESSAGE((feq(r.originY, 1.0f)), "BEGIN/bTT: originY");
}

// Test 5: Major axis MIDDLE, leftToRight=true, single line.
//
// "abc" (advance=3), size=1, major MIDDLE, leftToRight=T
//   baselineX = −3/2 = −1.5
//   left edge = −1.5, right edge = −1.5+3 = +1.5
TEST_CASE("text layout: major middle ltr") {
  FontStyleParams fs;
  fs.justifyMajor = "MIDDLE";
  TextParams t;
  t.strings = {"abc"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][0], -1.5f)), "MIDDLE/ltr: baselineX");
  // upper-left X = −1.5
  CHECK_MESSAGE((feq(r.originX, -1.5f)), "MIDDLE/ltr: originX");
}

// Test 6: Major axis END, leftToRight=true.
//
// "abc" (advance=3), major END, leftToRight=T
//   baselineX = −3 (right edge at X=0, left at X=−3)
//   origin.X = −3
TEST_CASE("text layout: major end ltr") {
  FontStyleParams fs;
  fs.justifyMajor = "END";
  TextParams t;
  t.strings = {"abc"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][0], -3.0f)), "END/ltr: baselineX");
  CHECK_MESSAGE((feq(r.originX, -3.0f)), "END/ltr: originX");
}

// Test 7: length[] per-line stretch.
//
// "ab" (natural=2), length=[5], maxExtent=0 → target=5, global_scale=1
//   effective=5, lineBounds.width=5
TEST_CASE("text layout: length stretch") {
  FontStyleParams fs;
  TextParams t;
  t.strings = {"ab"};
  t.length  = {5.0f};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBounds[0].width, 5.0f)), "stretch: lineBounds.width");
  CHECK_MESSAGE((feq(r.textBoundsX, 5.0f)),         "stretch: textBoundsX");
}

// Test 8: length[] per-line compress.
//
// "abcd" (natural=4), length=[2] → effective=2, lineBounds.width=2
TEST_CASE("text layout: length compress") {
  FontStyleParams fs;
  TextParams t;
  t.strings = {"abcd"};
  t.length  = {2.0f};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBounds[0].width, 2.0f)), "compress: lineBounds.width");
}

// Test 9: maxExtent compresses all lines.
//
// strings = {"aaaa", "bb"}, natural = {4, 2}, maxExtent=2
//   max_target=4 > 2 → global_scale = 2/4 = 0.5
//   effective = {2, 1}
TEST_CASE("text layout: max extent compress") {
  FontStyleParams fs;
  TextParams t;
  t.strings   = {"aaaa", "bb"};
  t.maxExtent = 2.0f;

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBounds[0].width, 2.0f)), "maxExtent: line0 width");
  CHECK_MESSAGE((feq(r.lineBounds[1].width, 1.0f)), "maxExtent: line1 width");
  CHECK_MESSAGE((feq(r.textBoundsX, 2.0f)),         "maxExtent: textBoundsX");
}

// Test 10: maxExtent does not stretch (natural < maxExtent).
//
// strings = {"ab"}, natural=2, maxExtent=10 → global_scale=1, effective=2
TEST_CASE("text layout: max extent no stretch") {
  FontStyleParams fs;
  TextParams t;
  t.strings   = {"ab"};
  t.maxExtent = 10.0f;

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBounds[0].width, 2.0f)), "no-stretch: width unchanged");
}

// Test 11: Minor axis MIDDLE, two lines.
//
// strings = {"a", "b"}, size=1, spacing=1, minor=MIDDLE, topToBottom=T
// MIDDLE centres the glyph block on Y=0 (§15.2.2.3), not the baselines.
//   firstBaselineMinor = ((N-1)*step - ascender[0] - descender[N-1]) / 2
//                      = (1*1 - 0.8 - (-0.2)) / 2 = 0.4/2 = 0.2
//   line[0].Y = 0.2   (top of line 0 = 0.2 + 0.8 =  1.0)
//   line[1].Y = 0.2 − 1.0 = −0.8  (bottom of line 1 = −0.8 + (−0.2) = −1.0)
//   block spans [−1.0, 1.0] → centred on 0  ✓
TEST_CASE("text layout: minor middle") {
  FontStyleParams fs;
  fs.justifyMinor = "MIDDLE";
  TextParams t;
  t.strings = {"a", "b"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][1], 0.2f)), "MIDDLE: line0 Y");
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[1][1], -0.8f)), "MIDDLE: line1 Y");
}

// Test 12: Minor axis END, topToBottom=true, two lines.
//
// strings = {"a", "b"}, size=1, spacing=1, minor=END, topToBottom=T
//   totalBlockExtent = 2
//   firstBaselineMinor = (N-1)*step - descender[N-1]
//                       = 1*1 - (-0.2) = 1.2
//   line[0].Y = 1.2
//   line[1].Y = 1.2 − 1.0 = 0.2
//   bottom of last line = line[1].Y + descender[1] = 0.2 + (-0.2) = 0.0  ✓
TEST_CASE("text layout: minor end top to bottom") {
  FontStyleParams fs;
  fs.justifyMinor = "END";
  TextParams t;
  t.strings = {"a", "b"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][1], 1.2f)), "END/tTB: line0 Y");
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[1][1], 0.2f)), "END/tTB: line1 Y");
  // bottom of last line = 0.2 + (-0.2) = 0.0
  float lastBottom = r.lineBaselineOrigins[1][1] - 0.2f; // descender = -0.2
  CHECK_MESSAGE((feq(lastBottom, 0.0f)), "END/tTB: last line bottom at 0");
}

// Test 13: vertical text (horizontal=false), single column, BEGIN/`FIRST`.
//
// fs.horizontal=false, leftToRight=T, topToBottom=T, major=BEGIN, minor=`FIRST`
// strings = {"ab"}, size=1, spacing=1
//   For vertical text: major axis = Y, minor axis = X.
//   natural_advance = 2*1 = 2 (2 characters advancing in Y)
//   effective = 2
//   minor `FIRST` for vertical = BEGIN (Table 15.5: left edge of the first
//     column at X=0; a column spans [baseline+descender, baseline+ascender])
//     → leftToRight=T → firstBaselineMinor = -descender = 0.2
//   major BEGIN, topToBottom=T → baselineY = 0 (first glyph at Y=0)
//   column[0] baseline = {0.8, 0}
TEST_CASE("text layout: vertical single") {
  FontStyleParams fs;
  fs.horizontal = false;
  TextParams t;
  t.strings = {"ab"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((r.lineBounds.size() == 1), "vert: count");
  // vertical: lineBounds.width = size (column width), height = effective
  CHECK_MESSAGE((feq(r.lineBounds[0].width,  1.0f)), "vert: lineBounds width = size");
  CHECK_MESSAGE((feq(r.lineBounds[0].height, 2.0f)), "vert: lineBounds height = advance");
  // baseline X = firstBaselineMinor = 0.2 (left edge at X=0)
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][0], 0.2f)), "vert: baseline X");
  // baseline Y = 0 (major BEGIN/`FIRST`)
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][1], 0.0f)), "vert: baseline Y");
}

// Test 14: length[] with missing entries treated as 0 (unconstrained).
//
// strings = {"ab", "cde"}, length=[3] — length[1] is missing → 0 → unconstrained
//   effective[0] = 3, effective[1] = 3 (natural=3, no constraint)
TEST_CASE("text layout: length missing entries") {
  FontStyleParams fs;
  TextParams t;
  t.strings = {"ab", "cde"};
  t.length  = {3.0f}; // only one entry; second treated as 0

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBounds[0].width, 3.0f)), "missing len: line0 constrained to 3");
  CHECK_MESSAGE((feq(r.lineBounds[1].width, 3.0f)), "missing len: line1 natural=3");
}

// Test 15: empty strings → returns empty result without crashing.
TEST_CASE("text layout: empty strings") {
  FontStyleParams fs;
  TextParams t;
  t.strings = {};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((r.lineBounds.empty()),              "empty: no lineBounds");
  CHECK_MESSAGE((r.lineBaselineOrigins.empty()),     "empty: no origins");
  CHECK_MESSAGE((feq(r.textBoundsX, 0.0f)),         "empty: textBoundsX=0");
  CHECK_MESSAGE((feq(r.textBoundsY, 0.0f)),         "empty: textBoundsY=0");
}

// Test 16: leftToRight=false, major MIDDLE.
//
// "abc" (advance=3), leftToRight=F, major MIDDLE
//   advances in −X; baselineX = +eff/2 = 1.5
//   glyph extends from +1.5 to +1.5−3 = −1.5 → centred about X=0 ✓
TEST_CASE("text layout: major middle rtl") {
  FontStyleParams fs;
  fs.leftToRight  = false;
  fs.justifyMajor = "MIDDLE";
  TextParams t;
  t.strings = {"abc"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][0], 1.5f)), "RTL MIDDLE: baselineX");
}

// Test 17: leftToRight=false, major END.
//
// "abc" (advance=3), leftToRight=F, major END
//   advances in −X; END → left edge of string at X=0 → baselineX = +3
TEST_CASE("text layout: major end rtl") {
  FontStyleParams fs;
  fs.leftToRight  = false;
  fs.justifyMajor = "END";
  TextParams t;
  t.strings = {"abc"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][0], 3.0f)), "RTL END: baselineX");
}

// Test 18: textBoundsY for three lines with non-unit spacing.
//
// N=3, size=2, spacing=1.5 → baselineStep=3
//   totalBlockExtent = (3-1)*3 + 2 = 8
TEST_CASE("text layout: text bounds y three lines") {
  FontStyleParams fs;
  fs.size    = 2.0f;
  fs.spacing = 1.5f;
  TextParams t;
  t.strings = {"a", "b", "c"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  CHECK_MESSAGE((feq(r.textBoundsY, 8.0f)), "3-line: textBoundsY=8");
  // line spacing: step=3
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[1][1] - r.lineBaselineOrigins[0][1], -3.0f)),
        "3-line: step between line0 and line1");
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[2][1] - r.lineBaselineOrigins[1][1], -3.0f)),
        "3-line: step between line1 and line2");
}

// Test 19: `FIRST` minor justify = special case for horizontal=TRUE.
//
// The first line's baseline sits exactly at Y=0. Confirm this is independent
// of topToBottom direction.
TEST_CASE("text layout: first minor baseline at zero both directions") {
  for (bool tTB : {true, false}) {
      FontStyleParams fs;
      fs.topToBottom  = tTB;
      fs.justifyMinor = "FIRST"; // explicit FIRST
      TextParams t;
      t.strings = {"x"};

      auto r = computeTextLayout(fs, t, monoMetrics());
      CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][1], 0.0f)),
            "FIRST special case: baseline at Y=0 regardless of topToBottom");
  }
}

// Entry point.
// Minor-axis justification table (ISO 19775-1 Tables 15.4 and 15.5), 3 lines,
// every direction: the edge the table names sits on the origin. A line spans
// [baseline + descender, baseline + ascender] on the minor axis (monoMetrics:
// ascender 0.8, descender -0.2), matching the emitted glyph quads.
TEST_CASE("text layout: minor justify table") {
  struct Row { bool horizontal, forward; const char *minor; int line; bool upperEdge; bool baseline; };
  // forward = topToBottom (horizontal) / leftToRight (vertical).
  // line: 0 = first, 2 = last. upperEdge: ascender side (top / right) else
  // descender side (bottom / left). baseline: `FIRST` on horizontal text.
  const Row rows[] = {
      {true,  true,  "FIRST",  0, false, true},  {true,  false, "FIRST",  0, false, true},
      {true,  true,  "BEGIN",  0, true,  false}, {true,  false, "BEGIN",  0, false, false},
      {true,  true,  "END",    2, false, false}, {true,  false, "END",    2, true,  false},
      {false, true,  "FIRST",  0, false, false}, {false, false, "FIRST",  0, true,  false},
      {false, true,  "BEGIN",  0, false, false}, {false, false, "BEGIN",  0, true,  false},
      {false, true,  "END",    2, true,  false}, {false, false, "END",    2, false, false},
  };
  for (const Row &row : rows) {
      FontStyleParams fs;
      fs.horizontal = row.horizontal;
      if (row.horizontal) fs.topToBottom = row.forward; else fs.leftToRight = row.forward;
      fs.justifyMinor = row.minor;
      TextParams t;
      t.strings = {"a", "b", "c"};
      auto r = computeTextLayout(fs, t, monoMetrics());
      const float b = r.lineBaselineOrigins[row.line][row.horizontal ? 1 : 0];
      const float edge = row.baseline ? b : (row.upperEdge ? b + 0.8f : b - 0.2f);
      const std::string what = std::string("minor table: ") + (row.horizontal ? "horiz " : "vert ") +
                               (row.forward ? "fwd " : "rev ") + row.minor;
      CHECK_MESSAGE((feq(edge, 0.0f)), what.c_str());
  }
  // MIDDLE: the block is centred on the minor axis in every direction.
  for (bool horizontal : {true, false})
      for (bool forward : {true, false}) {
          FontStyleParams fs;
          fs.horizontal = horizontal;
          if (horizontal) fs.topToBottom = forward; else fs.leftToRight = forward;
          fs.justifyMinor = "MIDDLE";
          TextParams t;
          t.strings = {"a", "b", "c"};
          auto r = computeTextLayout(fs, t, monoMetrics());
          float lo = 1e9f, hi = -1e9f;
          for (const auto &o : r.lineBaselineOrigins) {
              const float bl = o[horizontal ? 1 : 0];
              lo = std::min(lo, bl - 0.2f);
              hi = std::max(hi, bl + 0.8f);
          }
          const std::string what = std::string("minor table: MIDDLE centred ") +
                                   (horizontal ? "horiz " : "vert ") + (forward ? "fwd" : "rev");
          CHECK_MESSAGE((feq(lo + hi, 0.0f)), what.c_str());
      }
}

TEST_CASE("text layout: MIDDLE centers the union of overlapping line extents") {
    FontStyleParams fs;
    fs.justifyMinor = "MIDDLE";
    fs.spacing = 0.25f;
    const TextParams text{{"small", "large", "small"}, {}, 0.0f};
    const auto measure = [](const std::string& line, float) {
        return line == "large" ? std::tuple{1.0f, 1.5f, -0.5f}
                               : std::tuple{1.0f, 0.5f, -0.25f};
    };
    const auto layout = computeTextLayout(fs, text, measure);
    CHECK(layout.lineBaselineOrigins[1][1] == -0.5f);
    CHECK(layout.lineBounds[1].height == 2.0f);
    CHECK(layout.textBoundsY == 2.0f);
    CHECK(layout.originY == 1.0f);
}


// Explicit 0 length entry keeps the line's natural length (§15.4.2).
//
// strings = {"abcdef", "abcdefgh"} (natural 6 and 8), length = {0, 4}
//   line0: explicit 0 → unconstrained → effective = natural = 6
//   line1: length 4 → compressed to 4
TEST_CASE("text layout: explicit zero length keeps natural extent") {
  FontStyleParams fs;
  TextParams t;
  t.strings = {"abcdef", "abcdefgh"};
  t.length  = {0.0f, 4.0f};

  auto withZero = computeTextLayout(fs, t, monoMetrics());

  TextParams ref;
  ref.strings = {"abcdef", "abcdefgh"};
  auto natural = computeTextLayout(fs, ref, monoMetrics());

  REQUIRE((withZero.lineBounds.size() == 2));
  CHECK_MESSAGE((feq(withZero.lineBounds[0].width, 6.0f)), "explicit 0: line0 keeps natural 6");
  CHECK_MESSAGE((feq(withZero.lineBounds[0].width, natural.lineBounds[0].width)),
                "explicit 0: line0 extent equals no-length natural extent");
  CHECK_MESSAGE((feq(withZero.lineBounds[1].width, 4.0f)), "explicit 0: line1 fitted to 4");
}

TEST_CASE("text layout: vertical max extent compresses y only") {
  FontStyleParams fs;
  fs.horizontal = false;  // §15.4.2/prose/3: major axis is Y for vertical text
  TextParams t;
  t.strings   = {"aaaa", "bb"};
  t.maxExtent = 2.0f;

  auto r = computeTextLayout(fs, t, monoMetrics());

  // §15.4.2/prose/3: maxExtent compresses all lines along the major axis
  // (Y here) when the longest line exceeds it: natural {4,2} → scale 2/4.
  CHECK_MESSAGE((feq(r.lineBounds[0].height, 2.0f)), "maxExtent: line0 height");
  CHECK_MESSAGE((feq(r.lineBounds[1].height, 1.0f)), "maxExtent: line1 height");
  CHECK_MESSAGE((feq(r.textBoundsY, 2.0f)),          "maxExtent: textBoundsY");
  // §15.4.2/prose/8: for vertical styles the X dimension is the minor axis,
  // so compression must not touch it: each line is 1 char wide (1.0) and the
  // 2-line block spans (N-1)*step + size = 1*1 + 1 = 2.0 in X.
  CHECK_MESSAGE((feq(r.lineBounds[0].width, 1.0f)),  "maxExtent: line0 width untouched");
  CHECK_MESSAGE((feq(r.lineBounds[1].width, 1.0f)),  "maxExtent: line1 width untouched");
  CHECK_MESSAGE((feq(r.textBoundsX, 2.0f)),          "maxExtent: textBoundsX untouched");

  // Boundary: longest line exactly at maxExtent → no compressing.
  TextParams t2;
  t2.strings   = {"aa", "bb"};
  t2.maxExtent = 2.0f;
  auto r2 = computeTextLayout(fs, t2, monoMetrics());
  CHECK_MESSAGE((feq(r2.lineBounds[0].height, 2.0f)), "no-compress: line0 height");
  CHECK_MESSAGE((feq(r2.textBoundsY, 2.0f)),          "no-compress: textBoundsY");
}

TEST_CASE("text layout: major BEGIN and FIRST put the right edge of an RTL line at the origin") {
  FontStyleParams fs;
  fs.leftToRight  = false;
  fs.justifyMajor = "BEGIN";   // Table 15.2: FIRST/BEGIN with leftToRight=FALSE → right edge of each line at origin
  TextParams t;
  t.strings = {"abc"};

  auto r = computeTextLayout(fs, t, monoMetrics());

  // "abc" advance = 3, size = 1. RTL: signedAdvance = -3.
  // BEGIN/FIRST → majorBaseline = 0 → baselineX = 0, line spans X ∈ [-3, 0].
  CHECK_MESSAGE((feq(r.lineBaselineOrigins[0][0], 0.0f)), "RTL BEGIN: baselineX");
  CHECK_MESSAGE((feq(r.originX, -3.0f)), "RTL BEGIN: originX");

  // FIRST is equivalent to BEGIN for major alignment (Table 15.2 rows 2 and 3).
  fs.justifyMajor = "FIRST";
  auto r2 = computeTextLayout(fs, t, monoMetrics());
  CHECK_MESSAGE((feq(r2.lineBaselineOrigins[0][0], 0.0f)), "RTL FIRST: baselineX");
  CHECK_MESSAGE((feq(r2.originX, -3.0f)), "RTL FIRST: originX");
}
