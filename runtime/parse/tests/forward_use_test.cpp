#include "doctest/doctest.h"
// X3D 4.1 (draft 4.4.3, 4.4.6): a USE may come before its DEF and an IMPORT
// before its Inline, in the same file or prototype body.
#include "X3DParse.hpp"
#include "DynamicField.hpp"
#include "XmlWriter.hpp"
#include "validate/Validate.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/Shape.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

using namespace x3d;
using Kind = runtime::ReaderWarning::Kind;
using NodePtr = std::shared_ptr<nodes::X3DNode>;

namespace {

std::string asXml(const std::string &scene, const std::string &version = "4.1") {
  return "<X3D profile='Full' version='" + version + "'><Scene>" + scene + "</Scene></X3D>";
}
std::string asClassic(const std::string &scene, const std::string &version = "4.1") {
  return "#X3D V" + version + " utf8\nPROFILE Full\n" + scene;
}
std::string asJson(const std::string &children, const std::string &version = "4.1") {
  return R"({"X3D":{"@profile":"Full","@version":")" + version + R"(","Scene":{"-children":[)" + children + "]}}}";
}

std::size_t warnings(const runtime::X3DDocument &doc, std::string_view phrase) {
  return static_cast<std::size_t>(std::ranges::count_if(doc.readerWarnings, [&](const auto &w) {
    return w.detail.find(phrase) != std::string::npos;
  }));
}

std::vector<NodePtr> childrenOf(const NodePtr &node) {
  const auto group = std::dynamic_pointer_cast<nodes::Group>(node);
  REQUIRE(group);
  const auto children = group->getChildren();
  return {children.begin(), children.end()};
}

} // namespace

TEST_CASE("a USE before its DEF shares the node in a 4.1 document") {
  for (const auto &text : {
           asXml("<Shape><Appearance><Material USE='Red'/></Appearance><Box/></Shape>"
               "<Shape><Appearance><Material DEF='Red' diffuseColor='1 0 0'/></Appearance><Sphere/></Shape>"),
           asClassic("Shape { appearance Appearance { material USE Red } geometry Box { } }\n"
                   "Shape { appearance Appearance { material DEF Red Material { diffuseColor 1 0 0 } } geometry Sphere { } }"),
           asJson(R"({"Shape":{"-appearance":{"Appearance":{"-material":{"Material":{"@USE":"Red"}}}},"-geometry":{"Box":{}}}},
                   {"Shape":{"-appearance":{"Appearance":{"-material":{"Material":{"@DEF":"Red","@diffuseColor":[1,0,0]}}}},"-geometry":{"Sphere":{}}}})")}) {
    CAPTURE(text[0]);
    const auto doc = codec::parseDocument(text);
    CHECK(doc.readerWarnings.empty());
    CHECK(runtime::validate(doc).valid());
    REQUIRE(doc.scene.rootNodes.size() == 2);
    const auto material = [&](std::size_t i) {
      const auto shape = std::dynamic_pointer_cast<nodes::Shape>(doc.scene.rootNodes[i]);
      REQUIRE(shape);
      const auto appearance = std::dynamic_pointer_cast<nodes::Appearance>(shape->getAppearance());
      REQUIRE(appearance);
      return std::dynamic_pointer_cast<nodes::Material>(appearance->getMaterial());
    };
    REQUIRE(material(0));
    CHECK(material(0) == material(1));
    CHECK(material(0) == doc.scene.resolve("Red"));
    CHECK(material(0)->getDEF() == "Red");
    CHECK(material(0)->getDiffuseColor().r == 1.0f);

    // Saved text has the DEF first, so it also reads under the 4.0 rule.
    const auto again = codec::parseDocument(codec::XmlWriter{}.writeDocument(doc));
    CHECK(again.readerWarnings.empty());
  }
}

TEST_CASE("siblings keep their order around a USE before its DEF") {
  const auto doc = codec::parseDocument(
      asXml("<Group><Transform/><Group USE='Later'/><Shape/></Group><Group USE='Later'/><Group DEF='Later'><Switch/></Group>"));
  CHECK(doc.readerWarnings.empty());
  REQUIRE(doc.scene.rootNodes.size() == 3);
  const auto children = childrenOf(doc.scene.rootNodes[0]);
  REQUIRE(children.size() == 3);
  CHECK(children[0]->nodeTypeName() == "Transform");
  CHECK(children[1] == doc.scene.resolve("Later"));
  CHECK(children[2]->nodeTypeName() == "Shape");
  CHECK(doc.scene.rootNodes[1] == children[1]);
  CHECK(doc.scene.rootNodes[2] == children[1]);
  CHECK(childrenOf(children[1]).size() == 1);
}

TEST_CASE("before 4.1, or with no DEF at all, a USE is still dropped") {
  const std::string scene = "<Group USE='Later'/><Group DEF='Later'/>";
  const auto older = codec::parseDocument(asXml(scene, "4.0"));
  CHECK(warnings(older, "USE 'Later' names no earlier node and was dropped") == 1);
  CHECK(older.scene.rootNodes.size() == 1);

  const auto missing = codec::parseDocument(asXml("<Group USE='Nowhere'/><Group USE='Later'/><Group DEF='Later'/>"));
  CHECK(warnings(missing, "USE 'Nowhere' names no node in its scope and was dropped (line 1)") == 1);
  CHECK(missing.readerWarnings.size() == 1);
  CHECK(missing.scene.rootNodes.size() == 2);
}

TEST_CASE("a USE before its DEF never makes a node contain itself") {
  for (const auto &text : {
           asXml("<Group DEF='A'><Group USE='B'/></Group><Group DEF='B'><Group><Group USE='A'/></Group></Group>"),
           asClassic("DEF A Group { children USE B } DEF B Group { children Group { children USE A } }"),
           asJson(R"({"Group":{"@DEF":"A","-children":[{"Group":{"@USE":"B"}}]}},
                   {"Group":{"@DEF":"B","-children":[{"Group":{"-children":[{"Group":{"@USE":"A"}}]}}]}})"),
           // The USE in C is the only way from C to B, whose child A names C.
           asXml("<Group DEF='A'><Group USE='C'/></Group><Group DEF='B'><Group USE='A'/></Group><Group DEF='C'><Group USE='B'/></Group>")}) {
    CAPTURE(text);
    std::vector<std::weak_ptr<nodes::X3DNode>> roots;
    {
      const auto doc = codec::parseDocument(text);
      CHECK(std::ranges::count(doc.readerWarnings, Kind::CyclicUse, &runtime::ReaderWarning::kind) == 1);
      CHECK(doc.readerWarnings.size() == 1);
      CHECK(childrenOf(doc.scene.resolve("A")).empty());
      CHECK(childrenOf(doc.scene.resolve("B")).size() == 1);
      roots.assign(doc.scene.rootNodes.begin(), doc.scene.rootNodes.end());
    }
    for (const auto &root : roots) CHECK(root.expired());
  }
}

TEST_CASE("a prototype body has its own names for a USE before its DEF") {
  for (const auto &text : {
           asXml("<Group DEF='Outer'/><ProtoDeclare name='P'><ProtoInterface/><ProtoBody>"
               "<Group><Group USE='Inner'/><Group USE='Outer'/></Group><Group DEF='Inner'><Shape/></Group>"
               "</ProtoBody></ProtoDeclare><Group USE='Inner'/><ProtoInstance name='P'/>"),
           asClassic("DEF Outer Group { } PROTO P [ ] { Group { children [ USE Inner USE Outer ] } "
                   "DEF Inner Group { children Shape { } } } Group { children USE Inner } P { }")}) {
    CAPTURE(text[0]);
    const auto doc = codec::parseDocument(text);
    CHECK(warnings(doc, "USE 'Outer' names no node") == 1);
    CHECK(warnings(doc, "USE 'Inner' names no node") == 1);
    CHECK(doc.readerWarnings.size() == 2);
    const auto instance = childrenOf(doc.scene.rootNodes.back());
    REQUIRE(instance.size() == 1);
    CHECK(childrenOf(instance[0]).size() == 1);
  }
}

TEST_CASE("a prototype instance and an unknown node can be used before their DEF") {
  const auto doc = codec::parseDocument(
      asXml("<ProtoDeclare name='P'><ProtoInterface><field name='c' type='MFNode' accessType='inputOutput'/></ProtoInterface>"
          "<ProtoBody><Group><IS><connect nodeField='children' protoField='c'/></IS></Group></ProtoBody></ProtoDeclare>"
          "<Group><ProtoInstance USE='I'/><Vendor USE='V'/></Group>"
          "<ProtoInstance name='P' DEF='I'><fieldValue name='c'><Shape/><ProtoInstance USE='I'/></fieldValue></ProtoInstance>"
          "<Vendor DEF='V' size='2'/>"));
  CHECK(std::ranges::count(doc.readerWarnings, Kind::CyclicUse, &runtime::ReaderWarning::kind) == 1);
  REQUIRE(doc.scene.rootNodes.size() == 3);
  const auto children = childrenOf(doc.scene.rootNodes[0]);
  REQUIRE(children.size() == 2);
  CHECK(children[0] == doc.scene.rootNodes[1]); // expanded once, shared
  CHECK(childrenOf(children[0]).size() == 1);
  const auto vendor = std::dynamic_pointer_cast<runtime::UnknownNode>(children[1]);
  REQUIRE(vendor);
  CHECK(vendor->attributes.size() == 1);
}

TEST_CASE("Script fields may name each other's nodes in any order") {
  const auto doc = codec::parseDocument(
      asXml("<Script DEF='S'><field name='t' type='SFNode' accessType='initializeOnly'><Script USE='T'/></field></Script>"
          "<Script DEF='T'><field name='s' type='SFNode' accessType='initializeOnly'><Script USE='S'/></field></Script>"));
  CHECK(doc.readerWarnings.empty());
  const auto script = doc.scene.resolve("S");
  const auto fields = doc.scene.authorFields->authorFields(*script);
  REQUIRE(fields.size() == 1);
  CHECK(std::any_cast<core::SFNode>(fields[0].get(*script)) == doc.scene.resolve("T"));
}

TEST_CASE("the first reading of a text read twice costs nothing and says nothing") {
  codec::ParseLimits limits;
  limits.maxNodes = 4;
  const auto doc = codec::parseDocument(
      asXml("<Group USE='D'/><Group DEF='D'><Shape/><Transform scale='2'/><Box bogus='1'/></Group>"),
      codec::Encoding::XML, {}, {}, {}, {}, limits);
  CHECK(warnings(doc, "bogus") == 1);
  CHECK(warnings(doc, "scale") == 1);
}

TEST_CASE("a chain of USEs before their DEFs nests no deeper than nodes may") {
  const auto chain = [](int count) {
    std::string scene;
    for (int i = 0; i < count; ++i)
      scene += "<Group DEF='G" + std::to_string(i) + "'><Group><Group USE='G" + std::to_string(i + 1) + "'/></Group></Group>";
    return asXml(scene + "<Group DEF='G" + std::to_string(count) + "'/>");
  };
  const auto doc = codec::parseDocument(chain(499));
  CHECK(doc.readerWarnings.empty());
  CHECK(childrenOf(childrenOf(doc.scene.rootNodes[0])[0])[0] == doc.scene.rootNodes[1]);
  CHECK_THROWS_WITH(codec::parseDocument(chain(501)), doctest::Contains("nest too deeply"));
}

TEST_CASE("an IMPORT may come before its Inline in a 4.1 document") {
  const auto imports = [](const std::string &version) {
    return std::vector<std::string>{
        asXml("<IMPORT inlineDEF='I' importedDEF='T' AS='m'/><Inline DEF='I' load='false' url='\"a.x3d\"'/>", version),
        asClassic("IMPORT I.T AS m DEF I Inline { load FALSE url \"a.x3d\" }", version),
        asJson(R"({"IMPORT":{"@inlineDEF":"I","@importedDEF":"T","@AS":"m"}},{"Inline":{"@DEF":"I","@load":false,"@url":["a.x3d"]}})", version)};
  };
  for (const auto &text : imports("4.1")) {
    const auto doc = codec::parseDocument(text);
    CAPTURE(text[0]);
    CHECK(doc.readerWarnings.empty());
    CHECK(doc.scene.imports.size() == 1);
  }
  for (const auto &text : imports("4.0")) {
    const auto doc = codec::parseDocument(text);
    CHECK(warnings(doc, "IMPORT must follow the Inline DEF 'I'") == 1);
    CHECK(doc.scene.imports.empty());
  }
  const auto missing = codec::parseDocument(asXml("<IMPORT inlineDEF='I' importedDEF='T' AS='m'/>\n<Group/>"));
  CHECK(warnings(missing, "IMPORT names no Inline DEF 'I' in the same scope (alias 'm' discarded) (line 1)") == 1);
  CHECK(missing.scene.imports.empty());
}

TEST_CASE("a ROUTE must still follow its nodes in a 4.1 document") {
  const auto doc = codec::parseDocument(
      asXml("<Group><TimeSensor USE='C'/></Group><ROUTE fromNode='C' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
          "<TimeSensor DEF='C'/><PositionInterpolator DEF='P'/>"));
  CHECK(warnings(doc, "must follow its DEF or IMPORT") == 2);
}
