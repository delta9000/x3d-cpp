#include "doctest/doctest.h"
// Unknown-node passthrough: the XML reader keeps an element of unknown type as
// an opaque runtime::UnknownNode and the XML writers re-emit it unchanged.
#include "CanonicalXmlWriter.hpp"
#include "JsonWriter.hpp"
#include "VrmlWriter.hpp"
#include "XmlWriter.hpp"
#include "X3DParse.hpp"
#include "OpaqueValue.hpp"
#include "X3DProtoExpand.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Transform.hpp"

#include <cstddef>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using x3d::runtime::UnknownNode;
using Kind = x3d::runtime::ReaderWarning::Kind;

namespace {

const char *const kScene =
    "<X3D profile='Full' version='4.1'><Scene>"
    "<Transform DEF='T'>"
    "<Shape><IndexedFaceSet coordIndex='0 1 2 -1'>"
    "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
    "<VendorVertexData vector='1 0 0 1'/>"
    "</IndexedFaceSet></Shape>"
    "<VendorLight DEF='E' intensity='0.5' zzz='a &lt; b'>"
    "<ImageCubeMapTexture DEF='I' containerField='diffuseTexture' url='\"a.png\"'/>"
    "</VendorLight>"
    "</Transform>"
    "<VendorLight USE='E'/>"
    "<InstancedShape translations='0 0 0 1 1 1'><Box DEF='B'/></InstancedShape>"
    "<Shape><Box USE='B'/></Shape>"
    "</Scene></X3D>";

x3d::runtime::X3DDocument read(const std::string &xml) {
  return x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML);
}

std::size_t count(const std::string &hay, const std::string &needle) {
  std::size_t n = 0;
  for (auto p = hay.find(needle); p != std::string::npos;
       p = hay.find(needle, p + needle.size()))
    ++n;
  return n;
}

} // namespace

TEST_CASE("XML reader keeps unknown elements as opaque nodes") {
  auto doc = read(kScene);
  REQUIRE(doc.scene.rootNodes.size() == 4);

  auto t = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.rootNodes[0]);
  REQUIRE(t);
  REQUIRE(t->getChildren().size() == 2);
  auto env = std::dynamic_pointer_cast<UnknownNode>(t->getChildren()[1]);
  REQUIRE(env);
  CHECK(env->nodeTypeName() == "VendorLight");
  CHECK(env->getDEF() == "E");
  REQUIRE(env->attributes.size() == 2);
  CHECK(env->attributes[0].first == "intensity");
  CHECK(env->attributes[0].second == "0.5");
  CHECK(env->attributes[1].second == "a < b");
  CHECK(env->fields().empty());

  // A known child of an unknown node is read normally and its DEF resolves.
  REQUIRE(env->children.size() == 1);
  CHECK(env->children[0].containerField == "diffuseTexture");
  CHECK(env->children[0].node->nodeTypeName() == "ImageCubeMapTexture");
  CHECK(doc.scene.resolve("I") == env->children[0].node);

  // USE of an unknown node shares identity.
  CHECK(doc.scene.rootNodes[1] == t->getChildren()[1]);
  CHECK(doc.scene.resolve("E") == doc.scene.rootNodes[1]);

  // A DEF inside an unknown node is usable from known content.
  auto shape = std::dynamic_pointer_cast<x3d::nodes::Shape>(doc.scene.rootNodes[3]);
  REQUIRE(shape);
  CHECK(shape->getGeometry() == doc.scene.resolve("B"));

  std::size_t kept = 0;
  for (const auto &w : doc.readerWarnings)
    if (w.kind == Kind::UnknownNode &&
        w.detail.find("kept as opaque") != std::string::npos)
      ++kept;
  CHECK(kept == 3); // VendorLight, VendorVertexData, InstancedShape
}

TEST_CASE("an unknown child with no field on its parent does not displace a real child") {
  auto doc = read(kScene);
  auto t = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.rootNodes[0]);
  auto shape = std::dynamic_pointer_cast<x3d::nodes::Shape>(t->getChildren()[0]);
  REQUIRE(shape);
  auto ifs = std::dynamic_pointer_cast<x3d::nodes::IndexedFaceSet>(shape->getGeometry());
  REQUIRE(ifs);
  REQUIRE(ifs->getCoord());
  CHECK(ifs->getCoord()->nodeTypeName() == "Coordinate");
  auto parked = doc.scene.opaqueChildren.find(ifs.get());
  REQUIRE(parked != doc.scene.opaqueChildren.end());
  REQUIRE(parked->second.size() == 1);
  CHECK(parked->second[0]->nodeTypeName() == "VendorVertexData");
}

TEST_CASE("XML writers re-emit unknown nodes and the output is stable") {
  auto doc = read(kScene);
  const std::string once = x3d::codec::XmlWriter().writeDocument(doc);
  CHECK(count(once, "<VendorLight DEF=\"E\" intensity=\"0.5\" zzz=\"a &lt; b\">") == 1);
  CHECK(count(once, "<VendorLight USE=\"E\"/>") == 1);
  CHECK(count(once, "<VendorVertexData vector=\"1 0 0 1\"/>") == 1);
  CHECK(count(once, "<InstancedShape translations=\"0 0 0 1 1 1\">") == 1);
  CHECK(count(once, "<Box DEF=\"B\"/>") == 1);
  CHECK(count(once, "containerField=\"diffuseTexture\"") == 1);

  auto again = read(once);
  CHECK(x3d::codec::XmlWriter().writeDocument(again) == once);

  const std::string canon = x3d::codec::CanonicalXmlWriter().writeDocument(doc);
  CHECK(count(canon, "<VendorLight DEF='E'") == 1);
  CHECK(count(canon, "<VendorVertexData vector='1 0 0 1'/>") == 1);
}

TEST_CASE("XML to ClassicVRML or JSON and back keeps unknown nodes") {
  auto doc = read(kScene);
  const std::string direct = x3d::codec::XmlWriter().writeDocument(doc);

  const std::string vrml = x3d::codec::VrmlWriter().writeDocument(doc);
  CHECK(vrml.find("DEF E VendorLight {") != std::string::npos);
  CHECK(vrml.find("intensity 0.5") != std::string::npos);
  CHECK(vrml.find("zzz \"a < b\"") != std::string::npos);
  CHECK(vrml.find("diffuseTexture DEF I ImageCubeMapTexture") != std::string::npos);
  auto fromVrml = x3d::codec::parseDocument(vrml, x3d::codec::Encoding::ClassicVRML);
  CHECK(x3d::codec::XmlWriter().writeDocument(fromVrml) == direct);

  const std::string json = x3d::codec::JsonWriter().writeDocument(doc);
  CHECK(json.find("\"@intensity\": 0.5") != std::string::npos);
  CHECK(json.find("\"@translations\": [0, 0, 0, 1, 1, 1]") != std::string::npos);
  auto fromJson = x3d::codec::parseDocument(json, x3d::codec::Encoding::JSON);
  CHECK(x3d::codec::XmlWriter().writeDocument(fromJson) == direct);

  // Identity survives: the USE still shares the DEF'd node.
  CHECK(fromVrml.scene.rootNodes[1] == fromVrml.scene.resolve("E"));
  CHECK(fromJson.scene.rootNodes[1] == fromJson.scene.resolve("E"));
  for (const auto *d : {&fromVrml, &fromJson})
    for (const auto &w : d->readerWarnings)
      if (w.kind == Kind::UnknownNode) CHECK(w.preserved);
}

TEST_CASE("ClassicVRML reader keeps an unknown node's values, children and source") {
  auto doc = x3d::codec::parseDocument(
      "#X3D V4.1 utf8\nPROFILE Full\n"
      "Transform { children [\n"
      "  DEF V VendorThing {\n"
      "    on TRUE size 2 vec 1 0 0 1 label \"hi there\" urls [ \"a.png\" \"b.png\" ]\n"
      "    sourceCode \"line1\nline2\"\n"
      "    shape Shape { geometry Box { } }\n"
      "    parts [ VendorPart { n 1 } VendorPart { n 2 } ]\n"
      "  }\n"
      "] }\n",
      x3d::codec::Encoding::ClassicVRML);
  auto v = std::dynamic_pointer_cast<UnknownNode>(doc.scene.resolve("V"));
  REQUIRE(v);
  REQUIRE(v->attributes.size() == 5);
  CHECK(v->attributes[0] == std::pair<std::string, std::string>{"on", "true"});
  CHECK(v->attributes[1].second == "2");
  CHECK(v->attributes[2].second == "1 0 0 1");
  CHECK(v->attributes[3].second == "hi there");
  CHECK(v->attributes[4].second == "\"a.png\" \"b.png\"");
  CHECK(v->text == "line1\nline2");
  REQUIRE(v->children.size() == 3);
  CHECK(v->children[0].containerField == "shape");
  CHECK(v->children[0].node->nodeTypeName() == "Shape");
  CHECK(v->children[1].containerField == "parts");
  CHECK(v->children[2].node->nodeTypeName() == "VendorPart");

  const std::string xml = x3d::codec::XmlWriter().writeDocument(doc);
  CHECK(count(xml, "<VendorThing DEF=\"V\" on=\"true\" size=\"2\" vec=\"1 0 0 1\" "
                   "label=\"hi there\"") == 1);
  CHECK(count(xml, "containerField=\"parts\"") == 2);
  CHECK(count(xml, "line1") == 1);

  // The JSON writer carries the source as #sourceCode lines.
  const std::string json = x3d::codec::JsonWriter().writeDocument(doc);
  CHECK(json.find("\"#sourceCode\": [\"line1\", \"line2\"]") != std::string::npos);
  CHECK(json.find("\"@on\": true") != std::string::npos);
  CHECK(json.find("\"@urls\": [\"a.png\", \"b.png\"]") != std::string::npos);
  auto back = x3d::codec::parseDocument(json, x3d::codec::Encoding::JSON);
  CHECK(x3d::codec::XmlWriter().writeDocument(back) == xml);
}

TEST_CASE("an unknown node in a PROTO body expands with its IS values") {
  const char *const scene =
      "<X3D profile='Full' version='4.1'><Scene>"
      "<ProtoDeclare name='P'><ProtoInterface>"
      "<field name='level' type='SFFloat' accessType='initializeOnly' value='0.25'/>"
      "</ProtoInterface><ProtoBody>"
      "<Group><VendorLight color='1 0 0'><IS><connect nodeField='intensity' protoField='level'/>"
      "</IS></VendorLight></Group>"
      "</ProtoBody></ProtoDeclare>"
      "<ProtoInstance DEF='A' name='P'><fieldValue name='level' value='0.75'/></ProtoInstance>"
      "<ProtoInstance DEF='B' name='P'/>"
      "</Scene></X3D>";
  for (auto encoding : {x3d::codec::Encoding::XML, x3d::codec::Encoding::ClassicVRML,
                        x3d::codec::Encoding::JSON}) {
    auto source = read(scene);
    std::string text = x3d::codec::XmlWriter().writeDocument(source);
    if (encoding == x3d::codec::Encoding::ClassicVRML)
      text = x3d::codec::VrmlWriter().writeDocument(source);
    else if (encoding == x3d::codec::Encoding::JSON)
      text = x3d::codec::JsonWriter().writeDocument(source);
    auto doc = x3d::codec::parseDocument(text, encoding);
    std::vector<x3d::runtime::ProtoWarning> warnings;
    x3d::runtime::expandScene(doc.scene, x3d::codec::noopProtoResolver, "", warnings);
    const auto light = [&](const char *def) -> std::shared_ptr<UnknownNode> {
      auto group = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve(def));
      if (!group || group->getChildren().empty()) return nullptr;
      return std::dynamic_pointer_cast<UnknownNode>(group->getChildren()[0]);
    };
    for (const auto &entry : {std::pair{"A", "0.75"}, std::pair{"B", "0.25"}}) {
      // Named, not structured bindings: CAPTURE is a lambda, and clang 14 cannot capture bindings.
      const char *def = entry.first;
      const char *level = entry.second;
      CAPTURE(def);
      auto l = light(def);
      REQUIRE(l);
      REQUIRE(l->attributes.size() == 2);
      CHECK(l->attributes[0].second == "1 0 0");
      CHECK(l->attributes[1] == std::pair<std::string, std::string>{"intensity", level});
    }
  }
}

TEST_CASE("opaque values convert between XML, ClassicVRML and JSON forms") {
  namespace op = x3d::codec::opaque;
  const auto json = [](const op::Value &v) {
    return op::toJson(v, [](const std::string &s) { return "\"" + s + "\""; });
  };
  const auto mf = op::fromWire(R"("a \"q\"" "b")");
  CHECK(mf.list);
  REQUIRE(mf.atoms.size() == 2);
  CHECK(mf.atoms[0].text == "a \"q\"");
  CHECK(op::toWire(mf) == R"("a \"q\"" "b")");
  CHECK(op::toClassic(mf) == R"([ "a \"q\"" "b" ])");

  const auto sf = op::fromWire("hello world");
  CHECK_FALSE(sf.list);
  CHECK(op::toClassic(sf) == "\"hello world\"");
  CHECK(json(sf) == "\"hello world\"");

  const auto nums = op::fromWire("1, .5 0x1F -2e3 true");
  CHECK(op::toWire(nums) == "1 .5 0x1F -2e3 true");
  CHECK(op::toClassic(nums) == "1 .5 0x1F -2e3 TRUE");
  CHECK(json(nums) == "[1, 0.5, 31, -2e3, true]");

  // Signed inf and nan are text: a bare one in ClassicVRML starts a new field.
  for (const std::string text : {"-inf", "+inf", "-nan", "1 -inf 2", "inf"}) {
    CAPTURE(text);
    CHECK(op::toClassic(op::fromWire(text)) == '"' + text + '"');
    CHECK(op::toWire(op::fromWire(text)) == text);
  }

  const auto empty = op::fromWire("");
  CHECK(op::toClassic(empty) == "\"\"");
  CHECK(op::toWire(op::Value{{}, true}) == "");
  CHECK(op::toClassic(op::Value{{}, true}) == "[ ]");
}

TEST_CASE("author fields on an unknown node survive every encoding") {
  const char *const scene =
      "<X3D profile='Full' version='4.1'><Scene>"
      "<VendorScript DEF='S' mode='fast'>"
      "<field name='gain' type='SFFloat' accessType='initializeOnly' value='2'/>"
      "<field name='done' type='SFBool' accessType='outputOnly'/>"
      "</VendorScript>"
      "</Scene></X3D>";
  auto doc = read(scene);
  const std::string xml = x3d::codec::XmlWriter().writeDocument(doc);
  CHECK(count(xml, "<field name=\"gain\"") == 1);
  CHECK(count(xml, "<field name=\"done\"") == 1);
  for (auto encoding : {x3d::codec::Encoding::ClassicVRML, x3d::codec::Encoding::JSON}) {
    const std::string text = encoding == x3d::codec::Encoding::JSON
                                 ? x3d::codec::JsonWriter().writeDocument(doc)
                                 : x3d::codec::VrmlWriter().writeDocument(doc);
    auto back = x3d::codec::parseDocument(text, encoding);
    CHECK(x3d::codec::XmlWriter().writeDocument(back) == xml);
  }
}
