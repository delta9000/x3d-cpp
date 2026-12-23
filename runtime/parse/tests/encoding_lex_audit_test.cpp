#include "doctest/doctest.h"
// Parse front-door encoding detection and lexical decoding.

#include "Encoding.hpp"
#include "Inflate.hpp"
#include "JsonLite.hpp"
#include "NumberRun.hpp"
#include "VrmlTokenizer.hpp"

#include <any>
#include <cstdint>
#include <cstring>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using x3d::codec::Encoding;
using x3d::codec::VrmlToken;
using x3d::codec::VrmlTokenizer;
using x3d::codec::inflateGzip;
using x3d::codec::isGzip;
using x3d::codec::sniff;
using x3d::codec::sniffByContent;
using x3d::codec::sniffByExtension;
using x3d::json::parseComplete;

namespace {

bool threwRuntimeError(const std::function<void()> &fn) {
  try {
    fn();
  } catch (const std::runtime_error &) {
    return true;
  } catch (...) {
  }
  return false;
}
// 1. Encoding::sniff precedence.
TEST_CASE("encoding lex audit: sniff precedence") {

  // Content overrides a wrong extension (.wrl file that is really X3D
  // ClassicVRML).
  CHECK_MESSAGE((sniff("mislabeled.wrl", "#X3D V4.0 utf8\n") == Encoding::ClassicVRML),
        "content overrides .wrl extension (really #X3D -> ClassicVRML)");

  // JSON content with .x3d extension -> content wins -> JSON.
  CHECK_MESSAGE((sniff("mislabeled.x3d",
              "{\"X3D\":{\"@version\":\"4.0\"}}") == Encoding::JSON),
        "content overrides .x3d extension (really JSON -> JSON)");

  // Pure #X3D V3.0 utf8 charset-suffix header is recognised as ClassicVRML.
  CHECK_MESSAGE((sniffByContent("#X3D V3.0 utf8\n") == Encoding::ClassicVRML),
        "#X3D V3.0 utf8 charset-suffix header -> ClassicVRML");

  // Extension fallback when content is inconclusive.
  CHECK_MESSAGE((sniff("plain.json", "this is not any X3D encoding") == Encoding::JSON),
        "extension is the fallback when content is inconclusive");

  // Extension stripping: .wrl.gz -> VRML97, .x3dvz -> ClassicVRML.
  CHECK_MESSAGE((sniffByExtension("model.wrl.gz") == Encoding::VRML97),
        ".wrl.gz strips .gz -> VRML97");
  CHECK_MESSAGE((sniffByExtension("model.x3dvz") == Encoding::ClassicVRML),
        ".x3dvz -> ClassicVRML (compressed extension variant)");

  // gzip magic detected by content sniff, classified as Unknown (caller
  // inflates then re-sniffs).
  std::string gzMagic = std::string("\x1f\x8b\x08\x00", 4);
  CHECK_MESSAGE((isGzip(gzMagic)), "isGzip: magic 1f 8b detected");
  CHECK_MESSAGE((sniffByContent(gzMagic) == Encoding::Unknown),
        "gzip payload classified Unknown (caller inflates first)");
}
// 2. Inflate::inflateGzip round-trip + malformed-input rejection.

// Bytes produced by: printf "hello synthetic" | gzip -n -c | xxd -p
// Hand-checked: gzip header (1f 8b 08 00 00 00 00 00 00 03) + DEFLATE body +
// CRC32 (4) + ISIZE (4) = 35 bytes.
const unsigned char kSyntheticGzip[] = {
    0x1f, 0x8b, 0x08, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x03, 0xcb, 0x48,
    0xcd, 0xc9, 0xc9, 0x57, 0x28, 0xae, 0xcc, 0x2b, 0xc9, 0x48, 0x2d, 0xc9,
    0x4c, 0x06, 0x00, 0x3c, 0x5e, 0xb7, 0xc0, 0x0f, 0x00, 0x00, 0x00,
};

TEST_CASE("encoding lex audit: inflate") {

  // Synthetic round-trip.
  std::string gz(reinterpret_cast<const char *>(kSyntheticGzip),
                 sizeof(kSyntheticGzip));
  CHECK_MESSAGE((isGzip(gz)), "inflate: synthetic stream has gzip magic");
  std::string out = inflateGzip(gz);
  CHECK_MESSAGE((out == "hello synthetic"),
        "inflate: synthetic stream round-trips to 'hello synthetic'");
  CHECK_MESSAGE((out.size() == 15),
        "inflate: inflated size matches input length (15 bytes)");

  // Bad magic (1f 8c instead of 1f 8b).
  std::string badMagic = gz;
  badMagic[1] = 0x8c;
  CHECK_MESSAGE((threwRuntimeError([&] { inflateGzip(badMagic); })),
        "inflate: bad magic throws runtime_error");

  // Wrong CM (0x00 instead of DEFLATE/0x08).
  std::string wrongCm = gz;
  wrongCm[2] = 0x00;
  CHECK_MESSAGE((threwRuntimeError([&] { inflateGzip(wrongCm); })),
        "inflate: wrong CM (0x00) throws runtime_error");

  // Truncated (less than 18 bytes: header + footer minimum).
  std::string truncated(gz.data(), 10);
  CHECK_MESSAGE((threwRuntimeError([&] { inflateGzip(truncated); })),
        "inflate: truncated (<18 bytes) throws runtime_error");

  // CRC mismatch: flip a bit in the trailing CRC32.
  std::string badCrc = gz;
  badCrc[gz.size() - 8] ^= 0xFF; // toggle all bits in the low CRC byte
  CHECK_MESSAGE((threwRuntimeError([&] { inflateGzip(badCrc); })),
        "inflate: CRC32 mismatch throws runtime_error");

  // ISIZE mismatch: flip a bit in the trailing ISIZE (last 4 bytes).
  std::string badISize = gz;
  badISize[gz.size() - 1] ^= 0xFF;
  CHECK_MESSAGE((threwRuntimeError([&] { inflateGzip(badISize); })),
        "inflate: ISIZE mismatch throws runtime_error");

  // FEXTRA / FNAME / FCOMMENT / FHCRC header flags: construct a stream whose
  // gzip header sets each optional flag in turn and ensure inflateGzip walks
  // past them rather than choking on the extra bytes.
  auto setFlag = [](std::string base, unsigned char flag) {
    base[3] |= flag;
    return base;
  };
  for (unsigned char flag : {0x02, 0x04, 0x08, 0x10}) {
    std::string g = setFlag(gz, flag);
    bool threw = threwRuntimeError([&] { inflateGzip(g); });
    // FEXTRA / FNAME / FCOMMENT / FHCRC inflate fine only when the optional
    // section data is well-formed. For our bare 35-byte fixture, setting any
    // of these flags without appending the section data must throw (truncated
    // header). This proves the parser walks the flag bits instead of assuming
    // a minimal header.
    CHECK_MESSAGE((threw), ("inflate: flag 0x" + std::to_string(flag) +
                     " on a minimal stream throws (header walker active)"));
  }
}
// 3. VrmlTokenizer: punctuation, comments, comma, numbers, escapes.
TEST_CASE("encoding lex audit: VRML tokenizer") {

  // Header-line skip via firstLineIsHeader.
  VrmlTokenizer h("#X3D V4.0 utf8\nPROFILE Interchange\n",
                  /*firstLineIsHeader=*/true);
  CHECK_MESSAGE((h.next().isWord("PROFILE")), "tok: header-line skipped -> PROFILE");
  CHECK_MESSAGE((h.next().isWord("Interchange")),
        "tok: PROFILE arg read as Identifier");

  // Comment-to-EOL and comma-as-delimiter in one stream.
  VrmlTokenizer m("Shape { # size comment\n size 2, 2 2 }");
  CHECK_MESSAGE((m.next().isWord("Shape")), "tok: Shape identifier");
  CHECK_MESSAGE((m.next().isPunct('{')), "tok: { punct");
  CHECK_MESSAGE((m.next().isWord("size")), "tok: comment-to-EOL skipped before 'size'");
  CHECK_MESSAGE((m.next().text == "2"), "tok: number 2 (1st)");
  CHECK_MESSAGE((m.next().text == "2"), "tok: comma is whitespace -> number 2 (2nd)");
  CHECK_MESSAGE((m.next().text == "2"), "tok: bare token run -> number 2 (3rd)");
  CHECK_MESSAGE((m.next().isPunct('}')), "tok: } punct");
  CHECK_MESSAGE((m.atEnd()), "tok: stream exhausted");

  // Quoted-string unescape: \" -> ", \\ -> \.
  VrmlTokenizer s(R"(name "he said \"hi\" \\ end")");
  CHECK_MESSAGE((s.next().isWord("name")), "tok: bare word before string");
  VrmlToken str = s.next();
  CHECK_MESSAGE((str.kind == VrmlToken::Kind::String && str.isString),
        "tok: quoted string flagged isString");
  CHECK_MESSAGE((str.text == "he said \"hi\" \\ end"),
        "tok: \\\" -> \", \\\\ -> \\ in string lexeme");

  // Bare-token number lexing: ".5" "+.5" "-1.5" "1.".
  auto single = [](std::string_view s) {
    VrmlTokenizer t(s);
    return t.next();
  };
  VrmlToken a = single(".5");
  CHECK_MESSAGE((a.kind == VrmlToken::Kind::Number && a.text == ".5"),
        "tok: '.5' lexes as single Number token");
  VrmlToken b = single("+.5");
  CHECK_MESSAGE((b.kind == VrmlToken::Kind::Number && b.text == "+.5"),
        "tok: '+.5' lexes as single Number token");
  VrmlToken c = single("-1.5");
  CHECK_MESSAGE((c.kind == VrmlToken::Kind::Number && c.text == "-1.5"),
        "tok: '-1.5' lexes as single Number token");
  VrmlToken d = single("1.");
  CHECK_MESSAGE((d.kind == VrmlToken::Kind::Number && d.text == "1."),
        "tok: '1.' lexes as single Number token");

  // Negative-with-space "- 1" lexes as two tokens (documented behaviour:
  // whitespace separates; a bare '-' is an identifier token, not a number).
  VrmlTokenizer negSp("- 1 tail");
  VrmlToken dash = negSp.next();
  VrmlToken one = negSp.next();
  VrmlToken tail = negSp.next();
  CHECK_MESSAGE((dash.kind == VrmlToken::Kind::Identifier && dash.text == "-"),
        "tok: '- 1' splits: bare '-' is Identifier (not Number)");
  CHECK_MESSAGE((one.kind == VrmlToken::Kind::Number && one.text == "1"),
        "tok: '- 1' splits: '1' is Number");
  CHECK_MESSAGE((tail.isWord("tail")), "tok: '- 1' splits: 'tail' follows");
}
TEST_CASE("VrmlTokenizer resumes after a value read from the source") {
  const std::string_view text = "a [\n1\n2 ] \"x\ny\" # note\n  tail";
  VrmlTokenizer t(text);
  t.next();
  REQUIRE(t.peek().isPunct('['));
  t.skipTo(text.find(']') + 1);
  const VrmlToken str = t.next();
  CHECK(str.text == "x\ny");
  CHECK(str.line == 3);
  CHECK(str.col == 5);
  const VrmlToken tail = t.next();
  CHECK(tail.isWord("tail"));
  CHECK(tail.line == 5);
  CHECK(tail.col == 3);
  CHECK(t.atEnd());

  // A string with an escape stays valid after later tokens are read.
  VrmlTokenizer escaped(R"("a\"b" "c\\d" "e\nf" "g\" )");
  const VrmlToken first = escaped.next();
  const VrmlToken second = escaped.next();
  const VrmlToken third = escaped.peek();
  // Moving on reads the token after it, which has no closing quote.
  CHECK_THROWS_WITH(escaped.next(), "ClassicVRML: unterminated string opened at line 1, column 22");
  CHECK(first.text == "a\"b");
  CHECK(second.text == "c\\d");
  CHECK(third.text == "e\\nf");
}

TEST_CASE("readNumbers decodes well-formed runs and declines the rest") {
  using x3d::codec::readNumbers;
  using x3d::core::SFVec3f;
  using x3d::core::X3DFieldType;
  const auto read = [](X3DFieldType type, std::string_view text, std::size_t &pos) {
    pos = 0;
    return readNumbers(type, text, pos);
  };
  std::size_t pos = 0;
  auto points = read(X3DFieldType::MFVec3f, " 1,2 -3 # 9 ] 9\n .5 5. 1e2]tail", pos);
  REQUIRE(points.has_value());
  CHECK(std::any_cast<std::vector<SFVec3f> &>(points) ==
        std::vector<SFVec3f>{{1, 2, -3}, {0.5f, 5, 100}});
  CHECK(pos == std::string_view(" 1,2 -3 # 9 ] 9\n .5 5. 1e2]").size());

  auto scale = read(X3DFieldType::SFVec3f, "1 2 3}", pos);
  REQUIRE(scale.has_value());
  CHECK(std::any_cast<SFVec3f>(scale) == SFVec3f{1, 2, 3});
  CHECK(pos == 5);

  auto none = read(X3DFieldType::MFInt32, " ]", pos);
  REQUIRE(none.has_value());
  CHECK(std::any_cast<std::vector<int> &>(none).empty());

  // Left to the general decoder, which reports or repairs them.
  for (const char *text : {"1 2]", "1 2 +3]", "1 2 x]", "1 2 3e99]", "1 2 nan]", "1 2 3f]", "1 2 3 ["}) {
    CAPTURE(text);
    CHECK_FALSE(read(X3DFieldType::MFVec3f, text, pos).has_value());
    CHECK(pos == 0);
  }
  for (const char *text : {"0x1F]", "2147483648]", "1.5]"}) {
    CAPTURE(text);
    CHECK_FALSE(read(X3DFieldType::MFInt32, text, pos).has_value());
  }
  CHECK_FALSE(read(X3DFieldType::MFString, "1]", pos).has_value());
}
// 4. JsonLite: numberLexeme, BOM, trailing ws, escapes, \uXXXX, surrogate.
TEST_CASE("encoding lex audit: JSON lite") {

  // Integer lexeme preservation: '3' not '3.0'.
  {
    auto v = parseComplete(R"({"n":3})");
    CHECK_MESSAGE((v && v->member("n") && v->member("n")->isNumber()),
          "json: '3' parses as Number");
    CHECK_MESSAGE((v->member("n")->numberLexeme() == "3"),
          "json: integer lexeme preserved as '3' (not '3.0')");
    CHECK_MESSAGE((v->member("n")->number == 3.0),
          "json: numeric value parsed to 3.0");
  }

  // Float lexeme preserved.
  {
    auto v = parseComplete(R"({"f":1.5e2})");
    CHECK_MESSAGE((v->member("f")->numberLexeme() == "1.5e2"),
          "json: float lexeme '1.5e2' preserved verbatim");
  }

  // Leading UTF-8 BOM is accepted.
  {
    auto v = parseComplete(std::string("\xEF\xBB\xBF") + R"({"n":3})");
    CHECK_MESSAGE((v && v->member("n") && v->member("n")->number == 3.0),
          "json: leading UTF-8 BOM is stripped before parsing");
  }

  // Trailing whitespace tolerated.
  {
    auto v = parseComplete(R"({"n":3}   )");
    CHECK_MESSAGE((v && v->member("n") && v->member("n")->number == 3.0),
          "json: trailing whitespace tolerated");
  }

  // Standard string escapes decoded correctly.
  {
    auto v = parseComplete(R"({"s":"a\"b\\c\/d\n\te\tf\rg"})");
    const std::string s(v->member("s")->str());
    std::string expected = "a\"b\\c/d\n\te\tf\rg";
    CHECK_MESSAGE((s == expected),
          "json: \\\" \\\\ \\/ \\n \\t \\r decoded verbatim");
  }

  // \uXXXX 2-byte UTF-8 (Latin-1 supplement): \u00E9 -> 'é' (0xC3 0xA9).
  {
    auto v = parseComplete(R"({"k":"\u00E9"})");
    const std::string s(v->member("k")->str());
    CHECK_MESSAGE((s == std::string("\xC3\xA9")),
          "json: \\u00E9 -> 2-byte UTF-8 (é)");
  }

  // \uXXXX 3-byte UTF-8 (BMP): \u4E2D -> '中' (0xE4 0xB8 0xAD).
  {
    auto v = parseComplete(R"({"k":"\u4E2D"})");
    const std::string s(v->member("k")->str());
    CHECK_MESSAGE((s == std::string("\xE4\xB8\xAD")),
          "json: \\u4E2D -> 3-byte UTF-8 (中)");
  }

  // Surrogate-pair decoding: \uD83D\uDE00 -> U+1F600 (4-byte UTF-8).
  // This is the real gap in JsonLite's appendUtf8: a lone surrogate or an
  // unpaired high surrogate produces invalid UTF-8; a properly-paired
  // supplementary-plane code point should emit a 4-byte sequence.
  {
    auto v = parseComplete(R"({"k":"\uD83D\uDE00"})");
    const std::string s(v->member("k")->str());
    std::string expected = "\xF0\x9F\x98\x80"; // U+1F600 GRINNING FACE
    CHECK_MESSAGE((s == expected),
          "json: \\uD83D\\uDE00 surrogate pair -> 4-byte UTF-8 (U+1F600)");
    CHECK_MESSAGE((s.size() == 4),
          "json: supplementary-plane codepoint encodes to exactly 4 UTF-8 bytes");
  }
}

} // namespace


// JsonLite keeps the tree in one block sized by a counting pass, so the DOM
// is a small fixed multiple of the message, whatever its shape.
TEST_CASE("JsonLite DOM stays within a fixed multiple of its input") {
  const auto repeat = [](const std::string &item, std::size_t n, char open, char close) {
    std::string s(1, open);
    for (std::size_t i = 0; i < n; ++i) {
      if (i) s += ',';
      s += item;
    }
    return s + close;
  };
  const std::string shapes[] = {
      repeat("0", 1 << 19, '[', ']'),            // 2 bytes per value
      repeat("[]", 1 << 18, '[', ']'),           // 3 bytes per empty array
      repeat("\"\":0", 1 << 17, '{', '}'),       // 5 bytes per member
      repeat("\"abcdefgh\"", 1 << 16, '[', ']'), // strings
  };
  for (const auto &text : shapes) {
    const auto doc = x3d::json::parseComplete(text);
    CHECK(doc.storageBytes() <= 13 * text.size());
  }
  const auto doc = x3d::json::parseComplete(shapes[0]);
  REQUIRE(doc->array().size() == std::size_t(1) << 19);
  CHECK(doc->at(12345).numberLexeme() == "0");
  CHECK_THROWS_AS(doc->at(std::size_t(1) << 19), std::out_of_range);
}

TEST_CASE("JsonLite leaves an array of numbers as text in a borrowed document") {
  const std::string text = R"({"p":[ 1, -2.5e3 ,0 ],"m":[1,"a"],"n":[[1,2],[]],"s":"x\ty"})";
  const auto doc = x3d::json::parseCompleteBorrowed(text);
  const auto *points = doc->member("p");
  REQUIRE(points);
  CHECK(points->isArray());
  CHECK(points->isNumberList());
  CHECK(points->numberCount() == 3);
  CHECK(points->numberList() == " 1, -2.5e3 ,0 ");
  CHECK(points->array().empty());
  std::vector<std::string> lexemes;
  points->forEachNumber([&](std::string_view number) { lexemes.emplace_back(number); });
  CHECK(lexemes == std::vector<std::string>{"1", "-2.5e3", "0"});

  CHECK_FALSE(doc->member("m")->isNumberList());
  CHECK(doc->member("m")->array().size() == 2);
  CHECK(doc->member("n")->at(0).isNumberList());
  CHECK_FALSE(doc->member("n")->at(1).isNumberList());
  CHECK(doc->member("s")->str() == "x\ty");

  // The tree does not grow with the length of a number list.
  std::string list = "[0";
  for (int i = 1; i < 100000; ++i) list += ",0";
  list += ']';
  CHECK(x3d::json::parseCompleteBorrowed(list).storageBytes() < 64);

  for (const char *bad : {"[1,]", "[1,2", "[01]", "[1.]", "[+1]", "[1 2]", "[1,2}", "[-]", "[1e]"}) {
    CAPTURE(bad);
    const std::string source = bad;
    CHECK_THROWS_AS(x3d::json::parseCompleteBorrowed(source), std::runtime_error);
    std::string owned, borrowed;
    try { parseComplete(source); } catch (const std::runtime_error &e) { owned = e.what(); }
    try { x3d::json::parseCompleteBorrowed(source); } catch (const std::runtime_error &e) { borrowed = e.what(); }
    CHECK(owned == borrowed);
  }
}

TEST_CASE("JsonLite reports truncated and malformed containers") {
  const std::pair<const char *, const char *> cases[] = {
      {"[", "unexpected end of input"},
      {"[1,", "unexpected end of input"},
      {"{\"a\":", "unexpected end of input"},
      {"[1 2]", "expected ',' or ']'"},
      {"{\"a\" 1}", "expected ':'"},
      {"[1,]", "unexpected character"},
  };
  for (const auto &unboundPair : cases) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &text = unboundPair.first;
    const auto &why = unboundPair.second;
    CAPTURE(text);
    try {
      (void)x3d::json::parseComplete(text);
      FAIL("accepted");
    } catch (const std::runtime_error &e) {
      CHECK(std::string(e.what()).find(why) != std::string::npos);
    }
  }
  // A Value can wrap another as a one-element array without copying it.
  const auto doc = x3d::json::parseComplete(R"({"k":"v"})");
  const auto wrapped = x3d::json::Value::arrayOf(doc.get(), 1);
  REQUIRE(wrapped.array().size() == 1);
  CHECK(wrapped.at(0).member("k")->str() == "v");
}
