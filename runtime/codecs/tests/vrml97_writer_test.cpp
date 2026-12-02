#include "Vrml97Reader.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"

#include <algorithm>

using namespace x3d;

namespace {

runtime::X3DDocument readVrml97(const std::string &text) {
  codec::Vrml97Reader reader;
  reader.setStrict(true);
  return reader.readDocument(text);
}

bool contains(const std::string &text, std::string_view token) {
  return text.find(token) != std::string::npos;
}

} // namespace

TEST_CASE("VRML97 writer round-trips a scene with animation and a Script prototype") {
  auto source = sdk::parseDocument(R"xml(
<X3D version='4.1' profile='Full'><Scene>
  <ExternProtoDeclare name='External' url='"part.wrl#Part" "fallback.wrl#Part"'>
    <field accessType='inputOutput' type='SFVec3f' name='position'/>
  </ExternProtoDeclare>
  <ProtoDeclare name='Drive'>
    <ProtoInterface>
      <field accessType='initializeOnly' type='SFFloat' name='gain' value='2'/>
      <field accessType='inputOnly' type='SFFloat' name='fraction'/>
      <field accessType='outputOnly' type='SFVec3f' name='position'/>
    </ProtoInterface>
    <ProtoBody>
      <Script directOutput='true' url='"driver.js"'>
        <field accessType='initializeOnly' type='SFFloat' name='gainValue'/>
        <field accessType='inputOnly' type='SFFloat' name='sample'/>
        <field accessType='outputOnly' type='SFVec3f' name='result'/>
        <IS>
          <connect nodeField='gainValue' protoField='gain'/>
          <connect nodeField='sample' protoField='fraction'/>
          <connect nodeField='result' protoField='position'/>
        </IS>
        <![CDATA[function sample(f) { result = new SFVec3f(gainValue * f, 0, 0); }]]>
      </Script>
    </ProtoBody>
  </ProtoDeclare>
  <Viewpoint DEF='Camera' description='Front' position='0 0 7'/>
  <Transform DEF='Target' translation='1 2 3'>
    <Shape DEF='Panel'>
      <Appearance><Material diffuseColor='0.5 0.25 1'/></Appearance>
      <IndexedFaceSet coordIndex='0 1 2 -1' solid='false'>
        <Coordinate point='0 0 0 1 0 0 0 1 0'/>
      </IndexedFaceSet>
    </Shape>
    <Shape USE='Panel'/>
  </Transform>
  <TimeSensor DEF='Clock' cycleInterval='3' loop='true'/>
  <PositionInterpolator DEF='Path' key='0 1' keyValue='0 0 0 1 2 3'/>
  <ProtoInstance name='Drive' DEF='Driver'>
    <fieldValue name='gain' value='3'/>
  </ProtoInstance>
  <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Path' toField='set_fraction'/>
  <ROUTE fromNode='Path' fromField='value_changed' toNode='Target' toField='translation'/>
  <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Driver' toField='fraction'/>
</Scene></X3D>)xml");

  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK(writer.warnings().empty());
  CHECK(text.starts_with("#VRML V2.0 utf8\n"));
  CHECK(contains(text, "EXTERNPROTO External [\n  exposedField SFVec3f position"));
  CHECK(contains(text, "field SFFloat gain 2"));
  CHECK(contains(text, "field SFFloat gainValue IS gain"));
  CHECK(contains(text, "eventIn SFFloat sample IS fraction"));
  CHECK(contains(text, "eventOut SFVec3f result IS position"));
  CHECK(contains(text, "javascript:function sample"));
  CHECK(contains(text, "\"driver.js\""));
  CHECK(contains(text, "ROUTE Path.value_changed TO Target.set_translation"));
  CHECK(contains(text, "USE Panel"));
  CHECK_FALSE(contains(text, "sourceCode"));
  CHECK_FALSE(contains(text, "PROFILE"));

  auto reparsed = readVrml97(text);
  const auto target = reparsed.scene.resolve("Target");
  REQUIRE(target);
  const auto *children = runtime::findField(*target, "children");
  REQUIRE(children);
  const auto panels = std::any_cast<core::MFNode>(children->get(*target));
  REQUIRE(panels.size() == 2);
  CHECK(panels[0] == panels[1]);
  REQUIRE(reparsed.scene.routes.size() == 3);
  CHECK(reparsed.scene.routes[0].from.lock() == reparsed.scene.resolve("Clock"));
  REQUIRE(reparsed.scene.protoDeclarations.size() == 1);
  CHECK(reparsed.scene.protoDeclarations[0]->body.isConnections.size() == 3);
  REQUIRE(reparsed.scene.externProtoDeclarations.size() == 1);
  CHECK(reparsed.scene.externProtoDeclarations[0]->url.size() == 2);
  CHECK(writer.writeDocument(reparsed) == text);
  CHECK(writer.warnings().empty());
}

TEST_CASE("VRML97 writer renames fields in values, IS connections and ROUTE endpoints") {
  const auto source = sdk::parseDocument(R"vrml(#X3D V4.1 utf8
PROFILE Full
PROTO Selector [ initializeOnly MFNode choices [] ] {
  Switch { children IS choices }
}
DEF L LOD { range [ 10 ] children [ Group {} Group {} ] }
DEF S Switch { whichChoice 0 children [ Group {} ] }
DEF C Collision { enabled FALSE }
DEF S2 Switch {}
ROUTE S.children_changed TO S2.set_children
)vrml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK(contains(text, "level ["));
  CHECK(contains(text, "choice ["));
  CHECK(contains(text, "choice IS choices"));
  CHECK(contains(text, "collide FALSE"));
  CHECK(contains(text, "ROUTE S.choice_changed TO S2.set_choice"));
  CHECK(writer.warnings().empty());

  auto reparsed = readVrml97(text);
  REQUIRE(reparsed.scene.routes.size() == 1);
  CHECK(reparsed.scene.routes.front().fromField == "children_changed");
  CHECK(reparsed.scene.routes.front().toField == "set_children");
  REQUIRE(reparsed.scene.protoDeclarations.size() == 1);
  CHECK(reparsed.scene.protoDeclarations.front()->body.isConnections.front().nodeField ==
        "children");
  CHECK(writer.writeDocument(reparsed) == text);
}

TEST_CASE("VRML97 writer omits unsupported content with typed warnings") {
  const auto source = sdk::parseDocument(R"xml(
<X3D version='4.1' profile='Full'>
  <head>
    <component name='CADGeometry' level='2'/>
    <meta name='title' content='Converted scene'/>
    <unit category='length' name='centimetre' conversionFactor='0.01'/>
  </head>
  <Scene>
    <StaticGroup DEF='Static'>
      <Shape DEF='Part'>
        <MetadataString name='label' value='"panel"'/>
        <NurbsPatchSurface DEF='Surface'/>
      </Shape>
      <CADAssembly DEF='Assembly'/>
      <CADAssembly USE='Assembly'/>
      <Viewpoint DEF='Camera' centerOfRotation='1 2 3'/>
    </StaticGroup>
    <MetadataSet DEF='SceneTags'/>
    <TimeSensor DEF='Clock' pauseTime='3'/>
    <ROUTE fromNode='Clock' fromField='isPaused' toNode='Camera' toField='set_bind'/>
  </Scene>
</X3D>)xml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK(contains(text, "DEF Static Group"));
  CHECK(contains(text, "geometry NULL"));
  for (const auto *token : {"CADAssembly", "NurbsPatchSurface", "metadata",
                            "MetadataSet", "centerOfRotation", "pauseTime",
                            "PROFILE", "META ", "COMPONENT", "UNIT ", "ROUTE"})
    CHECK_FALSE(contains(text, token));
  using Kind = sdk::Vrml97WriteWarning::Kind;
  const auto count = [&](Kind kind) {
    return std::count_if(writer.warnings().begin(), writer.warnings().end(),
                         [&](const auto &w) { return w.kind == kind; });
  };
  CHECK(count(Kind::UnsupportedNode) == 2);
  CHECK(count(Kind::Metadata) == 1);
  CHECK(count(Kind::UnsupportedField) == 2);
  CHECK(count(Kind::UnsupportedStatement) == 1);
  CHECK(count(Kind::UnsupportedRoute) == 1);
  CHECK(std::any_of(writer.warnings().begin(), writer.warnings().end(),
                    [](const auto &w) {
    return w.kind == Kind::UnsupportedNode && w.nodeType == "CADAssembly" &&
           w.defName == "Assembly";
  }));
  CHECK(readVrml97(text).scene.resolve("Camera") != nullptr);
  const auto empty = writer.writeDocument(sdk::X3DDocument{});
  CHECK(empty.starts_with("#VRML V2.0 utf8\n"));
  CHECK(writer.warnings().empty());
}

TEST_CASE("VRML97 writer preserves choice indices and drops invalid prototype instances") {
  const auto source = sdk::parseDocument(R"xml(
<X3D version='4.1' profile='Full'><Scene>
  <ProtoDeclare name='CadOnly'><ProtoBody><CADAssembly DEF='Cad'/></ProtoBody></ProtoDeclare>
  <Switch whichChoice='1'>
    <ProtoInstance name='CadOnly' DEF='Omitted'/>
    <Shape DEF='Selected'><Box/></Shape>
  </Switch>
</Scene></X3D>)xml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK_FALSE(contains(text, "CadOnly"));
  CHECK_FALSE(contains(text, "Omitted"));
  CHECK(contains(text, "Group { }"));
  const auto read = readVrml97(text);
  REQUIRE(read.scene.rootNodes.size() == 1);
  const auto &node = *read.scene.rootNodes.front();
  const auto *field = runtime::findField(node, "children");
  REQUIRE(field);
  const auto choices = std::any_cast<core::MFNode>(field->get(node));
  REQUIRE(choices.size() == 2);
  CHECK(choices[1]->getDEF() == "Selected");
}

TEST_CASE("VRML97 writer converts exactly representable color and coordinate data") {
  const auto source = sdk::parseDocument(R"vrml(#X3D V4.1 utf8
PROFILE Full
Shape {
  geometry IndexedFaceSet {
    coordIndex [0 1 2 -1]
    coord DEF Points CoordinateDouble { point [0 0 0  1.5 0 0  0 1 0] }
    color DEF Opaque ColorRGBA { color [1 0 0 1  0 1 0 1  0 0 1 1] }
  }
}
Shape {
  geometry PointSet {
    coord DEF Precise CoordinateDouble { point [0.1 0 0] }
    color DEF Transparent ColorRGBA { color [1 0 0 0.5] }
  }
}
)vrml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK(contains(text, "DEF Points Coordinate {"));
  CHECK(contains(text, "DEF Opaque Color {"));
  CHECK(contains(text, "point [ 0 0 0 1.5 0 0 0 1 0 ]"));
  CHECK(contains(text, "color [ 1 0 0 0 1 0 0 0 1 ]"));
  CHECK_FALSE(contains(text, "CoordinateDouble"));
  CHECK_FALSE(contains(text, "ColorRGBA"));
  REQUIRE(writer.warnings().size() == 2);
  CHECK(writer.warnings()[0].defName == "Precise");
  CHECK(writer.warnings()[1].defName == "Transparent");
  const auto read = readVrml97(text);
  CHECK(read.scene.resolve("Points") != nullptr);
  CHECK(read.scene.resolve("Opaque") != nullptr);
  CHECK(read.scene.resolve("Precise") == nullptr);
  CHECK(read.scene.resolve("Transparent") == nullptr);
}

TEST_CASE("VRML97 writer emits X3D defaults that differ in VRML97") {
  const auto source = sdk::parseDocument(R"vrml(#X3D V4.1 utf8
PROFILE Full
NavigationInfo {}
SpotLight {}
CylinderSensor {}
Viewpoint {}
)vrml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK(contains(text, "type [ \"EXAMINE\" \"ANY\" ]"));
  CHECK(contains(text, "beamWidth 0.589049"));
  CHECK(contains(text, "cutOffAngle 1.570796"));
  CHECK(contains(text, "diskAngle 0.26179168"));
  CHECK(contains(text, "fieldOfView 0.7854"));
  CHECK(writer.writeDocument(readVrml97(text)) == text);
}

TEST_CASE("VRML97 writer filters prototype and Script declarations by VRML97 types and access") {
  const auto source = sdk::parseDocument(R"xml(
<X3D version='4.1' profile='Full'><Scene>
  <ProtoDeclare name='Controller'>
    <ProtoInterface>
      <field name='extended' type='SFDouble' accessType='initializeOnly' value='2'/>
      <field name='nodes' type='MFNode' accessType='initializeOnly'/>
    </ProtoInterface>
    <ProtoBody>
      <Group>
        <IS><connect nodeField='children' protoField='nodes'/></IS>
      </Group>
      <Script DEF='Local'>
        <field name='alsoExtended' type='SFDouble' accessType='initializeOnly'/>
        <field name='unsupportedAccess' type='SFFloat' accessType='inputOutput' value='3'/>
        <IS><connect nodeField='alsoExtended' protoField='extended'/></IS>
      </Script>
    </ProtoBody>
  </ProtoDeclare>
  <ProtoInstance name='Controller' DEF='Instance'>
    <fieldValue name='extended' value='5'/>
    <fieldValue name='nodes'><Group DEF='Value'/></fieldValue>
  </ProtoInstance>
</Scene></X3D>)xml");

  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK_FALSE(contains(text, "SFDouble"));
  CHECK_FALSE(contains(text, "unsupportedAccess"));
  CHECK_FALSE(contains(text, "alsoExtended"));
  CHECK_FALSE(contains(text, "extended"));
  CHECK(contains(text, "field MFNode nodes [  ]"));
  CHECK(contains(text, "nodes ["));
  CHECK(contains(text, "children IS nodes"));
  REQUIRE(writer.warnings().size() == 4);
  CHECK(std::all_of(writer.warnings().begin(), writer.warnings().end(),
                    [](const auto &w) {
    return w.kind == sdk::Vrml97WriteWarning::Kind::UnsupportedField;
  }));
  CHECK(writer.writeDocument(readVrml97(text)) == text);
}

TEST_CASE("VRML97 writer places programmatic prototypes in their node fields") {
  auto source = sdk::parseDocument(R"vrml(#X3D V4.1 utf8
PROFILE Full
PROTO Item [] { Group {} }
DEF Selector Switch { whichChoice 1 children [ DEF First Group {} ] }
)vrml");
  const auto selector = source.scene.resolve("Selector");
  REQUIRE(selector);
  runtime::ProtoInstance instance;
  instance.name = "Item";
  instance.DEF = "Second";
  instance.parent = selector;
  instance.parentField = "children";
  source.scene.protoInstances.push_back(instance);

  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  const auto choice = text.find("choice [");
  REQUIRE(choice != std::string::npos);
  CHECK(text.find("choice [", choice + 1) == std::string::npos);
  const auto read = readVrml97(text);
  auto result = read.scene.resolve("Selector");
  REQUIRE(result);
  const auto *children = runtime::findField(*result, "children");
  REQUIRE(children);
  const auto items = std::any_cast<core::MFNode>(children->get(*result));
  REQUIRE(items.size() == 2);
  CHECK(items[0]->getDEF() == "First");
  CHECK(items[1]->getDEF() == "Second");
  CHECK(writer.warnings().empty());
}
