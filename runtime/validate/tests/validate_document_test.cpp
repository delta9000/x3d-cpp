#include "validate_test_detail.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/OrthoViewpoint.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_document");

TEST_CASE("X3D 4.1 documents get the node checks of 4.0") {
  const auto errors = [](const std::string &version, const std::string &body) {
    const auto doc = parse(("<X3D version='" + version + "' profile='Full'><Scene>" + body +
                            "</Scene></X3D>").c_str());
    std::vector<std::string> out;
    for (const auto &d : sdk::validate(doc).diagnostics)
      if (d.severity == Severity::Error) out.push_back(bare(d.message));
    return out;
  };
  for (const std::string body : {
           "<Transform bboxSize='-2 1 1'/>",
           "<Background skyColor='0 0 1, 1 1 1'/>",
           "<PeriodicWave type='CUSTOM' optionsReal='0 1' optionsImag='0'/>",
           "<Anchor parameter='&quot;target&quot;'/>",
           "<LOD range='5 2'><Group/><Group/><Group/></LOD>",
           "<Shape><Disk2D innerRadius='2' outerRadius='1'/></Shape>",
           "<Shape><LineSet vertexCount='1'><Coordinate point='0 0 0'/></LineSet></Shape>",
           "<Viewpoint nearDistance='5' farDistance='2'/>",
           "<Box/>",
           "<HAnimJoint name='l_knee'/>",
           "<HAnimHumanoid name='a' version='2.0'><HAnimJoint name='x' containerField='skeleton' ulimit='1 2'/></HAnimHumanoid>"}) {
    CAPTURE(body);
    const auto expected = errors("4.0", body);
    CHECK_FALSE(expected.empty());
    const auto actual = errors("4.1", body);
    REQUIRE(actual.size() == expected.size());
    for (std::size_t i = 0; i < actual.size(); ++i)
      if (body != "<Box/>") CHECK(actual[i] == expected[i]);
  }
  CHECK(errors("4.1", "<Box/>").back() == "Box cannot be a root node in X3D 4.1");
  CHECK(errors("3.3", "<Transform bboxSize='-2 1 1'/>").empty());

  // 4.1 changed these H-Anim rules.
  const std::string human = "<HAnimHumanoid name='a' version='2.1'>"
      "<HAnimMotion loa='5' containerField='motions'/>"
      "<HAnimPose name='sit' containerField='poses'><HAnimJoint name='humanoid_root'/></HAnimPose>"
      "<HAnimJoint name='humanoid_root' containerField='skeleton'><Transform/></HAnimJoint></HAnimHumanoid>";
  for (const auto &message : errors("4.1", human)) CHECK(message == "");
}


namespace {

std::vector<sdk::Diagnostic> routeDiags(const char *xml) {
  return only(parse(xml), Category::Route);
}

bool has(const std::vector<sdk::Diagnostic> &diags, const std::string &needle) {
  for (const auto &d : diags)
    if (d.category == Category::Route && d.severity == Severity::Error &&
        d.message.find(needle) != std::string::npos)
      return true;
  return false;
}

} // namespace

TEST_CASE("validate distinguishes local USE from a reference crossing a StaticGroup boundary") {
  const auto valid = parse(R"(<X3D version="4.0" profile="Full"><Scene><StaticGroup>)"
                           R"(<Transform DEF="Local"/><Group><Transform USE="Local"/></Group>)"
                           R"(</StaticGroup></Scene></X3D>)");
  CHECK(only(valid, Category::Syntax).empty());

  for (const auto &doc : {
           parse(R"(<X3D version="4.0" profile="Full"><Scene><Transform DEF="Outer"/>)"
                 R"(<StaticGroup><Transform USE="Outer"/></StaticGroup></Scene></X3D>)"),
           sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\nStaticGroup { children [ DEF Inner Transform {} ] }\nUSE Inner\n",
                              sdk::Encoding::ClassicVRML),
           sdk::parseDocument(R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[)"
                              R"({"StaticGroup":{"-children":[{"Transform":{"@DEF":"Outer"}},)"
                              R"({"StaticGroup":{"-children":[{"Transform":{"@USE":"Outer"}}]}}]}}]}}})",
                              sdk::Encoding::JSON),
       }) {
    const auto diagnostics = only(doc, Category::Syntax);
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().severity == Severity::Error);
    CHECK(diagnostics.front().message.find("crosses a StaticGroup boundary") != std::string::npos);
  }
}

TEST_CASE("validate reports ROUTEs to or from StaticGroup descendants") {
  const auto issues = routeDiags(R"(<X3D version="4.0" profile="Full"><Scene>)"
      R"(<Transform DEF="Live"/><StaticGroup>)"
      R"(<Transform DEF="A"/><Transform DEF="B"/></StaticGroup>)"
      R"(<ROUTE fromNode="Live" fromField="translation_changed" toNode="A" toField="set_translation"/>)"
      R"(<ROUTE fromNode="A" fromField="translation_changed" toNode="Live" toField="set_translation"/>)"
      R"(<ROUTE fromNode="A" fromField="translation_changed" toNode="B" toField="set_translation"/>)"
      R"(</Scene></X3D>)");
  REQUIRE(issues.size() == 3);
  for (const auto &diagnostic : issues)
    CHECK(bare(diagnostic.message).ends_with("StaticGroup descendants cannot send or receive events"));
}

TEST_CASE("validate rejects ROUTEs through a StaticGroup descendant's PROTO interface") {
  const auto issues = routeDiags(R"(<X3D version="4.0" profile="Full"><Scene>)"
      R"(<ProtoDeclare name="Clock"><ProtoInterface>)"
      R"(<field name="time" type="SFTime" accessType="outputOnly"/>)"
      R"(</ProtoInterface><ProtoBody><WorldInfo/><TimeSensor>)"
      R"(<IS><connect nodeField="time" protoField="time"/></IS>)"
      R"(</TimeSensor></ProtoBody></ProtoDeclare>)"
      R"(<StaticGroup><ProtoInstance name="Clock" DEF="PrivateClock"/></StaticGroup>)"
      R"(<TimeSensor DEF="Live"/>)"
      R"(<ROUTE fromNode="PrivateClock" fromField="time" toNode="Live" toField="set_startTime"/>)"
      R"(</Scene></X3D>)");
  REQUIRE(issues.size() == 1);
  CHECK(bare(issues.front().message).ends_with("StaticGroup descendants cannot send or receive events"));
}

TEST_CASE("valid routes produce no diagnostics") {
  auto d = routeDiags(
      R"(<X3D version="4.0"><Scene><Transform DEF="T"/>)"
      R"(<TimeSensor DEF="C"/><PositionInterpolator DEF="P"/>)"
      R"(<ROUTE fromNode="C" fromField="fraction_changed" toNode="P" toField="set_fraction"/>)"
      R"(<ROUTE fromNode="P" fromField="value_changed" toNode="T" toField="set_translation"/>)"
      R"(</Scene></X3D>)");
  CHECK_MESSAGE((d.empty()), "valid routes produce no diagnostics");
}

TEST_CASE("an unknown DEF is reported") {
  auto d = routeDiags(
      R"(<X3D version="4.0"><Scene><Transform DEF="T"/><TimeSensor DEF="C"/>)"
      R"(<ROUTE fromNode="C" fromField="fraction_changed" toNode="X" toField="set_translation"/>)"
      R"(</Scene></X3D>)");
  CHECK_MESSAGE((has(d, "ROUTE C.fraction_changed TO X.set_translation: no node is DEF'd as 'X'")),
                "unknown DEF is reported");
}

TEST_CASE("a type mismatch is reported") {
  auto d = routeDiags(
      R"(<X3D version="4.0"><Scene><Transform DEF="T"/><TimeSensor DEF="C"/>)"
      R"(<ROUTE fromNode="C" fromField="fraction_changed" toNode="T" toField="set_translation"/>)"
      R"(</Scene></X3D>)");
  CHECK_MESSAGE((has(d, "ROUTE C.fraction_changed TO T.set_translation: type mismatch")),
                "type mismatch is reported");
}

TEST_CASE("ROUTE wire types agree across X3D 4.0 profiles") {
  for (const std::string profile : {"Core", "Interchange", "Interactive", "MPEG4Interactive",
                                    "Immersive", "Full", "CADInterchange", "MedicalInterchange"}) {
    CAPTURE(profile);
    const auto xml = "<X3D version='4.0' profile='" + profile + "'><Scene>"
        "<MetadataDouble DEF='Source'/><MetadataDouble DEF='Match'/><MetadataString DEF='Different'/>"
        "<ROUTE fromNode='Source' fromField='value_changed' toNode='Match' toField='set_value'/>"
        "<ROUTE fromNode='Source' fromField='value_changed' toNode='Different' toField='set_value'/>"
        "</Scene></X3D>";
    const auto diagnostics = routeDiags(xml.c_str());
    REQUIRE(diagnostics.size() == 1);
    CHECK(has(diagnostics, "ROUTE Source.value_changed TO Different.set_value: type mismatch"));
  }
}

TEST_CASE("an unknown field is reported") {
  auto d = routeDiags(
      R"(<X3D version="4.0"><Scene><Transform DEF="T"/><TimeSensor DEF="C"/>)"
      R"(<ROUTE fromNode="C" fromField="nope" toNode="T" toField="set_translation"/>)"
      R"(</Scene></X3D>)");
  CHECK_MESSAGE((has(d, "ROUTE C.nope TO T.set_translation")), "unknown field is reported");
}

TEST_CASE("IMPORTed names are not flagged") {
  // An IMPORTed name stays unresolved until its Inline loads; not an error.
  auto d = routeDiags(
      R"(<X3D version="4.0"><Scene><Transform DEF="T"/>)"
      R"(<Inline DEF="I" load="false" url='"missing.x3d"'/>)"
      R"(<IMPORT inlineDEF="I" importedDEF="Mover" AS="M"/>)"
      R"(<ROUTE fromNode="M" fromField="value_changed" toNode="T" toField="set_translation"/>)"
      R"(</Scene></X3D>)");
  CHECK_MESSAGE((!has(d, "no node is DEF'd as 'M'")), "IMPORTed names are not flagged");
}

TEST_CASE("the route check leaves the caller's scene as it was") {
  const auto doc = parse(
      R"(<X3D version="4.0" profile="Interchange"><Scene><Transform DEF="T"/><TimeSensor DEF="C"/>)"
      R"(<PositionInterpolator DEF="P"/>)"
      R"(<ROUTE fromNode="P" fromField="value_changed" toNode="T" toField="set_translation"/>)"
      R"(</Scene></X3D>)");
  const auto before = doc.scene.routes.front().to.lock();
  CHECK(sdk::validate(doc).valid());
  REQUIRE(doc.scene.routes.size() == 1);
  CHECK(doc.scene.routes.front().to.lock() == before);
}

TEST_CASE("validation checks each instance and all inherited rules on extension nodes") {
  struct Camera : x3d::nodes::OrthoViewpoint {
    std::string nodeTypeName() const override { return "Camera"; }
  };
  auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene/></X3D>)");
  auto invalid = std::make_shared<Camera>();
  invalid->setNearDistance(0);
  invalid->setFieldOfView({1, 1, 0, 0});
  auto reversed = std::make_shared<Camera>();
  reversed->setNearDistance(5);
  reversed->setFarDistance(4);
  doc.scene.rootNodes = {std::make_shared<Camera>(), invalid, reversed, invalid};
  sdk::collectRangeWarnings(doc.scene.rootNodes, doc.rangeWarnings);
  const auto diags = only(doc, Category::Range);
  REQUIRE(diags.size() == 3);
  CHECK(bare(diags[0].message) == "Camera.nearDistance: VIEWPOINT_CLIP_DISTANCE: expected -1 or a positive finite distance");
  CHECK(bare(diags[1].message) == "Camera.fieldOfView: FOV_EXTENT_ORDER: minimum extents must be less than maximum extents");
  CHECK(bare(diags[2].message) == "Camera.nearDistance must be less than farDistance");
}

TEST_CASE("validate checks the interfaces allowed at the X3D 4.0 scene root") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                         R"(<WorldInfo/><MetadataString name="label"/><GeoOrigin/><LayerSet/>)"
                         R"(<Shape><Box DEF="Geometry"/></Shape><Box USE="Geometry"/>)"
                         R"(<ProtoDeclare name="AppearancePrototype"><ProtoBody><Appearance/></ProtoBody></ProtoDeclare>)"
                         R"(<ProtoInstance name="AppearancePrototype"/>)"
                         R"(</Scene></X3D>)");
  const auto diags = only(doc, Category::Syntax);
  REQUIRE(diags.size() == 2);
  CHECK(bare(diags[0].message) == "Box cannot be a root node in X3D 4.0");
  CHECK(bare(diags[1].message) == "Appearance cannot be a root node in X3D 4.0");
}

TEST_CASE("validate reports duplicate and reserved prototype interface fields") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                         R"(<ProtoDeclare name="Outer"><ProtoInterface>)"
                         R"(<field name="flag" type="SFBool" accessType="initializeOnly" value="true"/>)"
                         R"(</ProtoInterface><ProtoBody><Group/>)"
                         R"(<ProtoDeclare name="Inner"><ProtoInterface>)"
                         R"(<field name="flag" type="SFBool" accessType="inputOutput" value="true"/>)"
                         R"(<field name="flag" type="SFBool" accessType="inputOnly"/>)"
                         R"(<field name="metadata" type="SFNode" accessType="inputOutput"/>)"
                         R"(</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>)"
                         R"(</ProtoBody></ProtoDeclare><ProtoInstance name="Outer"/>)"
                         R"(</Scene></X3D>)");
  const auto diags = only(doc, Category::Proto);
  REQUIRE(diags.size() == 2);
  CHECK(diags[0].severity == Severity::Error);
  CHECK(bare(diags[0].message) == "ProtoDeclare 'Inner' repeats interface field 'flag'");
  CHECK(diags[1].severity == Severity::Error);
  CHECK(bare(diags[1].message) == "ProtoDeclare 'Inner' may not redeclare inherited metadata");
}

TEST_CASE("validate diagnoses an unpaired GeoMetadata summary keyword") {
  const auto document = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <GeoMetadata DEF="Good" summary='"unknown" "preserved" "title" "Terrain"'/>
    <GeoMetadata DEF="Bad" summary='"title" "Wetlands" "resolution"'/>
    </Scene></X3D>)");
  const auto diagnostics = only(document, Category::Value);
  REQUIRE(diagnostics.size() == 1);
  CHECK(bare(diagnostics.front().message) == "GeoMetadata.summary requires keyword/value pairs");
}

TEST_CASE("validate checks GeoMetadata extent and GMT date formats in both representations") {
  const auto good = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <GeoMetadata summary='"date" "-44 03 15 - 1200 04 05 23:59" "extent" "+180 -90 -1.8e2 90"'/>
    <GeoMetadata summary='"date" "2026 12 08 00:00" "unknown" "anything"'/>
    </Scene></X3D>)");
  CHECK(only(good, Category::Value).empty());
  const auto malformed = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <GeoMetadata summary='"extent" "0 1 2" "date" "2026 12 08 24:00"'/>
    <GeoMetadata><MetadataSet name="summary">
      <MetadataDouble name="extent" value="0 1 2 3 4"/>
      <MetadataString name="date" value='"2026 12 08 - -42 13 12"'/>
    </MetadataSet></GeoMetadata></Scene></X3D>)");
  const auto diagnostics = only(malformed, Category::Value);
  REQUIRE(diagnostics.size() == 4);
  CHECK(std::ranges::count_if(diagnostics, [](const auto &entry) {
    return entry.message.starts_with("GeoMetadata extent");
  }) == 2);
  CHECK(std::ranges::count_if(diagnostics, [](const auto &entry) {
    return entry.message.starts_with("GeoMetadata date");
  }) == 2);
}

TEST_CASE("validate requires a unique LayerSet at the root of each scene") {
  const auto duplicate = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                               R"(<LayerSet DEF="Layers"/><LayerSet USE="Layers"/>)"
                               R"(</Scene></X3D>)");
  const auto rootDiags = only(duplicate, Category::Syntax);
  REQUIRE(rootDiags.size() == 1);
  CHECK(rootDiags.front().severity == Severity::Error);
  CHECK(bare(rootDiags.front().message) == "a scene can have at most one root LayerSet");

  const auto nested = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                            R"(<LayerSet DEF="Layers"/><Group><LayerSet USE="Layers"/></Group>)"
                            R"(</Scene></X3D>)");
  const auto nestedDiags = only(nested, Category::Syntax);
  REQUIRE(nestedDiags.size() == 1);
  CHECK(nestedDiags.front().severity == Severity::Error);
  CHECK(bare(nestedDiags.front().message) == "LayerSet must be a root node");

  const auto parent = sdk::parseDocument(
      R"(<X3D version="4.0" profile="Full"><Scene><LayerSet/>)"
      R"(<Inline url="layers.x3d"/></Scene></X3D>)",
      sdk::Encoding::XML, "", sdk::localFileProtoResolver,
      [](const auto &, const auto &) {
        auto child = parse(R"(<X3D version="4.0" profile="Full"><Scene><LayerSet/></Scene></X3D>)");
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(parent.scene.expandedInlineScenes.size() == 1);
  CHECK(only(parent, Category::Syntax).empty());
}

TEST_CASE("an imported node cannot be exported through a second Inline") {
  constexpr auto outer = R"(<X3D version="4.0" profile="Full"><Scene>
      <Inline DEF="Middle" url='"middle.x3d"'/>
      <IMPORT inlineDEF="Middle" importedDEF="Relayed" AS="Leak"/>
      <IMPORT inlineDEF="Middle" importedDEF="Own" AS="Good"/>
      <LoadSensor><Inline USE="Middle" containerField="children"/></LoadSensor>
    </Scene></X3D>)";
  const x3d::runtime::InlineResolver resolver = [&](const auto &urls, const auto &) {
    const char *child = urls.front() == "middle.x3d"
        ? R"(<X3D version="4.0" profile="Full"><Scene>
            <Inline DEF="Leaf" url='"leaf.x3d"'/>
            <IMPORT inlineDEF="Leaf" importedDEF="Original" AS="Incoming"/>
            <Transform DEF="Local"/><EXPORT localDEF="Local" AS="Own"/>
            <EXPORT localDEF="Incoming" AS="Relayed"/>
          </Scene></X3D>)"
        : R"(<X3D version="4.0" profile="Full"><Scene>
            <Transform DEF="Original"/><EXPORT localDEF="Original"/>
          </Scene></X3D>)";
    auto doc = sdk::parseDocument(child, sdk::Encoding::XML, "", {}, resolver);
    return std::make_shared<sdk::Scene>(std::move(doc.scene));
  };
  const auto doc = sdk::parseDocument(outer, sdk::Encoding::XML, "", {}, resolver);
  REQUIRE(doc.scene.resolve("Good"));
  CHECK(doc.scene.resolve("Good")->getDEF() == "Local");
  CHECK_FALSE(doc.scene.resolve("Leak"));
  const auto middle = doc.scene.expandedInlineScenes.at(doc.scene.resolve("Middle"));
  REQUIRE(middle->resolve("Incoming"));
  CHECK(middle->resolve("Incoming")->getDEF() == "Original");
  CHECK(only(doc, Category::Value).empty());
  const auto diags = only(doc, Category::Syntax);
  REQUIRE(diags.size() == 1);
  CHECK(bare(diags.front().message) == "EXPORT cannot re-export imported name 'Incoming'");
}

TEST_CASE("file validation requires a recognized X3D header and version") {
  using Encoding = sdk::Encoding;
  const sdk::ValidateOptions file{.fileHeader = true};
  const struct {
    Encoding encoding;
    const char *text;
    Category category;
    const char *diagnostic;
  } invalid[] = {
      {Encoding::XML, "<Scene><WorldInfo DEF='W'/></Scene>",
       Category::Syntax, "An X3D XML file requires an X3D root element"},
      {Encoding::XML, "<X3D profile='Core'><Scene><WorldInfo DEF='W'/></Scene></X3D>",
       Category::Syntax, "The X3D XML root requires a version attribute"},
      {Encoding::XML, "<X3D profile='Core' version='4.00'><Scene><WorldInfo DEF='W'/></Scene></X3D>",
       Category::Version, "Unsupported X3D header version '4.00'"},
      {Encoding::ClassicVRML, "PROFILE Core\nDEF W WorldInfo {}\n",
       Category::Syntax, "A ClassicVRML file must start with an X3D header"},
      {Encoding::ClassicVRML, "#unrelated V4.0 utf8\nPROFILE Core\nDEF W WorldInfo {}\n",
       Category::Syntax, "A ClassicVRML file must start with an X3D header"},
      {Encoding::ClassicVRML, "#X3D V2.0 utf8\nPROFILE Core\nDEF W WorldInfo {}\n",
       Category::Syntax, "A ClassicVRML header requires an X3D version starting with V"},
      {Encoding::ClassicVRML, "#X3D V4.0\nPROFILE Core\nDEF W WorldInfo {}\n",
       Category::Syntax, "A ClassicVRML header must declare utf8 for this reader"},
      {Encoding::ClassicVRML, "#X3D V4.0 latin1\nPROFILE Core\nDEF W WorldInfo {}\n",
       Category::Syntax, "A ClassicVRML header must declare utf8 for this reader"},
      {Encoding::ClassicVRML, "#X3D  V4.0 utf8\nPROFILE Core\nDEF W WorldInfo {}\n",
       Category::Syntax, "A ClassicVRML header requires single spaces between its tokens"},
      {Encoding::JSON, R"({"Scene":{"-children":[{"WorldInfo":{"@DEF":"W"}}]}})",
       Category::Syntax, "An X3D JSON file requires an X3D root object"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Core","Scene":{"-children":[{"WorldInfo":{"@DEF":"W"}}]}}})",
       Category::Syntax, "The X3D JSON root requires a string @version member"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Core","@version":4,"Scene":{"-children":[{"WorldInfo":{"@DEF":"W"}}]}}})",
       Category::Syntax, "The X3D JSON root requires a string @version member"},
      {Encoding::JSON, R"({"X3D":{"@profile":"Core","@version":"4.9","Scene":{"-children":[{"WorldInfo":{"@DEF":"W"}}]}}})",
       Category::Version, "Unsupported X3D header version '4.9'"},
  };
  for (const auto &entry : invalid) {
    CAPTURE(entry.text);
    const auto doc = sdk::parseDocument(entry.text, entry.encoding);
    CHECK(doc.scene.resolve("W"));
    CHECK(sdk::validate(doc).valid());
    const auto report = sdk::validate(doc, file);
    REQUIRE(report.diagnostics.size() == 1);
    CHECK(report.diagnostics.front().category == entry.category);
    CHECK(report.diagnostics.front().severity == Severity::Error);
    CHECK(bare(report.diagnostics.front().message) == entry.diagnostic);
  }
  for (const auto &doc : {
           parse("<X3D version='4.0' profile='Core'><Scene><WorldInfo/></Scene></X3D>"),
           sdk::parseDocument("#X3D V4.0 utf8 # comment\nPROFILE Core\nWorldInfo {}\n", Encoding::ClassicVRML),
           sdk::parseDocument(R"({"X3D":{"@profile":"Core","@version":"4.0","Scene":{}}})", Encoding::JSON),
           sdk::parseDocument("#VRML V2.0 utf8\nWorldInfo {}\n", Encoding::VRML97),
       }) {
    CHECK(sdk::validate(doc, file).valid());
  }
  const auto missingProfile = parse("<X3D version='3.3'><Scene/></X3D>");
  CHECK(sdk::validate(missingProfile).valid());
  const auto report = sdk::validate(missingProfile, file);
  REQUIRE(report.diagnostics.size() == 1);
  CHECK(report.diagnostics.front().category == Category::ProfileToken);
  CHECK(report.diagnostics.front().severity == Severity::Error);
}

TEST_CASE("validate diagnoses X3D header order without losing recoverable content") {
  const auto xml = parse(R"(<X3D version="4.0" profile="Core"><head>
    <meta name="title" content="reordered"/><component name="Core" level="1"/>
    </head><Scene><WorldInfo DEF="W"/></Scene></X3D>)");
  REQUIRE(xml.head.meta.size() == 1);
  REQUIRE(xml.head.components.size() == 1);
  CHECK(xml.head.meta.front().content == "reordered");
  const auto classic = sdk::parseDocument(
      "#X3D V4.0 utf8\nMETA \"title\" \"reordered\"\nPROFILE Core\nDEF W WorldInfo {}\n",
      sdk::Encoding::ClassicVRML);
  REQUIRE(classic.head.meta.size() == 1);
  CHECK(classic.head.meta.front().content == "reordered");
  CHECK(classic.profileName() == "Core");

  const auto checkError = [](const auto &doc, const std::string &message) {
    CHECK_FALSE(sdk::validate(doc).valid());
    CHECK(doc.scene.resolve("W"));
    const auto diagnostics = only(doc, Category::Syntax);
    const auto matches = std::ranges::count_if(diagnostics, [&](const auto &d) {
      return d.severity == Severity::Error && bare(d.message) == message &&
             d.resource && d.resource->isAuthoredStatementError();
    });
    CHECK_MESSAGE(matches == 1, message);
  };
  checkError(xml, "XML component is out of order in head");
  checkError(classic, "PROFILE must appear once, immediately after the ClassicVRML header");
  checkError(parse(R"(<X3D version="4.0" profile="Core">
      <Scene><WorldInfo DEF="W"/></Scene><head><meta name="title" content="late"/></head></X3D>)"),
      "XML head must appear at most once, before Scene");
  checkError(parse(R"(<X3D version="4.0" profile="Core"><head/><head/>
      <Scene><WorldInfo DEF="W"/></Scene></X3D>)"),
      "XML head must appear at most once, before Scene");
  checkError(parse(R"(<X3D version="4.0" profile="Core">
      <Scene><meta name="title" content="misplaced"/><WorldInfo DEF="W"/></Scene></X3D>)"),
      "XML meta belongs in head");
  checkError(parse(R"(<X3D version="4.0" profile="Core"><head><WorldInfo/></head>
      <Scene><WorldInfo DEF="W"/></Scene></X3D>)"),
      "XML WorldInfo is not allowed in head");
  const auto checkClassic = [&](const std::string &body, const std::string &diagnostic) {
    checkError(sdk::parseDocument("#X3D V4.0 utf8\n" + body, sdk::Encoding::ClassicVRML), diagnostic);
  };
  checkClassic("PROFILE Core\nPROFILE Core\nDEF W WorldInfo {}\n",
               "PROFILE must appear once, immediately after the ClassicVRML header");
  checkClassic("PROFILE Core\nUNIT length m 1\nCOMPONENT Core:1\nDEF W WorldInfo {}\n",
               "COMPONENT is out of order in the ClassicVRML header");
  checkClassic("PROFILE Core\nWorldInfo {}\nMETA \"title\" \"late\"\nDEF W WorldInfo {}\n",
               "META must precede the ClassicVRML scene statements");
}

TEST_CASE("validate accepts ordered X3D declarations and unordered JSON members") {
  for (const auto &doc : {
           parse(R"(<X3D profile="Core" version="4.0"><head>
                <component name="Core" level="1"/><unit category="length" name="m" conversionFactor="1"/>
                <meta name="title" content="first"/><meta name="description" content="second"/>
              </head><Scene><WorldInfo DEF="W"/></Scene></X3D>)"),
           sdk::parseDocument("#X3D V4.0 utf8\n# comment\nPROFILE Core\nCOMPONENT Core:1\n"
                              "UNIT length m 1\nMETA \"title\" \"first\"\nMETA \"description\" \"second\"\n"
                              "DEF W WorldInfo {}\n", sdk::Encoding::ClassicVRML),
           sdk::parseDocument(R"({"X3D":{"Scene":{"-children":[{"WorldInfo":{"@DEF":"W"}}]},
             "head":{"meta":[{"@name":"title","@content":"first"},{"@name":"description","@content":"second"}],
                     "unit":[{"@category":"length","@name":"m","@conversionFactor":1}],
                     "component":[{"@name":"Core","@level":1}]},"@profile":"Core","@version":"4.0"}})",
                              sdk::Encoding::JSON),
       }) {
    CHECK(sdk::validate(doc).valid());
    CHECK(only(doc, Category::Syntax).empty());
    CHECK(doc.scene.resolve("W"));
    REQUIRE(doc.head.meta.size() == 2);
    CHECK(doc.head.meta[0].content == "first");
    CHECK(doc.head.meta[1].content == "second");
  }
}

TEST_CASE("validate checks component names and positive levels across encodings") {
  const auto xml = parse(R"(<X3D version="4.0" profile="Full"><head>)"
                         R"(<component name="Fog Effects" level="1"/>)"
                         R"(<component name="" level="-1"/>)"
                         R"(</head><Scene/></X3D>)");
  const auto xmlDiags = only(xml, Category::Syntax);
  REQUIRE(xmlDiags.size() == 3);
  CHECK(bare(xmlDiags[0].message) == "COMPONENT requires a nonempty name without whitespace");
  CHECK(bare(xmlDiags[1].message) == bare(xmlDiags[0].message));
  CHECK(bare(xmlDiags[2].message) == "COMPONENT '' requires a positive level");

  const auto classic = sdk::parseDocument(
      "#X3D V4.0 utf8\nPROFILE Full\nCOMPONENT Sound:0\n", sdk::Encoding::ClassicVRML);
  const auto classicDiags = only(classic, Category::Syntax);
  REQUIRE(classicDiags.size() == 1);
  CHECK(bare(classicDiags[0].message) == "COMPONENT 'Sound' requires a positive level");

  const auto json = sdk::parseDocument(
      R"({"X3D":{"@version":"4.0","@profile":"Full","head":{"component":[)"
      R"({"@name":"Sound","@level":-2}]},"Scene":{}}})", sdk::Encoding::JSON);
  const auto jsonDiags = only(json, Category::Syntax);
  REQUIRE(jsonDiags.size() == 1);
  CHECK(bare(jsonDiags[0].message) == bare(classicDiags[0].message));

  const auto extension = parse(R"(<X3D version="4.0" profile="Core"><head>)"
                               R"(<component name="VendorExtension" level="1"/>)"
                               R"(</head><Scene/></X3D>)");
  CHECK(only(extension, Category::Syntax).empty());
}

TEST_CASE("validate reports a missing X3D 4.0 profile after a lenient read") {
  for (const auto &doc : {
           parse(R"(<X3D version="4.0"><Scene><Group/></Scene></X3D>)"),
           sdk::parseDocument("#X3D V4.0 utf8\nGroup {}\n", sdk::Encoding::ClassicVRML),
           sdk::parseDocument(R"({"X3D":{"@version":"4.0","Scene":{"-children":[{"Group":{}}]}}})",
                              sdk::Encoding::JSON),
       }) {
    REQUIRE(doc.scene.rootNodes.size() == 1);
    const auto diags = only(doc, Category::ProfileToken);
    REQUIRE(diags.size() == 1);
    CHECK(diags[0].severity == Severity::Error);
    CHECK(bare(diags[0].message) == "X3D document requires a PROFILE declaration");
  }
  CHECK(only(parse(R"(<X3D version="4.0" profile="Core"><Scene/></X3D>)"),
             Category::ProfileToken).empty());
  CHECK(only(sdk::X3DDocument{}, Category::ProfileToken).empty());
}

TEST_CASE("validate checks metadata names and node field types") {
  const auto unnamed = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                             R"(<MetadataString DEF="M"/><Group><MetadataString USE="M" containerField="metadata"/></Group>)"
                             R"(</Scene></X3D>)");
  const auto nameDiags = only(unnamed, Category::Value);
  REQUIRE(nameDiags.size() == 1);
  CHECK(bare(nameDiags[0].message) == "MetadataString.name must be nonempty");

  const auto mistyped = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                              R"(<WorldInfo><Group containerField="metadata"/></WorldInfo>)"
                              R"(<MetadataSet name="set"><Group containerField="value"/></MetadataSet>)"
                              R"(</Scene></X3D>)");
  const auto typeDiags = only(mistyped, Category::Value);
  REQUIRE(typeDiags.size() == 2);
  CHECK(bare(typeDiags[0].message) == "WorldInfo.metadata requires X3DMetadataObject");
  CHECK(bare(typeDiags[1].message) == "MetadataSet.value requires X3DMetadataObject");

  const auto valid = parse(R"(<X3D version="4.0" profile="Full"><Scene><WorldInfo>)"
                           R"(<MetadataSet name="set" containerField="metadata">)"
                           R"(<MetadataString name="label" containerField="value"/>)"
                           R"(</MetadataSet></WorldInfo></Scene></X3D>)");
  CHECK(sdk::validate(valid).valid());
}

TEST_CASE("Full and Immersive validate lexical PROTO depth across encodings") {
  const auto world = [](std::string_view profile, std::string_view edition, const std::string &body) {
    return parse(("<X3D profile='" + std::string(profile) + "' version='" + std::string(edition) +
                  "'><Scene>" + body + "</Scene></X3D>").c_str());
  };
  const auto lexicalChain = [](int depth, bool inGroup) {
    std::string body = "<Transform translation='5 0 0'/>";
    for (int level = depth; level >= 1; --level) {
      const auto name = "Level" + std::to_string(level);
      const auto declaration = "<ProtoDeclare name='" + name + "'><ProtoBody>" + body +
          "</ProtoBody></ProtoDeclare>";
      const auto child = "<ProtoInstance name='" + name + "'/>";
      body = inGroup ? "<Group>" + declaration + child + "</Group>" : declaration + child;
    }
    return body;
  };
  for (const std::string profile : {"Full", "Immersive"}) {
    CAPTURE(profile);
    for (bool inGroup : {false, true}) {
      CAPTURE(inGroup);
      CHECK(sdk::validate(world(profile, "4.0", lexicalChain(5, inGroup))).diagnostics.empty());
      const auto overflow = world(profile, "4.0", lexicalChain(6, inGroup));
      const auto check = [&](const auto &doc) {
        const auto issues = only(doc, Category::ProfileLimit);
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().severity == Severity::Warning);
        CHECK(bare(issues.front().message) == "PROTO 'Level6' exceeds 5 definition levels in " + profile);
        sdk::ValidateOptions withoutProfile;
        withoutProfile.profile = false;
        CHECK(sdk::validate(doc, withoutProfile).diagnostics.empty());
      };
      check(overflow);
      check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(overflow), sdk::Encoding::ClassicVRML));
      check(sdk::parseDocument(sdk::JsonWriter().writeDocument(overflow), sdk::Encoding::JSON));
      CHECK(only(world(profile, "4.1", lexicalChain(6, inGroup)), Category::ProfileLimit).empty());
    }
  }

  std::string declarations;
  std::string body = "<Group/>";
  for (int i = 1; i <= 6; ++i) {
    const auto name = "Peer" + std::to_string(i);
    declarations += "<ProtoDeclare name='" + name + "'><ProtoBody>" + body +
        "</ProtoBody></ProtoDeclare>";
    body = "<ProtoInstance name='" + name + "'/>";
  }
  CHECK(sdk::validate(world("Full", "4.0", declarations + body)).diagnostics.empty());
}

TEST_CASE("PROTO depth uses the source scope for Inline and EXTERNPROTO") {
  const auto source = [](const std::string &profile, int depth) {
    std::string tree = "<Transform translation='5 0 0'/>";
    for (int level = depth; level >= 1; --level) {
      const auto name = "Level" + std::to_string(level);
      tree = "<ProtoDeclare name='" + name + "'><ProtoBody>" + tree +
          "</ProtoBody></ProtoDeclare><ProtoInstance name='" + name + "'/>";
    }
    return sdk::parseDocument("<X3D profile='" + profile + "' version='4.0'><Scene>" +
        tree + "</Scene></X3D>");
  };
  for (const std::string profile : {"Full", "Immersive"}) {
    CAPTURE(profile);
    for (int depth : {5, 6}) {
      CAPTURE(depth);
      const auto external = sdk::parseDocument(
          R"(<X3D profile='Full' version='4.1'><Scene>
          <ExternProtoDeclare name='Remote' url='"defs.x3d#Level1"'/>
          <ProtoInstance name='Remote' DEF='Resolved'/></Scene></X3D>)",
          sdk::Encoding::XML, "", [&](const auto &, const auto &) {
            return source(profile, depth).scene.findProto("Level1");
          });
      const auto resolved = external.scene.resolve("Resolved");
      REQUIRE(resolved);
      CHECK(resolved->nodeTypeName() == "Transform");
      const auto inlined = sdk::parseDocument(
          R"(<X3D profile='Full' version='4.1'><Scene><Inline url='"defs.x3d"'/></Scene></X3D>)",
          sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
            auto child = source(profile, depth);
            return std::make_shared<sdk::Scene>(std::move(child.scene));
          });
      REQUIRE(inlined.scene.expandedInlineScenes.size() == 1);
      for (const auto &doc : {&external, &inlined}) {
        const auto issues = only(*doc, Category::ProfileLimit);
        REQUIRE(issues.size() == (depth == 5 ? 0u : 1u));
        if (!issues.empty())
          CHECK(bare(issues.front().message) == "PROTO 'Level6' exceeds 5 definition levels in " + profile);
      }
    }
  }

  std::string body =
      "<ExternProtoDeclare name='Remote' url='&quot;defs.x3d#Level1&quot;'/>"
      "<Group><ProtoInstance name='Remote'/></Group>";
  for (int level = 5; level >= 1; --level) {
    const auto name = "Local" + std::to_string(level);
    body = "<ProtoDeclare name='" + name + "'><ProtoBody>" + body +
        "</ProtoBody></ProtoDeclare><ProtoInstance name='" + name + "'/>";
  }
  const auto separate = sdk::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>",
      sdk::Encoding::XML, "", [&](const auto &, const auto &) {
        return source("Full", 5).scene.findProto("Level1");
      });
  CHECK(sdk::validate(separate).diagnostics.empty());

  const auto sharedPrimary = sdk::parseDocument(
      R"(<X3D profile='Full' version='4.0'><Scene>
      <ProtoDeclare name='Wrapper'><ProtoBody>
      <ExternProtoDeclare name='Remote' url='"defs.x3d#Level1"'/>
      <ProtoInstance name='Remote'/></ProtoBody></ProtoDeclare>
      <ProtoInstance name='Wrapper' DEF='Resolved'/></Scene></X3D>)", sdk::Encoding::XML, "",
      [&](const auto &, const auto &) { return source("Immersive", 6).scene.findProto("Level1"); });
  const auto resolved = sharedPrimary.scene.resolve("Resolved");
  REQUIRE(resolved);
  CHECK(resolved->nodeTypeName() == "Transform");
  const auto issues = only(sharedPrimary, Category::ProfileLimit);
  REQUIRE(issues.size() == 1);
  CHECK(bare(issues.front().message) == "PROTO 'Level6' exceeds 5 definition levels in Immersive");
}

TEST_CASE("DEF names must be XML Names") {
  CHECK(sdk::isValidDefName("Cube.001"));
  CHECK(sdk::isValidDefName("_a-b:c"));
  CHECK(sdk::isValidDefName("\xC3\xA9t\xC3\xA9"));
  for (const char *bad : {"", "my cube", "1abc", "a#b", "a\"b", "a,b", "-a", ".a"})
    CHECK_MESSAGE(!sdk::isValidDefName(bad), bad);

  sdk::X3DDocument doc;
  doc.version = "4.0";
  doc.scene.defs["1abc"] = nullptr;
  doc.scene.defs["ok"] = nullptr;
  const auto diags = only(doc, Category::DefName);
  REQUIRE(diags.size() == 1);
  CHECK(diags[0].severity == Severity::Warning);
  CHECK(diags[0].message.starts_with("DEF '1abc' is not an XML Name"));
}

TEST_CASE("options turn checks off and the version fit is reported") {
  const auto doc = parse(
      R"(<X3D version="4.0" profile="Interchange"><Scene><TouchSensor/><Transform DEF="T"/>)"
      R"(<ROUTE fromNode="X" fromField="a" toNode="T" toField="set_translation"/>)"
      R"(</Scene></X3D>)");
  const auto all = sdk::validate(doc);
  CHECK_FALSE(all.valid());
  const auto none = sdk::validate(doc, {.routes = false, .hanim = false, .profile = false,
                                        .defNames = false});
  CHECK(none.valid());
  CHECK(none.versionFit.str() == "3.0");
}

TEST_CASE("resource failures keep their typed form") {
  const auto doc = parse(R"(<X3D version="4.0"><Scene>)"
                         R"(<Inline DEF="I" url='"missing.x3d"'/></Scene></X3D>)");
  const auto diags = only(doc, Category::Inline);
  REQUIRE_FALSE(diags.empty());
  REQUIRE(diags[0].resource);
  CHECK(diags[0].resource->nodeType == "Inline");
}

TEST_CASE("loads report IO, parse and limit failures without throwing") {
  using Status = sdk::LoadResult::Status;
  const auto missing = sdk::loadFile("/nonexistent/scene.x3d");
  CHECK(missing.status == Status::IoError);
  CHECK_FALSE(missing);
  CHECK(missing.message.find("/nonexistent/scene.x3d") != std::string::npos);
  CHECK(std::string(sdk::loadStatusName(missing.status)) == "io-error");
  CHECK_THROWS_AS(sdk::parseFile("/nonexistent/scene.x3d"), sdk::FileReadError);

  const auto garbage = sdk::loadDocument("nonsense");
  CHECK(garbage.status == Status::ParseError);
  CHECK_FALSE(garbage.message.empty());

  x3d::codec::ParseLimits limits;
  limits.maxInputBytes = 8;
  const auto big = sdk::loadDocument(R"(<X3D version="4.0"><Scene/></X3D>)",
                                     sdk::Encoding::XML, "", limits);
  CHECK(big.status == Status::LimitExceeded);

  const auto ok = sdk::loadDocument(R"(<X3D version="4.0"><Scene><Transform DEF="T"/></Scene></X3D>)",
                                    sdk::Encoding::XML);
  REQUIRE(ok);
  CHECK(ok.document.scene.defs.count("T") == 1);
}

TEST_CASE("a doubling USE DAG is validated once per node") {
  // 64 Groups, each holding the previous one twice: 2^64 paths to the Shape.
  // The profile and coordIndex walks visit each node once, so this finishes,
  // and the shared IndexedFaceSet's missing coordIndex is reported once.
  std::string xml = R"(<X3D version="4.0" profile="Interchange"><Scene>)"
                    R"(<Group DEF="G0"><Shape><IndexedFaceSet>)"
                    R"(<Coordinate point="0 0 0 1 0 0 0 1 0"/></IndexedFaceSet></Shape></Group>)";
  for (int i = 1; i <= 64; ++i)
    xml += "<Group DEF=\"G" + std::to_string(i) + "\"><Group USE=\"G" + std::to_string(i - 1) +
           "\"/><Group USE=\"G" + std::to_string(i - 1) + "\"/></Group>";
  xml += "</Scene></X3D>";
  const auto doc = parse(xml.c_str());
  CHECK(only(doc, Category::IfsCoordIndex).size() == 1);
  const auto report = sdk::validate(doc);
  REQUIRE(report.profileFit);
  CHECK((*report.profileFit == sdk::Profile::Interchange));
}

TEST_CASE("X3D 4.0 profiles count UTF-8 octets in authored DEF names") {
  std::string prefix;
  for (int i = 0; i < 25; ++i) prefix += "\xC3\xA9";
  const auto doc = [&](std::string_view version, std::string_view profile) {
    const auto xml = "<X3D version='" + std::string(version) + "' profile='" + std::string(profile) +
        "'><Scene><Group DEF='" + prefix + "'/><Group DEF='" + prefix + "a'/></Scene></X3D>";
    return parse(xml.c_str());
  };
  for (const std::string profile : {"Core", "Interchange", "Interactive", "MPEG4Interactive",
                                    "Immersive", "CADInterchange", "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    const auto ranges = only(doc("4.0", profile), Category::ProfileLimit);
    REQUIRE(ranges.size() == 1);
    CHECK(ranges.front().severity == Severity::Warning);
    CHECK(bare(ranges.front().message) == profile + " DEF '" + prefix + "a' exceeds 50 UTF-8 octets");
  }
  CHECK(only(doc("4.1", "Full"), Category::ProfileLimit).empty());
}

TEST_CASE("MPEG4Interactive checks dynamic field and prototype DEF lengths across encodings") {
  std::string limit;
  for (int i = 0; i < 24; ++i) limit += "\xC3\xA9";
  const auto make = [&](std::string_view profile, const char *suffix) {
    const auto def = limit + "dd" + suffix;
    const auto scriptField = limit + "ss" + suffix;
    const auto protoField = limit + "pp" + suffix;
    const auto externField = limit + "ee" + suffix;
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><head><component name='Core' level='2'/><component name='Scripting' level='1'/></head><Scene>"
        "<Script><field name='" + scriptField + "' type='SFInt32' accessType='inputOutput' value='1'/></Script>"
        "<ProtoDeclare name='Outer'><ProtoInterface><field name='" + protoField + "' type='SFInt32'"
        " accessType='initializeOnly' value='0'/></ProtoInterface><ProtoBody>"
        "<ProtoDeclare name='Nested'><ProtoBody><Group DEF='" + def + "'/></ProtoBody></ProtoDeclare>"
        "<ProtoInstance name='Nested'/></ProtoBody></ProtoDeclare><ProtoInstance name='Outer'/>"
        "<ExternProtoDeclare name='Remote' url='&quot;none.x3d&quot;'><field name='" + externField +
        "' type='SFFloat' accessType='inputOnly'/></ExternProtoDeclare></Scene></X3D>";
    return parse(xml.c_str());
  };
  // Distinct long names are reported once even when an interface is cloned.
  const auto invalid = make("MPEG4Interactive", "a");
  for (const auto &encoded : {sdk::XmlWriter().writeDocument(invalid),
                              sdk::VrmlWriter().writeDocument(invalid),
                              sdk::JsonWriter().writeDocument(invalid)}) {
    const auto diagnostics = only(sdk::parseDocument(encoded), Category::ProfileLimit);
    REQUIRE(diagnostics.size() == 4);
    CHECK(bare(diagnostics[0].message) == "MPEG4Interactive DEF '" + limit + "dda' exceeds 50 UTF-8 octets");
    CHECK(bare(diagnostics[1].message) == "MPEG4Interactive field '" + limit + "eea' exceeds 50 UTF-8 octets");
    CHECK(bare(diagnostics[2].message) == "MPEG4Interactive field '" + limit + "ppa' exceeds 50 UTF-8 octets");
    CHECK(bare(diagnostics[3].message) == "MPEG4Interactive field '" + limit + "ssa' exceeds 50 UTF-8 octets");
  }
  CHECK(only(make("MPEG4Interactive", ""), Category::ProfileLimit).empty());
  for (const std::string profile : {"Core", "Interchange", "Interactive", "Immersive",
                                    "CADInterchange", "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    CHECK(only(make(profile, "a"), Category::ProfileLimit).size() == 4);
  }
  sdk::ValidateOptions options;
  options.profile = false;
  CHECK(std::ranges::none_of(sdk::validate(invalid, options).diagnostics, [](const auto &issue) {
    return issue.category == Category::ProfileLimit;
  }));
}

TEST_CASE("Immersive and Full limit local and external PROTO names") {
  const auto doc = [](const std::string &profile, std::size_t length) {
    const std::string local(length, 'a');
    const std::string external(length, 'b');
    return parse(("<X3D version='4.0' profile='" + profile + "'><Scene>"
        "<ProtoDeclare name='" + local + "'><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
        "<ExternProtoDeclare name='" + external + "' url='&quot;remote.x3d&quot;'/>"
        "</Scene></X3D>").c_str());
  };
  for (const std::string profile : {"Immersive", "Full"}) {
    CHECK(only(doc(profile, 50), Category::ProfileLimit).empty());
    const auto issues = only(doc(profile, 51), Category::ProfileLimit);
    REQUIRE(issues.size() == 2);
    CHECK(bare(issues[0].message) == profile + " PROTO '" + std::string(51, 'a') + "' exceeds 50 UTF-8 octets");
    CHECK(bare(issues[1].message) == profile + " PROTO '" + std::string(51, 'b') + "' exceeds 50 UTF-8 octets");
  }
  CHECK(only(doc("MPEG4Interactive", 51), Category::ProfileLimit).empty());
}

TEST_CASE("X3D 4.0 identifier limits follow loaded Inline and EXTERNPROTO source editions") {
  const std::string name(51, 'a');
  const auto child = [&](const std::string &version, const std::string &profile) {
    return parse(("<X3D version='" + version + "' profile='" + profile + "'><Scene><ProtoDeclare name='Source'>"
        "<ProtoInterface><field name='" + name + "' type='SFInt32' accessType='initializeOnly' value='1'/>"
        "</ProtoInterface><ProtoBody><Group DEF='" + name +
        "'/></ProtoBody></ProtoDeclare></Scene></X3D>").c_str());
  };
  const auto load = [&](const std::string &outerVersion, const std::string &innerVersion,
                        const std::string &innerProfile, bool external) {
    const std::string body = external
        ? "<ExternProtoDeclare name='Remote' url='&quot;remote.x3d#Source&quot;'/>"
          "<ProtoInstance name='Remote'/>"
        : "<Inline url='&quot;remote.x3d&quot;'/>";
    return sdk::parseDocument("<X3D version='" + outerVersion + "' profile='Full'><Scene>" + body +
        "</Scene></X3D>", sdk::Encoding::XML, "",
        [&](const auto &, const auto &) { return child(innerVersion, innerProfile).scene.findProto("Source"); },
        [&](const auto &, const auto &) {
          return std::make_shared<sdk::Scene>(std::move(child(innerVersion, innerProfile).scene));
        });
  };
  for (const bool external : {false, true}) {
    CAPTURE(external);
    const auto applicable = load("4.1", "4.0", "MPEG4Interactive", external);
    const auto issues = only(applicable, Category::ProfileLimit);
    REQUIRE(issues.size() == 2);
    CHECK(bare(issues[0].message) == "MPEG4Interactive DEF '" + name + "' exceeds 50 UTF-8 octets");
    CHECK(bare(issues[1].message) == "MPEG4Interactive field '" + name + "' exceeds 50 UTF-8 octets");
    CHECK(only(load("4.0", "4.1", "Full", external), Category::ProfileLimit).empty());
  }
}

TEST_SUITE_END();
