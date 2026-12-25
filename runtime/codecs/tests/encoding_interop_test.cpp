#include "doctest/doctest.h"
// Text written for other X3D tools, and scenes whose meaning must not depend on
// the encoding that carried them.

#include "ClassicVrmlReader.hpp"
#include "FieldValueIO.hpp"
#include "JsonLite.hpp"
#include "JsonReader.hpp"
#include "Vrml97Writer.hpp"
#include "VrmlWriter.hpp"
#include "X3DCodecs.hpp"
#include "X3DParse.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DRuntime.hpp"

#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/ShaderPart.hpp"
#include "x3d/nodes/Transform.hpp"

#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::nodes;

namespace {

bool contains(const std::string &hay, const std::string &needle) {
  return hay.find(needle) != std::string::npos;
}

std::string scene(const std::string &body) {
  return "<X3D profile='Immersive' version='4.0'><Scene>" + body + "</Scene></X3D>";
}

runtime::X3DDocument readXml(const std::string &body) {
  return codec::XmlReader().readDocument(scene(body));
}

std::string toXml(const runtime::X3DDocument &doc) {
  return codec::XmlWriter().writeDocument(doc);
}

/// The document read directly, and after a hop through each other encoding.
std::vector<runtime::X3DDocument> everyEncoding(const std::string &body) {
  std::vector<runtime::X3DDocument> docs;
  docs.push_back(readXml(body));
  docs.push_back(codec::JsonReader().readDocument(codec::JsonWriter().writeDocument(docs[0])));
  docs.push_back(codec::ClassicVrmlReader().readDocument(codec::VrmlWriter().writeDocument(docs[0])));
  return docs;
}

void expand(runtime::X3DDocument &doc) {
  std::vector<runtime::ProtoWarning> warnings;
  runtime::expandScene(doc.scene, codec::noopProtoResolver, "", warnings);
  CHECK(warnings.empty());
}

template <typename T>
std::shared_ptr<T> root(const runtime::Scene &s, std::size_t i) {
  return i < s.rootNodes.size() ? std::dynamic_pointer_cast<T>(s.rootNodes[i]) : nullptr;
}

TEST_CASE("JSON reads source from the schema's #sourceCode and the older #sourceText") {
  for (const auto &key : {std::string("#sourceCode"), std::string("#sourceText")}) {
    const auto doc = codec::JsonReader().readDocument(
        R"({"X3D":{"@version":"4.0","@profile":"Immersive","Scene":{"-children":[
        {"Script":{"@DEF":"S",")" + key + R"(":["ecmascript:","function f() {}"]}},
        {"Shape":{"-appearance":{"Appearance":{"-shaders":[{"ComposedShader":{"-parts":[
          {"ShaderPart":{"@DEF":"P",")" + key + R"(":["","void main() {}"]}}]}}]}}}}]}}})");
    const auto script = std::dynamic_pointer_cast<Script>(doc.scene.resolve("S"));
    const auto part = std::dynamic_pointer_cast<ShaderPart>(doc.scene.resolve("P"));
    REQUIRE(script);
    REQUIRE(part);
    CHECK(script->getSourceCode() == "ecmascript:\nfunction f() {}");
    CHECK(part->getSourceCode() == "\nvoid main() {}");
    CHECK(contains(codec::JsonWriter().writeDocument(doc), "\"#sourceCode\": [\"ecmascript:\""));
  }
}

TEST_CASE("JSON output has the shape the Web3D schema requires") {
  const auto doc = readXml(
      "<Inline DEF='I' url='\"a.x3d\"'/><IMPORT inlineDEF='I' importedDEF='X' AS='Y'/>"
      "<TimeSensor DEF='T'/><Shape DEF='A'><Box/></Shape>"
      "<ROUTE fromNode='T' fromField='isActive' toNode='A' toField='visible'/>"
      "<EXPORT localDEF='A' AS='B'/>");
  const std::string json = codec::JsonWriter().writeDocument(doc);
  const auto parsed = json::parse(json);
  const auto *x3d = parsed.root().member("X3D");
  REQUIRE(x3d);
  REQUIRE(x3d->member("encoding"));
  CHECK(x3d->member("encoding")->str() == "UTF-8");
  const auto *sceneObject = x3d->member("Scene");
  REQUIRE(sceneObject);
  for (const char *statement : {"ROUTE", "IMPORT", "EXPORT"}) {
    CHECK_FALSE(sceneObject->member(statement));
    bool found = false;
    for (const auto &child : sceneObject->member("-children")->array())
      found = found || child.member(statement);
    CHECK_MESSAGE(found, statement);
  }
  // An SFNode field is one object, an MFNode field an array.
  for (const auto &child : sceneObject->member("-children")->array())
    if (const auto *shape = child.member("Shape")) CHECK(shape->member("-geometry")->isObject());
  const auto back = codec::JsonReader().readDocument(json);
  CHECK(back.scene.routes.size() == 1);
  CHECK(back.scene.imports.size() == 1);
  CHECK(back.scene.exports.size() == 1);
  CHECK(toXml(back) == toXml(doc));
}

TEST_CASE("undeclared prototype values survive every encoding") {
  const auto doc = readXml("<ProtoInstance name='Nope'><fieldValue name='a' value='1 2 3'/></ProtoInstance>");
  const std::string json = codec::JsonWriter().writeDocument(doc);
  CHECK(toXml(codec::JsonReader().readDocument(json)) == toXml(doc));
  const std::string classic = codec::VrmlWriter().writeDocument(doc);
  CHECK(contains(classic, "a 1 2 3"));
  // A value given as JSON numbers is kept as attribute text.
  const auto numbers = codec::JsonReader().readDocument(
      R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"ProtoInstance":{"@name":"Nope",
      "fieldValue":[{"@name":"a","@value":[1,2,3]}]}}]}}})");
  CHECK(contains(toXml(numbers), "value=\"1 2 3\""));
}

// §4.4.4: an IS connection may sit on a node given as a field value of an
// instance nested in the prototype body.
TEST_CASE("IS on a node inside a nested instance's field value") {
  const std::string body =
      "<ProtoDeclare name='Q'><ProtoInterface><field name='kids' type='MFNode' accessType='inputOutput'/>"
      "</ProtoInterface><ProtoBody><Group><IS><connect nodeField='children' protoField='kids'/></IS></Group>"
      "</ProtoBody></ProtoDeclare>"
      "<ProtoDeclare name='P'><ProtoInterface><field name='t' type='SFVec3f' accessType='inputOutput' value='1 2 3'/>"
      "</ProtoInterface><ProtoBody><Group><ProtoInstance name='Q'><fieldValue name='kids'>"
      "<Transform><IS><connect nodeField='translation' protoField='t'/></IS></Transform>"
      "</fieldValue></ProtoInstance></Group></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='P'><fieldValue name='t' value='7 8 9'/></ProtoInstance>";
  const std::string expected = toXml(readXml(body));
  CHECK(contains(expected, "protoField=\"t\""));
  for (auto &doc : everyEncoding(body)) {
    CHECK(toXml(doc) == expected);
    expand(doc);
    const auto outer = root<Group>(doc.scene, 0);
    REQUIRE(outer);
    REQUIRE(outer->getChildren().size() == 1);
    const auto inner = std::dynamic_pointer_cast<Group>(outer->getChildren()[0]);
    REQUIRE(inner);
    REQUIRE(inner->getChildren().size() == 1);
    const auto leaf = std::dynamic_pointer_cast<Transform>(inner->getChildren()[0]);
    REQUIRE(leaf);
    CHECK(leaf->getTranslation() == SFVec3f{7, 8, 9});
  }
}

TEST_CASE("USE of an instance named in the same prototype body") {
  const std::string body =
      "<ProtoDeclare name='Q'><ProtoInterface><field name='t' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>"
      "</ProtoInterface><ProtoBody><Transform><IS><connect nodeField='translation' protoField='t'/></IS>"
      "</Transform></ProtoBody></ProtoDeclare>"
      "<ProtoDeclare name='P'><ProtoInterface><field name='t' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>"
      "</ProtoInterface><ProtoBody><Group>"
      "<ProtoInstance name='Q' DEF='In'><IS><connect nodeField='t' protoField='t'/></IS></ProtoInstance>"
      "<Group><ProtoInstance USE='In'/></Group></Group></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='P'><fieldValue name='t' value='1 0 0'/></ProtoInstance>"
      "<ProtoInstance name='P'><fieldValue name='t' value='2 0 0'/></ProtoInstance>";
  const std::string expected = toXml(readXml(body));
  CHECK(contains(expected, "USE=\"In\""));
  CHECK_FALSE(contains(expected, "name=\"\""));
  for (auto &doc : everyEncoding(body)) {
    CHECK(toXml(doc) == expected);
    expand(doc);
    std::shared_ptr<X3DNode> previous;
    for (std::size_t i = 0; i < 2; ++i) {
      const auto outer = root<Group>(doc.scene, i);
      REQUIRE(outer);
      REQUIRE(outer->getChildren().size() == 2);
      const auto first = std::dynamic_pointer_cast<Transform>(outer->getChildren()[0]);
      const auto holder = std::dynamic_pointer_cast<Group>(outer->getChildren()[1]);
      REQUIRE(first);
      REQUIRE(holder);
      REQUIRE(holder->getChildren().size() == 1);
      CHECK(holder->getChildren()[0] == first);
      CHECK(first->getTranslation() == SFVec3f{float(i + 1), 0, 0});
      CHECK(first != previous); // each outer instance has its own
      previous = first;
    }
  }
}

TEST_CASE("a ProtoInstance USE of an unknown name is reported and dropped") {
  const std::string use = "<ProtoInstance USE='Missing'/>";
  for (const std::string &body :
       {use, "<Group>" + use + "</Group>",
        "<ProtoDeclare name='P'><ProtoBody><Group>" + use + "</Group>" + use + "</ProtoBody></ProtoDeclare>"}) {
    const auto doc = readXml(body);
    REQUIRE_FALSE(doc.readerWarnings.empty());
    CHECK(contains(doc.readerWarnings[0].detail, "'Missing'"));
    CHECK_FALSE(contains(toXml(doc), "ProtoInstance"));
    CHECK_NOTHROW(codec::VrmlWriter().writeDocument(doc));
  }
  const auto doc = codec::JsonReader().readDocument(
      R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"ProtoInstance":{"@USE":"Missing"}}]}}})");
  CHECK_FALSE(doc.readerWarnings.empty());
  CHECK(doc.scene.protoInstances.empty());
}

TEST_CASE("an instance held by a Script field is the one its USE names") {
  const std::string body =
      "<ProtoDeclare name='P'><ProtoBody><Transform/></ProtoBody></ProtoDeclare>"
      "<Script DEF='S'><field name='n' type='SFNode' accessType='initializeOnly'><ProtoInstance name='P' DEF='PI'/></field>"
      "<field name='m' type='MFNode' accessType='initializeOnly'><ProtoInstance name='P'/></field></Script>"
      "<Group><ProtoInstance USE='PI'/></Group>";
  const std::string expected = toXml(readXml(body));
  for (auto &doc : everyEncoding(body)) {
    CHECK(toXml(doc) == expected);
    expand(doc);
    const auto script = root<Script>(doc.scene, 0);
    const auto group = root<Group>(doc.scene, 1);
    REQUIRE(script);
    REQUIRE(group);
    REQUIRE(group->getChildren().size() == 1);
    const auto held = std::any_cast<SFNode>(doc.scene.authorFields->getValue(*script, "n"));
    CHECK(std::dynamic_pointer_cast<Transform>(held));
    CHECK(group->getChildren()[0] == held);
    const auto many = std::any_cast<MFNode>(doc.scene.authorFields->getValue(*script, "m"));
    REQUIRE(many.size() == 1);
    CHECK(std::dynamic_pointer_cast<Transform>(many[0]));
    CHECK(toXml(doc) == expected);
  }
}

TEST_CASE("ClassicVRML escapes EXTERNPROTO urls") {
  const auto doc = readXml(
      "<ExternProtoDeclare name='E' url='\"a\\\"b\\\\c.x3d#E\"'><field name='x' type='SFFloat' accessType='inputOutput'/>"
      "</ExternProtoDeclare>");
  const auto back = codec::ClassicVrmlReader().readDocument(codec::VrmlWriter().writeDocument(doc));
  CHECK(toXml(back) == toXml(doc));
}

// Neither ClassicVRML nor VRML97 has a field for inline source, so a url entry
// carries it.
TEST_CASE("ClassicVRML and VRML97 carry inline source in the url") {
  const auto doc = readXml(
      "<Script DEF='A'><![CDATA[ecmascript:\nvar a = 5 % 3; // \"q\"]]></Script>"
      "<Script DEF='B'><![CDATA[var b;]]></Script>"
      "<Shape><Appearance><ComposedShader language='GLSL'><ShaderPart DEF='C'><![CDATA[#version 300 es\nx = 5 % 3;]]>"
      "</ShaderPart></ComposedShader></Appearance></Shape>");
  const std::string classic = codec::VrmlWriter().writeDocument(doc);
  CHECK_FALSE(contains(classic, "sourceCode"));
  const auto back = codec::ClassicVrmlReader().readDocument(classic);
  const auto a = std::dynamic_pointer_cast<Script>(back.scene.resolve("A"));
  const auto b = std::dynamic_pointer_cast<Script>(back.scene.resolve("B"));
  const auto c = std::dynamic_pointer_cast<ShaderPart>(back.scene.resolve("C"));
  REQUIRE(a);
  REQUIRE(b);
  REQUIRE(c);
  CHECK(a->getUrl() == MFString{"ecmascript:\nvar a = 5 % 3; // \"q\""});
  CHECK(b->getUrl() == MFString{"ecmascript:var b;"});
  CHECK(c->getUrl() == MFString{"data:text/plain,%23version%20300%20es%0Ax%20=%205%20%25%203;"});
  codec::Vrml97Writer v97;
  const std::string vrml97 = v97.writeDocument(doc);
  CHECK_FALSE(contains(vrml97, "javascript:ecmascript:"));
  CHECK(contains(vrml97, "javascript:var b;"));
}

TEST_CASE("VRML97 writes a Script field that refers to a node around it") {
  const auto doc = readXml(
      "<Transform DEF='Out'><Script DEF='S'><field name='o' type='SFNode' accessType='initializeOnly'>"
      "<Transform USE='Out'/></field><field name='s' type='SFNode' accessType='initializeOnly'>"
      "<Script USE='S'/></field></Script></Transform>");
  codec::Vrml97Writer writer;
  std::string text;
  REQUIRE_NOTHROW(text = writer.writeDocument(doc));
  CHECK(contains(text, "USE Out"));
  CHECK(contains(text, "USE S"));
}

TEST_CASE("XML writes shader source as CDATA") {
  const std::string body = "<Shape><Appearance><ComposedShader><ShaderPart><![CDATA[a < b]]></ShaderPart>"
                           "</ComposedShader></Appearance></Shape>";
  const std::string xml = toXml(readXml(body));
  CHECK(contains(xml, "<![CDATA[a < b]]>"));
  CHECK_FALSE(contains(xml, "sourceCode"));
}

TEST_CASE("the largest float reads back without a range warning") {
  const float most = std::numeric_limits<float>::max();
  const auto doc = readXml("<Transform translation='3.4028235e+38 -3.4028235e+38 0'/>");
  const auto t = root<Transform>(doc.scene, 0);
  REQUIRE(t);
  CHECK(t->getTranslation() == SFVec3f{most, -most, 0});
  CHECK(codec::parseDocument(toXml(doc), codec::Encoding::XML).readerWarnings.empty());
  CHECK_FALSE(codec::checkValueSyntax(core::X3DFieldType::SFFloat, "3.4028235e+38"));
  CHECK(codec::checkValueSyntax(core::X3DFieldType::SFFloat, "3.5e+38"));
}

} // namespace

// ISO/IEC 19776-1 §4.3.12 names the attribute exportedDEF, the X3D schema importedDEF.
TEST_CASE("an XML IMPORT names the node in the Inline with exportedDEF or importedDEF") {
  const auto imported = [](const std::string &attributes) {
    const auto doc = codec::XmlReader().readDocument(
        "<X3D profile='Full' version='4.0'><Scene><Inline DEF='I'/><IMPORT inlineDEF='I' " +
        attributes + " AS='B'/></Scene></X3D>");
    REQUIRE(doc.scene.imports.size() == 1);
    CHECK(doc.readerWarnings.empty());
    CHECK(codec::XmlWriter().writeDocument(doc).find("importedDEF") != std::string::npos);
    return doc.scene.imports[0].importedDEF;
  };
  CHECK(imported("exportedDEF='A'") == "A");
  CHECK(imported("importedDEF='A'") == "A");
  CHECK(imported("exportedDEF='X' importedDEF='A'") == "A");
}

// X3D 4.1 gives IMPORT and EXPORT an optional description.
TEST_CASE("IMPORT and EXPORT descriptions survive every encoding") {
  const std::string note = "the \"front\" door";
  auto docs = everyEncoding(
      "<Group DEF='G'/><Inline DEF='I'/>"
      "<IMPORT inlineDEF='I' importedDEF='A' AS='B' description='the &quot;front&quot; door'/>"
      "<EXPORT localDEF='G' description='the &quot;front&quot; door'/>"
      "<EXPORT localDEF='G' AS='H'/>");
  docs.push_back(codec::ClassicVrmlReader().readDocument(
      "#X3D V4.1 utf8\nPROFILE Immersive\nDEF G Group {} DEF I Inline {}\n"
      "IMPORT I.A AS B DESCRIPTION \"the \\\"front\\\" door\"\n"
      "EXPORT G DESCRIPTION \"the \\\"front\\\" door\"\nEXPORT G AS H\n"));
  for (const auto &doc : docs) {
    REQUIRE(doc.scene.imports.size() == 1);
    CHECK(doc.scene.imports[0].as == "B");
    CHECK(doc.scene.imports[0].description == note);
    REQUIRE(doc.scene.exports.size() == 2);
    CHECK(doc.scene.exports[0].description == note);
    CHECK(doc.scene.exports[1].as == "H");
    CHECK(doc.scene.exports[1].description.empty());
  }
}
