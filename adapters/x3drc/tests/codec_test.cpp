// X3DRC value codec: one test vector per row of the wire value table.
#include "address.hpp"
#include "codec.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>

using namespace x3d::x3drc;
using T = x3d::core::X3DFieldType;

namespace {

Decoded decode(T type, const std::string &json) {
  auto v = x3d::json::parseComplete(json);
  return decodeValue(type, *v);
}

std::string roundTrip(T type, const std::string &json) {
  auto d = decode(type, json);
  REQUIRE_MESSAGE(d.value, d.error.message);
  return encodeValue(*d.value);
}

} // namespace

TEST_CASE("x3drc codec: a bounded encoding is the whole text or nothing") {
  const std::pair<T, const char *> values[] = {
      {T::SFBool, "true"},
      {T::MFBool, "[true,false]"},
      {T::SFInt32, "-70"},
      {T::MFInt32, "[1,-20,300]"},
      {T::SFFloat, "0.25"},
      {T::MFVec3f, "[1,2,3,4.5,5,6]"},
      {T::MFDouble, "[]"},
      {T::SFString, R"("a\"b")"},
      {T::MFString, R"(["","a","\u0001"])"},
      {T::SFImage, "[2,1,3,255,0]"},
      {T::MFImage, "[[0,0,0],[1,1,1,7]]"},
  };
  for (const auto &value : values) {
    const auto &json = value.second; // not a structured binding: clang 14 cannot capture them
    CAPTURE(json);
    const auto d = decode(value.first, json);
    REQUIRE(d.value);
    const std::string whole = encodeValue(*d.value);
    CHECK(encodeValueWithin(*d.value, whole.size()) == whole);
    for (std::size_t max = 0; max < whole.size(); ++max) CHECK_FALSE(encodeValueWithin(*d.value, max));
  }
}

TEST_CASE("x3drc codec: scalars") {
  CHECK(roundTrip(T::SFBool, "true") == "true");
  CHECK(roundTrip(T::SFInt32, "-7") == "-7");
  CHECK(roundTrip(T::SFString, R"("a\"b")") == R"("a\"b")");
  CHECK(roundTrip(T::SFTime, "1764794641.25") == "1764794641.25");
  CHECK(roundTrip(T::SFDouble, "0.1") == "0.1");
  // Single precision rounds to nearest and prints the shortest float form.
  CHECK(roundTrip(T::SFFloat, "0.1") == "0.1");
  CHECK(roundTrip(T::SFFloat, "16777217") == "16777216");
}

TEST_CASE("x3drc codec: strings are well-formed UTF-8 on the way in and out") {
  CHECK(validUtf8("caf\xC3\xA9 \xF0\x9F\x98\x80"));
  for (const char *bad : {"\xED\xA0\x80", "\xC0\xAF", "\xE0\x80\x80", "\xF4\x90\x80\x80", "\xF5\x80\x80\x80",
                          "\x80", "\xC3"})
    CHECK_FALSE(validUtf8(bad));
  CHECK_FALSE(decode(T::SFString, R"("\ud800")").value);
  CHECK_FALSE(decode(T::MFString, R"(["ok","\udfff"])").value);
  CHECK(roundTrip(T::SFString, R"("\ud83d\ude00")") == "\"\xF0\x9F\x98\x80\"");
  // Writing never emits invalid UTF-8: each byte that starts no well-formed
  // sequence becomes U+FFFD.
  CHECK(quote("\xED\xA0\x80") == R"("\ufffd\ufffd\ufffd")");
  CHECK(quote("\xF5\x80\x80\x80") == R"("\ufffd\ufffd\ufffd\ufffd")");
  CHECK(quote("\xE0\x80\x80") == R"("\ufffd\ufffd\ufffd")");
  CHECK(quote("a\xC3\xA9") == "\"a\xC3\xA9\"");
}

TEST_CASE("x3drc codec: integers are integral and inside int32") {
  CHECK_FALSE(decode(T::SFInt32, "1.5").value);
  CHECK_FALSE(decode(T::SFInt32, "2147483648").value);
  CHECK(roundTrip(T::SFInt32, "-2147483648") == "-2147483648");
  auto d = decode(T::MFInt32, "[1, 2, 3.5]");
  CHECK_FALSE(d.value);
  CHECK(d.error.pointer == "/2");
}

TEST_CASE("x3drc codec: floats beyond single precision fail; non-finite never decodes") {
  CHECK_FALSE(decode(T::SFFloat, "1e39").value);
  CHECK(decode(T::SFDouble, "1e39").value);
  CHECK_FALSE(decode(T::SFFloat, R"("NaN")").value);
  CHECK_FALSE(decode(T::SFDouble, R"("Infinity")").value);
  auto nan = FieldValue::of(T::SFFloat, std::numeric_limits<float>::quiet_NaN());
  CHECK(encodeValue(nan) == R"("NaN")");
  auto inf = FieldValue::of(T::MFDouble, std::vector<double>{1, -INFINITY, INFINITY});
  CHECK(encodeValue(inf) == R"([1,"-Infinity","Infinity"])");
}

TEST_CASE("x3drc codec: tuples are flat, in X3D component order") {
  CHECK(roundTrip(T::SFVec3f, "[1,2,3]") == "[1,2,3]");
  CHECK(roundTrip(T::SFRotation, "[0,1,0,1.5]") == "[0,1,0,1.5]");
  CHECK(roundTrip(T::SFColorRGBA, "[1,0.5,0,1]") == "[1,0.5,0,1]");
  CHECK(roundTrip(T::MFVec3f, "[1,2,3,4,5,6]") == "[1,2,3,4,5,6]");
  auto shortTuple = decode(T::SFVec3f, "[1,2]");
  CHECK_FALSE(shortTuple.value);
  CHECK(shortTuple.error.pointer.empty());
  auto ragged = decode(T::MFVec3f, "[1,2,3,4]");
  CHECK_FALSE(ragged.value);
  auto bad = decode(T::MFVec3f, R"([1,2,3,4,"x",6])");
  CHECK_FALSE(bad.value);
  CHECK(bad.error.pointer == "/4");
}

TEST_CASE("x3drc codec: SFQuaternion is [x, y, z, w] in double precision") {
  auto d = decode(T::SFQuaternion, "[0.1,0.2,0.3,0.9]");
  REQUIRE(d.value);
  const auto *q = d.value->get<x3d::core::SFQuaternion>();
  REQUIRE(q);
  CHECK(q->x == 0.1);
  CHECK(q->w == 0.9);
  CHECK(encodeValue(*d.value) == "[0.1,0.2,0.3,0.9]");
}

TEST_CASE("x3drc codec: matrices travel in the order of the X3D encodings") {
  CHECK(roundTrip(T::SFMatrix3f, "[1,2,3,4,5,6,7,8,9]") == "[1,2,3,4,5,6,7,8,9]");
  CHECK(roundTrip(T::SFMatrix4d, "[1,0,0,0,0,1,0,0,0,0,1,0,5,6,7,1]") == "[1,0,0,0,0,1,0,0,0,0,1,0,5,6,7,1]");
}

TEST_CASE("x3drc codec: SFImage packs components high to low") {
  auto d = decode(T::SFImage, "[2,1,4,4278190335,16711935]");
  REQUIRE(d.value);
  const auto *img = d.value->get<x3d::core::SFImage>();
  REQUIRE(img);
  CHECK(img->data == std::vector<unsigned char>{0xFF, 0x00, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF});
  CHECK(encodeValue(*d.value) == "[2,1,4,4278190335,16711935]");
  CHECK(roundTrip(T::SFImage, "[1,1,1,171]") == "[1,1,1,171]");
  auto big = decode(T::SFImage, "[1,1,1,256]");
  CHECK_FALSE(big.value);
  CHECK(big.error.pointer == "/3");
  CHECK_FALSE(decode(T::SFImage, "[2,2,1,0,0,0]").value);
}

TEST_CASE("x3drc codec: MFImage keeps image boundaries") {
  CHECK(roundTrip(T::MFImage, "[[1,1,1,255],[2,1,2,1,65535]]") == "[[1,1,1,255],[2,1,2,1,65535]]");
  auto d = decode(T::MFImage, "[[1,1,1,255],[1,1,1,999]]");
  CHECK_FALSE(d.value);
  CHECK(d.error.pointer == "/1/3");
}

TEST_CASE("x3drc codec: enums travel as strings") {
  CHECK(wireTypeName(T::SFEnum) == "SFString");
  CHECK(wireTypeName(T::MFEnum) == "MFString");
  CHECK(roundTrip(T::SFEnum, R"("LINEAR")") == R"("LINEAR")");
  CHECK(roundTrip(T::MFEnum, R"(["A","B"])") == R"(["A","B"])");
}

TEST_CASE("x3drc codec: element ops") {
  auto v = *decode(T::MFVec3f, "[1,1,1,2,2,2]").value;
  auto el = *decodeElement(T::MFVec3f, *x3d::json::parseComplete("[9,9,9]")).value;
  CHECK(elementCount(v) == 2);
  CHECK(setElement(v, 1, el));
  CHECK_FALSE(setElement(v, 2, el));
  appendElement(v, el);
  CHECK(removeElement(v, 0));
  CHECK(encodeValue(v) == "[9,9,9,9,9,9]");
  auto bad = decodeElement(T::MFVec3f, *x3d::json::parseComplete("[9,9]"));
  CHECK_FALSE(bad.value);
  CHECK(bad.error.pointer.empty());
  auto f = decodeElement(T::MFFloat, *x3d::json::parseComplete("2.5"));
  REQUIRE(f.value);
  CHECK(encodeValue(*f.value) == "[2.5]");
}

TEST_CASE("x3drc addresses: escaping, contexts, handles and root paths") {
  std::string why;
  auto a = parseAddress("A%3A%3AB#on", why);
  REQUIRE(a);
  CHECK(a->path.name == "A::B");
  CHECK(a->field == "on");
  CHECK(x3d::runtime::formatNodePath(a->path) == "A%3A%3AB");
  auto b = parseAddress("Rig::Head#translation", why);
  REQUIRE(b);
  CHECK(b->path.contexts == std::vector<std::string>{"Rig"});
  CHECK(b->path.name == "Head");
  auto c = parseAddress("$n-30#translation", why);
  REQUIRE(c);
  CHECK(c->handle == "n-30");
  auto d = parseAddress("/roots/3/children/1", why);
  REQUIRE(d);
  CHECK(d->path.root == 3);
  CHECK(d->path.steps.size() == 1);
  CHECK(x3d::runtime::formatNodePath(d->path) == "/roots/3/children/1");
  CHECK(x3d::runtime::escapeNodePathName("$x") == "%24x");
  CHECK(x3d::runtime::escapeNodePathName("a%41") == "a%2541");
  CHECK_FALSE(parseAddress("a$b", why));
  CHECK_FALSE(parseAddress("$bad handle", why));
  CHECK_FALSE(parseAddress("/roots/x", why));
  CHECK_FALSE(parseAddress("#f", why));
}
