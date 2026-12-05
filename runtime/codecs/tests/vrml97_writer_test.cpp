#include "ProtoNameMaps.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "Vrml97Reader.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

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
  CHECK((reparsed.scene.externProtoDeclarations[0]->url ==
         core::MFString{"part.wrl#Part", "fallback.wrl#Part"}));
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
  REQUIRE(reparsed.scene.protoDeclarations.front()->body.isConnections.size() == 1);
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
  <ProtoDeclare name='CadOnly'><ProtoBody><CADAssembly DEF='Cad'/><Group/></ProtoBody></ProtoDeclare>
  <Switch whichChoice='1'>
    <ProtoInstance name='CadOnly' DEF='Omitted'/>
    <Shape DEF='Selected'><Box/></Shape>
  </Switch>
</Scene></X3D>)xml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  using Kind = sdk::Vrml97WriteWarning::Kind;
  CHECK(std::any_of(writer.warnings().begin(), writer.warnings().end(), [](const auto &w) {
    return w.kind == Kind::UnsupportedStatement && contains(w.message, "PROTO CadOnly");
  }));
  CHECK(std::any_of(writer.warnings().begin(), writer.warnings().end(), [](const auto &w) {
    return w.kind == Kind::UnsupportedNode && w.defName == "Omitted" && w.nodeType == "CadOnly";
  }));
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

TEST_CASE("VRML97 writer quotes enumerated strings and preserves URL alternatives") {
  auto source = sdk::parseDocument(R"xml(
<X3D version='4.0' profile='Full'><Scene>
  <ExternProtoDeclare name='Part' url='"part.wrl#P"'/>
  <Fog fogType='EXPONENTIAL'/>
  <Shape><Text><FontStyle style='BOLD' justify='"END" "MIDDLE"'/></Text></Shape>
  <Inline DEF='Link'/>
  <Script directOutput='true' mustEvaluate='true' url='"javascript:run()" "fallback.js"'/>
</Scene></X3D>)xml");
  const core::MFString urls{R"(folder\part "1".wrl#Part)", "fallback.wrl#Part"};
  source.scene.externProtoDeclarations.at(0)->url = urls;
  auto link = source.scene.resolve("Link");
  REQUIRE(link);
  runtime::findField(*link, "url")->set(*link, urls);

  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK(writer.warnings().empty());
  CHECK(contains(text, R"(fogType "EXPONENTIAL")"));
  CHECK(contains(text, R"(style "BOLD")"));
  CHECK(contains(text, R"(justify [ "END" "MIDDLE" ])"));
  CHECK(contains(text, "directOutput TRUE"));
  CHECK(contains(text, "mustEvaluate TRUE"));
  CHECK(contains(text, R"url(url [ "javascript:run()" "fallback.js" ])url"));
  const auto read = readVrml97(text);
  REQUIRE(read.scene.externProtoDeclarations.size() == 1);
  CHECK(read.scene.externProtoDeclarations[0]->url == urls);
  const auto restored = read.scene.resolve("Link");
  REQUIRE(restored);
  CHECK(std::any_cast<core::MFString>(runtime::findField(*restored, "url")->get(*restored)) == urls);
}

TEST_CASE("VRML97 writer retains VRML97 defaults on VRML97 input") {
  const auto read = readVrml97(R"vrml(#VRML V2.0 utf8
DEF N NavigationInfo {}
SpotLight {}
CylinderSensor {}
Viewpoint {}
)vrml");
  const auto classic = sdk::VrmlWriter{}.writeDocument(read);
  CHECK(contains(classic, R"(type [ "WALK" "ANY" ])"));
  CHECK(contains(classic, "beamWidth 1.570796"));
  CHECK(contains(classic, "cutOffAngle 0.785398"));
  CHECK(contains(classic, "diskAngle 0.262"));
  CHECK(contains(classic, "fieldOfView 0.785398"));
  CHECK_FALSE(contains(sdk::Vrml97Writer{}.writeDocument(read), "fieldOfView"));
}

TEST_CASE("VRML97 writer checks wire types and access for ROUTE and IS") {
  auto source = sdk::parseDocument(R"vrml(#X3D V4.0 utf8
PROFILE Full
PROTO Relay [ inputOutput MFNode items [] ] { Group { children IS items } }
PROTO Controls [ inputOnly MFNode add outputOnly SFInt32 selected
                 initializeOnly SFColor bad 1 0 0 ] {
  DEF Local LOD { level_changed IS selected }
  DEF Nested Relay { set_items IS add }
  Transform { translation 1 2 3 translation IS bad }
  DEF Dest Switch {}
  ROUTE Local.children_changed TO Dest.children
  ROUTE Local.level_changed TO Dest.whichChoice
}
DEF Selector Switch {}
DEF Levels LOD {}
DEF Coll Collision {}
DEF Other Collision {}
DEF Dest Script { inputOnly SFInt32 number inputOnly MFNode nodes
                  outputOnly SFBool toggle }
DEF Data ColorRGBA {}
DEF Points CoordinateDouble {}
ROUTE Levels.level_changed TO Dest.number
ROUTE Levels.children_changed TO Dest.nodes
ROUTE Selector.whichChoice_changed TO Dest.nodes
ROUTE Data.color_changed TO Data.set_color
ROUTE Points.point_changed TO Points.set_point
ROUTE Coll.enabled TO Other.enabled
ROUTE Dest.toggle TO Coll.set_enabled
)vrml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK(contains(text, "set_items IS add"));
  CHECK(contains(text, "translation 1 2 3"));
  CHECK_FALSE(contains(text, " IS bad"));
  CHECK_FALSE(contains(text, " IS selected"));
  CHECK(contains(text, "ROUTE Local.level_changed TO Dest.set_choice"));
  CHECK(contains(text, "ROUTE Levels.level_changed TO Dest.nodes"));
  CHECK(contains(text, "ROUTE Coll.collide_changed TO Other.set_collide"));
  CHECK(contains(text, "ROUTE Dest.toggle TO Coll.set_collide"));
  const auto read = readVrml97(text);
  REQUIRE(read.scene.routes.size() == 3);
  REQUIRE(read.scene.protoDeclarations.size() == 2);
  const auto &routes = read.scene.protoDeclarations[1]->body.routes;
  REQUIRE(routes.size() == 1);
  CHECK(routes[0].fromField == "children_changed");
  CHECK(routes[0].toField == "set_children");
  using Kind = sdk::Vrml97WriteWarning::Kind;
  CHECK(std::count_if(writer.warnings().begin(), writer.warnings().end(),
                      [](const auto &w) { return w.kind == Kind::UnsupportedRoute; }) == 5);
  CHECK(std::count_if(writer.warnings().begin(), writer.warnings().end(),
                      [](const auto &w) { return w.kind == Kind::UnsupportedField; }) == 2);
}

TEST_CASE("VRML97 writer preserves LOD levels and prototype MFNode positions") {
  const auto source = sdk::parseDocument(R"vrml(#X3D V4.1 utf8
PROFILE Full
PROTO Select [ initializeOnly MFNode options [ CADAssembly {} DEF Default Shape {} ] ] {
  Switch { whichChoice 1 children IS options }
}
PROTO Detail [] {
  LOD { range [1] children [ CADAssembly {} DEF Near Shape {} ] }
}
DEF Placed Select { options [ CADAssembly {} DEF Actual Shape {} ] }
DEF Levels LOD { range [1] children [ CADAssembly {} DEF Far Shape {} ] }
)vrml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  const auto read = sdk::parseDocument(text);
  const auto checkPositions = [](const auto &parent, const char *second) {
    REQUIRE(parent);
    const auto *children = runtime::findField(*parent, "children");
    REQUIRE(children);
    const auto items = std::any_cast<core::MFNode>(children->get(*parent));
    REQUIRE(items.size() == 2);
    REQUIRE(items[0]);
    CHECK(items[0]->nodeTypeName() == "Group");
    REQUIRE(items[1]);
    CHECK(items[1]->getDEF() == second);
  };
  checkPositions(read.scene.resolve("Levels"), "Far");
  checkPositions(read.scene.resolve("Placed"), "Actual");
  const auto detail = read.scene.findProto("Detail");
  REQUIRE(detail);
  REQUIRE(detail->body.nodes.size() == 1);
  checkPositions(detail->body.nodes[0], "Near");
  const auto select = read.scene.findProto("Select");
  REQUIRE(select);
  REQUIRE(select->interface.size() == 1);
  const auto &defaults = select->interface[0].nodeDefault;
  REQUIRE(defaults.size() == 2);
  CHECK(defaults[0]->nodeTypeName() == "Group");
  CHECK(defaults[1]->getDEF() == "Default");
}

TEST_CASE("VRML97 writer retains authored unit values and diagnoses each omitted statement") {
  const auto source = sdk::parseDocument(R"xml(
<X3D version='4.0' profile='Full'><head>
  <unit category='length' name='inch' conversionFactor='0.0254'/>
  <unit category='angle' name='degree' conversionFactor='0.0174533'/>
  <unit category='mass' name='kilogram' conversionFactor='1'/>
</head><Scene>
  <ProtoDeclare name='Part' appinfo='part'><ProtoInterface>
    <field name='r' type='SFFloat' accessType='initializeOnly' documentation='doc'/>
  </ProtoInterface><ProtoBody><Shape><Sphere radius='1'/></Shape></ProtoBody></ProtoDeclare>
  <StaticGroup DEF='Fixed' bboxCenter='1 2 3' bboxSize='4 5 6'><Group DEF='Child'/></StaticGroup>
  <Inline DEF='Link' url='"part.wrl"'/>
  <IMPORT inlineDEF='Link' importedDEF='Part' AS='Imported'/>
  <EXPORT localDEF='Fixed' AS='Exported'/>
  <ROUTE fromNode='Imported' fromField='children_changed' toNode='Child' toField='children'/>
</Scene></X3D>)xml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(source);
  CHECK(contains(text, "radius 1\n"));
  CHECK(contains(text, "DEF Fixed Group"));
  CHECK(contains(text, "bboxCenter 1 2 3"));
  CHECK(contains(text, "bboxSize 4 5 6"));
  for (const auto *token : {"IMPORT", "EXPORT", "UNIT", "ROUTE", "proto-metadata"})
    CHECK_FALSE(contains(text, token));
  using Kind = sdk::Vrml97WriteWarning::Kind;
  const auto count = [&](Kind kind, std::string_view part) {
    return std::count_if(writer.warnings().begin(), writer.warnings().end(),
                         [&](const auto &w) { return w.kind == kind && contains(w.message, part); });
  };
  CHECK(count(Kind::Metadata, "") == 1);
  CHECK(count(Kind::UnsupportedStatement, "UNIT length inch") == 1);
  CHECK(count(Kind::UnsupportedStatement, "UNIT angle degree") == 1);
  CHECK(count(Kind::UnsupportedStatement, "UNIT mass") == 0);
  CHECK(count(Kind::UnsupportedStatement, "IMPORT Link.Part") == 1);
  CHECK(count(Kind::UnsupportedStatement, "EXPORT Fixed") == 1);
  CHECK(count(Kind::UnsupportedRoute, "Imported.children_changed") == 1);
}

TEST_CASE("VRML97 writer narrows coordinates only at exact finite float values") {
  auto source = sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\nDEF P CoordinateDouble {}");
  const auto p = source.scene.resolve("P");
  REQUIRE(p);
  const auto *point = runtime::findField(*p, "point");
  REQUIRE(point);
  const double largest = std::numeric_limits<float>::max();
  const double smallest = std::numeric_limits<float>::denorm_min();
  sdk::Vrml97Writer writer;
  point->set(*p, core::MFVec3d{{-largest, smallest, largest}});
  const auto read = readVrml97(writer.writeDocument(source));
  const auto restored = read.scene.resolve("P");
  REQUIRE(restored);
  const auto values = std::any_cast<core::MFVec3f>(runtime::findField(*restored, "point")->get(*restored));
  REQUIRE(values.size() == 1);
  CHECK(values[0].x == -largest);
  CHECK(values[0].y == smallest);
  CHECK(values[0].z == largest);
  for (const double value : {std::nextafter(largest, 0.0), largest * 2, smallest / 2,
                             std::numeric_limits<double>::infinity(),
                             std::numeric_limits<double>::quiet_NaN()}) {
    point->set(*p, core::MFVec3d{{1, 2, 3}, {0, value, 0}});
    CHECK_FALSE(contains(writer.writeDocument(source), "Coordinate"));
    REQUIRE(writer.warnings().size() == 1);
    CHECK(writer.warnings()[0].defName == "P");
    CHECK(writer.warnings()[0].kind == sdk::Vrml97WriteWarning::Kind::UnsupportedNode);
  }
}

TEST_CASE("VRML97 writer rejects unencodable identifiers and nonfinite literals") {
  sdk::Vrml97Writer writer;
  for (const auto *name : {"bad.name", "eventOut", "1st"}) {
    const auto source = sdk::parseDocument(std::string("<X3D><Scene><Group DEF='") +
                                           name + "'/></Scene></X3D>");
    CHECK_THROWS_WITH_AS(writer.writeDocument(source),
                         ("invalid VRML97 identifier: " + std::string(name)).c_str(),
                         std::runtime_error);
  }
  auto source = sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\nDEF P Coordinate {}");
  const auto p = source.scene.resolve("P");
  REQUIRE(p);
  runtime::findField(*p, "point")->set(*p, core::MFVec3f{{0, std::numeric_limits<float>::infinity(), 1}});
  CHECK_THROWS_WITH_AS(writer.writeDocument(source), "nonfinite VRML97 MFVec3f value", std::runtime_error);
}

TEST_CASE("VRML97 writer excludes X3D additions to retained built-in interfaces") {
  // Bind each X3D member to an interface field of its own type and access.
  // This exercises events as well as fields, including default-valued fields.
  const struct { const char *nodes, *fields; } omissions[] = {
    {"Group", "class id style bboxDisplay visible"},
    {"Anchor AudioClip ImageTexture Inline MovieTexture Script", "load autoRefresh autoRefreshTimeLimit"},
    {"Appearance", "acousticProperties alphaCutoff alphaMode backMaterial fillProperties lineProperties pointProperties shaders"},
    {"AudioClip MovieTexture", "elapsedTime enabled gain isPaused pauseTime resumeTime"},
    {"Background Fog NavigationInfo", "bindTime"},
    {"Background", "transparency"},
    {"NavigationInfo", "transitionComplete transitionTime transitionType"},
    {"Box Cone Cylinder Sphere Text", "solid"},
    {"Text", "lineBounds origin textBounds"},
    {"Collision", "description isActive"},
    {"CylinderSensor PlaneSensor SphereSensor", "description isOver axisRotation"},
    {"DirectionalLight PointLight SpotLight", "global shadowIntensity shadows"},
    {"ElevationGrid IndexedFaceSet IndexedLineSet PointSet", "attrib fogCoord"},
    {"IndexedFaceSet", "tangent"},
    {"IndexedLineSet PointSet", "normal"},
    {"ImageTexture MovieTexture PixelTexture", "description textureProperties colorDepth height width"},
    {"MovieTexture", "hasSound pitch"},
    {"Inline Script Sound", "description"},
    {"Inline", "global"},
    {"Script", "field"},
    {"Sound", "enabled"},
    {"LOD Switch", "addChildren removeChildren bboxCenter bboxSize"},
    {"LOD", "forceTransitions level_changed"},
    {"Material", "ambientTexture ambientTextureMapping diffuseTexture diffuseTextureMapping emissiveTexture emissiveTextureMapping normalTexture normalTextureMapping occlusionTexture occlusionTextureMapping shininessTexture shininessTextureMapping specularTexture specularTextureMapping normalScale occlusionStrength"},
    {"ProximitySensor", "description centerOfRotation_changed"},
    {"Shape", "bboxCenter bboxSize castShadow"},
    {"TextureCoordinate TextureTransform", "mapping"},
    {"TimeSensor", "cycleComplete cycleCompleteTime cycleCount description elapsedTime isPaused pauseTime resumeTime"},
    {"TouchSensor VisibilitySensor", "description"},
    {"Viewpoint", "centerOfRotation farDistance navigationInfo nearDistance retainUserOffsets viewAll"},
  };
  for (const auto &row : omissions) {
    std::set<std::string> exercised;
    for (const auto &type : codec::tokenize(row.nodes)) {
      auto node = nodes::X3DNodeFactory::create(type);
      REQUIRE(node);
      runtime::X3DDocument doc;
      auto proto = std::make_shared<runtime::ProtoDeclaration>();
      proto->name = "Probe";
      proto->body.nodes.push_back(node);
      doc.scene.declareProto(proto);
      std::set<std::string> expected;
      for (const auto &name : codec::tokenize(row.fields)) {
        const auto *f = runtime::findField(*node, name);
        if (!f) continue; // some additions occur only on a subset of the nodes
        runtime::ProtoField port;
        port.name = "p_" + name;
        port.type = codec::fieldTypeFromName(codec::fieldTypeName(f->type));
        port.access = f->access;
        proto->interface.push_back(port);
        proto->body.isConnections.push_back({node, name, port.name});
        expected.insert(name);
        exercised.insert(name);
      }
      CAPTURE(type);
      sdk::Vrml97Writer writer;
      const auto text = writer.writeDocument(doc);
      CHECK(contains(text, type + " {"));
      CHECK_FALSE(contains(text, " IS p_"));
      std::set<std::string> warned;
      for (const auto &w : writer.warnings())
        if (w.kind == sdk::Vrml97WriteWarning::Kind::UnsupportedField && w.nodeType == type)
          warned.insert(w.fieldName);
      CHECK(warned == expected);
    }
    for (const auto &name : codec::tokenize(row.fields)) {
      CAPTURE(name);
      CHECK(exercised.contains(name));
    }
  }
}

TEST_CASE("VRML97 writer diagnoses opaque descendants and a failed conversion after USE") {
  const auto doc = sdk::parseDocument(R"xml(<X3D><Scene>
    <Shape><Box><VendorGeometry DEF='Outer'><VendorDetail DEF='Inner'/></VendorGeometry></Box></Shape>
    <CADAssembly><Shape><PointSet><ColorRGBA DEF='Alpha' color='1 0 0 0.5'/></PointSet></Shape></CADAssembly>
    <Shape><PointSet><ColorRGBA USE='Alpha'/></PointSet></Shape>
  </Scene></X3D>)xml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(doc);
  std::set<std::string> dropped;
  for (const auto &w : writer.warnings())
    if (w.kind == sdk::Vrml97WriteWarning::Kind::UnsupportedNode)
      dropped.insert(w.nodeType + "/" + w.defName);
  CHECK((dropped == std::set<std::string>{"VendorGeometry/Outer", "VendorDetail/Inner",
                                          "CADAssembly/", "ColorRGBA/Alpha"}));
  CHECK(contains(text, "color NULL"));
}

TEST_CASE("VRML97 writer preserves null positions in SDK-authored selection lists") {
  auto doc = sdk::parseDocument(R"vrml(#X3D V4.0 utf8
PROFILE Full
PROTO P [] { Switch { whichChoice 1 children [ Shape {} ] } }
DEF L LOD { range [ 1 ] children [ Shape {} ] }
)vrml");
  for (const auto &parent : {doc.scene.resolve("L"), doc.scene.findProto("P")->body.nodes.at(0)}) {
    const auto *f = runtime::findField(*parent, "children");
    REQUIRE(f);
    auto nodes = std::any_cast<core::MFNode>(f->get(*parent));
    nodes.insert(nodes.begin(), nullptr);
    f->set(*parent, nodes);
  }
  const auto read = readVrml97(sdk::Vrml97Writer{}.writeDocument(doc));
  for (const auto &parent : {read.scene.resolve("L"), read.scene.findProto("P")->body.nodes.at(0)}) {
    const auto children = std::any_cast<core::MFNode>(runtime::findField(*parent, "children")->get(*parent));
    REQUIRE(children.size() == 2);
    CHECK(children[0]->nodeTypeName() == "Group");
    CHECK(children[1]->nodeTypeName() == "Shape");
  }
}

TEST_CASE("VRML97 writer rejects an ancestor reference and can write again") {
  auto doc = sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\nGroup {}");
  const auto group = doc.scene.rootNodes.at(0);
  const auto *children = runtime::findField(*group, "children");
  REQUIRE(children);
  children->set(*group, core::MFNode{group});
  sdk::Vrml97Writer writer;
  for (const auto *def : {"", "Loop"}) {
    group->setDEF(def);
    CHECK_THROWS_WITH_AS(writer.writeDocument(doc), "cyclic VRML97 node graph at Group",
                         std::runtime_error);
  }
  children->set(*group, core::MFNode{});
  CHECK(contains(writer.writeDocument(doc), "DEF Loop Group {"));
}

TEST_CASE("VRML97 writer distinguishes author fields named metadata from X3D metadata") {
  const auto doc = sdk::parseDocument(R"vrml(#X3D V4.1 utf8
PROFILE Full
PROTO Twin [ initializeOnly SFDouble metadata 1 ] { Group {} }
DEF Instance Twin { metadata 2 }
)vrml");
  sdk::Vrml97Writer writer;
  CHECK_FALSE(contains(writer.writeDocument(doc), "metadata"));
  REQUIRE(writer.warnings().size() == 2);
  for (const auto &w : writer.warnings()) {
    CHECK(w.kind == sdk::Vrml97WriteWarning::Kind::UnsupportedField);
    CHECK(w.fieldName == "metadata");
  }
}

TEST_CASE("VRML97 writer drops converted data bindings while retaining literal values") {
  const auto doc = sdk::parseDocument(R"vrml(#X3D V4.1 utf8
PROFILE Full
PROTO Palette [ initializeOnly MFColorRGBA rgba [] initializeOnly MFVec3d points [] ] {
  PointSet {
    color ColorRGBA { color [1 0 0 1] color IS rgba }
    coord CoordinateDouble { point [1 2 3] point IS points }
  }
}
)vrml");
  sdk::Vrml97Writer writer;
  const auto text = writer.writeDocument(doc);
  CHECK_FALSE(contains(text, " IS "));
  CHECK(contains(text, "color [ 1 0 0 ]"));
  CHECK(contains(text, "point [ 1 2 3 ]"));
  std::set<std::string> omitted;
  for (const auto &w : writer.warnings()) {
    CHECK(w.kind == sdk::Vrml97WriteWarning::Kind::UnsupportedField);
    omitted.insert(w.nodeType + "." + w.fieldName);
  }
  CHECK((omitted == std::set<std::string>{"Palette.rgba", "Palette.points",
                                          "ColorRGBA.color", "CoordinateDouble.point"}));
}

TEST_CASE("JSON and canonical XML writers reject nonfinite values; large finite floats format") {
  auto source = sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\nDEF P Coordinate {}\nDEF M Material {}");
  const auto p = source.scene.resolve("P");
  const auto m = source.scene.resolve("M");
  REQUIRE(p);
  REQUIRE(m);
  // 1e30 is an ordinary SFFloat; the canonical integer fast path cast it to
  // long long (undefined) before checking its magnitude.
  runtime::findField(*p, "point")->set(*p, core::MFVec3f{{1e30f, 0, 0}});
  const std::string canon = sdk::CanonicalXmlWriter{}.writeDocument(source);
  INFO(canon);
  CHECK(canon.find("point='1e+30 0 0'") != std::string::npos);
  for (const float bad : {std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
    runtime::findField(*p, "point")->set(*p, core::MFVec3f{{0, bad, 1}});
    CHECK_THROWS_WITH_AS(sdk::JsonWriter{}.writeDocument(source), "nonfinite JSON MFVec3f value", std::runtime_error);
    CHECK_THROWS_WITH_AS(sdk::CanonicalXmlWriter{}.writeDocument(source),
                         "nonfinite SFFloat value has no canonical X3D literal", std::runtime_error);
  }
  runtime::findField(*p, "point")->set(*p, core::MFVec3f{});
  runtime::findField(*m, "shininess")->set(*m, core::SFFloat{std::numeric_limits<float>::infinity()});
  CHECK_THROWS_WITH_AS(sdk::JsonWriter{}.writeDocument(source), "nonfinite JSON SFFloat value", std::runtime_error);
}
