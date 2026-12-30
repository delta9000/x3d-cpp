#include "validate_test_detail.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>
#include <utility>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_motion");

TEST_CASE("validate checks authored interpolator cardinality from X3D 4.0 on") {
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
    for (const std::string version : {"4.0", "4.1"}) {
    CAPTURE(version);
    const auto diagnostics = [&](std::string_view attributes) {
      const std::string xml = "<X3D version=\"" + version + "\" profile=\"Full\"><Scene><" +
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
        CHECK(bare(issues.front().message) == std::string(spline.node) +
              ".keyValue requires exactly one value per key, got 3 keys and 1 value");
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
    CHECK(only(doc(node(type, keys)), Category::ProfileLimit).empty());
    const auto overflow = doc(node(type, keys + "1000"));
    const auto issues = only(overflow, Category::ProfileLimit);
    REQUIRE(issues.size() == 1);
    CHECK(bare(issues.front().message) == std::string(type) + ".key allows at most 1,000 key-value pairs in Full");
    sdk::ValidateOptions options;
    options.profile = false;
    CHECK(sdk::validate(overflow, options).diagnostics.empty());
  }
  for (const std::string_view type : {"SplinePositionInterpolator", "SplinePositionInterpolator2D",
      "SplineScalarInterpolator", "SquadOrientationInterpolator", "EaseInEaseOut"})
    CHECK(only(doc(node(type, keys + "1000")), Category::ProfileLimit).empty());
  std::string splineValues;
  std::string squadValues;
  for (int i = 0; i <= 1000; ++i) {
    splineValues += "0 ";
    squadValues += "0 1 0 0 ";
  }
  CHECK(only(doc("<SplineScalarInterpolator key='" + keys + "1000' keyValue='" +
      splineValues + "'/>"), Category::ProfileLimit).empty());
  CHECK(only(doc("<SquadOrientationInterpolator key='" + keys + "1000' keyValue='" +
      squadValues + "'/>"), Category::ProfileLimit).empty());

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
  REQUIRE(only(doc(declaration), Category::ProfileLimit).size() == 1);
  const auto inlineDoc = sdk::parseDocument(
      R"(<X3D version='4.0' profile='Full'><Scene><Inline url='"cap.x3d"'/></Scene></X3D>)",
      sdk::Encoding::XML, "", {}, [&](const auto &, const auto &) {
        auto child = doc(declaration);
        return std::make_shared<sdk::Scene>(std::move(child.scene));
      });
  REQUIRE(inlineDoc.scene.expandedInlineScenes.size() == 1);
  CHECK(only(inlineDoc, Category::ProfileLimit).size() == 1);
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
      CHECK(only(scene(keys), Category::ProfileLimit).empty());
      const auto over = only(scene(keys + "1000"), Category::ProfileLimit);
      if (type == "CoordinateInterpolator2D") {
        CHECK(over.empty());
      } else {
        REQUIRE(over.size() == 1);
        const std::string unit = profile == "MedicalInterchange" ? "values" : "key-value pairs";
        CHECK(bare(over.front().message).ends_with("1,000 " + unit + " in " + std::string(profile)));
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
    CHECK(sdk::validate(scene()).diagnostics.empty());
    values += c.tuple;
    values += c.tuple;
    const auto overflow = scene();
    const auto issues = only(overflow, Category::ProfileLimit);
    if (c.units.empty()) {
      CHECK(issues.empty());
    } else {
      REQUIRE(issues.size() == 1);
      CHECK(bare(issues.front().message) == std::string(c.type) + ".keyValue allows at most 15,000 " +
          std::string(c.units) + " in " + std::string(c.profile));
      sdk::ValidateOptions options;
      options.profile = false;
      CHECK(sdk::validate(overflow, options).diagnostics.empty());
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
  CHECK(bare(issues[0].message) == "NormalInterpolator.keyValue requires unit-length normals");
  CHECK(bare(issues[1].message) == bare(issues[0].message));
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
  CHECK(issues.front().message ==
        "PositionInterpolator.keyValue requires exactly one value per key, got 2 keys and 1 value (in PROTO 'Example', line 1)");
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
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) { return bare(issue.message) == expected; }));
}

TEST_CASE("validate rejects a zero SliderJoint axis") {
  const auto doc = parse(
      R"(<X3D version='4.0' profile='Full'><Scene><RigidBodyCollection>)"
      R"(<SliderJoint/><SliderJoint axis='1 0 0'/><SliderJoint axis='0 0 0'/>)"
      R"(</RigidBodyCollection></Scene></X3D>)");
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 1);
  CHECK(issues.front().severity == Severity::Error);
  CHECK(bare(issues.front().message) == "SliderJoint.axis must be nonzero");
}

TEST_SUITE_END();
