#include "doctest/doctest.h"
// Core diagnostics and scene loading behavior.

#include "JsonWriter.hpp"
#include "XmlWriter.hpp"
#include "JsonLite.hpp"
#include "NodeBuilder.hpp"
#include "X3DParse.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "SceneExtractor.hpp"
#include "SceneNames.hpp"
#include "Validate.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Script.hpp"
#include "x3d/nodes/TimeSensor.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"
#include "x3d/nodes/X3DTimeDependentNode.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "x3d/nodes/Inline.hpp"

using namespace x3d;
using x3d::runtime::ReaderWarning;

namespace {
std::shared_ptr<runtime::Scene> aliasFixture(const std::vector<std::string> &urls,
                                            const std::string &) {
  const std::string &name = urls.front();
  auto child = codec::parseDocument("<X3D profile='Immersive' version='4.0'><Scene>"
      "<Transform DEF='" + name + "'/><EXPORT localDEF='" + name + "' AS='Remote'/>"
      "</Scene></X3D>");
  return std::make_shared<runtime::Scene>(std::move(child.scene));
}

bool sceneHasType(const runtime::Scene &scene, const std::string &typeName) {
  bool found = false;
  runtime::detail::forEachNode(scene, [&](const nodes::X3DNode *node) {
    found |= node->nodeTypeName() == typeName;
  });
  return found;
}

bool hasUnknownNode(const runtime::X3DDocument &doc) {
  for (const auto &w : doc.readerWarnings)
    if (w.kind == ReaderWarning::Kind::UnknownNode)
      return true;
  return false;
}

bool hasProfileCoerced(const runtime::X3DDocument &doc) {
  for (const auto &w : doc.readerWarnings)
    if (w.kind == ReaderWarning::Kind::ProfileCoerced)
      return true;
  return false;
}

bool hasBuiltinShadow(const runtime::X3DDocument &doc,
                      const std::string &name) {
  for (const auto &w : doc.protoWarnings)
    if (w.kind == runtime::ProtoWarning::Kind::BuiltinShadow &&
        w.instanceName == name)
      return true;
  return false;
}

} // namespace

TEST_CASE("unit_header_validation_all_encodings") {
  auto xml = [](const std::string &version, const std::string &category,
                const std::string &name, const std::string &factor) {
    return "<X3D version='" + version + "'><head><unit category='" +
           category + "' name='" + name + "' conversionFactor='" +
           factor + "'/></head><Scene/></X3D>";
  };
  auto vrml = [](const std::string &version, const std::string &category,
                 const std::string &name, const std::string &factor) {
    return "#X3D V" + version + " utf8\nUNIT " + category + " " + name +
           " " + factor + "\n";
  };
  auto json = [](const std::string &version, const std::string &category,
                 const std::string &name, const std::string &factor) {
    return "{\"X3D\":{\"@version\":\"" + version +
           "\",\"head\":{\"unit\":[{\"@category\":\"" + category +
           "\",\"@name\":\"" + name + "\",\"@conversionFactor\":" +
           factor + "}]},\"Scene\":{}}}";
  };
  for (const auto enc : {codec::Encoding::XML, codec::Encoding::ClassicVRML,
                         codec::Encoding::JSON}) {
    auto source = [&](const std::string &version, const std::string &category,
                      const std::string &name, const std::string &factor) {
      if (enc == codec::Encoding::XML) return xml(version, category, name, factor);
      if (enc == codec::Encoding::ClassicVRML)
        return vrml(version, category, name, factor);
      return json(version, category, name, factor);
    };
    auto valid = codec::parseDocument(source("3.3", "length", "centimetre", "0.01"), enc);
    REQUIRE(valid.head.units.size() == 1);
    CHECK(valid.head.units[0].conversionFactor == doctest::Approx(0.01));
    CHECK_THROWS(codec::parseDocument(source("3.2", "length", "cm", "0.01"), enc));
    CHECK_THROWS(codec::parseDocument(source("4.0", "speed", "kph", "1"), enc));
    CHECK_THROWS(codec::parseDocument(source("4.0", "length", "cm", "0"), enc));
    CHECK_THROWS(codec::parseDocument(source("4.0", "length", "cm", "-1"), enc));
  }
  CHECK_NOTHROW(codec::parseDocument(xml("4.0", "force", "newton", " +1e0 ")));
  CHECK_THROWS(codec::parseDocument(xml("3.x", "length", "m", "1")));
  CHECK_THROWS(codec::parseDocument(xml("+4.0", "length", "m", "1")));
  CHECK_THROWS(codec::parseDocument(xml("4.0", "length", "m", "1junk")));
  CHECK_THROWS(codec::parseDocument(
      vrml("4.0", "length", "m", "1junk"), codec::Encoding::ClassicVRML));
  CHECK_THROWS(codec::parseDocument(xml("4.0", "length", "two words", "1")));
  CHECK_THROWS(codec::parseDocument(xml("4.0", "length", "", "1")));
  CHECK_THROWS(codec::parseDocument(xml("4.0", "length", "m", "nan")));
  CHECK_THROWS(codec::parseDocument(xml("4.0", "length", "m", "inf")));
  CHECK_THROWS(codec::parseDocument(
      "<X3D version='4.0'><head><unit category='length' name='m'/>"
      "</head><Scene/></X3D>"));
  CHECK_THROWS(codec::parseDocument(
      "{\"X3D\":{\"@version\":\"4.0\",\"head\":{\"unit\":[{"
      "\"@category\":\"length\",\"@name\":\"m\"}]},\"Scene\":{}}}",
      codec::Encoding::JSON));
  CHECK_THROWS(codec::parseDocument(
      "<X3D version='4.0'><head><unit category='length' name='m' "
      "conversionFactor='1'/><unit category='length' name='cm' "
      "conversionFactor='0.01'/></head><Scene/></X3D>"));
  CHECK_THROWS(codec::parseDocument(
      "#X3D V4.0 utf8\nUNIT length m 1\nUNIT length cm 0.01\n",
      codec::Encoding::ClassicVRML));
  CHECK_THROWS(codec::parseDocument(
      "{\"X3D\":{\"@version\":\"4.0\",\"head\":{\"unit\":[{"
      "\"@category\":\"length\",\"@name\":\"m\",\"@conversionFactor\":1},{"
      "\"@category\":\"length\",\"@name\":\"cm\",\"@conversionFactor\":0.01}]},"
      "\"Scene\":{}}}", codec::Encoding::JSON));
  const auto all = codec::parseDocument(
      "<X3D version='4.0'><head>"
      "<unit category='angle' name='degrees' conversionFactor='0.017453292519943295'/>"
      "<unit category='force' name='pound-force' conversionFactor='4.4482216152605'/>"
      "<unit category='length' name='centimetre' conversionFactor='0.01'/>"
      "<unit category='mass' name='gram' conversionFactor='0.001'/>"
      "</head><Scene/></X3D>");
  CHECK(all.head.units.size() == 4);
}
TEST_CASE("proto_shadow_xml") {
  const char *xml =
      "<X3D version='4.0'><Scene>"
      "<ProtoDeclare name='Box'><ProtoBody><Sphere/></ProtoBody></ProtoDeclare>"
      "<Shape><Box/></Shape></Scene></X3D>";
  auto doc = codec::parseDocument(xml);
  CHECK(hasBuiltinShadow(doc, "Box"));
  // The rogue declaration is quarantined; the built-in keeps the name.
  CHECK(doc.scene.protoDeclarations.empty());
  // The later <Box/> still resolves through the factory (built-in semantics).
  CHECK(sceneHasType(doc.scene, "Box"));
}

// An explicit <ProtoInstance> of the quarantined name gets the built-in too,
// with its fieldValues applied — not the rogue body (ADR-0033).
TEST_CASE("proto_shadow_instance_becomes_builtin") {
  const char *xml =
      "<X3D version='4.0'><Scene>"
      "<ProtoDeclare name='Box'><ProtoInterface>"
      "<field accessType='initializeOnly' name='size' type='SFVec3f' value='1 1 1'/>"
      "</ProtoInterface><ProtoBody><Sphere/></ProtoBody></ProtoDeclare>"
      "<ExternProtoDeclare name='Disk2D' url='\"missing.wrl#Disk2D\"'>"
      "<field accessType='initializeOnly' name='outerRadius' type='SFFloat'/>"
      "</ExternProtoDeclare>"
      "<Shape><ProtoInstance name='Box' containerField='geometry'>"
      "<fieldValue name='size' value='2 3 4'/></ProtoInstance></Shape>"
      "<Shape><ProtoInstance name='Disk2D' containerField='geometry'>"
      "<fieldValue name='outerRadius' value='5'/></ProtoInstance></Shape>"
      "</Scene></X3D>";
  auto doc = codec::parseDocument(xml);
  CHECK(hasBuiltinShadow(doc, "Box"));
  CHECK(hasBuiltinShadow(doc, "Disk2D"));
  CHECK_FALSE(sceneHasType(doc.scene, "Sphere"));
  for (const auto &w : doc.protoWarnings)
    CHECK(w.kind == runtime::ProtoWarning::Kind::BuiltinShadow); // no unresolved-extern noise
  REQUIRE(doc.scene.rootNodes.size() == 2);
  auto geomOf = [](const std::shared_ptr<nodes::X3DNode> &shape) {
    for (const auto &f : shape->fields())
      if (f.x3dName == "geometry")
        return std::any_cast<std::shared_ptr<nodes::X3DNode>>(f.get(*shape));
    return std::shared_ptr<nodes::X3DNode>{};
  };
  auto field = [](const std::shared_ptr<nodes::X3DNode> &n, const char *name) {
    for (const auto &f : n->fields())
      if (f.x3dName == name) return f.get(*n);
    return std::any{};
  };
  auto box = geomOf(doc.scene.rootNodes[0]);
  REQUIRE(box);
  CHECK(box->nodeTypeName() == "Box");
  CHECK(std::any_cast<core::SFVec3f>(field(box, "size")).y == doctest::Approx(3.0f));
  auto disk = geomOf(doc.scene.rootNodes[1]);
  REQUIRE(disk);
  CHECK(disk->nodeTypeName() == "Disk2D");
  CHECK(std::any_cast<float>(field(disk, "outerRadius")) == doctest::Approx(5.0f));
}

// GeoVRML 1.0 files declare the Geo nodes as EXTERNPROTOs whose double values
// are strings or single floats; the built-in nodes take them as numbers.
TEST_CASE("proto_shadow_geovrml_values") {
  const char *vrml =
      "#VRML V2.0 utf8\n"
      "EXTERNPROTO GeoOrigin [ exposedField MFString geoSystem\n"
      "  exposedField SFString geoCoords ] \"urn:web3d:geovrml:1.0/protos/GeoOrigin.wrl\"\n"
      "EXTERNPROTO GeoCoordinate [ field SFNode geoOrigin field MFString geoSystem\n"
      "  field MFString point ] \"urn:web3d:geovrml:1.0/protos/GeoCoordinate.wrl\"\n"
      "EXTERNPROTO GeoElevationGrid [ field SFString geoGridOrigin field MFFloat height\n"
      "  field SFInt32 xDimension field SFInt32 zDimension\n"
      "  field SFString xSpacing field SFString zSpacing ]\n"
      "  \"urn:web3d:geovrml:1.0/protos/GeoElevationGrid.wrl\"\n"
      "Shape { geometry PointSet { coord GeoCoordinate {\n"
      "  geoOrigin DEF ORIGIN GeoOrigin { geoSystem [ \"UTM\", \"Z11\" ]\n"
      "    geoCoords \"8.16778e+06 258126 0\" }\n"
      "  point [ \"34.5 -118.25 10\", \"35 -119 20\" ] } } }\n"
      "Shape { geometry GeoElevationGrid { geoGridOrigin \"-90 -180 0\"\n"
      "  xDimension 2 zDimension 2 xSpacing \"4.34\" zSpacing \"wide\"\n"
      "  height [ 1 2 3 4.5 ] } }\n";
  auto doc = codec::parseDocument(vrml, codec::Encoding::ClassicVRML);
  auto field = [](const std::shared_ptr<nodes::X3DNode> &n, const char *name) {
    for (const auto &f : n->fields())
      if (f.x3dName == name) return f.get(*n);
    return std::any{};
  };
  auto child = [&](const std::shared_ptr<nodes::X3DNode> &n, const char *name) {
    return std::any_cast<std::shared_ptr<nodes::X3DNode>>(field(n, name));
  };
  REQUIRE(doc.scene.rootNodes.size() == 2);
  const auto coord = child(child(doc.scene.rootNodes[0], "geometry"), "coord");
  REQUIRE(coord);
  const auto points = std::any_cast<core::MFVec3d>(field(coord, "point"));
  REQUIRE(points.size() == 2);
  CHECK(points[0].y == -118.25);
  CHECK(points[1].z == 20.0);
  const auto origin = child(coord, "geoOrigin");
  REQUIRE(origin);
  // An instance inside another instance's field becomes the built-in as well.
  REQUIRE(origin->nodeTypeName() == "GeoOrigin");
  CHECK(doc.scene.expandedSources.empty());
  CHECK(std::any_cast<core::SFVec3d>(field(origin, "geoCoords")).x == 8167780.0);
  const auto grid = child(doc.scene.rootNodes[1], "geometry");
  REQUIRE(grid);
  CHECK(std::any_cast<core::SFVec3d>(field(grid, "geoGridOrigin")).y == -180.0);
  CHECK(std::any_cast<double>(field(grid, "xSpacing")) == 4.34);
  CHECK(std::any_cast<core::MFDouble>(field(grid, "height")) == core::MFDouble{1, 2, 3, 4.5});
  // Text that is no number keeps the default and is reported.
  CHECK(std::any_cast<double>(field(grid, "zSpacing")) == 1.0);
  int mismatches = 0;
  for (const auto &w : doc.protoWarnings)
    if (w.kind == runtime::ProtoWarning::Kind::InterfaceMismatch) ++mismatches;
  CHECK(mismatches == 1);
}

TEST_CASE("proto_shadow_classicvrml") {
  const char *vrml =
      "#X3D V4.0 utf8\n"
      "PROTO Box [ ] { Sphere { } }\n"
      "Shape { geometry Box { } }\n";
  auto doc = codec::parseDocument(vrml, codec::Encoding::ClassicVRML);
  CHECK(hasBuiltinShadow(doc, "Box"));
  CHECK(doc.scene.protoDeclarations.empty());
}

TEST_CASE("proto_shadow_json") {
  const char *json =
      "{ \"X3D\": { \"@version\": \"4.0\", \"Scene\": { \"-children\": ["
      "{ \"ProtoDeclare\": { \"@name\": \"Box\", \"ProtoBody\": { "
      "\"-children\": [ { \"Sphere\": {} } ] } } },"
      "{ \"Shape\": { \"-geometry\": [ { \"Box\": {} } ] } }"
      "] } } }";
  auto doc = codec::parseDocument(json, codec::Encoding::JSON);
  CHECK(hasBuiltinShadow(doc, "Box"));
  CHECK(doc.scene.protoDeclarations.empty());
}

// A non-colliding PROTO is untouched (no false positive).
TEST_CASE("proto_shadow_no_false_positive") {
  const char *xml =
      "<X3D version='4.0'><Scene>"
      "<ProtoDeclare name='MyWidget'><ProtoBody><Sphere/></ProtoBody>"
      "</ProtoDeclare></Scene></X3D>";
  auto doc = codec::parseDocument(xml);
  CHECK_FALSE(hasBuiltinShadow(doc, "MyWidget"));
  CHECK(doc.scene.protoDeclarations.size() == 1);
}
TEST_CASE("unknown_node_xml") {
  auto doc = codec::parseDocument(
      "<X3D version='4.0'><Scene><Shape><BogusNode/></Shape></Scene></X3D>");
  CHECK(hasUnknownNode(doc));
}

TEST_CASE("unknown_node_classicvrml") {
  auto doc = codec::parseDocument("#X3D V4.0 utf8\nBogusNode { }\n",
                                  codec::Encoding::ClassicVRML);
  CHECK(hasUnknownNode(doc));
}

TEST_CASE("unknown_node_json") {
  auto doc = codec::parseDocument(
      "{ \"X3D\": { \"@version\": \"4.0\", \"Scene\": { \"-children\": ["
      "{ \"BogusNode\": {} } ] } } }",
      codec::Encoding::JSON);
  CHECK(hasUnknownNode(doc));
}

// A clean document emits no reader-recovery warnings.
TEST_CASE("unknown_node_clean_no_warning") {
  auto doc = codec::parseDocument(
      "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>");
  CHECK(doc.readerWarnings.empty());
}

// A ROUTE among a node's children is a scene (or PROTO body) statement, not an
// unknown node: it is kept and not diagnosed.
TEST_CASE("nested_route_xml_is_kept") {
  auto doc = codec::parseDocument(
      "<X3D version='4.0'><Scene><TimeSensor DEF='T'/><Transform>"
      "<TouchSensor DEF='S'/>"
      "<ROUTE fromNode='S' fromField='isOver' toNode='T' toField='enabled'/>"
      "</Transform>"
      "<ProtoDeclare name='P'><ProtoBody><Group><TimeSensor DEF='A'/><TimeSensor DEF='B'/>"
      "<ROUTE fromNode='A' fromField='isActive' toNode='B' toField='enabled'/>"
      "</Group></ProtoBody></ProtoDeclare></Scene></X3D>");
  CHECK_FALSE(hasUnknownNode(doc));
  REQUIRE(doc.scene.routes.size() == 1);
  CHECK(doc.scene.routes[0].fromNode == "S");
  CHECK(doc.scene.routes[0].toField == "enabled");
  REQUIRE(doc.scene.protoDeclarations.size() == 1);
  REQUIRE(doc.scene.protoDeclarations[0]->body.routes.size() == 1);
  CHECK(doc.scene.protoDeclarations[0]->body.routes[0].fromNode == "A");
}
TEST_CASE("profile_coerce_diagnosed_and_preserved_xml") {
  auto doc = codec::parseDocument(
      "<X3D profile='Interchang' version='4.0'><Scene><Shape><Box/></Shape>"
      "</Scene></X3D>");
  CHECK(hasProfileCoerced(doc));
  // Resolved to Interchange (for profile-fit), but the authored token survives.
  CHECK(doc.profileName() == "Interchange");
  CHECK(doc.profileRaw == "Interchang");
  CHECK(doc.profileToken() == "Interchang");
  codec::XmlWriter w;
  CHECK(w.writeDocument(doc).find("profile=\"Interchang\"") != std::string::npos);
}

TEST_CASE("profile_coerce_classicvrml_and_json") {
  auto cv = codec::parseDocument("#X3D V4.0 utf8\nPROFILE Immersiv\nGroup { }\n",
                                 codec::Encoding::ClassicVRML);
  CHECK(hasProfileCoerced(cv));
  CHECK(cv.profileRaw == "Immersiv");

  auto js = codec::parseDocument(
      "{ \"X3D\": { \"@profile\": \"Fullish\", \"@version\": \"4.0\", "
      "\"Scene\": { \"-children\": [] } } }",
      codec::Encoding::JSON);
  CHECK(hasProfileCoerced(js));
  CHECK(js.profileRaw == "Fullish");
  codec::JsonWriter jw;
  CHECK(jw.writeDocument(js).find("\"Fullish\"") != std::string::npos);
}

// A canonical token is neither diagnosed nor altered.
TEST_CASE("profile_canonical_no_warning") {
  auto doc = codec::parseDocument(
      "<X3D profile='Immersive' version='4.0'><Scene><Shape><Box/></Shape>"
      "</Scene></X3D>");
  CHECK_FALSE(hasProfileCoerced(doc));
  CHECK(doc.profileName() == "Immersive");
  CHECK(doc.profileToken() == "Immersive");
}
TEST_CASE("import_export_wire_route_to_imported_as_name") {
  const char *parent =
      "<X3D version='4.0'><Scene>"
      "<Inline DEF='Inl' url='child.x3d'/>"
      "<IMPORT inlineDEF='Inl' importedDEF='MoverOut' AS='M'/>"
      "<TimeSensor DEF='T'/>"
      "<ROUTE fromNode='T' fromField='fraction_changed' "
      "toNode='M' toField='set_translation'/>"
      "</Scene></X3D>";
  const char *child =
      "<X3D version='4.0'><Scene>"
      "<Transform DEF='Mover'><Shape><Box/></Shape></Transform>"
      "<EXPORT localDEF='Mover' AS='MoverOut'/>"
      "</Scene></X3D>";

  auto resolver = [&](const std::vector<std::string> &,
                      const std::string &) -> std::shared_ptr<runtime::Scene> {
    auto sub = codec::parseDocument(child);
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };

  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);

  // The AS alias is registered and points at the child's exported DEF.
  auto aliasIt = doc.scene.defs.find("M");
  REQUIRE(aliasIt != doc.scene.defs.end());
  REQUIRE(aliasIt->second != nullptr);
  CHECK(aliasIt->second->nodeTypeName() == "Transform");
  CHECK(aliasIt->second->getDEF() == "Mover");

  // The ROUTE resolves both endpoints through the imported name.
  bool wired = false;
  for (const auto &r : doc.scene.routes)
    if (r.toNode == "M") {
      CHECK(r.fromNode == "T");
      CHECK_FALSE(r.to.expired());
      wired = !r.to.expired();
    }
  CHECK(wired);
}

TEST_CASE("an exported and imported node can receive a ROUTE but cannot be instanced by USE") {
  const char *child = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Transform DEF="Implementation"/><EXPORT localDEF="Implementation" AS="Public"/>
  </Scene></X3D>)";
  const struct {
    codec::Encoding encoding;
    const char *text;
  } parents[] = {
      {codec::Encoding::XML, R"(<X3D profile="Immersive" version="4.0"><Scene>
        <Inline DEF="Content" url='"child.x3d"'/>
        <IMPORT inlineDEF="Content" importedDEF="Public" AS="Alias"/>
        <PositionInterpolator DEF="Source" key="0 1" keyValue="0 0 0 1 2 3"/>
        <Group DEF="UseSite"><Transform USE="Alias"/><Transform USE="Public"/><Group DEF="Marker"/></Group>
        <ROUTE fromNode="Source" fromField="value_changed" toNode="Alias" toField="set_translation"/>
      </Scene></X3D>)"},
      {codec::Encoding::JSON, R"({"X3D":{"@profile":"Immersive","@version":"4.0","Scene":{"-children":[
        {"Inline":{"@DEF":"Content","@url":["child.x3d"]}},
        {"IMPORT":{"@inlineDEF":"Content","@importedDEF":"Public","@AS":"Alias"}},
        {"PositionInterpolator":{"@DEF":"Source","@key":[0,1],"@keyValue":[0,0,0,1,2,3]}},
        {"Group":{"@DEF":"UseSite","-children":[
          {"Transform":{"@USE":"Alias"}},{"Transform":{"@USE":"Public"}},{"Group":{"@DEF":"Marker"}}
        ]}},
        {"ROUTE":{"@fromNode":"Source","@fromField":"value_changed","@toNode":"Alias","@toField":"set_translation"}}
      ]}}})"},
      {codec::Encoding::ClassicVRML, R"(#X3D V4.0 utf8
        PROFILE Immersive
        DEF Content Inline { url ["child.x3d"] }
        IMPORT Content.Public AS Alias
        DEF Source PositionInterpolator { key [0 1] keyValue [0 0 0, 1 2 3] }
        DEF UseSite Group { children [ USE Alias USE Public DEF Marker Group {} ] }
        ROUTE Source.value_changed TO Alias.set_translation
      )"},
  };
  const auto resolver = [&](const std::vector<std::string> &, const std::string &) {
    auto doc = codec::parseDocument(child, codec::Encoding::XML);
    return std::make_shared<runtime::Scene>(std::move(doc.scene));
  };
  for (const auto &parent : parents) {
    CAPTURE(static_cast<int>(parent.encoding));
    auto doc = codec::parseDocument(parent.text, parent.encoding, {}, {}, resolver);
    auto imported = std::dynamic_pointer_cast<nodes::Transform>(doc.scene.resolve("Alias"));
    REQUIRE(imported);
    CHECK(imported->getDEF() == "Implementation");
    CHECK_FALSE(doc.scene.resolve("Public"));
    const auto useSite = std::dynamic_pointer_cast<nodes::Group>(doc.scene.resolve("UseSite"));
    REQUIRE(useSite);
    REQUIRE(useSite->getChildren().size() == 1);
    CHECK(useSite->getChildren().front() == doc.scene.resolve("Marker"));
    REQUIRE(doc.scene.routes.size() == 1);
    CHECK(doc.scene.routes.front().to.lock() == imported);
    auto source = doc.scene.resolve("Source");
    REQUIRE(source);
    runtime::X3DExecutionContext context;
    context.buildSceneGraph(doc.scene);
    context.buildFrom(doc.scene);
    runtime::attachStandardRuntime(doc.scene, context, nullptr, resolver);
    const core::SFVec3f translation{1, 2, 3};
    context.postEvent(source.get(), "set_fraction", std::any(core::SFFloat{1}));
    context.tick(1.0);
    CHECK(imported->getTranslation() == translation);
  }
}

TEST_CASE("conflicting IMPORT and EXPORT aliases preserve the first legal binding") {
  const char *xml = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Inline DEF="First" url='"first"'/><Inline DEF="Second" url='"second"'/>
    <IMPORT inlineDEF="First" importedDEF="Remote" AS="Local"/>
    <IMPORT inlineDEF="First" importedDEF="Remote" AS="Alias"/>
    <IMPORT inlineDEF="Second" importedDEF="Remote" AS="Alias"/>
    <EXPORT localDEF="Another" AS="Local"/>
    <EXPORT localDEF="Local" AS="Public"/>
    <EXPORT localDEF="Another" AS="Public"/>
    <Transform DEF="Local"/><Transform DEF="Another"/>
  </Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
    PROFILE Immersive
    DEF First Inline {url ["first"]} DEF Second Inline {url ["second"]}
    IMPORT First.Remote AS Local
    IMPORT First.Remote AS Alias
    IMPORT Second.Remote AS Alias
    EXPORT Another AS Local
    EXPORT Local AS Public
    EXPORT Another AS Public
    DEF Local Transform {} DEF Another Transform {}
  )";
  const char *json = R"({"X3D":{"@profile":"Immersive","@version":"4.0","Scene":{"-children":[
    {"Inline":{"@DEF":"First","@url":["first"]}},{"Inline":{"@DEF":"Second","@url":["second"]}},
    {"IMPORT":{"@inlineDEF":"First","@importedDEF":"Remote","@AS":"Local"}},
    {"IMPORT":{"@inlineDEF":"First","@importedDEF":"Remote","@AS":"Alias"}},
    {"IMPORT":{"@inlineDEF":"Second","@importedDEF":"Remote","@AS":"Alias"}},
    {"EXPORT":{"@localDEF":"Another","@AS":"Local"}},
    {"EXPORT":{"@localDEF":"Local","@AS":"Public"}},
    {"EXPORT":{"@localDEF":"Another","@AS":"Public"}},
    {"Transform":{"@DEF":"Local"}},{"Transform":{"@DEF":"Another"}}
  ]}}})";
  for (const char *source : {xml, classic, json}) {
    CAPTURE(source[0]);
    const auto doc = codec::parseDocument(source, codec::Encoding::Unknown, {}, {}, aliasFixture);
    const auto local = doc.scene.resolve("Local");
    REQUIRE(local);
    CHECK(local->getDEF() == "Local");
    CHECK_FALSE(runtime::scene_names::importedNode(doc.scene, "Local"));
    const auto imported = runtime::scene_names::importedNode(doc.scene, "Alias");
    REQUIRE(imported);
    CHECK(imported->getDEF() == "first");
    CHECK_FALSE(runtime::scene_names::exportedNode(doc.scene, "Local"));
    CHECK(runtime::scene_names::exportedNode(doc.scene, "Public") == local);
    const auto report = runtime::validate(doc);
    CHECK(std::ranges::count_if(report.diagnostics, [](const auto &entry) {
      return entry.severity == runtime::DiagnosticSeverity::Error &&
             entry.message.find("alias '") != std::string::npos;
    }) == 4);
    codec::XmlWriter writer;
    const auto copy = codec::parseDocument(writer.writeDocument(doc), codec::Encoding::XML,
                                            {}, {}, aliasFixture);
    CHECK(copy.scene.imports.size() == 3);
    CHECK(copy.scene.exports.size() == 3);
    CHECK(std::ranges::count_if(copy.scene.imports, &runtime::Import::aliasConflict) == 2);
    CHECK(std::ranges::count_if(copy.scene.exports, &runtime::Export::aliasConflict) == 2);
  }
}

TEST_CASE("an IMPORT alias remains reserved across Inline load and reload") {
  using namespace runtime::scene_names;
  auto doc = codec::parseDocument(R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Inline DEF="First" load="false" url='"first"'/>
    <Inline DEF="Second" url='"second"'/>
    <IMPORT inlineDEF="First" importedDEF="Remote" AS="Alias"/>
    <IMPORT inlineDEF="Second" importedDEF="Remote" AS="Alias"/>
    <IMPORT inlineDEF="First" importedDEF="Remote" AS="Local"/>
    <Transform DEF="Local"/><Transform DEF="Another"/>
    <EXPORT localDEF="Local" AS="Public"/>
  </Scene></X3D>)", codec::Encoding::XML, {}, {}, aliasFixture);
  auto &scene = doc.scene;
  const auto first = scene.resolve("First");
  const auto second = scene.resolve("Second");
  const auto local = scene.resolve("Local");
  const auto another = scene.resolve("Another");
  REQUIRE(first);
  REQUIRE(second);
  REQUIRE(local);
  REQUIRE(another);
  CHECK_FALSE(importedNode(scene, "Alias"));
  CHECK(updateNamed(scene, "Alias", local) == Status::NameConflict);
  CHECK(updateNamed(scene, "Public", another) == Status::NameConflict);
  CHECK(updateImported(scene, second.get(), "Remote", "Local") == Status::NameConflict);
  CHECK(updateImported(scene, second.get(), "Remote", "Public") == Status::NameConflict);
  CHECK(removeImported(scene, "Local") == Status::NoSuchName);
  CHECK(scene.resolve("Local") == local);
  CHECK(updateExported(scene, "Local", "Another") == Status::NameConflict);
  CHECK(updateExported(scene, "Local", "Alias") == Status::NameConflict);
  CHECK(updateExported(scene, "Another", "Public") == Status::Ok);
  CHECK(exportedNode(scene, "Public") == another);

  runtime::X3DExecutionContext context;
  context.buildSceneGraph(scene);
  context.buildFrom(scene);
  runtime::attachStandardRuntime(scene, context, nullptr, aliasFixture);
  const auto load = [&](bool enabled, double time) {
    context.postEvent(first.get(), "load", std::any(enabled));
    context.tick(time);
    CHECK(scene.resolve("Local") == local);
  };
  load(true, 1.0);
  const auto original = importedNode(scene, "Alias");
  REQUIRE(original);
  CHECK(original->getDEF() == "first");
  load(false, 2.0);
  CHECK_FALSE(importedNode(scene, "Alias"));
  load(true, 3.0);
  const auto reloaded = importedNode(scene, "Alias");
  REQUIRE(reloaded);
  CHECK(reloaded != original);
  CHECK(reloaded->getDEF() == "first");
  CHECK(updateImported(scene, second.get(), "Remote", "Alias") == Status::Ok);
  const auto replacement = importedNode(scene, "Alias");
  REQUIRE(replacement);
  CHECK(replacement->getDEF() == "second");
  load(false, 4.0);
  CHECK(importedNode(scene, "Alias") == replacement);
}

TEST_CASE("prototype IMPORT alias conflicts are local to their declaration") {
  const auto doc = codec::parseDocument(R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Transform DEF="Alias"/>
    <ProtoDeclare name="Container"><ProtoBody><Group>
      <Inline DEF="One" url='"one"'/><Inline DEF="Two" url='"two"'/>
      <Transform DEF="Source"/><Transform DEF="Local"/>
      <IMPORT inlineDEF="One" importedDEF="Remote" AS="Alias"/>
      <IMPORT inlineDEF="Two" importedDEF="Remote" AS="Alias"/>
      <IMPORT inlineDEF="Two" importedDEF="Remote" AS="Local"/>
      <ROUTE fromNode="Source" fromField="translation_changed" toNode="Alias" toField="set_translation"/>
      <ROUTE fromNode="Source" fromField="translation_changed" toNode="Local" toField="set_translation"/>
    </Group></ProtoBody></ProtoDeclare>
    <ProtoInstance name="Container"/>
  </Scene></X3D>)", codec::Encoding::XML, {}, {}, aliasFixture);
  const auto report = runtime::validate(doc);
  CHECK(std::ranges::count_if(report.diagnostics, [](const auto &entry) {
    return entry.severity == runtime::DiagnosticSeverity::Error &&
           entry.message.find("IMPORT alias") != std::string::npos;
  }) == 2);
  REQUIRE(doc.scene.resolvedProtoRoutes.size() == 1);
  CHECK(doc.scene.resolvedProtoRoutes.front().to->getDEF() == "Local");
  REQUIRE(doc.scene.resolvedInlineRoutes.size() == 1);
  CHECK(doc.scene.resolvedInlineRoutes.front().to->getDEF() == "one");
}

// §9.2.5, §9.2.6: IMPORT and EXPORT stand wherever a ROUTE may, including
// among a node's children (§4.4.8.2).
TEST_CASE("import_export_nested_inside_nodes") {
  const char *xmlChild =
      "<X3D version='4.0'><Scene><Group>"
      "<EXPORT localDEF='Mover' AS='MoverOut'/><Transform DEF='Mover'/>"
      "</Group></Scene></X3D>";
  const char *vrmlChild =
      "#X3D V4.0 utf8\nGroup { EXPORT Mover AS MoverOut\n"
      "  children [ DEF Mover Transform { } ] }\n";
  const char *jsonChild = R"({"X3D":{"@version":"4.0","Scene":{"-children":[
    {"Group":{"-children":[{"EXPORT":{"@localDEF":"Mover","@AS":"MoverOut"}},{"Transform":{"@DEF":"Mover"}}]}}
  ]}}})";
  const char *xmlParent =
      "<X3D version='4.0'><Scene><Group>"
      "<Inline DEF='Inl' url='\"child\"'/><Transform DEF='Mover'/><Transform DEF='T'/>"
      "<IMPORT inlineDEF='Inl' importedDEF='MoverOut' AS='M'/>"
      "<ROUTE fromNode='T' fromField='translation_changed' toNode='M' toField='set_translation'/>"
      "</Group></Scene></X3D>";
  const char *vrmlParent =
      "#X3D V4.0 utf8\nGroup { children [ DEF Inl Inline { url \"child\" } "
      "DEF Mover Transform {} DEF T Transform {} ]\n"
      "  IMPORT Inl.MoverOut AS M\n"
      "  ROUTE T.translation_changed TO M.set_translation }\n";
  const char *jsonParent = R"({"X3D":{"@version":"4.0","Scene":{"-children":[
    {"Group":{"-children":[
      {"Inline":{"@DEF":"Inl","@url":["child"]}},{"Transform":{"@DEF":"Mover"}},
      {"IMPORT":{"@inlineDEF":"Inl","@importedDEF":"MoverOut","@AS":"M"}},
      {"Transform":{"@DEF":"T"}},
      {"ROUTE":{"@fromNode":"T","@fromField":"translation_changed","@toNode":"M","@toField":"set_translation"}}
    ]}}
  ]}}})";
  for (const char *child : {xmlChild, vrmlChild, jsonChild})
    for (const char *parent : {xmlParent, vrmlParent, jsonParent}) {
      CAPTURE(parent);
      CAPTURE(child);
      auto resolver = [&](const std::vector<std::string> &,
                          const std::string &) -> std::shared_ptr<runtime::Scene> {
        auto sub = codec::parseDocument(child);
        return std::make_shared<runtime::Scene>(std::move(sub.scene));
      };
      auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                      codec::localFileProtoResolver, resolver);
      REQUIRE(doc.scene.imports.size() == 1);
      auto imported = std::dynamic_pointer_cast<nodes::Transform>(doc.scene.resolve("M"));
      auto local = std::dynamic_pointer_cast<nodes::Transform>(doc.scene.resolve("Mover"));
      REQUIRE(imported);
      REQUIRE(local);
      CHECK(imported->getDEF() == "Mover");
      CHECK(imported != local);
      REQUIRE(doc.scene.routes.size() == 1);
      CHECK(doc.scene.routes.front().to.lock() == imported);
      const auto driver = doc.scene.resolve("T");
      REQUIRE(driver);
      runtime::X3DExecutionContext context;
      context.buildSceneGraph(doc.scene);
      context.buildFrom(doc.scene);
      const core::SFVec3f value{1, 2, 3};
      context.postEvent(driver.get(), "translation", std::any(value));
      context.tick(1);
      CHECK(imported->getTranslation() == value);
      CHECK(local->getTranslation() == core::SFVec3f{});
    }
}

// A nested IMPORT in a PROTO body stays in the body; EXPORT is not allowed there
// (§9.2.6) and is reported rather than kept.
TEST_CASE("import_export_nested_in_proto_body") {
  auto doc = codec::parseDocument(
      "<X3D version='4.0'><Scene><ProtoDeclare name='P'><ProtoBody><Group>"
      "<Inline DEF='I' url='\"child\"'/><IMPORT inlineDEF='I' importedDEF='E' AS='L'/>"
      "<Transform DEF='X'/><EXPORT localDEF='X'/>"
      "</Group></ProtoBody></ProtoDeclare></Scene></X3D>");
  REQUIRE(doc.scene.protoDeclarations.size() == 1);
  CHECK(doc.scene.protoDeclarations[0]->body.imports.size() == 1);
  CHECK(doc.scene.imports.empty());
  CHECK(doc.scene.exports.empty());
  bool reported = false;
  for (const auto &w : doc.readerWarnings)
    reported = reported || w.detail.find("EXPORT inside a PROTO body") != std::string::npos;
  CHECK(reported);
}

TEST_CASE("import_requires_explicit_export") {
  const char *parent =
      "<X3D version='4.0'><Scene>"
      "<Inline DEF='Inl' url='child.x3d'/>"
      "<IMPORT inlineDEF='Inl' importedDEF='Private' AS='Leak'/>"
      "</Scene></X3D>";
  const char *child =
      "<X3D version='4.0'><Scene><Transform DEF='Private'/></Scene></X3D>";
  auto resolver = [&](const std::vector<std::string> &,
                      const std::string &) -> std::shared_ptr<runtime::Scene> {
    auto sub = codec::parseDocument(child);
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };
  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);
  CHECK(doc.scene.defs.count("Leak") == 0);
}

TEST_CASE("IMPORT follows its Inline in its own declaration and PROTO cannot EXPORT") {
  const char *xml = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <IMPORT inlineDEF="Outer" importedDEF="Remote" AS="Early"/>
    <Inline DEF="Outer" url='"outer"'/>
    <IMPORT inlineDEF="Outer" importedDEF="Remote" AS="Ready"/>
    <ProtoDeclare name="Wrapper"><ProtoBody><Group>
      <Inline DEF="Local" url='"local"'/>
      <IMPORT inlineDEF="Local" importedDEF="Remote" AS="Here"/>
      <Transform DEF="Source"/>
      <ROUTE fromNode="Source" fromField="translation_changed" toNode="Here" toField="set_translation"/>
      <EXPORT localDEF="Local" AS="Leak"/>
      <ProtoDeclare name="Inner"><ProtoBody><Group>
        <IMPORT inlineDEF="Local" importedDEF="Remote" AS="ParentAlias"/>
        <Inline DEF="Local" url='"inner"'/>
        <IMPORT inlineDEF="Local" importedDEF="Remote" AS="InnerAlias"/>
        <Transform DEF="Source"/>
        <ROUTE fromNode="Source" fromField="translation_changed" toNode="ParentAlias" toField="set_translation"/>
        <ROUTE fromNode="Source" fromField="translation_changed" toNode="InnerAlias" toField="set_translation"/>
        <EXPORT localDEF="Local" AS="InnerLeak"/>
      </Group></ProtoBody></ProtoDeclare>
      <ProtoInstance name="Inner"/>
    </Group></ProtoBody></ProtoDeclare>
    <ProtoInstance name="Wrapper"/>
    <Transform DEF="Published"/><EXPORT localDEF="Published"/>
  </Scene></X3D>)";
  const char *classic = R"(#X3D V4.0 utf8
    PROFILE Immersive
    IMPORT Outer.Remote AS Early
    DEF Outer Inline { url ["outer"] }
    IMPORT Outer.Remote AS Ready
    PROTO Wrapper [] { Group {
      children [ DEF Local Inline { url ["local"] } DEF Source Transform {} ]
      IMPORT Local.Remote AS Here
      ROUTE Source.translation_changed TO Here.set_translation
      EXPORT Local AS Leak
    }
      PROTO Inner [] { Group {
        IMPORT Local.Remote AS ParentAlias
        children [ DEF Local Inline { url ["inner"] } DEF Source Transform {} ]
        IMPORT Local.Remote AS InnerAlias
        ROUTE Source.translation_changed TO ParentAlias.set_translation
        ROUTE Source.translation_changed TO InnerAlias.set_translation
        EXPORT Local AS InnerLeak
      } }
      Inner {}
    }
    Wrapper {}
    DEF Published Transform {} EXPORT Published
  )";
  const char *json = R"({"X3D":{"@profile":"Immersive","@version":"4.0","Scene":{"-children":[
    {"IMPORT":{"@inlineDEF":"Outer","@importedDEF":"Remote","@AS":"Early"}},
    {"Inline":{"@DEF":"Outer","@url":["outer"]}},
    {"IMPORT":{"@inlineDEF":"Outer","@importedDEF":"Remote","@AS":"Ready"}},
    {"ProtoDeclare":{"@name":"Wrapper","ProtoBody":{"-children":[
      {"Group":{"-children":[
        {"Inline":{"@DEF":"Local","@url":["local"]}},
        {"IMPORT":{"@inlineDEF":"Local","@importedDEF":"Remote","@AS":"Here"}},
        {"Transform":{"@DEF":"Source"}},
        {"ROUTE":{"@fromNode":"Source","@fromField":"translation_changed","@toNode":"Here","@toField":"set_translation"}},
        {"EXPORT":{"@localDEF":"Local","@AS":"Leak"}},
        {"ProtoDeclare":{"@name":"Inner","ProtoBody":{
          "EXPORT":{"@localDEF":"Local","@AS":"InnerLeak"},
          "-children":[{"Group":{"-children":[
            {"IMPORT":{"@inlineDEF":"Local","@importedDEF":"Remote","@AS":"ParentAlias"}},
            {"Inline":{"@DEF":"Local","@url":["inner"]}},
            {"IMPORT":{"@inlineDEF":"Local","@importedDEF":"Remote","@AS":"InnerAlias"}},
            {"Transform":{"@DEF":"Source"}},
            {"ROUTE":{"@fromNode":"Source","@fromField":"translation_changed","@toNode":"ParentAlias","@toField":"set_translation"}},
            {"ROUTE":{"@fromNode":"Source","@fromField":"translation_changed","@toNode":"InnerAlias","@toField":"set_translation"}}
          ]}}]
        }}},
        {"ProtoInstance":{"@name":"Inner"}}
      ]}}
    ]}}},
    {"ProtoInstance":{"@name":"Wrapper"}},
    {"Transform":{"@DEF":"Published"}},{"EXPORT":{"@localDEF":"Published"}}
  ]}}})";
  for (const char *source : {xml, classic, json}) {
    CAPTURE(source[0]);
    const auto doc = codec::parseDocument(source, codec::Encoding::Unknown, {}, {}, aliasFixture);
    CHECK_FALSE(doc.scene.resolve("Early"));
    const auto ready = doc.scene.resolve("Ready");
    REQUIRE(ready);
    CHECK(ready->getDEF() == "outer");
    REQUIRE(doc.scene.exports.size() == 1);
    CHECK(runtime::scene_names::exportedNode(doc.scene, "Published") == doc.scene.resolve("Published"));
    CHECK_FALSE(runtime::scene_names::exportedNode(doc.scene, "Leak"));
    CHECK_FALSE(runtime::scene_names::exportedNode(doc.scene, "InnerLeak"));
    std::vector<std::string> destinations;
    destinations.reserve(doc.scene.resolvedInlineRoutes.size());
    for (const auto &route : doc.scene.resolvedInlineRoutes) destinations.push_back(route.to->getDEF());
    std::ranges::sort(destinations);
    const std::vector<std::string> expected{"inner", "local"};
    CHECK(destinations == expected);
    const auto report = runtime::validate(doc);
    const auto errors = [&](std::string_view phrase) {
      return std::ranges::count_if(report.diagnostics, [&](const auto &entry) {
        return entry.category == runtime::DiagnosticCategory::Syntax &&
               entry.severity == runtime::DiagnosticSeverity::Error &&
               entry.message.find(phrase) != std::string::npos;
      });
    };
    CHECK(errors("IMPORT must follow the Inline") == 2);
    CHECK(errors("EXPORT inside a PROTO body") == 2);
  }
}

TEST_CASE("inline_load_true_event_expands_content") {
  const char *parent =
      "<X3D version='4.0'><Scene>"
      "<Inline DEF='Inl' load='false' url='child.x3d'/>"
      "</Scene></X3D>";
  const char *child = "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  int resolves = 0;
  auto resolver = [&](const std::vector<std::string> &,
                      const std::string &) -> std::shared_ptr<runtime::Scene> {
    ++resolves;
    auto sub = codec::parseDocument(child);
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };
  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);
  REQUIRE(resolves == 0);
  auto inl = doc.scene.resolve("Inl");
  REQUIRE(inl != nullptr);
  runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  runtime::attachStandardRuntime(doc.scene, ctx, nullptr, resolver);
  runtime::extract::SceneExtractor extractor(ctx, doc.scene);
  CHECK(extractor.fullSnapshot().added.empty());
  ctx.postEvent(inl.get(), "load", std::any(core::SFBool{true}));
  ctx.tick(1.0);
  CHECK(resolves == 1);
  CHECK(sceneHasType(doc.scene, "Shape"));
  CHECK(extractor.delta().added.size() == 1);
  CHECK(extractor.fullSnapshot().added.size() == 1);
}

TEST_CASE("inline_late_load_wires_import_route") {
  const char *parent =
      "<X3D version='4.0'><Scene>"
      "<Inline DEF='Inl' load='false' url='child.x3d'/>"
      "<IMPORT inlineDEF='Inl' importedDEF='Mover' AS='Imported'/>"
      "<Transform DEF='Driver'/>"
      "<ROUTE fromNode='Driver' fromField='translation_changed' "
      "toNode='Imported' toField='set_translation'/>"
      "</Scene></X3D>";
  const char *child =
      "<X3D version='4.0'><Scene><Transform DEF='Mover' visible='false'/>"
      "<TimeSensor DEF='Clock' cycleInterval='10'/>"
      "<ROUTE fromNode='Clock' fromField='isActive' "
      "toNode='Mover' toField='visible'/>"
      "<EXPORT localDEF='Mover'/></Scene></X3D>";
  auto resolver = [&](const std::vector<std::string> &,
                      const std::string &) -> std::shared_ptr<runtime::Scene> {
    auto sub = codec::parseDocument(child);
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };
  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);
  REQUIRE(doc.scene.resolve("Imported") == nullptr);
  auto inl = doc.scene.resolve("Inl");
  auto driver = doc.scene.resolve("Driver");
  REQUIRE(inl != nullptr);
  REQUIRE(driver != nullptr);
  runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  runtime::attachStandardRuntime(doc.scene, ctx, nullptr, resolver);
  ctx.postEvent(inl.get(), "load", std::any(core::SFBool{true}));
  ctx.tick(1.0);
  auto target = std::dynamic_pointer_cast<nodes::Transform>(
      doc.scene.resolve("Imported"));
  REQUIRE(target != nullptr);
  ctx.postEvent(driver.get(), "translation", std::any(core::SFVec3f{1, 2, 3}));
  ctx.tick(2.0);
  CHECK(target->getVisible()); // newly enrolled TimeSensor fired the child ROUTE
  CHECK(target->getTranslation() == core::SFVec3f{1, 2, 3});
}

TEST_CASE("inline_nested_late_load_appears_in_delta") {
  const char *parent =
      "<X3D version='4.0'><Scene><Transform translation='5 0 0'>"
      "<Inline DEF='Inl' load='false' url='child.x3d'/>"
      "</Transform></Scene></X3D>";
  const char *child =
      "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  auto resolver = [&](const std::vector<std::string> &,
                      const std::string &) -> std::shared_ptr<runtime::Scene> {
    auto sub = codec::parseDocument(child);
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };
  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);
  auto inl = doc.scene.resolve("Inl");
  REQUIRE(inl != nullptr);
  runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  runtime::attachStandardRuntime(doc.scene, ctx, nullptr, resolver);
  runtime::extract::SceneExtractor extractor(ctx, doc.scene);
  CHECK(extractor.fullSnapshot().added.empty());
  ctx.postEvent(inl.get(), "load", std::any(core::SFBool{true}));
  ctx.tick(1.0);
  auto delta = extractor.delta();
  REQUIRE(delta.added.size() == 1);
  CHECK(extractor.item(delta.added[0]).worldTransform.m[12] == doctest::Approx(5.0));
  const auto bounds = ctx.worldBounds(inl.get());
  REQUIRE_FALSE(bounds.empty);
  CHECK(bounds.min == core::SFVec3f{4, -1, -1});
  CHECK(bounds.max == core::SFVec3f{6, 1, 1});
}

TEST_CASE("inline_load_unload_reload_detaches_content_and_reports_removal") {
  const char *parent =
      "<X3D version='4.0'><Scene><Viewpoint DEF='Outside'/>"
      "<Inline DEF='Inl' load='false' url='one.x3d'/>"
      "<IMPORT inlineDEF='Inl' importedDEF='Mover' AS='Imported'/>"
      "<Transform DEF='Driver'/>"
      "<ROUTE fromNode='Driver' fromField='translation_changed' "
      "toNode='Imported' toField='set_translation'/>"
      "</Scene></X3D>";
  const char *child =
      "<X3D version='4.0'><Scene><Transform DEF='Mover'>"
      "<Shape><Box/></Shape></Transform><Viewpoint DEF='Inside'/>"
      "<TimeSensor DEF='Clock' cycleInterval='10'/>"
      "<EXPORT localDEF='Mover'/></Scene></X3D>";
  int resolves = 0;
  auto resolver = [&](const std::vector<std::string> &,
                      const std::string &) -> std::shared_ptr<runtime::Scene> {
    ++resolves;
    auto sub = codec::parseDocument(child);
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };
  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);
  auto inl = std::dynamic_pointer_cast<nodes::Inline>(doc.scene.resolve("Inl"));
  auto driver = doc.scene.resolve("Driver");
  REQUIRE(inl != nullptr);
  REQUIRE(driver != nullptr);
  runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  runtime::attachStandardRuntime(doc.scene, ctx, nullptr, resolver);
  runtime::extract::SceneExtractor extractor(ctx, doc.scene);
  extractor.fullSnapshot();

  ctx.postEvent(inl.get(), "load", std::any(core::SFBool{true}));
  ctx.tick(1.0);
  REQUIRE(extractor.delta().added.size() == 1);
  auto loaded = doc.scene.expandedInlineScenes.at(inl);
  auto mover = std::dynamic_pointer_cast<nodes::Transform>(loaded->resolve("Mover"));
  auto inside = std::dynamic_pointer_cast<nodes::Viewpoint>(loaded->resolve("Inside"));
  auto clock = std::dynamic_pointer_cast<nodes::TimeSensor>(loaded->resolve("Clock"));
  REQUIRE(mover != nullptr);
  REQUIRE(inside != nullptr);
  REQUIRE(clock != nullptr);
  ctx.postEvent(inside.get(), "set_bind", std::any(core::SFBool{true}));
  ctx.tick(2.0);
  CHECK(ctx.boundViewpoint() == inside.get());
  extractor.delta();

  ctx.postEvent(inl.get(), "load", std::any(core::SFBool{false}));
  ctx.postEvent(driver.get(), "translation", std::any(core::SFVec3f{4, 5, 6}));
  ctx.tick(3.0);
  CHECK(doc.scene.resolve("Imported") == nullptr);
  CHECK(ctx.boundViewpoint() != inside.get());
  CHECK_FALSE(inside->getIsBound());
  CHECK(extractor.delta().removed.size() == 1);
  CHECK(extractor.fullSnapshot().added.empty());
  CHECK_FALSE(sceneHasType(doc.scene, "Shape"));
  const auto before = mover->getTranslation();
  ctx.postEvent(driver.get(), "translation", std::any(core::SFVec3f{7, 8, 9}));
  ctx.postEvent(clock.get(), "enabled", std::any(core::SFBool{false}));
  ctx.tick(4.0);
  CHECK(mover->getTranslation() == before);
  CHECK(clock->getEnabled());
  CHECK(ctx.writeField(mover.get(), "translation", std::any(core::SFVec3f{1, 1, 1})) ==
        runtime::FieldWriteResult::DetachedNode);

  ctx.postEvent(inl.get(), "load", std::any(core::SFBool{true}));
  ctx.tick(5.0);
  CHECK(resolves == 2);
  CHECK(extractor.delta().added.size() == 1);
  CHECK(doc.scene.resolve("Imported") != nullptr);
  auto replacement = std::dynamic_pointer_cast<nodes::Transform>(doc.scene.resolve("Imported"));
  REQUIRE(replacement != nullptr);
  ctx.postEvent(driver.get(), "translation", std::any(core::SFVec3f{2, 3, 4}));
  ctx.tick(6.0);
  CHECK(replacement->getTranslation() == core::SFVec3f{2, 3, 4});
}

TEST_CASE("inline_url_change_replaces_loaded_content") {
  const char *parent =
      "<X3D version='4.0'><Scene>"
      "<Inline DEF='Inl' url='one.x3d'/>"
      "<IMPORT inlineDEF='Inl' importedDEF='Mover' AS='Imported'/>"
      "</Scene></X3D>";
  auto resolver = [&](const std::vector<std::string> &urls,
                      const std::string &) -> std::shared_ptr<runtime::Scene> {
    const bool second = !urls.empty() && urls.front() == "two.x3d";
    const char *first =
        "<X3D version='4.0'><Scene><Transform DEF='Mover'>"
        "<Shape><Box/></Shape></Transform><EXPORT localDEF='Mover'/></Scene></X3D>";
    const char *next =
        "<X3D version='4.0'><Scene><Transform DEF='Mover'>"
        "<Shape><Sphere/></Shape></Transform><EXPORT localDEF='Mover'/></Scene></X3D>";
    auto sub = codec::parseDocument(second ? next : first);
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };
  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);
  auto inl = std::dynamic_pointer_cast<nodes::Inline>(doc.scene.resolve("Inl"));
  auto old = doc.scene.resolve("Imported");
  REQUIRE(inl != nullptr);
  REQUIRE(old != nullptr);
  runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  runtime::attachStandardRuntime(doc.scene, ctx, nullptr, resolver);
  runtime::extract::SceneExtractor extractor(ctx, doc.scene);
  REQUIRE(extractor.fullSnapshot().added.size() == 1);
  ctx.postEvent(inl.get(), "url", std::any(core::MFString{"two.x3d"}));
  ctx.tick(1.0);
  auto delta = extractor.delta();
  CHECK(delta.removed.size() == 1);
  CHECK(delta.added.size() == 1);
  CHECK(doc.scene.resolve("Imported") != old);
  CHECK(sceneHasType(doc.scene, "Sphere"));
  CHECK_FALSE(sceneHasType(doc.scene, "Box"));
}

TEST_CASE("nested_inline_loaded_with_parent_can_unload") {
  const char *parent =
      "<X3D version='4.0'><Scene><Inline DEF='Outer' load='false' url='outer.x3d'/>"
      "</Scene></X3D>";
  std::function<std::shared_ptr<runtime::Scene>(
      const std::vector<std::string> &, const std::string &)> resolver;
  resolver = [&](const std::vector<std::string> &urls,
                 const std::string &) -> std::shared_ptr<runtime::Scene> {
    const bool outer = !urls.empty() && urls.front() == "outer.x3d";
    const char *xml = outer
        ? "<X3D version='4.0'><Scene><Inline DEF='Inner' url='inner.x3d'/></Scene></X3D>"
        : "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
    auto sub = codec::parseDocument(xml, codec::Encoding::Unknown, "",
                                    codec::localFileProtoResolver, resolver);
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };
  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);
  auto outer = std::dynamic_pointer_cast<nodes::Inline>(doc.scene.resolve("Outer"));
  REQUIRE(outer != nullptr);
  runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  runtime::attachStandardRuntime(doc.scene, ctx, nullptr, resolver);
  runtime::extract::SceneExtractor extractor(ctx, doc.scene);
  extractor.fullSnapshot();
  ctx.postEvent(outer.get(), "load", std::any(core::SFBool{true}));
  ctx.tick(1.0);
  REQUIRE(extractor.delta().added.size() == 1);
  const auto scope = doc.scene.expandedInlineScenes.at(outer);
  const auto inner = scope->resolve("Inner");
  REQUIRE(inner);
  REQUIRE(scope->expandedInlineScenes.contains(inner));
  std::weak_ptr<runtime::Scene> retired = scope->expandedInlineScenes.at(inner);
  ctx.postEvent(inner.get(), "load", std::any(core::SFBool{false}));
  ctx.tick(2.0);
  CHECK(extractor.delta().removed.size() == 1);
  CHECK_FALSE(sceneHasType(doc.scene, "Shape"));
  CHECK_FALSE(scope->expandedInlineScenes.contains(inner));
  CHECK(retired.expired());
  ctx.postEvent(inner.get(), "load", std::any(core::SFBool{true}));
  ctx.tick(2.5);
  REQUIRE(scope->expandedInlineScenes.contains(inner));
  CHECK(scope->expandedInlineScenes.at(inner) == doc.scene.expandedInlineScenes.at(inner));
  ctx.postEvent(outer.get(), "load", std::any(core::SFBool{false}));
  ctx.tick(3.0);
  CHECK(doc.scene.expandedInlineScenes.empty());
}

TEST_CASE("inline_repeated_replacement_drops_unowned_nodes") {
  const char *parent =
      "<X3D version='4.0'><Scene><Inline DEF='Inl' load='false' url='a.x3d'/>"
      "</Scene></X3D>";
  auto resolver = [&](const std::vector<std::string> &,
                      const std::string &) -> std::shared_ptr<runtime::Scene> {
    auto sub = codec::parseDocument(
        "<X3D version='4.0'><Scene><TimeSensor cycleInterval='10'/>"
        "<Shape><Box/></Shape></Scene></X3D>");
    return std::make_shared<runtime::Scene>(std::move(sub.scene));
  };
  auto doc = codec::parseDocument(parent, codec::Encoding::Unknown, "",
                                  codec::localFileProtoResolver, resolver);
  auto inl = std::dynamic_pointer_cast<nodes::Inline>(doc.scene.resolve("Inl"));
  REQUIRE(inl != nullptr);
  runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  runtime::attachStandardRuntime(doc.scene, ctx, nullptr, resolver);
  runtime::extract::SceneExtractor extractor(ctx, doc.scene);
  extractor.fullSnapshot();
  ctx.postEvent(inl.get(), "load", std::any(core::SFBool{true}));
  ctx.tick(1.0);
  extractor.delta();
  for (int i = 0; i < 12; ++i) {
    ctx.postEvent(inl.get(), "url",
                  std::any(core::MFString{i % 2 ? "a.x3d" : "b.x3d"}));
    ctx.tick(2.0 + i);
    auto d = extractor.delta();
    CHECK(d.added.size() == 1);
    CHECK(d.removed.size() == 1);
  }
}

TEST_CASE("metadata_worldinfo_xml_roundtrip") {
  const char *xml =
      "<X3D version='4.0'><Scene><WorldInfo title='audit' info='\"one\"'>"
      "<MetadataSet containerField='metadata' name='set' reference='test'>"
      "<MetadataBoolean name='b' value='true false'/>"
      "<MetadataDouble name='d' value='1.25'/>"
      "<MetadataFloat name='f' value='2.5'/>"
      "<MetadataInteger name='i' value='3'/>"
      "<MetadataString name='s' value='\"text\"'/>"
      "</MetadataSet></WorldInfo></Scene></X3D>";
  auto doc = codec::parseDocument(xml);
  codec::XmlWriter writer;
  auto back = codec::parseDocument(writer.writeDocument(doc));
  for (const char *type : {"WorldInfo", "MetadataSet", "MetadataBoolean",
                           "MetadataDouble", "MetadataFloat", "MetadataInteger",
                           "MetadataString"})
    CHECK(sceneHasType(back.scene, type));
}

TEST_CASE("proto_peer_timesensor_remains_active") {
  const char *xml =
      "<X3D version='4.0'><Scene>"
      "<ProtoDeclare name='P'><ProtoBody>"
      "<Transform DEF='X'/><TimeSensor DEF='T' cycleInterval='10'/>"
      "<ROUTE fromNode='T' fromField='isActive' toNode='X' toField='visible'/>"
      "</ProtoBody></ProtoDeclare><ProtoInstance name='P'/>"
      "</Scene></X3D>";
  auto doc = codec::parseDocument(xml);
  nodes::TimeSensor *peer = nullptr;
  for (const auto &r : doc.scene.resolvedProtoRoutes)
    if (r.from && r.from->nodeTypeName() == "TimeSensor")
      peer = dynamic_cast<nodes::TimeSensor *>(r.from.get());
  REQUIRE(peer != nullptr);
  auto control = std::make_shared<nodes::TimeSensor>();
  control->setCycleInterval(10.0);
  doc.scene.addRootNode(control);
  runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  runtime::attachStandardRuntime(doc.scene, ctx);
  ctx.tick(0.1);
  CHECK(control->X3DTimeDependentNode::getIsActive());
  CHECK(peer->X3DTimeDependentNode::getIsActive());
}

// ADR-0033 below the top level: a PROTO body that declares its own
// built-in-named PROTO, and instances of that name in the body and in a
// fieldValue, all get the built-in.
TEST_CASE("proto_shadow_nested_declarations_and_instances") {
  const char *xml =
      "<X3D version='4.0'><Scene>"
      "<ProtoDeclare name='Outer'><ProtoBody>"
      "<ProtoDeclare name='Box'><ProtoBody><Sphere/></ProtoBody></ProtoDeclare>"
      "<Shape><ProtoInstance name='Box' containerField='geometry'/></Shape>"
      "</ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='Outer'/>"
      "</Scene></X3D>";
  auto doc = codec::parseDocument(xml);
  CHECK(hasBuiltinShadow(doc, "Box"));
  CHECK(sceneHasType(doc.scene, "Box"));
  CHECK_FALSE(sceneHasType(doc.scene, "Sphere"));
}

TEST_CASE("ClassicVRML without a header keeps its first line") {
  auto doc = codec::parseDocument("Shape { geometry Box { } }\nGroup { }\n",
                                  codec::Encoding::ClassicVRML);
  CHECK(doc.scene.rootNodes.size() == 2);
  CHECK(sceneHasType(doc.scene, "Box"));
}

TEST_CASE("ClassicVRML: an unparseable header version declares nothing") {
  auto doc = codec::parseDocument("#X3D Vbeta utf8\nGroup { }\n", codec::Encoding::ClassicVRML);
  CHECK_FALSE(doc.versionDeclared);
  CHECK(doc.version != "beta");
}

TEST_CASE("ClassicVRML: an enum field with no value does not eat the closing brace") {
  auto doc = codec::parseDocument("#X3D V4.0 utf8\nFog { fogType }\nGroup { }\n",
                                  codec::Encoding::ClassicVRML);
  CHECK(doc.scene.rootNodes.size() == 2);
}

TEST_CASE("JSON numbers past double range overflow or underflow instead of failing") {
  CHECK(std::isinf(x3d::json::parseComplete("1e400")->number));
  CHECK(x3d::json::parseComplete("-1e400")->number < 0);
  CHECK(x3d::json::parseComplete("1e-400")->number == 0.0);
  CHECK(x3d::json::parseComplete("0.5")->number == 0.5);
  CHECK_THROWS(x3d::json::parseComplete("1.e5"));
  // The magnitude, not the exponent's sign, decides: 1 followed by 400 zeros
  // times 10^-1 is 1e399; 400 zeros after the point then 1, times 10, is 1e-400.
  CHECK(std::isinf(x3d::json::parseComplete("1" + std::string(400, '0') + "e-1")->number));
  CHECK(x3d::json::parseComplete("0." + std::string(400, '0') + "1e+1")->number == 0.0);
  CHECK(std::isinf(x3d::json::parseComplete("1" + std::string(400, '0'))->number));
  CHECK(x3d::json::parseComplete("0." + std::string(400, '0') + "1")->number == 0.0);
  CHECK(std::isinf(x3d::json::parseComplete("12.5e99999999999999999999")->number));
}

namespace {
std::vector<const ReaderWarning *> warningsOf(const runtime::X3DDocument &doc,
                                              ReaderWarning::Kind kind) {
  std::vector<const ReaderWarning *> out;
  for (const auto &w : doc.readerWarnings)
    if (w.kind == kind) out.push_back(&w);
  return out;
}
} // namespace

TEST_CASE("an unknown field name is an UnknownField reader warning in every reader") {
  const auto check = [](const runtime::X3DDocument &doc) {
    const auto unknown = warningsOf(doc, ReaderWarning::Kind::UnknownField);
    REQUIRE(unknown.size() == 1);
    CHECK(unknown.front()->detail.find("'translaton'") != std::string::npos);
    CHECK_FALSE(unknown.front()->preserved);
  };
  SUBCASE("XML") {
    check(codec::parseDocument(
        "<X3D version='4.0'><Scene><Transform translaton='1 2 3' "
        "xmlns:foo='urn:x'/></Scene></X3D>"));
  }
  SUBCASE("ClassicVRML") {
    check(codec::parseDocument("#X3D V4.0 utf8\nTransform { translaton 1 2 3 }\n",
                               codec::Encoding::ClassicVRML));
  }
  SUBCASE("VRML97") {
    check(codec::parseDocument("#VRML V2.0 utf8\nTransform { translaton 1 2 3 }\n",
                               codec::Encoding::VRML97));
  }
  SUBCASE("JSON") {
    check(codec::parseDocument(
        R"({"X3D":{"@version":"4.0","Scene":{"-children":[)"
        R"({"Transform":{"@translaton":[1,2,3]}}]}}})",
        codec::Encoding::JSON));
  }
}

TEST_CASE("a child whose containerField the parent lacks is placed and noted") {
  // Coordinate defaults to containerField 'coord'; NurbsPositionInterpolator
  // keeps its control points in 'controlPoint'.
  const auto check = [](const runtime::X3DDocument &doc) {
    const auto placed = warningsOf(doc, ReaderWarning::Kind::UnknownField);
    REQUIRE(placed.size() == 1);
    CHECK(placed.front()->detail.find("placed in 'controlPoint'") != std::string::npos);
    CHECK(placed.front()->detail.find("no field 'coord'") != std::string::npos);
    CHECK(placed.front()->preserved);
    REQUIRE(doc.scene.rootNodes.size() == 1);
    const auto &root = *doc.scene.rootNodes.front();
    const auto *f = codec::build::findField(root.fields(), "controlPoint");
    REQUIRE(f);
    CHECK(std::any_cast<std::shared_ptr<x3d::nodes::X3DNode>>(f->get(root)));
  };
  SUBCASE("XML") {
    check(codec::parseDocument("<X3D version='4.0'><Scene><NurbsPositionInterpolator>"
                               "<Coordinate point='0 0 0 1 0 0'/>"
                               "</NurbsPositionInterpolator></Scene></X3D>"));
  }
  SUBCASE("JSON") {
    check(codec::parseDocument(
        R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"NurbsPositionInterpolator":)"
        R"({"-coord":[{"Coordinate":{"@point":[0,0,0,1,0,0]}}]}}]}}})",
        codec::Encoding::JSON));
  }
  SUBCASE("an authored containerField is not noted") {
    auto doc = codec::parseDocument("<X3D version='4.0'><Scene><NurbsPositionInterpolator>"
                                    "<Coordinate containerField='controlPoint'/>"
                                    "</NurbsPositionInterpolator></Scene></X3D>");
    CHECK(warningsOf(doc, ReaderWarning::Kind::UnknownField).empty());
  }
}

TEST_CASE("a child in an input-only node field is dropped with a warning, not a failed load") {
  // addChildren has no getter to append through; reading it used to throw
  // std::bad_function_call out of the JSON and ClassicVRML readers.
  const auto check = [](const runtime::X3DDocument &doc) {
    const auto dropped = warningsOf(doc, ReaderWarning::Kind::UnknownField);
    REQUIRE(dropped.size() == 1);
    CHECK(dropped.front()->detail.find("'addChildren' cannot hold") != std::string::npos);
    CHECK_FALSE(dropped.front()->preserved);
    REQUIRE(doc.scene.rootNodes.size() == 2);
    CHECK(doc.scene.rootNodes.back()->nodeTypeName() == "Shape");
  };
  SUBCASE("XML") {
    check(codec::parseDocument("<X3D version='4.0'><Scene><Group>"
                               "<Transform containerField='addChildren'/></Group>"
                               "<Shape/></Scene></X3D>"));
  }
  SUBCASE("ClassicVRML") {
    check(codec::parseDocument(
        "#X3D V4.0 utf8\nGroup { addChildren [ Transform {} ] }\nShape {}\n",
        codec::Encoding::ClassicVRML));
  }
  SUBCASE("JSON") {
    check(codec::parseDocument(
        R"({"X3D":{"@version":"4.0","Scene":{"-children":[)"
        R"({"Group":{"-addChildren":[{"Transform":{}}]}},{"Shape":{}}]}}})",
        codec::Encoding::JSON));
  }
  SUBCASE("JSON fallback skips an input-only field") {
    // NurbsTrimmedSurface lists addTrimmingContour before controlPoint.
    auto doc = codec::parseDocument(
        R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"NurbsTrimmedSurface":)"
        R"({"-coord":[{"Coordinate":{}}]}}]}}})",
        codec::Encoding::JSON);
    const auto placed = warningsOf(doc, ReaderWarning::Kind::UnknownField);
    REQUIRE(placed.size() == 1);
    CHECK(placed.front()->detail.find("placed in 'controlPoint'") != std::string::npos);
  }
}

TEST_CASE("ClassicVRML syntax recoveries are Syntax reader warnings") {
  auto doc = codec::parseDocument(
      "#X3D V4.0 utf8\nGroup { children [ Transform {} } 42 \"str\" Group {} ] }\n",
      codec::Encoding::ClassicVRML);
  const auto syntax = warningsOf(doc, ReaderWarning::Kind::Syntax);
  REQUIRE(syntax.size() >= 2);
  bool straysBrace = false, skipsValue = false;
  for (const auto *w : syntax) {
    if (w->detail.find("stray '}'") != std::string::npos) straysBrace = w->preserved;
    if (w->detail.find("is not a node; the value is skipped") != std::string::npos) skipsValue = !w->preserved;
  }
  CHECK(straysBrace);
  CHECK(skipsValue);
}

TEST_CASE("an assumed VRML97 header is a preserved Syntax reader warning") {
  auto doc = codec::parseDocument("#VRML V2.0 latin1\nGroup {}\n", codec::Encoding::VRML97);
  const auto syntax = warningsOf(doc, ReaderWarning::Kind::Syntax);
  REQUIRE(syntax.size() == 1);
  CHECK(syntax.front()->preserved);
}

TEST_CASE("ClassicVRML unknown-node warning names the type token's line") {
  auto doc = codec::parseDocument("#X3D V4.0 utf8\nGroup { children [ Bogus\n\n\n] }\n",
                                  codec::Encoding::ClassicVRML);
  const auto unknown = warningsOf(doc, ReaderWarning::Kind::UnknownNode);
  REQUIRE(unknown.size() == 1);
  CHECK(unknown.front()->detail.find("(line 2)") != std::string::npos);
  // A stray word followed by another word names its own line too.
  auto prose = codec::parseDocument("#X3D V4.0 utf8\nhello\n\n\nTransform {}\n",
                                    codec::Encoding::ClassicVRML);
  const auto stray = warningsOf(prose, ReaderWarning::Kind::Syntax);
  REQUIRE(stray.size() == 1);
  CHECK(stray.front()->detail.find("'hello'") != std::string::npos);
  CHECK(stray.front()->detail.find("(line 2)") != std::string::npos);
  auto opaque = codec::parseDocument("#X3D V4.0 utf8\nBogusNode\n{\n}\n",
                                     codec::Encoding::ClassicVRML);
  const auto kept = warningsOf(opaque, ReaderWarning::Kind::UnknownNode);
  REQUIRE(kept.size() == 1);
  CHECK(kept.front()->detail.find("(line 2)") != std::string::npos);
}

TEST_CASE("an inline Script url body stays in the url") {
  // sourceCode wins over the url in ScriptSystem::scriptSource, so a copy made
  // at load would outlive a later set_url (§29.2.2).
  const auto source = [](const runtime::X3DDocument &doc) {
    const auto it = doc.scene.defs.find("S");
    REQUIRE(it != doc.scene.defs.end());
    return std::dynamic_pointer_cast<nodes::Script>(it->second)->getSourceCode();
  };
  const char *classic =
      "#X3D V4.0 utf8\nDEF S Script { url [ \"ecmascript:function f(){}\" \"good.js\" ] }\n";
  const char *json =
      R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"Script":{"@DEF":"S",)"
      R"("@url":["ecmascript:function f(){}","good.js"]}}]}}})";
  const char *xml =
      "<X3D version='4.0'><Scene><Script DEF='S' url='\"ecmascript:function f(){}\"'/></Scene></X3D>";
  CHECK(source(codec::parseDocument(classic, codec::Encoding::ClassicVRML)).empty());
  CHECK(source(codec::parseDocument(json, codec::Encoding::JSON)).empty());
  CHECK(source(codec::parseDocument(xml, codec::Encoding::XML)).empty());
}

TEST_CASE("malformed UTF-8 input is a Value reader warning") {
  auto doc = codec::parseDocument(
      "<X3D version='4.0'><Scene><WorldInfo title='a\xff" "b'/></Scene></X3D>");
  bool found = false;
  for (const auto *w : warningsOf(doc, ReaderWarning::Kind::Value))
    found = found || w->detail.find("not valid UTF-8") != std::string::npos;
  CHECK(found);
}
