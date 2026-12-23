// runtime/parse/tests/proto_front_door_test.cpp
//
// front-door PROTO expansion. Asserts that parseDocument/parseFile
// drive expandScene with the default local-file resolver, so:
//   - a local PROTO instance expands end-to-end through the in-memory front door
//   - an EXTERNPROTO instance resolves a sibling file relative to the parsed
//     file's directory (baseUrl derivation in parseFile)
//   - a mutually-referential EXTERN cycle terminates (thread_local file guard)
//     rather than recursing without bound.
//
// The fixtures dir (runtime/parse/tests/data/proto) is passed as X3D_TEST_DATA_DIR so the
// test runs from any working directory.
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DCodecs.hpp"
#include "ClassicVrmlReader.hpp"
#include "JsonReader.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "Validate.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Collision.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <any>
#include <stdexcept>
#include <string>
#include <vector>

static std::string g_dataDir = X3D_TEST_DATA_DIR;

static bool hasRootNamed(const x3d::runtime::X3DDocument &doc,
                         const std::string &typeName) {
  for (const auto &n : doc.getScene().rootNodes)
    if (n && n->nodeTypeName() == typeName)
      return true;
  return false;
}

// Local PROTO expands end-to-end through the in-memory front door.
TEST_CASE("front door local expand test") {
  const char *xml =
      "<X3D version='4.0'><Scene>"
      "<ProtoDeclare name='P'><ProtoBody><Box/></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='P'/></Scene></X3D>";
  auto doc = x3d::codec::parseDocument(xml);
  REQUIRE((hasRootNamed(doc, "Box")));
  REQUIRE((doc.protoWarnings.empty()));
}

TEST_CASE("Full profile: five nested PROTO definitions expand through the front door") {
  std::string declaration =
      "<ProtoDeclare name='Level5'><ProtoBody>"
      "<Transform translation='5 0 0'/></ProtoBody></ProtoDeclare>";
  for (int depth = 4; depth >= 1; --depth) {
    declaration = "<ProtoDeclare name='Level" + std::to_string(depth) + "'><ProtoBody>" +
        declaration + "<Group><ProtoInstance name='Level" + std::to_string(depth + 1) +
        "'/></Group></ProtoBody></ProtoDeclare>";
  }
  const auto doc = x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + declaration +
      "<ProtoInstance name='Level1' DEF='Top'/></Scene></X3D>");
  CHECK(doc.protoWarnings.empty());
  auto node = doc.scene.resolve("Top");
  for (int depth = 1; depth < 5; ++depth) {
    const auto group = std::dynamic_pointer_cast<x3d::nodes::Group>(node);
    REQUIRE(group);
    REQUIRE(group->getChildren().size() == 1);
    node = group->getChildren().front();
  }
  const auto leaf = std::dynamic_pointer_cast<x3d::nodes::Transform>(node);
  REQUIRE(leaf);
  CHECK(leaf->getTranslation().x == 5);
}

TEST_CASE("Full profile: PROTO and EXTERNPROTO retain 30 fields per access type") {
  const char *access[] = {"initializeOnly", "inputOnly", "outputOnly", "inputOutput"};
  std::string local, external;
  for (int category = 0; category < 4; ++category) {
    for (int field = 0; field < 30; ++field) {
      const auto name = "f" + std::to_string(category) + "_" + std::to_string(field);
      const auto declaration = "<field name='" + name + "' type='SFInt32' accessType='" +
                               access[category] + "'";
      external += declaration + "/>";
      local += declaration + (category == 0 || category == 3 ? " value='17'/>" : "/>");
    }
  }
  const auto doc = x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>"
      "<ProtoDeclare name='Wide'><ProtoInterface>" + local +
      "</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
      "<ExternProtoDeclare name='External' url='&quot;external.x3d#Wide&quot;'>" +
      external + "</ExternProtoDeclare><ProtoInstance name='Wide' DEF='Inst'/></Scene></X3D>");
  REQUIRE(doc.scene.protoDeclarations.size() == 1);
  REQUIRE(doc.scene.externProtoDeclarations.size() == 1);
  const auto &interface = doc.scene.protoDeclarations.front()->interface;
  const auto &externalInterface = doc.scene.externProtoDeclarations.front()->interface;
  REQUIRE(interface.size() == 120);
  REQUIRE(externalInterface.size() == 120);
  for (std::size_t i = 0; i < interface.size(); ++i) {
    CHECK(interface[i].name == "f" + std::to_string(i / 30) + "_" + std::to_string(i % 30));
    CHECK(interface[i].name == externalInterface[i].name);
    CHECK((interface[i].access == externalInterface[i].access));
  }
  CHECK(doc.scene.resolve("Inst"));
}

TEST_CASE("Full and Immersive route the thirtieth local and external prototype fields") {
  const char *access[] = {"initializeOnly", "inputOnly", "outputOnly", "inputOutput"};
  std::string interface, external;
  for (int mode = 0; mode < 4; ++mode) {
    for (int index = 1; index <= 30; ++index) {
      const auto field = "<field name='mode" + std::to_string(mode) + "_" + std::to_string(index) +
          "' type='SFVec3f' accessType='" + access[mode] + "'";
      interface += field + (mode == 0 || mode == 3 ? " value='1 2 3'/>" : "/>");
      external += field + "/>";
    }
  }
  const std::string definition = "<ProtoDeclare name='Wide'><ProtoInterface>" + interface +
      R"(</ProtoInterface><ProtoBody><Group>
        <Transform><IS><connect nodeField="translation" protoField="mode0_30"/></IS></Transform>
        <Transform><IS><connect nodeField="translation" protoField="mode1_30"/>
          <connect nodeField="translation" protoField="mode2_30"/></IS></Transform>
        <Transform><IS><connect nodeField="translation" protoField="mode3_30"/></IS></Transform>
      </Group></ProtoBody></ProtoDeclare>)";
  for (const std::string profile : {"Full", "Immersive"}) {
    const auto document = [&](const std::string &body) {
      return "<X3D profile='" + profile + "' version='4.0'><Scene>" + body + "</Scene></X3D>";
    };
    const auto library = x3d::codec::parseDocument(document(definition));
    const auto resolver = [&](const auto &, const auto &) { return library.scene.findProto("Wide"); };
    for (bool useExternal : {false, true}) {
      CAPTURE(profile);
      CAPTURE(useExternal);
      const std::string declarations = useExternal
          ? "<ExternProtoDeclare name='Wide' url='&quot;library.x3d#Wide&quot;'>" +
              external + "</ExternProtoDeclare>"
          : definition;
      auto doc = x3d::codec::parseDocument(document(declarations + R"(
        <ProtoInstance name="Wide" DEF="Instance"/>
        <Transform DEF="FirstDriver"/><Transform DEF="SecondDriver"/>
        <Transform DEF="Output"/><Transform DEF="State"/>
        <ROUTE fromNode="FirstDriver" fromField="translation_changed" toNode="Instance" toField="mode1_30"/>
        <ROUTE fromNode="SecondDriver" fromField="translation_changed" toNode="Instance" toField="set_mode3_30"/>
        <ROUTE fromNode="Instance" fromField="mode2_30" toNode="Output" toField="set_translation"/>
        <ROUTE fromNode="Instance" fromField="mode3_30_changed" toNode="State" toField="set_translation"/>
      )"), x3d::codec::Encoding::XML, {}, resolver);
      REQUIRE(doc.protoWarnings.empty());
      const auto instance = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("Instance"));
      REQUIRE(instance);
      REQUIRE(instance->getChildren().size() == 3);
      const auto initialized = std::dynamic_pointer_cast<x3d::nodes::Transform>(instance->getChildren()[0]);
      REQUIRE(initialized);
      CHECK(initialized->getTranslation() == x3d::core::SFVec3f{1, 2, 3});
      x3d::runtime::X3DExecutionContext context;
      context.buildSceneGraph(doc.scene);
      context.buildFrom(doc.scene);
      const x3d::core::SFVec3f input{4, 5, 6}, state{7, 8, 9};
      context.postEvent(doc.scene.resolve("FirstDriver").get(), "translation", std::any(input));
      context.postEvent(doc.scene.resolve("SecondDriver").get(), "translation", std::any(state));
      context.tick(1.0);
      const auto output = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.resolve("Output"));
      const auto readback = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.resolve("State"));
      REQUIRE(output);
      REQUIRE(readback);
      CHECK(output->getTranslation() == input);
      CHECK(readback->getTranslation() == state);
    }
  }
}

// A PROTO has one DEF table for its interface and body, isolated from the
// enclosing scene and from a nested PROTO. Expansion preserves aliases within
// each instance but gives separate instances independent copies.
TEST_CASE("declaration def scope test") {
  const struct {
    x3d::codec::Encoding encoding;
    const char *text;
  } cases[] = {
      {x3d::codec::Encoding::XML,
       "<X3D version='4.0'><Scene><Group DEF='Outside'/>"
       "<ProtoDeclare name='Leaf'><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
       "<ProtoDeclare name='P'><ProtoInterface>"
       "<field name='first' type='MFNode' accessType='initializeOnly'>"
       "<Group DEF='Shared'/><Group USE='Shared'/></field>"
       "<field name='second' type='SFNode' accessType='initializeOnly'>"
       "<Group USE='Shared'/></field>"
       "<field name='outside' type='SFNode' accessType='initializeOnly'>"
       "<Group USE='Outside'/></field></ProtoInterface>"
       "<ProtoBody><Group><Group USE='Shared'/><Group USE='Shared'/>"
       "</Group><ProtoDeclare name='Inner'><ProtoBody>"
       "<Group USE='Shared'/></ProtoBody></ProtoDeclare>"
       "<ProtoInstance name='Leaf'/><ProtoInstance name='Inner'/>"
       "</ProtoBody></ProtoDeclare>"
       "<Group USE='Shared'/><ProtoInstance name='P'/>"
       "<ProtoInstance name='P'/></Scene></X3D>"},
      {x3d::codec::Encoding::JSON,
       R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"Group":{"@DEF":"Outside"}},{"ProtoDeclare":{"@name":"Leaf","ProtoBody":{"-children":[{"Group":{}}]}}},{"ProtoDeclare":{"@name":"P","ProtoInterface":{"field":[{"@name":"first","@type":"MFNode","@accessType":"initializeOnly","-children":[{"Group":{"@DEF":"Shared"}},{"Group":{"@USE":"Shared"}}]},{"@name":"second","@type":"SFNode","@accessType":"initializeOnly","-children":[{"Group":{"@USE":"Shared"}}]},{"@name":"outside","@type":"SFNode","@accessType":"initializeOnly","-children":[{"Group":{"@USE":"Outside"}}]}]},"ProtoBody":{"-children":[{"Group":{"-children":[{"Group":{"@USE":"Shared"}},{"Group":{"@USE":"Shared"}}]}},{"ProtoDeclare":{"@name":"Inner","ProtoBody":{"-children":[{"Group":{"@USE":"Shared"}}]}}},{"ProtoInstance":{"@name":"Leaf"}},{"ProtoInstance":{"@name":"Inner"}}]}}},{"Group":{"@USE":"Shared"}},{"ProtoInstance":{"@name":"P"}},{"ProtoInstance":{"@name":"P"}}]}}})"},
      {x3d::codec::Encoding::ClassicVRML,
       "#X3D V4.0 utf8\nDEF Outside Group { }\n"
       "PROTO Leaf [ ] { Group { } }\n"
       "PROTO P [ field MFNode first [ DEF Shared Group { } USE Shared ] "
       "field SFNode second USE Shared field SFNode outside USE Outside ] "
       "{ Group { children [ USE Shared USE Shared ] } "
       "PROTO Inner [ ] { USE Shared } Leaf { } Inner { } }\n"
       "USE Shared\nP { }\nP { }\n"},
  };
  for (const auto &c : cases) {
    auto doc = x3d::codec::parseDocument(c.text, c.encoding);
    REQUIRE((doc.scene.protoDeclarations.size() == 2));
    auto p = doc.scene.protoDeclarations[1];
    REQUIRE((p->interface.size() == 3));
    REQUIRE((p->interface[0].nodeDefault.size() == 2));
    auto shared = p->interface[0].nodeDefault[0];
    REQUIRE((shared == p->interface[0].nodeDefault[1]));
    REQUIRE((p->interface[1].nodeDefault.size() == 1));
    REQUIRE((shared == p->interface[1].nodeDefault[0]));
    REQUIRE((p->interface[2].nodeDefault.empty()));
    REQUIRE((p->body.nodes.size() == 1));
    auto body = std::dynamic_pointer_cast<x3d::nodes::Group>(p->body.nodes[0]);
    REQUIRE((body && body->getChildren().size() == 2));
    REQUIRE((body->getChildren()[0] == shared));
    REQUIRE((body->getChildren()[1] == shared));
    REQUIRE((p->body.nestedInstances.size() == 2));
    REQUIRE((p->body.nestedInstances[0].declaration == doc.scene.protoDeclarations[0]));
    REQUIRE((p->body.nestedInstances[1].declaration));
    REQUIRE((p->body.nestedInstances[1].declaration->body.nodes.empty()));
    REQUIRE((doc.scene.defs.count("Shared") == 0));
    REQUIRE((doc.scene.rootNodes.size() == 3)); // Outside and two instances
    auto a = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[1]);
    auto b = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[2]);
    REQUIRE((a && b && a != b));
    REQUIRE((a->getChildren().size() >= 2 && b->getChildren().size() >= 2));
    REQUIRE((a->getChildren()[0] == a->getChildren()[1]));
    REQUIRE((b->getChildren()[0] == b->getChildren()[1]));
    REQUIRE((a->getChildren()[0] != b->getChildren()[0]));
  }
}

TEST_CASE("nested declaration shadowing test") {
  const struct {
    x3d::codec::Encoding encoding;
    const char *text;
  } cases[] = {
      {x3d::codec::Encoding::XML,
       "<X3D version='4.0'><Scene>"
       "<ProtoDeclare name='Choice'><ProtoBody><Box/></ProtoBody></ProtoDeclare>"
       "<ExternProtoDeclare name='External' url='&quot;missing.x3d&quot;'/>"
       "<ProtoDeclare name='WrapProto'><ProtoBody><Group/>"
       "<ProtoDeclare name='Choice'><ProtoBody><Sphere/></ProtoBody></ProtoDeclare>"
       "<ProtoInstance name='Choice'/></ProtoBody></ProtoDeclare>"
       "<ProtoDeclare name='WrapExtern'><ProtoBody><Group/>"
       "<ExternProtoDeclare name='Choice' url='&quot;missing.x3d&quot;'/>"
       "<ProtoInstance name='Choice'/></ProtoBody></ProtoDeclare>"
       "<ProtoDeclare name='WrapCross'><ProtoBody><Group/>"
       "<ProtoDeclare name='External'><ProtoBody><Cone/></ProtoBody></ProtoDeclare>"
       "<ProtoInstance name='External'/></ProtoBody></ProtoDeclare>"
       "</Scene></X3D>"},
      {x3d::codec::Encoding::JSON,
       R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"ProtoDeclare":{"@name":"Choice","ProtoBody":{"-children":[{"Box":{}}]}}},{"ExternProtoDeclare":{"@name":"External","@url":["missing.x3d"]}},{"ProtoDeclare":{"@name":"WrapProto","ProtoBody":{"-children":[{"Group":{}},{"ProtoDeclare":{"@name":"Choice","ProtoBody":{"-children":[{"Sphere":{}}]}}},{"ProtoInstance":{"@name":"Choice"}}]}}},{"ProtoDeclare":{"@name":"WrapExtern","ProtoBody":{"-children":[{"Group":{}},{"ExternProtoDeclare":{"@name":"Choice","@url":["missing.x3d"]}},{"ProtoInstance":{"@name":"Choice"}}]}}},{"ProtoDeclare":{"@name":"WrapCross","ProtoBody":{"-children":[{"Group":{}},{"ProtoDeclare":{"@name":"External","ProtoBody":{"-children":[{"Cone":{}}]}}},{"ProtoInstance":{"@name":"External"}}]}}}]}}})"},
      {x3d::codec::Encoding::ClassicVRML,
       "#X3D V4.0 utf8\nPROTO Choice [ ] { Box { } }\n"
       "EXTERNPROTO External [ ] [ \"missing.x3d\" ]\n"
       "PROTO WrapProto [ ] { Group { } "
       "PROTO Choice [ ] { Sphere { } } Choice { } }\n"
       "PROTO WrapExtern [ ] { Group { } "
       "EXTERNPROTO Choice [ ] [ \"missing.x3d\" ] Choice { } }\n"
       "PROTO WrapCross [ ] { Group { } "
       "PROTO External [ ] { Cone { } } External { } }\n"},
  };
  for (const auto &c : cases) {
    auto doc = x3d::codec::parseDocument(c.text, c.encoding);
    REQUIRE((doc.scene.protoDeclarations.size() == 4));
    auto outer = doc.scene.protoDeclarations[0];
    auto local = doc.scene.protoDeclarations[1]->body.nestedInstances;
    REQUIRE((local.size() == 1 && local[0].declaration));
    REQUIRE((local[0].declaration != outer));
    REQUIRE((local[0].declaration->body.nodes.size() == 1));
    REQUIRE((local[0].declaration->body.nodes[0]->nodeTypeName() == "Sphere"));
    auto external = doc.scene.protoDeclarations[2]->body.nestedInstances;
    REQUIRE((external.size() == 1 && external[0].externDeclaration));
    REQUIRE((!external[0].declaration));
    REQUIRE((external[0].externDeclaration->name == "Choice"));
    auto cross = doc.scene.protoDeclarations[3]->body.nestedInstances;
    REQUIRE((cross.size() == 1 && cross[0].declaration));
    REQUIRE((cross[0].declaration->body.nodes.size() == 1));
    REQUIRE((cross[0].declaration->body.nodes[0]->nodeTypeName() == "Cone"));
    REQUIRE((doc.scene.findProto("Choice") == outer));
  }
}

TEST_CASE("front door PROTO and EXTERNPROTO names share a lexical scope") {
  const struct {
    x3d::codec::Encoding encoding;
    const char *source;
  } cases[] = {
      {x3d::codec::Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='First'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
        <ProtoDeclare name='First'><ProtoBody><Transform/></ProtoBody></ProtoDeclare>
        <ProtoDeclare name='Second'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
        <ExternProtoDeclare name='Second' url='"library.x3d"'/>
        <ExternProtoDeclare name='Third' url='"library.x3d"'/>
        <ProtoDeclare name='Third'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
        <ExternProtoDeclare name='Fourth' url='"library.x3d"'/>
        <ExternProtoDeclare name='Fourth' url='"other.x3d"'/>
        <ProtoDeclare name='Nested'><ProtoBody><Group>
          <ProtoDeclare name='First'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
          <ProtoInstance name='First'/>
          <ExternProtoDeclare name='First' url='"library.x3d"'/>
        </Group></ProtoBody></ProtoDeclare>
        <ProtoInstance name='First' DEF='Global'/>
      </Scene></X3D>)"},
      {x3d::codec::Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"ProtoDeclare":{"@name":"First","ProtoBody":{"-children":[{"Group":{}}]}}},
        {"ProtoDeclare":{"@name":"First","ProtoBody":{"-children":[{"Transform":{}}]}}},
        {"ProtoDeclare":{"@name":"Second","ProtoBody":{"-children":[{"Group":{}}]}}},
        {"ExternProtoDeclare":{"@name":"Second","@url":["library.x3d"]}},
        {"ExternProtoDeclare":{"@name":"Third","@url":["library.x3d"]}},
        {"ProtoDeclare":{"@name":"Third","ProtoBody":{"-children":[{"Group":{}}]}}},
        {"ExternProtoDeclare":{"@name":"Fourth","@url":["library.x3d"]}},
        {"ExternProtoDeclare":{"@name":"Fourth","@url":["other.x3d"]}},
        {"ProtoDeclare":{"@name":"Nested","ProtoBody":{"-children":[{"Group":{"-children":[
          {"ProtoDeclare":{"@name":"First","ProtoBody":{"-children":[{"Group":{}}]}}},
          {"ProtoInstance":{"@name":"First"}},
          {"ExternProtoDeclare":{"@name":"First","@url":["library.x3d"]}}
        ]}}]}}},
        {"ProtoInstance":{"@name":"First","@DEF":"Global"}}
      ]}}})"},
      {x3d::codec::Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Full
        PROTO First [] { Group {} }
        PROTO First [] { Transform {} }
        PROTO Second [] { Group {} }
        EXTERNPROTO Second [] ["library.x3d"]
        EXTERNPROTO Third [] ["library.x3d"]
        PROTO Third [] { Group {} }
        EXTERNPROTO Fourth [] ["library.x3d"]
        EXTERNPROTO Fourth [] ["other.x3d"]
        PROTO Nested [] { Group { children [
          PROTO First [] { Group {} }
          First {}
          EXTERNPROTO First [] ["library.x3d"]
        ] } }
        DEF Global First {}
      )"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    const auto global = doc.scene.resolve("Global");
    REQUIRE(global);
    CHECK(global->nodeTypeName() == "Transform");
    const auto nested = doc.scene.findProto("Nested");
    REQUIRE(nested);
    REQUIRE(nested->body.nestedInstances.size() == 1);
    const auto earlier = nested->body.nestedInstances.front().declaration;
    REQUIRE(earlier);
    CHECK(earlier != doc.scene.findProto("First"));
    const auto report = x3d::runtime::validate(doc);
    CHECK(std::ranges::count_if(report.diagnostics, [](const auto &diagnostic) {
      return diagnostic.category == x3d::runtime::DiagnosticCategory::Proto &&
             diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error &&
             diagnostic.message.find("duplicate prototype declaration") != std::string::npos;
    }) == 5);
    auto reader = x3d::codec::makeReader(entry.encoding);
    REQUIRE(reader);
    CHECK(reader->readDocument(entry.source).protoWarnings.size() == 5);
    CHECK(reader->readDocument(entry.source).protoWarnings.size() == 5);
  }
}

TEST_CASE("front door rejects duplicate DEFs while keeping USE and prototype scopes distinct") {
  const struct {
    x3d::codec::Encoding encoding;
    const char *source;
  } cases[] = {
      {x3d::codec::Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='Leaf'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
        <ProtoDeclare name='Wrapper'><ProtoBody><Group>
          <Transform DEF='Twin'/><Transform USE='Twin'/>
          <Group DEF='Clash'/><ProtoInstance name='Leaf' DEF='Clash'/>
        </Group></ProtoBody></ProtoDeclare>
        <Group DEF='World'>
          <Transform DEF='Twin'/><Transform USE='Twin'/>
          <Transform DEF='Twin' translation='1 0 0'/><Transform USE='Twin'/>
        </Group>
        <ProtoInstance name='Wrapper' DEF='Nested'/>
      </Scene></X3D>)"},
      {x3d::codec::Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"ProtoDeclare":{"@name":"Leaf","ProtoBody":{"-children":[{"Group":{}}]}}},
        {"ProtoDeclare":{"@name":"Wrapper","ProtoBody":{"-children":[{"Group":{"-children":[
          {"Transform":{"@DEF":"Twin"}},{"Transform":{"@USE":"Twin"}},
          {"Group":{"@DEF":"Clash"}},{"ProtoInstance":{"@name":"Leaf","@DEF":"Clash"}}
        ]}}]}}},
        {"Group":{"@DEF":"World","-children":[
          {"Transform":{"@DEF":"Twin"}},{"Transform":{"@USE":"Twin"}},
          {"Transform":{"@DEF":"Twin","@translation":[1,0,0]}},{"Transform":{"@USE":"Twin"}}
        ]}},
        {"ProtoInstance":{"@name":"Wrapper","@DEF":"Nested"}}
      ]}}})"},
      {x3d::codec::Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Full
        PROTO Leaf [] { Group {} }
        PROTO Wrapper [] { Group { children [
          DEF Twin Transform {} USE Twin
          DEF Clash Group {} DEF Clash Leaf {}
        ] } }
        DEF World Group { children [
          DEF Twin Transform {} USE Twin
          DEF Twin Transform { translation 1 0 0 } USE Twin
        ] }
        DEF Nested Wrapper {}
      )"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    const auto world = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("World"));
    const auto nested = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("Nested"));
    REQUIRE(world);
    REQUIRE(nested);
    const auto &children = world->getChildren();
    REQUIRE(children.size() == 4);
    REQUIRE(nested->getChildren().size() == 4);
    CHECK(children[0] == children[1]);
    CHECK(children[2] == children[3]);
    CHECK(children[0] != children[2]);
    CHECK(nested->getChildren()[0] == nested->getChildren()[1]);
    CHECK(nested->getChildren()[0] != children[0]);
    CHECK(doc.scene.resolve("Twin") == children[2]);
    const auto report = x3d::runtime::validate(doc);
    for (const auto *def : {"Twin", "Clash"})
      CHECK(std::ranges::count_if(report.diagnostics, [&](const auto &diagnostic) {
        return diagnostic.category == x3d::runtime::DiagnosticCategory::DefName &&
               diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error &&
               diagnostic.resource && diagnostic.resource->nodeDEF == def &&
               diagnostic.message.find(std::string("duplicate DEF '") + def + "'") != std::string::npos;
      }) == 1);
    auto reader = x3d::codec::makeReader(entry.encoding);
    REQUIRE(reader);
    for (int read = 0; read < 2; ++read)
      CHECK(reader->readDocument(entry.source).readerWarnings.size() == 2);
  }
}

TEST_CASE("front door reports forward ROUTE endpoints in each authored scope") {
  using x3d::codec::Encoding;
  const struct {
    Encoding encoding;
    const char *source;
  } cases[] = {
      {Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <Transform DEF='Inner'/>
        <ROUTE fromNode='Source' fromField='translation_changed' toNode='Sink' toField='set_translation'/>
        <Transform DEF='Source'/><Transform DEF='Sink'/>
        <Inline DEF='Child' load='false'/>
        <ROUTE fromNode='Remote' fromField='translation_changed' toNode='Sink' toField='set_translation'/>
        <IMPORT inlineDEF='Child' importedDEF='Exported' AS='Remote'/>
        <ROUTE fromNode='Remote' fromField='translation_changed' toNode='Sink' toField='set_translation'/>
        <Script DEF='Owner'>
          <ROUTE fromNode='DefaultNode' fromField='translation_changed' toNode='Sink' toField='set_translation'/>
          <field accessType='initializeOnly' type='SFNode' name='embedded'>
            <Transform DEF='DefaultNode'/>
          </field>
        </Script>
        <ProtoDeclare name='Local'><ProtoBody><Group>
          <Transform DEF='Target'/>
          <ROUTE fromNode='Inner' fromField='translation_changed' toNode='Target' toField='set_translation'/>
          <Transform DEF='Inner'/>
        </Group></ProtoBody></ProtoDeclare>
      </Scene></X3D>)"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"Transform":{"@DEF":"Inner"}},
        {"ROUTE":{"@fromNode":"Source","@fromField":"translation_changed","@toNode":"Sink","@toField":"set_translation"}},
        {"Transform":{"@DEF":"Source"}},{"Transform":{"@DEF":"Sink"}},
        {"Inline":{"@DEF":"Child","@load":false}},
        {"ROUTE":{"@fromNode":"Remote","@fromField":"translation_changed","@toNode":"Sink","@toField":"set_translation"}},
        {"IMPORT":{"@inlineDEF":"Child","@importedDEF":"Exported","@AS":"Remote"}},
        {"ROUTE":{"@fromNode":"Remote","@fromField":"translation_changed","@toNode":"Sink","@toField":"set_translation"}},
        {"Script":{"@DEF":"Owner","-children":[
          {"ROUTE":{"@fromNode":"DefaultNode","@fromField":"translation_changed","@toNode":"Sink","@toField":"set_translation"}}
        ],"field":[{"@accessType":"initializeOnly","@type":"SFNode","@name":"embedded",
                     "-children":[{"Transform":{"@DEF":"DefaultNode"}}]}]}},
        {"ProtoDeclare":{"@name":"Local","ProtoBody":{"-children":[{"Group":{"-children":[
          {"Transform":{"@DEF":"Target"}},
          {"ROUTE":{"@fromNode":"Inner","@fromField":"translation_changed","@toNode":"Target","@toField":"set_translation"}},
          {"Transform":{"@DEF":"Inner"}}
        ]}}]}}}
      ]}}})"},
      {Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Full
        DEF Inner Transform {}
        ROUTE Source . translation_changed TO Sink. set_translation
        DEF Source Transform {} DEF Sink Transform {}
        DEF Child Inline { load FALSE }
        ROUTE Remote .translation_changed TO Sink.set_translation
        IMPORT Child.Exported AS Remote
        ROUTE Remote.translation_changed TO Sink.set_translation
        DEF Owner Script {
          ROUTE DefaultNode.translation_changed TO Sink.set_translation
          initializeOnly SFNode embedded DEF DefaultNode Transform {}
        }
        PROTO Local [] { Group { children [
          DEF Target Transform {}
          ROUTE Inner.translation_changed TO Target.set_translation
          DEF Inner Transform {}
        ] } }
      )"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    CHECK(doc.scene.routes.size() == 4);
    const auto report = x3d::runtime::validate(doc);
    const auto isOrderError = [](const auto &d) {
      return d.category == x3d::runtime::DiagnosticCategory::Route &&
             d.severity == x3d::runtime::DiagnosticSeverity::Error &&
             d.resource && d.resource->nodeType == "ROUTE";
    };
    CHECK(std::ranges::count_if(report.diagnostics, isOrderError) == 5);
    for (const auto *name : {"Source", "Sink", "Remote", "DefaultNode", "Inner"})
      CHECK(std::ranges::count_if(report.diagnostics, [&](const auto &d) {
        return isOrderError(d) && d.resource->nodeDEF == name;
      }) == 1);
  }
}

TEST_CASE("JSON grouped ROUTEs follow child nodes and grouped imports") {
  const auto doc = x3d::codec::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{
    "ROUTE":{"@fromNode":"Remote","@fromField":"translation_changed","@toNode":"Sink","@toField":"set_translation"},
    "IMPORT":{"@inlineDEF":"Child","@importedDEF":"Exported","@AS":"Remote"},
    "-children":[{"Inline":{"@DEF":"Child","@load":false}},{"Transform":{"@DEF":"Sink"}}]
  }}})", x3d::codec::Encoding::JSON);
  REQUIRE(doc.scene.routes.size() == 1);
  REQUIRE(doc.scene.imports.size() == 1);
  CHECK(std::ranges::none_of(doc.readerWarnings, [](const auto &warning) {
    return warning.resource.isAuthoredRouteOrderError();
  }));
}

TEST_CASE("ISO 19775-1 IS references are validated in unused declarations across encodings") {
  using x3d::codec::Encoding;
  const struct {
    Encoding encoding;
    const char *source;
  } cases[] = {
      {Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='Leaf'><ProtoInterface>
          <field name='move' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>
        </ProtoInterface><ProtoBody><Transform><IS><connect nodeField='translation' protoField='move'/></IS>
        </Transform></ProtoBody></ProtoDeclare>
        <ProtoDeclare name='Outer'><ProtoInterface>
          <field name='tint' type='SFColor' accessType='inputOutput' value='0 0 0'/>
          <field name='start' type='SFTime' accessType='inputOnly'/>
        </ProtoInterface><ProtoBody><Group>
          <Transform DEF='Missing'><IS><connect nodeField='translation' protoField='absent'/></IS></Transform>
          <Transform DEF='Wrong'><IS><connect nodeField='translation' protoField='tint'/></IS></Transform>
          <TimeSensor><IS><connect nodeField='set_startTime' protoField='start'/></IS></TimeSensor>
          <ProtoInstance name='Leaf'><IS><connect nodeField='move' protoField='tint'/></IS></ProtoInstance>
        </Group></ProtoBody></ProtoDeclare>
      </Scene></X3D>)"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"ProtoDeclare":{"@name":"Leaf","ProtoInterface":{"field":[
          {"@name":"move","@type":"SFVec3f","@accessType":"inputOutput","@value":[0,0,0]}
        ]},"ProtoBody":{"-children":[{"Transform":{"IS":{"connect":[{"@nodeField":"translation","@protoField":"move"}]}}}]}}},
        {"ProtoDeclare":{"@name":"Outer","ProtoInterface":{"field":[
          {"@name":"tint","@type":"SFColor","@accessType":"inputOutput","@value":[0,0,0]},
          {"@name":"start","@type":"SFTime","@accessType":"inputOnly"}
        ]},"ProtoBody":{"-children":[{"Group":{"-children":[
          {"Transform":{"@DEF":"Missing","IS":{"connect":[{"@nodeField":"translation","@protoField":"absent"}]}}},
          {"Transform":{"@DEF":"Wrong","IS":{"connect":[{"@nodeField":"translation","@protoField":"tint"}]}}},
          {"TimeSensor":{"IS":{"connect":[{"@nodeField":"set_startTime","@protoField":"start"}]}}},
          {"ProtoInstance":{"@name":"Leaf","IS":{"connect":[{"@nodeField":"move","@protoField":"tint"}]}}}
        ]}}]}}}
      ]}}})"},
      {Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Full
        PROTO Leaf [inputOutput SFVec3f move 0 0 0] { Transform { translation IS move } }
        PROTO Outer [inputOutput SFColor tint 0 0 0 inputOnly SFTime start] {
          Group { children [
            DEF Missing Transform { translation IS absent }
            DEF Wrong Transform { translation IS tint }
            TimeSensor { set_startTime IS start }
            Leaf { move IS tint }
          ] }
        }
      )"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    REQUIRE(doc.scene.findProto("Outer"));
    CHECK(doc.scene.expandedSources.empty());
    const auto report = x3d::runtime::validate(doc);
    REQUIRE(std::ranges::count_if(report.diagnostics, [](const auto &diagnostic) {
      return diagnostic.category == x3d::runtime::DiagnosticCategory::Proto &&
             diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error;
    }) == 3);
    for (const char *binding : {"translation IS absent", "translation IS tint", "move IS tint"})
      CHECK(std::ranges::count_if(report.diagnostics, [&](const auto &diagnostic) {
        return diagnostic.category == x3d::runtime::DiagnosticCategory::Proto &&
               diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error &&
               diagnostic.message.find(binding) != std::string::npos;
      }) == 1);
  }
}

TEST_CASE("IS accepts MFString for a body field stored as an enum list") {
  const auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Panel'><ProtoInterface>
      <field name='alignment' type='MFString' accessType='inputOutput' value='"LEFT" "TOP"'/>
    </ProtoInterface><ProtoBody><LayoutGroup>
      <Layout><IS><connect nodeField='align' protoField='alignment'/></IS></Layout>
    </LayoutGroup></ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='PanelInstance' name='Panel'/>
  </Scene></X3D>)");
  const auto panel = doc.scene.resolve("PanelInstance");
  REQUIRE(panel);
  const auto *layoutField = x3d::runtime::findField(*panel, "layout");
  REQUIRE(layoutField);
  const auto layout = std::any_cast<x3d::core::SFNode>(layoutField->get(*panel));
  REQUIRE(layout);
  const auto *align = x3d::runtime::findField(*layout, "align");
  REQUIRE(align);
  CHECK(align->getEnumString(*layout) == "LEFT TOP");
  CHECK(doc.protoWarnings.empty());
  const auto report = x3d::runtime::validate(doc);
  CHECK(std::ranges::none_of(report.diagnostics, [](const auto &diagnostic) {
    return diagnostic.category == x3d::runtime::DiagnosticCategory::Proto &&
           diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error;
  }));
}

TEST_CASE("prototype interface names are checked in XML JSON and Classic") {
  using x3d::codec::Encoding;
  const struct {
    Encoding encoding;
    const char *source;
    const char *invalid;
  } cases[] = {
      {Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='Outer'><ProtoInterface>
          <field accessType='initializeOnly' type='SFInt32' name='résultat' value='3'/>
        </ProtoInterface><ProtoBody><Group/>
          <ProtoDeclare name='Inner'><ProtoInterface>
            <field accessType='inputOutput' type='SFInt32' name='résultat' value='4'/>
            <field accessType='outputOnly' type='SFInt32' name='résultat_changed'/>
            <field accessType='inputOnly' type='SFInt32' name='bad name'/>
          </ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>
        </ProtoBody></ProtoDeclare>
        <ExternProtoDeclare name='External' url='"missing.x3d"'>
          <field accessType='inputOnly' type='SFInt32' name='bad name'/>
          <field accessType='inputOnly' type='SFInt32' name='duplicate'/>
          <field accessType='outputOnly' type='SFInt32' name='duplicate'/>
        </ExternProtoDeclare>
      </Scene></X3D>)", "bad name"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"ProtoDeclare":{"@name":"Outer","ProtoInterface":{"field":[
          {"@accessType":"initializeOnly","@type":"SFInt32","@name":"résultat","@value":3}
        ]},"ProtoBody":{"-children":[{"Group":{}},{"ProtoDeclare":{"@name":"Inner","ProtoInterface":{"field":[
          {"@accessType":"inputOutput","@type":"SFInt32","@name":"résultat","@value":4},
          {"@accessType":"outputOnly","@type":"SFInt32","@name":"résultat_changed"},
          {"@accessType":"inputOnly","@type":"SFInt32","@name":"bad name"}
        ]},"ProtoBody":{"-children":[{"Group":{}}]}}}]}}},
        {"ExternProtoDeclare":{"@name":"External","@url":["missing.x3d"],"field":[
          {"@accessType":"inputOnly","@type":"SFInt32","@name":"bad name"},
          {"@accessType":"inputOnly","@type":"SFInt32","@name":"duplicate"},
          {"@accessType":"outputOnly","@type":"SFInt32","@name":"duplicate"}
        ]}}
      ]}}})", "bad name"},
      {Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Full
        PROTO Outer [initializeOnly SFInt32 résultat 3] {
          Group {}
          PROTO Inner [
            inputOutput SFInt32 résultat 4
            outputOnly SFInt32 résultat_changed
            inputOnly SFInt32 "quotedName"
            inputOnly SFInt32 ROUTE
          ] { Group {} }
        }
        EXTERNPROTO External [
          inputOnly SFInt32 "quotedName"
          inputOnly SFInt32 duplicate
          outputOnly SFInt32 duplicate
        ] "missing.x3d"
      )", "quotedName"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    REQUIRE(doc.scene.findProto("Outer"));
    CHECK(doc.scene.findProto("Outer")->interface.front().name == "résultat");
    REQUIRE(doc.scene.externProtoDeclarations.size() == 1);
    CHECK(doc.scene.externProtoDeclarations.front()->interface.size() == 3);
    const auto report = x3d::runtime::validate(doc);
    const auto matches = [&](std::string_view declaration, std::string_view name) {
      return std::ranges::count_if(report.diagnostics, [&](const auto &d) {
        return d.category == x3d::runtime::DiagnosticCategory::Proto &&
               d.severity == x3d::runtime::DiagnosticSeverity::Error &&
               d.resource && d.resource->nodeDEF == declaration &&
               d.message.find("'" + std::string(name) + "'") != std::string::npos;
      });
    };
    CHECK(matches("Inner", entry.invalid) == 1);
    CHECK(matches("Inner", "résultat_changed") == 1);
    CHECK(matches("External", entry.invalid) == 1);
    CHECK(matches("External", "duplicate") == 1);
    CHECK(matches("Outer", "résultat") == 0);
    if (entry.encoding == Encoding::ClassicVRML)
      CHECK(matches("Inner", "ROUTE") == 1);
  }
}

TEST_CASE("Classic prototype field keywords follow the declared edition") {
  const std::string body = " utf8\nPROFILE Full\nPROTO P [inputOnly SFFloat component] { Group {} }";
  for (const char *version : {"3.3", "4.0"}) {
    const auto doc = x3d::codec::parseDocument(std::string("#X3D V") + version + body,
                                               x3d::codec::Encoding::ClassicVRML);
    CHECK(std::ranges::any_of(doc.readerWarnings, [](const auto &warning) {
      return warning.resource.isAuthoredProtoFieldNameError();
    }) == (std::string_view(version) == "4.0"));
  }
}

TEST_CASE("front door diagnoses Script interface names before merging declarations") {
  using x3d::codec::Encoding;
  const struct {
    Encoding encoding;
    const char *source;
  } cases[] = {
      {Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <Script DEF='Main'>
          <field accessType='inputOutput' type='SFFloat' name='value' value='3'/>
          <field accessType='inputOnly' type='SFInt32' name='value'/>
          <field accessType='outputOnly' type='SFFloat' name='value_changed'/>
          <field accessType='inputOnly' type='SFString' name='url'/>
          <field accessType='inputOnly' type='SFFloat' name='set_metadata'/>
          <field accessType='inputOnly' type='SFFloat' name='bad name'/>
          <field accessType='outputOnly' type='SFFloat' name='résultat'/>
        </Script>
        <Script DEF='Other'><field accessType='inputOnly' type='SFFloat' name='value'/></Script>
      </Scene></X3D>)"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"Script":{"@DEF":"Main","field":[
          {"@accessType":"inputOutput","@type":"SFFloat","@name":"value","@value":3},
          {"@accessType":"inputOnly","@type":"SFInt32","@name":"value"},
          {"@accessType":"outputOnly","@type":"SFFloat","@name":"value_changed"},
          {"@accessType":"inputOnly","@type":"SFString","@name":"url"},
          {"@accessType":"inputOnly","@type":"SFFloat","@name":"set_metadata"},
          {"@accessType":"inputOnly","@type":"SFFloat","@name":"bad name"},
          {"@accessType":"outputOnly","@type":"SFFloat","@name":"résultat"}
        ]}},
        {"Script":{"@DEF":"Other","field":[{"@accessType":"inputOnly","@type":"SFFloat","@name":"value"}]}}
      ]}}})"},
      {Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Full
        DEF Main Script {
          inputOutput SFFloat value 3
          inputOnly SFInt32 value
          outputOnly SFFloat value_changed
          inputOnly SFString url
          inputOnly SFFloat set_metadata
          inputOnly SFFloat "bad name"
          inputOnly SFFloat ROUTE
          outputOnly SFFloat résultat
        }
        DEF Other Script { inputOnly SFFloat value }
      )"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    const auto main = doc.scene.resolve("Main");
    const auto other = doc.scene.resolve("Other");
    REQUIRE(main);
    REQUIRE(other);
    const auto fields = doc.scene.authorFields->authorFields(*main);
    REQUIRE(fields.size() == 2);
    CHECK(fields[0].x3dName == "value");
    CHECK(fields[0].access == x3d::core::AccessType::InputOutput);
    CHECK(std::any_cast<float>(fields[0].get(*main)) == 3.0f);
    CHECK(fields[1].x3dName == "résultat");
    REQUIRE(doc.scene.authorFields->authorFields(*other).size() == 1);

    const auto report = x3d::runtime::validate(doc);
    const auto countNameErrors = [&](const char *name) {
      return std::ranges::count_if(report.diagnostics, [&](const auto &diagnostic) {
        return diagnostic.category == x3d::runtime::DiagnosticCategory::Syntax &&
               diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error &&
               diagnostic.resource && diagnostic.resource->nodeDEF == "Main" &&
               diagnostic.message.find(name) != std::string::npos;
      });
    };
    for (const char *name : {"'value'", "'value_changed'", "'url'", "'set_metadata'", "'bad name'"})
      CHECK(countNameErrors(name) == 1);
    if (entry.encoding == Encoding::ClassicVRML)
      CHECK(countNameErrors("'ROUTE'") == 1);
  }
}

TEST_CASE("older Script fields can use names introduced by X3D 4.0") {
  using x3d::codec::Encoding;
  const struct {
    Encoding encoding;
    const char *source;
  } cases[] = {
      {Encoding::XML, R"(<X3D profile='Full' version='3.2'><Scene>
        <Script DEF='Main'><field accessType='initializeOnly' type='SFString'
          name='description' value='authored'/></Script>
      </Scene></X3D>)"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"3.2","Scene":{"-children":[
        {"Script":{"@DEF":"Main","field":[{"@accessType":"initializeOnly","@type":"SFString",
          "@name":"description","@value":"authored"}]}}
      ]}}})"},
      {Encoding::ClassicVRML, R"(#X3D V3.2 utf8
        PROFILE Full
        DEF Main Script { initializeOnly SFString description "authored" }
      )"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    std::string source = entry.source;
    const auto old = x3d::codec::parseDocument(source, entry.encoding);
    const auto script = old.scene.resolve("Main");
    REQUIRE(script);
    const auto field = x3d::runtime::findEffectiveField(*script, *old.scene.authorFields, "description");
    REQUIRE(field);
    CHECK(field->access == x3d::core::AccessType::InitializeOnly);
    CHECK(std::any_cast<std::string>(field->get(*script)) == "authored");
    const auto fields = x3d::runtime::effectiveFields(*script, *old.scene.authorFields);
    CHECK(std::ranges::count(fields, "description", &x3d::core::FieldInfo::x3dName) == 1);

    source.replace(source.find("3.2"), 3, "4.0");
    const auto current = x3d::codec::parseDocument(source, entry.encoding);
    const auto report = x3d::runtime::validate(current);
    CHECK(std::ranges::any_of(report.diagnostics, [](const auto &d) {
      return d.category == x3d::runtime::DiagnosticCategory::Syntax &&
             d.message.find("Script interface field 'description' conflicts") != std::string::npos;
    }));
  }
}

TEST_CASE("legacy Script declarations remain the target of prototype IS") {
  const auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='3.2'><Scene>
    <ProtoDeclare name='Legacy'><ProtoInterface>
      <field name='label' type='SFString' accessType='initializeOnly' value='bound'/>
    </ProtoInterface><ProtoBody>
      <Script><field name='description' type='SFString' accessType='initializeOnly'/>
        <IS><connect nodeField='description' protoField='label'/></IS></Script>
    </ProtoBody></ProtoDeclare>
    <ProtoInstance name='Legacy' DEF='Expanded'/>
  </Scene></X3D>)", x3d::codec::Encoding::XML);
  const auto script = doc.scene.rootNodes.at(0);
  REQUIRE(script->nodeTypeName() == "Script");
  const auto field = x3d::runtime::findEffectiveField(*script, *doc.scene.authorFields, "description");
  REQUIRE(field);
  CHECK(std::any_cast<std::string>(field->get(*script)) == "bound");
  const auto report = x3d::runtime::validate(doc);
  CHECK(std::ranges::none_of(report.diagnostics, [](const auto &d) {
    return d.message.find("Script.description") != std::string::npos;
  }));
}

TEST_CASE("VRML97 allows repeated DEFs and USE selects the closest declaration") {
  const auto doc = x3d::codec::parseDocument(R"(#VRML V2.0 utf8
    DEF Main Group { children [
      DEF Repeat Transform {} USE Repeat
      DEF Repeat Transform { translation 1 0 0 } USE Repeat
    ] }
  )", x3d::codec::Encoding::VRML97);
  const auto main = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("Main"));
  REQUIRE(main);
  const auto &children = main->getChildren();
  REQUIRE(children.size() == 4);
  CHECK(children[0] == children[1]);
  CHECK(children[2] == children[3]);
  CHECK(children[0] != children[2]);
  CHECK(doc.scene.resolve("Repeat") == children[2]);
  const auto report = x3d::runtime::validate(doc);
  CHECK(std::ranges::none_of(report.diagnostics, [](const auto &diagnostic) {
    return diagnostic.category == x3d::runtime::DiagnosticCategory::DefName;
  }));
}

TEST_CASE("front door PROTO references require a completed declaration in scope") {
  const struct {
    x3d::codec::Encoding encoding;
    const char *source;
  } cases[] = {
      {x3d::codec::Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='Wrapper'><ProtoBody><Group>
          <ProtoInstance name='Later'/>
          <ProtoInstance name='Wrapper'/>
        </Group></ProtoBody></ProtoDeclare>
        <ProtoDeclare name='Dormant'><ProtoBody><ProtoInstance name='Later'/></ProtoBody></ProtoDeclare>
        <ProtoDeclare name='Later'><ProtoBody><Shape><Sphere/></Shape></ProtoBody></ProtoDeclare>
        <ProtoInstance name='Wrapper' DEF='Early'/>
        <ProtoInstance name='Later' DEF='Valid'/>
      </Scene></X3D>)"},
      {x3d::codec::Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"ProtoDeclare":{"@name":"Wrapper","ProtoBody":{"-children":[
          {"Group":{"-children":[{"ProtoInstance":{"@name":"Later"}},{"ProtoInstance":{"@name":"Wrapper"}}]}}]}}},
        {"ProtoDeclare":{"@name":"Dormant","ProtoBody":{"-children":[{"ProtoInstance":{"@name":"Later"}}]}}},
        {"ProtoDeclare":{"@name":"Later","ProtoBody":{"-children":[{"Shape":{"-geometry":{"Sphere":{}}}}]}}},
        {"ProtoInstance":{"@name":"Wrapper","@DEF":"Early"}},
        {"ProtoInstance":{"@name":"Later","@DEF":"Valid"}}
      ]}}})"},
      {x3d::codec::Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Full
        PROTO Wrapper [] { Group { children [ Later {} Wrapper {} ] } }
        PROTO Dormant [] { Later {} }
        PROTO Later [] { Shape { geometry Sphere {} } }
        DEF Early Wrapper {}
        DEF Valid Later {}
      )"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    const auto early = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("Early"));
    const auto valid = std::dynamic_pointer_cast<x3d::nodes::Shape>(doc.scene.resolve("Valid"));
    REQUIRE(early);
    REQUIRE(valid);
    REQUIRE(valid->getGeometry());
    CHECK(valid->getGeometry()->nodeTypeName() == "Sphere");
    CHECK(std::ranges::none_of(early->getChildren(), [](const auto &child) {
      return child && (child->nodeTypeName() == "Shape" || child->nodeTypeName() == "Group");
    }));
    CHECK(doc.scene.expandedSources.size() == 2);

    using Kind = x3d::runtime::ProtoWarning::Kind;
    if (entry.encoding == x3d::codec::Encoding::ClassicVRML) {
      CHECK(std::ranges::count_if(doc.readerWarnings, [](const auto &warning) {
        return warning.kind == x3d::runtime::ReaderWarning::Kind::UnknownNode &&
               warning.detail.find("'Later'") != std::string::npos;
      }) == 2);
      CHECK(std::ranges::count_if(doc.readerWarnings, [](const auto &warning) {
        return warning.kind == x3d::runtime::ReaderWarning::Kind::UnknownNode &&
               warning.detail.find("'Wrapper'") != std::string::npos;
      }) == 1);
    } else {
      CHECK(std::ranges::count_if(doc.protoWarnings, [](const auto &warning) {
        return warning.kind == Kind::MissingDeclaration && warning.instanceName == "Later";
      }) == 2);
      CHECK(std::ranges::count_if(doc.protoWarnings, [](const auto &warning) {
        return warning.kind == Kind::MissingDeclaration && warning.instanceName == "Wrapper";
      }) == 1);
      const auto report = x3d::runtime::validate(doc);
      CHECK(std::ranges::count_if(report.diagnostics, [](const auto &diagnostic) {
        return diagnostic.category == x3d::runtime::DiagnosticCategory::Proto &&
               diagnostic.severity == x3d::runtime::DiagnosticSeverity::Error &&
               diagnostic.message.starts_with("Later:");
      }) == 2);
    }
  }
}

TEST_CASE("front door PROTO node defaults and field values retain their authored scope") {
  const struct {
    x3d::codec::Encoding encoding;
    const char *source;
  } cases[] = {
      {x3d::codec::Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='Wrapper'><ProtoInterface>
          <field name='items' type='MFNode' accessType='initializeOnly'><ProtoInstance name='Later'/></field>
        </ProtoInterface><ProtoBody><Group><IS><connect nodeField='children' protoField='items'/></IS></Group></ProtoBody></ProtoDeclare>
        <ProtoInstance name='Wrapper' DEF='Early'><fieldValue name='items'><ProtoInstance name='Later'/></fieldValue></ProtoInstance>
        <ProtoDeclare name='Later'><ProtoBody><Shape><Box/></Shape></ProtoBody></ProtoDeclare>
        <ProtoInstance name='Wrapper' DEF='Default'/>
        <ProtoInstance name='Wrapper' DEF='Valid'><fieldValue name='items'><ProtoInstance name='Later'/></fieldValue></ProtoInstance>
      </Scene></X3D>)"},
      {x3d::codec::Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"ProtoDeclare":{"@name":"Wrapper","ProtoInterface":{"field":[
          {"@name":"items","@type":"MFNode","@accessType":"initializeOnly","-children":[{"ProtoInstance":{"@name":"Later"}}]}
        ]},"ProtoBody":{"-children":[{"Group":{"IS":{"connect":[{"@nodeField":"children","@protoField":"items"}]}}}]}}},
        {"ProtoInstance":{"@name":"Wrapper","@DEF":"Early","fieldValue":[
          {"@name":"items","-children":[{"ProtoInstance":{"@name":"Later"}}]}
        ]}},
        {"ProtoDeclare":{"@name":"Later","ProtoBody":{"-children":[{"Shape":{"-geometry":{"Box":{}}}}]}}},
        {"ProtoInstance":{"@name":"Wrapper","@DEF":"Default"}},
        {"ProtoInstance":{"@name":"Wrapper","@DEF":"Valid","fieldValue":[
          {"@name":"items","-children":[{"ProtoInstance":{"@name":"Later"}}]}
        ]}}
      ]}}})"},
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    REQUIRE(doc.protoWarnings.size() == 2);
    const auto hasShape = [&](const std::string &def) {
      const auto group = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve(def));
      REQUIRE(group);
      return std::ranges::any_of(group->getChildren(), [](const auto &node) {
        return node && node->nodeTypeName() == "Shape";
      });
    };
    CHECK_FALSE(hasShape("Early"));
    CHECK_FALSE(hasShape("Default"));
    CHECK(hasShape("Valid"));
  }
}

// EXTERN resolves a sibling file via the default local-file resolver, with the
// base directory derived from the parsed file's path.
TEST_CASE("front door extern resolve test") {
  auto doc = x3d::codec::parseFile(g_dataDir + "/main.x3d");
  REQUIRE((hasRootNamed(doc, "Box")));
}

// A mutually-referential EXTERN cycle must terminate (bounded, no hang).
TEST_CASE("front door extern cycle test") {
  auto doc = x3d::codec::parseFile(g_dataDir + "/cycleA.x3d");
  // We only require that parsing returns at all. The cycle resolves to nothing
  // concrete, so no Box is spliced; the key property is termination.
  (void)doc;
}

TEST_CASE("source unit provenance test") {
  const std::string parentHead =
      "<head><unit category='length' name='kilometre' "
      "conversionFactor='1000'/></head>";
  const std::string parentPrefix =
      "<X3D profile='Interchange' version='4.0'>" + parentHead + "<Scene>";

  auto localDoc = x3d::codec::parseDocument(
      parentPrefix +
      "<ProtoDeclare name='Leaf'><ProtoBody><Box/></ProtoBody></ProtoDeclare>"
      "<ProtoDeclare name='Wrap'><ProtoBody><Transform>"
      "<ProtoInstance name='Leaf'/></Transform></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='Wrap'/></Scene></X3D>");
  REQUIRE((localDoc.scene.protoDeclarations.size() == 2));
  REQUIRE((localDoc.scene.protoDeclarations[0]->sourceUnits.size() == 1));
  REQUIRE((localDoc.scene.protoDeclarations[1]->sourceUnits.size() == 1));
  const auto &nested =
      localDoc.scene.protoDeclarations[1]->body.nestedInstances;
  REQUIRE((nested.size() == 1 && nested[0].declaration));
  REQUIRE((nested[0].declaration->sourceUnits[0].name == "kilometre"));

  auto inlineDoc = x3d::codec::parseDocument(
      parentPrefix + "<Inline DEF='Inl' url='\"unit-child.x3d\"'/>"
                     "<Inline DEF='Plain' url='\"no-unit-child.x3d\"'/>"
                     "</Scene></X3D>",
      x3d::codec::Encoding::XML, g_dataDir);
  REQUIRE((inlineDoc.head.units.size() == 1));
  REQUIRE((inlineDoc.scene.sourceUnits.size() == 1));
  REQUIRE((inlineDoc.scene.sourceUnits[0].name == "kilometre"));
  REQUIRE((inlineDoc.scene.sourceUnits[0].category == "length"));
  REQUIRE((inlineDoc.scene.sourceUnits[0].conversionFactor == 1000.0));
  REQUIRE((inlineDoc.scene.expandedInlineScenes.size() == 2));
  for (const auto &[node, child] : inlineDoc.scene.expandedInlineScenes) {
    REQUIRE((node && child));
    if (node->getDEF() == "Inl") {
      REQUIRE((child->sourceUnits.size() == 1));
      REQUIRE((child->sourceUnits[0].name == "centimetre"));
      REQUIRE((child->sourceUnits[0].category == "length"));
      REQUIRE((child->sourceUnits[0].conversionFactor == 0.01));
    } else {
      REQUIRE((node->getDEF() == "Plain"));
      REQUIRE((child->sourceUnits.empty()));
    }
  }

  auto customChild = x3d::codec::parseDocument(
      "<X3D version='4.0'><head><unit category='length' name='millimetre' "
      "conversionFactor='0.001'/></head><Scene><Group/></Scene></X3D>");
  auto returnedScene = std::make_shared<x3d::runtime::Scene>(
      std::move(customChild.scene));
  auto customDoc = x3d::codec::parseDocument(
      parentPrefix + "<Inline DEF='Custom' url='\"virtual\"'/>"
                     "</Scene></X3D>",
      x3d::codec::Encoding::XML, "", x3d::codec::localFileProtoResolver,
      [returnedScene](const std::vector<std::string> &,
                      const std::string &) { return returnedScene; });
  REQUIRE((customDoc.scene.expandedInlineScenes.size() == 1));
  REQUIRE((customDoc.scene.expandedInlineScenes.begin()->second->sourceUnits.size() == 1));
  REQUIRE((customDoc.scene.expandedInlineScenes.begin()->second->sourceUnits[0].name ==
         "millimetre"));

  auto externDoc = x3d::codec::parseDocument(
      parentPrefix +
      "<ExternProtoDeclare name='ChildBox' url='\"unit-child.x3d#ChildBox\"'/>"
      "<ExternProtoDeclare name='PlainBox' url='\"no-unit-child.x3d#PlainBox\"'/>"
      "<ProtoInstance name='ChildBox'/><ProtoInstance name='PlainBox'/>"
      "</Scene></X3D>",
      x3d::codec::Encoding::XML, g_dataDir);
  REQUIRE((externDoc.scene.protoInstances.size() == 2));
  const auto &child = externDoc.scene.protoInstances[0].declaration;
  const auto &plain = externDoc.scene.protoInstances[1].declaration;
  REQUIRE((child && child->sourceUnits.size() == 1));
  REQUIRE((child->sourceUnits[0].name == "centimetre"));
  REQUIRE((child->sourceUnits[0].category == "length"));
  REQUIRE((child->sourceUnits[0].conversionFactor == 0.01));
  REQUIRE((plain && plain->sourceUnits.empty()));
  REQUIRE((externDoc.scene.expandedSources.size() == 2));
  for (const auto &[node, expanded] : externDoc.scene.expandedSources) {
    REQUIRE((node && expanded.declaration));
    if (expanded.name == "ChildBox") {
      REQUIRE((expanded.declaration->sourceUnits.size() == 1));
      REQUIRE((expanded.declaration->sourceUnits[0].conversionFactor == 0.01));
    } else {
      REQUIRE((expanded.name == "PlainBox"));
      REQUIRE((expanded.declaration->sourceUnits.empty()));
    }
  }

  // Runtime snapshots do not become extra serialized head statements.
  x3d::codec::XmlWriter writer;
  auto roundtrip = x3d::codec::parseDocument(writer.writeDocument(inlineDoc));
  REQUIRE((roundtrip.head.units.size() == 1));
  REQUIRE((roundtrip.head.units[0].name == "kilometre"));
}

TEST_CASE("authored scalar presence test") {
  const struct {
    x3d::codec::Encoding encoding;
    const char *text;
  } cases[] = {
      {x3d::codec::Encoding::XML,
       "<X3D version='4.0'><Scene><Box DEF='Explicit' size='2 2 2' "
       "bogus='1'/><Box USE='Explicit'/><Box DEF='Absent'/></Scene></X3D>"},
      {x3d::codec::Encoding::JSON,
       R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"Box":{"@DEF":"Explicit","@size":[2,2,2],"@bogus":1}},{"Box":{"@USE":"Explicit"}},{"Box":{"@DEF":"Absent"}}]}}})"},
      {x3d::codec::Encoding::ClassicVRML,
       "#X3D V4.0 utf8\nDEF Explicit Box { size 2 2 2 bogus 1 }\n"
       "USE Explicit\nDEF Absent Box { }\n"},
  };
  for (const auto &c : cases) {
    auto doc = x3d::codec::parseDocument(c.text, c.encoding);
    REQUIRE((doc.scene.rootNodes.size() == 3));
    auto explicitNode = doc.scene.rootNodes[0];
    REQUIRE((explicitNode == doc.scene.rootNodes[1]));
    REQUIRE((doc.scene.authoredScalarFields.contains(explicitNode, "size")));
    REQUIRE((!doc.scene.authoredScalarFields.contains(explicitNode, "bogus")));
    REQUIRE((!doc.scene.authoredScalarFields.contains(doc.scene.rootNodes[2],
                                                    "size")));
  }

  auto rejectedEnum = x3d::codec::parseDocument(
      "<X3D version='4.0'><Scene>"
      "<EspduTransform networkMode='notARealMode'/>"
      "</Scene></X3D>");
  REQUIRE((rejectedEnum.scene.rootNodes.size() == 1));
  REQUIRE((!rejectedEnum.scene.authoredScalarFields.contains(
      rejectedEnum.scene.rootNodes.front(), "networkMode")));

  auto proto = x3d::codec::parseDocument(
      "<X3D version='4.0'><Scene><ProtoDeclare name='P'><ProtoBody>"
      "<Box size='2 2 2'/></ProtoBody></ProtoDeclare></Scene></X3D>");
  auto decl = proto.scene.protoDeclarations.front();
  REQUIRE((decl->body.nodes.size() == 1));
  REQUIRE((decl->authoredScalarFields.contains(decl->body.nodes.front(), "size")));

  auto nested = x3d::codec::parseDocument(
      "<X3D version='4.0'><Scene><ProtoDeclare name='Nested'><ProtoBody>"
      "<Transform><Shape><Box size='2 2 2'/></Shape></Transform>"
      "</ProtoBody></ProtoDeclare><ProtoInstance name='Nested'/>"
      "</Scene></X3D>");
  // Find the deeply cloned Box through reflected child fields.
  auto findBox = [&](const auto &self,
                     const std::shared_ptr<x3d::nodes::X3DNode> &node)
      -> std::shared_ptr<x3d::nodes::X3DNode> {
    if (!node) return nullptr;
    if (node->nodeTypeName() == "Box") return node;
    std::shared_ptr<x3d::nodes::X3DNode> found;
    x3d::runtime::forEachChildNode(*node, [&](const auto &, const auto &child) {
      if (!found) found = self(self, child);
    });
    return found;
  };
  auto clonedBox = findBox(findBox, nested.scene.rootNodes.front());
  REQUIRE((clonedBox));
  REQUIRE((nested.scene.authoredScalarFields.contains(clonedBox, "size")));

  auto interfaceDefault = x3d::codec::parseDocument(
      "<X3D version='4.0'><Scene><ProtoDeclare name='DefaultNode'>"
      "<ProtoInterface><field name='geo' type='SFNode' "
      "accessType='initializeOnly'><Box size='2 2 2'/></field>"
      "</ProtoInterface><ProtoBody><Shape><IS>"
      "<connect nodeField='geometry' protoField='geo'/>"
      "</IS></Shape></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='DefaultNode'/></Scene></X3D>");
  auto defaultBox = findBox(findBox, interfaceDefault.scene.rootNodes.front());
  REQUIRE((defaultBox));
  REQUIRE((interfaceDefault.scene.authoredScalarFields.contains(defaultBox,
                                                              "size")));

  const struct {
    x3d::codec::Encoding encoding;
    const char *text;
  } otherDefaults[] = {
      {x3d::codec::Encoding::ClassicVRML,
       "#X3D V4.0 utf8\nPROTO P [ field SFNode geo Box { size 2 2 2 } ] "
       "{ Shape { geometry IS geo } } P { }"},
      {x3d::codec::Encoding::JSON,
       R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"ProtoDeclare":{"@name":"P","ProtoInterface":{"field":[{"@name":"geo","@type":"SFNode","@accessType":"initializeOnly","-children":[{"Box":{"@size":[2,2,2]}}]}]},"ProtoBody":{"-children":[{"Shape":{"IS":{"connect":[{"@nodeField":"geometry","@protoField":"geo"}]}}}]}}},{"ProtoInstance":{"@name":"P"}}]}}})"},
  };
  for (const auto &c : otherDefaults) {
    auto doc = x3d::codec::parseDocument(c.text, c.encoding);
    REQUIRE((doc.scene.protoDeclarations.size() == 1));
    auto declaration = doc.scene.protoDeclarations.front();
    REQUIRE((declaration->interface.size() == 1));
    REQUIRE((declaration->interface.front().nodeDefault.size() == 1));
    auto defaultNode = declaration->interface.front().nodeDefault.front();
    REQUIRE((declaration->authoredScalarFields.contains(defaultNode, "size")));
    auto expandedBox = findBox(findBox, doc.scene.rootNodes.front());
    REQUIRE((expandedBox));
    REQUIRE((doc.scene.authoredScalarFields.contains(expandedBox, "size")));
  }

  auto nestedLiteral = x3d::codec::parseDocument(
      "<X3D version='4.0'><Scene>"
      "<ProtoDeclare name='Inner'><ProtoInterface>"
      "<field name='geo' type='SFNode' accessType='initializeOnly'/>"
      "</ProtoInterface><ProtoBody><Shape><IS>"
      "<connect nodeField='geometry' protoField='geo'/>"
      "</IS></Shape></ProtoBody></ProtoDeclare>"
      "<ProtoDeclare name='Outer'><ProtoBody><Transform>"
      "<ProtoInstance name='Inner'><fieldValue name='geo'>"
      "<Box size='2 2 2'/></fieldValue></ProtoInstance>"
      "</Transform></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='Outer'/></Scene></X3D>");
  auto literalBox = findBox(findBox, nestedLiteral.scene.rootNodes.front());
  REQUIRE((literalBox));
  REQUIRE((nestedLiteral.scene.authoredScalarFields.contains(literalBox, "size")));
}

TEST_CASE("direct nested declaration write test") {
  const char *source =
      "<X3D version='4.0'><head><unit category='length' name='metre' "
      "conversionFactor='2'/></head><Scene>"
      "<ProtoDeclare name='Choice'><ProtoBody><Box/></ProtoBody></ProtoDeclare>"
      "<ProtoDeclare name='Wrap'><ProtoBody>"
      "<Group DEF='Shared'/><ProtoInstance name='Choice'/>"
      "<ProtoDeclare name='Choice'><ProtoBody><Sphere/></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='Choice'/>"
      "<ExternProtoDeclare name='UnusedExtern' url='&quot;missing.x3d&quot;'/>"
      "<ProtoDeclare name='Unused'><ProtoBody><Group/>"
      "<ProtoDeclare name='Deep'><ProtoBody><Cone/></ProtoBody></ProtoDeclare>"
      "</ProtoBody></ProtoDeclare>"
      "</ProtoBody></ProtoDeclare></Scene></X3D>";

  auto check = [](const x3d::runtime::X3DDocument &doc) {
    REQUIRE((doc.scene.protoDeclarations.size() == 2));
    const auto &body = doc.scene.protoDeclarations[1]->body;
    REQUIRE((body.nodes.size() == 1));
    REQUIRE((body.nestedInstances.size() == 2));
    REQUIRE((body.nestedInstances[0].declaration == doc.scene.protoDeclarations[0]));
    REQUIRE((body.nestedInstances[0].declaration->body.nodes[0]->nodeTypeName() == "Box"));
    REQUIRE((body.nestedInstances[1].declaration));
    REQUIRE((body.nestedInstances[1].declaration->body.nodes[0]->nodeTypeName() == "Sphere"));
    REQUIRE((body.statements.size() == 6));
    REQUIRE((body.statements[0].kind == x3d::runtime::ProtoBodyStatement::Kind::Node));
    REQUIRE((body.statements[1].kind == x3d::runtime::ProtoBodyStatement::Kind::Instance));
    REQUIRE((body.statements[2].kind == x3d::runtime::ProtoBodyStatement::Kind::Proto));
    REQUIRE((body.statements[3].kind == x3d::runtime::ProtoBodyStatement::Kind::Instance));
    REQUIRE((body.statements[4].kind == x3d::runtime::ProtoBodyStatement::Kind::ExternProto));
    REQUIRE((body.statements[5].kind == x3d::runtime::ProtoBodyStatement::Kind::Proto));
    const auto &unused = body.statements[5].proto;
    REQUIRE((unused && unused->body.statements.size() == 2));
    REQUIRE((unused->sourceUnits.size() == 1));
    REQUIRE((unused->body.statements[1].proto->sourceUnits.size() == 1));
    REQUIRE((unused->body.statements[1].proto->name == "Deep"));
  };

  auto xml = x3d::codec::parseDocument(source);
  check(xml);
  const struct {
    x3d::codec::Encoding encoding;
    std::string text;
  } inputs[] = {
      {x3d::codec::Encoding::XML, source},
      {x3d::codec::Encoding::JSON, x3d::codec::JsonWriter().writeDocument(xml)},
      {x3d::codec::Encoding::ClassicVRML, x3d::codec::VrmlWriter().writeDocument(xml)},
  };
  for (const auto &input : inputs) {
    auto doc = x3d::codec::parseDocument(input.text, input.encoding);
    check(doc);
    const struct {
      x3d::codec::Encoding encoding;
      std::string text;
    } outputs[] = {
        {x3d::codec::Encoding::XML, x3d::codec::XmlWriter().writeDocument(doc)},
        {x3d::codec::Encoding::XML, x3d::codec::CanonicalXmlWriter().writeDocument(doc)},
        {x3d::codec::Encoding::JSON, x3d::codec::JsonWriter().writeDocument(doc)},
        {x3d::codec::Encoding::ClassicVRML, x3d::codec::VrmlWriter().writeDocument(doc)},
    };
    for (const auto &output : outputs)
      check(x3d::codec::parseDocument(output.text, output.encoding));
  }

  // Existing public vectors remain authoritative when callers edit a body.
  auto &body = xml.scene.protoDeclarations[1]->body;
  auto oldNode = body.nodes.front();
  body.nodes.clear();
  auto removed = x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(xml));
  REQUIRE((removed.scene.protoDeclarations[1]->body.nodes.empty()));
  body.nodes.push_back(oldNode);
  body.nodes.push_back(oldNode); // a second direct USE occurrence
  auto added = x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(xml));
  const auto &nodes = added.scene.protoDeclarations[1]->body.nodes;
  REQUIRE((nodes.size() == 2 && nodes[0] == nodes[1]));
  body.recordProto({});
  auto withNull = x3d::codec::parseDocument(
      x3d::codec::JsonWriter().writeDocument(xml), x3d::codec::Encoding::JSON);
  REQUIRE((withNull.scene.protoDeclarations[1]->body.nodes.size() == 2));
}

TEST_CASE("declaration alias write test") {
  auto doc = x3d::codec::parseDocument(
      "<X3D version='4.0'><Scene><ProtoDeclare name='P'><ProtoInterface>"
      "<field name='a' type='SFNode' accessType='initializeOnly'>"
      "<Group DEF='Shared'/></field>"
      "<field name='b' type='SFNode' accessType='initializeOnly'>"
      "<Group USE='Shared'/></field></ProtoInterface>"
      "<ProtoBody><Group><Group USE='Shared'/></Group>"
      "<ProtoDeclare name='Inner'><ProtoBody>"
      "<Group DEF='Shared'/></ProtoBody></ProtoDeclare>"
      "</ProtoBody></ProtoDeclare></Scene></X3D>");
  const struct {
    x3d::codec::Encoding encoding;
    std::string text;
  } outputs[] = {
      {x3d::codec::Encoding::XML, x3d::codec::XmlWriter().writeDocument(doc)},
      {x3d::codec::Encoding::XML, x3d::codec::CanonicalXmlWriter().writeDocument(doc)},
      {x3d::codec::Encoding::JSON, x3d::codec::JsonWriter().writeDocument(doc)},
      {x3d::codec::Encoding::ClassicVRML, x3d::codec::VrmlWriter().writeDocument(doc)},
  };
  for (const auto &output : outputs) {
    auto parsed = x3d::codec::parseDocument(output.text, output.encoding);
    REQUIRE((parsed.scene.protoDeclarations.size() == 1));
    const auto &p = *parsed.scene.protoDeclarations.front();
    REQUIRE((p.interface.size() == 2));
    REQUIRE((p.interface[0].nodeDefault.size() == 1));
    auto shared = p.interface[0].nodeDefault.front();
    REQUIRE((p.interface[1].nodeDefault.size() == 1));
    REQUIRE((p.interface[1].nodeDefault.front() == shared));
    REQUIRE((p.body.nodes.size() == 1));
    auto root = std::dynamic_pointer_cast<x3d::nodes::Group>(p.body.nodes.front());
    REQUIRE((root && root->getChildren().size() == 1));
    REQUIRE((root->getChildren().front() == shared));
    REQUIRE((p.body.statements.size() == 2));
    auto inner = p.body.statements[1].proto;
    REQUIRE((inner && inner->body.nodes.size() == 1));
    REQUIRE((inner->body.nodes.front() != shared));
  }
}

TEST_CASE("node contained declaration placement test") {
  const std::string classic =
      "#X3D V4.0 utf8\n"
      "PROTO Choice [ ] { Group { } }\n"
      "PROTO Wrap [ ] { Collision { "
      "proxy Choice { } "
      "PROTO Choice [ ] { Transform { } } "
      "children [ Choice { } ] "
      "} }\n";
  auto original = x3d::codec::parseDocument(
      classic, x3d::codec::Encoding::ClassicVRML);
  REQUIRE((original.scene.protoDeclarations.size() == 2));
  const auto &body = original.scene.protoDeclarations[1]->body;
  REQUIRE((body.nodes.size() == 1 && body.nestedInstances.size() == 2));
  REQUIRE((body.nestedInstances[0].declaration == original.scene.protoDeclarations[0]));
  REQUIRE((body.nestedInstances[0].parentField == "proxy"));
  REQUIRE((body.nestedInstances[1].parentField == "children"));
  auto sequence = body.nodeStatements.find(std::weak_ptr<x3d::nodes::X3DNode>(
      body.nodes.front()));
  REQUIRE((sequence != body.nodeStatements.end()));
  REQUIRE((sequence->second.size() == 3));
  REQUIRE((sequence->second[0].kind == x3d::runtime::ProtoBodyStatement::Kind::Instance));
  REQUIRE((sequence->second[1].kind == x3d::runtime::ProtoBodyStatement::Kind::Proto));
  REQUIRE((sequence->second[2].kind == x3d::runtime::ProtoBodyStatement::Kind::Instance));
  REQUIRE((body.nestedInstances[1].declaration == sequence->second[1].proto));
  REQUIRE((body.nestedInstances[1].declaration->body.nodes.front()->nodeTypeName() ==
         "Transform"));
  const struct {
    x3d::codec::Encoding encoding;
    std::string text;
  } outputs[] = {
      {x3d::codec::Encoding::XML, x3d::codec::XmlWriter().writeDocument(original)},
      {x3d::codec::Encoding::XML,
       x3d::codec::CanonicalXmlWriter().writeDocument(original)},
      {x3d::codec::Encoding::ClassicVRML,
       x3d::codec::VrmlWriter().writeDocument(original)},
      {x3d::codec::Encoding::JSON,
       x3d::codec::JsonWriter().writeDocument(original)},
  };
  for (const auto &output : outputs) {
    auto roundtrip = x3d::codec::parseDocument(output.text, output.encoding);
    const auto &again = roundtrip.scene.protoDeclarations[1]->body;
    REQUIRE((again.nestedInstances.size() == 2));
    REQUIRE((again.nestedInstances[0].declaration ==
           roundtrip.scene.protoDeclarations[0]));
    REQUIRE((again.nestedInstances[0].parentField == "proxy"));
    REQUIRE((again.nestedInstances[1].parentField == "children"));
    REQUIRE((again.nestedInstances[1].declaration));
    REQUIRE((again.nestedInstances[1].declaration !=
           roundtrip.scene.protoDeclarations[0]));
    REQUIRE((again.nestedInstances[1].declaration->body.nodes.front()->nodeTypeName() ==
           "Transform"));
  }
}

TEST_CASE("node contained interleaved field test") {
  const char *xml =
      "<X3D version='4.0'><Scene>"
      "<ProtoDeclare name='Choice'><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
      "<ProtoDeclare name='Wrap'><ProtoBody><Group>"
      "<ProtoInstance name='Choice'/>"
      "<ProtoDeclare name='Choice'><ProtoBody><Transform/></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='Choice'/>"
      "<ProtoDeclare name='Unused'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>"
      "</Group></ProtoBody></ProtoDeclare>"
      "</Scene></X3D>";
  auto original = x3d::codec::parseDocument(xml);
  const auto &body = original.scene.protoDeclarations[1]->body;
  REQUIRE((body.nestedInstances.size() == 2));
  REQUIRE((body.nestedInstances[0].declaration == original.scene.protoDeclarations[0]));
  REQUIRE((body.nestedInstances[1].declaration != original.scene.protoDeclarations[0]));
  for (const std::string &written : {
           x3d::codec::XmlWriter().writeDocument(original),
           x3d::codec::CanonicalXmlWriter().writeDocument(original)}) {
    auto parsed = x3d::codec::parseDocument(written);
    const auto &again = parsed.scene.protoDeclarations[1]->body;
    REQUIRE((again.nestedInstances.size() == 2));
    REQUIRE((again.nestedInstances[0].declaration == parsed.scene.protoDeclarations[0]));
    REQUIRE((again.nestedInstances[1].declaration != parsed.scene.protoDeclarations[0]));
    auto node = again.nodes.front();
    auto sequence = again.nodeStatements.find(
        std::weak_ptr<x3d::nodes::X3DNode>(node));
    REQUIRE((sequence != again.nodeStatements.end()));
    REQUIRE((sequence->second.size() == 4)); // includes unused declaration
  }
  auto json = x3d::codec::JsonWriter().writeDocument(original);
  auto fromJson = x3d::codec::parseDocument(json, x3d::codec::Encoding::JSON);
  const auto &jsonBody = fromJson.scene.protoDeclarations[1]->body;
  REQUIRE((jsonBody.nestedInstances.size() == 2));
  REQUIRE((jsonBody.nestedInstances[0].declaration ==
         fromJson.scene.protoDeclarations[0]));
  REQUIRE((jsonBody.nestedInstances[1].declaration));
  REQUIRE((jsonBody.nestedInstances[1].declaration !=
         fromJson.scene.protoDeclarations[0]));
  REQUIRE((jsonBody.nestedInstances[1].declaration->body.nodes.front()->nodeTypeName() ==
         "Transform"));
  auto jsonSequence = jsonBody.nodeStatements.find(
      std::weak_ptr<x3d::nodes::X3DNode>(jsonBody.nodes.front()));
  REQUIRE((jsonSequence != jsonBody.nodeStatements.end()));
  REQUIRE((jsonSequence->second.size() == 4));
  // Classic hoists the inner declaration out of the children list. The first
  // instance names the outer Choice, so the inner one is written renamed.
  const auto classic = x3d::codec::VrmlWriter().writeDocument(original);
  REQUIRE((classic.find("PROTO Choice_2") != std::string::npos));
  auto fromClassic = x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML);
  const auto &classicBody = fromClassic.scene.protoDeclarations[1]->body;
  REQUIRE((classicBody.nestedInstances.size() == 2));
  REQUIRE((classicBody.nestedInstances[0].declaration ==
         fromClassic.scene.protoDeclarations[0]));
  REQUIRE((classicBody.nestedInstances[1].declaration));
  REQUIRE((classicBody.nestedInstances[1].declaration->body.nodes.front()->nodeTypeName() ==
         "Transform"));
}

// Classic declarations cannot occur inside an MFNode list. A literal prefix
// can move after them without changing prototype lookup or child order.
TEST_CASE("literal prefix declaration round trip test") {
  auto original = x3d::codec::parseDocument(R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Wrap'><ProtoBody><Group>
<Group DEF='Before'><Shape/></Group>
<ProtoDeclare name='Leaf'><ProtoBody><Transform/></ProtoBody></ProtoDeclare>
<ExternProtoDeclare name='Unused' url='"missing.x3d#Unused"'/>
<ProtoInstance name='Leaf'/><Group USE='Before'/>
</Group></ProtoBody></ProtoDeclare><ProtoInstance name='Wrap'/>
</Scene></X3D>)");
  const auto classic = x3d::codec::VrmlWriter().writeDocument(original);
  auto parsed = x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML);
  for (const auto &text : {x3d::codec::XmlWriter().writeDocument(parsed),
                          x3d::codec::CanonicalXmlWriter().writeDocument(parsed)}) {
    auto again = x3d::codec::parseDocument(text);
    auto json = x3d::codec::JsonWriter().writeDocument(again);
    again = x3d::codec::parseDocument(json, x3d::codec::Encoding::JSON);
    REQUIRE((again.protoWarnings.empty()));
    auto group = std::dynamic_pointer_cast<x3d::nodes::Group>(again.scene.rootNodes.at(0));
    REQUIRE((group && group->getChildren().size() == 3));
    REQUIRE((group->getChildren()[0]->nodeTypeName() == "Group"));
    REQUIRE((group->getChildren()[1]->nodeTypeName() == "Transform"));
    REQUIRE((group->getChildren()[0] == group->getChildren()[2]));
    const auto &body = again.scene.protoDeclarations.at(0)->body;
    const auto &sequence = body.nodeStatements.at(body.nodes.at(0));
    REQUIRE((sequence.size() == 5));
    REQUIRE((sequence[0].proto && sequence[0].proto->name == "Leaf"));
    REQUIRE((sequence[1].externProto && sequence[1].externProto->name == "Unused"));
  }
}

TEST_CASE("descendant prototype hoist rename test") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Wrap'><ProtoBody><Group>
<Group><ProtoInstance name='Leaf'/></Group>
<ProtoDeclare name='Leaf'><ProtoBody><Transform/></ProtoBody></ProtoDeclare>
<ProtoInstance name='Leaf'/>
</Group></ProtoBody></ProtoDeclare></Scene></X3D>)");
  // Hoisting the inner Leaf would rebind the descendant, so it is renamed.
  auto parsed = x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(doc),
                                          x3d::codec::Encoding::ClassicVRML);
  const auto &body = parsed.scene.protoDeclarations.at(1)->body;
  REQUIRE((body.nestedInstances.size() == 2));
  int outer = 0, inner = 0;
  for (const auto &instance : body.nestedInstances) {
    REQUIRE((instance.declaration));
    const auto type = instance.declaration->body.nodes.front()->nodeTypeName();
    if (instance.declaration == parsed.scene.protoDeclarations[0]) {
      REQUIRE((type == "Shape"));
      REQUIRE((instance.parent.lock() != body.nodes.front())); // the descendant
      ++outer;
    } else {
      REQUIRE((type == "Transform"));
      REQUIRE((instance.parent.lock() == body.nodes.front()));
      ++inner;
    }
  }
  REQUIRE((outer == 1 && inner == 1));
}

// Repeated field groups split by another field, a declaration and instances
// (ClassicVRML and JSON can name each field once per node).
TEST_CASE("interleaved field groups with declarations round trip test") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Wrap'><ProtoBody><Group>
<ProtoInstance name='Leaf'/>
<MetadataString containerField='metadata' DEF='Note' value='"n"'/>
<ProtoDeclare name='Leaf'><ProtoBody><Transform/></ProtoBody></ProtoDeclare>
<ExternProtoDeclare name='Far' url='"missing.x3d#Far"'/>
<ProtoInstance name='Leaf'/><Group DEF='Tail'/>
</Group></ProtoBody></ProtoDeclare><ProtoInstance name='Wrap'/></Scene></X3D>)");
  const struct {
    x3d::codec::Encoding encoding;
    std::string text;
  } outputs[] = {
      {x3d::codec::Encoding::ClassicVRML, x3d::codec::VrmlWriter().writeDocument(doc)},
      {x3d::codec::Encoding::JSON, x3d::codec::JsonWriter().writeDocument(doc)},
  };
  for (const auto &output : outputs) {
    INFO(output.text);
    auto parsed = x3d::codec::parseDocument(output.text, output.encoding);
    REQUIRE((parsed.protoWarnings.empty()));
    const auto &body = parsed.scene.protoDeclarations.at(1)->body;
    REQUIRE((body.nestedInstances.size() == 2));
    REQUIRE((body.nestedInstances[0].declaration == parsed.scene.protoDeclarations[0]));
    REQUIRE((body.nestedInstances[1].declaration));
    REQUIRE((body.nestedInstances[1].declaration->body.nodes.front()->nodeTypeName() ==
           "Transform"));
    auto group = std::dynamic_pointer_cast<x3d::nodes::Group>(body.nodes.at(0));
    REQUIRE((group && group->getMetadata() && group->getMetadata()->getDEF() == "Note"));
    // The expanded Wrap keeps child order: outer Leaf, inner Leaf, Tail.
    auto wrap = std::dynamic_pointer_cast<x3d::nodes::Group>(parsed.scene.rootNodes.at(0));
    REQUIRE((wrap && wrap->getChildren().size() == 3));
    REQUIRE((wrap->getChildren()[0]->nodeTypeName() == "Shape"));
    REQUIRE((wrap->getChildren()[1]->nodeTypeName() == "Transform"));
    REQUIRE((wrap->getChildren()[2]->getDEF() == "Tail"));
  }
}

TEST_CASE("node contained mutation test") {
  const char *xml =
      "<X3D version='4.0'><Scene><ProtoDeclare name='P'><ProtoBody><Group>"
      "<Group DEF='Shared'/><Group USE='Shared'/>"
      "<ProtoDeclare name='Unused'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>"
      "<Group USE='Shared'/>"
      "</Group></ProtoBody></ProtoDeclare></Scene></X3D>";
  auto doc = x3d::codec::parseDocument(xml);
  auto body = doc.scene.protoDeclarations[0]->body.nodes.front();
  auto group = std::dynamic_pointer_cast<x3d::nodes::Group>(body);
  REQUIRE((group && group->getChildren().size() == 3));
  auto shared = group->getChildren().front();
  REQUIRE((group->getChildren()[1] == shared && group->getChildren()[2] == shared));
  group->setChildren({shared, shared, std::make_shared<x3d::nodes::Shape>()});
  auto roundtrip = x3d::codec::parseDocument(
      x3d::codec::XmlWriter().writeDocument(doc));
  const auto &again = roundtrip.scene.protoDeclarations[0]->body;
  auto replay = std::dynamic_pointer_cast<x3d::nodes::Group>(again.nodes.front());
  REQUIRE((replay && replay->getChildren().size() == 3));
  REQUIRE((replay->getChildren()[0] == replay->getChildren()[1]));
  REQUIRE((replay->getChildren()[2]->nodeTypeName() == "Shape"));
  auto sequence = again.nodeStatements.find(
      std::weak_ptr<x3d::nodes::X3DNode>(again.nodes.front()));
  REQUIRE((sequence != again.nodeStatements.end()));
  REQUIRE((sequence->second.size() == 4)); // unused declaration retained
  REQUIRE((sequence->second[2].proto && sequence->second[2].proto->name == "Unused"));
}

TEST_CASE("node contained reorder test") {
  const char *xml =
      "<X3D version='4.0'><Scene><ProtoDeclare name='P'><ProtoBody><Group>"
      "<Shape DEF='A'/><Shape DEF='B'/>"
      "</Group></ProtoBody></ProtoDeclare></Scene></X3D>";
  auto doc = x3d::codec::parseDocument(xml);
  auto group = std::dynamic_pointer_cast<x3d::nodes::Group>(
      doc.scene.protoDeclarations[0]->body.nodes.front());
  REQUIRE((group && group->getChildren().size() == 2));
  auto a = group->getChildren()[0];
  auto b = group->getChildren()[1];
  auto c = std::make_shared<x3d::nodes::Shape>();
  c->setDEF("C");
  group->setChildren({b, c, a});

  const struct {
    x3d::codec::Encoding encoding;
    std::string text;
  } outputs[] = {
      {x3d::codec::Encoding::XML, x3d::codec::XmlWriter().writeDocument(doc)},
      {x3d::codec::Encoding::XML,
       x3d::codec::CanonicalXmlWriter().writeDocument(doc)},
      {x3d::codec::Encoding::ClassicVRML,
       x3d::codec::VrmlWriter().writeDocument(doc)},
      {x3d::codec::Encoding::JSON, x3d::codec::JsonWriter().writeDocument(doc)},
  };
  for (const auto &output : outputs) {
    auto roundtrip = x3d::codec::parseDocument(output.text, output.encoding);
    auto replay = std::dynamic_pointer_cast<x3d::nodes::Group>(
        roundtrip.scene.protoDeclarations[0]->body.nodes.front());
    REQUIRE((replay && replay->getChildren().size() == 3));
    REQUIRE((replay->getChildren()[0]->getDEF() == "B"));
    REQUIRE((replay->getChildren()[1]->getDEF() == "C"));
    REQUIRE((replay->getChildren()[2]->getDEF() == "A"));
  }
}

TEST_CASE("repeated node field json round trip test") {
  const char *xml =
      "<X3D version='4.0'><Scene><ProtoDeclare name='P'><ProtoBody><Group>"
      "<Group/><MetadataString containerField='metadata'/>"
      "<Group/></Group></ProtoBody></ProtoDeclare></Scene></X3D>";
  auto doc = x3d::codec::parseDocument(xml);
  auto parsed = x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(doc),
                                          x3d::codec::Encoding::JSON);
  auto group = std::dynamic_pointer_cast<x3d::nodes::Group>(
      parsed.scene.protoDeclarations.at(0)->body.nodes.at(0));
  REQUIRE((group && group->getChildren().size() == 2));
  REQUIRE((group->getMetadata() && group->getMetadata()->nodeTypeName() == "MetadataString"));
}

TEST_CASE("interface default contained proto test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Outer'><ProtoInterface><field name='parts' type='MFNode' accessType='inputOutput'>
<Group DEF='DefaultGroup'><ProtoDeclare name='Leaf'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>
<ProtoInstance name='Leaf'/><ProtoDeclare name='Unused'><ProtoBody><Box/></ProtoBody></ProtoDeclare>
</Group></field></ProtoInterface><ProtoBody><Group><IS><connect nodeField='children' protoField='parts'/></IS></Group></ProtoBody></ProtoDeclare>
<ProtoInstance name='Outer'/><ProtoInstance name='Outer'/></Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO Outer [ inputOutput MFNode parts [
  DEF DefaultGroup Group {
    PROTO Leaf [ ] { Shape { } }
    children [ Leaf { } ]
    PROTO Unused [ ] { Box { } }
  }
] ] { Group { children IS parts } }
Outer { }
Outer { }
)";
  auto check = [](const x3d::runtime::X3DDocument &doc) {
    REQUIRE((doc.scene.protoDeclarations.size() == 1));
    const auto &decl = *doc.scene.protoDeclarations[0];
    REQUIRE((decl.interface.size() == 1 && decl.interface[0].nodeDefault.size() == 1));
    auto owner = decl.interface[0].nodeDefault.front();
    auto entries = decl.body.nodeStatements.find(std::weak_ptr<x3d::nodes::X3DNode>(owner));
    REQUIRE((entries != decl.body.nodeStatements.end() && entries->second.size() == 3));
    REQUIRE((entries->second[0].kind == x3d::runtime::ProtoBodyStatement::Kind::Proto));
    REQUIRE((entries->second[1].kind == x3d::runtime::ProtoBodyStatement::Kind::Instance));
    REQUIRE((entries->second[2].kind == x3d::runtime::ProtoBodyStatement::Kind::Proto));
    REQUIRE((decl.body.nestedInstances.size() == 1));
    REQUIRE((decl.body.nestedInstances[0].parent.lock() == owner));
    REQUIRE((decl.body.nestedInstances[0].declaration == entries->second[0].proto));
    REQUIRE((doc.scene.protoInstances.size() == 2));
    REQUIRE((doc.scene.rootNodes.size() == 2));
    auto outerA = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[0]);
    auto outerB = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[1]);
    REQUIRE((outerA && outerB && outerA != outerB));
    REQUIRE((outerA->getChildren().size() == 1 && outerB->getChildren().size() == 1));
    auto defaultA = std::dynamic_pointer_cast<x3d::nodes::Group>(outerA->getChildren()[0]);
    auto defaultB = std::dynamic_pointer_cast<x3d::nodes::Group>(outerB->getChildren()[0]);
    REQUIRE((defaultA && defaultB && defaultA != defaultB));
    REQUIRE((defaultA->getChildren().size() == 1 && defaultB->getChildren().size() == 1));
    REQUIRE((defaultA->getChildren()[0]->nodeTypeName() == "Shape"));
    REQUIRE((defaultB->getChildren()[0]->nodeTypeName() == "Shape"));
    REQUIRE((defaultA->getChildren()[0] != defaultB->getChildren()[0]));
  };
  auto original = x3d::codec::parseDocument(xml);
  check(original);
  check(x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML));
  struct Output { x3d::codec::Encoding encoding; std::string text; } outputs[] = {
      {x3d::codec::Encoding::XML, x3d::codec::XmlWriter().writeDocument(original)},
      {x3d::codec::Encoding::XML, x3d::codec::CanonicalXmlWriter().writeDocument(original)},
      {x3d::codec::Encoding::ClassicVRML, x3d::codec::VrmlWriter().writeDocument(original)},
      {x3d::codec::Encoding::JSON, x3d::codec::JsonWriter().writeDocument(original)},
  };
  for (const auto &output : outputs)
    check(x3d::codec::parseDocument(output.text, output.encoding));
}

TEST_CASE("sf node default contained proto test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Outer'><ProtoInterface><field name='proxy' type='SFNode' accessType='inputOutput'>
<Group><ProtoDeclare name='Leaf'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>
<ProtoInstance name='Leaf'/></Group></field></ProtoInterface>
<ProtoBody><Collision><IS><connect nodeField='proxy' protoField='proxy'/></IS></Collision></ProtoBody>
</ProtoDeclare></Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO Outer [ inputOutput SFNode proxy Group {
  PROTO Leaf [ ] { Shape { } }
  children [ Leaf { } ]
} ] { Collision { proxy IS proxy } }
)";
  auto check = [](const x3d::runtime::X3DDocument &doc) {
    REQUIRE((doc.scene.protoDeclarations.size() == 1));
    const auto &decl = *doc.scene.protoDeclarations[0];
    REQUIRE((decl.interface.size() == 1 && decl.interface[0].nodeDefault.size() == 1));
    auto owner = decl.interface[0].nodeDefault.front();
    auto entries = decl.body.nodeStatements.find(std::weak_ptr<x3d::nodes::X3DNode>(owner));
    REQUIRE((entries != decl.body.nodeStatements.end() && entries->second.size() == 2));
    REQUIRE((entries->second[0].kind == x3d::runtime::ProtoBodyStatement::Kind::Proto));
    REQUIRE((entries->second[1].kind == x3d::runtime::ProtoBodyStatement::Kind::Instance));
    REQUIRE((decl.body.nestedInstances.size() == 1));
    REQUIRE((decl.body.nestedInstances[0].parent.lock() == owner));
    REQUIRE((decl.body.nestedInstances[0].declaration == entries->second[0].proto));
  };
  auto original = x3d::codec::parseDocument(xml);
  check(original);
  check(x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::CanonicalXmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(original),
                                   x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(original),
                                   x3d::codec::Encoding::JSON));
}

TEST_CASE("direct default instance test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Group><Shape/></Group></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='parts' type='MFNode' accessType='inputOutput'>
<ProtoInstance name='Leaf' DEF='Shared'/><Group USE='Shared'/><Shape/></field>
<field name='single' type='SFNode' accessType='initializeOnly'><Group USE='Shared'/></field>
</ProtoInterface><ProtoBody>
<Group><IS><connect nodeField='children' protoField='parts'/></IS></Group>
<Group USE='Shared'/></ProtoBody></ProtoDeclare>
<ProtoInstance name='Outer'/><ProtoInstance name='Outer'/>
</Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO Leaf [ ] { Group { children [ Shape { } ] } }
PROTO Outer [
  inputOutput MFNode parts [ DEF Shared Leaf { } USE Shared Shape { } ]
  initializeOnly SFNode single USE Shared
] { Group { children IS parts } USE Shared }
Outer { }
Outer { }
)";
  auto check = [](const x3d::runtime::X3DDocument &doc) {
    REQUIRE((doc.scene.protoDeclarations.size() == 2));
    const auto &outer = *doc.scene.protoDeclarations[1];
    REQUIRE((outer.interface.size() == 2));
    REQUIRE((outer.interface[0].nodeDefault.size() == 3));
    auto source = outer.interface[0].nodeDefault[0];
    auto wrapper = std::dynamic_pointer_cast<x3d::runtime::ProtoInstanceTemplate>(source);
    REQUIRE((wrapper && wrapper->instance.name == "Leaf"));
    REQUIRE((source->getDEF() == "Shared"));
    REQUIRE((outer.interface[0].nodeDefault[1] == source));
    REQUIRE((outer.interface[0].nodeDefault[2]->nodeTypeName() == "Shape"));
    REQUIRE((outer.interface[1].nodeDefault.size() == 1));
    REQUIRE((outer.interface[1].nodeDefault[0] == source));
    REQUIRE((outer.body.nestedInstances.empty()));
    REQUIRE((outer.body.nodes.size() == 2 && outer.body.nodes[1] == source));
    REQUIRE((outer.body.orderedStatements().size() == 2));
    REQUIRE((doc.scene.rootNodes.size() == 2));
    auto a = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[0]);
    auto b = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[1]);
    REQUIRE((a && b && a != b));
    REQUIRE((a->getChildren().size() == 3 && b->getChildren().size() == 3));
    REQUIRE((a->getChildren()[0] && b->getChildren()[0]));
    REQUIRE((a->getChildren()[0]->nodeTypeName() == "Group"));
    REQUIRE((a->getChildren()[0] == a->getChildren()[1]));
    REQUIRE((b->getChildren()[0] == b->getChildren()[1]));
    REQUIRE((a->getChildren()[0] != b->getChildren()[0]));
    REQUIRE((a->getChildren()[2]->nodeTypeName() == "Shape"));
    REQUIRE((doc.scene.protoPeerNodes.size() == 2));
    REQUIRE((doc.scene.protoPeerNodes[0] == a->getChildren()[0]));
    REQUIRE((doc.scene.protoPeerNodes[1] == b->getChildren()[0]));
    REQUIRE((doc.protoWarnings.empty()));
  };
  auto original = x3d::codec::parseDocument(xml);
  check(original);
  check(x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::CanonicalXmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(original),
                                  x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(original),
                                  x3d::codec::Encoding::JSON));

  const char *sfXml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='proxy' type='SFNode' accessType='initializeOnly'><ProtoInstance name='Leaf'/></field>
</ProtoInterface><ProtoBody><Collision><IS><connect nodeField='proxy' protoField='proxy'/></IS>
</Collision></ProtoBody></ProtoDeclare><ProtoInstance name='Outer'/><ProtoInstance name='Outer'/>
</Scene></X3D>)";
  auto sf = x3d::codec::parseDocument(sfXml);
  REQUIRE((sf.scene.rootNodes.size() == 2));
  auto first = std::dynamic_pointer_cast<x3d::nodes::Collision>(sf.scene.rootNodes[0]);
  auto second = std::dynamic_pointer_cast<x3d::nodes::Collision>(sf.scene.rootNodes[1]);
  REQUIRE((first && second && first->getProxy() && second->getProxy()));
  REQUIRE((first->getProxy()->nodeTypeName() == "Group"));
  REQUIRE((first->getProxy() != second->getProxy()));
  REQUIRE((sf.scene.protoPeerNodes.empty()));
  REQUIRE((sf.protoWarnings.empty()));
}

TEST_CASE("unresolved direct default round trip test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ExternProtoDeclare name='Remote' url='"missing.x3d#Remote"'/>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='items' type='MFNode' accessType='inputOutput'>
<Shape/><ProtoInstance name='Remote'/></field></ProtoInterface>
<ProtoBody><Group><IS><connect nodeField='children' protoField='items'/></IS>
</Group></ProtoBody></ProtoDeclare><ProtoInstance name='Outer'/>
</Scene></X3D>)";
  int resolves = 0;
  auto resolver = [&resolves](const std::vector<std::string> &,
                             const std::string &) -> std::shared_ptr<x3d::runtime::ProtoDeclaration> {
    ++resolves;
    return nullptr;
  };
  auto doc = x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML, "", resolver);
  REQUIRE((resolves == 1));
  REQUIRE((doc.protoWarnings.size() == 1));
  REQUIRE((doc.protoWarnings[0].kind == x3d::runtime::ProtoWarning::Kind::UnresolvedExtern));
  REQUIRE((doc.scene.rootNodes.size() == 1));
  auto body = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[0]);
  REQUIRE((body && body->getChildren().size() == 2));
  REQUIRE((body->getChildren()[0]->nodeTypeName() == "Shape"));
  REQUIRE((!body->getChildren()[1]));
  auto source = std::dynamic_pointer_cast<x3d::runtime::ProtoInstanceTemplate>(
      doc.scene.protoDeclarations[0]->interface[0].nodeDefault[1]);
  REQUIRE((source && source->instance.externDeclaration));

  auto output = x3d::codec::XmlWriter().writeDocument(doc);
  auto again = x3d::codec::parseDocument(output, x3d::codec::Encoding::XML, "", resolver);
  REQUIRE((again.scene.protoDeclarations.size() == 1));
  const auto &defaultNodes = again.scene.protoDeclarations[0]->interface[0].nodeDefault;
  REQUIRE((defaultNodes.size() == 2));
  auto retained = std::dynamic_pointer_cast<x3d::runtime::ProtoInstanceTemplate>(defaultNodes[1]);
  REQUIRE((retained && retained->instance.name == "Remote"));
  REQUIRE((retained->instance.externDeclaration));
}

TEST_CASE("direct default instance is forward test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoInterface>
<field name='items' type='MFNode' accessType='inputOutput'/></ProtoInterface>
<ProtoBody><Group><IS><connect nodeField='children' protoField='items'/></IS></Group>
</ProtoBody></ProtoDeclare>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='supplied' type='MFNode' accessType='inputOutput'><Shape/></field>
<field name='proxy' type='SFNode' accessType='initializeOnly'>
<ProtoInstance name='Leaf'><IS><connect nodeField='items' protoField='supplied'/></IS>
</ProtoInstance></field></ProtoInterface>
<ProtoBody><Collision><IS><connect nodeField='proxy' protoField='proxy'/></IS>
</Collision></ProtoBody></ProtoDeclare>
<ProtoInstance name='Outer'><fieldValue name='supplied'><Shape DEF='Override'/></fieldValue>
</ProtoInstance></Scene></X3D>)";
  auto doc = x3d::codec::parseDocument(xml);
  REQUIRE((doc.scene.rootNodes.size() == 1));
  REQUIRE((doc.scene.protoInstances.size() == 1));
  const auto &caller = doc.scene.protoInstances[0].fieldValues[0].nodeValue;
  REQUIRE((caller.size() == 1));
  auto outer = std::dynamic_pointer_cast<x3d::nodes::Collision>(doc.scene.rootNodes[0]);
  REQUIRE((outer && outer->getProxy()));
  auto inner = std::dynamic_pointer_cast<x3d::nodes::Group>(outer->getProxy());
  REQUIRE((inner && inner->getChildren().size() == 1));
  REQUIRE((inner->getChildren()[0] == caller[0]));
  REQUIRE((doc.protoWarnings.empty()));
}

TEST_CASE("instance node value root test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Holder'><ProtoInterface>
<field name='payload' type='SFNode' accessType='initializeOnly'/></ProtoInterface>
<ProtoBody><Collision><IS><connect nodeField='proxy' protoField='payload'/></IS>
</Collision></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='value' type='SFNode' accessType='initializeOnly'/></ProtoInterface>
<ProtoBody><Collision><IS><connect nodeField='proxy' protoField='value'/></IS>
</Collision></ProtoBody></ProtoDeclare>
<ProtoInstance name='Outer'><fieldValue name='value'><ProtoInstance name='Holder'>
<fieldValue name='payload'><ProtoInstance name='Leaf'/></fieldValue>
</ProtoInstance></fieldValue></ProtoInstance></Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO Leaf [ ] { Shape { } }
PROTO Holder [ initializeOnly SFNode payload NULL ] { Collision { proxy IS payload } }
PROTO Outer [ initializeOnly SFNode value NULL ] { Collision { proxy IS value } }
Outer { value Holder { payload Leaf { } } }
)";
  auto check = [](const x3d::runtime::X3DDocument &doc) {
    REQUIRE((doc.scene.protoDeclarations.size() == 3));
    REQUIRE((doc.scene.protoInstances.size() == 1));
    REQUIRE((doc.scene.rootNodes.size() == 1));
    const auto &outerValue = doc.scene.protoInstances[0].fieldValues;
    REQUIRE((outerValue.size() == 1 && outerValue[0].nodeValue.size() == 1));
    auto first = std::dynamic_pointer_cast<x3d::nodes::Collision>(doc.scene.rootNodes[0]);
    REQUIRE((first && first->getProxy()));
    auto second = std::dynamic_pointer_cast<x3d::nodes::Collision>(first->getProxy());
    REQUIRE((second && second->getProxy()));
    REQUIRE((outerValue[0].nodeValue[0] == second));
    auto holderSource = doc.scene.expandedSources.find(second.get());
    REQUIRE((holderSource != doc.scene.expandedSources.end()));
    REQUIRE((holderSource->second.name == "Holder"));
    REQUIRE((holderSource->second.fieldValues.size() == 1));
    REQUIRE((holderSource->second.fieldValues[0].nodeValue.at(0) == second->getProxy()));
    auto leafSource = doc.scene.expandedSources.find(second->getProxy().get());
    REQUIRE((leafSource != doc.scene.expandedSources.end()));
    REQUIRE((leafSource->second.name == "Leaf"));
    REQUIRE((second->getProxy()->nodeTypeName() == "Shape"));
    REQUIRE((doc.scene.protoPeerNodes.empty()));
    REQUIRE((doc.protoWarnings.empty()));
  };
  auto original = x3d::codec::parseDocument(xml);
  check(original);
  check(x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::CanonicalXmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(original),
                                  x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(original),
                                  x3d::codec::Encoding::JSON));
}

TEST_CASE("instance node value mixed test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='items' type='MFNode' accessType='initializeOnly'/></ProtoInterface>
<ProtoBody><Group><IS><connect nodeField='children' protoField='items'/></IS>
</Group></ProtoBody></ProtoDeclare>
<ProtoInstance name='Outer'><fieldValue name='items'><Shape DEF='A'/>
<ProtoInstance name='Leaf'/><Group><ProtoInstance name='Leaf'/></Group>
<Shape DEF='B'/></fieldValue></ProtoInstance></Scene></X3D>)";
  auto check = [](const x3d::runtime::X3DDocument &doc) {
    REQUIRE((doc.scene.protoInstances.size() == 1));
    const auto &value = doc.scene.protoInstances[0].fieldValues[0].nodeValue;
    REQUIRE((value.size() == 4));
    REQUIRE((value[0]->nodeTypeName() == "Shape"));
    REQUIRE((value[1]->nodeTypeName() == "Shape"));
    auto directSource = doc.scene.expandedSources.find(value[1].get());
    REQUIRE((directSource != doc.scene.expandedSources.end()));
    REQUIRE((directSource->second.name == "Leaf"));
    auto sourceGroup = std::dynamic_pointer_cast<x3d::nodes::Group>(value[2]);
    REQUIRE((sourceGroup && sourceGroup->getChildren().size() == 1));
    REQUIRE((sourceGroup->getChildren()[0]->nodeTypeName() == "Shape"));
    auto containedSource = doc.scene.expandedSources.find(sourceGroup->getChildren()[0].get());
    REQUIRE((containedSource != doc.scene.expandedSources.end()));
    REQUIRE((containedSource->second.name == "Leaf"));
    REQUIRE((value[3]->nodeTypeName() == "Shape"));
    REQUIRE((doc.scene.rootNodes.size() == 1));
    auto root = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[0]);
    REQUIRE((root && root->getChildren().size() == 4));
    REQUIRE((root->getChildren()[0] == value[0]));
    REQUIRE((root->getChildren()[1] == value[1]));
    REQUIRE((root->getChildren()[2] == value[2]));
    REQUIRE((root->getChildren()[3] == value[3]));
    REQUIRE((sourceGroup->getChildren()[0]->nodeTypeName() == "Shape"));
    REQUIRE((doc.scene.protoPeerNodes.empty()));
    REQUIRE((doc.protoWarnings.empty()));
  };
  auto original = x3d::codec::parseDocument(xml);
  check(original);
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::CanonicalXmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(original),
                                  x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(original),
                                  x3d::codec::Encoding::JSON));
}

TEST_CASE("instance node value shared caller test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='items' type='MFNode' accessType='initializeOnly'>
<Group><ProtoInstance name='Leaf'/></Group></field></ProtoInterface>
<ProtoBody><Group><IS><connect nodeField='children' protoField='items'/></IS>
</Group></ProtoBody></ProtoDeclare>
<ProtoInstance name='Outer' DEF='O1'><fieldValue name='items'>
<Group DEF='SharedParent'><ProtoInstance name='Leaf'/></Group>
<ProtoInstance name='Leaf' DEF='Direct'/></fieldValue></ProtoInstance>
<ProtoInstance name='Outer' DEF='O2'><fieldValue name='items'>
<Group USE='SharedParent'/><ProtoInstance USE='Direct'/></fieldValue></ProtoInstance>
<Group USE='SharedParent'/><ProtoInstance USE='Direct'/>
<ProtoInstance name='Outer' DEF='O3'/>
<ProtoInstance name='Outer' DEF='O4'/>
</Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO Leaf [ ] { Shape { } }
PROTO Outer [ initializeOnly MFNode items [ Group { children [ Leaf { } ] } ] ]
{ Group { children IS items } }
DEF O1 Outer { items [ DEF SharedParent Group { children [ Leaf { } ] }
                DEF Direct Leaf { } ] }
DEF O2 Outer { items [ USE SharedParent USE Direct ] }
USE SharedParent
USE Direct
DEF O3 Outer { }
DEF O4 Outer { }
)";
  auto check = [](const x3d::runtime::X3DDocument &doc) {
    std::vector<const x3d::runtime::ProtoInstance *> outerInstances;
    for (const auto &instance : doc.scene.protoInstances) {
      if (instance.name == "Outer") outerInstances.push_back(&instance);
      else if (!instance.parent.lock())
        REQUIRE((instance.name == "Leaf" && instance.DEF == "Direct"));
    }
    REQUIRE((outerInstances.size() == 4));
    REQUIRE((doc.scene.rootNodes.size() == 6));
    auto first = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("O1"));
    auto second = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("O2"));
    auto third = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("O3"));
    auto fourth = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.resolve("O4"));
    REQUIRE((first && second && third && fourth));
    REQUIRE((first->getChildren().size() == 2 && second->getChildren().size() == 2));
    auto callerParent = std::dynamic_pointer_cast<x3d::nodes::Group>(first->getChildren()[0]);
    REQUIRE((callerParent && callerParent->getChildren().size() == 1));
    REQUIRE((callerParent->getChildren()[0]->nodeTypeName() == "Shape"));
    REQUIRE((second->getChildren()[0] == callerParent));
    REQUIRE((std::find(doc.scene.rootNodes.begin(), doc.scene.rootNodes.end(),
                     callerParent) != doc.scene.rootNodes.end()));
    REQUIRE((first->getChildren()[1]->nodeTypeName() == "Shape"));
    REQUIRE((second->getChildren()[1] == first->getChildren()[1]));
    REQUIRE((std::find(doc.scene.rootNodes.begin(), doc.scene.rootNodes.end(),
                     first->getChildren()[1]) != doc.scene.rootNodes.end()));
    const auto &firstValues = outerInstances[0]->fieldValues[0].nodeValue;
    const auto &secondValues = outerInstances[1]->fieldValues[0].nodeValue;
    REQUIRE((firstValues.size() == 2 && secondValues.size() == 2));
    REQUIRE((firstValues[0] == callerParent && secondValues[0] == callerParent));
    REQUIRE((firstValues[1] == secondValues[1]));
    REQUIRE((third->getChildren().size() == 1 && fourth->getChildren().size() == 1));
    auto defaultA = std::dynamic_pointer_cast<x3d::nodes::Group>(third->getChildren()[0]);
    auto defaultB = std::dynamic_pointer_cast<x3d::nodes::Group>(fourth->getChildren()[0]);
    REQUIRE((defaultA && defaultB && defaultA != defaultB));
    REQUIRE((defaultA->getChildren().size() == 1 && defaultB->getChildren().size() == 1));
    REQUIRE((defaultA->getChildren()[0]->nodeTypeName() == "Shape"));
    REQUIRE((defaultB->getChildren()[0]->nodeTypeName() == "Shape"));
    REQUIRE((defaultA->getChildren()[0] != defaultB->getChildren()[0]));
    REQUIRE((doc.scene.protoPeerNodes.empty()));
    REQUIRE((doc.protoWarnings.empty()));
  };
  auto original = x3d::codec::parseDocument(xml);
  check(original);
  check(x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML));
  auto xmlOutput = x3d::codec::XmlWriter().writeDocument(original);
  check(x3d::codec::parseDocument(xmlOutput));
  check(x3d::codec::parseDocument(x3d::codec::CanonicalXmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(original),
                                  x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(original),
                                  x3d::codec::Encoding::JSON));
}

TEST_CASE("unresolved instance node value test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ExternProtoDeclare name='Remote' url='"missing.x3d#Remote"'/>
<ProtoDeclare name='Outer'><ProtoInterface>
<field name='items' type='MFNode' accessType='initializeOnly'/></ProtoInterface>
<ProtoBody><Group><IS><connect nodeField='children' protoField='items'/></IS>
</Group></ProtoBody></ProtoDeclare>
<ProtoInstance name='Outer'><fieldValue name='items'><Shape/>
<ProtoInstance name='Remote'/></fieldValue></ProtoInstance></Scene></X3D>)";
  int resolves = 0;
  auto resolver = [&resolves](const std::vector<std::string> &,
                             const std::string &) -> std::shared_ptr<x3d::runtime::ProtoDeclaration> {
    ++resolves;
    return nullptr;
  };
  auto parse = [&](const std::string &text, x3d::codec::Encoding encoding) {
    auto doc = x3d::codec::parseDocument(text, encoding, "", resolver);
    REQUIRE((resolves == 1));
    resolves = 0;
    REQUIRE((doc.scene.protoInstances.size() == 1));
    REQUIRE((doc.scene.rootNodes.size() == 1));
    const auto &sources = doc.scene.protoInstances[0].fieldValues[0].nodeValue;
    REQUIRE((sources.size() == 2));
    auto source = std::dynamic_pointer_cast<x3d::runtime::ProtoInstanceTemplate>(sources[1]);
    REQUIRE((source && source->instance.name == "Remote"));
    REQUIRE((source->instance.externDeclaration));
    auto root = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[0]);
    REQUIRE((root && root->getChildren().size() == 2));
    REQUIRE((root->getChildren()[0] == sources[0]));
    REQUIRE((root->getChildren()[1] == source));
    REQUIRE((doc.protoWarnings.size() == 1));
    REQUIRE((doc.protoWarnings[0].kind == x3d::runtime::ProtoWarning::Kind::UnresolvedExtern));
    return doc;
  };
  auto original = parse(xml, x3d::codec::Encoding::XML);
  parse(x3d::codec::XmlWriter().writeDocument(original), x3d::codec::Encoding::XML);
  parse(x3d::codec::CanonicalXmlWriter().writeDocument(original), x3d::codec::Encoding::XML);
  parse(x3d::codec::VrmlWriter().writeDocument(original), x3d::codec::Encoding::ClassicVRML);
  parse(x3d::codec::JsonWriter().writeDocument(original), x3d::codec::Encoding::JSON);
}

TEST_CASE("scene root proto order test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<ProtoInstance name='Leaf' DEF='First'/><Shape DEF='Middle'/>
<ProtoInstance name='Leaf' DEF='Last'/><ProtoInstance USE='First'/>
<ProtoInstance name='Leaf'/></Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO Leaf [ ] { Group { } }
DEF First Leaf { }
DEF Middle Shape { }
DEF Last Leaf { }
USE First
Leaf { }
)";
  auto check = [](const x3d::runtime::X3DDocument &doc) {
    const auto &roots = doc.scene.rootNodes;
    REQUIRE((roots.size() == 5));
    REQUIRE((roots[0]->nodeTypeName() == "Group" && roots[0]->getDEF() == "First"));
    REQUIRE((roots[1]->nodeTypeName() == "Shape" && roots[1]->getDEF() == "Middle"));
    REQUIRE((roots[2]->nodeTypeName() == "Group" && roots[2]->getDEF() == "Last"));
    REQUIRE((roots[3] == roots[0]));
    REQUIRE((roots[4]->nodeTypeName() == "Group" && roots[4]->getDEF().empty()));
    REQUIRE((roots[4] != roots[0] && roots[4] != roots[2]));
    REQUIRE((doc.protoWarnings.empty()));
  };
  auto original = x3d::codec::parseDocument(xml);
  check(original);
  check(x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::CanonicalXmlWriter().writeDocument(original)));
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(original),
                                  x3d::codec::Encoding::ClassicVRML));
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(original),
                                  x3d::codec::Encoding::JSON));

  auto raw = x3d::codec::XmlReader().readDocument(xml);
  REQUIRE((raw.scene.rootNodes.size() == 5));
  REQUIRE((std::dynamic_pointer_cast<x3d::runtime::ProtoInstanceTemplate>(
      raw.scene.rootNodes[0])));
  REQUIRE((raw.scene.rootNodes[3] == raw.scene.rootNodes[0]));
  REQUIRE((raw.scene.protoInstances[0].hasPlacementTemplate()));
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(raw)));
  auto rawClassic = x3d::codec::ClassicVrmlReader().readDocument(classic);
  REQUIRE((rawClassic.scene.rootNodes.size() == 5));
  REQUIRE((rawClassic.scene.rootNodes[3] == rawClassic.scene.rootNodes[0]));
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(rawClassic),
                                  x3d::codec::Encoding::ClassicVRML));
  auto rawJson = x3d::codec::JsonReader().readDocument(
      x3d::codec::JsonWriter().writeDocument(original));
  REQUIRE((rawJson.scene.rootNodes.size() == 5));
  REQUIRE((rawJson.scene.rootNodes[3] == rawJson.scene.rootNodes[0]));
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(rawJson),
                                  x3d::codec::Encoding::JSON));
}

TEST_CASE("unresolved root proto order test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ExternProtoDeclare name='Remote' url='"missing.x3d#Remote"'/>
<Shape DEF='Before'/><ProtoInstance name='Remote' DEF='Missing'/>
<Group DEF='After'/></Scene></X3D>)";
  auto check = [](const x3d::runtime::X3DDocument &doc) {
    REQUIRE((doc.scene.rootNodes.size() == 3));
    REQUIRE((doc.scene.rootNodes[0]->getDEF() == "Before"));
    auto inert = std::dynamic_pointer_cast<x3d::runtime::ProtoInstanceTemplate>(
        doc.scene.rootNodes[1]);
    REQUIRE((inert && inert->instance.name == "Remote"));
    REQUIRE((inert->getDEF() == "Missing"));
    REQUIRE((doc.scene.rootNodes[2]->getDEF() == "After"));
    REQUIRE((doc.protoWarnings.size() == 1));
    REQUIRE((doc.protoWarnings[0].kind == x3d::runtime::ProtoWarning::Kind::UnresolvedExtern));
  };
  int resolves = 0;
  auto resolver = [&resolves](const std::vector<std::string> &,
                             const std::string &) -> std::shared_ptr<x3d::runtime::ProtoDeclaration> {
    ++resolves;
    return nullptr;
  };
  auto parse = [&](const std::string &text, x3d::codec::Encoding encoding) {
    resolves = 0;
    auto doc = x3d::codec::parseDocument(text, encoding, "", resolver);
    REQUIRE((resolves == 1));
    check(doc);
    return doc;
  };
  auto original = parse(xml, x3d::codec::Encoding::XML);
  parse(x3d::codec::XmlWriter().writeDocument(original), x3d::codec::Encoding::XML);
  parse(x3d::codec::CanonicalXmlWriter().writeDocument(original), x3d::codec::Encoding::XML);
  parse(x3d::codec::VrmlWriter().writeDocument(original), x3d::codec::Encoding::ClassicVRML);
  parse(x3d::codec::JsonWriter().writeDocument(original), x3d::codec::Encoding::JSON);
  const char *childXml = R"(<X3D version='4.0'><Scene>
<ExternProtoDeclare name='Remote' url='"missing.x3d#Remote"'/>
<Group DEF='Parent'><Shape DEF='Before'/>
<ProtoInstance name='Remote' DEF='Missing'/><Group DEF='After'/>
</Group></Scene></X3D>)";
  auto parseChild = [&](const std::string &text, x3d::codec::Encoding encoding) {
    resolves = 0;
    auto doc = x3d::codec::parseDocument(text, encoding, "", resolver);
    REQUIRE((resolves == 1));
    REQUIRE((doc.scene.rootNodes.size() == 1));
    auto parent = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[0]);
    REQUIRE((parent && parent->getChildren().size() == 3));
    REQUIRE((parent->getChildren()[0]->getDEF() == "Before"));
    auto inert = std::dynamic_pointer_cast<x3d::runtime::ProtoInstanceTemplate>(
        parent->getChildren()[1]);
    REQUIRE((inert && inert->instance.name == "Remote" && inert->getDEF() == "Missing"));
    REQUIRE((parent->getChildren()[2]->getDEF() == "After"));
    REQUIRE((doc.protoWarnings.size() == 1));
    REQUIRE((doc.protoWarnings[0].kind == x3d::runtime::ProtoWarning::Kind::UnresolvedExtern));
    return doc;
  };
  auto child = parseChild(childXml, x3d::codec::Encoding::XML);
  parseChild(x3d::codec::XmlWriter().writeDocument(child), x3d::codec::Encoding::XML);
  parseChild(x3d::codec::CanonicalXmlWriter().writeDocument(child), x3d::codec::Encoding::XML);
  parseChild(x3d::codec::VrmlWriter().writeDocument(child), x3d::codec::Encoding::ClassicVRML);
  parseChild(x3d::codec::JsonWriter().writeDocument(child), x3d::codec::Encoding::JSON);
}

TEST_CASE("root proto mutation test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<ProtoDeclare name='Alt'><ProtoBody><Shape/></ProtoBody></ProtoDeclare>
<ProtoInstance name='Leaf'/><Shape DEF='Middle'/>
<ProtoInstance name='Leaf' DEF='Named'/></Scene></X3D>)";
  auto readRaw = [&] { return x3d::codec::XmlReader().readDocument(xml); };
  auto checkOrder = [](const x3d::runtime::X3DDocument &doc,
                       const std::vector<std::string> &types) {
    REQUIRE((doc.scene.rootNodes.size() == types.size()));
    for (std::size_t i = 0; i < types.size(); ++i)
      REQUIRE((doc.scene.rootNodes[i]->nodeTypeName() == types[i]));
  };

  auto reordered = readRaw();
  std::swap(reordered.scene.rootNodes[0], reordered.scene.rootNodes[2]);
  auto reorderedWrite = x3d::codec::XmlWriter().writeDocument(reordered);
  auto reorderedParsed = x3d::codec::parseDocument(reorderedWrite);
  checkOrder(reorderedParsed, {"Group", "Shape", "Group"});
  REQUIRE((reorderedParsed.scene.rootNodes[0]->getDEF() == "Named"));
  REQUIRE((reorderedParsed.scene.rootNodes[2]->getDEF().empty()));
  std::vector<x3d::runtime::ProtoWarning> warnings;
  x3d::runtime::expandScene(reordered.scene, x3d::codec::noopProtoResolver, "", warnings);
  checkOrder(reordered, {"Group", "Shape", "Group"});
  REQUIRE((reordered.scene.rootNodes[0]->getDEF() == "Named"));
  REQUIRE((warnings.empty()));

  auto unnamedRemoved = readRaw();
  auto unnamedSlot = unnamedRemoved.scene.protoInstances[0].placementTemplate;
  unnamedRemoved.scene.rootNodes.erase(unnamedRemoved.scene.rootNodes.begin());
  REQUIRE((unnamedSlot.expired()));
  auto unnamedWrite = x3d::codec::XmlWriter().writeDocument(unnamedRemoved);
  auto unnamedParsed = x3d::codec::parseDocument(unnamedWrite);
  checkOrder(unnamedParsed, {"Shape", "Group"});
  warnings.clear();
  x3d::runtime::expandScene(unnamedRemoved.scene, x3d::codec::noopProtoResolver,
                            "", warnings);
  checkOrder(unnamedRemoved, {"Shape", "Group"});
  REQUIRE((warnings.empty()));

  auto namedRemoved = readRaw();
  namedRemoved.scene.rootNodes.pop_back();
  auto namedWrite = x3d::codec::XmlWriter().writeDocument(namedRemoved);
  auto namedParsed = x3d::codec::parseDocument(namedWrite);
  checkOrder(namedParsed, {"Group", "Shape"});
  warnings.clear();
  x3d::runtime::expandScene(namedRemoved.scene, x3d::codec::noopProtoResolver,
                            "", warnings);
  checkOrder(namedRemoved, {"Group", "Shape"});
  REQUIRE((warnings.empty()));

  auto changed = readRaw();
  changed.scene.protoInstances[0].name = "Alt";
  changed.scene.protoInstances[0].declaration = changed.scene.findProto("Alt");
  auto namedRecord = std::find_if(changed.scene.protoInstances.begin(),
                                  changed.scene.protoInstances.end(),
                                  [](const x3d::runtime::ProtoInstance &instance) {
                                    return instance.DEF == "Named";
                                  });
  REQUIRE((namedRecord != changed.scene.protoInstances.end()));
  namedRecord->DEF = "Renamed";
  auto changedWrite = x3d::codec::XmlWriter().writeDocument(changed);
  auto changedParsed = x3d::codec::parseDocument(changedWrite);
  checkOrder(changedParsed, {"Shape", "Shape", "Group"});
  REQUIRE((changedParsed.scene.rootNodes[2]->getDEF() == "Renamed"));
  warnings.clear();
  x3d::runtime::expandScene(changed.scene, x3d::codec::noopProtoResolver, "", warnings);
  checkOrder(changed, {"Shape", "Shape", "Group"});
  REQUIRE((changed.scene.rootNodes[2]->getDEF() == "Renamed"));
  REQUIRE((changed.scene.resolve("Renamed") == changed.scene.rootNodes[2]));
  REQUIRE((!changed.scene.resolve("Named")));
  REQUIRE((warnings.empty()));
}

TEST_CASE("scene child proto order test") {
  const char *xml = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='Leaf'><ProtoBody><Group/></ProtoBody></ProtoDeclare>
<Group DEF='Parent'><ProtoInstance name='Leaf' DEF='First'/><Shape/>
<ProtoInstance name='Leaf' DEF='Last'/><ProtoInstance USE='First'/>
<ProtoInstance name='Leaf'/></Group></Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO Leaf [ ] { Group { } }
DEF Parent Group { children [ DEF First Leaf { } Shape { }
  DEF Last Leaf { } USE First Leaf { } ] }
)";
  auto check = [](const x3d::runtime::X3DDocument &doc, bool hasUnnamed) {
    REQUIRE((doc.scene.rootNodes.size() == 1));
    auto parent = std::dynamic_pointer_cast<x3d::nodes::Group>(doc.scene.rootNodes[0]);
    REQUIRE((parent && parent->getDEF() == "Parent"));
    const auto &children = parent->getChildren();
    REQUIRE((children.size() == (hasUnnamed ? 5u : 4u)));
    REQUIRE((children[0]->nodeTypeName() == "Group" && children[0]->getDEF() == "First"));
    REQUIRE((children[1]->nodeTypeName() == "Shape"));
    REQUIRE((children[2]->nodeTypeName() == "Group" && children[2]->getDEF() == "Last"));
    REQUIRE((children[3] == children[0]));
    if (hasUnnamed) {
      REQUIRE((children[4]->nodeTypeName() == "Group"));
      REQUIRE((children[4]->getDEF().empty()));
    }
    REQUIRE((doc.protoWarnings.empty()));
  };
  auto original = x3d::codec::parseDocument(xml);
  check(original, true);
  check(x3d::codec::parseDocument(classic, x3d::codec::Encoding::ClassicVRML), true);
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(original)), true);
  check(x3d::codec::parseDocument(x3d::codec::CanonicalXmlWriter().writeDocument(original)), true);
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(original),
                                  x3d::codec::Encoding::ClassicVRML), true);
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(original),
                                  x3d::codec::Encoding::JSON), true);

  auto raw = x3d::codec::XmlReader().readDocument(xml);
  auto rawParent = std::dynamic_pointer_cast<x3d::nodes::Group>(raw.scene.rootNodes[0]);
  REQUIRE((rawParent && rawParent->getChildren().size() == 5));
  REQUIRE((std::dynamic_pointer_cast<x3d::runtime::ProtoInstanceTemplate>(
      rawParent->getChildren()[0])));
  REQUIRE((rawParent->getChildren()[3] == rawParent->getChildren()[0]));
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(raw)), true);
  auto rawClassic = x3d::codec::ClassicVrmlReader().readDocument(classic);
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(rawClassic),
                                  x3d::codec::Encoding::ClassicVRML), true);

  auto removed = x3d::codec::XmlReader().readDocument(xml);
  auto removedParent = std::dynamic_pointer_cast<x3d::nodes::Group>(removed.scene.rootNodes[0]);
  auto unnamedSlot = removed.scene.protoInstances.back().placementTemplate;
  auto children = removedParent->getChildren();
  children.pop_back();
  removedParent->setChildren(std::move(children));
  REQUIRE((unnamedSlot.expired()));
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(removed)), false);
  std::vector<x3d::runtime::ProtoWarning> warnings;
  x3d::runtime::expandScene(removed.scene, x3d::codec::noopProtoResolver, "", warnings);
  check(removed, false);
  REQUIRE((warnings.empty()));
}

TEST_CASE("first proto viewpoint binds test") {
  const char *xmlProtoFirst = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='VP'><ProtoBody><Viewpoint/></ProtoBody></ProtoDeclare>
<ProtoInstance name='VP' DEF='First'/><Viewpoint DEF='Second'/></Scene></X3D>)";
  const char *xmlOrdinaryFirst = R"(<X3D version='4.0'><Scene>
<ProtoDeclare name='VP'><ProtoBody><Viewpoint/></ProtoBody></ProtoDeclare>
<Viewpoint DEF='Second'/><ProtoInstance name='VP' DEF='First'/></Scene></X3D>)";
  const char *classicProtoFirst = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO VP [ ] { Viewpoint { } }
DEF First VP { }
DEF Second Viewpoint { }
)";
  const char *classicOrdinaryFirst = R"(#X3D V4.0 utf8
PROFILE Immersive
PROTO VP [ ] { Viewpoint { } }
DEF Second Viewpoint { }
DEF First VP { }
)";
  // Core §7.2.2: the first encountered bindable, including a PROTO primary,
  // initially occupies the Viewpoint binding stack.
  auto check = [](x3d::runtime::X3DDocument doc, const std::string &expected) {
    REQUIRE((doc.scene.rootNodes.size() == 2));
    auto first = doc.scene.resolve("First");
    auto second = doc.scene.resolve("Second");
    REQUIRE((first && second));
    x3d::runtime::X3DExecutionContext context;
    context.buildSceneGraph(doc.scene);
    REQUIRE((context.boundViewpoint() == doc.scene.resolve(expected).get()));
    REQUIRE((doc.protoWarnings.empty()));
  };
  auto protoFirst = x3d::codec::parseDocument(xmlProtoFirst);
  check(protoFirst, "First");
  check(x3d::codec::parseDocument(xmlOrdinaryFirst), "Second");
  check(x3d::codec::parseDocument(classicProtoFirst, x3d::codec::Encoding::ClassicVRML),
        "First");
  check(x3d::codec::parseDocument(classicOrdinaryFirst, x3d::codec::Encoding::ClassicVRML),
        "Second");
  check(x3d::codec::parseDocument(x3d::codec::XmlWriter().writeDocument(protoFirst)), "First");
  check(x3d::codec::parseDocument(x3d::codec::CanonicalXmlWriter().writeDocument(protoFirst)),
        "First");
  check(x3d::codec::parseDocument(x3d::codec::VrmlWriter().writeDocument(protoFirst),
                                  x3d::codec::Encoding::ClassicVRML), "First");
  check(x3d::codec::parseDocument(x3d::codec::JsonWriter().writeDocument(protoFirst),
                                  x3d::codec::Encoding::JSON), "First");
}

TEST_CASE("a Script node field holds the expanded PROTO instance") {
  using x3d::codec::Encoding;
  const struct {
    Encoding encoding;
    const char *source;
  } cases[] = {
      {Encoding::XML, R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='P'><ProtoBody><Transform/></ProtoBody></ProtoDeclare>
        <ProtoDeclare name='Holder'><ProtoBody><Group>
          <Script><field name='held' type='SFNode' accessType='initializeOnly'><ProtoInstance name='P'/></field></Script>
        </Group></ProtoBody></ProtoDeclare>
        <ProtoInstance name='P' DEF='Shared'/>
        <Script DEF='S'>
          <field name='own' type='SFNode' accessType='initializeOnly'><ProtoInstance name='P'/></field>
          <field name='both' type='MFNode' accessType='inputOutput'>
            <ProtoInstance name='P' USE='Shared'/><ProtoInstance name='P'/></field>
        </Script>
        <ProtoInstance name='Holder' DEF='H'/>
      </Scene></X3D>)"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"ProtoDeclare":{"@name":"P","ProtoBody":{"-children":[{"Transform":{}}]}}},
        {"ProtoDeclare":{"@name":"Holder","ProtoBody":{"-children":[{"Group":{"-children":[
          {"Script":{"field":[{"@name":"held","@type":"SFNode","@accessType":"initializeOnly",
            "-children":[{"ProtoInstance":{"@name":"P"}}]}]}}]}}]}}},
        {"ProtoInstance":{"@name":"P","@DEF":"Shared"}},
        {"Script":{"@DEF":"S","field":[
          {"@name":"own","@type":"SFNode","@accessType":"initializeOnly","-children":[{"ProtoInstance":{"@name":"P"}}]},
          {"@name":"both","@type":"MFNode","@accessType":"inputOutput","-children":[
            {"ProtoInstance":{"@name":"P","@USE":"Shared"}},{"ProtoInstance":{"@name":"P"}}]}]}},
        {"ProtoInstance":{"@name":"Holder","@DEF":"H"}}
      ]}}})"},
      {Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Full
        PROTO P [] { Transform {} }
        PROTO Holder [] { Group { children Script { initializeOnly SFNode held P {} } } }
        DEF Shared P {}
        DEF S Script {
          initializeOnly SFNode own P {}
          inputOutput MFNode both [ USE Shared P {} ]
        }
        DEF H Holder {}
      )"},
  };
  const auto check = [](const x3d::runtime::X3DDocument &doc) {
    const auto &scene = doc.scene;
    const auto shared = scene.resolve("Shared");
    const auto script = scene.resolve("S");
    const auto holder = std::dynamic_pointer_cast<x3d::nodes::Group>(scene.resolve("H"));
    REQUIRE(shared);
    REQUIRE(script);
    REQUIRE(holder);
    CHECK(shared->nodeTypeName() == "Transform");
    const auto node = [&](const x3d::nodes::X3DNode &owner, const char *field) {
      const auto value = scene.authorFields->getValue(owner, field);
      const auto *held = std::any_cast<std::shared_ptr<x3d::nodes::X3DNode>>(&value);
      return held ? *held : nullptr;
    };
    const auto own = node(*script, "own");
    REQUIRE(own);
    CHECK(own->nodeTypeName() == "Transform");
    CHECK(own != shared);
    const auto value = scene.authorFields->getValue(*script, "both");
    const auto *both = std::any_cast<std::vector<std::shared_ptr<x3d::nodes::X3DNode>>>(&value);
    REQUIRE(both);
    REQUIRE(both->size() == 2);
    CHECK(both->front() == shared);
    REQUIRE(both->back());
    CHECK(both->back()->nodeTypeName() == "Transform");
    CHECK(both->back() != shared);
    REQUIRE(holder->getChildren().size() == 1);
    const auto held = node(*holder->getChildren().front(), "held");
    REQUIRE(held);
    CHECK(held->nodeTypeName() == "Transform");
    CHECK(scene.expandedSources.contains(own.get()));
  };
  for (const auto &entry : cases) {
    CAPTURE(static_cast<int>(entry.encoding));
    const auto doc = x3d::codec::parseDocument(entry.source, entry.encoding);
    check(doc);
    // The writers put the instances back, not their expanded bodies.
    const struct { Encoding encoding; std::string text; } written[] = {
        {Encoding::XML, x3d::codec::XmlWriter().writeDocument(doc)},
        {Encoding::JSON, x3d::codec::JsonWriter().writeDocument(doc)},
        {Encoding::ClassicVRML, x3d::codec::VrmlWriter().writeDocument(doc)}};
    for (const auto &output : written) {
      CAPTURE(static_cast<int>(output.encoding));
      CAPTURE(output.text);
      check(x3d::codec::parseDocument(output.text, output.encoding));
    }
  }
}
