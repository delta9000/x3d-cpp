#include "validate_test_detail.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimSegment.hpp"
#include "x3d/nodes/MetadataString.hpp"

#include <algorithm>
#include <memory>
#include <string>
#include <string_view>

using namespace validate_test_detail;

TEST_SUITE_BEGIN("validate_hanim");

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
  CHECK(bare(diags.front().message) == "HAnimHumanoid 'New': non-standard site name 'custom'");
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
    CHECK(bare(issue.message) == "HAnimJoint must be a child of HAnimJoint or in HAnimHumanoid.skeleton");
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
    CHECK(bare(issue.message) == "HAnimJoint must be a child of HAnimJoint or in HAnimHumanoid.skeleton");

  const auto values = only(invalid, Category::Value);
  REQUIRE(values.size() == 4);
  for (const auto *field : {"llimit", "ulimit", "stiffness"}) {
    const std::string prefix = std::string("HAnimJoint.") + field;
    CHECK(std::ranges::any_of(values, [&](const auto &issue) { return issue.message.starts_with(prefix); }));
  }
  CHECK(std::ranges::any_of(values, [](const auto &issue) {
    return bare(issue.message) == "HAnimJoint.children requires HAnimJoint or HAnimSegment";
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
    CHECK(bare(issue.message) == "HAnimJoint.skinCoordWeight requires values in [0, 1]");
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
    return bare(issue.message) == "X3D 4.0 requires HAnimHumanoid.version 2.0";
  }));
  for (const auto *field : {"skeleton", "joints", "segments", "sites", "viewpoints", "motions"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) {
      return bare(issue.message) == std::string("HAnimHumanoid.") + field + " cannot reference Group";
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
           "HAnimHumanoid.jointBindingPositions requires one value or one per joint (0), got 2",
           "HAnimHumanoid.skinBindingNormals cannot reference Coordinate",
           "HAnimHumanoid.skinCoord cannot reference Normal",
           "HAnimHumanoid.skin cannot reference WorldInfo"})
    CHECK(std::ranges::any_of(issues, [&](const auto &issue) { return bare(issue.message) == message; }));
  const auto ranges = only(doc, Category::Range);
  CHECK(std::ranges::any_of(ranges, [](const auto &issue) {
    return bare(issue.message) == "HAnimHumanoid.jointBindingScales requires positive finite scale components";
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
           bare(issue.message) == "HAnimDisplacer.coordIndex requires nonnegative indices";
  }));
  for (const auto *field : {"HAnimSegment.mass", "HAnimSegment.momentsOfInertia"})
    CHECK(std::ranges::any_of(ranges, [&](const auto &issue) { return issue.message.starts_with(field); }));
  const auto issues = only(doc, Category::Value);
  REQUIRE(issues.size() == 2);
  for (const auto &issue : issues) CHECK(issue.severity == Severity::Error);
  CHECK(bare(issues[0].message) == "HAnimSegment.momentsOfInertia requires nine values, got 0");
  CHECK(bare(issues[1].message) == "HAnimSegment.momentsOfInertia requires nine values, got 8");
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

TEST_SUITE_END();
