#include "doctest/doctest.h"
// FieldValueIO coverage against X3D field types: matrix order (§5.3.8..5.3.11),
// image packing (§5.3.6), color components (§5.3.3), and rotation units (§5.3.13).

#include "FieldValueIO.hpp"
#include "WriterOptions.hpp"
#include "X3DRuntime.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include <clocale>
#include <cmath>
#include <cstring>
#include <locale>
#include <sstream>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::codec;

namespace {

bool contains(const std::string &hay, const std::string &needle) {
  return hay.find(needle) != std::string::npos;
}

// Tokenize on whitespace for comparison.
std::vector<std::string> split(const std::string &s) {
  std::vector<std::string> out;
  std::istringstream is(s);
  std::string t;
  while (is >> t)
    out.push_back(t);
  return out;
}

bool floatsNear(float a, float b, float eps = 1e-5f) {
  return std::fabs(a - b) <= eps;
}
// 1. SFMatrix3f/3d/4f/4d — row-major order (§5.3.8..5.3.11)
TEST_CASE("fval extended: Matrix4f identity wire") {
  // Default identity per spec: "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1".
  SFMatrix4f id{};
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      id.matrix[r][c] = (r == c) ? 1.0f : 0.0f;
  std::string wire = formatValue(X3DFieldType::SFMatrix4f, std::any(id));
  CHECK_MESSAGE((wire == "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1"),
        "SFMatrix4f identity wire form matches spec default");
}

TEST_CASE("fval extended: Matrix4f row major") {
  // Distinct values per cell; row-major means m[0][0]..m[0][3] appear first.
  SFMatrix4f m{};
  float k = 1.0f;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      m.matrix[r][c] = (k += 1.0f); // m[0][0]=2, m[0][1]=3, ..., m[3][3]=17
  std::string wire = formatValue(X3DFieldType::SFMatrix4f, std::any(m));
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 16), "SFMatrix4f emits exactly 16 floats");
  CHECK_MESSAGE((t[0] == "2"), "SFMatrix4f first element = m[0][0] (row-major)");
  CHECK_MESSAGE((t[1] == "3" && t[2] == "4" && t[3] == "5"),
        "SFMatrix4f second row zeroeth through third cells");
  CHECK_MESSAGE((t[4] == "6"), "SFMatrix4f m[1][0] is the 5th token (row-major stride 4)");
  CHECK_MESSAGE((t[15] == "17"), "SFMatrix4f m[3][3] is the last token");
}

TEST_CASE("fval extended: Matrix4f translation") {
  // Translation lives in the fourth row per §5.3.11 (row-major; tx ty tz 1).
  SFMatrix4f m{};
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      m.matrix[r][c] = (r == c) ? 1.0f : 0.0f;
  m.matrix[3][0] = 7.0f;
  m.matrix[3][1] = 8.0f;
  m.matrix[3][2] = 9.0f;
  m.matrix[3][3] = 1.0f;
  std::string wire = formatValue(X3DFieldType::SFMatrix4f, std::any(m));
  // Last 4 tokens must be the translation row.
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 16), "SFMatrix4f translation matrix has 16 tokens");
  CHECK_MESSAGE((t[12] == "7" && t[13] == "8" && t[14] == "9" && t[15] == "1"),
        "SFMatrix4f translation lives in row 3 (4th row, per §5.3.11)");
}

TEST_CASE("fval extended: Matrix4f round trip") {
  SFMatrix4f m{};
  float k = 0.0f;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      m.matrix[r][c] = (k += 0.5f);
  std::string wire = formatValue(X3DFieldType::SFMatrix4f, std::any(m));
  auto m2 = std::any_cast<SFMatrix4f>(
      parseValue(X3DFieldType::SFMatrix4f, wire));
  bool eq = true;
  for (int r = 0; r < 4 && eq; ++r)
    for (int c = 0; c < 4 && eq; ++c)
      if (!floatsNear(m.matrix[r][c], m2.matrix[r][c]))
        eq = false;
  CHECK_MESSAGE((eq), "SFMatrix4f round-trips through formatValue/parseValue");
}

TEST_CASE("fval extended: Matrix3f round trip") {
  // 3x3 identity default per §5.3.9: "1 0 0 0 1 0 0 0 1".
  SFMatrix3f id{};
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c)
      id.matrix[r][c] = (r == c) ? 1.0f : 0.0f;
  std::string wire = formatValue(X3DFieldType::SFMatrix3f, std::any(id));
  CHECK_MESSAGE((wire == "1 0 0 0 1 0 0 0 1"),
        "SFMatrix3f identity wire form matches spec default");
  auto id2 = std::any_cast<SFMatrix3f>(
      parseValue(X3DFieldType::SFMatrix3f, wire));
  bool eq = true;
  for (int r = 0; r < 3 && eq; ++r)
    for (int c = 0; c < 3 && eq; ++c)
      if (id.matrix[r][c] != id2.matrix[r][c])
        eq = false;
  CHECK_MESSAGE((eq), "SFMatrix3f round-trips");
}

TEST_CASE("fval extended: Matrix3d round trip") {
  SFMatrix3d m{};
  double k = 0.0;
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c)
      m.matrix[r][c] = (k += 0.1);
  std::string wire = formatValue(X3DFieldType::SFMatrix3d, std::any(m));
  auto m2 = std::any_cast<SFMatrix3d>(
      parseValue(X3DFieldType::SFMatrix3d, wire));
  bool eq = true;
  for (int r = 0; r < 3 && eq; ++r)
    for (int c = 0; c < 3 && eq; ++c)
      if (!floatsNear(static_cast<float>(m.matrix[r][c]),
                      static_cast<float>(m2.matrix[r][c])))
        eq = false;
  CHECK_MESSAGE((eq), "SFMatrix3d round-trips");
}

TEST_CASE("fval extended: Matrix4d row major") {
  // Row-major: m[0][0] first, m[3][3] last.
  SFMatrix4d m{};
  double k = 1.0;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      m.matrix[r][c] = (k += 1.0);
  std::string wire = formatValue(X3DFieldType::SFMatrix4d, std::any(m));
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 16), "SFMatrix4d emits exactly 16 doubles");
  CHECK_MESSAGE((t[0] == "2"), "SFMatrix4d m[0][0] is first (row-major)");
  CHECK_MESSAGE((t[15] == "17"), "SFMatrix4d m[3][3] is last (row-major)");
}

TEST_CASE("fval extended: MFMatrix4f round trip") {
  // Two 4x4 matrices concatenated.
  SFMatrix4f a{}, b{};
  float k = 0.0f;
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      a.matrix[r][c] = (k += 1.0f);
  for (int r = 0; r < 4; ++r)
    for (int c = 0; c < 4; ++c)
      b.matrix[r][c] = (k += 1.0f);
  std::vector<SFMatrix4f> mfs{a, b};
  std::string wire = formatValue(X3DFieldType::MFMatrix4f, std::any(mfs));
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 32), "MFMatrix4f emits 32 tokens for 2 matrices");
  auto back = std::any_cast<std::vector<SFMatrix4f>>(
      parseValue(X3DFieldType::MFMatrix4f, wire));
  CHECK_MESSAGE((back.size() == 2), "MFMatrix4f parses back to 2 matrices");
  bool eq = true;
  for (int r = 0; r < 4 && eq; ++r)
    for (int c = 0; c < 4 && eq; ++c)
      if (a.matrix[r][c] != back[0].matrix[r][c])
        eq = false;
  CHECK_MESSAGE((eq), "MFMatrix4f first matrix cell-by-cell matches");
  for (int r = 0; r < 4 && eq; ++r)
    for (int c = 0; c < 4 && eq; ++c)
      if (b.matrix[r][c] != back[1].matrix[r][c])
        eq = false;
  CHECK_MESSAGE((eq), "MFMatrix4f second matrix cell-by-cell matches");
}
// 2. SFImage / MFImage — packing, empty form, hex (§5.3.6)
TEST_CASE("fval extended: image empty") {
  // Default SFImage is (0 0 0). Round-trip the empty form.
  SFImage img{};
  img.width = 0; img.height = 0; img.numComponents = 0;
  std::string wire = formatValue(X3DFieldType::SFImage, std::any(img));
  CHECK_MESSAGE((wire == "0 0 0"), "SFImage empty (0 0 0) round-trips to '0 0 0'");
  auto img2 = std::any_cast<SFImage>(parseValue(X3DFieldType::SFImage, wire));
  CHECK_MESSAGE((img2.width == 0 && img2.height == 0 && img2.numComponents == 0),
        "SFImage empty round-trip preserves zero header");
  CHECK_MESSAGE((img2.data.empty()), "SFImage empty data vector is empty");
}

TEST_CASE("fval extended: image one component") {
  // 1-component: each pixel is one byte.
  SFImage img{1, 1, 1, {0xFF}};
  std::string wire = formatValue(X3DFieldType::SFImage, std::any(img));
  CHECK_MESSAGE((wire == "1 1 1 255"), "SFImage 1-component 0xFF emits '1 1 1 255'");
  auto img2 = std::any_cast<SFImage>(parseValue(X3DFieldType::SFImage, wire));
  CHECK_MESSAGE((img2.data.size() == 1 && img2.data[0] == 0xFF),
        "SFImage 1-component round-trip preserves byte value");
}

TEST_CASE("fval extended: image three component packing") {
  // 3-component: high byte first. Pixel 0xFF0000 (red) must pack to "16711680".
  SFImage img{1, 1, 3, {0xFF, 0x00, 0x00}};
  std::string wire = formatValue(X3DFieldType::SFImage, std::any(img));
  // 0xFF0000 = 16711680 decimal.
  CHECK_MESSAGE((contains(wire, "16711680")),
        "SFImage 3-component packs high-byte-first (red=16711680)");
  auto img2 = std::any_cast<SFImage>(parseValue(X3DFieldType::SFImage, wire));
  CHECK_MESSAGE((img2.data.size() == 3 && img2.data[0] == 0xFF && img2.data[1] == 0x00 &&
        img2.data[2] == 0x00),
        "SFImage 3-component unpacks to red byte sequence");
}

TEST_CASE("fval extended: image four component") {
  // 4-component RGBA: 0x0000FF80 (semi-transparent blue).
  SFImage img{1, 1, 4, {0x00, 0x00, 0xFF, 0x80}};
  std::string wire = formatValue(X3DFieldType::SFImage, std::any(img));
  // 0x0000FF80 = 65408 decimal.
  CHECK_MESSAGE((contains(wire, "65408")),
        "SFImage 4-component packs RGBA high-byte-first");
  auto img2 = std::any_cast<SFImage>(parseValue(X3DFieldType::SFImage, wire));
  CHECK_MESSAGE((img2.data.size() == 4 && img2.data[0] == 0x00 &&
        img2.data[1] == 0x00 && img2.data[2] == 0xFF && img2.data[3] == 0x80),
        "SFImage 4-component unpacks RGBA in byte order");
}

TEST_CASE("fval extended: image hex pixel") {
  // The spec allows hex pixel tokens (e.g. "0xFF0000"). Parse must accept them.
  auto img = std::any_cast<SFImage>(
      parseValue(X3DFieldType::SFImage, "1 1 3 0xFF0000"));
  CHECK_MESSAGE((img.width == 1 && img.height == 1 && img.numComponents == 3),
        "SFImage hex-form parses header");
  CHECK_MESSAGE((img.data.size() == 3 && img.data[0] == 0xFF && img.data[1] == 0x00 &&
        img.data[2] == 0x00),
        "SFImage hex-form pixel decodes to bytes");
}

TEST_CASE("fval extended: image two by two") {
  // 2x2 image with 4 bytes per pixel.
  SFImage img{2, 2, 4, {0x11, 0x22, 0x33, 0x44,
                        0x55, 0x66, 0x77, 0x88,
                        0x99, 0xAA, 0xBB, 0xCC,
                        0xDD, 0xEE, 0xFF, 0x00}};
  std::string wire = formatValue(X3DFieldType::SFImage, std::any(img));
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 3 + 4), "SFImage 2x2 emits 3 header + 4 packed-pixel tokens");
  auto img2 = std::any_cast<SFImage>(parseValue(X3DFieldType::SFImage, wire));
  CHECK_MESSAGE((img2.data == img.data), "SFImage 2x2 byte-for-byte round-trip");
}

TEST_CASE("fval extended: MFImage") {
  SFImage a{1, 1, 1, {0x42}};
  SFImage b{2, 1, 3, {0xFF, 0x00, 0x00, 0x00, 0xFF, 0x00}};
  std::vector<SFImage> mfs{a, b};
  std::string wire = formatValue(X3DFieldType::MFImage, std::any(mfs));
  // Image 1: 1x1 nc=1 -> 3 header + 1 packed-pixel = 4 tokens.
  // Image 2: 2x1 nc=3 -> 3 header + 2 packed-pixels = 5 tokens.
  // Combined: 9 tokens.
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 9), "MFImage of two images emits 4 + 5 tokens");
  auto back = std::any_cast<std::vector<SFImage>>(
      parseValue(X3DFieldType::MFImage, wire));
  CHECK_MESSAGE((back.size() == 2), "MFImage parses back to 2 images");
  CHECK_MESSAGE((back[0].data == a.data && back[1].data == b.data),
        "MFImage per-image byte sequence preserved");
}
// 3. SFColorRGBA — distinct from SFColor; 4-component emission (§5.3.3)
TEST_CASE("fval extended: color RGBA emits four components") {
  SFColorRGBA c{0.25f, 0.5f, 0.75f, 1.0f};
  std::string wire = formatValue(X3DFieldType::SFColorRGBA, std::any(c));
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 4),
        "SFColorRGBA emits exactly 4 floats (distinct from SFColor's 3)");
  CHECK_MESSAGE((t[3] == "1" || t[3] == "1.0" || t[3] == "1.000000"),
        "SFColorRGBA 4th token is the alpha component");
}

TEST_CASE("fval extended: color RGBA distinct from color") {
  // Same first three components; the SFColor wire form has 3 tokens, SFColorRGBA
  // has 4. The type system must distinguish them at format time.
  SFColor c3{0.1f, 0.2f, 0.3f};
  SFColorRGBA c4{0.1f, 0.2f, 0.3f, 0.4f};
  std::string w3 = formatValue(X3DFieldType::SFColor, std::any(c3));
  std::string w4 = formatValue(X3DFieldType::SFColorRGBA, std::any(c4));
  CHECK_MESSAGE((split(w3).size() == 3), "SFColor emits 3 tokens");
  CHECK_MESSAGE((split(w4).size() == 4), "SFColorRGBA emits 4 tokens");
  CHECK_MESSAGE((w4.find("0.4") != std::string::npos),
        "SFColorRGBA carries the alpha (4th) component on the wire");
}

TEST_CASE("fval extended: color RGBA round trip") {
  SFColorRGBA c{0.1f, 0.2f, 0.3f, 0.9f};
  std::string wire = formatValue(X3DFieldType::SFColorRGBA, std::any(c));
  auto c2 = std::any_cast<SFColorRGBA>(
      parseValue(X3DFieldType::SFColorRGBA, wire));
  CHECK_MESSAGE((floatsNear(c.r, c2.r) && floatsNear(c.g, c2.g) &&
        floatsNear(c.b, c2.b) && floatsNear(c.a, c2.a)),
        "SFColorRGBA round-trips all 4 components");
}

TEST_CASE("fval extended: color RGBA parse defaults") {
  // Spec default is (0 0 0 0); parser must zero-fill missing alpha.
  auto c = std::any_cast<SFColorRGBA>(
      parseValue(X3DFieldType::SFColorRGBA, "0.5 0.5 0.5"));
  CHECK_MESSAGE((floatsNear(c.r, 0.5f) && floatsNear(c.g, 0.5f) &&
        floatsNear(c.b, 0.5f) && c.a == 0.0f),
        "SFColorRGBA parser zero-fills missing alpha");
}

TEST_CASE("fval extended: MFColor RGBA round trip") {
  std::vector<SFColorRGBA> v{{0.1f, 0.2f, 0.3f, 0.4f},
                             {0.5f, 0.6f, 0.7f, 0.8f}};
  std::string wire = formatValue(X3DFieldType::MFColorRGBA, std::any(v));
  auto v2 = std::any_cast<std::vector<SFColorRGBA>>(
      parseValue(X3DFieldType::MFColorRGBA, wire));
  CHECK_MESSAGE((v2.size() == 2), "MFColorRGBA round-trips count");
  bool eq = true;
  for (std::size_t i = 0; i < v.size() && eq; ++i)
    for (int k = 0; k < 4; ++k) {
      float a = (&v[i].r)[k], b = (&v2[i].r)[k];
      if (!floatsNear(a, b))
        eq = false;
    }
  CHECK_MESSAGE((eq), "MFColorRGBA per-element all 4 components preserved");
}
// 4. MFString bracket handling
TEST_CASE("fval extended: MFString bare") {
  // Bare form (the canonical wire form for parseValue).
  auto v = std::any_cast<std::vector<std::string>>(
      parseValue(X3DFieldType::MFString, "\"a\" \"b c\" \"d\""));
  CHECK_MESSAGE((v.size() == 3 && v[0] == "a" && v[1] == "b c" && v[2] == "d"),
        "MFString bare form parses 3 quoted elements");
}

TEST_CASE("fval extended: MFString empty") {
  // Empty input -> empty vector (not an error).
  auto v = std::any_cast<std::vector<std::string>>(
      parseValue(X3DFieldType::MFString, ""));
  CHECK_MESSAGE((v.empty()), "MFString empty input -> empty vector");
}

TEST_CASE("fval extended: MFString round trip") {
  std::vector<std::string> v{"hello", "world", "with \"quote\" and \\ slash"};
  std::string wire = formatValue(X3DFieldType::MFString, std::any(v));
  auto v2 = std::any_cast<std::vector<std::string>>(
      parseValue(X3DFieldType::MFString, wire));
  CHECK_MESSAGE((v == v2), "MFString round-trip preserves embedded \\\" and \\\\");
}

TEST_CASE("fval extended: MFString escapes") {
  // Escaped backslash and quote in the wire form must decode correctly.
  auto v = std::any_cast<std::vector<std::string>>(
      parseValue(X3DFieldType::MFString, "\"a\\\"b\" \"c\\\\d\""));
  CHECK_MESSAGE((v.size() == 2 && v[0] == "a\"b" && v[1] == "c\\d"),
        "MFString \\\" and \\\\ escape sequences decode");
}

TEST_CASE("fval extended: MFString bracket symmetry") {
  // VRML writer brackets MF values as `[ "a" "b" ]`. parseValue must
  // accept the bracketed form so a wire string harvested from VRML output
  // parses the same as the bare form.
  std::string bracketed = "[ \"a\" \"b\" \"c\" ]";
  auto v = std::any_cast<std::vector<std::string>>(
      parseValue(X3DFieldType::MFString, bracketed));
  CHECK_MESSAGE((v.size() == 3 && v[0] == "a" && v[1] == "b" && v[2] == "c"),
        "MFString parseValue strips leading '[' and trailing ']'");
}
// 5. parseEnumString / stripEnumQuotes — uniform across sites
TEST_CASE("fval extended: strip enum quotes") {
  // Direct call: bare token unchanged.
  CHECK_MESSAGE((stripEnumQuotes("FLY") == "FLY"),
        "stripEnumQuotes: bare token unchanged");
  // Quoted: stripped.
  CHECK_MESSAGE((stripEnumQuotes("\"FLY\"") == "FLY"),
        "stripEnumQuotes: quoted token has quotes removed");
  // Mixed (multiple quoted tokens in one run, as the wire form arrives):
  CHECK_MESSAGE((stripEnumQuotes("\"FLY\" \"EXAMINE\"") == "FLY EXAMINE"),
        "stripEnumQuotes: runs of quoted tokens collapse to bare run");
  // Empty stays empty.
  CHECK_MESSAGE((stripEnumQuotes("") == ""), "stripEnumQuotes: empty stays empty");
  CHECK_MESSAGE((stripEnumQuotes("\"NONEXISTENT_TOKEN\"") == "NONEXISTENT_TOKEN"),
        "stripEnumQuotes: preserves unknown tokens");
}

// 6. fmtFloat / fmtDouble locale
TEST_CASE("fval extended: float format locale independent") {
  // Install a comma-decimal locale if available; format must still use '.'.
  bool installed = false;
  try {
    std::locale::global(std::locale("de_DE.UTF-8"));
    installed = true;
  } catch (...) {
    try {
      std::locale::global(std::locale("de_DE"));
      installed = true;
    } catch (...) {
      installed = false;
    }
  }
  if (!installed) {
    MESSAGE("comma-decimal locale unavailable; skipping locale assertions");
    return;
  }
  std::string sf = formatValue(X3DFieldType::SFFloat, std::any(3.14159f));
  std::string sd = formatValue(X3DFieldType::SFDouble, std::any(2.71828));
  CHECK_MESSAGE((contains(sf, ".")), "SFFloat under de_DE: still uses '.' decimal");
  CHECK_MESSAGE((!contains(sf, ",")), "SFFloat under de_DE: no ',' separator");
  CHECK_MESSAGE((contains(sd, ".")), "SFDouble under de_DE: still uses '.' decimal");
  CHECK_MESSAGE((!contains(sd, ",")), "SFDouble under de_DE: no ',' separator");

  // Read side: '.' input must still parse under comma locale.
  float fb = std::any_cast<float>(parseValue(X3DFieldType::SFFloat, "3.14159"));
  CHECK_MESSAGE((fb > 3.14f && fb < 3.15f),
        "SFFloat under de_DE: parses '.' input");
  double db = std::any_cast<double>(parseValue(X3DFieldType::SFDouble, "2.71828"));
  CHECK_MESSAGE((db > 2.71 && db < 2.72),
        "SFDouble under de_DE: parses '.' input");
  std::locale::global(std::locale::classic());
}

TEST_CASE("fval extended: float format locale NaN") {
  // Under default locale, format a non-integer float: must use '.'.
  std::string sf = formatValue(X3DFieldType::SFFloat, std::any(0.5f));
  CHECK_MESSAGE((contains(sf, ".")), "SFFloat default locale: '.' decimal");
  CHECK_MESSAGE((!contains(sf, ",")), "SFFloat default locale: no ',' separator");
}

TEST_CASE("fval extended: float parse rejects comma") {
  // Comma-decimal input: std::from_chars reads the leading integer '3' and
  // stops at the ',' (it never accepts ',' as a decimal separator). The result
  // is 3.0 (not the locale-interpreted 3.14) — i.e. the wire value is not
  // silently converted under a comma locale. The trailing ',' would otherwise
  // corrupt the parse.
  float v = std::any_cast<float>(parseValue(X3DFieldType::SFFloat, "3,14"));
  CHECK_MESSAGE((v == 3.0f),
        "SFFloat: comma-decimal input parses only the integer prefix "
        "(locale-independent; '.' is the only decimal point accepted)");
}
// 7. SFRotation / MFRotation — angle in radians; round-trip (§5.3.13)
TEST_CASE("fval extended: rotation default") {
  // Spec default: (0 0 1 0).
  SFRotation r{};
  r.x = 0; r.y = 0; r.z = 1; r.angle = 0;
  std::string wire = formatValue(X3DFieldType::SFRotation, std::any(r));
  CHECK_MESSAGE((wire == "0 0 1 0"),
        "SFRotation default wire form matches spec (0 0 1 0)");
}

TEST_CASE("fval extended: rotation custom round trip") {
  // 90 degrees about Z, expressed in radians.
  SFRotation r{0.0f, 0.0f, 1.0f, 1.5707963f};
  std::string wire = formatValue(X3DFieldType::SFRotation, std::any(r));
  auto r2 = std::any_cast<SFRotation>(
      parseValue(X3DFieldType::SFRotation, wire));
  CHECK_MESSAGE((floatsNear(r.x, r2.x) && floatsNear(r.y, r2.y) &&
        floatsNear(r.z, r2.z) && floatsNear(r.angle, r2.angle, 1e-4f)),
        "SFRotation round-trips (axis + angle in radians)");
}

TEST_CASE("fval extended: rotation axis vector") {
  // Non-trivial axis: rotate about (1,1,0)/sqrt(2) by PI/3.
  SFRotation r{0.7071068f, 0.7071068f, 0.0f, 1.0471976f};
  std::string wire = formatValue(X3DFieldType::SFRotation, std::any(r));
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 4), "SFRotation emits 4 floats (x y z angle)");
  CHECK_MESSAGE((t[3] != "0" && t[3] != "0.0"),
        "SFRotation angle in radians (not degrees / not zero)");
}

TEST_CASE("fval extended: MFRotation round trip") {
  std::vector<SFRotation> v{{0, 0, 1, 0},
                            {1, 0, 0, 3.14159265f},
                            {0.5f, 0.5f, 0.5f, 0.7853981f}};
  std::string wire = formatValue(X3DFieldType::MFRotation, std::any(v));
  auto t = split(wire);
  CHECK_MESSAGE((t.size() == 12), "MFRotation of 3 emits 12 tokens");
  auto v2 = std::any_cast<std::vector<SFRotation>>(
      parseValue(X3DFieldType::MFRotation, wire));
  CHECK_MESSAGE((v2.size() == 3), "MFRotation round-trips count");
  bool eq = true;
  for (std::size_t i = 0; i < v.size() && eq; ++i)
    for (int k = 0; k < 4; ++k) {
      float a = (&v[i].x)[k], b = (&v2[i].x)[k];
      if (!floatsNear(a, b, 1e-4f))
        eq = false;
    }
  CHECK_MESSAGE((eq), "MFRotation per-rotation all 4 components preserved");
}

TEST_CASE("fval extended: rotation parse zero axis") {
  // Degenerate: zero axis vector (rotation undefined) must still parse
  // without crashing (spec allows any x/y/z; default axis is (0 0 1)).
  auto r = std::any_cast<SFRotation>(
      parseValue(X3DFieldType::SFRotation, "0 0 0 1.5"));
  CHECK_MESSAGE((floatsNear(r.angle, 1.5f)),
        "SFRotation: parses zero-axis vector without crash");
}
// 7. Shortest-round-trip float formatting
TEST_CASE("fval extended: shortest round trip formatting") {
  // Shortest round-trip formatting keeps 0.9f as "0.9".
  auto sf = [](float v) {
    return formatValue(X3DFieldType::SFFloat, std::any(v));
  };
  auto sd = [](double v) {
    return formatValue(X3DFieldType::SFDouble, std::any(v));
  };
  CHECK_MESSAGE((sf(0.9f) == "0.9"), ("0.9f prints as 0.9, got " + sf(0.9f)));
  CHECK_MESSAGE((sf(0.1f) == "0.1"), "0.1f prints as 0.1");
  CHECK_MESSAGE((sf(1.570796f) == "1.570796"), "1.570796f keeps its authored digits");
  CHECK_MESSAGE((sf(2.0f) == "2"), "integral float stays undotted");
  CHECK_MESSAGE((sf(-0.25f) == "-0.25"), "negative exact float");
  CHECK_MESSAGE((sd(0.9) == "0.9"), "0.9 double prints as 0.9");
  CHECK_MESSAGE((sd(2.0) == "2"), "integral double stays undotted");

  // Round-trip exactness: shortest form must parse back bit-identical.
  for (float v : {0.9f, 0.1f, 1.570796f, 3.14159265f, 1e-7f, 1.0e20f, -0.25f,
                  16777217.0f}) {
    float back = std::any_cast<float>(parseValue(X3DFieldType::SFFloat, sf(v)));
    CHECK_MESSAGE((back == v), ("float round-trips exactly: " + sf(v)));
  }
  for (double v : {0.9, 1e-12, 2.718281828459045, -1.0e120}) {
    double back =
        std::any_cast<double>(parseValue(X3DFieldType::SFDouble, sd(v)));
    CHECK_MESSAGE((back == v), ("double round-trips exactly: " + sd(v)));
  }
}

TEST_CASE("fval precision: round the stored type and cap significant digits") {
  using enum X3DFieldType;
  const WriterOptions four{.significantDigits = 4};
  CHECK(formatValue(SFFloat, 1.2345f, four) == "1.235");
  CHECK(formatValue(SFDouble, 1.2345, four) == "1.234");
  CHECK(formatValue(SFDouble, 99999.9, four) == "1e+05");
  CHECK(formatValue(SFDouble, -0.0, four) == "0");
  CHECK(formatValue(SFDouble, 1.9876, WriterOptions{.significantDigits = 1}) == "2");
  CHECK(formatValue(SFFloat, 0.9f, WriterOptions{.significantDigits = 12}) == "0.9");
  CHECK(formatValue(SFDouble, 0.9, WriterOptions{.significantDigits = 17}) == "0.9");
}

TEST_CASE("fval precision: numeric tuples and lists use component-wise rounding") {
  using enum X3DFieldType;
  const struct {
    X3DFieldType single;
    X3DFieldType multiple;
    int components;
  } types[] = {
      {SFFloat, MFFloat, 1},       {SFDouble, MFDouble, 1},
      {SFVec2f, MFVec2f, 2},       {SFVec2d, MFVec2d, 2},
      {SFVec3f, MFVec3f, 3},       {SFVec3d, MFVec3d, 3},
      {SFVec4f, MFVec4f, 4},       {SFVec4d, MFVec4d, 4},
      {SFColor, MFColor, 3},       {SFColorRGBA, MFColorRGBA, 4},
      {SFRotation, MFRotation, 4}, {SFMatrix3f, MFMatrix3f, 9},
      {SFMatrix3d, MFMatrix3d, 9}, {SFMatrix4f, MFMatrix4f, 16},
      {SFMatrix4d, MFMatrix4d, 16},
  };
  const WriterOptions options{.significantDigits = 4};
  for (const auto &[single, multiple, components] : types) {
    const int singleType = static_cast<int>(single); // clang 14: no binding capture
    CAPTURE(singleType);
    std::string tuple = "0.123456789";
    std::string rounded = "0.1235";
    for (int i = 1; i < components; ++i) {
      tuple += " 0.987654321";
      rounded += " 0.9877";
    }
    CHECK(formatValue(single, parseValue(single, tuple), options) == rounded);
    CHECK(formatValue(multiple, parseValue(multiple, tuple + " " + tuple), options) ==
          rounded + " " + rounded);
  }
}

TEST_CASE("fval precision: excluded fields retain their wire values") {
  using enum X3DFieldType;
  const WriterOptions options{.significantDigits = 4};
  CHECK(formatValue(MFTime, parseValue(MFTime, "1.23456789 123456789.12"), options) ==
        "1.23456789 1.2345678912e+08");
  CHECK(formatValue(SFInt32, 12345678, options) == "12345678");
  CHECK(formatValue(SFString, std::string("0.12345678"), options) == "0.12345678");
  CHECK(formatValue(SFQuaternion, core::SFQuaternion{0.12345678, 0, 0, 1}, options) ==
        "0.12345678 0 0 1");
}

// X3D 4.1 SFQuaternion / MFQuaternion: four doubles x y z w (GaussianSplats).
TEST_CASE("fval extended: SFQuaternion and MFQuaternion wire") {
  using x3d::core::SFQuaternion;
  using x3d::core::X3DFieldType;
  auto q = std::any_cast<SFQuaternion>(parseValue(X3DFieldType::SFQuaternion, "0 0 0.7071 0.7071"));
  CHECK(q.z == doctest::Approx(0.7071));
  CHECK(q.w == doctest::Approx(0.7071));
  CHECK(split(formatValue(X3DFieldType::SFQuaternion, std::any(SFQuaternion{0, 0, 0, 1}))) ==
        std::vector<std::string>{"0", "0", "0", "1"});
  auto mq = std::any_cast<std::vector<SFQuaternion>>(
      parseValue(X3DFieldType::MFQuaternion, "0 0 0 1, 0.5 0.5 0.5 0.5"));
  REQUIRE(mq.size() == 2);
  CHECK(mq[1] == SFQuaternion{0.5, 0.5, 0.5, 0.5});
  auto back = std::any_cast<std::vector<SFQuaternion>>(
      parseValue(X3DFieldType::MFQuaternion, formatValue(X3DFieldType::MFQuaternion, std::any(mq))));
  CHECK(back == mq);
}

} // namespace


TEST_CASE("fval extended: negative zero keeps its sign through format and parse") {
  CHECK(fmtFloat(-0.0f) == "-0");
  CHECK(fmtDouble(-0.0) == "-0");
  CHECK(fmtFloat(0.0f) == "0");
  CHECK(std::signbit(parseFloat(fmtFloat(-0.0f))));
  CHECK(std::signbit(parseDouble(fmtDouble(-0.0))));
  const std::string wire = formatValue(core::X3DFieldType::SFVec3f, std::any(core::SFVec3f{-0.0f, 0.0f, 1.0f}));
  CHECK(wire == "-0 0 1");
  const auto back = std::any_cast<core::SFVec3f>(parseValue(core::X3DFieldType::SFVec3f, wire));
  CHECK(std::signbit(back.x));
  CHECK_FALSE(std::signbit(back.y));
}

namespace {

struct FieldDefaultRow {
  const char *node;
  const char *field;
  const char *uomDefault;  // nullptr: the UOM states none
};

constexpr FieldDefaultRow kFieldDefaults[] = {
#include "field_defaults_4_1.gen.inc"
};

// §5.3: "The default value of an uninitialized <type> field is ...".
std::string uninitializedDefault(core::X3DFieldType type) {
  using T = core::X3DFieldType;
  switch (type) {
    case T::SFBool: return "FALSE";
    case T::SFTime: return "-1";
    case T::SFRotation: return "0 0 1 0";
    case T::SFMatrix3f: case T::SFMatrix3d: return "1 0 0 0 1 0 0 0 1";
    case T::SFMatrix4f: case T::SFMatrix4d: return "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1";
    case T::SFImage: return "0 0 0";
    case T::SFInt32: case T::SFFloat: case T::SFDouble: return "0";
    case T::SFVec2f: case T::SFVec2d: return "0 0";
    case T::SFVec3f: case T::SFVec3d: case T::SFColor: return "0 0 0";
    case T::SFColorRGBA: return "0 0 0 0";
    case T::SFVec4f: case T::SFVec4d: return "0 0 0 1";
    default: return "";  // SFString and every MF type: empty
  }
}

}  // namespace

TEST_CASE("every generated node field starts at its UOM or uninitialized type default") {
  std::size_t checked = 0;
  for (const auto &row : kFieldDefaults) {
    const auto node = nodes::createX3DNode(row.node);
    REQUIRE_MESSAGE(node, row.node);
    const core::FieldInfo *info = nullptr;
    for (const auto &field : node->fields())
      if (field.x3dName == row.field) info = &field;
    if (!info || !info->get) continue;  // document attributes such as DEF and class
    CAPTURE(row.node);
    CAPTURE(row.field);
    if (info->getEnumString) {
      // A closed enumeration without a stated default holds its first token.
      if (row.uomDefault) CHECK(info->getEnumString(*node) == stripEnumQuotes(row.uomDefault));
    } else {
      const std::string expected = row.uomDefault ? row.uomDefault : uninitializedDefault(info->type);
      CHECK(formatValue(info->type, info->get(*node)) == formatValue(info->type, parseValue(info->type, expected)));
    }
    ++checked;
  }
  CHECK(checked > 3000);
}
