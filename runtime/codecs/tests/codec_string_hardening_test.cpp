#include "doctest/doctest.h"
// String escaping, image pixels, units, and attribute whitespace survive round-trips.

#include "ClassicVrmlReader.hpp"
#include "DynamicField.hpp"
#include "JsonReader.hpp"
#include "JsonLite.hpp"
#include "VrmlWriter.hpp"
#include "X3DCodecs.hpp"
#include "X3DRuntime.hpp"
#include "X3DParse.hpp"
#include "UnitConversion.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/PixelTexture.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/WorldInfo.hpp"

#include <functional>
#include <algorithm>
#include <memory>
#include <string>

using namespace x3d;
using namespace x3d::nodes;

namespace {

bool contains(const std::string &hay, const std::string &needle) {
  return hay.find(needle) != std::string::npos;
}

template <typename T>
std::shared_ptr<T> findNode(const runtime::Scene &scene) {
  for (const auto &n : scene.rootNodes)
    if (auto t = std::dynamic_pointer_cast<T>(n))
      return t;
  return nullptr;
}
// META + string fields with embedded quote/backslash survive
// the XML -> ClassicVRML -> reparse hop.
TEST_CASE("codec string hardening: VRML string escaping") {
  const char *kXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <head>
    <meta name='description' content='adding a &quot;red&quot; ball via c:\tex'/>
  </head>
  <Scene>
    <WorldInfo title='say &quot;hi&quot;' info='"first \&quot;quoted\&quot; item" "second item"'/>
  </Scene>
</X3D>
)XML";
  codec::XmlReader xml;
  auto doc = xml.readDocument(kXml);
  CHECK_MESSAGE((doc.head.meta.size() == 1 &&
            doc.head.meta[0].content == "adding a \"red\" ball via c:\\tex"),
        "ENC-VRML-STRING: XML parse keeps quote+backslash in meta content");
  {
    auto wi0 = findNode<WorldInfo>(doc.scene);
    CHECK_MESSAGE((wi0 && wi0->getInfo().size() == 2),
          "ENC-VRML-STRING: fixture sanity — XML parse yields 2 MFString "
          "elements");
  }

  codec::VrmlWriter vw;
  std::string vrml = vw.writeDocument(doc);
  codec::ClassicVrmlReader cv;
  auto doc2 = cv.readDocument(vrml);

  CHECK_MESSAGE((doc2.head.meta.size() == 1),
        "ENC-VRML-STRING: META statement count survives the VRML hop");
  if (doc2.head.meta.size() == 1) {
    CHECK_MESSAGE((doc2.head.meta[0].name == "description"),
          "ENC-VRML-STRING: META name survives");
    CHECK_MESSAGE((doc2.head.meta[0].content == doc.head.meta[0].content),
          ("ENC-VRML-STRING: META content with embedded quote survives (got '" +
              doc2.head.meta[0].content + "')"));
  }
  auto wi = findNode<WorldInfo>(doc2.scene);
  CHECK_MESSAGE((wi != nullptr), "ENC-VRML-STRING: WorldInfo survives the VRML hop");
  if (wi) {
    CHECK_MESSAGE((wi->getTitle() == "say \"hi\""),
          ("ENC-VRML-STRING: SFString title with quote survives (got '" +
              wi->getTitle() + "')"));
    const auto &info = wi->getInfo();
    CHECK_MESSAGE((info.size() == 2),
          ("ENC-VRML-STRING: MFString element count survives (got " +
              std::to_string(info.size()) + ")"));
    if (info.size() == 2) {
      CHECK_MESSAGE((info[0] == "first \"quoted\" item"),
            ("ENC-VRML-STRING: MFString element with quote survives (got '" +
                info[0] + "')"));
      CHECK_MESSAGE((info[1] == "second item"),
            "ENC-VRML-STRING: following MFString element intact");
    }
  }
}
// an unknown escape keeps its backslash; the two defined
// escapes (\" and \\) still unescape. Exercised through the XML attribute
// MFString path (FieldValueIO::parseMFString).
TEST_CASE("codec string hardening: mf string unknown escape") {
  const char *kXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0"><Scene>
  <WorldInfo info='"c:\new\tex" "a\"b" "a\\b"'/>
</Scene></X3D>
)XML";
  codec::XmlReader xml;
  auto doc = xml.readDocument(kXml);
  auto wi = findNode<WorldInfo>(doc.scene);
  CHECK_MESSAGE((wi != nullptr), "ENC-MFSTRING-READ: WorldInfo parsed");
  if (!wi)
    return;
  const auto &info = wi->getInfo();
  CHECK_MESSAGE((info.size() == 3), "ENC-MFSTRING-READ: 3 MFString elements");
  if (info.size() == 3) {
    CHECK_MESSAGE((info[0] == "c:\\new\\tex"),
          ("ENC-MFSTRING-READ: unknown escape keeps backslash (got '" +
              info[0] + "')"));
    CHECK_MESSAGE((info[1] == "a\"b"), "ENC-MFSTRING-READ: \\\" still unescapes");
    CHECK_MESSAGE((info[2] == "a\\b"), "ENC-MFSTRING-READ: \\\\ still unescapes");
  }

  // Same rule on the ClassicVRML tokenizer path.
  const char *kVrml = "#X3D V4.0 utf8\n"
                      "PROFILE Interchange\n"
                      "WorldInfo { title \"c:\\new\\tex\" }\n";
  codec::ClassicVrmlReader cv;
  auto doc2 = cv.readDocument(kVrml);
  auto wi2 = findNode<WorldInfo>(doc2.scene);
  CHECK_MESSAGE((wi2 != nullptr), "ENC-MFSTRING-READ: VRML WorldInfo parsed");
  if (wi2)
    CHECK_MESSAGE((wi2->getTitle() == "c:\\new\\tex"),
          ("ENC-MFSTRING-READ: VRML tokenizer keeps backslash on unknown "
          "escape (got '" +
              wi2->getTitle() + "')"));
}
// an inline PixelTexture survives the ClassicVRML hop.
TEST_CASE("codec string hardening: VRML sf image read") {
  const char *kXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0"><Scene>
  <Shape>
    <Appearance>
      <PixelTexture image='2 2 3 0 65280 255 16711680'/>
    </Appearance>
  </Shape>
</Scene></X3D>
)XML";
  codec::XmlReader xml;
  auto doc = xml.readDocument(kXml);
  // The texture is nested (Shape > Appearance > PixelTexture): dig for it
  // through the reflection tables.
  std::shared_ptr<PixelTexture> orig;
  std::function<std::shared_ptr<PixelTexture>(
      const std::shared_ptr<X3DNode> &)>
      dig = [&](const std::shared_ptr<X3DNode> &n)
      -> std::shared_ptr<PixelTexture> {
    if (!n)
      return nullptr;
    if (auto pt = std::dynamic_pointer_cast<PixelTexture>(n))
      return pt;
    for (const auto &f : n->fields()) {
      if (!f.isNode() || !f.isReadable() || !f.get)
        continue;
      std::any v = f.get(*n);
      if (auto *sf = std::any_cast<core::SFNode>(&v)) {
        if (auto r = dig(*sf))
          return r;
      } else if (auto *mf = std::any_cast<core::MFNode>(&v)) {
        for (const auto &c : *mf)
          if (auto r = dig(c))
            return r;
      }
    }
    return nullptr;
  };
  for (const auto &n : doc.scene.rootNodes)
    if ((orig = dig(n)))
      break;
  CHECK_MESSAGE((orig != nullptr), "ENC-VRML-SFIMAGE: PixelTexture parsed from XML");
  if (!orig)
    return;
  const core::SFImage &img = orig->getImage();
  CHECK_MESSAGE((img.width == 2 && img.height == 2 && img.numComponents == 3 &&
            img.data.size() == 12),
        "ENC-VRML-SFIMAGE: XML parse yields a full 2x2x3 image");

  codec::VrmlWriter vw;
  std::string vrml = vw.writeDocument(doc);
  codec::ClassicVrmlReader cv;
  auto doc2 = cv.readDocument(vrml);
  std::shared_ptr<PixelTexture> re;
  for (const auto &n : doc2.scene.rootNodes)
    if ((re = dig(n)))
      break;
  CHECK_MESSAGE((re != nullptr), "ENC-VRML-SFIMAGE: PixelTexture survives the VRML hop");
  if (re)
    CHECK_MESSAGE((re->getImage() == img),
          ("ENC-VRML-SFIMAGE: SFImage identical after the VRML hop (got " +
              std::to_string(re->getImage().width) + " " +
              std::to_string(re->getImage().height) + " " +
              std::to_string(re->getImage().numComponents) + ", " +
              std::to_string(re->getImage().data.size()) + " bytes)"));
}
// Script source containing a literal ]]> survives the XML
// writer (split CDATA) and reparses intact (XmlLite concatenates consecutive
// CDATA sections).
TEST_CASE("codec string hardening: CDATA split") {
  const char *kXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0"><Scene>
  <Script DEF="S"><![CDATA[ecmascript: function initialize() {}]]></Script>
</Scene></X3D>
)XML";
  codec::XmlReader xml;
  auto doc = xml.readDocument(kXml);
  auto script = findNode<Script>(doc.scene);
  CHECK_MESSAGE((script != nullptr), "ENC-CDATA-SCRIPT: Script parsed");
  if (!script)
    return;
  const std::string source = "ecmascript: if (a]]>b) { mask(); }";
  script->setSourceCode(source);

  codec::XmlWriter xw;
  std::string out = xw.writeDocument(doc);
  CHECK_MESSAGE((!contains(out, "if (a]]>b)")),
        "ENC-CDATA-SCRIPT: writer does not emit a raw ]]> inside CDATA");

  auto doc2 = xml.readDocument(out);
  auto script2 = findNode<Script>(doc2.scene);
  CHECK_MESSAGE((script2 != nullptr), "ENC-CDATA-SCRIPT: Script survives round-trip");
  if (script2)
    CHECK_MESSAGE((contains(script2->getSourceCode(), "if (a]]>b) { mask(); }")),
          ("ENC-CDATA-SCRIPT: ]]> in source survives round-trip (got '" +
              script2->getSourceCode() + "')"));
}
// <unit> statements survive the JSON hop.
TEST_CASE("codec string hardening: JSON unit") {
  const char *kXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <head>
    <unit category='angle' name='degrees' conversionFactor='0.0174533'/>
  </head>
  <Scene><WorldInfo title='u'/></Scene>
</X3D>
)XML";
  codec::XmlReader xml;
  auto doc = xml.readDocument(kXml);
  CHECK_MESSAGE((doc.head.units.size() == 1), "ENC-JSON-UNIT: XML parse reads the unit");

  codec::JsonWriter jw;
  std::string json = jw.writeDocument(doc);
  CHECK_MESSAGE((contains(json, "\"unit\"")),
        "ENC-JSON-UNIT: JSON output has a unit array");

  codec::JsonReader jr;
  auto doc2 = jr.readDocument(json);
  CHECK_MESSAGE((doc2.head.units.size() == 1),
        "ENC-JSON-UNIT: unit survives the JSON round-trip");
  if (doc2.head.units.size() == 1) {
    CHECK_MESSAGE((doc2.head.units[0].category == "angle" &&
              doc2.head.units[0].name == "degrees"),
          "ENC-JSON-UNIT: category/name survive");
    CHECK_MESSAGE((doc2.head.units[0].conversionFactor > 0.017 &&
              doc2.head.units[0].conversionFactor < 0.018),
          "ENC-JSON-UNIT: conversionFactor survives");
  }
}
// control characters are escaped per RFC 8259 and round-trip.
TEST_CASE("codec string hardening: JSON control chars") {
  const char *kXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0"><Scene><WorldInfo title='t'/></Scene></X3D>
)XML";
  codec::XmlReader xml;
  auto doc = xml.readDocument(kXml);
  const std::string ctrl = std::string("a") + '\b' + "b" + '\f' + "c" +
                           '\x01' + "d"; // U+0008, U+000C, U+0001
  doc.head.meta.push_back(runtime::Meta{"ctrl", ctrl, "", "", "", ""});

  codec::JsonWriter jw;
  std::string json = jw.writeDocument(doc);
  bool rawCtrl = false;
  bool inString = false;
  for (std::size_t i = 0; i < json.size(); ++i) {
    char c = json[i];
    if (c == '"' && (i == 0 || json[i - 1] != '\\'))
      inString = !inString;
    if (inString && static_cast<unsigned char>(c) < 0x20 && c != '\n')
      rawCtrl = true; // raw control byte inside a JSON string: RFC violation
  }
  CHECK_MESSAGE((!rawCtrl),
        "ENC-JSON-CTRL: no raw control bytes inside JSON string literals");

  codec::JsonReader jr;
  auto doc2 = jr.readDocument(json);
  bool found = false;
  for (const auto &m : doc2.head.meta)
    if (m.name == "ctrl" && m.content == ctrl)
      found = true;
  CHECK_MESSAGE((found), "ENC-JSON-CTRL: control chars survive the JSON round-trip");
}
// 14N-attr: tab/newline/CR in attribute values are emitted as character
// references so a conformant reader does not normalize them away.
TEST_CASE("codec string hardening: canon attr whitespace") {
  const char *kXml = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0"><Scene><WorldInfo title='t'/></Scene></X3D>
)XML";
  codec::XmlReader xml;
  auto doc = xml.readDocument(kXml);
  const std::string multi = "line1\nline2\ttab\rcr";
  doc.head.meta.push_back(runtime::Meta{"ws", multi, "", "", "", ""});

  codec::CanonicalXmlWriter cw;
  std::string canon = cw.writeDocument(doc);
  CHECK_MESSAGE((contains(canon, "&#xA;")),
        "ENC-C14N-ATTR: newline escaped as &#xA; in attribute value");
  CHECK_MESSAGE((contains(canon, "&#x9;")),
        "ENC-C14N-ATTR: tab escaped as &#x9; in attribute value");
  CHECK_MESSAGE((contains(canon, "&#xD;")),
        "ENC-C14N-ATTR: CR escaped as &#xD; in attribute value");

  auto doc2 = xml.readDocument(canon);
  bool found = false;
  for (const auto &m : doc2.head.meta)
    if (m.name == "ws" && m.content == multi)
      found = true;
  CHECK_MESSAGE((found),
        "ENC-C14N-ATTR: whitespace-bearing attribute survives reparse of the "
        "canonical form");
}

} // namespace


TEST_CASE("XML literal attribute whitespace normalizes but references survive") {
  for (const std::string quote : {"'", "\""}) {
    CAPTURE(quote);
    const auto raw = codec::XmlReader().readDocument(
        "<X3D version='4.0'><Scene><WorldInfo title=" + quote +
        "  a\tb\nc\rd\r\ne  " + quote + "/></Scene></X3D>");
    const auto refs = codec::XmlReader().readDocument(
        "<X3D version='4.0'><Scene><WorldInfo title=" + quote +
        "a&#10;b&#x9;c&#13;d&amp;#10;" + quote + "/></Scene></X3D>");
    const auto literal = findNode<WorldInfo>(raw.scene);
    const auto referenced = findNode<WorldInfo>(refs.scene);
    REQUIRE(literal);
    REQUIRE(referenced);
    CHECK(literal->getTitle() == "  a b c d e  ");
    CHECK(referenced->getTitle() == "a\nb\tc\rd&#10;");
  }
}

TEST_CASE("XML graph retains plain and normalized attributes across scene roots") {
  const std::string prefix(80, 'a');
  const auto doc = codec::XmlReader().readDocument(
      "<X3D version='4.0'><Scene><WorldInfo DEF='Plain' title='" + prefix +
      "'/><WorldInfo title='" + prefix +
      "\r\n&amp;&#xA;\tend'/><WorldInfo USE='Plain'/></Scene></X3D>");
  const auto &roots = doc.scene.rootNodes;
  REQUIRE(roots.size() == 3);
  const auto plain = std::dynamic_pointer_cast<WorldInfo>(roots[0]);
  const auto normalized = std::dynamic_pointer_cast<WorldInfo>(roots[1]);
  REQUIRE(plain);
  REQUIRE(normalized);
  CHECK(plain->getTitle() == prefix);
  CHECK(normalized->getTitle() == prefix + " &\n end");
  CHECK(roots[2] == plain);
  CHECK(doc.scene.authoredScalarFields.contains(roots[2], "title"));
}

TEST_CASE("XmlWriter keeps tab, LF and CR in attribute values across reparse") {
  const auto before = codec::XmlReader().readDocument(
      "<X3D version='4.0'><Scene><WorldInfo title='a&#x9;b&#xA;c&#xD;d'/>"
      "</Scene></X3D>");
  const auto output = codec::XmlWriter().writeDocument(before);
  const auto after = codec::XmlReader().readDocument(output);
  const auto info = findNode<WorldInfo>(after.scene);
  REQUIRE(info);
  CHECK(info->getTitle() == "a\tb\nc\rd");
}

TEST_CASE("JSON retains an explicitly empty numeric MF field") {
  auto before = codec::XmlReader().readDocument(
      "<X3D version='4.0'><Scene><NavigationInfo avatarSize=''/></Scene></X3D>");
  auto a = before.scene.rootNodes.at(0);
  REQUIRE(a->nodeTypeName() == "NavigationInfo");
  const auto &field = *std::find_if(a->fields().begin(), a->fields().end(),
      [](const auto &f) { return f.x3dName == "avatarSize"; });
  CHECK(std::any_cast<core::MFFloat>(field.get(*a)).empty());
  auto after = codec::JsonReader().readDocument(codec::JsonWriter().writeDocument(before));
  auto b = after.scene.rootNodes.at(0);
  CHECK(std::any_cast<core::MFFloat>(field.get(*b)).empty());
}

TEST_CASE("Classic writer retains IMPORT and EXPORT") {
  auto before = codec::XmlReader().readDocument(
      "<X3D version='4.0'><Scene><Inline DEF='I' load='false'/><Group DEF='G'/>"
      "<IMPORT inlineDEF='I' importedDEF='X' AS='Remote'/>"
      "<IMPORT inlineDEF='I' importedDEF='Unaliased'/>"
      "<EXPORT localDEF='G' AS='Public'/><EXPORT localDEF='G'/></Scene></X3D>");
  REQUIRE(before.scene.imports.size() == 2);
  REQUIRE(before.scene.exports.size() == 2);
  auto after = codec::ClassicVrmlReader().readDocument(codec::VrmlWriter().writeDocument(before));
  REQUIRE(after.scene.imports.size() == 2);
  REQUIRE(after.scene.exports.size() == 2);
  CHECK(after.scene.imports[0].inlineDEF == "I");
  CHECK(after.scene.imports[0].importedDEF == "X");
  CHECK(after.scene.imports[0].as == "Remote");
  CHECK(after.scene.imports[1].importedDEF == "Unaliased");
  CHECK(after.scene.imports[1].as == "Unaliased");
  CHECK(after.scene.exports[0].localDEF == "G");
  CHECK(after.scene.exports[0].as == "Public");
  CHECK(after.scene.exports[1].localDEF == "G");
  CHECK(after.scene.exports[1].as == "G");
}

TEST_CASE("JSON retains extended metadata attributes") {
  auto before = codec::XmlReader().readDocument(
      "<X3D version='4.0'><head><meta name='description' content='salut' "
      "dir='ltr' lang='fr' scheme='urn:test' http-equiv='Content-Language'/>"
      "</head><Scene/></X3D>");
  auto after = codec::JsonReader().readDocument(codec::JsonWriter().writeDocument(before));
  REQUIRE(after.head.meta.size() == 1);
  CHECK(after.head.meta[0].name == "description");
  CHECK(after.head.meta[0].content == "salut");
  CHECK(after.head.meta[0].dir == "ltr");
  CHECK(after.head.meta[0].lang == "fr");
  CHECK(after.head.meta[0].scheme == "urn:test");
  CHECK(after.head.meta[0].httpEquiv == "Content-Language");
}

TEST_CASE("ClassicVRML keeps extended metadata attributes in a comment") {
  auto before = codec::XmlReader().readDocument(
      "<X3D version='4.0'><head><meta name='a' content='1' dir='rtl' lang='fr'/>"
      "<meta name='b' content='2'/><meta name='c' content='3' scheme='&quot;x&#10;# y'/>"
      "<meta http-equiv='refresh' name='d' content='4'/></head><Scene/></X3D>");
  const auto text = codec::VrmlWriter().writeDocument(before);
  auto after = codec::ClassicVrmlReader().readDocument(text);
  REQUIRE(after.head.meta.size() == 4);
  for (std::size_t i = 0; i < 4; ++i) {
    const auto &a = before.head.meta[i], &b = after.head.meta[i];
    CHECK(a.name == b.name);
    CHECK(a.content == b.content);
    CHECK(a.dir == b.dir);
    CHECK(a.httpEquiv == b.httpEquiv);
    CHECK(a.lang == b.lang);
    CHECK(a.scheme == b.scheme);
  }
  // VRML97 has no META, so nothing of it is left behind.
  CHECK(codec::Vrml97Writer().writeDocument(before).find("x3d-cpp:meta") == std::string::npos);

  // A payload that is not the expected JSON is a plain comment.
  for (const char *bad : {"nonsense", "[1]", "{\"lang\": 5}", "{\"lang\": \"fr\"} x"}) {
    auto doc = codec::ClassicVrmlReader().readDocument(
        std::string("#X3D V4.0 utf8\nPROFILE Core\n# x3d-cpp:meta-attributes-v1 ") + bad +
        "\nMETA \"n\" \"c\"\nGroup {}\n");
    REQUIRE(doc.head.meta.size() == 1);
    CHECK(doc.head.meta[0].lang.empty());
    CHECK(doc.scene.rootNodes.size() == 1);
  }
}

TEST_CASE("canonical output retains MFImage and every MFMatrix type") {
  const std::pair<const char *, const char *> fields[] = {
      {"MFImage", "1 1 3 16711680 1 1 4 4278255360"},
      {"MFMatrix3f", "1.25 2 3 4 5 6 7 8 9 9 8 7 6 5 4 3 2 1.5"},
      {"MFMatrix3d", "1.25 2 3 4 5 6 7 8 9 9 8 7 6 5 4 3 2 1.5"},
      {"MFMatrix4f", "1.25 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16"},
      {"MFMatrix4d", "1.25 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16"}};
  std::string source = "<X3D version='4.0'><Scene><Script>";
  for (const auto &[type, value] : fields)
    source += "<field name='" + std::string(type) + "' type='" + type +
        "' accessType='initializeOnly' value='" + value + "'/>";
  source += "</Script></Scene></X3D>";
  auto before = codec::XmlReader().readDocument(source);
  const auto output = codec::CanonicalXmlWriter().writeDocument(before);
  auto after = codec::XmlReader().readDocument(output);
  auto a = findNode<Script>(before.scene);
  auto b = findNode<Script>(after.scene);
  REQUIRE(a);
  REQUIRE(b);
  for (const auto &f : before.scene.authorFields->authorFields(*a)) {
    CAPTURE(f.x3dName);
    auto expected = codec::formatValue(f.type, f.get(*a));
    CHECK_FALSE(expected.empty());
    auto actual = after.scene.authorFields->getValue(*b, f.x3dName);
    REQUIRE(actual.has_value());
    CHECK(codec::formatValue(f.type, actual) == expected);
  }
  CHECK(codec::CanonicalXmlWriter().writeDocument(after) == output);
}

TEST_CASE("Script node defaults survive canonical JSON and Classic writers") {
  auto before = codec::XmlReader().readDocument(
      "<X3D version='4.0'><Scene><Script>"
      "<field name='target' type='SFNode' accessType='initializeOnly'><Group/></field>"
      "<field name='items' type='MFNode' accessType='inputOutput'><Shape><Box/></Shape></field>"
      "</Script></Scene></X3D>");
  const std::pair<std::string, codec::Encoding> outputs[] = {
      {codec::CanonicalXmlWriter().writeDocument(before), codec::Encoding::XML},
      {codec::JsonWriter().writeDocument(before), codec::Encoding::JSON},
      {codec::VrmlWriter().writeDocument(before), codec::Encoding::ClassicVRML}};
  for (const auto &bound_ : outputs) { const auto &output = std::get<0>(bound_); const auto &encoding = std::get<1>(bound_); // named, not bound: clang 14 cannot capture structured bindings
    CAPTURE(output);
    if (encoding == codec::Encoding::JSON) {
      auto dom = json::parseComplete(output);
      auto children = dom->member("X3D")->member("Scene")->member("-children");
      REQUIRE(children->array().size() == 1);
      auto fields = children->array()[0].member("Script")->member("field");
      REQUIRE(fields);
      REQUIRE(fields->array().size() == 2);
      for (std::size_t i = 0; i < fields->array().size(); ++i) {
        auto defaults = fields->array()[i].member("-children");
        CHECK(defaults != nullptr);
        if (!defaults) continue;
        REQUIRE(defaults->array().size() == 1);
        CHECK(defaults->array()[0].member(i == 0 ? "Group" : "Shape") != nullptr);
      }
    } else if (encoding == codec::Encoding::ClassicVRML) {
      CHECK(output.find("SFNode target Group {") != std::string::npos);
      CHECK(output.find("MFNode items [") != std::string::npos);
      CHECK(output.find("Shape {") != std::string::npos);
      CHECK(output.find("Box {") != std::string::npos);
    }
    try {
      auto after = codec::parseDocument(output, encoding);
      auto script = findNode<Script>(after.scene);
      REQUIRE(script);
      auto one = after.scene.authorFields->getValue(*script, "target");
      auto many = after.scene.authorFields->getValue(*script, "items");
      auto p = std::any_cast<core::SFNode>(&one);
      auto v = std::any_cast<core::MFNode>(&many);
      const bool hasTarget = p && *p && (*p)->nodeTypeName() == "Group";
      const bool hasItems = v && v->size() == 1 && (*v)[0]->nodeTypeName() == "Shape";
      if (encoding == codec::Encoding::XML) {
        CHECK(hasTarget);
        CHECK(hasItems);
      } else {
        CHECK(hasTarget);
        CHECK(hasItems);
      }
    } catch (const std::exception &e) {
      CAPTURE(e.what());
      if (encoding == codec::Encoding::XML) CHECK(false);
      else CHECK(false);
    }
  }
}

TEST_CASE("shader author interfaces survive every writer") {
  for (const std::string type : {"ComposedShader", "PackagedShader", "ShaderProgram"}) {
    auto before = codec::XmlReader().readDocument(
        "<X3D version='4.0'><Scene><" + type + " DEF='Shader' language='GLSL'>"
        "<field name='tint' type='SFColor' accessType='inputOutput' value='1 0.25 0'/>"
        "<field name='pulse' type='SFFloat' accessType='inputOnly'/>"
        "</" + type + "></Scene></X3D>");
    auto original = before.scene.resolve("Shader");
    REQUIRE(original);
    REQUIRE(before.scene.authorFields->authorFields(*original).size() == 2);
    const std::pair<std::string, codec::Encoding> outputs[] = {
        {codec::XmlWriter().writeDocument(before), codec::Encoding::XML},
        {codec::CanonicalXmlWriter().writeDocument(before), codec::Encoding::XML},
        {codec::JsonWriter().writeDocument(before), codec::Encoding::JSON},
        {codec::VrmlWriter().writeDocument(before), codec::Encoding::ClassicVRML}};
    for (const auto &bound_ : outputs) { const auto &output = std::get<0>(bound_); const auto &encoding = std::get<1>(bound_); // named, not bound: clang 14 cannot capture structured bindings
      CAPTURE(type);
      CAPTURE(output);
      if (encoding == codec::Encoding::JSON) {
        auto dom = json::parseComplete(output);
        auto children = dom->member("X3D")->member("Scene")->member("-children");
        REQUIRE(children->array().size() == 1);
        auto fields = children->array()[0].member(type)->member("field");
        CHECK(fields != nullptr);
        if (fields) CHECK(fields->array().size() == 2);
      } else if (encoding == codec::Encoding::ClassicVRML) {
        CHECK(output.find("inputOutput SFColor tint 1 0.25 0") != std::string::npos);
        CHECK(output.find("inputOnly SFFloat pulse") != std::string::npos);
      }
      auto after = codec::parseDocument(output, encoding);
      auto shader = after.scene.resolve("Shader");
      REQUIRE(shader);
      const auto fields = after.scene.authorFields->authorFields(*shader);
      if (encoding == codec::Encoding::XML) {
        CHECK(fields.size() == 2);
      } else {
        CHECK(fields.size() == 2);
      }
      if (fields.size() == 2) {
        CHECK(fields[0].x3dName == "tint");
        CHECK(fields[0].type == core::X3DFieldType::SFColor);
        CHECK(fields[0].access == core::AccessType::InputOutput);
        auto value = std::any_cast<core::SFColor>(fields[0].get(*shader));
        CHECK(value.r == 1.f);
        CHECK(value.g == 0.25f);
        CHECK(value.b == 0.f);
        CHECK(fields[1].x3dName == "pulse");
        CHECK(fields[1].access == core::AccessType::InputOnly);
      }
    }
  }
}

// UNIT conversion is deliberately one-way until writers can preserve both
// authored PROTO values and normalized built-in fields without double scaling.
TEST_CASE("Document writers write normalized UNIT values back in authoring units") {
  const std::string source =
      "<X3D profile='Interchange' version='4.0'><head>"
      "<unit category='length' name='centimetre' conversionFactor='0.01'/>"
      "</head><Scene><Transform translation='100 0 0'/></Scene></X3D>";
  auto doc = codec::parseDocument(source);
  const auto writeAll = [](const runtime::X3DDocument &d) {
    return std::vector<std::string>{codec::XmlWriter().writeDocument(d),
                                    codec::CanonicalXmlWriter().writeDocument(d),
                                    codec::JsonWriter().writeDocument(d),
                                    codec::VrmlWriter().writeDocument(d)};
  };
  const auto parsedOnly = writeAll(doc);
  auto roundtrip = codec::parseDocument(codec::XmlWriter().writeDocument(doc));
  REQUIRE(roundtrip.head.units.size() == 1);
  CHECK(roundtrip.head.units[0].conversionFactor == doctest::Approx(0.01));

  auto alias = doc; // Runtime builds may take a shallow Scene copy.
  auto transform = findNode<Transform>(doc.scene);
  REQUIRE(transform);
  REQUIRE(doc.scene.sourceUnits.size() == 1);
  runtime::normalizeRuntimeUnits(alias.scene);
  CHECK(transform->getTranslation().x == doctest::Approx(1));
  CHECK(*doc.scene.hasNormalizedUnitValues);
  CHECK(*alias.scene.hasNormalizedUnitValues);
  // Every writer emits the authored centimetres, so the output is identical to
  // the parse-only document and reads back to the same runtime value.
  CHECK(writeAll(doc) == parsedOnly);
  CHECK(writeAll(alias) == parsedOnly);
  CHECK(contains(codec::XmlWriter().writeScene(doc.scene), "translation=\"100 0 0\""));
  CHECK(transform->getTranslation().x == doctest::Approx(1)); // writers do not mutate
  for (const auto &text : parsedOnly) {
    auto reread = codec::parseDocument(text);
    runtime::normalizeRuntimeUnits(reread.scene);
    auto t = findNode<Transform>(reread.scene);
    REQUIRE(t);
    CHECK(t->getTranslation().x == doctest::Approx(1));
  }
}

TEST_CASE("REQ-UNIT: dimensional fields outside the core set round-trip") {
  auto doc = codec::parseDocument(
      "<X3D profile='Full' version='4.0'><head>"
      "<unit category='length' name='centimetre' conversionFactor='0.01'/>"
      "<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>"
      "<unit category='mass' name='gram' conversionFactor='0.001'/>"
      "<unit category='force' name='millinewton' conversionFactor='0.001'/>"
      "</head><Scene>"
      "<ClipPlane plane='0 1 0 200'/>"
      "<LayoutGroup><Layout offsetUnits='\"WORLD\" \"PIXEL\"' offset='100 5'"
      " sizeUnits='\"WORLD\"' size='200 300'/></LayoutGroup>"
      "<HAnimHumanoid name='h'><HAnimMotion containerField='motions' joints='a b'"
      " channels='2 Xposition Zrotation 1 Yposition' values='100 90 200 300 45 400'/>"
      "</HAnimHumanoid>"
      "<PositionDamper tolerance='50'/><OrientationDamper tolerance='-1'/>"
      "<RigidBodyCollection><DoubleAxisHingeJoint containerField='joints'"
      " suspensionForce='2000'/></RigidBodyCollection>"
      "<FontStyle size='50'/>"
      "<Sound maxBack='2000' minFront='300'/>"
      "<TextureProjector location='0 0 500' fieldOfView='45'/>"
      "<HAnimSegment name='s' mass='1500' centerOfMass='0 10 0'/>"
      "<Shape><PointSet><Coordinate point='0 0 0'/></PointSet>"
      "<Appearance><PointProperties attenuation='1 2 4'/></Appearance></Shape>"
      "<Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "<TextureCoordinateGenerator mode='SPHERE-REFLECT-LOCAL' parameter='1.5 100 200 300'/>"
      "</IndexedFaceSet></Shape>"
      "</Scene></X3D>");
  const auto parsedOnly = codec::XmlWriter().writeDocument(doc);
  runtime::normalizeRuntimeUnits(doc.scene);
  REQUIRE(*doc.scene.hasNormalizedUnitValues);
  std::vector<std::shared_ptr<X3DNode>> all;
  std::function<void(const std::shared_ptr<X3DNode> &)> walk =
      [&](const std::shared_ptr<X3DNode> &n) {
        if (!n) return;
        all.push_back(n);
        for (const auto &f : n->fields()) {
          if (!f.isNode() || !f.isReadable()) continue;
          const auto v = f.get(*n);
          if (f.type == core::X3DFieldType::SFNode)
            walk(std::any_cast<std::shared_ptr<X3DNode>>(v));
          else
            for (const auto &c : std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(v))
              walk(c);
        }
      };
  for (const auto &n : doc.scene.rootNodes) walk(n);
  const auto field = [&](const char *type, const char *name) {
    for (const auto &node : all)
      if (node->nodeTypeName() == type)
        if (const auto *f = runtime::findField(*node, name))
          return codec::formatValue(f->type, f->get(*node));
    return std::string();
  };
  CHECK(field("ClipPlane", "plane") == "0 1 0 2");
  CHECK(field("FontStyle", "size") == "0.5");
  CHECK(field("Sound", "maxBack") == "20");
  CHECK(field("Sound", "minFront") == "3");
  CHECK(field("TextureProjector", "location") == "0 0 5");
  CHECK(std::stod(field("TextureProjector", "fieldOfView")) == doctest::Approx(0.785398));
  CHECK(field("HAnimSegment", "mass") == "1.5");
  CHECK(field("HAnimSegment", "centerOfMass") == "0 0.1 0");
  CHECK(field("PointProperties", "attenuation") == "1 200 40000");
  CHECK(field("TextureCoordinateGenerator", "parameter") == "1.5 1 2 3");
  CHECK(field("Layout", "offset") == "1 5");
  CHECK(field("Layout", "size") == "2 3");
  CHECK(field("HAnimMotion", "values") == "1 90 2 3 45 4"); // rotations stay degrees
  CHECK(field("PositionDamper", "tolerance") == "0.5");
  CHECK(field("OrientationDamper", "tolerance") == "-1");
  CHECK(field("DoubleAxisHingeJoint", "suspensionForce") == "2");
  for (const auto &text : {codec::XmlWriter().writeDocument(doc),
                           codec::JsonWriter().writeDocument(doc),
                           codec::VrmlWriter().writeDocument(doc)}) {
    auto reread = codec::parseDocument(text);
    CHECK(codec::XmlWriter().writeDocument(reread) == parsedOnly);
  }
}

TEST_CASE("UNIT writer guard permits identity conversion and untouched defaults") {
  for (const auto &body : {"<Transform/>", "<WorldInfo title='units'/>"}) {
    auto doc = codec::parseDocument(
        std::string("<X3D profile='Interchange' version='4.0'><head>") +
        "<unit category='length' name='centimetre' conversionFactor='0.01'/>"
        "</head><Scene>" + body + "</Scene></X3D>");
    runtime::normalizeRuntimeUnits(doc.scene);
    CHECK_NOTHROW(codec::XmlWriter().writeDocument(doc));
  }
  auto doc = codec::parseDocument(
      "<X3D profile='Interchange' version='4.0'><head>"
      "<unit category='length' name='metre' conversionFactor='1'/>"
      "</head><Scene><Transform translation='100 0 0'/></Scene></X3D>");
  runtime::normalizeRuntimeUnits(doc.scene);
  CHECK_NOTHROW(codec::XmlWriter().writeDocument(doc));
}

TEST_CASE("UNIT writer guard does not reject retained Inline references") {
  auto parent = codec::parseDocument(
      "<X3D profile='Interchange' version='4.0'><Scene>"
      "<Inline url='\"child.x3d\"'/></Scene></X3D>");
  auto child = codec::parseDocument(
      "<X3D profile='Interchange' version='4.0'><head>"
      "<unit category='length' name='centimetre' conversionFactor='0.01'/>"
      "</head><Scene><Transform translation='100 0 0'/></Scene></X3D>");
  auto retained = parent.scene.rootNodes.front();
  auto expanded = child.scene.rootNodes.front();
  parent.scene.rootNodes = {expanded};
  parent.scene.expandedInlines[expanded.get()] = retained;
  parent.scene.expandedInlineScenes[expanded] =
      std::make_shared<runtime::Scene>(child.scene);
  runtime::normalizeRuntimeUnits(parent.scene);
  auto transform = findNode<Transform>(child.scene);
  REQUIRE(transform);
  CHECK(transform->getTranslation().x == doctest::Approx(1));
  CHECK(*child.scene.hasNormalizedUnitValues);
  CHECK_FALSE(*parent.scene.hasNormalizedUnitValues);
  CHECK(contains(codec::XmlWriter().writeDocument(child), "translation=\"100 0 0\""));
  for (const auto &output : {
           codec::XmlWriter().writeDocument(parent),
           codec::CanonicalXmlWriter().writeDocument(parent),
           codec::JsonWriter().writeDocument(parent),
           codec::VrmlWriter().writeDocument(parent)}) {
    CHECK(contains(output, "child.x3d"));
    CHECK_FALSE(contains(output, "Transform"));
  }
}

TEST_CASE("UNIT parse-only writers retain authored defaults without inventing them") {
  for (bool rawReader : {false, true}) {
    for (bool inProto : {false, true}) {
      const std::string boxes =
          "<Shape><Box DEF='authored' size='2 2 2'/></Shape>"
          "<Shape><Box DEF='implicit'/></Shape>";
      const auto source = std::string(
          "<X3D profile='Full' version='4.0'><head>"
          "<unit category='length' name='centimetre' conversionFactor='0.01'/>"
          "</head><Scene>") +
          (inProto ? "<ProtoDeclare name='Pair'><ProtoBody><Group>" + boxes +
                         "</Group></ProtoBody></ProtoDeclare><ProtoInstance name='Pair'/>"
                   : boxes) + "</Scene></X3D>";
      auto original = rawReader ? codec::XmlReader().readDocument(source)
                                : codec::parseDocument(source);
      for (const auto &output : {
               codec::XmlWriter().writeDocument(original),
               codec::CanonicalXmlWriter().writeDocument(original),
               codec::JsonWriter().writeDocument(original),
               codec::VrmlWriter().writeDocument(original)}) {
        INFO(output);
        auto copy = codec::parseDocument(output);
        // Inspect retained declarations before expansion as well as scene nodes.
        const auto &fields = inProto ? copy.scene.protoDeclarations.at(0)->authoredScalarFields
                                     : copy.scene.authoredScalarFields;
        const auto &roots = inProto ? copy.scene.protoDeclarations.at(0)->body.nodes
                                    : copy.scene.rootNodes;
        std::vector<std::shared_ptr<Box>> boxesFound;
        std::function<void(const std::shared_ptr<X3DNode> &)> visit = [&](const auto &n) {
          if (auto box = std::dynamic_pointer_cast<Box>(n)) boxesFound.push_back(box);
          for (const auto &field : n->fields()) {
            if (!field.isReadable() || !field.isNode()) continue;
            auto value = field.get(*n);
            if (field.type == core::X3DFieldType::MFNode) {
              for (const auto &child : std::any_cast<core::MFNode>(value)) if (child) visit(child);
            } else if (field.type == core::X3DFieldType::SFNode) {
              auto child = std::any_cast<core::SFNode>(value);
              if (child) visit(child);
            }
          }
        };
        for (const auto &root : roots) visit(root);
        REQUIRE(boxesFound.size() == 2);
        CHECK(fields.contains(boxesFound[0], "size"));
        CHECK_FALSE(fields.contains(boxesFound[1], "size"));
        runtime::normalizeRuntimeUnits(copy.scene);
        boxesFound.clear();
        for (const auto &root : copy.scene.rootNodes) visit(root);
        REQUIRE(boxesFound.size() == 2);
        CHECK(boxesFound[0]->getSize().x == doctest::Approx(0.02));
        CHECK(boxesFound[1]->getSize().x == doctest::Approx(2.0));
      }
    }
  }
}

TEST_CASE("XML authored defaults stay with their node and its clone") {
  const auto doc = codec::XmlReader().readDocument(
      "<X3D version='4.0'><Scene>"
      "<Box DEF='Authored' size='2 2 2' solid='true'/>"
      "<Box USE='Authored'/><Box/>"
      "</Scene></X3D>");
  REQUIRE(doc.scene.rootNodes.size() == 3);
  const auto &authored = doc.scene.rootNodes[0];
  const auto &alias = doc.scene.rootNodes[1];
  const auto &implicit = doc.scene.rootNodes[2];
  REQUIRE(alias == authored);
  const auto &fields = doc.scene.authoredScalarFields;
  CHECK(fields.contains(alias, "size"));
  CHECK(fields.contains(alias, "solid"));
  CHECK_FALSE(fields.contains(implicit, "size"));
  CHECK_FALSE(fields.contains(authored, "metadata"));

  const std::shared_ptr<X3DNode> sameAddress(implicit, authored.get());
  CHECK_FALSE(fields.contains(sameAddress, "size"));

  const auto clone = std::make_shared<Box>();
  runtime::AuthoredScalarFields clonedFields;
  fields.copyClonesTo({{authored.get(), clone}}, clonedFields);
  CHECK(clonedFields.contains(clone, "size"));
  CHECK(clonedFields.contains(clone, "solid"));
  CHECK_FALSE(clonedFields.contains(authored, "size"));
}

TEST_CASE("UNIT identity scopes still elide authored factory defaults") {
  auto doc = codec::parseDocument(
      "<X3D profile='Interchange' version='4.0'><head>"
      "<unit category='length' name='metre' conversionFactor='1'/>"
      "</head><Scene><Shape><Box size='2 2 2'/></Shape></Scene></X3D>");
  for (const auto &output : {
           codec::XmlWriter().writeDocument(doc),
           codec::CanonicalXmlWriter().writeDocument(doc),
           codec::JsonWriter().writeDocument(doc),
           codec::VrmlWriter().writeDocument(doc)}) {
    CHECK_FALSE(contains(output, "size"));
  }
}

TEST_CASE("XML writers replace C0 controls XML 1.0 cannot carry") {
  // A ClassicVRML string can hold a control character; XML 1.0 forbids it even
  // as a character reference, so the XML writers write U+FFFD instead.
  runtime::X3DDocument doc;
  doc.version = "4.0";
  auto info = std::make_shared<WorldInfo>();
  info->setTitle(std::string("a\x01" "b\x1F" "c\td"));
  doc.scene.rootNodes.push_back(info);
  for (const std::string &out : {codec::XmlWriter().writeDocument(doc),
                                 codec::CanonicalXmlWriter().writeDocument(doc)}) {
    CHECK_FALSE(contains(out, "\x01"));
    CHECK_FALSE(contains(out, "\x1F"));
    CHECK(contains(out, "a\xEF\xBF\xBD" "b\xEF\xBF\xBD" "c&#x9;d"));
    const auto back = codec::XmlReader().readDocument(out);
    REQUIRE(findNode<WorldInfo>(back.scene));
  }
  CHECK(x3d::xml::cdataEscape(std::string("x\x02y")) == "x\xEF\xBF\xBDy");
}

TEST_CASE("writers refuse a DEF-less node cycle instead of recursing") {
  // An API-built graph can contain itself. With no DEF there is no USE to end
  // the recursion, so every writer throws rather than overflowing the stack.
  runtime::X3DDocument doc;
  doc.version = "4.0";
  auto outer = std::make_shared<Transform>();
  auto inner = std::make_shared<Transform>();
  outer->setChildren({inner});
  inner->setChildren({outer});
  doc.scene.rootNodes.push_back(outer);
  CHECK_THROWS(codec::XmlWriter().writeDocument(doc));
  CHECK_THROWS(codec::CanonicalXmlWriter().writeDocument(doc));
  CHECK_THROWS(codec::JsonWriter().writeDocument(doc));
  CHECK_THROWS(codec::VrmlWriter().writeDocument(doc));
  inner->setChildren({}); // break the cycle so the nodes are freed

  // A DEF'd ancestor still ends the cycle with a USE, as before.
  outer->setDEF("Outer");
  inner->setChildren({outer});
  CHECK(contains(codec::XmlWriter().writeDocument(doc), "USE=\"Outer\""));
  inner->setChildren({});
}

TEST_CASE("an undeclared PROTO instance keeps its fieldValue text") {
  // The reader keeps a fieldValue it cannot type as its attribute text; the
  // XML and JSON writers write that text back instead of dropping it.
  const auto doc = codec::XmlReader().readDocument(
      "<X3D version='4.0'><Scene><ProtoInstance name='Missing'>"
      "<fieldValue name='size' value='1 2 3'/></ProtoInstance></Scene></X3D>");
  CHECK(contains(codec::XmlWriter().writeDocument(doc), "value=\"1 2 3\""));
  CHECK(contains(codec::JsonWriter().writeDocument(doc), "\"@value\": \"1 2 3\""));
}

TEST_CASE("SFString and MFString keep UTF-8 scalars through every X3D 4.0 encoding") {
  const auto doc = codec::parseDocument(
      R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[
        {"WorldInfo":{"@title":"A\u00E9\u4E2D\uD83D\uDE00","@info":["A","é","中","😀","e\u0301",""]}}
        ]}}})", codec::Encoding::JSON);
  const std::string title = "Aé中😀";
  const core::MFString info{"A", "é", "中", "😀", "e\xCC\x81", ""};
  const auto expect = [&](const auto &parsed) {
    const auto world = findNode<WorldInfo>(parsed.scene);
    REQUIRE(world);
    CHECK(world->getTitle() == title);
    CHECK(world->getInfo() == info);
    CHECK(parsed.readerWarnings.empty());
  };
  expect(doc);
  expect(codec::parseDocument(codec::XmlWriter{}.writeDocument(doc), codec::Encoding::XML));
  expect(codec::parseDocument(codec::VrmlWriter{}.writeDocument(doc), codec::Encoding::ClassicVRML));
  expect(codec::parseDocument(codec::JsonWriter{}.writeDocument(doc), codec::Encoding::JSON));
}

// Malformed UTF-8 (a stray byte, a truncated sequence, an encoded surrogate)
// never reaches XML, canonical XML or JSON output: each byte becomes U+FFFD.
TEST_CASE("writers replace malformed UTF-8 with U+FFFD") {
  const std::string bad = std::string("a\xff") + "b\xe2\x82" + "c\xed\xa0\x80" + "d\xe2\x82\xac";
  runtime::X3DDocument doc;
  auto info = std::make_shared<WorldInfo>();
  info->setDEF("W");
  info->setTitle(bad);
  doc.scene.rootNodes.push_back(info);
  const std::string fffd = "\xEF\xBF\xBD";
  const auto wellFormed = [](const std::string &s) {
    return codec::utf8::firstInvalid(s) == std::string::npos;
  };
  const std::string xml = codec::XmlWriter{}.writeDocument(doc);
  const std::string canon = codec::CanonicalXmlWriter{}.writeDocument(doc);
  const std::string json = codec::JsonWriter{}.writeDocument(doc);
  CHECK(wellFormed(xml));
  CHECK(wellFormed(canon));
  CHECK(wellFormed(json));
  CHECK(contains(xml, "a" + fffd + "b"));
  CHECK(contains(json, "d\xe2\x82\xac")); // a well-formed sequence is kept
  CHECK(codec::utf8::sanitize("\xc0\xaf") == fffd + fffd); // overlong form
  CHECK(codec::utf8::sanitize("\xf4\x90\x80\x80") == fffd + fffd + fffd + fffd);
  CHECK(codec::utf8::sanitize("\xf0\x9f\x99\x82") == "\xf0\x9f\x99\x82");
}

// A name written bare into ClassicVRML that is not one identifier token would
// add statements: this DEF once turned into a separate Script node on reparse.
TEST_CASE("ClassicVRML writers refuse names that are not identifiers") {
  const auto doc = codec::XmlReader().readDocument(
      "<X3D profile='Immersive' version='4.0'><Scene>"
      "<Transform DEF='T Script { url \"ecmascript:function initialize(){}\" } DEF U'/>"
      "</Scene></X3D>");
  CHECK_THROWS_WITH_AS(codec::VrmlWriter().writeDocument(doc),
                       doctest::Contains("invalid ClassicVRML identifier"), std::runtime_error);
  CHECK_THROWS_AS(codec::Vrml97Writer().writeDocument(doc), std::runtime_error);

  const char *const names[] = {
      "<X3D profile='Immersive Full' version='4.0'><Scene/></X3D>",
      "<X3D profile='Immersive' version='4.0'><head><component name='CAD x' level='1'/></head>"
      "<Scene/></X3D>",
      "<X3D profile='Immersive' version='4.0'><Scene><Group DEF='A'/>"
      "<TimeSensor DEF='B'/><ROUTE fromNode='B' fromField='time' toNode='A' toField='a.b'/>"
      "</Scene></X3D>",
      "<X3D profile='Immersive' version='4.0'><Scene><Group DEF='TO'/></Scene></X3D>",
      "<X3D profile='Immersive' version='4.0'><Scene><Group DEF='a:b'/></Scene></X3D>",
  };
  for (const char *xml : names)
    CHECK_THROWS_AS(codec::VrmlWriter().writeDocument(codec::XmlReader().readDocument(xml)),
                    std::runtime_error);
  // A name that is one token is written as it was.
  const auto ok = codec::XmlReader().readDocument(
      "<X3D profile='Immersive' version='4.0'><Scene><Group DEF='a/b>c_1'/></Scene></X3D>");
  CHECK(contains(codec::VrmlWriter().writeDocument(ok), "DEF a/b>c_1 Group"));
}

// XML names follow the Name production: the reader refuses an element named
// '"', and the writers refuse an unknown ClassicVRML node whose type name
// would break out of the element (">" and "/" are ClassicVRML id characters).
TEST_CASE("XML reader and writers refuse invalid element and attribute names") {
  CHECK_THROWS_WITH_AS(codec::XmlReader().readDocument("<X3D><Scene><\"/></Scene></X3D>"),
                       doctest::Contains("invalid name"), std::runtime_error);
  CHECK_THROWS_WITH_AS(
      codec::XmlReader().readDocument("<X3D><Scene><Group a&b='1'/></Scene></X3D>"),
      doctest::Contains("invalid name"), std::runtime_error);
  const auto doc = codec::ClassicVrmlReader().readDocument("#X3D V4.0 utf8\nPROFILE Full\nx/><Script/><y { }\n");
  CHECK_THROWS_WITH_AS(codec::XmlWriter().writeDocument(doc),
                       doctest::Contains("invalid element name"), std::runtime_error);
  CHECK_THROWS_AS(codec::CanonicalXmlWriter().writeDocument(doc), std::runtime_error);
}

// A structural XML error names the line and column where parsing stopped.
TEST_CASE("XML reader errors carry the line and column") {
  CHECK_THROWS_WITH_AS(codec::XmlReader().readDocument("<X3D>\n<Scene>\n  <Shape>\n  </Shap>\n</Scene></X3D>"),
                       doctest::Contains("end tag </Shap> does not match <Shape> opened at line 3, at line 4, column"),
                       std::runtime_error);
  CHECK_THROWS_WITH_AS(codec::XmlReader().readDocument("<X3D>\n<Scene>\n<Box size='1 1 1/>\n"),
                       doctest::Contains("unterminated value of attribute 'size' at line 3, column 11"), std::runtime_error);
  CHECK_THROWS_WITH_AS(codec::XmlReader().readDocument("<X3D>\n  <Scene>\n<Box/>\n"),
                       doctest::Contains("end of file before </Scene>, which closes the element opened at line 2, column 3"), std::runtime_error);
}

// An inline url stays in the url: no reader copies it into sourceCode, which
// ScriptSystem prefers, so a later set_url replaces the program (§29.2.2) in
// every encoding and no writer gains a second copy of the body.
TEST_CASE("readers leave an inline Script url in the url") {
  const auto fromXml = codec::XmlReader().readDocument(
      "<X3D profile='Immersive' version='4.0'><Scene><Script DEF='S' "
      "url='\"ecmascript:function f(){ a = 1; }\" \"ecmascript:function f(){ a = 2; }\"'/>"
      "</Scene></X3D>");
  const std::string xml = codec::XmlWriter().writeDocument(fromXml);
  const std::string json = codec::JsonWriter().writeDocument(fromXml);
  const std::string vrml = codec::VrmlWriter().writeDocument(fromXml);
  CHECK_FALSE(contains(xml, "CDATA"));
  CHECK_FALSE(contains(json, "#source"));
  const auto viaJson = codec::JsonReader().readDocument(json);
  const auto viaVrml = codec::ClassicVrmlReader().readDocument(vrml);
  for (const auto *doc : {&fromXml, &viaJson, &viaVrml}) {
    const auto script = findNode<Script>(doc->scene);
    REQUIRE(script);
    CHECK(script->getSourceCode().empty());
    CHECK(script->getUrl().size() == 2);
    CHECK(codec::XmlWriter().writeDocument(*doc) == xml);
  }
}
