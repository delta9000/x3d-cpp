#include "doctest/doctest.h"
// Script source is stored without CDATA wrappers and preserves whitespace.

#include "ClassicVrmlReader.hpp"
#include "DynamicField.hpp"
#include "VrmlWriter.hpp"
#include "X3DCodecs.hpp"
#include "X3DRuntime.hpp"

#include "x3d/nodes/Script.hpp"

#include <memory>
#include <string>

using namespace x3d;
using namespace x3d::nodes;

namespace {

std::shared_ptr<Script> findScript(const runtime::Scene &scene) {
  for (const auto &n : scene.rootNodes)
    if (auto s = std::dynamic_pointer_cast<Script>(n))
      return s;
  return nullptr;
}

const char *kXmlWithCdata = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <Script DEF="S" url='"ecmascript: function fallback() {}"'>
      <![CDATA[
ecmascript:
function initialize() {
  Browser.print('hello');
}
function tick() {
  Browser.print('tick');
}
      ]]>
    </Script>
  </Scene>
</X3D>
)XML";

TEST_CASE("script cdata audit: parse stores no CDATA wrapper") {
  codec::XmlReader reader;
  auto doc = reader.readDocument(kXmlWithCdata);
  auto script = findScript(doc.scene);
  CHECK_MESSAGE((script != nullptr), "parse: Script node found");
  if (!script) return;

  const std::string src = script->getSourceCode();
  CHECK_MESSAGE((!src.empty()), "parse: sourceCode is non-empty");

  // The stored string must not contain CDATA brackets.
  CHECK_MESSAGE((src.find("<![CDATA[") == std::string::npos),
        "parse: sourceCode does not contain <![CDATA[");
  CHECK_MESSAGE((src.find("]]>") == std::string::npos),
        "parse: sourceCode does not contain ]]>");

  // Multi-line newlines must survive.
  CHECK_MESSAGE((src.find('\n') != std::string::npos),
        "parse: sourceCode preserves newlines");

  // url must remain intact (not overwritten by CDATA body).
  auto url = script->getUrl();
  CHECK_MESSAGE((!url.empty()), "parse: url field is not empty");
  if (!url.empty()) {
    CHECK_MESSAGE((url[0].find("ecmascript:") != std::string::npos),
          "parse: url still holds the inline ecmascript scheme");
  }
}

TEST_CASE("script cdata audit: XML round trip wraps CDATA") {
  codec::XmlReader reader;
  auto doc = reader.readDocument(kXmlWithCdata);
  codec::XmlWriter writer;
  std::string xml = writer.writeDocument(doc);

  CHECK_MESSAGE((xml.find("<![CDATA[") != std::string::npos),
        "xml-write: output contains <![CDATA[");
  CHECK_MESSAGE((xml.find("]]>") != std::string::npos),
        "xml-write: output contains ]]>");

  // Re-parse the XML and verify sourceCode is still clean.
  auto doc2 = reader.readDocument(xml);
  auto script = findScript(doc2.scene);
  CHECK_MESSAGE((script != nullptr), "xml-roundtrip: Script re-parsed");
  if (!script) return;
  const std::string src = script->getSourceCode();
  CHECK_MESSAGE((src.find("<![CDATA[") == std::string::npos),
        "xml-roundtrip: sourceCode has no <![CDATA[ after re-parse");
  CHECK_MESSAGE((src.find("]]>") == std::string::npos),
        "xml-roundtrip: sourceCode has no ]]> after re-parse");
  CHECK_MESSAGE((src.find("function initialize()") != std::string::npos),
        "xml-roundtrip: JS body survived");
  CHECK_MESSAGE((src.find("function tick()") != std::string::npos),
        "xml-roundtrip: multi-line JS survived");
}

TEST_CASE("script cdata audit: VRML round trip no CDATA leak") {
  codec::XmlReader reader;
  auto doc = reader.readDocument(kXmlWithCdata);
  codec::VrmlWriter writer;
  std::string vrml = writer.writeDocument(doc);

  // VRML must never contain CDATA markup.
  CHECK_MESSAGE((vrml.find("<![CDATA[") == std::string::npos),
        "vrml-write: output does not contain <![CDATA[");
  CHECK_MESSAGE((vrml.find("]]>") == std::string::npos),
        "vrml-write: output does not contain ]]>");

  // ClassicVRML has no source field: the program travels in the url.
  codec::ClassicVrmlReader vrmlReader;
  auto doc2 = vrmlReader.readDocument(vrml);
  auto script = findScript(doc2.scene);
  CHECK_MESSAGE((script != nullptr), "vrml-roundtrip: Script re-parsed");
  if (!script) return;
  REQUIRE_FALSE(script->getUrl().empty());
  const std::string src = script->getUrl()[0];
  CHECK_MESSAGE((src.find("<![CDATA[") == std::string::npos),
        "vrml-roundtrip: url has no <![CDATA[ after re-parse");
  CHECK_MESSAGE((src.find("]]>") == std::string::npos),
        "vrml-roundtrip: url has no ]]> after re-parse");
  CHECK_MESSAGE((src.find("function initialize()") != std::string::npos),
        "vrml-roundtrip: JS body survived");
  CHECK_MESSAGE((src.find("function tick()") != std::string::npos),
        "vrml-roundtrip: multi-line JS survived");
}
// Script source preserves leading and trailing whitespace across VRML -> XML.
const char *kVrmlScriptLeadingWs = R"VRML(#VRML V2.0 utf8
PROFILE Interchange

DEF S Script {
  eventIn SFFloat set_value
  eventOut SFFloat value_changed
  url "javascript:
 function set_value( value ) {
   value_changed = value * 2;
 }
"
}
)VRML";

TEST_CASE("script cdata audit: script source verbatim VRML to XML") {
  // The inline javascript: body (with its significant leading space and
  // trailing-line indentation) stays in the url.
  codec::ClassicVrmlReader vrmlReader;
  auto doc = vrmlReader.readDocument(kVrmlScriptLeadingWs);
  std::shared_ptr<Script> s0;
  for (const auto &n : doc.scene.rootNodes)
    if (auto sc = std::dynamic_pointer_cast<Script>(n)) s0 = sc;
  REQUIRE_MESSAGE((s0 != nullptr), "vrml-verbatim: Script parsed from VRML");
  CHECK_MESSAGE((s0->getSourceCode().empty()), "vrml-verbatim: the body stays in the url");
  REQUIRE(s0->getUrl().size() == 1);
  const std::string urlVrml = s0->getUrl()[0];
  CHECK_MESSAGE((urlVrml.find("\n function set_value") != std::string::npos),
        "vrml-verbatim: leading whitespace preserved on VRML decode");

  // VRML -> XML, then reparse the XML.
  codec::XmlWriter xmlWriter;
  std::string xml = xmlWriter.writeDocument(doc);

  codec::XmlReader xmlReader;
  auto doc2 = xmlReader.readDocument(xml);
  std::shared_ptr<Script> s1;
  for (const auto &n : doc2.scene.rootNodes)
    if (auto sc = std::dynamic_pointer_cast<Script>(n)) s1 = sc;
  REQUIRE_MESSAGE((s1 != nullptr), "vrml-verbatim: Script re-parsed from XML");

  // The decisive assertion: byte-identical url across the round-trip.
  REQUIRE(s1->getUrl().size() == 1);
  CHECK_MESSAGE((s1->getUrl()[0] == urlVrml),
        "vrml-verbatim: url byte-identical after vrml->xml->reparse");
}

TEST_CASE("line ends in XML text read as LF, and a CR survives the writer") {
  // XML 1.0 2.11. A file saved with CR LF gave Scripts and shaders CR LF.
  CHECK(xml::parse("<a><![CDATA[1\r\n2\r3\n\r\n]]>x\r\ny&amp;\r\nz&#xD;</a>")->text == "1\n2\n3\n\nx\ny&\nz\r");
  CHECK(xml::parse("<a>x\r\ny</a>")->text == "x\ny");
  for (const std::string text : {"a\r\nb", "\r", "a]]>\r]]]>b]", "]\r]"})
    CHECK(xml::parse("<a><![CDATA[" + xml::cdataEscape(text) + "]]></a>")->text == text);
}

} // namespace

