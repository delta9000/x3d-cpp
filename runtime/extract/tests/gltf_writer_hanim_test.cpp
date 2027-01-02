#include "gltf_writer_test_detail.hpp"

using namespace x3d::test::gltf_writer_detail;

TEST_SUITE_BEGIN("gltf_writer_hanim");

namespace {
// Two joints in a chain with a v2 binding; vertex 4 has five influences and
// vertex 5 none.
const char *kHumanoid =
    "<HAnimHumanoid DEF='Hum' name='Performer' loa='2' version='2.1' translation='0 0.5 0' "
    "  jointBindingRotations='0 0 1 0.1'>"
    "<Coordinate DEF='Skin' containerField='skinCoord' "
    "  point='0 0 0 1 0 0 0 1 0 1 1 0 0 2 0 1 2 0'/>"
    "<HAnimJoint DEF='hip' containerField='joints' name='pelvis/main' center='0 1 0' "
    "  skinCoordIndex='0 1 4' skinCoordWeight='1 0.5 0.2'/>"
    "<HAnimJoint DEF='knee' containerField='joints' name='knee' center='0 0.5 0' "
    "  skinCoordIndex='1 2 3 4' skinCoordWeight='0.5 1 1 0.2'>"
    "  <HAnimDisplacer DEF='bulge' containerField='displacers' name='bulge' "
    "    coordIndex='2' displacements='0 0 0.5' weight='0.3'/></HAnimJoint>"
    "<HAnimJoint DEF='a' containerField='joints' skinCoordIndex='4' skinCoordWeight='0.2'/>"
    "<HAnimJoint DEF='b' containerField='joints' name='b' skinCoordIndex='4' skinCoordWeight='0.2'/>"
    "<HAnimJoint DEF='c' containerField='joints' name='c' skinCoordIndex='4' skinCoordWeight='0.2'/>"
    "<HAnimJoint USE='hip' containerField='skeleton'/>"
    "<Shape containerField='skin'><Appearance><Material/></Appearance>"
    "  <IndexedFaceSet coordIndex='0 1 3 2 -1 2 3 5 4 -1' solid='false'>"
    "  <Coordinate USE='Skin'/></IndexedFaceSet></Shape>";
} // namespace

TEST_CASE("glb: what the weights leave of a vertex goes to the skin's frame joint") {
  const Glb g = exportScene(
      "<HAnimHumanoid name='h'><Coordinate DEF='C' containerField='skinCoord' point='0 0 0 1 0 0 0 1 0'/>"
      "<HAnimJoint name='r' containerField='skeleton' skinCoordIndex='0 1 2' skinCoordWeight='1 0.25 0.5'/>"
      "<Shape containerField='skin'><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='C'/>"
      "</IndexedFaceSet></Shape></HAnimHumanoid>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &attributes = *json->member("meshes")->at(0).member("primitives")->at(0).member("attributes");
  const auto offset = [&](const char *name) {
    const auto accessor = static_cast<std::size_t>(attributes.member(name)->number);
    const auto view = static_cast<std::size_t>(json->member("accessors")->at(accessor).member("bufferView")->number);
    const auto *at = json->member("bufferViews")->at(view).member("byteOffset");
    return at ? static_cast<std::size_t>(at->number) : 0;
  };
  const auto joints = offset("JOINTS_0"), weights = offset("WEIGHTS_0");
  const float expected[3][2] = {{1, 0}, {0.25f, 0.75f}, {0.5f, 0.5f}};
  for (std::size_t v = 0; v < 3; ++v) {
    CAPTURE(v);
    CHECK(int(g.bin.at(joints + 4 * v)) == 1);
    CHECK(int(g.bin.at(joints + 4 * v + 1)) == 0);
    for (std::size_t k = 0; k < 2; ++k) {
      float w = -1;
      std::memcpy(&w, &g.bin.at(weights + 16 * v + 4 * k), sizeof w);
      CHECK(w == expected[v][k]);
    }
  }
}

TEST_CASE("glb: a skinned humanoid becomes a glTF skin") {
  const Glb g = exportScene(std::string(kHumanoid) + "</HAnimHumanoid>");
  CHECK(g.report.skins == 1);
  CHECK(g.report.staticSkins == 0);
  // Joint 0 is the humanoid's frame, then the five palette joints.
  const auto json = x3d::json::parseComplete(g.json);
  REQUIRE(json->member("nodes"));
  REQUIRE(json->member("skins"));
  const auto &nodes = json->member("nodes")->array();
  const auto *skin = &json->member("skins")->at(0);
  REQUIRE(skin->member("joints"));
  const auto &joints = skin->member("joints")->array();
  REQUIRE(skin->member("skeleton"));
  REQUIRE(joints.size() == 6);
  const auto root = static_cast<std::size_t>(skin->member("skeleton")->number);
  CHECK(joints[0].number == static_cast<double>(root));
  const auto *extras = nodes.at(root).member("extras");
  REQUIRE(extras);
  const auto *x3d = extras->member("x3d");
  REQUIRE(x3d);
  REQUIRE(x3d->member("format"));
  CHECK(x3d->member("format")->number == 1);
  const auto *identity = x3d->member("hanim");
  REQUIRE(identity);
  REQUIRE(identity->member("name"));
  REQUIRE(identity->member("loa"));
  REQUIRE(identity->member("version"));
  CHECK(identity->member("name")->str() == "Performer");
  CHECK(identity->member("loa")->number == 2);
  CHECK(identity->member("version")->str() == "2.1");
  const auto *jointNames = identity->member("jointNames");
  REQUIRE(jointNames);
  CHECK(jointNames->object().size() == 5);
  const std::vector<std::string> expected{"pelvis/main", "knee", "a", "b", "c"};
  for (std::size_t i = 1; i < joints.size(); ++i) {
    const auto index = static_cast<std::size_t>(joints[i].number);
    const auto *exportedName = nodes.at(index).member("name");
    const auto *mappedName = jointNames->member(std::to_string(index));
    REQUIRE(exportedName);
    REQUIRE(mappedName);
    CHECK(exportedName->str() == expected[i - 1]);
    CHECK(mappedName->str() == expected[i - 1]);
  }
  CHECK(has(g.json, "\"count\":6,\"type\":\"MAT4\""));
  // Five influences need two JOINTS/WEIGHTS sets.
  CHECK(has(g.json, "\"JOINTS_0\":"));
  CHECK(has(g.json, "\"JOINTS_1\":"));
  CHECK(has(g.json, "\"WEIGHTS_1\":"));
  CHECK(!has(g.json, "\"JOINTS_2\":"));
  CHECK(has(g.json, "\"componentType\":5121,\"count\":12,\"type\":\"VEC4\""));
  // The Joint displacer is a morph target at its current weight.
  CHECK(has(g.json, "\"weights\":[0.300000012]"));
  // The skinned mesh node is a root with no transform of its own.
  CHECK(has(g.json, "{\"mesh\":0,\"skin\":0,\"name\":\"Hum\"}"));
}

TEST_CASE("glb: bindings sharing a skin frame write one identity marker") {
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(
      std::string("<X3D profile='Full' version='4.0'><Scene>") + kHumanoid +
      "</HAnimHumanoid></Scene></X3D>", sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  auto first = session->extractor().item(snapshot.added.front());
  REQUIRE(first.skin);
  REQUIRE(first.skin->binding);
  auto second = first;
  auto binding = std::make_shared<x3d::runtime::hanim::SkinBinding>(*first.skin->binding);
  second.skin->binding = binding;
  sdk::GltfWriteReport report;
  SUBCASE("two palettes share the same frame node") {
    const auto glb = sdk::writeGlb({&first, &second}, {}, {}, &report);
    CHECK(report.skins == 2);
    const auto json = glb.substr(20, u32(glb, 12));
    CHECK(count(json, "\"hanim\"") == 1);
    const auto parsed = x3d::json::parseComplete(json);
    const auto &skins = parsed->member("skins")->array();
    REQUIRE(skins.size() == 2);
    CHECK(skins[0].member("skeleton")->number == skins[1].member("skeleton")->number);
  }
  SUBCASE("incomplete ancestor path uses the static mesh") {
    second.path = {first.path.back(), binding->humanoid};
    sdk::writeGlb({&second}, {}, {}, &report);
    CHECK(report.skins == 0);
    CHECK(report.staticSkins == 1);
  }
  SUBCASE("non-joint palette entry uses the static mesh") {
    binding->joints.front() = binding->humanoid;
    sdk::writeGlb({&second}, {}, {}, &report);
    CHECK(report.skins == 0);
    CHECK(report.staticSkins == 1);
  }
}

TEST_CASE("glb: joint interpolators, displacer weights and HAnimMotion animate") {
  const Glb g = exportScene(
      std::string(kHumanoid) +
      "<HAnimMotion DEF='Walk' containerField='motions' joints='knee' "
      "  channels='2 Zrotation Xposition' values='0 0  90 1  180 2' "
      "  frameDuration='0.5' loop='true'/>"
      "<HAnimMotion DEF='Off' containerField='motions' enabled='false' joints='knee' "
      "  channels='1 Xposition' values='0 1' frameDuration='0.5'/></HAnimHumanoid>"
      "<TimeSensor DEF='Clock' cycleInterval='2'/>"
      "<OrientationInterpolator DEF='Bend' key='0 1' keyValue='0 0 1 0 0 0 1 1'/>"
      "<ScalarInterpolator DEF='Puff' key='0 1' keyValue='0 1'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Bend' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Puff' toField='set_fraction'/>"
      "<ROUTE fromNode='Bend' fromField='value_changed' toNode='hip' toField='rotation'/>"
      "<ROUTE fromNode='Puff' fromField='value_changed' toNode='bulge' toField='weight'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.animations == 2);
  CHECK(g.report.skippedMotions == 1); // Off is disabled
  // The motion: frames 0, 1, 2 and a hold key, STEP, named by its DEF.
  CHECK(has(g.json, "\"name\":\"Walk\""));
  CHECK(count(g.json, "\"interpolation\":\"STEP\"") == 2); // translation, rotation
  CHECK(has(g.json, "\"count\":4,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1.5]"));
  // The clock: the hip rotation and the skin's displacer weights.
  CHECK(has(g.json, "\"name\":\"Clock\""));
  CHECK(count(g.json, "\"path\":\"weights\"") == 1);
  CHECK(count(g.json, "\"path\":\"rotation\"") == 2); // hip, knee
}

TEST_CASE("glb: an explicit endFrame zero exports only the first motion frame") {
  const Glb g = exportScene(std::string(kHumanoid) +
      "<HAnimMotion containerField='motions' joints='knee' channels='1 Xposition' "
      "values='4 10 20' endFrame='0' frameDuration='0.5'/>"
      "</HAnimHumanoid>");
  const auto doc = x3d::json::parseComplete(g.json);
  REQUIRE(g.report.animations == 1);
  const auto &samplers = doc->member("animations")->at(0).member("samplers")->array();
  REQUIRE(samplers.size() == 1);
  const auto positions = accessorRows(g, samplers.front().member("output")->number);
  REQUIRE(positions.size() == 2);
  CHECK(positions.at(0).at(0) == 4);
  CHECK(positions.at(1).at(0) == 4);
}

TEST_CASE("glb: descending motion starts at the authored startFrame") {
  const Glb g = exportScene(std::string(kHumanoid) +
      "<HAnimMotion containerField='motions' joints='knee' channels='1 Xposition' "
      "values='0 10 20' startFrame='2' endFrame='0' frameIncrement='-1' frameDuration='0.5'/>"
      "</HAnimHumanoid>");
  const auto doc = x3d::json::parseComplete(g.json);
  REQUIRE(g.report.animations == 1);
  const auto &samplers = doc->member("animations")->at(0).member("samplers")->array();
  REQUIRE(samplers.size() == 1);
  const auto positions = accessorRows(g, samplers.front().member("output")->number);
  REQUIRE(positions.size() == 4);
  CHECK(positions.at(0).at(0) == 20);
  CHECK(positions.at(1).at(0) == 10);
  CHECK(positions.at(2).at(0) == 0);
  CHECK(positions.at(3).at(0) == 0);
}

TEST_CASE("glb: a nonlooping motion with a large stride reaches the boundary pose") {
  const Glb g = exportScene(std::string(kHumanoid) +
      "<HAnimMotion containerField='motions' joints='knee' channels='1 Xposition' "
      "values='0 10 20' frameIndex='1' frameIncrement='2147483647' frameDuration='0.5'/>"
      "</HAnimHumanoid>");
  const auto doc = x3d::json::parseComplete(g.json);
  REQUIRE(g.report.animations == 1);
  const auto &samplers = doc->member("animations")->at(0).member("samplers")->array();
  REQUIRE(samplers.size() == 1);
  const auto positions = accessorRows(g, samplers.front().member("output")->number);
  REQUIRE(positions.size() == 3);
  CHECK(positions.at(0).at(0) == 10);
  CHECK(positions.at(1).at(0) == 20);
  CHECK(positions.at(2).at(0) == 20);
}

TEST_CASE("glb: Segment displacers become morph targets on the Segment's mesh") {
  const Glb g = exportScene(
      "<HAnimHumanoid name='H'><HAnimJoint DEF='j' containerField='skeleton' name='j'>"
      "<HAnimSegment DEF='seg' name='seg'>"
      "  <Coordinate DEF='P' containerField='coord' point='0 0 0 1 0 0 0 1 0'/>"
      "  <HAnimDisplacer DEF='d1' containerField='displacers' name='d1' coordIndex='2' "
      "    displacements='0 0 1' weight='0.25'/>"
      "  <HAnimDisplacer DEF='d2' containerField='displacers' name='d2' coordIndex='0' "
      "    displacements='1 0 0'/>"
      "  <Shape><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='P'/></IndexedFaceSet></Shape>"
      "  <Shape><Box/></Shape>"
      "</HAnimSegment></HAnimJoint></HAnimHumanoid>"
      "<TimeSensor DEF='Clock'/>"
      "<ScalarInterpolator DEF='W' key='0 1' keyValue='0 1'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='W' toField='set_fraction'/>"
      "<ROUTE fromNode='W' fromField='value_changed' toNode='d1' toField='weight'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.skippedAnimationChannels == 0);
  // Targets: no displacement, then each displacer at weight 1; the rest
  // weights reproduce the authored mesh.
  CHECK(has(g.json, "\"weights\":[0.75,0.25,0]"));
  CHECK(count(g.json, "\"path\":\"weights\"") == 1); // the Box is not displaced
  // Two keys x three weights.
  CHECK(has(g.json, "\"count\":6,\"type\":\"SCALAR\"}"));
}

TEST_CASE("glb: Site displacers (X3D 4.1) become morph targets on the Site's mesh") {
  const Glb g = exportScene(
      "<HAnimHumanoid name='H'><HAnimJoint DEF='j' containerField='skeleton' name='j'>"
      "<HAnimSite DEF='site' name='marker_pt'>"
      "  <Coordinate DEF='P' containerField='coord' point='0 0 0 1 0 0 0 1 0'/>"
      "  <HAnimDisplacer DEF='d1' containerField='displacers' name='d1' coordIndex='2' "
      "    displacements='0 0 1' weight='0.5'/>"
      "  <Shape><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='P'/></IndexedFaceSet></Shape>"
      "</HAnimSite></HAnimJoint></HAnimHumanoid>"
      "<TimeSensor DEF='Clock'/>"
      "<ScalarInterpolator DEF='W' key='0 1' keyValue='0 1'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='W' toField='set_fraction'/>"
      "<ROUTE fromNode='W' fromField='value_changed' toNode='d1' toField='weight'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(has(g.json, "\"weights\":[0.5,0.5]"));
  CHECK(count(g.json, "\"path\":\"weights\"") == 1);
}

TEST_SUITE_END();
