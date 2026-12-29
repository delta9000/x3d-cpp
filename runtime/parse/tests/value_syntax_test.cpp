#include "doctest/doctest.h"
// Value-syntax diagnostics: checkValueSyntax() and the ReaderWarning::Kind::Value
// records every reader leaves when a lenient read coerces a malformed value.
#include "FieldValueIO.hpp"
#include "JsonWriter.hpp"
#include "XmlWriter.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/Switch.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using x3d::codec::checkValueSyntax;
using x3d::core::X3DFieldType;
using Kind = x3d::runtime::ReaderWarning::Kind;

namespace {

std::vector<std::string> valueWarnings(const x3d::runtime::X3DDocument &doc) {
  std::vector<std::string> out;
  for (const auto &w : doc.readerWarnings)
    if (w.kind == Kind::Value) out.push_back(w.detail);
  return out;
}

bool anyContains(const std::vector<std::string> &v, const std::string &needle) {
  return std::any_of(v.begin(), v.end(), [&](const std::string &s) {
    return s.find(needle) != std::string::npos;
  });
}

} // namespace

TEST_CASE("checkValueSyntax accepts well-formed values") {
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFVec3f, "1 2 3"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFVec3f, " 1, -2.5e3 +3 "));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFRotation, "0 1 0 1.57"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFInt32, "0x1F"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFBool, "true"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFBool, "FALSE"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::MFVec3f, "1 2 3, 4 5 6"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::MFVec3f, ""));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::MFInt32, "0 1 2 -1"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::MFFloat, "1 2 3 4 5"));
  // Strings, nodes, images and enums are not checked.
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFString, "anything at all"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFImage, "garbage"));
  CHECK_FALSE(checkValueSyntax(X3DFieldType::SFEnum, "garbage"));
}

TEST_CASE("checkValueSyntax reports malformed values") {
  auto problem = [](X3DFieldType t, const char *s) {
    auto p = checkValueSyntax(t, s);
    return p ? *p : std::string();
  };
  CHECK(problem(X3DFieldType::SFVec3f, "1 2") == "expected 3 values, got 2");
  CHECK(problem(X3DFieldType::SFVec3f, "1 2 3 4") == "expected 3 values, got 4");
  CHECK(problem(X3DFieldType::SFVec3f, "1 abc 3") == "'abc' is not a number");
  CHECK(problem(X3DFieldType::SFFloat, "1.5x") == "'1.5x' is not a number");
  CHECK(problem(X3DFieldType::SFFloat, "+-1") == "'+-1' is not a number");
  CHECK(problem(X3DFieldType::SFFloat, "nan") == "'nan' is not a number");
  CHECK(problem(X3DFieldType::SFFloat, "") == "expected 1 value, got 0");
  CHECK(problem(X3DFieldType::SFInt32, "1.5") == "'1.5' is not an integer");
  CHECK(problem(X3DFieldType::SFBool, "yes") == "'yes' is not true or false");
  CHECK(problem(X3DFieldType::MFVec3f, "1 2 3 4") ==
        "4 values is not a multiple of 3; the trailing 1 value is dropped");
  CHECK(problem(X3DFieldType::MFRotation, "0 1 0 1 0 1") ==
        "6 values is not a multiple of 4; the trailing 2 values are dropped");
}

TEST_CASE("readers record coerced values as Value reader warnings") {
  SUBCASE("XML") {
    auto doc = x3d::codec::parseDocument(
        R"(<X3D version="4.0"><Scene><Transform translation="1 abc"/>)"
        R"(<Coordinate point="1 2 3 4"/></Scene></X3D>)",
        x3d::codec::Encoding::XML);
    const auto w = valueWarnings(doc);
    CHECK(anyContains(w, "Transform.translation=\"1 abc\": 'abc' is not a number"));
    CHECK(anyContains(w, "Coordinate.point=\"1 2 3 4\""));
  }
  SUBCASE("ClassicVRML") {
    auto doc = x3d::codec::parseDocument(
        "#X3D V4.0 utf8\nTransform { translation 1 2 }\n",
        x3d::codec::Encoding::ClassicVRML);
    CHECK(anyContains(valueWarnings(doc), "Transform.translation"));
  }
  SUBCASE("JSON") {
    auto doc = x3d::codec::parseDocument(
        R"({"X3D":{"@version":"4.0","Scene":{"-children":[)"
        R"({"Transform":{"@translation":[1,2]}}]}}})",
        x3d::codec::Encoding::JSON);
    CHECK(anyContains(valueWarnings(doc), "Transform.translation"));
  }
  SUBCASE("ProtoInstance fieldValue") {
    auto doc = x3d::codec::parseDocument(
        R"(<X3D version="4.0"><Scene><ProtoDeclare name="P"><ProtoInterface>)"
        R"(<field name="t" type="SFVec3f" accessType="inputOutput" value="0 0 0"/>)"
        R"(</ProtoInterface><ProtoBody><Transform><IS>)"
        R"(<connect nodeField="translation" protoField="t"/></IS></Transform>)"
        R"(</ProtoBody></ProtoDeclare><ProtoInstance name="P">)"
        R"(<fieldValue name="t" value="1 2"/></ProtoInstance></Scene></X3D>)",
        x3d::codec::Encoding::XML);
    CHECK(anyContains(valueWarnings(doc), "P.t=\"1 2\": expected 3 values, got 2"));
  }
  SUBCASE("well-formed document has none") {
    auto doc = x3d::codec::parseDocument(
        R"(<X3D version="4.0"><Scene><Transform translation="1 2 3" rotation="0 1 0 1">)"
        R"(<Shape><IndexedFaceSet coordIndex="0 1 2 -1"><Coordinate point="0 0 0 1 0 0 0 1 0"/>)"
        R"(</IndexedFaceSet></Shape></Transform></Scene></X3D>)",
        x3d::codec::Encoding::XML);
    CHECK(valueWarnings(doc).empty());
  }
}

TEST_CASE("a single value that cannot be read keeps the field's default") {
  using x3d::codec::Encoding;
  const auto scene = [](const std::string &nodes) {
    return x3d::codec::parseDocument(
        "<X3D version='4.0'><Scene>" + nodes + "</Scene></X3D>", Encoding::XML);
  };
  const auto transform = [](const x3d::runtime::X3DDocument &doc) {
    const auto node = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.rootNodes.at(0));
    REQUIRE(node);
    return node;
  };
  const x3d::core::SFVec3f one{1, 1, 1}, zero{0, 0, 0};

  SUBCASE("a uniform scale, in every encoding") {
    for (const auto &doc : {
             scene("<Transform scale='2'/>"),
             x3d::codec::parseDocument("#X3D V4.0 utf8\nTransform { scale 2 }\n", Encoding::ClassicVRML),
             x3d::codec::parseDocument(
                 R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"Transform":{"@scale":[2]}}]}}})",
                 Encoding::JSON)}) {
      CHECK(transform(doc)->getScale() == one);
      const auto w = valueWarnings(doc);
      REQUIRE(w.size() == 1);
      CHECK(anyContains(w, "Transform.scale=\"2\": expected 3 values, got 1; the default is kept "
                           "(a uniform scale is \"2 2 2\")"));
    }
  }
  SUBCASE("a short value in ClassicVRML leaves the next field alone") {
    const auto doc = x3d::codec::parseDocument(
        "#X3D V4.0 utf8\nTransform { scale 2 translation 1 0 0 children [ Group { } ] }\n",
        Encoding::ClassicVRML);
    CHECK(transform(doc)->getScale() == one);
    CHECK(transform(doc)->getTranslation() == x3d::core::SFVec3f{1, 0, 0});
    CHECK(transform(doc)->getChildren().size() == 1);
    CHECK(doc.readerWarnings.size() == 1);
  }
  SUBCASE("integers") {
    for (const std::string wire : {"99999999999", ".5", "0xZZ", "abc"}) {
      CAPTURE(wire);
      const auto doc = scene("<Switch whichChoice='" + wire + "'/>");
      const auto choice = std::dynamic_pointer_cast<x3d::nodes::Switch>(doc.scene.rootNodes.at(0));
      CHECK(choice->getWhichChoice() == -1);
      CHECK(anyContains(valueWarnings(doc), "the default is kept"));
    }
  }
  SUBCASE("a declaration takes its type's default") {
    const auto doc = scene(
        "<Script><field name='r' type='SFRotation' accessType='initializeOnly' value='0 1 0'/></Script>");
    CHECK(anyContains(valueWarnings(doc), "expected 4 values, got 3; the default of its type is used"));
    CHECK(x3d::codec::XmlWriter().writeDocument(doc).find("value=") == std::string::npos);
  }
  SUBCASE("a short tuple and a word") {
    const auto doc = scene("<Transform translation='1 2' scale='1 big 1' rotation='0 1 0'/>");
    CHECK(transform(doc)->getTranslation() == zero);
    CHECK(transform(doc)->getScale() == one);
    CHECK(anyContains(valueWarnings(doc), "'big' is not a number; the default is kept"));
  }
  SUBCASE("no second report about a value the file does not hold") {
    const auto doc = scene("<Shape><Sphere radius='big'/></Shape>");
    CHECK(valueWarnings(doc).size() == 1);
    CHECK(doc.rangeWarnings.empty());
  }
  SUBCASE("a number with a tail, and too many numbers, are still read") {
    const auto doc = scene("<Transform translation='1px 2 3' scale='2 3 4 5'/>");
    CHECK(transform(doc)->getTranslation() == x3d::core::SFVec3f{1, 2, 3});
    CHECK(transform(doc)->getScale() == x3d::core::SFVec3f{2, 3, 4});
    CHECK_FALSE(anyContains(valueWarnings(doc), "default"));
  }
  SUBCASE("booleans") {
    const auto doc = scene("<TimeSensor enabled='maybe' loop='1'/><TimeSensor enabled=' false ' loop='True'/>"
                           "<TimeSensor enabled='False'/>");
    const auto clock = [&](std::size_t i) {
      return std::dynamic_pointer_cast<x3d::nodes::TimeSensor>(doc.scene.rootNodes.at(i));
    };
    CHECK(clock(0)->getEnabled());
    CHECK(clock(0)->getLoop());
    CHECK_FALSE(clock(1)->getEnabled());
    CHECK(clock(1)->getLoop());
    CHECK_FALSE(clock(2)->getEnabled());
    const auto w = valueWarnings(doc);
    CHECK(anyContains(w, "'maybe' is not true or false; the default is kept"));
    CHECK(anyContains(w, "'False' is not true or false; read as false"));
  }
  SUBCASE("a PROTO instance keeps the interface default") {
    const auto doc = scene(
        "<ProtoDeclare name='P'><ProtoInterface>"
        "<field name='s' type='SFVec3f' accessType='inputOutput' value='3 3 3'/></ProtoInterface>"
        "<ProtoBody><Transform><IS><connect nodeField='scale' protoField='s'/></IS></Transform>"
        "</ProtoBody></ProtoDeclare><ProtoInstance name='P'><fieldValue name='s' value='2'/></ProtoInstance>");
    CHECK(transform(doc)->getScale() == x3d::core::SFVec3f{3, 3, 3});
    CHECK(anyContains(valueWarnings(doc), "the default is kept"));
  }
}

TEST_CASE("value diagnostic scopes nest and restore") {
  std::vector<x3d::codec::ValueDiagnostic> outer, inner;
  {
    x3d::codec::ValueDiagnosticScope a(outer);
    {
      x3d::codec::ValueDiagnosticScope b(inner);
      x3d::codec::noteValueSyntax("N", "f", X3DFieldType::SFVec2f, "1");
    }
    x3d::codec::noteValueSyntax("N", "g", X3DFieldType::SFVec2f, "1");
  }
  x3d::codec::noteValueSyntax("N", "h", X3DFieldType::SFVec2f, "1"); // no scope
  REQUIRE(inner.size() == 1);
  CHECK(inner[0].field == "f");
  REQUIRE(outer.size() == 1);
  CHECK(outer[0].field == "g");
}

TEST_CASE("float-typed values beyond float range are reported, double-typed are not") {
  auto problem = [](X3DFieldType t, const char *s) {
    auto p = checkValueSyntax(t, s);
    return p ? *p : std::string();
  };
  CHECK(problem(X3DFieldType::SFVec3f, "1e39 0 0") == "'1e39' is outside float range");
  CHECK(problem(X3DFieldType::MFFloat, "1 -1e39") == "'-1e39' is outside float range");
  CHECK(problem(X3DFieldType::SFDouble, "1e39").empty());
  CHECK(problem(X3DFieldType::SFVec3d, "1e39 0 0").empty());
}

TEST_CASE("non-finite and out-of-range tokens read as 0, as the diagnostic says") {
  using x3d::codec::parseDouble;
  using x3d::codec::parseFloat;
  for (const char *t : {"inf", "-inf", "nan", "NaN", "infinity", "1e39"})
    CHECK(parseFloat(t) == 0.0f);
  for (const char *t : {"inf", "-inf", "nan", "1e400"}) CHECK(parseDouble(t) == 0.0);
  auto doc = x3d::codec::parseDocument(
      R"(<X3D version="4.0"><Scene><Transform DEF="T" translation="1e39 -1e400 nan" scale="inf 1 1"/></Scene></X3D>)",
      x3d::codec::Encoding::XML);
  const auto w = valueWarnings(doc);
  CHECK(anyContains(w, "'1e39' is outside float range"));
  CHECK(anyContains(w, "'inf' is not a number"));
  const auto xml = x3d::codec::XmlWriter{}.writeDocument(doc);
  CHECK(xml.find("nan") == std::string::npos);
  CHECK(xml.find("inf") == std::string::npos);
  CHECK_NOTHROW(x3d::codec::JsonWriter{}.writeDocument(doc));
}
