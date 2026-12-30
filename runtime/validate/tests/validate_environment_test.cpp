#include "validate_test_detail.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <array>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_environment");

TEST_CASE("X3D 4.0 Fog and LocalFog expose the shared defaults and range diagnostics") {
  const auto parsed = parse(R"(<X3D profile='Full' version='4.0'><Scene>
    <Fog DEF='Global'/><LocalFog DEF='Local'/>
  </Scene></X3D>)");
  REQUIRE(sdk::validate(parsed).valid());
  for (const auto name : {"Global", "Local"}) {
    CAPTURE(name);
    const auto node = parsed.scene.resolve(name);
    REQUIRE(node);
    const auto color = sdk::findField(*node, "color");
    const auto range = sdk::findField(*node, "visibilityRange");
    REQUIRE(color);
    REQUIRE(range);
    CHECK(std::any_cast<x3d::core::SFColor>(color->get(*node)) == x3d::core::SFColor{1, 1, 1});
    CHECK(std::any_cast<float>(range->get(*node)) == 0);
    CHECK(x3d::runtime::enumToken(*node, "fogType", "missing") == "LINEAR");
  }
  for (const auto &doc : {
      parse(R"(<X3D profile='Full' version='4.0'><Scene>
        <Fog color='1.1 0 0' visibilityRange='-1'/>
        <LocalFog color='0 -0.1 0' visibilityRange='-1'/>
      </Scene></X3D>)"),
      sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
                         "Fog { color 1.1 0 0 visibilityRange -1 } "
                         "LocalFog { color 0 -0.1 0 visibilityRange -1 }",
                         sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"Fog":{"@color":[1.1,0,0],"@visibilityRange":-1}},
        {"LocalFog":{"@color":[0,-0.1,0],"@visibilityRange":-1}}
      ]}}})", sdk::Encoding::JSON)
  }) {
    CHECK(only(doc, Category::Range).size() == 4);
  }
}

TEST_CASE("validate checks X3D 4.0 light bounds and unused SpotLight bodies") {
  const auto authored = [](const std::string &body) {
    return only(sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body +
                                  "</Scene></X3D>"), Category::Range);
  };
  for (const std::string node : {"PointLight", "SpotLight"}) {
    CAPTURE(node);
    CHECK(authored("<" + node + " radius='0' attenuation='0 0 0'/>").empty());
    CHECK(authored("<" + node + " radius='-1'/>").size() == 1);
    for (const std::string coefficients : {"-1 0 0", "0 -1 0", "0 0 -1"}) {
      CAPTURE(coefficients);
      CHECK(authored("<" + node + " attenuation='" + coefficients + "'/>").size() == 1);
    }
  }
  CHECK(authored("<DirectionalLight intensity='3' ambientIntensity='1' color='0 1 0'/>").empty());
  CHECK(authored("<DirectionalLight intensity='-0.5' ambientIntensity='1.1' color='1.1 0 0'/>").size() == 3);
  const auto declaration = [&](const std::string &beam, const std::string &cutoff) {
    return authored("<ProtoDeclare name='UnusedSpot'><ProtoBody><SpotLight beamWidth='" +
                    beam + "' cutOffAngle='" + cutoff + "'/></ProtoBody></ProtoDeclare>");
  };
  CHECK(declaration("1.57079632679", "1.57079632679").empty());
  CHECK(declaration("0", "0.5").size() == 1);
  CHECK(declaration("0.5", "1.6").size() == 1);
  const auto angleDefault = [](const char *cutoff) {
    return sdk::parseDocument(
        "<X3D profile='Full' version='4.0'><head>"
        "<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>"
        "</head><Scene><ProtoDeclare name='Lamp'><ProtoInterface>"
        "<field name='aperture' type='SFFloat' accessType='inputOutput' value='" +
        std::string(cutoff) + "'/></ProtoInterface><ProtoBody><SpotLight beamWidth='45'>"
        "<IS><connect nodeField='cutOffAngle' protoField='aperture'/></IS>"
        "</SpotLight></ProtoBody></ProtoDeclare></Scene></X3D>");
  };
  CHECK(only(angleDefault("90"), Category::Range).empty());
  const auto badDefault = only(angleDefault("91"), Category::Range);
  REQUIRE(badDefault.size() == 1);
  CHECK(badDefault.front().message.find("cutOffAngle") != std::string::npos);

}

TEST_CASE("validate checks expanded SpotLight literals and IS values in their source angle units") {
  const auto withSpot = [](std::string_view beam, std::string_view defaultCutoff,
                           std::string_view cutoffOverride) {
    const auto overrideElement = cutoffOverride.empty() ? std::string{} :
        "<fieldValue name='aperture' value='" + std::string(cutoffOverride) + "'/>";
    return sdk::parseDocument(
        "<X3D profile='Immersive' version='4.0'><head>"
        "<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>"
        "</head><Scene><ProtoDeclare name='Lamp'><ProtoInterface>"
        "<field name='aperture' type='SFFloat' accessType='inputOutput' value='" +
        std::string(defaultCutoff) + "'/></ProtoInterface><ProtoBody><SpotLight beamWidth='" +
        std::string(beam) + "'><IS><connect nodeField='cutOffAngle' protoField='aperture'/>"
        "</IS></SpotLight></ProtoBody></ProtoDeclare><ProtoInstance name='Lamp' DEF='Light'>" +
        overrideElement + "</ProtoInstance></Scene></X3D>");
  };

  CHECK(only(withSpot("45", "90", ""), Category::Range).empty());
  CHECK(only(withSpot("90", "30", "90"), Category::Range).empty());
  for (const auto &unboundPair : {
           std::array<const char *, 4>{"91", "90", "", "beamWidth"},
           {"45", "0", "", "cutOffAngle"}, {"45", "90", "91", "cutOffAngle"}}) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &beam = std::get<0>(unboundPair);
    const auto &defaultCutoff = std::get<1>(unboundPair);
    const auto &cutoffOverride = std::get<2>(unboundPair);
    const auto &expected = std::get<3>(unboundPair);
    CAPTURE(beam);
    CAPTURE(defaultCutoff);
    CAPTURE(cutoffOverride);
    auto doc = withSpot(beam, defaultCutoff, cutoffOverride);
    REQUIRE(doc.scene.resolve("Light"));
    const auto raw = only(doc, Category::Range);
    REQUIRE(raw.size() == 1);
    CHECK(raw.front().message.find(expected) != std::string::npos);

    auto session = sdk::RuntimeSession::create(std::move(doc));
    const auto normalized = only(session->document(), Category::Range);
    REQUIRE(normalized.size() == 1);
    CHECK(bare(normalized.front().message) == bare(raw.front().message));
  }

  // The same concrete SpotLight receives a literal from the degree-based
  // library and an IS override from the radian-based caller.
  const auto library = withSpot("90", "90", "");
  REQUIRE(library.scene.protoDeclarations.size() == 1);
  const auto resolve = [&](const auto &, const auto &) {
    return library.scene.protoDeclarations.front();
  };
  constexpr std::string_view caller =
      "<X3D profile='Immersive' version='4.0'><Scene>"
      "<ExternProtoDeclare name='Lamp' url='&quot;lamp.x3d#Lamp&quot;'>"
      "<field name='aperture' type='SFFloat' accessType='inputOutput'/>"
      "</ExternProtoDeclare><ProtoInstance name='Lamp' DEF='Light'>";
  const auto external = [&](std::string_view cutoff) {
    return sdk::parseDocument(std::string(caller) + "<fieldValue name='aperture' value='" +
        std::string(cutoff) + "'/></ProtoInstance></Scene></X3D>", sdk::Encoding::XML, "", resolve);
  };
  const auto supported = external("1.5707963267948966");
  REQUIRE(supported.scene.resolve("Light"));
  CHECK(only(supported, Category::Range).empty());
  const auto tooWide = only(external("1.6"), Category::Range);
  REQUIRE(tooWide.size() == 1);
  CHECK(tooWide.front().message.find("cutOffAngle") != std::string::npos);
}

TEST_CASE("validate rejects non-positive SpotLight beamWidth delivered through a PROTO IS connection") {
  const auto instance = [](std::string_view defaultBeam, std::string_view override) {
    const auto overrideElement = override.empty() ? std::string{} :
        "<fieldValue name='beam' value='" + std::string(override) + "'/>";
    return sdk::parseDocument(
        "<X3D profile='Immersive' version='4.0'><Scene>"
        "<ProtoDeclare name='Lamp'><ProtoInterface>"
        "<field name='beam' type='SFFloat' accessType='inputOutput' value='" +
        std::string(defaultBeam) + "'/></ProtoInterface><ProtoBody>"
        "<SpotLight beamWidth='0.5'><IS><connect nodeField='beamWidth' protoField='beam'/>"
        "</IS></SpotLight></ProtoBody></ProtoDeclare>"
        "<ProtoInstance name='Lamp' DEF='Light'>" + overrideElement +
        "</ProtoInstance></Scene></X3D>");
  };

  CHECK(only(instance("0.5", ""), Category::Range).empty());
  CHECK(only(instance("0.5", "0.5"), Category::Range).empty());
  for (const std::string override : {"0", "-1"}) {
    CAPTURE(override);
    const auto diags = only(instance("0.5", override), Category::Range);
    REQUIRE(diags.size() == 1);
    CHECK(diags.front().message.find("beamWidth") != std::string::npos);
  }
}

TEST_CASE("validate checks TransformSensor target interfaces across the encodings") {
  for (const auto &doc : {
           parse(R"(<X3D version="4.0" profile="Full"><Scene>
             <TransformSensor><Group containerField="targetObject"/></TransformSensor>
             <TransformSensor><Shape containerField="targetObject"><Box/></Shape></TransformSensor>
             <TransformSensor><WorldInfo containerField="targetObject"/></TransformSensor>
           </Scene></X3D>)"),
           sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
                              "TransformSensor { targetObject Group {} }\n"
                              "TransformSensor { targetObject Shape { geometry Box {} } }\n"
                              "TransformSensor { targetObject WorldInfo {} }\n",
                              sdk::Encoding::ClassicVRML),
           sdk::parseDocument(R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[
             {"TransformSensor":{"-targetObject":{"Group":{}}}},
             {"TransformSensor":{"-targetObject":{"Shape":{"-geometry":{"Box":{}}}}}},
             {"TransformSensor":{"-targetObject":{"WorldInfo":{}}}}
           ]}}})", sdk::Encoding::JSON),
       }) {
    auto diagnostics = only(doc, Category::Value);
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().severity == Severity::Error);
    CHECK(diagnostics.front().message.find("TransformSensor.targetObject requires X3DGroupingNode or X3DShapeNode") !=
          std::string::npos);
  }
}

TEST_CASE("validate diagnoses unordered authored viewpoint clipping distances") {
  const auto invalid = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <Viewpoint nearDistance="12" farDistance="12"/>
    <OrthoViewpoint nearDistance="20" farDistance="10"/>
    <GeoViewpoint nearDistance="100" farDistance="50"/>
    <Viewpoint nearDistance="30">
      <NavigationInfo containerField="navigationInfo" visibilityLimit="20"/>
    </Viewpoint>
  </Scene></X3D>)");
  const auto diagnostics = only(invalid, Category::Range);
  REQUIRE(diagnostics.size() == 4);
  CHECK(std::ranges::any_of(diagnostics, [](const auto &diagnostic) {
    return diagnostic.message.find("NavigationInfo.visibilityLimit") != std::string::npos;
  }));
  for (const std::string name : {"Viewpoint", "OrthoViewpoint", "GeoViewpoint"})
    CHECK(std::ranges::any_of(diagnostics, [&](const auto &diagnostic) {
      return diagnostic.message.starts_with(name + ".nearDistance");
    }));

  const auto valid = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <Viewpoint nearDistance="12" farDistance="13"/>
    <OrthoViewpoint nearDistance="-1" farDistance="10"/>
    <GeoViewpoint nearDistance="100"/>
    <Viewpoint nearDistance="30">
      <NavigationInfo containerField="navigationInfo" visibilityLimit="0"/>
    </Viewpoint>
    <Viewpoint nearDistance="30" farDistance="40">
      <NavigationInfo containerField="navigationInfo" visibilityLimit="20"/>
    </Viewpoint>
  </Scene></X3D>)");
  CHECK(only(valid, Category::Range).empty());
}

TEST_CASE("validate checks open perspective field of view bounds at zero and pi") {
  const auto invalid = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <Viewpoint fieldOfView="0"/>
    <Viewpoint fieldOfView="3.141592653589793"/>
    <GeoViewpoint fieldOfView="3.141595"/>
  </Scene></X3D>)");
  const auto diagnostics = only(invalid, Category::Range);
  REQUIRE(diagnostics.size() == 3);
  for (const auto &diagnostic : diagnostics)
    CHECK(diagnostic.message.find(".fieldOfView") != std::string::npos);

  const auto valid = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <Viewpoint fieldOfView="1e-7"/>
    <GeoViewpoint fieldOfView="3.1415925"/>
  </Scene></X3D>)");
  CHECK(only(valid, Category::Range).empty());
}

TEST_CASE("validate compares authored perspective fields in the declared angle unit") {
  const auto checkAngle = [](const sdk::X3DDocument &doc) {
    const auto diagnostics = only(doc, Category::Range);
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().message.starts_with("Viewpoint.fieldOfView"));
  };
  checkAngle(parse(R"(<X3D version="4.0" profile="Full"><head>
    <unit category="angle" name="degree" conversionFactor="0.017453292519943295"/>
  </head><Scene><Viewpoint fieldOfView="90"/><GeoViewpoint fieldOfView="179"/>
  <Viewpoint fieldOfView="180"/></Scene></X3D>)"));
  checkAngle(sdk::parseDocument(
      "#X3D V4.0 utf8\nPROFILE Full\nUNIT angle degree 0.017453292519943295\n"
      "Viewpoint { fieldOfView 90 }\nGeoViewpoint { fieldOfView 179 }\n"
      "Viewpoint { fieldOfView 180 }\n", sdk::Encoding::ClassicVRML));
  checkAngle(sdk::parseDocument(R"({"X3D":{"@version":"4.0","@profile":"Full",
    "head":{"unit":[{"@category":"angle","@name":"degree","@conversionFactor":0.017453292519943295}]},
    "Scene":{"-children":[{"Viewpoint":{"@fieldOfView":90}},{"GeoViewpoint":{"@fieldOfView":179}},
                          {"Viewpoint":{"@fieldOfView":180}}]}}})", sdk::Encoding::JSON));

  const auto defaults = parse(R"(<X3D version="4.0" profile="Full"><head>
    <unit category="angle" name="turn" conversionFactor="6.283185307179586"/>
  </head><Scene><Viewpoint/><GeoViewpoint/></Scene></X3D>)");
  CHECK(only(defaults, Category::Range).empty());
}

TEST_CASE("validate permits only the viewpoint clip sentinel or positive finite distances") {
  const auto invalid = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <Viewpoint nearDistance="-0.5"/>
    <OrthoViewpoint farDistance="0"/>
    <GeoViewpoint farDistance="-2"/>
  </Scene></X3D>)");
  const auto diagnostics = only(invalid, Category::Range);
  REQUIRE(diagnostics.size() == 3);
  CHECK(diagnostics[0].message.starts_with("Viewpoint.nearDistance"));
  CHECK(diagnostics[1].message.starts_with("OrthoViewpoint.farDistance"));
  CHECK(diagnostics[2].message.starts_with("GeoViewpoint.farDistance"));
}

TEST_CASE("validate checks nonnegative NavigationInfo speed, avatar size and visibility limit") {
  const auto invalid = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <NavigationInfo speed="-0.1" avatarSize="0.25 -0.1 0.75" visibilityLimit="-0.1"/>
  </Scene></X3D>)");
  const auto diagnostics = only(invalid, Category::Range);
  REQUIRE(diagnostics.size() == 3);
  for (const std::string name : {"NavigationInfo.speed", "NavigationInfo.avatarSize",
                                 "NavigationInfo.visibilityLimit"})
    CHECK(std::any_of(diagnostics.begin(), diagnostics.end(), [&](const auto &diagnostic) {
      return diagnostic.message.starts_with(name);
    }));

  const auto valid = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <NavigationInfo speed="0" avatarSize="0 0 0" visibilityLimit="0"/>
    <NavigationInfo speed="1e30" avatarSize="" visibilityLimit="1e30"/>
  </Scene></X3D>)");
  CHECK(only(valid, Category::Range).empty());
}

TEST_CASE("validate reports negative size components for all environmental sensors") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                         R"(<ProximitySensor size="-1 2 3"/><TransformSensor size="1 -2 3"/>)"
                         R"(<VisibilitySensor size="1 2 -3"/><VisibilitySensor size="0 1 1"/>)"
                         R"(</Scene></X3D>)");
  const auto diagnostics = only(doc, Category::Range);
  REQUIRE(diagnostics.size() == 3);
  CHECK(diagnostics[0].message.starts_with("ProximitySensor.size"));
  CHECK(diagnostics[1].message.starts_with("TransformSensor.size"));
  CHECK(diagnostics[2].message.starts_with("VisibilitySensor.size"));
}

TEST_CASE("validate checks authored grouping children and bounding box dimensions") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                         R"(<Group bboxSize="-1 2 3"><Shape DEF="Shared"/><Shape USE="Shared"/>)"
                         R"(<Appearance containerField="children"/></Group>)"
                         R"(<Transform bboxSize="0 0 0"><Shape USE="Shared"/></Transform>)"
                         R"(<StaticGroup bboxSize="-1 -1 -1"><Shape/></StaticGroup>)"
                         R"(</Scene></X3D>)");
  const auto childDiags = only(doc, Category::Value);
  REQUIRE(childDiags.size() == 2);
  CHECK(bare(childDiags[0].message) == "Group.children repeats the same node");
  CHECK(bare(childDiags[1].message) == "Group.children requires X3DChildNode, got Appearance");
  const auto boundsDiags = only(doc, Category::Range);
  REQUIRE(boundsDiags.size() == 1);
  CHECK(bare(boundsDiags[0].message) == "Group.bboxSize requires nonnegative dimensions or -1 -1 -1");
}

TEST_CASE("validate checks Anchor parameters and LoadSensor target types") {
  const auto doc = parse(
      R"(<X3D version="4.0" profile="Full"><Scene>)"
      R"(<Anchor parameter='"target=frame" "label=A B" "missing" "=emptyKey" "bad key=value"'/>)"
      R"(<LoadSensor><Group containerField="children"/><ImageTexture containerField="children"/></LoadSensor>)"
      R"(</Scene></X3D>)");
  const auto diags = only(doc, Category::Value);
  REQUIRE(diags.size() == 4);
  const char *rejected[] = {"missing", "=emptyKey", "bad key=value"};
  for (int i = 0; i < 3; ++i)
    CHECK(bare(diags[i].message) ==
          std::string("Anchor.parameter requires keyword=value pairs, got '") + rejected[i] + "'");
  CHECK(bare(diags.back().message) == "LoadSensor.children requires X3DUrlObject, got Group");
}

TEST_CASE("validate reports a ninth simultaneous authored light in X3D 4.0 annex profiles") {
  const auto document = [](std::string_view profile, std::string_view nodes,
                           std::string_view version = "4.0") {
    return sdk::parseDocument("<X3D version='" + std::string(version) + "' profile='" +
        std::string(profile) + "'><Scene>" + std::string(nodes) + "</Scene></X3D>");
  };
  std::string seven;
  for (unsigned i = 0; i < 7; ++i) seven += "<DirectionalLight/>";
  const std::string eight = seven + "<DirectionalLight/>";
  const std::string nine = eight + "<DirectionalLight/>";
  for (const auto profile : {"Interchange", "Interactive", "MPEG4Interactive", "Immersive",
                             "Full", "CADInterchange", "MedicalInterchange"}) {
    CAPTURE(profile);
    CHECK(sdk::validate(document(profile, eight + "<DirectionalLight on='false'/>")).diagnostics.empty());
    const auto over = only(document(profile, "<Group>" + nine + "</Group>"), Category::ProfileLimit);
    REQUIRE(over.size() == 1);
    CHECK(over.front().severity == Severity::Warning);
    CHECK(bare(over.front().message) == std::string(profile) +
          " allows at most eight simultaneous authored lights per presentation layer");
  }
  CHECK(only(document("Interchange", nine, "4.1"), Category::ProfileLimit).empty());
  CHECK(only(document("Core", nine), Category::ProfileLimit).empty());
  sdk::ValidateOptions options;
  options.profile = false;
  CHECK(sdk::validate(document("Interchange", nine), options).diagnostics.empty());

  const auto checkFull = [&](std::string_view nodes, bool tooMany) {
    const auto issues = only(document("Full", nodes), Category::ProfileLimit);
    REQUIRE(issues.size() == (tooMany ? 1 : 0));
    if (tooMany) CHECK(issues.front().message.find("simultaneous authored lights") != std::string::npos);
  };
  checkFull(eight + "<Switch whichChoice='1'><DirectionalLight/><Group/></Switch>", false);
  checkFull(eight + "<Switch whichChoice='0'><DirectionalLight/><Group/></Switch>", true);
  checkFull("<LOD range='5'><Group>" + eight + "</Group><Group>" + nine + "</Group></LOD>", false);
  checkFull("<LOD range='5'><Group>" + nine + "</Group><Group>" + nine + "</Group></LOD>", true);

  // Sibling USE sites share one placement, while separate parents place a
  // shared light again. Both grouping scopes are active in the same layer.
  checkFull("<Group><DirectionalLight DEF='Reusable'/><DirectionalLight USE='Reusable'/>" +
      seven + "</Group>", false);
  checkFull("<Group><DirectionalLight DEF='Reusable'/>" +
      seven + "</Group>"
      "<Group><DirectionalLight USE='Reusable'/></Group>", true);
  checkFull(eight + "<LayerSet order='0 1 1'><Layer>" + eight + "</Layer></LayerSet>", false);
  checkFull(eight + "<LayerSet order='0'><Layer>" + nine + "</Layer></LayerSet>", false);
  checkFull(eight + "<LayerSet order='0 1'><Layer>" + nine + "</Layer></LayerSet>", true);
  checkFull("<ProtoDeclare name='Lamps'><ProtoBody><Group/>" + nine +
      "</ProtoBody></ProtoDeclare><ProtoInstance name='Lamps'/>", true);

  std::string mixed = "<PointLight/><SpotLight/>";
  for (unsigned i = 0; i < 6; ++i) mixed += "<DirectionalLight/>";
  CHECK(sdk::validate(document("Interactive", mixed)).diagnostics.empty());
  CHECK(only(document("Interactive", mixed + "<SpotLight/>"), Category::ProfileLimit).size() == 1);

  const x3d::runtime::InlineResolver resolver = [&](const auto &urls, const auto &) {
    auto child = document("Interchange", urls.front() == "eight.x3d" ? eight : nine);
    return std::make_shared<x3d::runtime::Scene>(std::move(child.scene));
  };
  const auto withInline = [&](const char *url) {
    return sdk::parseDocument("<X3D version='4.0' profile='Full'><Scene>" + eight +
        "<Inline url='&quot;" + url + "&quot;'/></Scene></X3D>", sdk::Encoding::XML, "", {}, resolver);
  };
  const auto valid = withInline("eight.x3d");
  REQUIRE(valid.scene.expandedInlineScenes.size() == 1);
  CHECK(only(valid, Category::ProfileLimit).empty());
  const auto over = only(withInline("nine.x3d"), Category::ProfileLimit);
  REQUIRE(over.size() == 1);
  CHECK(over.front().message.starts_with("Interchange allows"));
}

TEST_CASE("validate checks background gradients in the declared angle unit") {
  for (const std::string node : {"Background", "TextureBackground"}) {
    CAPTURE(node);
    const auto check = [&](const std::string &unit, const std::string &factor,
                           const std::string &sky, const std::string &ground, bool valid) {
      CAPTURE(unit);
      CAPTURE(sky);
      CAPTURE(ground);
      auto doc = sdk::parseDocument(
          "<X3D profile='Full' version='4.0'><head><unit category='angle' name='" + unit +
          "' conversionFactor='" + factor + "'/></head><Scene><" + node +
          " skyAngle='" + sky + "' skyColor='0 0 0 1 0 0 1 1 1' groundAngle='" + ground +
          "' groundColor='0 0 0 1 0 0 1 1 1'/></Scene></X3D>");
      const auto issues = only(doc, Category::Range);
      REQUIRE(issues.size() == (valid ? 0 : 2));
      if (!valid) {
        CHECK(issues[0].message.starts_with(node + ".groundAngle"));
        CHECK(issues[1].message.starts_with(node + ".skyAngle"));
      }
      const auto session = sdk::RuntimeSession::create(std::move(doc));
      CHECK(only(session->document(), Category::Range).size() == issues.size());
    };
    check("degree", "0.017453292519943295", "45 180", "0 90", true);
    check("radian", "1", "0.785398 3.14159265", "0 1.57079633", true);
    check("turn", "6.283185307179586", "0.125 0.5", "0 0.25", true);
    check("radian", "1", "0.785398 3.1416", "0 1.5708", true);
    check("degree", "0.0174533", "45 180", "0 90", true);
    check("radian", "1", "0.785398 3.142", "0 1.571", false);
    check("degree", "0.0174533", "45 180.1", "0 90.1", false);
    check("degree", "0.017453292519943295", "45 270", "0 135", false);
    check("radian", "1", "0.785398 4.712389", "0 2.356194", false);
    check("turn", "6.283185307179586", "0.125 0.75", "0 0.375", false);
  }
}

TEST_CASE("validate checks every authored angle in the declared angle unit") {
  struct Case {
    const char *element, *field, *valid, *invalid; // in degrees
  };
  const auto document = [](const Case &c, const char *degrees, const char *version) {
    return sdk::parseDocument("<X3D profile='Full' version='" + std::string(version) +
        "'><head><unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>"
        "</head><Scene><" + c.element + " " + c.field + "='" + degrees + "'/></Scene></X3D>");
  };
  for (const Case &c : {Case{"CylinderSensor", "diskAngle", "15", "120"},
                        Case{"CylinderSensor", "minAngle", "-90", "-400"},
                        Case{"CylinderSensor", "maxAngle", "90", "400"},
                        Case{"Arc2D", "endAngle", "270", "400"},
                        Case{"ArcClose2D", "startAngle", "-270", "-400"},
                        Case{"ConeEmitter", "angle", "45", "200"},
                        Case{"TextureProjector", "fieldOfView", "60", "200"},
                        Case{"SpatialSound", "coneInnerAngle", "90", "400"},
                        Case{"SpatialSound", "coneOuterAngle", "300", "400"},
                        Case{"SpotLight", "cutOffAngle", "45", "100"},
                        Case{"IndexedFaceSet", "creaseAngle", "30", "-5"}}) {
    CAPTURE(c.element);
    CAPTURE(c.field);
    const auto name = std::string(c.element) + "." + c.field;
    const auto issues = [&](const sdk::X3DDocument &doc) {
      auto found = only(doc, Category::Range);
      std::erase_if(found, [&](const auto &issue) { return !issue.message.starts_with(name + ":"); });
      return found.size();
    };
    auto valid = document(c, c.valid, "4.1");
    CHECK(issues(valid) == 0);
    auto invalid = document(c, c.invalid, "4.1");
    CHECK(issues(invalid) == 1);
    // A session turns authored angles into radians, and the findings stay.
    CHECK(issues(sdk::RuntimeSession::create(std::move(valid))->document()) == 0);
    CHECK(issues(sdk::RuntimeSession::create(std::move(invalid))->document()) == 1);
  }

  // Defaults are in radians whatever the unit is.
  for (const char *cone : {"coneInnerAngle='90'", "coneOuterAngle='45' coneInnerAngle='30'",
                           "coneOuterAngle='6'  coneInnerAngle='5'"}) {
    CAPTURE(cone);
    auto doc = sdk::parseDocument("<X3D profile='Full' version='4.0'><head><unit category='angle' "
        "name='degree' conversionFactor='0.017453292519943295'/></head><Scene><SpatialSound " +
        std::string(cone) + "/></Scene></X3D>");
    CHECK(only(doc, Category::Range).empty());
    CHECK(only(sdk::RuntimeSession::create(std::move(doc))->document(), Category::Range).empty());
  }
  const auto narrow = sdk::parseDocument("<X3D profile='Full' version='4.0'><head><unit category='angle' "
      "name='turn' conversionFactor='6.283185307179586'/></head><Scene>"
      "<SpatialSound coneOuterAngle='0.25' coneInnerAngle='0.5'/></Scene></X3D>");
  CHECK(only(narrow, Category::Range).size() == 1);
}

TEST_CASE("validate checks background gradient cardinality") {
  const auto valid = parse(R"(<X3D version='4.0'><Scene><Background/>)"
                           R"(<TextureBackground skyAngle='1' skyColor='0 0 0 1 1 1')"
                           R"( groundAngle='1' groundColor='0 0 0 1 1 1'/></Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());

  const auto invalid = parse(R"(<X3D version='4.0'><Scene><Background skyAngle='1'/>)"
                             R"(<TextureBackground groundAngle='1' groundColor='0 0 0'/>)"
                             R"(</Scene></X3D>)");
  const auto issues = only(invalid, Category::Value);
  REQUIRE(issues.size() == 2);
  CHECK(bare(issues[0].message) == "Background.skyColor requires one more value than skyAngle: 1 color(s), 1 angle(s)");
  CHECK(bare(issues[1].message) == "TextureBackground.groundColor requires one more value than groundAngle: 1 color(s), 1 angle(s)");
}

TEST_CASE("validate checks authored LOD transition ranges") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><LOD/><LOD><Group/><Group/></LOD>)"
      R"(<LOD range='1 2'><Group/><Group/><Group/></LOD>)"
      R"(<LOD range='0'><Group/><Group/></LOD>)"
      R"(<LOD range='1 1'><Group/><Group/><Group/></LOD>)"
      R"(<LOD range='4 2'><Group/><Group/><Group/></LOD>)"
      R"(<LOD range='1'><Group/></LOD></Scene></X3D>)");
  const auto ranges = only(doc, Category::Range);
  REQUIRE(ranges.size() == 3);
  for (const auto &issue : ranges) {
    CHECK(issue.severity == Severity::Error);
    CHECK(bare(issue.message) == "LOD.range must be positive and strictly increasing");
  }
  const auto values = only(doc, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(values.front().severity == Severity::Error);
  CHECK(bare(values.front().message) == "LOD.children requires one more node than LOD.range values: 1 child node(s), 1 range(s)");
}

TEST_SUITE_END();
