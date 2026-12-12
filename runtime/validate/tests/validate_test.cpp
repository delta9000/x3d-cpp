// sdk::validate: document checks, routes, HAnim, profile exceedance, DEF
// names, and the profile and version fit.
#include "doctest/doctest.h"
#include "FieldRead.hpp"
#include "x3d/sdk.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/nodes/MetadataString.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/PixelTexture3D.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/WorldInfo.hpp"

#include <algorithm>
#include <array>
#include <initializer_list>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace {
namespace sdk = x3d::sdk;
using Category = sdk::DiagnosticCategory;
using Severity = sdk::DiagnosticSeverity;

sdk::X3DDocument parse(const char *xml) { return sdk::parseDocument(xml, sdk::Encoding::XML); }

std::vector<sdk::Diagnostic> only(const sdk::X3DDocument &doc, Category category) {
  auto diags = sdk::validate(doc).diagnostics;
  std::erase_if(diags, [&](const auto &d) { return d.category != category; });
  return diags;
}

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
    CHECK(normalized.front().message == raw.front().message);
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
    CHECK(diagnostic.message.ends_with("StaticGroup descendants cannot send or receive events"));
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
  CHECK(issues.front().message.ends_with("StaticGroup descendants cannot send or receive events"));
}

TEST_CASE("validate checks authored interpolator cardinality in X3D 4.0") {
  struct Example {
    const char *node;
    const char *valid;
    const char *invalid;
  };
  for (const auto &example : {
           Example{"ColorInterpolator", "0 0 0 1 1 1", "0 0 0"},
           Example{"CoordinateInterpolator", "0 0 0 1 0 0 2 0 0 3 0 0", "0 0 0 1 0 0 2 0 0"},
           Example{"CoordinateInterpolator2D", "0 0 1 0 2 0 3 0", "0 0 1 0 2 0"},
           Example{"GeoPositionInterpolator", "0 0 0 1 0 0", "0 0 0"},
           Example{"NormalInterpolator", "1 0 0 0 1 0 1 0 0 0 1 0", "1 0 0 0 1 0 1 0 0"},
           Example{"OrientationInterpolator", "0 0 1 0 0 0 1 1", "0 0 1 0"},
           Example{"PositionInterpolator", "0 0 0 1 0 0", "0 0 0"},
           Example{"PositionInterpolator2D", "0 0 1 0", "0 0"},
           Example{"ScalarInterpolator", "2 4", "2"},
           Example{"SplinePositionInterpolator", "0 0 0 1 0 0", "0 0 0"},
           Example{"SplinePositionInterpolator2D", "0 0 1 0", "0 0"},
           Example{"SplineScalarInterpolator", "2 4", "2"},
           Example{"SquadOrientationInterpolator", "0 0 1 0 0 0 1 1", "0 0 1 0"},
       }) {
    CAPTURE(std::string_view(example.node));
    const auto diagnostics = [&](std::string_view attributes) {
      const std::string xml = std::string{R"(<X3D version="4.0" profile="Full"><Scene><)"} +
          example.node + " " + std::string(attributes) + "/></Scene></X3D>";
      return only(parse(xml.c_str()), Category::Value);
    };
    CHECK(diagnostics(std::string{"key='0 1' keyValue='"} + example.valid + "'").empty());
    CHECK(diagnostics("").empty());
    CHECK(diagnostics("key='0 1'").empty());
    CHECK(diagnostics(std::string{"keyValue='"} + example.valid + "'").empty());
    for (const auto &attributes : {std::string{"key='0 1' keyValue='"} + example.invalid + "'",
                                   std::string{"key='0 1' keyValue=''"}}) {
      const auto malformed = diagnostics(attributes);
      REQUIRE(malformed.size() == 1);
      CHECK(malformed.front().severity == Severity::Error);
      CHECK(malformed.front().message.starts_with(std::string(example.node) + ".keyValue"));
    }
  }

  const auto classic = sdk::parseDocument(
      "#X3D V4.0 utf8\nPROFILE Full\nPositionInterpolator2D { key [0 1] keyValue [1 1] }",
      sdk::Encoding::ClassicVRML);
  const auto json = sdk::parseDocument(
      R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[)"
      R"({"CoordinateInterpolator2D":{"@key":[0,1],"@keyValue":[0,0,1,1,2,2]}}]}}})",
      sdk::Encoding::JSON);
  for (const auto &doc : {classic, json}) {
    const auto issues = only(doc, Category::Value);
    REQUIRE(issues.size() == 1);
    CHECK(issues.front().message.find(".keyValue") != std::string::npos);
  }

  const auto deferred = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
      R"(<ScalarInterpolator DEF="Source" key="0 1" keyValue="2 4"/>)"
      R"(<ScalarInterpolator DEF="NeedsKeys" key="" keyValue="2 4"/>)"
      R"(<ScalarInterpolator DEF="NeedsValues" key="0 1" keyValue=""/>)"
      R"(<ROUTE fromNode="Source" fromField="key_changed" toNode="NeedsKeys" toField="set_key"/>)"
      R"(<ROUTE fromNode="Source" fromField="keyValue_changed" toNode="NeedsValues" toField="set_keyValue"/>)"
      R"(</Scene></X3D>)");
  CHECK(only(deferred, Category::Value).empty());
  CHECK(only(deferred, Category::Route).empty());
}

TEST_CASE("validate accepts spline velocity alternatives and diagnoses keyValue mismatches") {
  struct Spline {
    const char *node;
    const char *values;
    const char *tangent;
  };
  for (const auto &spline : {
      Spline{"SplinePositionInterpolator", "0 0 0 1 0 0 3 0 0", "1 0 0"},
      Spline{"SplinePositionInterpolator2D", "0 0 1 0 3 0", "1 0"},
      Spline{"SplineScalarInterpolator", "0 1 3", "1"},
  }) {
    CAPTURE(spline.node);
    const auto mesh = [&](const std::string &attributes) {
      const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene><") +
          spline.node + " key='0 0.5 1' " + attributes + "/></Scene></X3D>";
      return parse(xml.c_str());
    };
    std::string velocities;
    for (const auto count : {0, 1, 2, 3, 4}) {
      CAPTURE(count);
      const auto attributes = std::string("keyValue='") + spline.values + "' keyVelocity='" +
          velocities + "'";
      CHECK(sdk::validate(mesh(attributes)).valid());
      const auto invalid = mesh(std::string("keyValue='") + spline.tangent + "' keyVelocity='" +
          velocities + "'");
      for (const auto &encoded : {sdk::XmlWriter().writeDocument(invalid),
                                  sdk::VrmlWriter().writeDocument(invalid),
                                  sdk::JsonWriter().writeDocument(invalid)}) {
        const auto issues = only(sdk::parseDocument(encoded), Category::Value);
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().message == std::string(spline.node) +
              ".keyValue requires exactly one value per key");
      }
      velocities += std::string(spline.tangent) + " ";
    }
  }
  const auto routed = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <ScalarInterpolator DEF='Source' key='0 0.5 1' keyValue='1 2 3'/>
    <SplineScalarInterpolator DEF='Sink' key='0 0.5 1' keyValue=''/>
    <ROUTE fromNode='Source' fromField='keyValue_changed' toNode='Sink' toField='set_keyValue'/>
  </Scene></X3D>)");
  CHECK(sdk::validate(routed).valid());
}

TEST_CASE("Full validates the authored 1000-pair interpolation limit and node overrides") {
  std::string keys;
  for (int i = 0; i < 1000; ++i) keys += std::to_string(i) + " ";
  const auto node = [](std::string_view type, std::string_view keys) {
    return "<" + std::string(type) + " key='" + std::string(keys) + "'/>";
  };
  const auto doc = [](const std::string &body) {
    return parse(("<X3D version='4.0' profile='Full'><Scene>" + body + "</Scene></X3D>").c_str());
  };
  for (const std::string_view type : {"ColorInterpolator", "CoordinateInterpolator",
      "CoordinateInterpolator2D", "GeoPositionInterpolator", "NormalInterpolator",
      "OrientationInterpolator", "PositionInterpolator", "PositionInterpolator2D",
      "ScalarInterpolator"}) {
    CAPTURE(type);
    CHECK(only(doc(node(type, keys)), Category::Range).empty());
    const auto overflow = doc(node(type, keys + "1000"));
    const auto issues = only(overflow, Category::Range);
    REQUIRE(issues.size() == 1);
    CHECK(issues.front().message == std::string(type) + ".key allows at most 1,000 key-value pairs in Full");
    sdk::ValidateOptions options;
    options.profile = false;
    CHECK(sdk::validate(overflow, options).valid());
  }
  for (const std::string_view type : {"SplinePositionInterpolator", "SplinePositionInterpolator2D",
      "SplineScalarInterpolator", "SquadOrientationInterpolator", "EaseInEaseOut"})
    CHECK(only(doc(node(type, keys + "1000")), Category::Range).empty());
  std::string splineValues;
  std::string squadValues;
  for (int i = 0; i <= 1000; ++i) {
    splineValues += "0 ";
    squadValues += "0 1 0 0 ";
  }
  CHECK(only(doc("<SplineScalarInterpolator key='" + keys + "1000' keyValue='" +
      splineValues + "'/>"), Category::Range).empty());
  CHECK(only(doc("<SquadOrientationInterpolator key='" + keys + "1000' keyValue='" +
      squadValues + "'/>"), Category::Range).empty());

  for (const std::string_view type : {"NurbsOrientationInterpolator", "NurbsPositionInterpolator",
                                     "NurbsSurfaceInterpolator"}) {
    const auto scene = doc("<" + std::string(type) + " DEF='Nurbs'/>");
    const auto interpolator = scene.scene.resolve("Nurbs");
    REQUIRE(interpolator);
    CHECK(std::ranges::none_of(interpolator->fields(), [](const auto &field) {
      return field.x3dName == "key" || field.x3dName == "keyValue";
    }));
  }

  const auto declaration = "<ProtoDeclare name='Motion'><ProtoBody>" +
      node("ScalarInterpolator", keys + "1000") + "</ProtoBody></ProtoDeclare>";
  REQUIRE(only(doc(declaration), Category::Range).size() == 1);
  const auto inlineDoc = sdk::parseDocument(
      R"(<X3D version='4.0' profile='Full'><Scene><Inline url='"cap.x3d"'/></Scene></X3D>)",
      sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
        auto child = doc(declaration);
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(inlineDoc.scene.expandedInlineScenes.size() == 1);
  CHECK(only(inlineDoc, Category::Range).size() == 1);
}

TEST_CASE("validate enforces Annex B through E key counts for the profile node sets") {
  std::string keys;
  for (int i = 0; i < 1000; ++i) keys += std::to_string(i) + " ";
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive", "Immersive",
                                         "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const std::string_view type : {"ColorInterpolator", "CoordinateInterpolator",
        "NormalInterpolator", "OrientationInterpolator", "PositionInterpolator", "ScalarInterpolator",
        "CoordinateInterpolator2D"}) {
      CAPTURE(type);
      const auto scene = [&](const std::string &list) {
        return parse(("<X3D version='4.0' profile='" + std::string(profile) +
            "'><Scene><" + std::string(type) + " key='" + list + "'/></Scene></X3D>").c_str());
      };
      CHECK(only(scene(keys), Category::Range).empty());
      const auto over = only(scene(keys + "1000"), Category::Range);
      if (type == "CoordinateInterpolator2D") {
        CHECK(over.empty());
      } else {
        REQUIRE(over.size() == 1);
        const std::string unit = profile == "MedicalInterchange" ? "values" : "key-value pairs";
        CHECK(over.front().message.ends_with("1,000 " + unit + " in " + std::string(profile)));
      }
    }
  }
}

TEST_CASE("validate checks interpolator row widths and profile-specific normal totals") {
  struct Case {
    std::string_view profile, type, tuple, units;
    std::size_t width;
  };
  for (const auto &c : {
      Case{"Interchange", "CoordinateInterpolator", "0 0 0 ", "coordinates per key", 15000},
      Case{"Interactive", "CoordinateInterpolator", "0 0 0 ", "coordinates per key", 15000},
      Case{"MPEG4Interactive", "CoordinateInterpolator", "0 0 0 ", "coordinates per key", 15000},
      Case{"Immersive", "CoordinateInterpolator", "0 0 0 ", "coordinates per key", 15000},
      Case{"Full", "CoordinateInterpolator", "0 0 0 ", "coordinates per key", 15000},
      Case{"Full", "CoordinateInterpolator2D", "0 0 ", "coordinates per key", 15000},
      Case{"Interchange", "NormalInterpolator", "0 0 1 ", "normals", 7500},
      Case{"Interactive", "NormalInterpolator", "0 0 1 ", "normals", 7500},
      Case{"Immersive", "NormalInterpolator", "0 0 1 ", "normals per key", 15000},
      Case{"Full", "NormalInterpolator", "0 0 1 ", "normals per key", 15000},
      Case{"MPEG4Interactive", "NormalInterpolator", "0 0 1 ", "values", 7500},
      Case{"MedicalInterchange", "CoordinateInterpolator", "0 0 0 ", "values", 7500},
      Case{"MedicalInterchange", "NormalInterpolator", "0 0 1 ", "values", 7500},
  }) {
    CAPTURE(c.profile);
    CAPTURE(c.type);
    const std::string opening = "<X3D version='4.0' profile='" + std::string(c.profile) +
        "'><Scene><" + std::string(c.type) + " key='0 1' keyValue='";
    std::string values;
    for (std::size_t i = 0; i < c.width * 2; ++i) values += c.tuple;
    const auto scene = [&] { return parse((opening + values + "'/></Scene></X3D>").c_str()); };
    CHECK(sdk::validate(scene()).valid());
    values += c.tuple;
    values += c.tuple;
    const auto overflow = scene();
    const auto issues = only(overflow, Category::Range);
    if (c.units.empty()) {
      CHECK(issues.empty());
    } else {
      REQUIRE(issues.size() == 1);
      CHECK(issues.front().message == std::string(c.type) + ".keyValue allows at most 15,000 " +
          std::string(c.units) + " in " + std::string(c.profile));
      sdk::ValidateOptions options;
      options.profile = false;
      CHECK(sdk::validate(overflow, options).valid());
    }
  }
}

TEST_CASE("validate checks the profile limit on authored Normal arrays") {
  std::string normals;
  for (int i = 0; i < 15000; ++i) normals += "0 0 1 ";
  for (const std::string_view profile : {"Interchange", "Interactive", "Immersive", "Full",
                                         "MedicalInterchange", "MPEG4Interactive", "CADInterchange"}) {
    CAPTURE(profile);
    const auto scene = [&](const std::string &values) {
      const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
          "'><Scene><Shape><TriangleSet><Normal vector='" + values +
          "'/></TriangleSet></Shape></Scene></X3D>";
      return parse(xml.c_str());
    };
    CHECK(only(scene(normals), Category::Range).empty());
    const auto over = only(scene(normals + "0 0 1"), Category::Range);
    if (profile == "MPEG4Interactive" || profile == "CADInterchange") {
      CHECK(over.empty());
    } else {
      REQUIRE(over.size() == 1);
      CHECK(over.front().message == "Normal.vector allows at most 15,000 normals in " + std::string(profile));
    }
  }
}

TEST_CASE("validate checks profile-specific geometric property array limits") {
  struct Case {
    std::string_view profile, type, field, tuple, item, displayedLimit;
    std::size_t count;
  };
  for (const auto &c : {
      Case{"Interchange", "Coordinate", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"Interactive", "Coordinate", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"MPEG4Interactive", "Coordinate", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"MedicalInterchange", "Coordinate", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"Immersive", "Coordinate", "point", "0 0 0 ", "points", "15,000", 15000},
      Case{"Full", "Coordinate", "point", "0 0 0 ", "points", "15,000", 15000},
      Case{"Full", "CoordinateDouble", "point", "0 0 0 ", "points", "15,000", 15000},
      Case{"MedicalInterchange", "CoordinateDouble", "point", "0 0 0 ", "points", "65,535", 65535},
      Case{"Full", "GeoCoordinate", "point", "0 0 0 ", "points", "15,000", 15000},
      Case{"Interchange", "TextureCoordinate", "point", "0 0 ", "coordinates", "65,535", 65535},
      Case{"MPEG4Interactive", "TextureCoordinate", "point", "0 0 ", "coordinates", "65,535", 65535},
      Case{"Interactive", "TextureCoordinate", "point", "0 0 ", "coordinates", "15,000", 15000},
      Case{"Immersive", "TextureCoordinate", "point", "0 0 ", "coordinates", "15,000", 15000},
      Case{"Full", "TextureCoordinate", "point", "0 0 ", "coordinates", "15,000", 15000},
      Case{"MedicalInterchange", "TextureCoordinate", "point", "0 0 ", "coordinates", "65,535", 65535},
      Case{"Full", "TextureCoordinate3D", "point", "0 0 0 ", "coordinates", "15,000", 15000},
      Case{"MedicalInterchange", "TextureCoordinate3D", "point", "0 0 0 ", "coordinates", "65,535", 65535},
      Case{"Full", "TextureCoordinate4D", "point", "0 0 0 1 ", "coordinates", "15,000", 15000},
      Case{"MedicalInterchange", "TextureCoordinate4D", "point", "0 0 0 1 ", "coordinates", "65,535", 65535},
      Case{"Full", "FogCoordinate", "depth", "0 ", "coordinates", "15,000", 15000},
      Case{"Interchange", "CoordinateDouble", "point", "0 0 0 ", "", "", 65535},
      Case{"Interactive", "TextureCoordinate3D", "point", "0 0 0 ", "", "", 15000},
      Case{"MedicalInterchange", "GeoCoordinate", "point", "0 0 0 ", "", "", 15000},
  }) {
    CAPTURE(c.profile);
    CAPTURE(c.type);
    const bool coordinate = c.type.starts_with("Coordinate") || c.type == "GeoCoordinate";
    std::string values = coordinate ? "0 0 0 1 0 0 0 1 0 " : "";
    values.reserve((c.count + 1) * c.tuple.size());
    const auto doc = [&] {
      const std::string fixedCoordinates = coordinate ? "" : "<Coordinate point='0 0 0 1 0 0 0 1 0'/>";
      const std::string geographicFrame = c.type == "GeoCoordinate" ? "geoSystem='&quot;GC&quot;' " : "";
      const auto xml = "<X3D version='4.0' profile='" + std::string(c.profile) +
          "'><Scene><Shape><IndexedFaceSet coordIndex='0 1 2 -1'>" + fixedCoordinates +
          "<" + std::string(c.type) + " DEF='Data' " + geographicFrame +
          std::string(c.field) + "='" + values + "'/></IndexedFaceSet></Shape></Scene></X3D>";
      return parse(xml.c_str());
    };
    for (std::size_t i = coordinate ? 3 : 0; i < c.count; ++i) values += c.tuple;
    const auto atLimit = doc();
    REQUIRE(atLimit.scene.resolve("Data"));
    CHECK(only(atLimit, Category::Range).empty());
    values += c.tuple;
    const auto over = doc();
    const auto issues = only(over, Category::Range);
    if (c.item.empty()) {
      CHECK(issues.empty());
    } else {
      REQUIRE(issues.size() == 1);
      CHECK(issues.front().message == std::string(c.type) + "." + std::string(c.field) +
          " allows at most " + std::string(c.displayedLimit) + " " + std::string(c.item) +
          " in " + std::string(c.profile));
      sdk::ValidateOptions options;
      options.profile = false;
      CHECK(sdk::validate(over, options).valid());
    }
  }
}

TEST_CASE("validate checks both Color field limits by tuple count") {
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
      "Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const std::string_view type : {"Color", "ColorRGBA"}) {
      CAPTURE(type);
      const std::string_view tuple = type == "Color" ? "1 0 0 " : "1 0 0 0.25 ";
      std::string values;
      const auto doc = [&] {
        const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
            "'><Scene><Shape><IndexedFaceSet><" + std::string(type) + " color='" +
            values + "'/></IndexedFaceSet></Shape></Scene></X3D>";
        return parse(xml.c_str());
      };
      for (int i = 0; i < 15000; ++i) values += tuple;
      CHECK(sdk::validate(doc()).valid());
      values += tuple;
      const auto issues = only(doc(), Category::Range);
      REQUIRE(issues.size() == 1);
      CHECK(issues.front().message == std::string(type) +
          ".color allows at most 15,000 colors in " + std::string(profile));
    }
  }
}

TEST_CASE("validate applies PointSet capacity independently of the Coordinate array limit") {
  std::string points;
  for (int i = 0; i < 5000; ++i) points += "0 0 0 ";
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange", "CADInterchange"}) {
    CAPTURE(profile);
    const auto doc = [&](const std::string &values) {
      const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
          "'><Scene><Shape><PointSet><Coordinate point='" + values +
          "'/></PointSet></Shape></Scene></X3D>";
      return parse(xml.c_str());
    };
    CHECK(sdk::validate(doc(points)).valid());
    const auto issues = only(doc(points + "0 0 0"), Category::Range);
    if (profile == "CADInterchange") {
      CHECK(issues.empty());
    } else {
      REQUIRE(issues.size() == 1);
      CHECK(issues.front().message == "PointSet.coord allows at most 5,000 points in " +
            std::string(profile));
    }
  }
}

TEST_CASE("validate checks authored NormalInterpolator vectors have unit length") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                         R"(<NormalInterpolator key="0 1" keyValue="0.57735 0.57735 0.57735 0 1 0"/>)"
                         R"(<NormalInterpolator key="0 1" keyValue="0 1 0 0 0 0"/>)"
                         R"(<NormalInterpolator keyValue="0 2 0"/>)"
                         R"(</Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 2);
  CHECK(issues[0].message == "NormalInterpolator.keyValue requires unit-length normals");
  CHECK(issues[1].message == issues[0].message);
}

TEST_CASE("validate checks interpolator arrays in unused PROTO declarations") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
      R"(<ProtoDeclare name="Example"><ProtoBody><Group/>)"
      R"(<PositionInterpolator key="0 1" keyValue="0 0 0"/>)"
      R"(<ScalarInterpolator DEF="Source" key="0 1" keyValue="1 2"/>)"
      R"(<ScalarInterpolator DEF="Sink" key="0 1" keyValue=""/>)"
      R"(<ROUTE fromNode="Source" fromField="keyValue_changed" toNode="Sink" toField="set_keyValue"/>)"
      R"(</ProtoBody></ProtoDeclare></Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().message == "PositionInterpolator.keyValue requires exactly one value per key");
}

TEST_CASE("validate reports typed HAnim findings under the humanoid DEF") {
  auto doc = x3d::sdk::parseDocument(
      R"(<X3D version="4.0" profile="Full"><Scene><Transform>)"
      R"(<HAnimHumanoid DEF="Rig" loa="1">)"
      R"(<HAnimJoint DEF="Root" name="humanoid_root" containerField="skeleton">)"
      R"(<HAnimJoint DEF="A" name="l_knee"/><HAnimJoint DEF="B" name="l_knee"/>)"
      R"(<HAnimSegment name="custom"/>)"
      R"(</HAnimJoint><HAnimJoint USE="Root" containerField="joints"/>)"
      R"(</HAnimHumanoid></Transform></Scene></X3D>)",
      x3d::sdk::Encoding::XML);
  const auto diags = only(doc, Category::HAnim);
  const auto hasHAnim = [&](std::string_view severity, std::string_view detail) {
    return std::ranges::any_of(diags, [&](const auto &d) {
      return sdk::severityName(d.severity) == severity &&
             d.message.starts_with("HAnimHumanoid 'Rig': ") && d.message.find(detail) != std::string::npos;
    });
  };
  CHECK(hasHAnim("warning", "non-standard segment name 'custom'"));
  CHECK(hasHAnim("error", "duplicate joint name 'l_knee'"));
  CHECK(hasHAnim("error", "loa 1 requires joint 'sacroiliac'"));
  CHECK(hasHAnim("error", "joint 'l_knee' has parent 'humanoid_root', expected 'l_hip'"));
}

TEST_CASE("validate selects the HAnim edition in an X3D 3.x document") {
  const auto doc = x3d::sdk::parseDocument(
      R"(<X3D version="3.3" profile="Full"><Scene>)"
      R"(<HAnimHumanoid DEF="Legacy"><HAnimJoint name="l_ankle" containerField="skeleton"/></HAnimHumanoid>)"
      R"(<HAnimHumanoid DEF="Old" version="1.0"><HAnimJoint name="r_ankle" containerField="skeleton"/></HAnimHumanoid>)"
      R"(<HAnimHumanoid DEF="New" version="2.0"><HAnimSite name="custom" containerField="sites"/></HAnimHumanoid>)"
      R"(</Scene></X3D>)", x3d::sdk::Encoding::XML);
  const auto diags = only(doc, Category::HAnim);
  REQUIRE(diags.size() == 1);
  CHECK(diags.front().message == "HAnimHumanoid 'New': non-standard site name 'custom'");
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

TEST_CASE("a component above the declared profile is an error naming its nodes") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Interchange"><Scene>)"
                         R"(<TouchSensor/><Shape><Box/></Shape></Scene></X3D>)");
  const auto diags = only(doc, Category::ProfileExceeded);
  REQUIRE(diags.size() == 1);
  CHECK(diags[0].severity == Severity::Error);
  CHECK(diags[0].message ==
        "component PointingDeviceSensor:1 exceeds declared profile Interchange (nodes: TouchSensor)");
  CHECK(sdk::categoryName(diags[0].category) == "profile");
  const auto report = sdk::validate(doc);
  REQUIRE(report.profileFit);
  CHECK((*report.profileFit == sdk::Profile::Interactive));
}

TEST_CASE("a component statement extends the declared profile") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Interchange"><head>)"
                         R"(<component name="PointingDeviceSensor" level="1"/></head><Scene>)"
                         R"(<TouchSensor/></Scene></X3D>)");
  CHECK(only(doc, Category::ProfileExceeded).empty());
  const auto low = parse(R"(<X3D version="4.0" profile="Interchange"><head>)"
                         R"(<component name="Grouping" level="3"/></head><Scene>)"
                         R"(<TouchSensor/></Scene></X3D>)");
  CHECK(only(low, Category::ProfileExceeded).size() == 1);
}

TEST_CASE("component declarations cover only their own component") {
  const auto missingShape = parse(
      R"(<X3D version="4.0" profile="Core"><head><component name="Geometry3D" level="1"/>)"
      R"(</head><Scene><Shape><Box/></Shape></Scene></X3D>)");
  const auto exceeded = only(missingShape, Category::ProfileExceeded);
  REQUIRE(exceeded.size() == 1);
  CHECK(exceeded.front().severity == Severity::Error);
  CHECK(exceeded.front().message ==
        "component Shape:1 exceeds declared profile Core (nodes: Shape)");

  const auto declared = parse(
      R"(<X3D version="4.0" profile="Core"><head><component name="Geometry3D" level="1"/>)"
      R"(<component name="Shape" level="1"/></head><Scene><Shape><Box/></Shape></Scene></X3D>)");
  CHECK(sdk::validate(declared).valid());
}

TEST_CASE("validate reports zero TimeSensor cycle intervals") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                         R"(<TimeSensor cycleInterval="0"/><TimeSensor cycleInterval="0.25"/>)"
                         R"(</Scene></X3D>)");
  const auto diags = only(doc, Category::Range);
  REQUIRE(diags.size() == 1);
  CHECK(diags.front().message.find("cycleInterval") != std::string::npos);
  CHECK(diags.front().message.find("cycle interval must be greater than zero") != std::string::npos);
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
  CHECK(diags[0].message == "Camera.nearDistance: VIEWPOINT_CLIP_DISTANCE: expected -1 or a positive finite distance");
  CHECK(diags[1].message == "Camera.fieldOfView: FOV_EXTENT_ORDER: minimum extents must be less than maximum extents");
  CHECK(diags[2].message == "Camera.nearDistance must be less than farDistance");
}

TEST_CASE("validate detects descending keys in both sequencer types") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                         R"(<BooleanSequencer key="0 2 1" keyValue="true false true"/>)"
                         R"(<IntegerSequencer key="1 0" keyValue="4 5"/>)"
                         R"(<IntegerSequencer key="-1 0 0 1" keyValue="0 1 2 3"/>)"
                         R"(</Scene></X3D>)");
  const auto diags = only(doc, Category::Range);
  REQUIRE(diags.size() == 2);
  CHECK(diags[0].message.find("BooleanSequencer") != std::string::npos);
  CHECK(diags[1].message.find("IntegerSequencer") != std::string::npos);
  for (const auto &diag : diags)
    CHECK(diag.message.find("keys must be nondecreasing") != std::string::npos);
}

TEST_CASE("validate detects descending interpolator keys and accepts duplicate keys") {
  const auto doc = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                         R"(<ScalarInterpolator key="0 2 1" keyValue="1 2 3"/>)"
                         R"(<CoordinateInterpolator key="-2 -2 1" keyValue="0 0 0 1 0 0 2 0 0"/>)"
                         R"(</Scene></X3D>)");
  const auto diags = only(doc, Category::Range);
  REQUIRE(diags.size() == 1);
  CHECK(diags.front().message.find("ScalarInterpolator") != std::string::npos);
  CHECK(diags.front().message.find("INTERPOLATOR_KEY_ORDER") != std::string::npos);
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
  CHECK(diags[0].message == "Box cannot be a root node in X3D 4.0");
  CHECK(diags[1].message == "Appearance cannot be a root node in X3D 4.0");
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
  CHECK(diags[0].message == "ProtoDeclare 'Inner' repeats interface field 'flag'");
  CHECK(diags[1].severity == Severity::Error);
  CHECK(diags[1].message == "ProtoDeclare 'Inner' may not redeclare inherited metadata");
}

TEST_CASE("validate diagnoses an unpaired GeoMetadata summary keyword") {
  const auto document = parse(R"(<X3D version="4.0" profile="Full"><Scene>
    <GeoMetadata DEF="Good" summary='"unknown" "preserved" "title" "Terrain"'/>
    <GeoMetadata DEF="Bad" summary='"title" "Wetlands" "resolution"'/>
    </Scene></X3D>)");
  const auto diagnostics = only(document, Category::Value);
  REQUIRE(diagnostics.size() == 1);
  CHECK(diagnostics.front().message == "GeoMetadata.summary requires keyword/value pairs");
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
  CHECK(rootDiags.front().message == "a scene can have at most one root LayerSet");

  const auto nested = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                            R"(<LayerSet DEF="Layers"/><Group><LayerSet USE="Layers"/></Group>)"
                            R"(</Scene></X3D>)");
  const auto nestedDiags = only(nested, Category::Syntax);
  REQUIRE(nestedDiags.size() == 1);
  CHECK(nestedDiags.front().severity == Severity::Error);
  CHECK(nestedDiags.front().message == "LayerSet must be a root node");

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

TEST_CASE("validate checks projector distance sentinels and open field of view bounds") {
  const auto invalid = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                             R"(<TextureProjector nearDistance="-0.5" fieldOfView="0"/>)"
                             R"(<TextureProjectorParallel farDistance="0"/>)"
                             R"(<TextureProjector fieldOfView="3.141592653589793"/>)"
                             R"(</Scene></X3D>)");
  const auto diagnostics = only(invalid, Category::Range);
  REQUIRE(diagnostics.size() == 4);
  CHECK(diagnostics[0].message.find("TextureProjector.nearDistance: PROJECTOR_DISTANCE") != std::string::npos);
  CHECK(diagnostics[1].message.find("TextureProjector.fieldOfView: PROJECTOR_FIELD_OF_VIEW") != std::string::npos);
  CHECK(diagnostics[2].message.find("TextureProjectorParallel.farDistance: PROJECTOR_DISTANCE") != std::string::npos);
  CHECK(diagnostics[3].message.find("TextureProjector.fieldOfView: PROJECTOR_FIELD_OF_VIEW") != std::string::npos);

  const auto valid = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                           R"(<TextureProjector nearDistance="-1" farDistance="0.01" fieldOfView="3.1415925"/>)"
                           R"(<TextureProjectorParallel nearDistance="1" farDistance="-1"/>)"
                           R"(</Scene></X3D>)");
  CHECK(only(valid, Category::Range).empty());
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
  CHECK(childDiags[0].message == "Group.children repeats the same node");
  CHECK(childDiags[1].message == "Group.children requires X3DChildNode, got Appearance");
  const auto boundsDiags = only(doc, Category::Range);
  REQUIRE(boundsDiags.size() == 1);
  CHECK(boundsDiags[0].message == "Group.bboxSize requires nonnegative dimensions or -1 -1 -1");
}

TEST_CASE("validate checks Anchor parameters and LoadSensor target types") {
  const auto doc = parse(
      R"(<X3D version="4.0" profile="Full"><Scene>)"
      R"(<Anchor parameter='"target=frame" "label=A B" "missing" "=emptyKey" "bad key=value"'/>)"
      R"(<LoadSensor><Group containerField="children"/><ImageTexture containerField="children"/></LoadSensor>)"
      R"(</Scene></X3D>)");
  const auto diags = only(doc, Category::Value);
  REQUIRE(diags.size() == 4);
  for (int i = 0; i < 3; ++i)
    CHECK(diags[i].message == "Anchor.parameter requires keyword=value pairs");
  CHECK(diags.back().message == "LoadSensor.children requires X3DUrlObject, got Group");
}

TEST_CASE("an imported node cannot be exported through a second Inline") {
  constexpr auto outer = R"(<X3D version="4.0" profile="Full"><Scene>
      <Inline DEF="Middle" url="middle.x3d"/>
      <IMPORT inlineDEF="Middle" importedDEF="Relayed" AS="Leak"/>
      <IMPORT inlineDEF="Middle" importedDEF="Own" AS="Good"/>
      <LoadSensor><Inline USE="Middle" containerField="children"/></LoadSensor>
    </Scene></X3D>)";
  const x3d::runtime::InlineResolver resolver = [&](const auto &urls, const auto &) {
    const char *child = urls.front() == "middle.x3d"
        ? R"(<X3D version="4.0" profile="Full"><Scene>
            <Inline DEF="Leaf" url="leaf.x3d"/>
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
  CHECK(diags.front().message == "EXPORT cannot re-export imported name 'Incoming'");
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
    CHECK(report.diagnostics.front().message == entry.diagnostic);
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
      return d.severity == Severity::Error && d.message == message &&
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
  CHECK(xmlDiags[0].message == "COMPONENT requires a nonempty name without whitespace");
  CHECK(xmlDiags[1].message == xmlDiags[0].message);
  CHECK(xmlDiags[2].message == "COMPONENT '' requires a positive level");

  const auto classic = sdk::parseDocument(
      "#X3D V4.0 utf8\nPROFILE Full\nCOMPONENT Sound:0\n", sdk::Encoding::ClassicVRML);
  const auto classicDiags = only(classic, Category::Syntax);
  REQUIRE(classicDiags.size() == 1);
  CHECK(classicDiags[0].message == "COMPONENT 'Sound' requires a positive level");

  const auto json = sdk::parseDocument(
      R"({"X3D":{"@version":"4.0","@profile":"Full","head":{"component":[)"
      R"({"@name":"Sound","@level":-2}]},"Scene":{}}})", sdk::Encoding::JSON);
  const auto jsonDiags = only(json, Category::Syntax);
  REQUIRE(jsonDiags.size() == 1);
  CHECK(jsonDiags[0].message == classicDiags[0].message);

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
    CHECK(diags[0].message == "X3D document requires a PROFILE declaration");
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
  CHECK(nameDiags[0].message == "MetadataString.name must be nonempty");

  const auto mistyped = parse(R"(<X3D version="4.0" profile="Full"><Scene>)"
                              R"(<WorldInfo><Group containerField="metadata"/></WorldInfo>)"
                              R"(<MetadataSet name="set"><Group containerField="value"/></MetadataSet>)"
                              R"(</Scene></X3D>)");
  const auto typeDiags = only(mistyped, Category::Value);
  REQUIRE(typeDiags.size() == 2);
  CHECK(typeDiags[0].message == "WorldInfo.metadata requires X3DMetadataObject");
  CHECK(typeDiags[1].message == "MetadataSet.value requires X3DMetadataObject");

  const auto valid = parse(R"(<X3D version="4.0" profile="Full"><Scene><WorldInfo>)"
                           R"(<MetadataSet name="set" containerField="metadata">)"
                           R"(<MetadataString name="label" containerField="value"/>)"
                           R"(</MetadataSet></WorldInfo></Scene></X3D>)");
  CHECK(sdk::validate(valid).valid());
}

TEST_CASE("Core profile retains metadata and names at the Annex A limits") {
  std::string longestName;
  for (int i = 0; i < 25; ++i) longestName += "\xC3\xA9";
  std::string longestText;
  for (int i = 0; i < 7500; ++i) longestText += "\xF0\x9F\x8C\x90";
  REQUIRE(longestName.size() == 50);
  REQUIRE(longestText.size() == 30000);

  std::string xml = R"(<X3D version="4.0" profile="Core"><Scene>)";
  xml += R"(<MetadataSet DEF=")" + longestName + R"(" name="set">)";
  xml += R"(<MetadataDouble DEF="D" name="d" value=")";
  for (int i = 0; i < 1000; ++i) xml += "1.0000000000001 ";
  xml += R"("/><MetadataFloat DEF="F" name="f" value=")";
  for (int i = 0; i < 1000; ++i) xml += "0.25 ";
  xml += R"("/><MetadataInteger DEF="I" name="i" value=")";
  for (int i = 0; i < 20000; ++i) xml += "-7 ";
  xml += R"("/><MetadataString DEF="S" name="s" reference=")" + longestText + R"(" value=')";
  for (int i = 0; i < 10; ++i) xml += "\"" + longestText + "\" ";
  xml += R"('/>)";
  for (int i = 4; i < 500; ++i) xml += R"(<MetadataBoolean name="flag" value="true"/>)";
  xml += R"(</MetadataSet><MetadataString DEF="Copy" name="copy"/>)"
         R"(<MetadataDouble DEF="CopyD" name="copy"/><MetadataFloat DEF="CopyF" name="copy"/>)"
         R"(<MetadataInteger DEF="CopyI" name="copy"/><MetadataSet DEF="CopySet" name="copy"/>)"
         R"(<ROUTE fromNode="S" fromField="value_changed" toNode="Copy" toField="set_value"/>)"
         R"(<ROUTE fromNode="D" fromField="value_changed" toNode="CopyD" toField="set_value"/>)"
         R"(<ROUTE fromNode="F" fromField="value_changed" toNode="CopyF" toField="set_value"/>)"
         R"(<ROUTE fromNode="I" fromField="value_changed" toNode="CopyI" toField="set_value"/>)"
         R"(<ROUTE fromNode=")" + longestName +
         R"(" fromField="value_changed" toNode="CopySet" toField="set_value"/>)"
         R"(</Scene></X3D>)";

  auto doc = parse(xml.c_str());
  CHECK(sdk::validate(doc).valid());
  auto session = sdk::RuntimeSession::create(std::move(doc));
  const auto valueOf = [&](const std::string &def, const std::string &name = "value") {
    const auto node = session->scene().resolve(def);
    REQUIRE(node);
    const auto *field = sdk::findField(*node, name);
    REQUIRE(field);
    const auto value = sdk::readFieldValue(*node, *field);
    REQUIRE(value);
    return *value;
  };
  using namespace x3d::core;
  CHECK(*valueOf("D").get<MFDouble>() == MFDouble(1000, 1.0000000000001));
  CHECK(*valueOf("F").get<MFFloat>() == MFFloat(1000, 0.25f));
  CHECK(*valueOf("I").get<MFInt32>() == MFInt32(20000, -7));
  CHECK(*valueOf("S").get<MFString>() == MFString(10, longestText));
  CHECK(*valueOf("S", "reference").get<SFString>() == longestText);
  CHECK(valueOf(longestName).get<MFNode>()->size() == 500);

  double time = 0;
  const auto checkDelivery = [&](const std::string &def, const std::string &copy,
                                 X3DFieldType type, auto edited) {
    const auto source = session->scene().resolve(def);
    REQUIRE(source);
    CHECK(session->context().postEvent(source.get(), "set_value",
              sdk::FieldValue::of(type, edited)) == sdk::FieldWriteResult::Ok);
    session->tick(++time);
    CHECK(*valueOf(copy).get<decltype(edited)>() == edited);
  };
  auto strings = MFString(10, longestText);
  strings.back().replace(0, 4, "\xF0\x9F\x98\x80");
  checkDelivery("S", "Copy", X3DFieldType::MFString, strings);
  auto doubles = MFDouble(1000, 1.0000000000001);
  doubles.back() = -1.0000000000002;
  checkDelivery("D", "CopyD", X3DFieldType::MFDouble, doubles);
  auto floats = MFFloat(1000, 0.25f);
  floats.back() = -0.125f;
  checkDelivery("F", "CopyF", X3DFieldType::MFFloat, floats);
  auto integers = MFInt32(20000, -7);
  integers.back() = 123456;
  checkDelivery("I", "CopyI", X3DFieldType::MFInt32, integers);
  auto nodes = *valueOf(longestName).get<MFNode>();
  std::swap(nodes.front(), nodes.back());
  checkDelivery(longestName, "CopySet", X3DFieldType::MFNode, nodes);
}

TEST_CASE("X3D 4.0 metadata file limits check counts and UTF-8 octets") {
  const auto repeat = [](std::string_view token, int count) {
    std::string result;
    for (int i = 0; i < count; ++i) result += token;
    return result;
  };
  const std::string maxText = repeat("\xC3\xA9", 15000);
  const struct {
    std::string node;
    std::string diagnostic;
  } cases[] = {
      {"<MetadataDouble name='number' value='" + repeat("0 ", 1001) + "'/>",
       "MetadataDouble.value allows at most 1,000 values"},
      {"<MetadataFloat name='number' value='" + repeat("0 ", 1001) + "'/>",
       "MetadataFloat.value allows at most 1,000 values"},
      {"<MetadataInteger name='number' value='" + repeat("0 ", 20001) + "'/>",
       "MetadataInteger.value allows at most 20,000 values"},
      {"<MetadataSet name='items'>" + repeat("<MetadataString name='item'/>", 501) + "</MetadataSet>",
       "MetadataSet.value allows at most 500 values"},
      {"<MetadataBoolean name='" + maxText + "a'/>",
       "MetadataBoolean.name allows at most 30,000 UTF-8 octets"},
      {"<MetadataDouble name='number' reference='" + maxText + "a'/>",
       "MetadataDouble.reference allows at most 30,000 UTF-8 octets"},
      {"<MetadataString name='text' value='" + repeat("\"s\" ", 11) + "'/>",
       "MetadataString.value allows at most 10 strings"},
      {"<MetadataString name='text' value='\"" + maxText + "a\"'/>",
       "MetadataString.value allows at most 30,000 UTF-8 octets per string"},
  };
  for (const std::string profile : {"Core", "Interchange", "Interactive", "MPEG4Interactive",
                                   "Immersive", "Full", "CADInterchange", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const auto &test : cases) {
      const auto doc = parse(("<X3D version='4.0' profile='" + profile +
          "'><Scene>" + test.node + "</Scene></X3D>").c_str());
      const auto check = [&](const auto &scene) {
        const auto issues = only(scene, Category::Range);
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().severity == Severity::Error);
        CHECK(issues.front().message == test.diagnostic + " in " + profile);
        sdk::ValidateOptions options;
        options.profile = false;
        CHECK(sdk::validate(scene, options).valid());
      };
      check(doc);
      if (profile == "Core") {
        check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(doc), sdk::Encoding::ClassicVRML));
        check(sdk::parseDocument(sdk::JsonWriter().writeDocument(doc), sdk::Encoding::JSON));
      }
    }
  }
}

TEST_CASE("Full profile validates matrix and time array limits at authored fields") {
  const struct {
    const char *type;
    const char *value;
    int limit;
  } cases[] = {
      {"MFMatrix3d", "1 2 3 4 5 6 7 8 9 ", 256},
      {"MFMatrix3f", "1 2 3 4 5 6 7 8 9 ", 256},
      {"MFMatrix4d", "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 ", 256},
      {"MFMatrix4f", "1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 ", 256},
      {"MFTime", "123.125 ", 1000},
  };
  for (const auto &example : cases) {
    CAPTURE(std::string_view(example.type));
    std::string values;
    for (int i = 0; i < example.limit; ++i) values += example.value;
    for (bool exceeding : {false, true}) {
      CAPTURE(exceeding);
      if (exceeding) values += example.value;
      const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene><Script>") +
          "<field name='sample' accessType='initializeOnly' type='" + example.type +
          "' value='" + values + "'/></Script></Scene></X3D>";
      const auto doc = parse(xml.c_str());
      const auto check = [&](const auto &encoded) {
        const auto issues = only(encoded, Category::Range);
        REQUIRE(issues.size() == (exceeding ? 1u : 0u));
        if (exceeding) {
          CHECK(issues.front().severity == Severity::Error);
          CHECK(issues.front().message == std::string("Script.sample allows at most ") +
                (example.limit == 256 ? "256" : "1,000") + " values in Full");
        }
        sdk::ValidateOptions options;
        options.profile = false;
        CHECK(sdk::validate(encoded, options).valid());
      };
      check(doc);
      check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(doc), sdk::Encoding::ClassicVRML));
      check(sdk::parseDocument(sdk::JsonWriter().writeDocument(doc), sdk::Encoding::JSON));
    }
  }
}

TEST_CASE("Full profile validates color, vector and rotation array file limits") {
  const struct {
    const char *type;
    const char *tuple;
    int limit;
  } cases[] = {
      {"MFColor", "0.25 0.5 1 ", 15000},
      {"MFColorRGBA", "0.25 0.5 1 0.75 ", 15000},
      {"MFVec2d", "1 2 ", 15000},
      {"MFVec2f", "1 2 ", 15000},
      {"MFVec3d", "1 2 3 ", 15000},
      {"MFVec3f", "1 2 3 ", 15000},
      {"MFVec4d", "1 2 3 4 ", 15000},
      {"MFVec4f", "1 2 3 4 ", 15000},
      {"MFRotation", "0 1 0 1 ", 1000},
  };
  for (const auto &example : cases) {
    CAPTURE(std::string_view(example.type));
    std::string values;
    for (int i = 0; i < example.limit; ++i) values += example.tuple;
    const auto document = [&](const std::string &payload) {
      const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene><Script>") +
          "<field name='sample' accessType='inputOutput' type='" + example.type +
          "' value='" + payload + "'/></Script></Scene></X3D>";
      return parse(xml.c_str());
    };
    CHECK(only(document(values), Category::Range).empty());
    const auto overflow = document(values + example.tuple);
    const auto check = [&](const auto &encoded) {
      const auto issues = only(encoded, Category::Range);
      REQUIRE(issues.size() == 1);
      CHECK(issues.front().message == std::string("Script.sample allows at most ") +
            (example.limit == 1000 ? "1,000" : "15,000") + " values in Full");
      sdk::ValidateOptions options;
      options.profile = false;
      CHECK(sdk::validate(encoded, options).valid());
    };
    check(overflow);
    check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(overflow), sdk::Encoding::ClassicVRML));
    check(sdk::parseDocument(sdk::JsonWriter().writeDocument(overflow), sdk::Encoding::JSON));
  }
}

TEST_CASE("Full profile validates background colors and node-specific NURBS capacities") {
  const auto document = [](const std::string &content) {
    return parse(("<X3D version='4.0' profile='Full'><Scene>" + content + "</Scene></X3D>").c_str());
  };
  std::string colors;
  for (int i = 0; i < 15001; ++i) colors += "1 0 0 ";
  for (const std::string type : {"Background", "TextureBackground"}) {
    CAPTURE(type);
    const auto colorIssues = only(document("<" + type + " skyColor='" + colors + "'/>"), Category::Range);
    REQUIRE(colorIssues.size() == 1);
    CHECK(colorIssues.front().message == type + ".skyColor allows at most 15,000 values in Full");
  }

  std::string points;
  for (int i = 0; i < 1500; ++i) points += "0 0 ";
  const auto curve = [&](const std::string &payload) {
    return document("<NurbsCurve2D controlPoint='" + payload + "'/>");
  };
  CHECK(only(curve(points), Category::Range).empty());
  const auto issues = only(curve(points + "1 1"), Category::Range);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().message == "NurbsCurve2D.controlPoint allows at most 1,500 points in Full");
}

TEST_CASE("Full profile validates NURBS control nets and their dependent arrays") {
  const auto repeat = [](std::string_view token, int count) {
    std::string result;
    for (int i = 0; i < count; ++i) result += token;
    return result;
  };
  const auto world = [](const std::string &geometry) {
    return parse(("<X3D profile='Full' version='4.0'><Scene><Shape>" + geometry +
                  "</Shape></Scene></X3D>").c_str());
  };
  const auto check = [&](const auto &build, const std::string &accepted, const std::string &extra,
                         std::string_view message) {
    CHECK(only(world(build(accepted)), Category::Range).empty());
    const auto issues = only(world(build(accepted + extra)), Category::Range);
    REQUIRE(issues.size() == 1);
    CHECK(issues.front().message == message);
  };
  const auto control = [](const std::string &points) {
    return "<CoordinateDouble containerField='controlPoint' point='" + points + "'/>";
  };
  const auto points = repeat("0 0 0 ", 1500);
  const auto shape = [&](const std::string &tag, const std::string &attribute, const std::string &value,
                         const std::string &net) {
    return "<" + tag + " " + attribute + "='" + value + "'>" + control(net) + "</" + tag + ">";
  };
  for (const std::string type : {"NurbsCurve", "NurbsPatchSurface", "NurbsTrimmedSurface"}) {
    CAPTURE(type);
    check([&](const auto &net) { return shape(type, "weight", "", net); }, points, "0 0 0 ",
          type + ".controlPoint allows at most 1,500 points in Full");
    check([&](const auto &weights) { return shape(type, "weight", weights, points); },
          repeat("1 ", 1500), "1 ", type + ".weight allows at most 1,500 values in Full");
  }
  check([&](const auto &knots) {
    return "<NurbsCurve order='30' knot='" + knots + "'>" + control(points) + "</NurbsCurve>";
  }, repeat("0 ", 1530), "0 ", "NurbsCurve.knot allows at most 1,530 values in Full");
  check([&](const auto &knots) {
    return "<NurbsPatchSurface uDimension='750' vDimension='2' uOrder='30' vOrder='2' uKnot='" +
        knots + "'>" + control(points) + "</NurbsPatchSurface>";
  }, repeat("0 ", 1000), "0 ", "NurbsPatchSurface.uKnot allows at most 1,000 values in Full");
  check([](const auto &dimensions) {
    return "<NurbsPatchSurface " + dimensions + "/>";
  }, "uDimension='50'", " vDimension='31'",
     "NurbsPatchSurface.controlPoint allows at most 1,500 points in Full");
  check([&](const auto &uv) {
    return "<NurbsPatchSurface><NurbsTextureCoordinate containerField='texCoord' controlPoint='" +
        uv + "'/></NurbsPatchSurface>";
  }, repeat("0 0 ", 1500), "0 0 ", "NurbsTextureCoordinate.controlPoint allows at most 1,500 points in Full");

  const auto viaIs = parse(("<X3D profile='Full' version='4.0'><Scene>"
      "<ProtoDeclare name='Curve'><ProtoInterface>"
      "<field name='points' accessType='initializeOnly' type='SFNode'/>"
      "</ProtoInterface><ProtoBody><Shape><NurbsCurve><IS>"
      "<connect nodeField='controlPoint' protoField='points'/></IS></NurbsCurve></Shape>"
      "</ProtoBody></ProtoDeclare><ProtoInstance name='Curve'><fieldValue name='points'>"
      "<CoordinateDouble point='" + points + "0 0 0'/>"
      "</fieldValue></ProtoInstance></Scene></X3D>").c_str());
  const auto issues = only(viaIs, Category::Range);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().message == "NurbsCurve.controlPoint allows at most 1,500 points in Full");
}

TEST_CASE("Full profile extracts NURBS geometry and texture coordinates at order 30") {
  const auto extract = [](const std::string &geometry) {
    auto doc = parse(("<X3D profile='Full' version='4.0'><Scene><Shape>" + geometry +
                      "</Shape></Scene></X3D>").c_str());
    const auto validation = sdk::validate(doc);
    std::string diagnostics;
    for (const auto &issue : validation.diagnostics) diagnostics += issue.message + "\n";
    REQUIRE_MESSAGE(validation.valid(), diagnostics);
    auto session = sdk::RuntimeSession::create(std::move(doc));
    const auto delta = session->fullSnapshot();
    REQUIRE(delta.added.size() == 1);
    const auto mesh = session->extractor().item(delta.added.front()).mesh;
    REQUIRE(mesh);
    CHECK_FALSE(mesh->positions.empty());
    return mesh;
  };

  std::string curvePoints;
  std::string curveWeights;
  std::string knots;
  for (int i = 0; i < 1500; ++i) {
    curvePoints += std::to_string(i) + " 0 0 ";
    curveWeights += "1 ";
  }
  for (int i = 0; i < 30; ++i) knots += "0 ";
  for (int i = 1; i <= 1470; ++i) knots += std::to_string(i) + " ";
  for (int i = 0; i < 30; ++i) knots += "1471 ";
  const auto curve = extract("<NurbsCurve order='30' tessellation='30' weight='" + curveWeights +
      "' knot='" + knots + "'><Coordinate containerField='controlPoint' point='" + curvePoints +
      "'/></NurbsCurve>");
  REQUIRE_FALSE(curve->positions.empty());
  CHECK(curve->positions.front().x == doctest::Approx(0));
  CHECK(curve->positions.back().x == doctest::Approx(1499));

  std::string grid;
  std::string uv;
  for (int v = 0; v < 30; ++v) {
    for (int u = 0; u < 50; ++u) {
      grid += std::to_string(u) + " " + std::to_string(v) + " 0 ";
      uv += std::to_string((49 - u) / 49.0) + " " + std::to_string(v / 29.0) + " ";
    }
  }
  const std::string dimensions = " uOrder='30' vOrder='30' uDimension='50' vDimension='30'";
  const auto texture = "<NurbsTextureCoordinate containerField='texCoord'" + dimensions +
      " controlPoint='" + uv + "' weight='" + curveWeights + "'/>";
  for (const std::string type : {"NurbsPatchSurface", "NurbsTrimmedSurface"}) {
    CAPTURE(type);
    const auto mesh = extract("<" + type + dimensions + " uTessellation='30' vTessellation='30' weight='" +
        curveWeights + "'><Coordinate containerField='controlPoint' point='" + grid + "'/>" +
        texture + "</" + type + ">");
    REQUIRE(mesh->texcoords.size() == mesh->positions.size());
    const auto last = std::ranges::max_element(mesh->positions, {}, &x3d::core::SFVec3f::x);
    REQUIRE(last != mesh->positions.end());
    CHECK(last->x == doctest::Approx(49));
    const auto index = static_cast<std::size_t>(last - mesh->positions.begin());
    CHECK(mesh->texcoords[index].x == doctest::Approx(0));
  }

  const auto contourPoints = [] {
    std::string points;
    const auto addPoint = [&](double u, double v) {
      points += std::to_string(u) + " " + std::to_string(v) + " ";
    };
    for (int i = 0; i < 375; ++i) addPoint(0.125 + 0.75 * i / 375, 0.125);
    for (int i = 0; i < 375; ++i) addPoint(0.875, 0.125 + 0.75 * i / 375);
    for (int i = 0; i < 375; ++i) addPoint(0.875 - 0.75 * i / 375, 0.875);
    for (int i = 0; i < 374; ++i) addPoint(0.125, 0.875 - 0.75 * i / 374);
    addPoint(0.125, 0.125);
    return points;
  };
  const auto trimmed = extract("<NurbsTrimmedSurface" + dimensions +
      " uTessellation='30' vTessellation='30'><Coordinate containerField='controlPoint' point='" +
      grid + "'/><Contour2D><ContourPolyline2D controlPoint='" + contourPoints() +
      "'/></Contour2D></NurbsTrimmedSurface>");
  REQUIRE_FALSE(trimmed->positions.empty());
  CHECK(std::ranges::all_of(trimmed->positions, [](const auto &p) { return p.x > 0 && p.x < 49; }));

  std::string profile;
  std::string path2D;
  std::string path3D;
  for (int i = 0; i < 30; ++i) {
    profile += "1 " + std::to_string(i) + " ";
    path2D += "1 " + std::to_string(i) + " ";
    path3D += std::to_string(i) + " 0 0 ";
  }
  const auto twoDimensional = [](const std::string &field, const std::string &points) {
    return "<NurbsCurve2D containerField='" + field + "' order='30' tessellation='30' controlPoint='" +
        points + "'/>";
  };
  const auto swept = extract("<NurbsSweptSurface>" + twoDimensional("crossSectionCurve", profile) +
      "<NurbsCurve containerField='trajectoryCurve' order='30' tessellation='30'>"
      "<Coordinate containerField='controlPoint' point='" + path3D + "'/></NurbsCurve></NurbsSweptSurface>");
  CHECK(swept->indices.size() == 30 * 30 * 6);
  const auto swung = extract("<NurbsSwungSurface>" + twoDimensional("profileCurve", profile) +
      twoDimensional("trajectoryCurve", path2D) + "</NurbsSwungSurface>");
  CHECK(swung->indices.size() == 30 * 30 * 6);
}

TEST_CASE("Full profile validates vertex matrix arrays supplied directly and through IS") {
  const auto mesh = [](const std::string &attribute) {
    return "<Shape><TriangleSet>" + attribute + "</TriangleSet></Shape>";
  };
  const auto document = [](const std::string &content, std::string_view edition = "4.0") {
    return parse(("<X3D version='" + std::string(edition) + "' profile='Full'><Scene>" +
                  content + "</Scene></X3D>").c_str());
  };
  for (const std::string dimension : {"3", "4"}) {
    CAPTURE(dimension);
    const auto node = "Matrix" + dimension + "VertexAttribute";
    const auto type = "MFMatrix" + dimension + "f";
    const std::string_view value = dimension == "3"
        ? "1 0 0 0 1 0 0 0 1 " : "1 0 0 0 0 1 0 0 0 0 1 0 0 0 0 1 ";
    std::string values;
    const auto authored = [&](std::string_view payload) {
      return mesh("<" + node + " name='basis' value='" + std::string(payload) + "'/>");
    };
    for (int i = 0; i < 257; ++i) values += value;
    CHECK(only(document(authored(std::string_view(values).substr(0, 256 * value.size()))),
               Category::Range).empty());
    const auto direct = authored(values);
    const auto viaIs = "<ProtoDeclare name='Mesh'><ProtoInterface>"
        "<field name='basis' accessType='initializeOnly' type='" + type + "'/>"
        "</ProtoInterface><ProtoBody>" +
        mesh("<" + node + " name='basis'><IS>"
             "<connect nodeField='value' protoField='basis'/></IS></" + node + ">") +
        "</ProtoBody></ProtoDeclare><ProtoInstance name='Mesh'>"
        "<fieldValue name='basis' value='" + values + "'/></ProtoInstance>";
    const auto message = node + ".value allows at most 256 values in Full";
    for (const auto &content : {direct, viaIs}) {
      const auto issues = only(document(content), Category::Range);
      REQUIRE(issues.size() == 1);
      CHECK(issues.front().message == message);
    }
    CHECK(only(document(direct, "3.3"), Category::Range).empty());

    const auto inlineDoc = sdk::parseDocument(
        R"(<X3D version='4.0' profile='Full'><Scene><Inline url='"matrices.x3d"'/></Scene></X3D>)",
        sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
          auto child = document(direct);
          return std::make_shared<sdk::Scene>(std::move(child.scene));
        });
    REQUIRE(inlineDoc.scene.expandedInlineScenes.size() == 1);
    const auto issues = only(inlineDoc, Category::Range);
    REQUIRE(issues.size() == 1);
    CHECK(issues.front().message == message);
  }
}

TEST_CASE("Full profile validates authored SFString and MFString limits in UTF-8 octets") {
  const auto document = [](const std::string &content, std::string_view edition = "4.0") {
    return parse(("<X3D version='" + std::string(edition) + "' profile='Full'><Scene>" +
                  content + "</Scene></X3D>").c_str());
  };
  std::string text;
  for (int i = 0; i < 15000; ++i) text += "\xc3\xa9";
  const auto worldInfo = [](const std::string &title, const std::string &info) {
    return "<WorldInfo title='" + title + "' info='" + info + "'/>";
  };
  std::string strings;
  for (int i = 0; i < 10; ++i) strings += "\"" + text + "\" ";
  CHECK(only(document(worldInfo(text, strings)), Category::Range).empty());

  const auto oversized = document(worldInfo(text + "a", strings + "\"" + text + "b\""));
  const auto check = [](const auto &doc) {
    const auto issues = only(doc, Category::Range);
    REQUIRE(issues.size() == 3);
    const auto hasMessage = [&](std::string_view message) {
      return std::ranges::any_of(issues, [&](const auto &issue) { return issue.message == message; });
    };
    CHECK(hasMessage("WorldInfo.title allows at most 30,000 UTF-8 octets in Full"));
    CHECK(hasMessage("WorldInfo.info allows at most 10 strings in Full"));
    CHECK(hasMessage("WorldInfo.info allows at most 30,000 UTF-8 octets per string in Full"));
    sdk::ValidateOptions options;
    options.profile = false;
    CHECK(sdk::validate(doc, options).valid());
  };
  check(oversized);
  check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(oversized), sdk::Encoding::ClassicVRML));
  check(sdk::parseDocument(sdk::JsonWriter().writeDocument(oversized), sdk::Encoding::JSON));
  CHECK(only(document(worldInfo(text + "a", strings), "4.1"), Category::Range).empty());

  const std::string script = "<Script><field name='note' type='SFString' accessType='initializeOnly' value='" +
      text + "a'/></Script>";
  const auto scriptIssues = only(document(script), Category::Range);
  REQUIRE(scriptIssues.size() == 1);
  CHECK(scriptIssues.front().message == "Script.note allows at most 30,000 UTF-8 octets in Full");

  const auto outsideTable = document("<Shape><Appearance><AcousticProperties DEF='Acoustics' description='" +
      text + "a'/></Appearance><Box/></Shape>");
  REQUIRE(outsideTable.scene.resolve("Acoustics"));
  CHECK(only(outsideTable, Category::Range).empty());
}

TEST_CASE("Annex profiles count UTF-8 string limits on their listed nodes") {
  const auto doc = [](std::string_view profile, const std::string &body, std::string_view version = "4.0") {
    return sdk::parseDocument("<X3D version='" + std::string(version) + "' profile='" +
        std::string(profile) + "'><Scene>" + body + "</Scene></X3D>");
  };
  std::string text;
  for (int i = 0; i < 15'000; ++i) text += "\xc3\xa9";
  const std::string entries = "\"" + text + "\" \"1\" \"2\" \"3\" \"4\" \"5\" \"6\" \"7\" \"8\" \"9\"";
  const auto worldInfo = [](const std::string &title, const std::string &info) {
    return "<WorldInfo DEF='Info' title='" + title + "' info='" + info + "'/>";
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive", "Immersive",
                                    "CADInterchange", "MedicalInterchange"}) {
    CAPTURE(profile);
    const auto atLimit = doc(profile, worldInfo(text, entries));
    REQUIRE(sdk::validate(atLimit).valid());
    const auto info = std::dynamic_pointer_cast<x3d::nodes::WorldInfo>(atLimit.scene.resolve("Info"));
    REQUIRE(info);
    CHECK(info->getTitle() == text);
    REQUIRE(info->getInfo().size() == 10);
    CHECK(info->getInfo().front() == text);
    CHECK(info->getInfo().back() == "9");

    const auto over = doc(profile, worldInfo(text + "x", entries + " \"" + text + "x\""));
    const auto verify = [&](const auto &parsed) {
      const auto issues = only(parsed, Category::Range);
      REQUIRE(issues.size() == 3);
      for (const std::string limit : {"title allows at most 30,000 UTF-8 octets",
                                      "info allows at most 10 strings",
                                      "info allows at most 30,000 UTF-8 octets per string"})
        CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
          return issue.message == "WorldInfo." + limit + " in " + profile;
        }));
    };
    verify(over);
    verify(sdk::parseDocument(sdk::VrmlWriter().writeDocument(over)));
    verify(sdk::parseDocument(sdk::JsonWriter().writeDocument(over)));
  }
  CHECK(only(doc("Interchange", worldInfo(text + "x", entries), "4.1"), Category::Range).empty());
  CHECK(only(doc("Interchange", "<AudioClip description='" + text + "x'/>"), Category::Range).empty());

  std::string hundredCharacters;
  for (int i = 0; i < 100; ++i) hundredCharacters += "\xc3\xa9";
  for (const std::string profile : {"Immersive", "MedicalInterchange"}) {
    std::string lines;
    for (int i = 0; i < 100; ++i) lines += "\"" + hundredCharacters + "\" ";
    const auto label = [](const std::string &strings) { return "<Shape><Text string='" + strings + "'/></Shape>"; };
    CHECK(only(doc(profile, label(lines)), Category::Range).empty());
    const auto issues = only(doc(profile, label(lines + "\"" + hundredCharacters + "x\"")), Category::Range);
    REQUIRE(issues.size() == 2);
  }

  const auto proto = [&](const std::string &defaultText, const std::string &instance) {
    return "<ProtoDeclare name='Info'><ProtoInterface>"
        "<field name='label' accessType='initializeOnly' type='SFString' value='" + defaultText +
        "'/></ProtoInterface><ProtoBody><WorldInfo><IS><connect nodeField='title' protoField='label'/>"
        "</IS></WorldInfo></ProtoBody></ProtoDeclare>" + instance;
  };
  const auto defaultIssue = only(doc("Immersive", proto(text + "x", "")), Category::Range);
  REQUIRE(defaultIssue.size() == 1);
  CHECK(defaultIssue[0].message == "WorldInfo.title allows at most 30,000 UTF-8 octets in Immersive");
  const auto overrideIssue = only(doc("Immersive", proto(text,
      "<ProtoInstance name='Info'><fieldValue name='label' value='" + text +
      "x'/></ProtoInstance>")), Category::Range);
  REQUIRE(overrideIssue.size() == 1);
  CHECK(overrideIssue[0].message == defaultIssue[0].message);
}

TEST_CASE("Annex grouping limits count authored placements and keep 500 shared shapes") {
  auto body = std::string("<Shape><Box DEF='Shared'/></Shape>");
  const std::string extra = "<Shape><Box USE='Shared'/></Shape>";
  for (int i = 1; i < 500; ++i) body += extra;
  const auto authored = [](std::string_view profile, std::string_view node, const std::string &children) {
    const std::string type(node);
    return sdk::parseDocument("<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><" + type + ">" + children + "</" + type + "></Scene></X3D>");
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive", "Immersive",
                                    "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    for (const std::string_view node : {"Group", "Transform"}) {
      CAPTURE(node);
      auto atLimit = authored(profile, node, body);
      REQUIRE(sdk::validate(atLimit).valid());
      auto session = sdk::RuntimeSession::create(std::move(atLimit));
      session->tick(0);
      CHECK(session->fullSnapshot().added.size() == 500);

      const auto oversized = authored(profile, node, body + extra);
      const auto issues = only(oversized, Category::Range);
      REQUIRE(issues.size() == 1);
      CHECK(issues[0].message == std::string(node) + ".children allows at most 500 values in " + profile);
    }
  }
  std::string cadChildren;
  for (int i = 0; i < 501; ++i) cadChildren += "<Group/>";
  CHECK(sdk::validate(authored("CADInterchange", "Group", cadChildren)).valid());
}

TEST_CASE("Full profile uses the Text string count and character limits") {
  const auto document = [](const std::string &strings) {
    return parse(("<X3D version='4.0' profile='Full'><Scene><Shape><Text DEF='Label' string='" +
                  strings + "'/></Shape></Scene></X3D>").c_str());
  };
  std::string line;
  for (int i = 0; i < 100; ++i) line += "\xc3\xa9";
  std::string lines;
  for (int i = 0; i < 100; ++i) lines += "\"" + line + "\" ";
  auto boundary = document(lines);
  CHECK(sdk::validate(boundary).valid());
  auto session = sdk::RuntimeSession::create(std::move(boundary));
  const auto label = std::dynamic_pointer_cast<x3d::nodes::Text>(session->scene().resolve("Label"));
  REQUIRE(label);
  session->tick(0);
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
  REQUIRE(mesh);
  CHECK(mesh->positions.size() == 100 * 100 * 4);
  CHECK(mesh->indices.size() == 100 * 100 * 6);
  CHECK(label->getLineBounds().size() == 100);
  const auto issues = only(document(lines + "\"" + line + "a\""), Category::Range);
  REQUIRE(issues.size() == 2);
  CHECK(std::ranges::any_of(issues, [](const auto &issue) {
    return issue.message == "Text.string allows at most 100 strings in Full";
  }));
  CHECK(std::ranges::any_of(issues, [](const auto &issue) {
    return issue.message == "Text.string allows at most 100 characters per string in Full";
  }));
}

TEST_CASE("Full profile validates numeric array file limits and height overrides") {
  const auto world = [](const std::string &content) {
    return parse(("<X3D profile='Full' version='4.0'><Scene>" + content + "</Scene></X3D>").c_str());
  };
  const struct {
    const char *tag;
    const char *field;
    const char *type;
    const char *displayedLimit;
    int limit;
  } cases[] = {
      {"Script", "measurements", "MFDouble", "1,000", 1000},
      {"Script", "samples", "MFFloat", "1,000", 1000},
      {"Script", "indices", "MFInt32", "20,000", 20000},
      {"ElevationGrid", "height", "", "16,000", 16000},
      {"GeoElevationGrid", "height", "", "16,000", 16000},
      {"IntegerSequencer", "keyValue", "", "20,000", 20000},
  };
  for (const auto &example : cases) {
    CAPTURE(std::string_view(example.tag));
    CAPTURE(std::string_view(example.field));
    std::string values;
    for (int i = 0; i < example.limit; ++i) values += "0 ";
    const auto doc = [&](const std::string &payload) {
      if (*example.type)
        return world(std::string("<Script><field name='") + example.field + "' type='" + example.type +
            "' accessType='initializeOnly' value='" + payload + "'/></Script>");
      if (std::string_view(example.field) == "height")
        return world(std::string("<Shape><") + example.tag + " xDimension='128' zDimension='125' height='" +
            payload + "'/></Shape>");
      return world(std::string("<") + example.tag + " " + example.field + "='" + payload + "'/>");
    };
    CHECK(only(doc(values), Category::Range).empty());
    const auto issues = only(doc(values + "0"), Category::Range);
    REQUIRE(issues.size() == 1);
    CHECK(issues.front().message == std::string(example.tag) + "." + example.field +
        " allows at most " + example.displayedLimit + " values in Full");
  }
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
      CHECK(sdk::validate(world(profile, "4.0", lexicalChain(5, inGroup))).valid());
      const auto overflow = world(profile, "4.0", lexicalChain(6, inGroup));
      const auto check = [&](const auto &doc) {
        const auto issues = only(doc, Category::Range);
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().severity == Severity::Error);
        CHECK(issues.front().message == "PROTO 'Level6' exceeds 5 definition levels in " + profile);
        sdk::ValidateOptions withoutProfile;
        withoutProfile.profile = false;
        CHECK(sdk::validate(doc, withoutProfile).valid());
      };
      check(overflow);
      check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(overflow), sdk::Encoding::ClassicVRML));
      check(sdk::parseDocument(sdk::JsonWriter().writeDocument(overflow), sdk::Encoding::JSON));
      CHECK(only(world(profile, "4.1", lexicalChain(6, inGroup)), Category::Range).empty());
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
  CHECK(sdk::validate(world("Full", "4.0", declarations + body)).valid());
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
        const auto issues = only(*doc, Category::Range);
        REQUIRE(issues.size() == (depth == 5 ? 0u : 1u));
        if (!issues.empty())
          CHECK(issues.front().message == "PROTO 'Level6' exceeds 5 definition levels in " + profile);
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
  CHECK(sdk::validate(separate).valid());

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
  const auto issues = only(sharedPrimary, Category::Range);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().message == "PROTO 'Level6' exceeds 5 definition levels in Immersive");
}

TEST_CASE("Full profile extracts the last of 16000 authored grid heights") {
  std::string values;
  for (int i = 0; i < 15999; ++i) values += "0 ";
  values += "10";
  for (const std::string type : {"ElevationGrid", "GeoElevationGrid"}) {
    CAPTURE(type);
    const bool geographic = type == "GeoElevationGrid";
    const auto placement = geographic
        ? " xSpacing='0.00001' zSpacing='0.00001'><GeoOrigin rotateYUp='true'/></GeoElevationGrid>"
        : "/>";
    auto doc = parse(("<X3D profile='Full' version='4.0'><Scene><Shape><" + type +
        " xDimension='128' zDimension='125' height='" + values + "'" + placement +
        "</Shape></Scene></X3D>").c_str());
    CHECK(sdk::validate(doc).valid());
    auto session = sdk::RuntimeSession::create(std::move(doc));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &mesh = session->extractor().item(snapshot.added.front()).mesh;
    REQUIRE(mesh);
    CHECK(mesh->indices.size() == 127 * 124 * 6);
    REQUIRE(mesh->latticeIndex.size() == mesh->positions.size());
    const auto tail = std::ranges::find(mesh->latticeIndex, 15999);
    REQUIRE(tail != mesh->latticeIndex.end());
    const auto vertex = static_cast<std::size_t>(tail - mesh->latticeIndex.begin());
    CHECK(mesh->positions[vertex].y == doctest::Approx(10.0f).epsilon(0.01));
  }
}

TEST_CASE("Full profile validates node lists including USE and prototype initialization") {
  const auto world = [](const std::string &content) {
    return parse(("<X3D profile='Full' version='4.0'><Scene>" + content + "</Scene></X3D>").c_str());
  };
  std::string children = "<Group DEF='Shared'/>";
  for (int i = 1; i < 500; ++i) children += "<Group USE='Shared'/>";
  const auto checkBoundary = [&](const auto &make, std::string_view message) {
    CHECK(only(make(children), Category::Range).empty());
    const auto issues = only(make(children + "<Group USE='Shared'/>"), Category::Range);
    REQUIRE(issues.size() == 1);
    CHECK(issues.front().message == message);
  };
  checkBoundary([&](const auto &nodes) { return world("<Group>" + nodes + "</Group>"); },
                "Group.children allows at most 500 values in Full");
  checkBoundary([&](const auto &nodes) {
    return world("<Script><field name='objects' type='MFNode' accessType='initializeOnly'>" +
                 nodes + "</field></Script>");
  }, "Script.objects allows at most 500 values in Full");
  checkBoundary([&](const auto &nodes) {
    return world("<ProtoDeclare name='Container'><ProtoInterface>"
        "<field name='items' type='MFNode' accessType='initializeOnly'/>"
        "</ProtoInterface><ProtoBody><Group><IS><connect nodeField='children' protoField='items'/>"
        "</IS></Group></ProtoBody></ProtoDeclare><ProtoInstance name='Container'>"
        "<fieldValue name='items'>" + nodes + "</fieldValue></ProtoInstance>");
  }, "Group.children allows at most 500 values in Full");

  std::string contours;
  for (int i = 0; i < 10; ++i) contours += "<Contour2D/>";
  const auto surface = [&](const auto &children) {
    return world("<Shape><NurbsTrimmedSurface>" + children + "</NurbsTrimmedSurface></Shape>");
  };
  CHECK(only(surface(contours), Category::Range).empty());
  const auto issues = only(surface(contours + "<Contour2D/>"), Category::Range);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().message == "NurbsTrimmedSurface.trimmingContour allows at most 10 values in Full");
}

TEST_CASE("a lower component declaration preserves the profile's support level") {
  const auto doc = parse(
      R"(<X3D version="4.0" profile="Immersive"><head><component name="Lighting" level="1"/>)"
      R"(</head><Scene><SpotLight/></Scene></X3D>)");
  CHECK(only(doc, Category::ProfileExceeded).empty());
}

TEST_CASE("Full and Immersive validate Script and prototype fields per access type") {
  constexpr std::array<std::string_view, 4> modes{
      "initializeOnly", "inputOnly", "outputOnly", "inputOutput"};
  const auto fields = [&](std::size_t limit, std::size_t overflowing) {
    std::string result;
    for (std::size_t mode = 0; mode < modes.size(); ++mode) {
      for (std::size_t i = 0; i < limit + (mode == overflowing); ++i) {
        result += "<field name='f" + std::to_string(mode) + "_" + std::to_string(i) +
            "' accessType='" + std::string(modes[mode]) + "' type='SFFloat'/>";
      }
    }
    return result;
  };
  for (const std::string profile : {"Full", "Immersive"}) {
    CAPTURE(profile);
    const auto document = [&](const std::string &fragment) {
      return parse(("<X3D version='4.0' profile='" + profile + "'><Scene>" +
          fragment + "</Scene></X3D>").c_str());
    };
    const auto check = [&](const std::string &node, std::size_t limit, const auto &wrap) {
      CAPTURE(node);
      CHECK(only(document(wrap(fields(limit, modes.size()))), Category::Range).empty());
      for (std::size_t mode = 0; mode < modes.size(); ++mode) {
        CAPTURE(modes[mode]);
        const auto original = document(wrap(fields(limit, mode)));
        const auto checkError = [&](const auto &candidate) {
          const auto diagnostics = only(candidate, Category::Range);
          REQUIRE(diagnostics.size() == 1);
          CHECK(diagnostics.front().severity == Severity::Error);
          CHECK(diagnostics.front().message == node + " allows at most " +
                std::to_string(limit) + " " + std::string(modes[mode]) + " fields in " + profile);
        };
        checkError(original);
        checkError(sdk::parseDocument(sdk::VrmlWriter().writeDocument(original), sdk::Encoding::ClassicVRML));
        checkError(sdk::parseDocument(sdk::JsonWriter().writeDocument(original), sdk::Encoding::JSON));
        sdk::ValidateOptions options;
        options.profile = false;
        CHECK(std::ranges::none_of(sdk::validate(original, options).diagnostics,
                                   [](const auto &issue) { return issue.category == Category::Range; }));
      }
    };
    check("Script", 25, [](const std::string &interface) {
      return "<Script DEF='OfInterest'>" + interface + "</Script>";
    });
    const auto exactScript = document("<Script DEF='FullInterface'>" + fields(25, modes.size()) + "</Script>");
    const auto script = exactScript.scene.resolve("FullInterface");
    REQUIRE(script);
    const auto declarations = exactScript.scene.authorFields->authorFields(*script);
    REQUIRE(declarations.size() == 100);
    for (const auto mode : {x3d::core::AccessType::InitializeOnly, x3d::core::AccessType::InputOnly,
                            x3d::core::AccessType::OutputOnly, x3d::core::AccessType::InputOutput}) {
      CHECK(std::ranges::count(declarations, mode, &x3d::core::FieldInfo::access) == 25);
    }
    check("ProtoDeclare", 30, [](const std::string &interface) {
      return "<ProtoDeclare name='P'><ProtoInterface>" + interface +
          "</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>";
    });
    check("ExternProtoDeclare", 30, [](const std::string &interface) {
      return "<ExternProtoDeclare name='E' url='&quot;lib.x3d&quot;'>" + interface + "</ExternProtoDeclare>";
    });
    check("Script", 25, [](const std::string &interface) {
      return "<ProtoDeclare name='P'><ProtoBody><Script DEF='Nested'>" + interface +
          "</Script></ProtoBody></ProtoDeclare>";
    });
  }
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
    CHECK(sdk::validate(document(profile, eight + "<DirectionalLight on='false'/>")).valid());
    const auto over = only(document(profile, "<Group>" + nine + "</Group>"), Category::Range);
    REQUIRE(over.size() == 1);
    CHECK(over.front().severity == Severity::Error);
    CHECK(over.front().message == std::string(profile) +
          " allows at most eight simultaneous authored lights per presentation layer");
  }
  CHECK(only(document("Interchange", nine, "4.1"), Category::Range).empty());
  CHECK(only(document("Core", nine), Category::Range).empty());
  sdk::ValidateOptions options;
  options.profile = false;
  CHECK(sdk::validate(document("Interchange", nine), options).valid());

  const auto checkFull = [&](std::string_view nodes, bool tooMany) {
    const auto issues = only(document("Full", nodes), Category::Range);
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
  CHECK(sdk::validate(document("Interactive", mixed)).valid());
  CHECK(only(document("Interactive", mixed + "<SpotLight/>"), Category::Range).size() == 1);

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
  CHECK(only(valid, Category::Range).empty());
  const auto over = only(withInline("nine.x3d"), Category::Range);
  REQUIRE(over.size() == 1);
  CHECK(over.front().message.starts_with("Interchange allows"));
}

TEST_CASE("Inline declarations extend the root's required component levels") {
  const x3d::runtime::InlineResolver resolver = [&](const auto &urls, const auto &) {
    const char *xml = urls.front() == "child.x3d"
        ? R"(<X3D version="4.0" profile="Interchange"><head><component name="Networking" level="2"/><component name="Sound" level="3"/></head><Scene><Inline url='"leaf.x3d"'/></Scene></X3D>)"
        : R"(<X3D version="4.0" profile="Interchange"><head><component name="Sound" level="3"/></head><Scene/></X3D>)";
    auto doc = sdk::parseDocument(xml, sdk::Encoding::XML, "", {}, resolver);
    return std::make_shared<x3d::runtime::Scene>(std::move(doc.scene));
  };
  const auto root = [&](int level) {
    return sdk::parseDocument(
        R"(<X3D version="4.0" profile="Interchange"><head><component name="Networking" level="2"/><component name="Sound" level=")" +
        std::to_string(level) +
        R"("/></head><Scene><Inline url='"child.x3d"'/></Scene></X3D>)",
        sdk::Encoding::XML, "", {}, resolver);
  };

  const auto low = root(1);
  CHECK(low.scene.expandedInlineScenes.empty());
  const auto diags = only(low, Category::ProfileExceeded);
  REQUIRE(diags.size() == 1);
  CHECK(diags.front().severity == Severity::Error);
  CHECK(diags.front().message ==
        "Inline declarations require component Sound:3 above the containing profile "
        "Interchange and its component declarations");
  sdk::ValidateOptions options;
  options.profile = false;
  CHECK(sdk::validate(low, options).valid());
  CHECK(sdk::validate(root(3)).valid());
}

TEST_CASE("Inline profile requirements apply to an empty child scene") {
  const auto resolver = [](const auto &, const auto &) {
    auto doc = parse(R"(<X3D version="4.0" profile="Interactive"><Scene/></X3D>)");
    return std::make_shared<x3d::runtime::Scene>(std::move(doc.scene));
  };
  const auto root = [&](const std::string &profile) {
    return sdk::parseDocument(
        R"(<X3D version="4.0" profile=")" + profile +
        R"("><head><component name="Networking" level="2"/></head><Scene><Inline url='"child.x3d"'/></Scene></X3D>)",
        sdk::Encoding::XML, "", {}, resolver);
  };
  const auto diags = only(root("Interchange"), Category::ProfileExceeded);
  CHECK(std::ranges::any_of(diags, [](const auto &d) {
    return d.message.starts_with("Inline declarations require component PointingDeviceSensor:");
  }));
  CHECK(sdk::validate(root("Interactive")).valid());
}

TEST_CASE("host prerequisites audit covers the published X3D 4.0 support levels") {
  // The source inventory compares this generated table with the published
  // support rows. Check the public result for each row, merged with the
  // prerequisites of all lower levels.
  const std::map<std::string, std::vector<std::vector<sdk::Component>>> table = {
#include "component_prerequisites_4_0.gen.inc"
  };
  REQUIRE(table.size() == 36);
  unsigned levels = 0;
  for (const auto &unboundPair : table) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &name = std::get<0>(unboundPair);
    const auto &rows = std::get<1>(unboundPair);
    std::map<std::string, int> expected;
    for (std::size_t i = 0; i < rows.size(); ++i) {
      ++levels;
      const auto level = static_cast<int>(i + 1);
      CAPTURE(name);
      CAPTURE(level);
      for (const auto &[dependency, minimum] : rows[i])
        expected[dependency] = std::max(expected[dependency], minimum);
      const sdk::HostCapabilities advertised{{{name, level}}, {}};
      const auto audit = sdk::hostPrerequisiteShortfalls(advertised, {4, 0});
      REQUIRE(audit);
      REQUIRE(audit->size() == expected.size());
      std::size_t j = 0;
      for (const auto &[dependency, minimum] : expected) {
        CHECK((*audit)[j].claim.name == name);
        CHECK((*audit)[j].claim.level == level);
        CHECK((*audit)[j].prerequisite.name == dependency);
        CHECK((*audit)[j].prerequisite.level == minimum);
        CHECK((*audit)[j].prerequisiteDefined ==
              (static_cast<std::size_t>(minimum) <= table.at(dependency).size()));
        ++j;
      }
    }
  }
  CHECK(levels == 94);
}

TEST_CASE("X3D 4.0 HAnim support levels use the Table 26.2 prerequisites") {
  const std::vector<sdk::Component> required{{"Core", 1}, {"Geometry3D", 2},
      {"Grouping", 1}, {"Navigation", 2}, {"Shape", 1}, {"Texturing", 1}};
  for (int level = 1; level <= 3; ++level) {
    CAPTURE(level);
    sdk::HostCapabilities host{{{"HAnim", level}}, {}};
    const auto missing = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(missing);
    REQUIRE(missing->size() == required.size());
    for (std::size_t i = 0; i < required.size(); ++i) {
      CHECK((*missing)[i].prerequisite.name == required[i].name);
      CHECK((*missing)[i].prerequisite.level == required[i].level);
      CHECK((*missing)[i].prerequisiteDefined);
    }
    host.components.insert(host.components.end(), required.begin(), required.end());
    const auto complete = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(complete);
    CHECK(std::ranges::none_of(*complete, [](const auto &entry) { return entry.claim.name == "HAnim"; }));
  }
}

TEST_CASE("X3D 4.0 Sound levels use Table 16.3 nodes and prerequisites") {
  constexpr x3d::core::X3DVersion edition{4, 0};
  const auto document = [](int level, const std::string &contents) {
    return sdk::parseDocument(
        "<X3D version='4.0' profile='Core'><head><component name='Sound' level='" +
        std::to_string(level) + "'/></head><Scene>" + contents + "</Scene></X3D>");
  };

  CHECK(only(document(1, "<AudioClip/><Sound/>"), Category::ProfileExceeded).empty());
  // An optional field at level 1 may still be authored and supplied by a host.
  CHECK(only(document(1, "<Sound><AudioClip/></Sound>"), Category::ProfileExceeded).empty());
  CHECK(only(document(2, "<Sound><AudioClip/></Sound>"), Category::ProfileExceeded).empty());

  for (const std::string type : {"Analyser", "AudioDestination", "BiquadFilter",
                                "BufferAudioSource", "ChannelMerger", "ChannelSelector",
                                "ChannelSplitter", "Convolver", "Delay", "DynamicsCompressor",
                                "Gain", "ListenerPointSource", "MicrophoneSource", "OscillatorSource",
                                "PeriodicWave", "SpatialSound", "StreamAudioDestination",
                                "StreamAudioSource", "WaveShaper"}) {
    CAPTURE(type);
    const bool offersDoppler = type == "ListenerPointSource" || type == "SpatialSound";
    const auto node = "<" + type + (offersDoppler ? " dopplerEnabled='true'" : "") + "/>";
    const auto missing = only(document(1, node), Category::ProfileExceeded);
    REQUIRE(missing.size() == 1);
    CHECK(missing.front().message.find("component Sound:2") != std::string::npos);
    CHECK(only(document(2, node), Category::ProfileExceeded).empty());
    CHECK(only(document(3, node), Category::ProfileExceeded).empty());
  }

  for (int level = 1; level <= 3; ++level) {
    CAPTURE(level);
    sdk::HostCapabilities host{{{"Sound", level}}, {}};
    const auto missing = sdk::hostPrerequisiteShortfalls(host, edition);
    REQUIRE(missing);
    REQUIRE(missing->size() == 2);
    CHECK((*missing)[0].prerequisite.name == "Core");
    CHECK((*missing)[0].prerequisite.level == 1);
    CHECK((*missing)[1].prerequisite.name == "Time");
    CHECK((*missing)[1].prerequisite.level == 1);
    host.components.insert(host.components.end(), {{"Core", 1}, {"Time", 1}});
    const auto complete = sdk::hostPrerequisiteShortfalls(host, edition);
    REQUIRE(complete);
    CHECK(complete->empty());

    for (int requested = 1; requested <= 3; ++requested) {
      sdk::SessionOptions options;
      options.hostCapabilities = host;
      if (requested <= level) {
        CHECK(sdk::RuntimeSession::create(document(requested, ""), options));
      } else {
        const auto required = "Sound:" + std::to_string(requested);
        CHECK_THROWS_WITH_AS(sdk::RuntimeSession::create(document(requested, ""), options),
                             doctest::Contains(required.c_str()), std::invalid_argument);
      }
    }
  }
}

TEST_CASE("X3D 4.0 Shape declarations follow Table 12.4 node levels") {
  const auto document = [](int level, std::string_view children) {
    return sdk::parseDocument("<X3D version='4.0' profile='Core'><head><component name='Shape' level='" +
        std::to_string(level) + "'/></head><Scene><Shape><Appearance>" +
        std::string(children) + "</Appearance></Shape></Scene></X3D>");
  };
  const std::array<std::pair<int, const char *>, 8> cases{{
      {1, "<UnlitMaterial/>"}, {1, "<Material/>"},
      {2, "<LineProperties/>"}, {2, "<PhysicalMaterial/>"},
      {3, "<FillProperties/>"}, {3, "<PointProperties/>"},
      {3, "<TwoSidedMaterial/>"}, {4, "<AcousticProperties/>"},
  }};
  for (const auto &unboundPair : cases) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &minimum = std::get<0>(unboundPair);
    const auto &children = std::get<1>(unboundPair);
    CAPTURE(children);
    for (int offered = 1; offered <= 4; ++offered) {
      CAPTURE(offered);
      const auto issues = only(document(offered, children), Category::ProfileExceeded);
      if (offered < minimum) {
        REQUIRE(issues.size() == 1);
        CHECK(issues.front().message.find("Shape:" + std::to_string(minimum)) != std::string::npos);
      } else {
        CHECK(issues.empty());
      }
    }
  }
  for (int level = 1; level <= 4; ++level) {
    const sdk::HostCapabilities host{
        {{"Core", 1}, {"Rendering", 1}, {"Texturing", 1}, {"Grouping", 1}, {"Lighting", 3}, {"Shape", level}},
        {}};
    const auto missing = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(missing);
    const auto lighting = std::ranges::find_if(*missing, [](const auto &entry) {
      return entry.claim.name == "Shape" && entry.prerequisite.name == "Lighting";
    });
    if (level == 1) {
      CHECK(lighting == missing->end());
    } else {
      REQUIRE(lighting != missing->end());
      CHECK(lighting->prerequisite.level == 4);
      CHECK_FALSE(lighting->prerequisiteDefined);
    }
  }
}

TEST_CASE("X3D 4.0 Lighting admission follows Table 17.6 node levels and prerequisites") {
  constexpr x3d::core::X3DVersion edition{4, 0};
  const auto document = [](int level, std::string_view version, std::string_view nodes) {
    return sdk::parseDocument("<X3D version='" + std::string(version) + "' profile='Core'>"
        "<head><component name='Lighting' level='" + std::to_string(level) +
        "'/></head><Scene>" + std::string(nodes) + "</Scene></X3D>");
  };
  for (int level = 1; level <= 3; ++level) {
    CAPTURE(level);
    CHECK(only(document(level, "4.0", "<DirectionalLight global='false'/>"),
               Category::ProfileExceeded).empty());
    const auto positional = only(document(level, "4.0",
        "<PointLight radius='4' attenuation='1 2 3'/>"
        "<SpotLight radius='4' beamWidth='0.4' attenuation='1 2 3'/>"),
        Category::ProfileExceeded);
    if (level == 1) {
      REQUIRE(positional.size() == 1);
      CHECK(positional.front().message.find("component Lighting:2") != std::string::npos);
    } else {
      CHECK(positional.empty());
    }

    sdk::HostCapabilities capabilities{{{"Lighting", level}}, {}};
    const int shapeLevel = level == 3 ? 2 : 1;
    const auto missing = sdk::hostPrerequisiteShortfalls(capabilities, edition);
    REQUIRE(missing);
    REQUIRE(missing->size() == 2);
    CHECK((*missing)[0].prerequisite.name == "Core");
    CHECK((*missing)[0].prerequisite.level == 1);
    CHECK((*missing)[1].prerequisite.name == "Shape");
    CHECK((*missing)[1].prerequisite.level == shapeLevel);
    capabilities.components.insert(capabilities.components.end(), {{"Core", 1}, {"Shape", shapeLevel}});
    const auto complete = sdk::hostPrerequisiteShortfalls(capabilities, edition);
    REQUIRE(complete);
    CHECK(std::ranges::none_of(*complete, [](const auto &shortfall) {
      return shortfall.claim.name == "Lighting";
    }));

    sdk::SessionOptions options;
    options.hostCapabilities = capabilities;
    CHECK(sdk::RuntimeSession::create(document(level, "4.0", ""), options));
    if (level < 3) {
      const auto required = "Lighting:" + std::to_string(level + 1);
      CHECK_THROWS_WITH_AS(sdk::RuntimeSession::create(document(level + 1, "4.0", ""), options),
                           doctest::Contains(required.c_str()), std::invalid_argument);
    }
  }

  const auto tooNew = only(document(3, "4.0", "<EnvironmentLight/>"), Category::Version);
  REQUIRE(tooNew.size() == 1);
  CHECK(tooNew.front().message == "EnvironmentLight needs X3D 4.1 but the document declares 4.0");
  CHECK(only(document(3, "4.1", "<EnvironmentLight/>"), Category::Version).empty());
  CHECK(only(document(3, "4.1", "<EnvironmentLight/>"), Category::ProfileExceeded).empty());
}

TEST_CASE("host prerequisite audit compares levels and reports undefined published requirements") {
  const sdk::HostCapabilities incomplete{{{"Sound", 3}, {"Core", 2}}, {}};
  const auto missing = sdk::hostPrerequisiteShortfalls(incomplete, {4, 0});
  REQUIRE(missing);
  REQUIRE(missing->size() == 1);
  CHECK(missing->front().claim.name == "Sound");
  CHECK(missing->front().prerequisite.name == "Time");
  CHECK(missing->front().prerequisite.level == 1);
  CHECK(missing->front().prerequisiteDefined);

  auto complete = incomplete;
  complete.components.push_back({"Time", 2});
  const auto covered = sdk::hostPrerequisiteShortfalls(complete, {4, 0});
  REQUIRE(covered);
  CHECK(covered->empty());
  CHECK_FALSE(sdk::hostPrerequisiteShortfalls(complete, {4, 1}));

  sdk::HostCapabilities full{{}, {sdk::Profile::Full}};
  for (const int suppliedLighting : {3, 4}) {
    full.components = {{"Lighting", suppliedLighting}};
    const auto published = sdk::hostPrerequisiteShortfalls(full, {4, 0});
    REQUIRE(published);
    REQUIRE(published->size() == 1);
    CHECK(published->front().claim.name == "Shape");
    CHECK(published->front().claim.level == 4);
    CHECK(published->front().prerequisite.name == "Lighting");
    CHECK(published->front().prerequisite.level == 4);
    CHECK_FALSE(published->front().prerequisiteDefined);
  }
}

TEST_CASE("host prerequisite audit includes profile claims without extending authored profiles") {
  for (const auto profile : {sdk::Profile::CADInterchange, sdk::Profile::MedicalInterchange}) {
    sdk::HostCapabilities host{{}, {profile}};
    const auto uncovered = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(uncovered);
    REQUIRE(uncovered->size() == 2);
    CHECK((*uncovered)[0].claim.name == "Navigation");
    CHECK((*uncovered)[0].prerequisite.name == "EnvironmentalSensor");
    CHECK((*uncovered)[0].prerequisite.level == 2);
    CHECK((*uncovered)[0].prerequisiteDefined);

    host.components = {{"EnvironmentalSensor", 2}, {"Time", 1}};
    const auto covered = sdk::hostPrerequisiteShortfalls(host, {4, 0});
    REQUIRE(covered);
    REQUIRE(covered->size() == 1);
    CHECK_FALSE(covered->front().prerequisiteDefined);
  }
}

TEST_CASE("Host admission requires every inherited X3D 4.0 profile component level") {
  constexpr x3d::core::X3DVersion edition{4, 0};
  for (const auto profile : {sdk::Profile::Core, sdk::Profile::Interchange,
                             sdk::Profile::CADInterchange, sdk::Profile::Interactive,
                             sdk::Profile::Immersive, sdk::Profile::MedicalInterchange,
                             sdk::Profile::MPEG4Interactive, sdk::Profile::Full}) {
    CAPTURE(x3d::runtime::toString(profile));
    const auto requirements = x3d::runtime::profileComponents(profile, edition);
    REQUIRE_FALSE(requirements.empty());
    const x3d::runtime::ModelCapabilities model{profile, edition, {}};
    CHECK(x3d::runtime::hostComponentShortfalls({{}, {profile}}, model).empty());

    for (std::size_t i = 0; i < requirements.size(); ++i) {
      auto supported = requirements;
      auto &below = supported[i];
      CAPTURE(below.name);
      CAPTURE(below.level);
      --below.level;
      const auto absent = x3d::runtime::hostComponentShortfalls({supported, {}}, model);
      CHECK(std::ranges::any_of(absent, [&](const auto &shortfall) {
        return shortfall.component == below.name && shortfall.level == requirements[i].level;
      }));
    }
  }
}

TEST_CASE("Full profile uses the published levels for the source edition") {
  const auto makeRoot = [](const std::string &version, const std::string &childVersion) {
    const auto loader = [&](const auto &, const auto &) {
      auto child = sdk::parseDocument(
          "<X3D version='" + childVersion + "' profile='Full'><Scene/></X3D>");
      return std::make_shared<x3d::runtime::Scene>(std::move(child.scene));
    };
    return sdk::parseDocument(
        "<X3D version='" + version + "' profile='Full'><Scene>"
        "<Inline url='&quot;child.x3d&quot;'/></Scene></X3D>",
        sdk::Encoding::XML, "", {}, loader);
  };
  CHECK(only(makeRoot("4.0", "4.0"), Category::ProfileExceeded).empty());
  CHECK(only(makeRoot("4.1", "4.0"), Category::ProfileExceeded).empty());
  CHECK(only(makeRoot("4.1", "4.1"), Category::ProfileExceeded).empty());
  const auto mixed = only(makeRoot("4.0", "4.1"), Category::ProfileExceeded);
  REQUIRE(mixed.size() == 2);
  CHECK(mixed[0].message.starts_with("Inline declarations require component GaussianSplats:1"));
  CHECK(mixed[1].message.starts_with("Inline declarations require component Text:2"));

  const auto oldDoc = parse(R"(<X3D version="4.0" profile="Full"><Scene><FontLibrary/></Scene></X3D>)");
  CHECK(only(oldDoc, Category::ProfileExceeded).size() == 1);
  const auto newDoc = parse(R"(<X3D version="4.1" profile="Full"><Scene><FontLibrary/></Scene></X3D>)");
  CHECK(only(newDoc, Category::ProfileExceeded).empty());
}

TEST_CASE("MPEG4Interactive uses Annex D component levels and named node exceptions") {
  const auto grid = parse(R"(<X3D version="4.0" profile="MPEG4Interactive"><Scene>)"
                          R"(<Shape><ElevationGrid/></Shape></Scene></X3D>)");
  CHECK((grid.profile == sdk::Profile::MPEG4Interactive));
  CHECK(grid.profileName() == "MPEG4Interactive");
  CHECK(only(grid, Category::ProfileToken).empty());
  CHECK(only(grid, Category::ProfileExceeded).empty());
  const sdk::Profile candidates[] = {sdk::Profile::MPEG4Interactive};
  CHECK((sdk::fittingProfile(grid.scene, candidates) == sdk::Profile::MPEG4Interactive));

  const auto sound = parse(R"(<X3D version="4.0" profile="MPEG4Interactive"><Scene>)"
                           R"(<Sound/></Scene></X3D>)");
  const auto diags = only(sound, Category::ProfileExceeded);
  REQUIRE(diags.size() == 1);
  CHECK(diags[0].message == "component Sound:1 exceeds declared profile MPEG4Interactive (nodes: Sound)");

  const auto classic = sdk::parseDocument(
      "#X3D V4.0 utf8\nPROFILE MPEG4Interactive\n", sdk::Encoding::ClassicVRML);
  const auto json = sdk::parseDocument(
      R"({"X3D":{"@version":"4.0","@profile":"MPEG4Interactive","Scene":{}}})",
      sdk::Encoding::JSON);
  CHECK((classic.profile == sdk::Profile::MPEG4Interactive));
  CHECK((json.profile == sdk::Profile::MPEG4Interactive));
}

TEST_CASE("fittingProfile picks the first candidate that covers the scene") {
  const auto doc = parse(R"(<X3D version="4.0"><Scene><TouchSensor/></Scene></X3D>)");
  const sdk::Profile general[] = {sdk::Profile::Interchange, sdk::Profile::Interactive};
  CHECK((sdk::fittingProfile(doc.scene, general) == sdk::Profile::Interactive));
  const sdk::Profile narrow[] = {sdk::Profile::Core, sdk::Profile::Interchange};
  CHECK_FALSE(sdk::fittingProfile(doc.scene, narrow));
  const auto shortfalls = sdk::profileShortfalls(doc.scene, sdk::Profile::Interchange);
  REQUIRE(shortfalls.size() == 1);
  CHECK(shortfalls[0].component == "PointingDeviceSensor");
  CHECK(shortfalls[0].level == 1);
  CHECK(shortfalls[0].nodeTypes == std::vector<std::string>{"TouchSensor"});
}

TEST_CASE("a node an annex node table names fits its profile above the component level") {
  // C.3 lists StringSensor (KeyDeviceSensor 2) although C.2 gives KeyDeviceSensor 1;
  // E.3 lists MovieTexture (Texturing 4) although E.2 gives Texturing 3.
  CHECK(only(parse(R"(<X3D version="4.0" profile="Interactive"><Scene>)"
                   R"(<StringSensor/></Scene></X3D>)"),
             Category::ProfileExceeded)
            .empty());
  CHECK(only(parse(R"(<X3D version="4.0" profile="Immersive"><Scene><Shape><Appearance>)"
                   R"(<MovieTexture/></Appearance></Shape></Scene></X3D>)"),
             Category::ProfileExceeded)
            .empty());
  // The exception is per node: EnvironmentLight (Lighting 3) is above Immersive.
  const auto light = only(parse(R"(<X3D version="4.1" profile="Immersive"><Scene>)"
                                R"(<EnvironmentLight/></Scene></X3D>)"),
                          Category::ProfileExceeded);
  REQUIRE(light.size() == 1);
  CHECK(light[0].message ==
        "component Lighting:3 exceeds declared profile Immersive (nodes: EnvironmentLight)");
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

TEST_CASE("validate checks Layout alignment and LayoutGroup placement") {
  const auto valid = parse(R"(<X3D version='4.0'><Scene><LayerSet><LayoutLayer>)"
                           R"(<LayoutGroup><Layout align='"CENTER"'/><LayoutGroup>)"
                           R"(<Layout align='"RIGHT" "TOP"'/></LayoutGroup></LayoutGroup>)"
                           R"(</LayoutLayer></LayerSet></Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());
  CHECK(only(valid, Category::Syntax).empty());

  const auto invalid = parse(R"(<X3D version='4.0'><Scene>)"
                             R"(<LayoutGroup><Layout align='"LEFT"'/></LayoutGroup>)"
                             R"(<Group><LayoutGroup/></Group></Scene></X3D>)");
  const auto values = only(invalid, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(values[0].message == "Layout.align requires CENTER when a single value is supplied");
  const auto syntax = only(invalid, Category::Syntax);
  REQUIRE(syntax.size() == 2);
  for (const auto &issue : syntax)
    CHECK(issue.message == "LayoutGroup must be a child of LayoutLayer or LayoutGroup");
}

TEST_CASE("validate checks Layout field limits and reference types across encodings") {
  for (const auto &doc : {
           parse(R"(<X3D version='4.0' profile='Full'><Scene><LayerSet><LayoutLayer>)"
                 R"(<LayoutGroup><Layout align='"TOP" "LEFT"' offset='' size='0 -2' sizeUnits='"PIXEL" "WORLD" "FRACTION"'/></LayoutGroup>)"
                 R"(<LayoutGroup><Group containerField='layout'/><Group containerField='viewport'/></LayoutGroup>)"
                 R"(<LayoutGroup><Layout scaleMode='"NONE UNKNOWN" "PIXEL"' offsetUnits='"UNKNOWN" "PIXEL"'/></LayoutGroup>)"
                 R"(</LayoutLayer></LayerSet></Scene></X3D>)"),
           sdk::parseDocument(
               "#X3D V4.0 utf8\nPROFILE Full\n"
               R"(LayerSet { layers [ LayoutLayer { children [
                 LayoutGroup { layout Layout { align ["TOP" "LEFT"] offset [] size [0 -2] sizeUnits ["PIXEL" "WORLD" "FRACTION"] } }
                 LayoutGroup { layout Group {} viewport Group {} }
                 LayoutGroup { layout Layout { scaleMode ["NONE UNKNOWN" "PIXEL"] offsetUnits ["UNKNOWN" "PIXEL"] } }
               ] } ] })", sdk::Encoding::ClassicVRML),
           sdk::parseDocument(
               R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[)"
               R"({"LayerSet":{"-layers":[{"LayoutLayer":{"-children":[)"
               R"({"LayoutGroup":{"-layout":{"Layout":{"@align":["TOP","LEFT"],"@offset":[],"@size":[0,-2],"@sizeUnits":["PIXEL","WORLD","FRACTION"]}}}},)"
               R"({"LayoutGroup":{"-layout":{"Group":{}},"-viewport":{"Group":{}}}},)"
               R"({"LayoutGroup":{"-layout":{"Layout":{"@scaleMode":["NONE UNKNOWN","PIXEL"],"@offsetUnits":["UNKNOWN","PIXEL"]}}}})"
               R"(]}}]}}]}}})", sdk::Encoding::JSON),
       }) {
    const auto value = only(doc, Category::Value);
    for (const char *field : {"Layout.align", "Layout.offset requires", "Layout.sizeUnits",
                             "Layout.scaleMode", "Layout.offsetUnits",
                             "LayoutGroup.layout", "LayoutGroup.viewport"}) {
      CAPTURE(field);
      CHECK(std::ranges::any_of(value, [&](const auto &issue) {
        return issue.message.starts_with(field);
      }));
    }
    for (std::string_view field : {"Layout.scaleMode=", "Layout.offsetUnits="}) {
      CAPTURE(field);
      CHECK(std::ranges::any_of(value, [&](const auto &issue) {
        return issue.message.starts_with(field) &&
               issue.message.ends_with("contains a value outside the declared vocabulary");
      }));
    }
    const auto range = only(doc, Category::Range);
    REQUIRE(range.size() == 1);
    CHECK(range.front().message == "Layout.size requires positive finite values");
  }

  const auto valid = parse(R"(<X3D version='4.0' profile='Full'><Scene><LayerSet><LayoutLayer>)"
                           R"(<LayoutGroup><Layout align='"LEFT" "BOTTOM"' offset='-2' size='0.5')"
                           R"( offsetUnits='"WORLD"' sizeUnits='"FRACTION"' scaleMode='"STRETCH" "PIXEL"'/></LayoutGroup>)"
                           R"(<LayoutGroup><Layout align='"CENTER"'/></LayoutGroup>)"
                           R"(</LayoutLayer></LayerSet></Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());
  CHECK(only(valid, Category::Range).empty());
}

TEST_CASE("validate reports authored Text and FontStyle ranges in every encoding") {
  for (const auto &doc : {
           parse(R"(<X3D version='4.0' profile='Full'><Scene>
             <Shape><Text length='2 -1' maxExtent='-1'><FontStyle size='0' spacing='-1'/></Text></Shape>
             <Shape><Text length='0' maxExtent='0'><FontStyle size='-1' spacing='0'/></Text></Shape>
             </Scene></X3D>)"),
           sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
             R"(Shape { geometry Text { length [2 -1] maxExtent -1 fontStyle FontStyle { size 0 spacing -1 } } }
                Shape { geometry Text { length [0] maxExtent 0 fontStyle FontStyle { size -1 spacing 0 } } })",
             sdk::Encoding::ClassicVRML),
           sdk::parseDocument(R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[
             {"Shape":{"-geometry":{"Text":{"@length":[2,-1],"@maxExtent":-1,"-fontStyle":{"FontStyle":{"@size":0,"@spacing":-1}}}}}},
             {"Shape":{"-geometry":{"Text":{"@length":[0],"@maxExtent":0,"-fontStyle":{"FontStyle":{"@size":-1,"@spacing":0}}}}}}
             ]}}})", sdk::Encoding::JSON),
       }) {
    const auto ranges = only(doc, Category::Range);
    REQUIRE(ranges.size() == 5);
    CHECK(std::ranges::count_if(ranges, [](const auto &issue) {
      return issue.message.starts_with("FontStyle.size");
    }) == 2);
    for (const std::string_view field : {"FontStyle.spacing", "Text.maxExtent", "Text.length"}) {
      CAPTURE(field);
      CHECK(std::ranges::any_of(ranges, [&](const auto &issue) {
        return issue.message.starts_with(field);
      }));
    }
  }
}

TEST_CASE("Text font style interfaces expose their fields and accept only font nodes") {
  namespace nodes = x3d::nodes;
  namespace core = x3d::core;
  const auto valid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text DEF='World'><FontStyle DEF='Font'><MetadataString DEF='Info'
      name='purpose'/></FontStyle></Text></Shape>
    <Shape><Text DEF='Screen'><ScreenFontStyle DEF='Face'/></Text></Shape>
    <Shape><Text DEF='Default'/></Shape>
    </Scene></X3D>)");
  const auto font = std::dynamic_pointer_cast<nodes::FontStyle>(valid.scene.resolve("Font"));
  REQUIRE(font);
  const nodes::X3DFontStyleNode &interface = *font;
  REQUIRE(interface.getMetadata());
  CHECK(interface.getMetadata() == valid.scene.resolve("Info"));
  CHECK(font->getFamily() == core::MFString{"SERIF"});
  CHECK(font->getHorizontal());
  CHECK(font->getJustify() == std::vector{core::JustifyChoices::BEGIN});
  CHECK(font->getLanguage().empty());
  CHECK(font->getLeftToRight());
  CHECK(font->getSize() == 1.0f);
  CHECK(font->getSpacing() == 1.0f);
  CHECK(font->getStyle() == core::FontStyleChoices::PLAIN);
  CHECK(font->getTopToBottom());
  for (const std::string_view name :
       {"metadata", "family", "horizontal", "justify", "language", "leftToRight",
        "size", "spacing", "style", "topToBottom"}) {
    CAPTURE(name);
    const auto field = std::ranges::find(font->fields(), name, &core::FieldInfo::x3dName);
    REQUIRE(field != font->fields().end());
    CHECK(field->access == core::AccessType::InputOutput);
  }
  CHECK(nodes::Text::acceptableFontStyleNodeTypes() == std::vector<std::string>{"X3DFontStyleNode"});
  const auto world = std::dynamic_pointer_cast<nodes::Text>(valid.scene.resolve("World"));
  const auto screen = std::dynamic_pointer_cast<nodes::Text>(valid.scene.resolve("Screen"));
  const auto implicit = std::dynamic_pointer_cast<nodes::Text>(valid.scene.resolve("Default"));
  REQUIRE(world);
  REQUIRE(screen);
  REQUIRE(implicit);
  CHECK(world->getFontStyle() == font);
  CHECK(std::dynamic_pointer_cast<nodes::ScreenFontStyle>(screen->getFontStyle()));
  CHECK_FALSE(implicit->getFontStyle());
  CHECK(only(valid, Category::Value).empty());

  const auto invalid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text><Group containerField='fontStyle'/></Text></Shape>
    </Scene></X3D>)");
  const auto value = only(invalid, Category::Value);
  REQUIRE(value.size() == 1);
  CHECK(value.front().message == "Text.fontStyle requires X3DFontStyleNode, got Group");
}

TEST_CASE("validate diagnoses invalid custom PeriodicWave coefficient lengths") {
  const auto scene = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <OscillatorSource><PeriodicWave type='CUSTOM' optionsReal='0 1' optionsImag='0 0 1'/></OscillatorSource>
    <OscillatorSource><PeriodicWave type='CUSTOM' optionsReal='1'/></OscillatorSource>
    <OscillatorSource><PeriodicWave type='CUSTOM' optionsImag='0 1'/></OscillatorSource>
    <OscillatorSource><PeriodicWave type='CUSTOM'/></OscillatorSource>
    <OscillatorSource><PeriodicWave type='SINE' optionsReal='1'/></OscillatorSource>
    </Scene></X3D>)");
  const auto ranges = only(scene, Category::Range);
  REQUIRE(ranges.size() == 2);
  for (const auto &issue : ranges)
    CHECK(issue.message == "PeriodicWave CUSTOM requires equally sized supplied coefficient arrays of at least two entries");
}

TEST_CASE("validate requires a zero tail on X3D 4.0 Gain and Analyser") {
  const auto scene = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <AudioDestination><Gain tailTime='1'/><Analyser tailTime='2'/></AudioDestination>
    <AudioDestination><Gain tailTime='0'/><Analyser/><Convolver tailTime='1'/></AudioDestination>
    </Scene></X3D>)");
  const auto ranges = only(scene, Category::Range);
  REQUIRE(ranges.size() == 2);
  for (const std::string_view message : {"Gain.tailTime must be zero", "Analyser.tailTime must be zero"})
    CHECK(std::ranges::any_of(ranges, [message](const auto &issue) { return issue.message == message; }));
}

TEST_CASE("validate checks X3D 4.0 font language tag syntax") {
  const auto valid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text><FontStyle language='en-US'/></Text></Shape>
    <Shape><Text><FontStyle language=''/></Text></Shape>
    <Shape><Text><FontStyle language='x-private'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='zh-Hant'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='es-419'/></Text></Shape>
    </Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());
  const auto invalid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text><FontStyle language='en_US'/></Text></Shape>
    <Shape><Text><FontStyle language='419'/></Text></Shape>
    <Shape><Text><FontStyle language='a-123456789'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='en--GB'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='en-'/></Text></Shape>
    <Shape><Text><ScreenFontStyle language='é'/></Text></Shape>
    </Scene></X3D>)");
  const auto value = only(invalid, Category::Value);
  REQUIRE(value.size() == 6);
  CHECK(std::ranges::count_if(value, [](const auto &issue) {
    return issue.message == "FontStyle.language requires an RFC 3066 language tag";
  }) == 3);
  CHECK(std::ranges::count_if(value, [](const auto &issue) {
    return issue.message == "ScreenFontStyle.language requires an RFC 3066 language tag";
  }) == 3);
}

TEST_CASE("validate checks ScreenFontStyle point size, spacing and justification") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Text><ScreenFontStyle pointSize='0' spacing='-1'
      justify='"BEGIN" "FIRST" "END"'/></Text></Shape>
    <Shape><Text><ScreenFontStyle pointSize='12' spacing='0'
      justify='"" "END"'/></Text></Shape>
    </Scene></X3D>)");
  const auto range = only(doc, Category::Range);
  REQUIRE(range.size() == 2);
  CHECK(std::ranges::any_of(range, [](const auto &issue) {
    return issue.message.starts_with("ScreenFontStyle.pointSize");
  }));
  CHECK(std::ranges::any_of(range, [](const auto &issue) {
    return issue.message.starts_with("ScreenFontStyle.spacing");
  }));
  const auto value = only(doc, Category::Value);
  REQUIRE(value.size() == 1);
  CHECK(value.front().message == "ScreenFontStyle.justify accepts at most two values");
}

TEST_CASE("validate checks authored array lengths on dampers") {
  const auto doc = parse(R"(<X3D version='4.0'><Scene>)"
                         R"(<CoordinateDamper initialValue='0 0 0 1 1 1' initialDestination='0 0 0'/>)"
                         R"(<TexCoordDamper2D initialValue='0 0' initialDestination='0 0 1 1'/>)"
                         R"(<CoordinateDamper initialValue='' initialDestination='0 0 0 1 1 1'/>)"
                         R"(<TexCoordDamper2D initialValue='0 0 1 1' initialDestination='2 2 3 3'/>)"
                         R"(</Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 2);
  CHECK(issues[0].message.starts_with("CoordinateDamper initialValue"));
  CHECK(issues[1].message.starts_with("TexCoordDamper2D initialValue"));
}

TEST_CASE("validate checks composed cube map pixel face dimensions") {
  const auto valid = parse(R"(<X3D version='4.0'><Scene><Shape><Appearance><ComposedCubeMapTexture>)"
                           R"(<PixelTexture containerField='frontTexture' image='2 2 1 0 1 2 3'/>)"
                           R"(<PixelTexture containerField='backTexture' image='2 2 1 0 0 0 0'/>)"
                           R"(<PixelTexture containerField='leftTexture'/>)"
                           R"(<ImageTexture containerField='rightTexture'/>)"
                           R"(</ComposedCubeMapTexture></Appearance></Shape></Scene></X3D>)");
  CHECK(only(valid, Category::Range).empty());

  const auto invalid = parse(R"(<X3D version='4.0'><Scene><Shape><Appearance><ComposedCubeMapTexture>)"
                             R"(<PixelTexture containerField='frontTexture' image='2 2 1 0 0 0 0'/>)"
                             R"(<PixelTexture containerField='backTexture' image='1 1 1 0'/>)"
                             R"(<PixelTexture containerField='leftTexture' image='1 2 1 0 0'/>)"
                             R"(<PixelTexture containerField='rightTexture' image='3 3 1 0 0 0 0 0 0 0 0 0'/>)"
                             R"(</ComposedCubeMapTexture></Appearance></Shape></Scene></X3D>)");
  const auto issues = only(invalid, Category::Range);
  REQUIRE(issues.size() == 3);
  CHECK(issues[0].message.ends_with("must have identical dimensions"));
  CHECK(issues[1].message.ends_with("must be square and power-of-two"));
  CHECK(issues[2].message.ends_with("must be square and power-of-two"));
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
  CHECK(issues[0].message == "Background.skyColor requires one more value than skyAngle");
  CHECK(issues[1].message == "TextureBackground.groundColor requires one more value than groundAngle");
}

TEST_CASE("validate diagnoses out-of-range acoustic coefficients") {
  const auto valid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Appearance><AcousticProperties enabled='false' absorption='0'
      diffuse='1' refraction='0' specular='1'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  CHECK(sdk::validate(valid).valid());

  const auto invalid = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><Appearance><AcousticProperties absorption='-0.25'
      diffuse='1.25' refraction='-0.5' specular='1.5'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  const auto issues = only(invalid, Category::Range);
  REQUIRE(issues.size() == 4);
  for (const std::string field : {"absorption", "diffuse", "refraction", "specular"}) {
    CAPTURE(field);
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
      return issue.message.starts_with("AcousticProperties." + field + ":");
    }));
  }
}

TEST_CASE("Appearance accepts its specified material classes and optional properties") {
  namespace nodes = x3d::nodes;
  using nodes::InterfaceId;
  CHECK(nodes::Appearance::acceptableBackMaterialNodeTypes() ==
        std::vector<std::string>{"X3DOneSidedMaterialNode"});
  CHECK(nodes::Appearance::acceptableMaterialNodeTypes() ==
        std::vector<std::string>{"X3DMaterialNode"});
  for (const std::string type : {"Material", "PhysicalMaterial", "UnlitMaterial"}) {
    CAPTURE(type);
    CHECK(nodes::X3DInterfaceRegistry::nodeImplements(type, InterfaceId::X3DOneSidedMaterialNode));
    CHECK(nodes::X3DInterfaceRegistry::nodeImplements(type, InterfaceId::X3DMaterialNode));
    const auto doc = parse(("<X3D profile='Full' version='4.0'><Scene><Shape>"
        "<Appearance DEF='A'><" + type + " DEF='Front'/><" + type +
        " DEF='Back' containerField='backMaterial'/></Appearance><Box/>"
        "</Shape></Scene></X3D>").c_str());
    const auto appearance = std::dynamic_pointer_cast<nodes::Appearance>(doc.scene.resolve("A"));
    REQUIRE(appearance);
    CHECK(appearance->getMaterial() == doc.scene.resolve("Front"));
    CHECK(appearance->getBackMaterial() == doc.scene.resolve("Back"));
    CHECK(sdk::validate(doc).valid());
  }
  CHECK(nodes::X3DInterfaceRegistry::nodeImplements("TwoSidedMaterial", InterfaceId::X3DMaterialNode));
  CHECK_FALSE(nodes::X3DInterfaceRegistry::nodeImplements(
      "TwoSidedMaterial", InterfaceId::X3DOneSidedMaterialNode));
  const auto otherFields = parse(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><TwoSidedMaterial/><AcousticProperties/><FillProperties/>
      <LineProperties/><PointProperties/><PixelTexture/><TextureTransform/>
    </Appearance><Box/></Shape>
    <Shape><Appearance><TextureTransform3D/></Appearance><Box/></Shape>
    <Shape><Appearance><TextureTransformMatrix3D/></Appearance><Box/></Shape>
    <Shape><Appearance><MultiTextureTransform><TextureTransform/>
      <TextureTransform3D/></MultiTextureTransform></Appearance><Box/></Shape>
    <Shape><Appearance/></Shape>
  </Scene></X3D>)");
  CHECK(only(otherFields, Category::Value).empty());
}

TEST_CASE("validate diagnoses invalid Appearance child types across encodings") {
  for (const auto &doc : {
      parse(R"(<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>
        <Group containerField='shaders'/><PixelTexture containerField='fillProperties'/>
        <Box containerField='texture'/><Material/>
        <TwoSidedMaterial containerField='backMaterial'/>
      </Appearance><Box/></Shape></Scene></X3D>)"),
      sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
        "Shape { appearance Appearance { shaders [ Group {} ] fillProperties PixelTexture {} "
        "texture Box {} material Material {} backMaterial TwoSidedMaterial {} } geometry Box {} }",
        sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"Shape":{"-appearance":{"Appearance":{"-shaders":[{"Group":{}}],
          "-fillProperties":{"PixelTexture":{}},"-texture":{"Box":{}},
          "-material":{"Material":{}},"-backMaterial":{"TwoSidedMaterial":{}}}},
          "-geometry":{"Box":{}}}}
      ]}}})", sdk::Encoding::JSON),
  }) {
    const auto issues = only(doc, Category::Value);
    REQUIRE(issues.size() == 4);
    for (const std::string_view message : {
        "Appearance.shaders requires X3DShaderNode, got Group",
        "Appearance.fillProperties requires FillProperties, got PixelTexture",
        "Appearance.texture requires X3DTextureNode, got Box",
        "Appearance.backMaterial requires X3DOneSidedMaterialNode, got TwoSidedMaterial"}) {
      CAPTURE(message);
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.severity == Severity::Error && issue.message == message;
      }));
    }
  }
}

TEST_CASE("validate checks projector textures against X3DTexture2DNode across encodings") {
  for (const auto &doc : {
      parse(R"(<X3D profile='Full' version='4.0'><Scene>
        <TextureProjector><MultiTexture containerField='texture'/></TextureProjector>
        <TextureProjectorParallel><ImageTexture3D containerField='texture'/></TextureProjectorParallel>
        <TextureProjector><MovieTexture containerField='texture'/></TextureProjector>
      </Scene></X3D>)"),
      sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
        "TextureProjector { texture MultiTexture {} } "
        "TextureProjectorParallel { texture ImageTexture3D {} } "
        "TextureProjector { texture MovieTexture {} }", sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"TextureProjector":{"-texture":{"MultiTexture":{}}}},
        {"TextureProjectorParallel":{"-texture":{"ImageTexture3D":{}}}},
        {"TextureProjector":{"-texture":{"MovieTexture":{}}}}
      ]}}})", sdk::Encoding::JSON),
  }) {
    const auto issues = only(doc, Category::Value);
    REQUIRE(issues.size() == 2);
    for (const std::string_view message : {
        "TextureProjector.texture requires X3DTexture2DNode, got MultiTexture",
        "TextureProjectorParallel.texture requires X3DTexture2DNode, got ImageTexture3D"}) {
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.severity == Severity::Error && issue.message == message;
      }));
    }
  }
}

TEST_CASE("validate checks front and back material class, textures and mappings") {
  const auto check = [](const std::string &materials, const std::string &issue) {
    const auto text = "<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>" +
                      materials + "</Appearance><Box solid='false'/></Shape></Scene></X3D>";
    const auto values = only(parse(text.c_str()), Category::Value);
    if (issue.empty()) {
      CHECK(values.empty());
    } else {
      REQUIRE(values.size() == 1);
      CHECK(values.front().severity == Severity::Error);
      CHECK(values.front().message == "Appearance.backMaterial " + issue);
    }
  };
  check("<Material containerField='backMaterial'/>", "requires a front material");
  check("<Material/><PhysicalMaterial containerField='backMaterial'/>",
        "requires the same one-sided material class as the front");
  check("<TwoSidedMaterial/><Material containerField='backMaterial'/>",
        "cannot be used with TwoSidedMaterial");

  const std::string front =
      "<UnlitMaterial emissiveTextureMapping='ink'>"
      "<PixelTexture DEF='Ink' containerField='emissiveTexture' image='1 1 3 0xffffff'/>"
      "</UnlitMaterial>";
  check(front + "<UnlitMaterial containerField='backMaterial' emissiveTextureMapping='ink'>"
        "<PixelTexture containerField='emissiveTexture' image='1 1 3 0xffffff'/>"
        "</UnlitMaterial>", "must share the front material's emissiveTexture");
  check(front + "<UnlitMaterial containerField='backMaterial' emissiveTextureMapping='paper'>"
        "<PixelTexture USE='Ink' containerField='emissiveTexture'/>"
        "</UnlitMaterial>", "must share the front material's emissiveTextureMapping");
  check(front + "<UnlitMaterial containerField='backMaterial' emissiveTextureMapping='ink'"
        " emissiveColor='0 1 0'><PixelTexture USE='Ink' containerField='emissiveTexture'/>"
        "</UnlitMaterial>", "");
}

TEST_CASE("validate checks mapping names within each MultiTextureCoordinate") {
  const auto doc = parse(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0 1 0 0 0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate mapping='detail' point='0 0 1 0 0 1'/>
        <TextureCoordinate3D mapping='detail' point='0 0 0 1 0 0 0 1 0'/>
        <TextureCoordinate point='0 0 1 0 0 1'/>
        <TextureCoordinateGenerator/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0 1 0 0 0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate mapping='detail' point='0 0 1 0 0 1'/>
        <TextureCoordinateGenerator/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  const auto values = only(doc, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(values.front().severity == Severity::Error);
  CHECK(values.front().message == "MultiTextureCoordinate.texCoord repeats mapping 'detail'");
}

TEST_CASE("validate checks authored 3D texture volumes") {
  const auto valid = parse(
      R"(<X3D version='4.0'><Scene><Shape><Appearance><PixelTexture3D/></Appearance></Shape>)"
      R"(<Shape><Appearance><PixelTexture3D image='1 1 1 1 0 1'/></Appearance></Shape>)"
      R"(<Shape><Appearance><ComposedTexture3D><PixelTexture/><PixelTexture/>)"
      R"(</ComposedTexture3D></Appearance></Shape></Scene></X3D>)");
  CHECK(only(valid, Category::Value).empty());
  CHECK(only(valid, Category::Range).empty());

  const auto invalid = parse(
      R"(<X3D version='4.0'><Scene><Shape><Appearance><PixelTexture3D image='0 0 0'/></Appearance></Shape>)"
      R"(<Shape><Appearance><PixelTexture3D image='5 1 1 1 0'/></Appearance></Shape>)"
      R"(<Shape><Appearance><PixelTexture3D image='1 3 1 1 0 0 0'/></Appearance></Shape>)"
      R"(<Shape><Appearance><PixelTexture3D image='1 1073741824 1073741824 1073741824 0'/></Appearance></Shape>)"
      R"(<Shape><Appearance><ComposedTexture3D><PixelTexture/><PixelTexture/><PixelTexture/>)"
      R"(</ComposedTexture3D></Appearance></Shape></Scene></X3D>)");
  const auto values = only(invalid, Category::Value);
  REQUIRE(values.size() == 3);
  CHECK(values[0].message.ends_with("a power-of-two number of slices"));
  CHECK(values[1].message.ends_with("fewer pixels than its dimensions require"));
  CHECK(values[2].message.ends_with("a component count and three dimensions"));
  const auto ranges = only(invalid, Category::Range);
  REQUIRE(ranges.size() == 2);
  CHECK(ranges[0].message.ends_with("requires positive power-of-two dimensions"));
  CHECK(ranges[1].message.ends_with("component count must be between 0 and 4"));
}

TEST_CASE("X3D 4.0 profiles require Texturing3D level 2 for ImageTexture3D") {
  const std::string body = "<Scene><Shape><Appearance>"
      "<ImageTexture3D url='\"volume.nrrd\"'/>"
      "</Appearance><Box/></Shape></Scene></X3D>";
  const auto document = [&](const char *level) {
    const std::string xml = std::string{"<X3D profile='Interchange' version='4.0'><head>"
        "<component name='Texturing3D' level='"} + level + "'/></head>" + body;
    return parse(xml.c_str());
  };
  const auto tooLow = only(document("1"), Category::ProfileExceeded);
  REQUIRE(tooLow.size() == 1);
  CHECK(tooLow.front().message ==
        "component Texturing3D:2 exceeds declared profile Interchange (nodes: ImageTexture3D)");
  CHECK(sdk::validate(document("2")).valid());
}

TEST_CASE("PixelTexture3D packed RGBA words survive X3D readers and writers") {
  const sdk::X3DDocument inputs[] = {
      parse(R"(<X3D version='4.0' profile='Full'><Scene><Shape><Appearance>
        <PixelTexture3D DEF='Voxels' image='4 1 1 4 0x80000000 0xff102080 0xFFFFFFFF -1'/>
      </Appearance></Shape></Scene></X3D>)"),
      sdk::parseDocument(R"(#X3D V4.0 utf8
PROFILE Full
Shape { appearance Appearance { texture DEF Voxels PixelTexture3D {
  image [4 1 1 4 0x80000000 0xff102080 0xFFFFFFFF -1]
} } }
)", sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@version":"4.0","@profile":"Full","Scene":{"-children":[
        {"Shape":{"-appearance":{"Appearance":{"-texture":{"PixelTexture3D":{
          "@DEF":"Voxels","@image":[4,1,1,4,2147483648,4279246976,4294967295,-1]}}}}}}
      ]}}})", sdk::Encoding::JSON),
  };

  const x3d::core::MFInt32 expected{4, 1, 1, 4, -2147483647 - 1, -15720320, -1, -1};
  const auto checkImage = [&](const sdk::X3DDocument &doc) {
    const auto texture = std::dynamic_pointer_cast<x3d::nodes::PixelTexture3D>(doc.scene.resolve("Voxels"));
    REQUIRE(texture);
    CHECK(texture->getImage() == expected);
    CHECK(only(doc, Category::Value).empty());
    CHECK(only(doc, Category::Range).empty());
  };

  for (const auto &doc : inputs) {
    checkImage(doc);
    for (const auto &encoded : {sdk::XmlWriter().writeDocument(doc),
                                sdk::VrmlWriter().writeDocument(doc),
                                sdk::JsonWriter().writeDocument(doc)})
      checkImage(sdk::parseDocument(encoded));
  }
}

TEST_CASE("validate diagnoses malformed or overflowing PixelTexture3D words") {
  for (const std::string image : {"4 0x80000000 1 1 0", "4 1 1 1 0x100000000",
                                  "4 1 1 1 4294967296", "4 1 1 1 -2147483649",
                                  "4 1 1 1 0xffZ"}) {
    CAPTURE(image);
    const std::string xml = "<X3D version='4.0' profile='Full'><Scene><Shape><Appearance>"
        "<PixelTexture3D image='" + image + "'/></Appearance></Shape></Scene></X3D>";
    const auto diagnostics = only(parse(xml.c_str()), Category::Value);
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().message.starts_with("PixelTexture3D.image="));
  }
}

TEST_CASE("validate allows at most two FontStyle justification axes") {
  const auto doc = parse(
      R"(<X3D version='4.0'><Scene><Shape><Text><FontStyle justify='"BEGIN" "FIRST"'/></Text></Shape>)"
      R"(<Shape><Text><FontStyle justify='"BEGIN" "FIRST" "END"'/></Text></Shape></Scene></X3D>)");
  const auto values = only(doc, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(values.front().message == "FontStyle.justify accepts at most two values");
}

TEST_CASE("validate checks X3D 4.0 HAnim joints in node fields after PROTO expansion") {
  const auto doc = parse(R"(<X3D profile="Full" version="4.0"><Scene>
    <ProtoDeclare name="Part"><ProtoBody><HAnimJoint name="humanoid_root"/></ProtoBody></ProtoDeclare>
    <HAnimHumanoid>
      <ProtoInstance name="Part" DEF="Root" containerField="skeleton"/>
      <ProtoInstance USE="Root" containerField="joints"/>
      <ProtoInstance name="Part" DEF="Misplaced" containerField="skin"/>
    </HAnimHumanoid>
    <TransformSensor><ProtoInstance USE="Root" containerField="targetObject"/></TransformSensor>
    <LinePickSensor><ProtoInstance USE="Root" containerField="pickTarget"/></LinePickSensor>
    <GeoMetadata><ProtoInstance USE="Root" containerField="data"/></GeoMetadata>
    <GeoLOD><HAnimJoint name="humanoid_root" containerField="rootNode"/></GeoLOD>
  </Scene></X3D>)");
  REQUIRE(doc.scene.resolve("Root"));
  REQUIRE(doc.scene.resolve("Misplaced"));
  CHECK(doc.scene.resolve("Misplaced")->nodeTypeName() == "HAnimJoint");
  const auto syntax = only(doc, Category::Syntax);
  REQUIRE(syntax.size() == 2);
  for (const auto &issue : syntax)
    CHECK(issue.message == "HAnimJoint must be a child of HAnimJoint or in HAnimHumanoid.skeleton");
}

TEST_CASE("validate checks X3D 4.0 HAnim joint placement and hint lengths") {
  const auto valid = parse(
      R"(<X3D version='4.0'><Scene><HAnimHumanoid><HAnimJoint DEF='Root' containerField='skeleton')"
      R"( llimit='' ulimit='0 0 0' stiffness='0 0 0'><HAnimJoint/><HAnimSegment/></HAnimJoint>)"
      R"(<HAnimJoint USE='Root' containerField='joints'/></HAnimHumanoid></Scene></X3D>)");
  CHECK(only(valid, Category::Syntax).empty());
  CHECK(only(valid, Category::Value).empty());

  const auto invalid = parse(
      R"(<X3D version='4.0'><Scene><HAnimJoint llimit='0' ulimit='0 0' stiffness='0 0 0 0'>)"
      R"(<Group/><HAnimSegment><HAnimJoint/></HAnimSegment></HAnimJoint></Scene></X3D>)");
  const auto syntax = only(invalid, Category::Syntax);
  REQUIRE(syntax.size() == 2);
  for (const auto &issue : syntax)
    CHECK(issue.message == "HAnimJoint must be a child of HAnimJoint or in HAnimHumanoid.skeleton");

  const auto values = only(invalid, Category::Value);
  REQUIRE(values.size() == 4);
  for (const auto *field : {"llimit", "ulimit", "stiffness"}) {
    const std::string prefix = std::string("HAnimJoint.") + field;
    CHECK(std::ranges::any_of(values, [&](const auto &issue) { return issue.message.starts_with(prefix); }));
  }
  CHECK(std::ranges::any_of(values, [](const auto &issue) {
    return issue.message == "HAnimJoint.children requires HAnimJoint or HAnimSegment";
  }));
}

TEST_CASE("validate checks the X3D 4.0 HAnim joint weight range") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene><HAnimHumanoid>
    <HAnimJoint containerField='skeleton' skinCoordWeight='0 0.5 1'>
      <HAnimJoint skinCoordWeight='1.25'/>
      <HAnimJoint skinCoordWeight='-0.25'/>
      <HAnimJoint skinCoordWeight=''/>
    </HAnimJoint>
  </HAnimHumanoid></Scene></X3D>)");
  const auto issues = only(doc, Category::Range);
  REQUIRE(issues.size() == 2);
  for (const auto &issue : issues) {
    CHECK(issue.severity == Severity::Error);
    CHECK(issue.message == "HAnimJoint.skinCoordWeight requires values in [0, 1]");
  }
}

TEST_CASE("validate checks the X3D 4.0 HAnimMotion numeric ranges") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <HAnimMotion name='walk' loa='4' frameDuration='0.00001' frameIncrement='-1'/>
    <HAnimMotion name='invalid' loa='5' frameDuration='0' startFrame='-1' endFrame='-1' frameIndex='-1'/>
  </Scene></X3D>)");
  const auto issues = only(doc, Category::Range);
  REQUIRE(issues.size() == 5);
  for (const auto *field : {"loa", "frameDuration", "startFrame", "endFrame", "frameIndex"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
      return issue.message.find(std::string(".") + field) != std::string::npos;
    }));
}

TEST_CASE("validate checks X3D 4.0 HAnimHumanoid reference types and edition") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <HAnimHumanoid name='human' version='2.1'>
      <Group containerField='skeleton'/><Group containerField='joints'/><Group containerField='segments'/>
      <Group containerField='sites'/><Group containerField='viewpoints'/><Group containerField='motions'/>
    </HAnimHumanoid>
    <HAnimHumanoid name='valid' version='2.0'>
      <HAnimJoint name='humanoid_root' containerField='skeleton'/>
      <HAnimSite name='mark_pt' containerField='skeleton'/>
    </HAnimHumanoid>
  </Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 7);
  CHECK(std::ranges::any_of(issues, [](const auto &issue) {
    return issue.message == "X3D 4.0 requires HAnimHumanoid.version 2.0";
  }));
  for (const auto *field : {"skeleton", "joints", "segments", "sites", "viewpoints", "motions"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
      return issue.message == std::string("HAnimHumanoid.") + field + " cannot reference Group";
    }));
}

TEST_CASE("validate checks X3D 4.0 HAnim bind-pose configuration and field types") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <HAnimHumanoid name='basic' jointBindingPositions='1 0 0'/>
    <HAnimHumanoid name='customWithoutBind' skeletalConfiguration='CUSTOM'/>
    <HAnimHumanoid name='customWithBind' skeletalConfiguration='CUSTOM'
                   jointBindingPositions='1 0 0 2 0 0' jointBindingScales='1 0 1'>
      <CoordinateDouble containerField='skinBindingCoords' point='0 0 0'/>
      <Coordinate containerField='skinBindingNormals' point='0 1 0'/>
      <Normal containerField='skinCoord' vector='0 1 0'/>
      <WorldInfo containerField='skin'/>
    </HAnimHumanoid>
    <HAnimHumanoid name='valid' skeletalConfiguration='CUSTOM' jointBindingScales='2 1 1'>
      <CoordinateDouble containerField='skinBindingCoords' point='1 0 0'/>
      <Normal containerField='skinBindingNormals' vector='0 1 0'/>
      <Coordinate containerField='skinCoord' point='0 0 0'/>
      <IndexedTriangleFanSet containerField='skin'/>
    </HAnimHumanoid>
  </Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  for (const auto *message : {
           "HAnimHumanoid with BASIC skeletalConfiguration cannot specify bind-pose fields",
           "HAnimHumanoid with a custom skeletalConfiguration requires a bind-pose field",
           "HAnimHumanoid.jointBindingPositions requires one value or one per joint",
           "HAnimHumanoid.skinBindingNormals cannot reference Coordinate",
           "HAnimHumanoid.skinCoord cannot reference Normal",
           "HAnimHumanoid.skin cannot reference WorldInfo"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) { return issue.message == message; }));
  const auto ranges = only(doc, Category::Range);
  CHECK(std::ranges::any_of(ranges, [](const auto &issue) {
    return issue.message == "HAnimHumanoid.jointBindingScales requires positive finite scale components";
  }));
}

TEST_CASE("validate checks HAnimSegment inertia cardinality and preserves authored metadata") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <HAnimSegment DEF='Segment' name='skull' mass='2' centerOfMass='0 -1 0'
                  momentsOfInertia='1 0 0 0 2 0 0 0 3'>
      <MetadataString name='credits' value='"Example"'/>
      <CoordinateDouble containerField='coord' point='0 0 0'/>
      <HAnimDisplacer name='raise_action' description='Raise the vertex'
                      coordIndex='0' weight='-2' displacements='0 1 0'>
        <MetadataString name='source' value='"Example"'/>
      </HAnimDisplacer>
    </HAnimSegment>
    <HAnimSegment name='pelvis' momentsOfInertia=''/>
    <HAnimSegment name='l_thigh' momentsOfInertia='1 0 0 0 1 0 0 0'>
      <HAnimDisplacer name='lower_action' coordIndex='-1'/>
    </HAnimSegment>
    <HAnimSegment name='r_thigh' mass='-1' momentsOfInertia='1 0 0 0 -2 0 0 0 3'/>
  </Scene></X3D>)");
  const auto ranges = only(doc, Category::Range);
  REQUIRE(ranges.size() == 3);
  CHECK(std::ranges::any_of(ranges, [](const auto &issue) {
    return issue.severity == Severity::Error &&
           issue.message == "HAnimDisplacer.coordIndex requires nonnegative indices";
  }));
  for (const auto *field : {"HAnimSegment.mass", "HAnimSegment.momentsOfInertia"})
    CHECK(std::ranges::any_of(ranges, [&](const auto &issue) { return issue.message.starts_with(field); }));
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 2);
  for (const auto &issue : issues) {
    CHECK(issue.severity == Severity::Error);
    CHECK(issue.message == "HAnimSegment.momentsOfInertia requires nine values");
  }
  const auto segment = std::dynamic_pointer_cast<x3d::nodes::HAnimSegment>(doc.scene.resolve("Segment"));
  REQUIRE(segment);
  REQUIRE(segment->getMetadata());
  CHECK(segment->getMetadata()->nodeTypeName() == "MetadataString");
  REQUIRE(segment->getCoord());
  CHECK(segment->getCoord()->nodeTypeName() == "CoordinateDouble");
  REQUIRE(segment->getDisplacers().size() == 1);
  const auto displacer = std::dynamic_pointer_cast<x3d::nodes::HAnimDisplacer>(segment->getDisplacers().front());
  REQUIRE(displacer);
  CHECK(displacer->getDescription() == "Raise the vertex");
  CHECK(displacer->getWeight() == -2);
  const auto source = std::dynamic_pointer_cast<x3d::nodes::MetadataString>(displacer->getMetadata());
  REQUIRE(source);
  CHECK(source->getValue() == x3d::core::MFString{"Example"});
}

TEST_CASE("validate rejects reversed Disk2D radii") {
  const auto doc = parse(
      R"(<X3D version='4.0'><Scene><Shape><Disk2D innerRadius='1' outerRadius='1'/></Shape>)"
      R"(<Shape><Disk2D innerRadius='2' outerRadius='1'/></Shape></Scene></X3D>)");
  const auto issues = only(doc, Category::Range);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().message == "Disk2D.innerRadius must not exceed outerRadius");
}

TEST_CASE("validate checks FloatVertexAttribute tuple lengths") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><Shape><TriangleSet>)"
      R"(<FloatVertexAttribute name='valid' numComponents='2' value='1 2 3 4'/>)"
      R"(<FloatVertexAttribute name='empty' numComponents='3' value=''/>)"
      R"(<FloatVertexAttribute name='incomplete' numComponents='3' value='1 2 3 4'/>)"
      R"(</TriangleSet></Shape></Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().severity == Severity::Error);
  CHECK(issues.front().message == "FloatVertexAttribute.value length must be a multiple of numComponents");
}

TEST_CASE("validate checks ElevationGrid height cardinality") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><Shape><ElevationGrid/></Shape>)"
      R"(<Shape><ElevationGrid xDimension='1' zDimension='2' height='2 3'/></Shape>)"
      R"(<Shape><ElevationGrid xDimension='2' zDimension='2' height='0 1 2'/></Shape>)"
      R"(<Shape><ElevationGrid xDimension='2' zDimension='2' height='0 1 2 3 4'/></Shape>)"
      R"(<Shape><ElevationGrid xDimension='2147483647' zDimension='2147483647'/></Shape>)"
      R"(</Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 3);
  for (const auto &issue : issues) {
    CHECK(issue.severity == Severity::Error);
    CHECK(issue.message == "ElevationGrid.height requires xDimension × zDimension values");
  }
}

TEST_CASE("validate checks GeoElevationGrid height cardinality") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><Shape><GeoElevationGrid/></Shape>)"
      R"(<Shape><GeoElevationGrid xDimension='2' zDimension='2' height='0 1 2 3'/></Shape>)"
      R"(<Shape><GeoElevationGrid xDimension='2' zDimension='2' height='0 1 2'/></Shape>)"
      R"(</Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().severity == Severity::Error);
  CHECK(issues.front().message == "GeoElevationGrid.height requires xDimension × zDimension values");
}

TEST_CASE("validate checks nonzero cone and wind particle directions") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<ParticleSystem><ConeEmitter/><WindPhysicsModel/></ParticleSystem>)"
      R"(<ParticleSystem><PointEmitter direction='0 0 0'/></ParticleSystem>)"
      R"(<ParticleSystem><ConeEmitter direction='0 0 0'/>)"
      R"(<WindPhysicsModel direction='0 0 0'/></ParticleSystem></Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 2);
  CHECK(std::ranges::all_of(issues, [](const auto &issue) { return issue.severity == Severity::Error; }));
  for (const std::string_view expected : {"ConeEmitter.direction must be nonzero",
                                         "WindPhysicsModel.direction must be nonzero"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) { return issue.message == expected; }));
}

TEST_CASE("validate rejects a zero SliderJoint axis") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><RigidBodyCollection>)"
      R"(<SliderJoint/><SliderJoint axis='1 0 0'/><SliderJoint axis='0 0 0'/>)"
      R"(</RigidBodyCollection></Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().severity == Severity::Error);
  CHECK(issues.front().message == "SliderJoint.axis must be nonzero");
}

TEST_CASE("validate checks minimum line, fan and strip counts") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<Shape><LineSet vertexCount='2 1'/></Shape>)"
      R"(<Shape><TriangleFanSet fanCount='3 2'/></Shape>)"
      R"(<Shape><TriangleStripSet stripCount='0 3'/></Shape>)"
      R"(<Shape><LineSet vertexCount='2 3'/></Shape>)"
      R"(<Shape><TriangleFanSet fanCount='3 4'/></Shape>)"
      R"(<Shape><TriangleStripSet stripCount='3 4'/></Shape>)"
      R"(</Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 3);
  CHECK(std::ranges::all_of(issues, [](const auto &issue) { return issue.severity == Severity::Error; }));
  for (const std::string_view expected : {"LineSet.vertexCount requires each count to be at least 2",
                                         "TriangleFanSet.fanCount requires each count to be at least 3",
                                         "TriangleStripSet.stripCount requires each count to be at least 3"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) { return issue.message == expected; }));
}

TEST_CASE("PointProperties validates nonnegative attenuation and size fields") {
  const auto document = [](const std::string &fields) {
    return sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>"
        "<PointProperties " + fields + "/></Appearance><PointSet/></Shape></Scene></X3D>");
  };
  CHECK(only(document("attenuation='0 0 0' pointSizeMinValue='0' pointSizeMaxValue='0'"),
             Category::Range).empty());
  const auto issues = only(document("attenuation='1 -1 0' pointSizeScaleFactor='0.5' "
                                    "pointSizeMinValue='-2' pointSizeMaxValue='-1'"), Category::Range);
  REQUIRE(issues.size() == 4);
  for (const std::string_view field : {"attenuation", "pointSizeScaleFactor",
                                      "pointSizeMinValue", "pointSizeMaxValue"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
      return issue.message.find(field) != std::string::npos;
    }));
}

TEST_CASE("X3D 4.0 material and appearance values enforce their authored ranges") {
  const auto invalid = [](const std::string &material, const std::string &fields,
                          const std::string &appearance = "") {
    return only(sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape>"
        "<Appearance " + appearance + "><" + material + " " + fields + "/>"
        "</Appearance><Box/></Shape></Scene></X3D>"), Category::Range);
  };
  CHECK(invalid("Material", "ambientIntensity='1.5' shininess='-1' transparency='1.5' "
                            "diffuseColor='1.5 0 0' specularColor='0 1.5 0' emissiveColor='0 0 1.5'",
                "alphaCutoff='1.5'").size() == 7);
  CHECK(invalid("PhysicalMaterial", "metallic='1.5' roughness='-1' baseColor='1.5 0 0' "
                                    "occlusionStrength='1.5' transparency='-1'").size() == 5);
  CHECK(invalid("UnlitMaterial", "transparency='-1' emissiveColor='0 1.5 0'").size() == 2);
  CHECK(invalid("Material", "ambientIntensity='1' shininess='0' transparency='1'",
                "alphaCutoff='1'").empty());
}

TEST_CASE("validate rejects reversed PointProperties size limits") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<Shape><Appearance><PointProperties pointSizeMinValue='2' pointSizeMaxValue='2'/>)"
      R"(</Appearance><PointSet/></Shape>)"
      R"(<Shape><Appearance><PointProperties pointSizeMinValue='2' pointSizeMaxValue='1'/>)"
      R"(</Appearance><PointSet/></Shape></Scene></X3D>)");
  const auto issues = only(doc, Category::Range);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().severity == Severity::Error);
  CHECK(issues.front().message == "PointProperties.pointSizeMinValue must not exceed pointSizeMaxValue");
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
    CHECK(issue.message == "LOD.range must be positive and strictly increasing");
  }
  const auto values = only(doc, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(values.front().severity == Severity::Error);
  CHECK(values.front().message == "LOD.children requires one more node than LOD.range values");
}

TEST_CASE("validate diagnoses nonpositive AudioClip pitch") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<Sound><AudioClip pitch='0'/></Sound><Sound><AudioClip pitch='-1'/></Sound>)"
      R"(<Sound><AudioClip pitch='2'/></Sound></Scene></X3D>)");
  const auto ranges = only(doc, Category::Range);
  REQUIRE(ranges.size() == 2);
  for (const auto &issue : ranges)
    CHECK(issue.message.starts_with("AudioClip.pitch:"));
}

TEST_CASE("validate enforces the concrete media types of Sound.source") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene>)"
      R"(<Sound><AudioClip containerField='source'/><OscillatorSource containerField='children'/></Sound>)"
      R"(<Sound><MovieTexture containerField='source'/></Sound>)"
      R"(<Sound><OscillatorSource containerField='source'/></Sound><Sound/>)"
      R"(</Scene></X3D>)");
  const auto values = only(doc, Category::Value);
  REQUIRE(values.size() == 1);
  CHECK(values.front().severity == Severity::Error);
  CHECK(values.front().message == "Sound.source must be an AudioClip or MovieTexture");
}

TEST_CASE("validate checks nested sound attenuation regions") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><Sound/>)"
      R"(<Sound minFront='2' maxFront='2' minBack='2' maxBack='2'/>)"
      R"(<Sound minFront='2' maxFront='1' minBack='2' maxBack='1'/>)"
      R"(<SpatialSound coneInnerAngle='1' coneOuterAngle='1'/>)"
      R"(<SpatialSound coneInnerAngle='2' coneOuterAngle='1'/></Scene></X3D>)");
  const auto ranges = only(doc, Category::Range);
  REQUIRE(ranges.size() == 3);
  CHECK(std::ranges::all_of(ranges, [](const auto &issue) { return issue.severity == Severity::Error; }));
  for (const std::string_view expected : {"Sound.minFront must not exceed maxFront",
                                         "Sound.minBack must not exceed maxBack",
                                         "SpatialSound.coneInnerAngle must not exceed coneOuterAngle"})
    CHECK(std::ranges::any_of(ranges, [&](const auto &issue) { return issue.message == expected; }));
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
    const auto ranges = only(doc("4.0", profile), Category::Range);
    REQUIRE(ranges.size() == 1);
    CHECK(ranges.front().severity == Severity::Error);
    CHECK(ranges.front().message == profile + " DEF '" + prefix + "a' exceeds 50 UTF-8 octets");
  }
  CHECK(only(doc("4.1", "Full"), Category::Range).empty());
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
    const auto diagnostics = only(sdk::parseDocument(encoded), Category::Range);
    REQUIRE(diagnostics.size() == 4);
    CHECK(diagnostics[0].message == "MPEG4Interactive DEF '" + limit + "dda' exceeds 50 UTF-8 octets");
    CHECK(diagnostics[1].message == "MPEG4Interactive field '" + limit + "eea' exceeds 50 UTF-8 octets");
    CHECK(diagnostics[2].message == "MPEG4Interactive field '" + limit + "ppa' exceeds 50 UTF-8 octets");
    CHECK(diagnostics[3].message == "MPEG4Interactive field '" + limit + "ssa' exceeds 50 UTF-8 octets");
  }
  CHECK(only(make("MPEG4Interactive", ""), Category::Range).empty());
  for (const std::string profile : {"Core", "Interchange", "Interactive", "Immersive",
                                    "CADInterchange", "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    CHECK(only(make(profile, "a"), Category::Range).size() == 4);
  }
  sdk::ValidateOptions options;
  options.profile = false;
  CHECK(std::ranges::none_of(sdk::validate(invalid, options).diagnostics, [](const auto &issue) {
    return issue.category == Category::Range;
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
    CHECK(only(doc(profile, 50), Category::Range).empty());
    const auto issues = only(doc(profile, 51), Category::Range);
    REQUIRE(issues.size() == 2);
    CHECK(issues[0].message == profile + " PROTO '" + std::string(51, 'a') + "' exceeds 50 UTF-8 octets");
    CHECK(issues[1].message == profile + " PROTO '" + std::string(51, 'b') + "' exceeds 50 UTF-8 octets");
  }
  CHECK(only(doc("MPEG4Interactive", 51), Category::Range).empty());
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
    const auto issues = only(applicable, Category::Range);
    REQUIRE(issues.size() == 2);
    CHECK(issues[0].message == "MPEG4Interactive DEF '" + name + "' exceeds 50 UTF-8 octets");
    CHECK(issues[1].message == "MPEG4Interactive field '" + name + "' exceeds 50 UTF-8 octets");
    CHECK(only(load("4.0", "4.1", "Full", external), Category::Range).empty());
  }
}

TEST_CASE("validate distinguishes X3D 4.0 SFImage and PixelTexture profile dimensions") {
  const auto image = [](int width, int height) {
    std::string result = std::to_string(width) + " " + std::to_string(height) + " 1";
    for (int i = 0; i < width * height; ++i) result += " 0";
    return result;
  };
  const auto document = [](const std::string &profile, const std::string &body) {
    return sdk::parseDocument("<X3D version='4.0' profile='" + profile +
        "'><head><component name='Core' level='2'/><component name='Scripting' level='1'/>"
        "</head><Scene>" + body + "</Scene></X3D>", sdk::Encoding::XML);
  };
  const auto authored = [](const std::string &value) {
    return "<Script><field name='scriptImage' type='SFImage' accessType='initializeOnly' value='" +
        value + "'/></Script>"
        "<ProtoDeclare name='Picture'><ProtoInterface><field name='defaultImage' type='SFImage'"
        " accessType='initializeOnly' value='" + value +
        "'/><field name='overrideImage' type='SFImage' accessType='initializeOnly'/>"
        "</ProtoInterface><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
        "<ProtoInstance name='Picture'><fieldValue name='overrideImage' value='" + value +
        "'/></ProtoInstance>";
  };
  const auto pixelTexture = [](const std::string &value) {
    return "<Shape><Appearance><PixelTexture image='" + value + "'/></Appearance></Shape>";
  };
  for (const std::string profile : {"Core", "Interchange", "Interactive", "MPEG4Interactive",
                                    "Immersive", "CADInterchange", "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    const int generalLimit = profile == "MPEG4Interactive" || profile == "Core" ? 256 : 512;
    const int pixelLimit = profile == "Core" ? generalLimit : 512;
    CHECK(only(document(profile, authored(image(generalLimit, 1))), Category::Range).empty());
    CHECK(only(document(profile, authored(image(1, generalLimit))), Category::Range).empty());
    for (const auto &value : {image(generalLimit + 1, 1), image(1, generalLimit + 1)}) {
      const auto diagnostics = only(document(profile, authored(value)), Category::Range);
      REQUIRE(diagnostics.size() == 3);
      for (const auto *field : {"scriptImage", "defaultImage", "overrideImage"})
        CHECK(std::ranges::any_of(diagnostics, [&](const auto &issue) {
          return issue.message == profile + " " + field +
              " requires SFImage dimensions no greater than " + std::to_string(generalLimit) + " per axis";
        }));
    }
    CHECK(only(document(profile, pixelTexture(image(pixelLimit, 1))), Category::Range).empty());
    CHECK(only(document(profile, pixelTexture(image(1, pixelLimit))), Category::Range).empty());
    CHECK(only(document(profile, pixelTexture(image(pixelLimit + 1, 1))), Category::Range).size() == 1);
    CHECK(only(document(profile, pixelTexture(image(1, pixelLimit + 1))), Category::Range).size() == 1);
  }

  const auto proto = "<ProtoDeclare name='Tex'><ProtoBody>" + pixelTexture(image(513, 1)) +
      "</ProtoBody></ProtoDeclare>";
  CHECK(only(document("MPEG4Interactive", proto), Category::Range).size() == 1);
  const auto root = sdk::parseDocument(
      R"(<X3D version='4.0' profile='Full'><Scene><Inline url='&quot;tex.x3d&quot;'/></Scene></X3D>)",
      sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
        auto child = document("MPEG4Interactive", authored(image(257, 1)));
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  const auto issues = only(root, Category::Range);
  REQUIRE(issues.size() == 3);
  CHECK(std::ranges::all_of(issues, [](const auto &issue) {
    return issue.message.starts_with("MPEG4Interactive ");
  }));
}

TEST_CASE("validate applies MedicalInterchange PixelTexture3D capacity on each axis") {
  const auto image = [](int width, int height, int depth) {
    std::string result = "1 " + std::to_string(width) + " " + std::to_string(height) +
        " " + std::to_string(depth);
    for (int i = 0; i < width * height * depth; ++i) result += " 0";
    return result;
  };
  const auto document = [](const std::string &profile, const std::string &value) {
    return sdk::parseDocument("<X3D version='4.0' profile='" + profile +
        "'><Scene><VolumeData><PixelTexture3D containerField='voxels' image='" + value +
        "'/></VolumeData></Scene></X3D>", sdk::Encoding::XML);
  };
  for (const auto &value : {image(256, 1, 1), image(1, 256, 1), image(1, 1, 256)})
    CHECK(only(document("MedicalInterchange", value), Category::Range).empty());
  // Clause 33 also requires powers of two. Use the next power so this
  // exercises only the profile maximum.
  for (const auto &value : {image(512, 1, 1), image(1, 512, 1), image(1, 1, 512)}) {
    const auto issues = only(document("MedicalInterchange", value), Category::Range);
    REQUIRE(issues.size() == 1);
    CHECK(issues.front().message ==
        "MedicalInterchange PixelTexture3D.image requires dimensions no greater than 256 per axis");
    CHECK(only(document("Full", value), Category::Range).empty());
  }
}

TEST_CASE("validate uses the texture source profile for images initialized through IS") {
  const auto image = [](int width) {
    std::string text = "1 " + std::to_string(width) + " 1 1";
    for (int i = 0; i < width; ++i) text += " 0";
    return text;
  };
  const auto library = [](const std::string &defaultImage) {
    return "<ProtoDeclare name='Texture'><ProtoInterface><field name='voxels'"
        " accessType='initializeOnly' type='MFInt32' value='" + defaultImage +
        "'/></ProtoInterface><ProtoBody><PixelTexture3D>"
        "<IS><connect nodeField='image' protoField='voxels'/></IS>"
        "</PixelTexture3D></ProtoBody></ProtoDeclare>";
  };
  const auto instance = [](const std::string &name, const std::string &value) {
    return "<VolumeData><ProtoInstance name='" + name + "' containerField='voxels'>" +
        (value.empty() ? "" : "<fieldValue name='voxels' value='" + value + "'/>") +
        "</ProtoInstance></VolumeData>";
  };
  const auto xml = [](std::string_view version, std::string_view profile, const std::string &body) {
    return "<X3D version='" + std::string(version) + "' profile='" + std::string(profile) +
        "'><head><component name='Core' level='2'/></head><Scene>" + body + "</Scene></X3D>";
  };
  const auto diagnose = [](const auto &doc) {
    const auto issues = only(doc, Category::Range);
    REQUIRE(issues.size() == 1);
    CHECK(issues.front().message ==
        "MedicalInterchange PixelTexture3D.image requires dimensions no greater than 256 per axis");
  };

  const auto local = [&](const std::string &def, const std::string &body) {
    return sdk::parseDocument(xml("4.0", "MedicalInterchange", library(def) + body));
  };
  diagnose(local(image(512), ""));
  diagnose(local(image(512), instance("Texture", "")));
  const auto safeDefault = image(256);
  const auto largeOverride = image(512);
  diagnose(local(safeDefault, instance("Texture", largeOverride)));
  CHECK(only(local(safeDefault, instance("Texture", safeDefault)), Category::Range).empty());
  sdk::ValidateOptions withoutProfile;
  withoutProfile.profile = false;
  CHECK(std::ranges::none_of(
      sdk::validate(local(safeDefault, instance("Texture", largeOverride)), withoutProfile).diagnostics,
      [](const auto &issue) { return issue.category == Category::Range; }));

  const auto nested = local(safeDefault,
      "<ProtoDeclare name='Wrapper'><ProtoInterface><field name='volumeImage' type='MFInt32'"
      " accessType='initializeOnly' value='" + largeOverride +
      "'/></ProtoInterface><ProtoBody><ProtoInstance name='Texture'>"
      "<IS><connect nodeField='voxels' protoField='volumeImage'/></IS>"
      "</ProtoInstance></ProtoBody></ProtoDeclare>" + instance("Wrapper", ""));
  diagnose(nested);

  const auto external = [&](std::string_view destVersion, std::string_view destProfile,
                            std::string_view sourceVersion, std::string_view sourceProfile) {
    return sdk::parseDocument(xml(destVersion, destProfile,
        "<ExternProtoDeclare name='Remote' url='&quot;texture.x3d#Texture&quot;'>"
        "<field name='voxels' accessType='initializeOnly' type='MFInt32'/>"
        "</ExternProtoDeclare>" + instance("Remote", largeOverride)),
        sdk::Encoding::XML, "", [&](const auto &, const auto &) {
          return sdk::parseDocument(xml(sourceVersion, sourceProfile, library(safeDefault)))
              .scene.findProto("Texture");
        });
  };
  diagnose(external("4.1", "Full", "4.0", "MedicalInterchange"));
  CHECK(only(external("4.0", "MedicalInterchange", "4.0", "Full"), Category::Range).empty());
  CHECK(only(external("4.0", "MedicalInterchange", "4.1", "MedicalInterchange"), Category::Range).empty());

  const auto loaded = sdk::parseDocument(
      xml("4.1", "Full", "<Inline url='&quot;texture.x3d&quot;'/>"),
      sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
        auto child = local(safeDefault, instance("Texture", largeOverride));
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(loaded.scene.expandedInlineScenes.size() == 1);
  diagnose(loaded);
}

TEST_CASE("validate checks the ten-URL file limit at authored and initialized fields") {
  const auto urls = [](int count) {
    std::string result;
    for (int i = 0; i < count; ++i) result += "&quot;candidate" + std::to_string(i) + "&quot; ";
    return result;
  };
  const auto document = [](std::string_view profile, const std::string &body,
                           std::string_view version = "4.0") {
    return "<X3D version='" + std::string(version) + "' profile='" + std::string(profile) +
        "'><head><component name='Core' level='2'/></head><Scene>" + body + "</Scene></X3D>";
  };
  const auto nodes = [&](int count) {
    const auto values = urls(count);
    return "<Shape><Appearance><ImageTexture url='" + values + "'/></Appearance><Box/></Shape>"
        "<Background frontUrl='" + values + "' backUrl='" + values +
        "'/><GeoLOD child4Url='" + values + "'/><ExternProtoDeclare name='Library' url='" +
        values + "'/>";
  };
  const auto limitIssues = [](const auto &doc) {
    auto issues = only(doc, Category::Range);
    std::erase_if(issues, [](const auto &d) { return !d.message.ends_with("10 URL candidates"); });
    return issues;
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                    "Immersive", "CADInterchange", "MedicalInterchange", "Full"}) {
    CAPTURE(profile);
    CHECK(limitIssues(sdk::parseDocument(document(profile, nodes(10)))).empty());
    const auto invalid = sdk::parseDocument(document(profile, nodes(11)));
    const auto issues = limitIssues(invalid);
    REQUIRE(issues.size() == 5);
    for (const auto *field : {"ImageTexture.url", "Background.frontUrl", "Background.backUrl",
                              "GeoLOD.child4Url", "ExternProtoDeclare.url"})
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.message == profile + " " + field + " allows at most 10 URL candidates";
      }));
    if (profile == "Full")
      for (const auto &wire : {sdk::XmlWriter().writeDocument(invalid),
                               sdk::VrmlWriter().writeDocument(invalid),
                               sdk::JsonWriter().writeDocument(invalid)})
        CHECK(limitIssues(sdk::parseDocument(wire)).size() == 5);
  }
  CHECK(limitIssues(sdk::parseDocument(document("Core", nodes(11)))).empty());
  CHECK(limitIssues(sdk::parseDocument(document("Full", nodes(11), "4.1"))).empty());

  const auto proto = [&](const std::string &initial, const std::string &body) {
    return "<ProtoDeclare name='Tex'><ProtoInterface>"
        "<field name='images' type='MFString' accessType='initializeOnly' value='" + initial +
        "'/></ProtoInterface><ProtoBody><ImageTexture>"
        "<IS><connect nodeField='url' protoField='images'/></IS>"
        "</ImageTexture></ProtoBody></ProtoDeclare>" + body;
  };
  CHECK(limitIssues(sdk::parseDocument(document("MPEG4Interactive", proto(urls(11), "")))).size() == 1);
  const auto override = "<Shape><Appearance><ProtoInstance name='Tex' containerField='texture'>"
      "<fieldValue name='images' value='" + urls(11) +
      "'/></ProtoInstance></Appearance><Box/></Shape>";
  CHECK(limitIssues(sdk::parseDocument(document("MPEG4Interactive", proto(urls(10), override)))).size() == 1);

  const auto inlined = sdk::parseDocument(
      document("Full", "<Inline url='&quot;child.x3d&quot;'/>"), sdk::Encoding::XML, "", {},
      [&](const auto &, const auto &) {
        auto child = sdk::parseDocument(document("MPEG4Interactive", nodes(11)));
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(inlined.scene.expandedInlineScenes.size() == 1);
  const auto issues = limitIssues(inlined);
  REQUIRE(issues.size() == 5);
  CHECK(std::ranges::all_of(issues, [](const auto &issue) {
    return issue.message.starts_with("MPEG4Interactive ");
  }));
}

TEST_CASE("validate enforces geometry index and primitive limits by profile") {
  const auto repeat = [](std::string_view value, int count) {
    std::string list;
    list.reserve(value.size() * count);
    for (int i = 0; i < count; ++i) list += value;
    return list;
  };
  const auto issues = [](std::string_view profile, std::string_view node, const std::string &attributes) {
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) + "'><Scene><Shape><" +
        std::string(node) + " " + attributes + "/></Shape></Scene></X3D>";
    return only(parse(xml.c_str()), Category::Range);
  };
  const auto has = [](const auto &diagnostics, std::string_view text) {
    return std::ranges::any_of(diagnostics, [&](const auto &d) {
      return d.message.find(text) != std::string::npos;
    });
  };

  const auto lineIndices = repeat("0 1 2 ", 5000);
  const auto fanAtLimit = repeat("0 1 2 -1 ", 3749) + "0 1 2 3";
  const auto longStrip = repeat("0 1 2 ", 1667);
  for (const std::string_view profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                         "Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    CHECK(issues(profile, "LineSet", "vertexCount='7500 7500'").empty());
    CHECK(has(issues(profile, "LineSet", "vertexCount='7500 7501'"), ".vertexCount allows at most 15,000 vertices"));
    CHECK(issues(profile, "IndexedLineSet", "coordIndex='" + lineIndices + "' colorIndex='" + lineIndices + "'").empty());
    const auto over = issues(profile, "IndexedLineSet",
        "coordIndex='" + lineIndices + "-1' colorIndex='" + lineIndices + "0'");
    REQUIRE(over.size() == 2);
    CHECK(has(over, ".coordIndex allows at most 15,000 index entries"));
    CHECK(has(over, ".colorIndex allows at most 15,000 index entries"));
    CHECK(issues(profile, "IndexedTriangleSet", "index='" + lineIndices + "'").empty());
    const auto triangles = issues(profile, "IndexedTriangleSet", "index='" + lineIndices + "0 1 2'");
    if (profile == "MPEG4Interactive") {
      CHECK(triangles.empty());
      continue;
    }
    CHECK(has(triangles, "15,000 index entries"));
    CHECK(has(triangles, "5,000 faces") ==
        (profile != "Immersive" && profile != "Full"));

    for (const auto *node : {"IndexedTriangleFanSet", "IndexedTriangleStripSet"}) {
      CAPTURE(node);
      CHECK(issues(profile, node, "index='" + fanAtLimit + "'").empty());
      const auto overIndex = issues(profile, node, "index='" + fanAtLimit + " -1'");
      REQUIRE(overIndex.size() == 1);
      CHECK(has(overIndex, "15,000 index entries"));
      const auto faces = issues(profile, node, "index='" + longStrip + " 0 1'");
      if (profile == "Immersive" || profile == "Full") {
        CHECK(faces.empty());
      } else {
        REQUIRE(faces.size() == 1);
        CHECK(has(faces, "5,000 faces"));
      }
    }
  }
}

TEST_CASE("validate counts authored triangles across complete groups and their runs") {
  const auto issues = [](std::string_view profile, const std::string &mesh) {
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) +
        "'><Scene><Shape>" + mesh + "</Shape></Scene></X3D>";
    return only(parse(xml.c_str()), Category::Range);
  };
  const auto coords = [](int count, std::string_view tuple) {
    std::string values;
    for (int i = 0; i < count; ++i) values += tuple;
    return values;
  };
  for (const std::string_view profile : {"Interchange", "Interactive", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const auto &unboundPair : {std::pair{"TriangleFanSet", "fanCount"},
                                       std::pair{"TriangleStripSet", "stripCount"}}) {
      // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
      const auto &node = unboundPair.first;
      const auto &field = unboundPair.second;
      const auto source = [&](const char *counts) {
        return "<" + std::string(node) + " " + field + "='" + counts + "'/>";
      };
      CHECK(issues(profile, source("5002 5002 5002")).empty());
      const auto longRun = issues(profile, source("5003"));
      REQUIRE(longRun.size() == 1);
      CHECK(longRun.front().message.find("5,000 triangles per run") != std::string::npos);
      const auto manyRuns = issues(profile, source("5002 5002 5002 3"));
      REQUIRE(manyRuns.size() == 1);
      CHECK(manyRuns.front().message.find("15,000 triangles in total") != std::string::npos);
    }
    // A partial final group contributes no triangle.
    const auto mesh = [&](int count) {
      return "<TriangleSet><Coordinate point='" + coords(count, "0 0 0 ") + "'/></TriangleSet>";
    };
    CHECK(issues(profile, mesh(45000)).empty());
    CHECK(issues(profile, mesh(45002)).empty());
    const auto over = issues(profile, mesh(45003));
    REQUIRE(over.size() == 1);
    CHECK(over.front().message.find("15,000 triangles") != std::string::npos);
  }
  for (const std::string_view profile : {"Immersive", "Full"}) {
    CAPTURE(profile);
    for (const auto *node : {"TriangleFanSet", "TriangleSet", "TriangleStripSet"}) {
      const auto mesh = [&](int count) {
        return "<" + std::string(node) + "><Coordinate point='" + coords(count, "0 0 0 ") +
            "'/></" + node + ">";
      };
      CHECK(issues(profile, mesh(15000)).empty());
      const auto over = issues(profile, mesh(15001));
      CHECK(std::ranges::any_of(over, [&](const auto &d) {
        return d.message.starts_with(std::string(node) + ".coord");
      }));
    }
    const auto mesh2d = [&](int count) {
      return "<TriangleSet2D vertices='" + coords(count, "0 0 ") + "'/>";
    };
    CHECK(issues(profile, mesh2d(15000)).empty());
    REQUIRE(issues(profile, mesh2d(15001)).size() == 1);
  }
}

TEST_CASE("profile index limits apply to every IndexedFaceSet array and each source scope") {
  const auto face = [](std::size_t count) {
    std::string array;
    for (std::size_t i = 0; i < count; ++i) array += "0 ";
    return "<Shape><IndexedFaceSet colorIndex='" + array + "' normalIndex='" + array +
        "' texCoordIndex='" + array + "'/></Shape>";
  };
  const auto scene = [&](std::string_view profile, const std::string &body) {
    return parse(("<X3D version='4.0' profile='" + std::string(profile) + "'><Scene>" + body +
        "</Scene></X3D>").c_str());
  };
  CHECK(only(scene("Interchange", face(65534)), Category::Range).empty());
  CHECK(only(scene("Interchange", face(65535)), Category::Range).size() == 3);
  for (const std::string_view profile : {"Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    const auto proto = [](const std::string &body) {
      return "<ProtoDeclare name='Example'><ProtoBody>" + body +
          "</ProtoBody></ProtoDeclare>";
    };
    CHECK(only(scene(profile, proto(face(14999))), Category::Range).empty());
    CHECK(only(scene(profile, proto(face(15000))), Category::Range).size() == 3);
    std::string indices;
    for (int i = 0; i < 3750; ++i) indices += "0 1 2 -1 ";
    const auto oversized = only(scene(profile, proto(
        "<Shape><IndexedFaceSet coordIndex='" + indices + "'/></Shape>")), Category::Range);
    REQUIRE(oversized.size() == 1);
    CHECK(oversized.front().message.ends_with("fewer than 15,000 coordIndex entries"));
  }
  const auto inlined = sdk::parseDocument(
      R"(<X3D version='4.0' profile='Full'><Scene><Inline url='"limit.x3d"'/></Scene></X3D>)",
      sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
        auto child = scene("Full", face(15000));
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(inlined.scene.expandedInlineScenes.size() == 1);
  CHECK(only(inlined, Category::Range).size() == 3);
}

TEST_CASE("Interchange-family profiles validate IndexedFaceSet file limits") {
  const auto mesh = [](const std::string &profile, const std::string &indices) {
    const std::string xml = "<X3D version='4.0' profile='" + profile + "'><Scene>"
        "<Shape><IndexedFaceSet coordIndex='" + indices + "'/></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };
  const auto profileValues = [](const auto &doc) {
    auto issues = only(doc, Category::Value);
    std::erase_if(issues, [](const auto &issue) {
      return !issue.message.starts_with("IndexedFaceSet profile ");
    });
    return issues;
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive"}) {
    CAPTURE(profile);
    CHECK(only(mesh(profile, "0 1 2 3 4 5 6 7 8 9 -1"), Category::Range).empty());
    CHECK(profileValues(mesh(profile, "0 1 2 3 4 5 6 7 8 9 -1")).empty());

    const auto oversized = only(mesh(profile, "0 1 2 3 4 5 6 7 8 9 10 -1"), Category::Range);
    REQUIRE(oversized.size() == 1);
    CHECK(oversized.front().message.ends_with("at most 10 vertices per face"));

    const auto malformed = profileValues(mesh(profile, "0 1 0 -1 0 1 2"));
    REQUIRE(malformed.size() == 2);
    CHECK(malformed[0].message.ends_with("last face to end with -1"));
    CHECK(malformed[1].message.ends_with("no repeated coordIndex"));
  }
  CHECK(profileValues(mesh("Full", "0 1 0 -1 0 1 2")).empty());

  std::string faces;
  for (int i = 0; i < 5000; ++i) faces += "0 1 2 -1 ";
  CHECK(only(mesh("Interchange", faces), Category::Range).empty());
  faces += "0 1 2 -1 ";
  const auto tooManyFaces = only(mesh("Interchange", faces), Category::Range);
  REQUIRE(tooManyFaces.size() == 1);
  CHECK(tooManyFaces.front().message.ends_with("at most 5,000 faces"));

  faces.clear();
  for (int i = 0; i < 16383; ++i) faces += "0 1 2 -1 ";
  faces += "0 1 2";
  const auto tooManyIndices = only(mesh("Interchange", faces), Category::Range);
  REQUIRE(tooManyIndices.size() == 2);
  CHECK(tooManyIndices.front().message.ends_with("fewer than 65,535 coordIndex entries"));
}

TEST_CASE("Geometry3D level 2 validates complete and well-defined IndexedFaceSet faces") {
  const auto mesh = [](std::string_view profile, std::string_view head,
                       const char *indices, const char *points) {
    const auto xml = "<X3D version='4.0' profile='" + std::string(profile) + "'>" +
        std::string(head) + "<Scene><Shape><IndexedFaceSet coordIndex='" +
        indices + "'><Coordinate point='" + points +
        "'/></IndexedFaceSet></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };
  const std::string prerequisites =
      "<head><component name='Grouping' level='1'/><component name='Rendering' level='1'/>"
      "<component name='Shape' level='1'/><component name='Geometry3D' level='2'/></head>";
  const char *quad = "0 0 0 2 0 0 2 2 0 0 2 0";
  struct Case {
    const char *indices;
    const char *points;
    std::string_view message;
  };
  for (const auto &c : {
      Case{"0 1 2 3", quad, "last face to end with -1"},
      Case{"0 1 -1", quad, "three non-coincident vertices"},
      Case{"0 1 2 1 3 -1", quad, "no repeated coordIndex"},
      Case{"0 1 2 3 -1", "0 0 0 2 0 0 2 0 0 0 0 0", "three non-coincident vertices"},
      Case{"0 1 2 3 -1", "0 0 0 2 0 0 2 2 0 0 2 1", "planar polygon"},
      Case{"0 2 1 3 -1", quad, "non-self-intersecting"},
      Case{"0 1 2 3 4 -1", "0 0 0 2 0 0 2 2 0 1 0 0 0 2 0", "non-self-intersecting"},
      Case{"0 1 2 4 -1", quad, "missing coordinate"},
  }) {
    CAPTURE(c.indices);
    CAPTURE(c.points);
    for (const auto &doc : {
        mesh("Interchange", "", c.indices, c.points),
        mesh("Core", prerequisites, c.indices, c.points),
        mesh("MedicalInterchange", "", c.indices, c.points),
    }) {
      const auto issues = only(doc, Category::Value);
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.severity == Severity::Error && issue.message.ends_with(c.message);
      }));
    }
  }
  CHECK(sdk::validate(mesh("Core", prerequisites, "0 1 2 3 -1", quad)).valid());
  CHECK(sdk::validate(mesh("Full", "", "0 1 2 3", quad)).valid());
  // An oblique plane with distinct coordinates at large translation.
  CHECK(sdk::validate(mesh("Interchange", "", "0 1 2 3 -1",
      "10000000 10000000 10000000 10000002 10000000 10000002 "
      "10000002 10000002 10000004 10000000 10000002 10000002")).valid());
  // Adjacent edges may meet and a straight run may have intermediate vertices.
  CHECK(sdk::validate(mesh("Interchange", "", "0 1 2 3 4 -1",
      "0 0 0 1 0 0 2 0 0 2 2 0 0 2 0")).valid());
}

TEST_CASE("Restricted IndexedFaceSet checks use coordinate precision and Inline declarations") {
  const auto precise = parse(R"(<X3D version='4.0' profile='Interchange'><Scene>
    <Shape><IndexedFaceSet coordIndex='0 1 2 3 -1'>
      <CoordinateDouble point='1000000000 1000000000 0 1000000001 1000000000 0
        1000000001 1000000001 0 1000000000 1000000001 0'/>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  CHECK(sdk::validate(precise).valid());
  const auto geo = parse(R"(<X3D version='4.0' profile='Interchange'>
    <head><component name='Geospatial' level='1'/></head><Scene>
      <Shape><IndexedFaceSet coordIndex='0 1 2 3 -1'><GeoCoordinate geoSystem='"GC"'
        point='6378000 0 0 6378000 1 0 6378000 1 1 6378000 0 1'/>
      </IndexedFaceSet></Shape>
    </Scene></X3D>)");
  CHECK(only(geo, Category::Value).empty());
  const auto inlineDoc = sdk::parseDocument(
      R"(<X3D version='4.0' profile='Full'><Scene><Inline url='"level2.x3d"'/></Scene></X3D>)",
      sdk::Encoding::XML, "", {}, [](const auto &, const auto &) {
        auto child = parse(R"(<X3D version='4.0' profile='Interchange'><Scene>
          <Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/>
          </IndexedFaceSet></Shape></Scene></X3D>)");
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(inlineDoc.scene.expandedInlineScenes.size() == 1);
  const auto issues = only(inlineDoc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().message.ends_with("last face to end with -1"));
}

TEST_CASE("Full IndexedFaceSet validates authored faces across encodings") {
  const auto doc = parse(R"(<X3D version='4.0' profile='Full'><Scene>
    <Shape><IndexedFaceSet coordIndex='0 1 2 3'><Coordinate point='0 0 0 2 0 0 2 2 0 0 2 1'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 2 1 3'><Coordinate point='0 0 0 2 0 0 2 2 0 0 2 0'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 0 0 0 2 0 0'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 5'><CoordinateDouble point='0 0 0 2 0 0 0 2 0'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 2'/></Shape>
    <Shape><IndexedFaceSet convex='false' coordIndex='0 1 2 3 4'>
      <Coordinate point='0 0 0 2 0 0 1 1 0 2 2 0 0 2 0'/>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  sdk::ValidateOptions options;
  options.profile = false;
  for (const auto &encoded : {sdk::XmlWriter().writeDocument(doc),
                              sdk::VrmlWriter().writeDocument(doc),
                              sdk::JsonWriter().writeDocument(doc)}) {
    auto diagnostics = sdk::validate(sdk::parseDocument(encoded), options).diagnostics;
    std::erase_if(diagnostics, [](const auto &issue) { return issue.category != Category::Value; });
    REQUIRE(diagnostics.size() == 5);
    for (const auto *message : {"planar polygon", "non-self-intersecting", "three non-coincident vertices"})
      CHECK(std::ranges::count_if(diagnostics, [&](const auto &issue) {
        return issue.message.ends_with(message);
      }) == 1);
    CHECK(std::ranges::count_if(diagnostics, [](const auto &issue) {
      return issue.message.ends_with("missing coordinate");
    }) == 2);
  }
}

TEST_CASE("IndexedFaceSet validates parallel and implicit attribute indices") {
  const auto mesh = [](std::string_view fields, std::string_view attributes) {
    const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene><Shape>") +
        "<IndexedFaceSet coordIndex='0 1 2 -1 0 2 3' " + std::string(fields) + ">" +
        "<Coordinate point='0 0 0 2 0 0 2 2 0 0 2 0'/>" +
        std::string(attributes) + "</IndexedFaceSet></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };
  const auto check = [&](std::string_view fields, std::string_view nodes,
                         std::initializer_list<std::string_view> errors) {
    const auto issues = only(mesh(fields, nodes), Category::Value);
    REQUIRE(issues.size() == errors.size());
    for (const auto field : errors)
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.message.starts_with("IndexedFaceSet." + std::string(field) + " ");
      }));
  };
  check("colorPerVertex='false' normalPerVertex='false'",
        "<ColorRGBA color='1 0 0 1 0 1 0 1'/><Normal vector='0 0 1 0 0 1'/>", {});
  check("colorPerVertex='false' colorIndex='1 0 1' normalPerVertex='false' normalIndex='0 0'",
        "<Color color='1 0 0 0 1 0'/><Normal vector='0 0 1'/>", {});
  check("colorIndex='0 1 2 -1 2 1 0 2' normalIndex='0 0 0 -1 0 0 0' texCoordIndex='0 1 2 -1 2 1 0'",
        "<Color color='1 0 0 0 1 0 0 0 1'/><Normal vector='0 0 1'/>"
        "<TextureCoordinate3D point='0 0 0 1 0 0 0 1 0'/>", {});
  check("colorPerVertex='false' colorIndex='0 -1' normalPerVertex='false' normalIndex='0'",
        "<Color color='1 0 0'/><Normal vector='0 0 1'/>", {"colorIndex", "normalIndex"});
  check("colorIndex='0 1 -1 0 0 0 0' normalIndex='0 0 0 -1 1 0 0' texCoordIndex='0 1'",
        "<Color color='1 0 0 0 1 0'/><Normal vector='0 0 1'/>"
        "<TextureCoordinate point='0 0 1 0'/>", {"colorIndex", "normal", "texCoordIndex"});
  check("", "<ColorRGBA color='1 0 0 1 0 1 0 1 0 0 1 1'/><Normal vector='0 0 1'/>"
        "<MultiTextureCoordinate><TextureCoordinateGenerator/>"
        "<TextureCoordinate4D point='0 0 0 1 1 0 0 1 0 1 0 1'/>"
        "<TextureCoordinate point='0 0 1 0 1 1 0 1'/></MultiTextureCoordinate>",
        {"color", "normal", "texCoord"});
  check("", "<TextureCoordinateGenerator/>", {});
}

TEST_CASE("validate checks authored Normal vectors have unit length") {
  const auto mesh = [](const char *vectors) {
    const auto xml = std::string("<X3D version='4.0' profile='Full'><Scene>") +
        "<Shape><IndexedFaceSet coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/>"
        "<Normal vector='" + vectors + "'/></IndexedFaceSet></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };
  CHECK(sdk::validate(mesh("0 0 1 0.707107 0 0.707107 0.57735 0.57735 0.57735")).valid());
  for (const auto *invalid : {"0 0 1 0 0 0 0 0 1", "0 0 1 0.8 0.8 0 0 0 1",
                              "0 0 1 0.2 0.2 0.2 0 0 1"}) {
    CAPTURE(invalid);
    const auto diagnostics = only(mesh(invalid), Category::Value);
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().message == "Normal.vector requires unit-length normals");
  }
}

TEST_CASE("Immersive and Full limit Extrusion crossSection points times spine points to 2,500") {
  const auto extrusion = [](const std::string &profile, int spinePoints) {
    std::string crossSection, spine;
    for (int i = 0; i < 50; ++i) crossSection += std::to_string(i) + " 0 ";
    for (int i = 0; i < spinePoints; ++i) spine += "0 " + std::to_string(i) + " 0 ";
    const std::string xml = "<X3D version='4.0' profile='" + profile + "'><Scene><Shape><Extrusion crossSection='" +
        crossSection + "' spine='" + spine + "'/></Shape></Scene></X3D>";
    return only(parse(xml.c_str()), Category::Range);
  };
  for (const std::string profile : {"Immersive", "Full"}) {
    CAPTURE(profile);
    CHECK(extrusion(profile, 50).empty());  // 50 x 50 = 2,500
    const auto over = extrusion(profile, 51);  // 50 x 51 = 2,550
    REQUIRE(over.size() == 1);
    CHECK(over.front().message ==
          "Extrusion.crossSection allows at most 2,500 crossSection points times spine points in " + profile);
  }
}

TEST_CASE("Immersive, Full and MedicalInterchange limit IndexedFaceSet index fields") {
  const auto mesh = [](const std::string &profile, const std::string &attributes) {
    const std::string xml = "<X3D version='4.0' profile='" + profile + "'><Scene>"
        "<Shape><IndexedFaceSet " + attributes + "/></Shape></Scene></X3D>";
    return parse(xml.c_str());
  };

  std::string faces;
  for (int i = 0; i < 3748; ++i) faces += "0 1 2 -1 ";
  const std::string belowLimit = faces + "0 1 2 3 4 5 -1";
  const std::string atLimit = faces + "0 1 2 3 4 5 6 -1";
  for (const std::string profile : {"Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const std::string field : {"coordIndex", "colorIndex", "normalIndex", "texCoordIndex"}) {
      CAPTURE(field);
      CHECK(only(mesh(profile, field + "='" + belowLimit + "'"), Category::Range).empty());
      const auto oversized = only(mesh(profile, field + "='" + atLimit + "'"), Category::Range);
      REQUIRE(oversized.size() == 1);
      CHECK(oversized.front().message.ends_with("fewer than 15,000 " + field + " entries"));
    }
    const auto longFace = only(mesh(profile, "coordIndex='0 1 2 3 4 5 6 7 8 9 10 -1'"), Category::Range);
    REQUIRE(longFace.size() == 1);
    CHECK(longFace.front().message.ends_with("at most 10 vertices per face"));

    // Tables E.3, F.3 and M.3 also cap the face count at 5,000. Below the
    // 15,000-entry index cap only short faces can reach that boundary.
    std::string shortFaces;
    for (int i = 0; i < 5000; ++i) shortFaces += "0 -1 ";
    CHECK(only(mesh(profile, "coordIndex='" + shortFaces + "'"), Category::Range).empty());
    const auto tooManyFaces = only(mesh(profile, "coordIndex='" + shortFaces + "0 -1'"), Category::Range);
    REQUIRE(tooManyFaces.size() == 1);
    CHECK(tooManyFaces.front().message.ends_with("at most 5,000 faces"));
  }
  CHECK(only(mesh("Interchange", "coordIndex='" + atLimit + "'"), Category::Range).empty());
}

namespace {

using x3d::runtime::extract::AssetKind;
using x3d::runtime::extract::AssetResult;
using x3d::runtime::extract::ResourceRequest;
using ResourceReason = x3d::runtime::extract::ResourceDiagnostic::Reason;

std::vector<std::uint8_t> profileWav(std::uint32_t frames, std::uint16_t tag = 1,
                                     std::uint16_t channels = 1) {
  constexpr std::uint32_t rate = 8000;
  const std::uint16_t bits = tag == 3 ? 32 : 16;
  const auto frameBytes = channels * (bits / 8);
  const auto dataSize = frames * frameBytes;
  std::vector<std::uint8_t> bytes(44 + dataSize, 0);
  const auto write = [&](std::size_t at, std::uint32_t value, int width) {
    for (int i = 0; i < width; ++i) bytes[at + i] = std::uint8_t(value >> (i * 8));
  };
  std::copy_n("RIFF", 4, bytes.begin());
  std::copy_n("WAVEfmt ", 8, bytes.begin() + 8);
  std::copy_n("data", 4, bytes.begin() + 36);
  write(4, 36 + dataSize, 4);
  write(16, 16, 4);
  write(20, tag, 2);
  write(22, channels, 2);
  write(24, rate, 4);
  write(28, rate * frameBytes, 4);
  write(32, frameBytes, 2);
  write(34, bits, 2);
  write(40, dataSize, 4);
  return bytes;
}

std::vector<sdk::Diagnostic> audioAssetIssues(const sdk::X3DDocument &doc,
                                              const sdk::ValidateOptions &options) {
  auto issues = sdk::validate(doc, options).diagnostics;
  std::erase_if(issues, [](const auto &issue) {
    return !issue.resource || issue.resource->nodeType != "AudioClip";
  });
  return issues;
}

} // namespace

TEST_CASE("Profile validation checks resolved AudioClip WAV duration in every encoding") {
  constexpr std::uint32_t limit = 30 * 8000;
  sdk::ValidateOptions options;
  std::uint32_t frames = limit;
  std::uint16_t sampleFormat = 1;
  options.resourceResolver = [&](const ResourceRequest &request) {
    CHECK(request.kind == AssetKind::Audio);
    CHECK(request.field == "url");
    CHECK(request.baseUrl == "/world");
    CHECK(request.url == "sound.asset");
    CHECK(request.candidate == 0);
    REQUIRE(request.source);
    CHECK(request.source->getDEF() == "Clip");
    return AssetResult::makeReady(profileWav(frames, sampleFormat, 2));
  };
  for (const std::string profile : {"Immersive", "Full"}) {
    CAPTURE(profile);
    const auto original = sdk::parseDocument(
        "<X3D profile='" + profile + "' version='4.0'><Scene><Sound>"
        "<AudioClip DEF='Clip' pitch='2' load='false' url='&quot;sound.asset&quot;'/>"
        "</Sound></Scene></X3D>");
    for (const auto &encoded : {sdk::XmlWriter().writeDocument(original),
                                sdk::VrmlWriter().writeDocument(original),
                                sdk::JsonWriter().writeDocument(original)}) {
      const auto doc = sdk::parseDocument(encoded, sdk::Encoding::Unknown, "/world");
      for (const auto accepted : {limit - 1, limit}) {
        frames = accepted;
        for (const std::uint16_t tag : {1, 3}) {
          sampleFormat = tag;
          CHECK(audioAssetIssues(doc, options).empty());
        }
      }
      frames = limit + 1;
      const auto rejected = audioAssetIssues(doc, options);
      REQUIRE(rejected.size() == 1);
      CHECK(rejected.front().category == Category::ProfileExceeded);
      CHECK(rejected.front().severity == Severity::Error);
      CHECK(rejected.front().resource->url == "sound.asset");
      CHECK(rejected.front().message.ends_with("exceeds the 30-second PCM WAV file limit"));
      CHECK(audioAssetIssues(doc, {}).empty());
    }
  }

  auto newer = sdk::parseDocument(
      R"(<X3D profile='Full' version='4.1'><Scene><AudioClip DEF='Clip' url='"sound.asset"'/></Scene></X3D>)",
      sdk::Encoding::XML, "/world");
  CHECK(audioAssetIssues(newer, options).empty());
}

TEST_CASE("Profile validation follows AudioClip candidate order and defers pending assets") {
  const auto doc = parse(
      R"(<X3D profile='Full' version='4.0'><Scene><Sound><AudioClip)"
      R"( url='"" "missing.wav" "compressed.wav" "fallback.wav" "unused.wav"'/></Sound></Scene></X3D>)");
  std::vector<std::string> requested;
  auto fallback = AssetResult::makeReady(profileWav(4));
  bool pending = false;
  sdk::ValidateOptions options;
  options.resourceResolver = [&](const ResourceRequest &request) {
    requested.push_back(request.url);
    CHECK(request.candidates == 5);
    if (request.url == "missing.wav")
      return pending ? AssetResult::makePending() : AssetResult::makeFailed();
    if (request.url == "compressed.wav")
      return AssetResult::makeReady(profileWav(4, 6));
    if (request.url == "fallback.wav") return fallback;
    FAIL("requested a candidate after the first supported PCM WAV");
    return AssetResult::makeFailed();
  };
  CHECK(audioAssetIssues(doc, options).empty());
  CHECK(requested == std::vector<std::string>{"missing.wav", "compressed.wav", "fallback.wav"});
  requested.clear();
  fallback = AssetResult::makeReady(profileWav(30 * 8000 + 1));
  const auto overlong = audioAssetIssues(doc, options);
  REQUIRE(overlong.size() == 1);
  CHECK(overlong[0].resource->url == "fallback.wav");
  CHECK(overlong[0].resource->reason == ResourceReason::CapabilityMismatch);
  CHECK(requested == std::vector<std::string>{"missing.wav", "compressed.wav", "fallback.wav"});
  requested.clear();
  pending = true;
  const auto issues = audioAssetIssues(doc, options);
  REQUIRE(issues.size() == 1);
  CHECK(issues[0].severity == Severity::Warning);
  CHECK(issues[0].resource->reason == ResourceReason::Pending);
  CHECK(requested == std::vector<std::string>{"missing.wav"});

  options.resourceResolver = [](const ResourceRequest &) {
    auto truncated = profileWav(4);
    truncated.pop_back();
    return AssetResult::makeReady(std::move(truncated));
  };
  const auto malformed = audioAssetIssues(doc, options);
  REQUIRE(malformed.size() == 1);
  CHECK(malformed[0].resource->reason == ResourceReason::Unsupported);
}

TEST_CASE("Profile validation uses Inline and PROTO AudioClip asset origins") {
  const auto doc = sdk::parseDocument(
      R"(<X3D profile='Full' version='4.0'><Scene><Inline url='"sub/child.x3d"'/></Scene></X3D>)",
      sdk::Encoding::XML, "/parent", {},
      [](const auto &, const auto &) {
        auto child = sdk::parseDocument(
            R"(<X3D profile='Immersive' version='4.0'><Scene>)"
            R"(<ProtoDeclare name='Cue'><ProtoInterface>)"
            R"(<field name='media' type='MFString' accessType='initializeOnly' value='"default.wav"'/>)"
            R"(</ProtoInterface><ProtoBody><Sound><AudioClip><IS>)"
            R"(<connect nodeField='url' protoField='media'/></IS></AudioClip></Sound></ProtoBody></ProtoDeclare>)"
            R"(<ProtoInstance name='Cue'><fieldValue name='media' value='"override.wav"'/></ProtoInstance>)"
            R"(</Scene></X3D>)",
            sdk::Encoding::XML, "/parent/sub");
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  std::vector<std::string> requested;
  sdk::ValidateOptions options;
  options.resourceResolver = [&](const ResourceRequest &request) {
    CHECK(request.baseUrl == "/parent/sub");
    requested.push_back(request.url);
    return AssetResult::makeReady(profileWav(request.url == "override.wav" ? 30 * 8000 + 1 : 4));
  };
  const auto issues = audioAssetIssues(doc, options);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().resource->url == "override.wav");
  CHECK(issues.front().message.starts_with("Immersive AudioClip.url"));
  CHECK(std::ranges::find(requested, "default.wav") != requested.end());
  CHECK(std::ranges::find(requested, "override.wav") != requested.end());
  requested.clear();
  options.profile = false;
  CHECK(audioAssetIssues(doc, options).empty());
  CHECK(requested.empty());
}

namespace {

std::string annexRepeated(std::string_view value, std::size_t count) {
  std::string result;
  result.reserve(value.size() * count);
  for (std::size_t i = 0; i < count; ++i) result += value;
  return result;
}

sdk::X3DDocument annexArrayDocument(std::string_view profile, const std::string &body) {
  return sdk::parseDocument("<X3D version='4.0' profile='" + std::string(profile) +
      "'><Scene>" + body + "</Scene></X3D>");
}

} // namespace

TEST_CASE("Annex profiles enforce numeric and node array capacities on listed nodes") {
  struct FieldCase {
    const char *node;
    const char *tuple;
    std::size_t limit;
    const char *displayedLimit;
  };
  const FieldCase cases[] = {
      {"MetadataDouble", "1.25 ", 1'000, "1,000"},
      {"MetadataFloat", "1.25 ", 1'000, "1,000"},
      {"MetadataInteger", "1 ", 20'000, "20,000"},
  };
  for (const std::string profile : {"Interchange", "Interactive", "MPEG4Interactive",
                                    "CADInterchange", "Immersive", "MedicalInterchange"}) {
    CAPTURE(profile);
    for (const auto &c : cases) {
      CAPTURE(c.node);
      const auto make = [&](std::size_t count) {
        return annexArrayDocument(profile, "<" + std::string(c.node) +
            " name='array' value='" + annexRepeated(c.tuple, count) + "'/>");
      };
      REQUIRE(sdk::validate(make(c.limit)).valid());
      const auto issues = only(make(c.limit + 1), Category::Range);
      REQUIRE(issues.size() == 1);
      CHECK(issues[0].message == std::string(c.node) + ".value allows at most " +
            c.displayedLimit + " values in " + profile);
    }
    const auto nodes = [](int count) {
      std::string children = "<MetadataFloat DEF='Entry' name='entry'/>";
      for (int i = 1; i < count; ++i) children += "<MetadataFloat USE='Entry'/>";
      return "<MetadataSet name='set'>" + children + "</MetadataSet>";
    };
    REQUIRE(sdk::validate(annexArrayDocument(profile, nodes(500))).valid());
    const auto excess = only(annexArrayDocument(profile, nodes(501)), Category::Range);
    REQUIRE(excess.size() == 1);
    CHECK(excess[0].message == "MetadataSet.value allows at most 500 values in " + profile);
  }

  sdk::X3DDocument authored;
  authored.version = "4.0";
  authored.profile = x3d::runtime::Profile::Interactive;
  auto metadata = std::make_shared<x3d::nodes::MetadataFloat>();
  metadata->setName("array");
  authored.scene.rootNodes = {metadata};
  metadata->setValue(x3d::core::MFFloat(1'000, 1.0f));
  CHECK(sdk::validate(authored).valid());
  metadata->setValue(x3d::core::MFFloat(1'001, 1.0f));
  const auto authoredIssues = only(authored, Category::Range);
  REQUIRE(authoredIssues.size() == 1);
  CHECK(authoredIssues.front().message == "MetadataFloat.value allows at most 1,000 values in Interactive");

  const auto proto = [](std::size_t count, std::string_view instance) {
    return annexArrayDocument("Immersive",
        "<ProtoDeclare name='Count'><ProtoInterface>"
        "<field name='numbers' type='MFFloat' accessType='initializeOnly' value='" +
        annexRepeated("1 ", count) +
        "'/></ProtoInterface><ProtoBody><MetadataFloat name='count'><IS>"
        "<connect nodeField='value' protoField='numbers'/></IS></MetadataFloat>"
        "</ProtoBody></ProtoDeclare>" + std::string(instance));
  };
  const auto defaultIssue = only(proto(1'001, ""), Category::Range);
  REQUIRE(defaultIssue.size() == 1);
  CHECK(defaultIssue[0].message == "MetadataFloat.value allows at most 1,000 values in Immersive");
  const auto overrideIssue = only(proto(1'000, "<ProtoInstance name='Count'><fieldValue name='numbers' value='" +
      annexRepeated("1 ", 1'001) + "'/></ProtoInstance>"), Category::Range);
  REQUIRE(overrideIssue.size() == 1);
  CHECK(overrideIssue[0].message == defaultIssue[0].message);
}

TEST_CASE("Annex profile arrays count typed tuples and times across encodings") {
  struct FieldCase {
    const char *type;
    const char *tuple;
    std::size_t limit;
    const char *displayedLimit;
  };
  const FieldCase cases[] = {
      {"MFRotation", "0 1 0 1 ", 1'000, "1,000"},
      {"MFTime", "0.5 ", 1'000, "1,000"},
      {"MFColor", "0.125 0.5 1 ", 15'000, "15,000"},
      {"MFColorRGBA", "0.125 0.5 1 0.75 ", 15'000, "15,000"},
      {"MFVec2d", "1 2 ", 15'000, "15,000"},
      {"MFVec2f", "1 2 ", 15'000, "15,000"},
      {"MFVec3d", "1 2 3 ", 15'000, "15,000"},
      {"MFVec3f", "1 2 3 ", 15'000, "15,000"},
  };
  for (const auto &c : cases) {
    CAPTURE(c.type);
    const auto make = [&](std::size_t count) {
      return annexArrayDocument("Immersive", "<Script DEF='Handler'><field name='payload' "
          "accessType='inputOutput' type='" + std::string(c.type) + "' value='" +
          annexRepeated(c.tuple, count) + "'/></Script>");
    };
    REQUIRE(sdk::validate(make(c.limit)).valid());
    const auto over = make(c.limit + 1);
    const auto check = [&](const auto &doc) {
      const auto issues = only(doc, Category::Range);
      REQUIRE(issues.size() == 1);
      CHECK(issues[0].message == std::string("Script.payload allows at most ") +
            c.displayedLimit + " values in Immersive");
    };
    check(over);
    check(sdk::parseDocument(sdk::VrmlWriter().writeDocument(over)));
    check(sdk::parseDocument(sdk::JsonWriter().writeDocument(over)));
  }
}

TEST_CASE("Annex array capacities preserve larger geometry and texture overrides") {
  const auto color = annexRepeated("0 0 1 1 ", 15'001);
  CHECK(only(annexArrayDocument("CADInterchange", "<ColorRGBA color='" + color + "'/>"),
             Category::Range).empty());
  REQUIRE(only(annexArrayDocument("Interchange", "<ColorRGBA color='" + color + "'/>"),
               Category::Range).size() == 1);
  const auto height = [](std::size_t width) {
    return "<Shape><ElevationGrid xDimension='" + std::to_string(width) +
        "' zDimension='1' height='" + annexRepeated("0 ", width) + "'/></Shape>";
  };
  CHECK(only(annexArrayDocument("Immersive", height(16'000)), Category::Range).empty());
  const auto eGrid = only(annexArrayDocument("Immersive", height(16'001)), Category::Range);
  REQUIRE(eGrid.size() == 1);
  CHECK(eGrid[0].message == "ElevationGrid.height allows at most 16,000 values in Immersive");
  REQUIRE(only(annexArrayDocument("Interactive", height(1'001)), Category::Range).size() == 1);

  const auto polyPoint = [](std::size_t count) {
    return "<Shape><Polypoint2D point='" + annexRepeated("0 0 ", count) + "'/></Shape>";
  };
  for (const std::string profile : {"Immersive", "Full", "MedicalInterchange"}) {
    CAPTURE(profile);
    CHECK(only(annexArrayDocument(profile, polyPoint(5'000)), Category::Range).empty());
    REQUIRE(only(annexArrayDocument(profile, polyPoint(5'001)), Category::Range).size() == 1);
  }
  const auto coords4 = [](std::size_t count) {
    return "<TextureCoordinate4D point='" + annexRepeated("0 0 0 1 ", count) + "'/>";
  };
  CHECK(only(annexArrayDocument("MedicalInterchange", coords4(65'535)), Category::Range).empty());
  const auto textureCoords = only(annexArrayDocument("MedicalInterchange", coords4(65'536)),
                                  Category::Range);
  REQUIRE(textureCoords.size() == 1);
  CHECK(textureCoords[0].message.ends_with("65,535 coordinates in MedicalInterchange"));

  const auto voxels = annexRepeated("0 ", 32 * 32 * 32);
  CHECK(only(annexArrayDocument("MedicalInterchange",
      "<VolumeData><PixelTexture3D containerField='voxels' image='1 32 32 32 " +
      voxels + "'/></VolumeData>"), Category::Range).empty());

  const auto textures = annexRepeated("<PixelTexture/>", 512);
  CHECK(only(annexArrayDocument("MedicalInterchange", "<ComposedTexture3D>" + textures +
                               "</ComposedTexture3D>"), Category::Range).empty());
}

TEST_CASE("EnvironmentLight is rejected when Lighting is declared below level 3") {
  const auto document = [](int level, std::string_view version) {
    return sdk::parseDocument("<X3D version='" + std::string(version) + "' profile='Core'>"
        "<head><component name='Lighting' level='" + std::to_string(level) +
        "'/></head><Scene><EnvironmentLight/></Scene></X3D>");
  };
  // Table 17.6 places EnvironmentLight at Lighting level 3 only.
  for (int level = 1; level <= 2; ++level) {
    CAPTURE(level);
    const auto diags = only(document(level, "4.1"), Category::ProfileExceeded);
    REQUIRE(diags.size() == 1);
    CHECK(diags.front().message ==
          "component Lighting:3 exceeds declared profile Core (nodes: EnvironmentLight)");
  }
  // Level 3 admits EnvironmentLight (4.1 edition).
  CHECK(only(document(3, "4.1"), Category::ProfileExceeded).empty());
}

TEST_CASE("validate diagnoses invalid property and transform Appearance child types across encodings") {
  for (const auto &doc : {
      parse(R"(<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>
        <Box containerField='acousticProperties'/>
        <Box containerField='lineProperties'/>
        <Box containerField='pointProperties'/>
        <Box containerField='material'/>
        <Box containerField='textureTransform'/>
      </Appearance><Box/></Shape></Scene></X3D>)"),
      sdk::parseDocument("#X3D V4.0 utf8\nPROFILE Full\n"
        "Shape { appearance Appearance { acousticProperties Box {} lineProperties Box {} "
        "pointProperties Box {} material Box {} textureTransform Box {} } geometry Box {} }",
        sdk::Encoding::ClassicVRML),
      sdk::parseDocument(R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"Shape":{"-appearance":{"Appearance":{
          "-acousticProperties":{"Box":{}},"-lineProperties":{"Box":{}},
          "-pointProperties":{"Box":{}},"-material":{"Box":{}},
          "-textureTransform":{"Box":{}}}},
          "-geometry":{"Box":{}}}}
      ]}}})", sdk::Encoding::JSON),
  }) {
    const auto issues = only(doc, Category::Value);
    REQUIRE(issues.size() == 5);
    for (const std::string_view message : {
        "Appearance.acousticProperties requires AcousticProperties, got Box",
        "Appearance.lineProperties requires LineProperties, got Box",
        "Appearance.pointProperties requires PointProperties, got Box",
        "Appearance.material requires X3DMaterialNode, got Box",
        "Appearance.textureTransform requires X3DTextureTransformNode, got Box"}) {
      CAPTURE(message);
      CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
        return issue.severity == Severity::Error && issue.message == message;
      }));
    }
  }
}
