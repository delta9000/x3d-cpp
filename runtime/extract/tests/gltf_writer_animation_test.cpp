#include "gltf_writer_test_detail.hpp"

#include <cmath>

using namespace x3d::test::gltf_writer_detail;

TEST_SUITE_BEGIN("gltf_writer_animation");

TEST_CASE("glb: GeoViewpoint orientation and field of view animate") {
  const Glb g = exportScene(
      "<GeoViewpoint DEF='Survey' position='0 0 50' orientation='0 1 0 0.5'>"
      "  <GeoOrigin geoCoords='0 0 10' rotateYUp='true'/>"
      "</GeoViewpoint>"
      "<TimeSensor DEF='Clock' cycleInterval='2'/>"
      "<OrientationInterpolator DEF='Turn' key='0 1' keyValue='0 1 0 0.5, 0 1 0 1.5'/>"
      "<ScalarInterpolator DEF='Zoom' key='0 1' keyValue='0.00005 3.14158'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Turn' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Zoom' toField='set_fraction'/>"
      "<ROUTE fromNode='Turn' fromField='value_changed' toNode='Survey' toField='orientation'/>"
      "<ROUTE fromNode='Zoom' fromField='value_changed' toNode='Survey' toField='fieldOfView'/>");
  CHECK(g.report.animationChannels == 2);
  CHECK(g.report.pointerChannels == 1);
  CHECK(g.report.skippedAnimationRoutes == 0);
  const auto json = x3d::json::parseComplete(g.json);
  const auto &nodes = member(*json, "nodes").array();
  const auto &frame = nodes.at(0);
  CHECK(member(frame, "matrix").at(13).number == 40);
  const auto child = static_cast<std::size_t>(member(frame, "children").at(0).number);
  const auto &camera = nodes.at(child);
  CHECK(member(camera, "camera").number == 0);
  CHECK(member(camera, "rotation").at(1).number == doctest::Approx(std::sin(0.25)));
  CHECK(!camera.member("translation"));
  const auto &anim = member(*json, "animations").at(0);
  const auto &samplers = member(anim, "samplers").array();
  const auto &channels = member(anim, "channels").array();
  REQUIRE(channels.size() == 2);
  bool sawRotation = false, sawFov = false;
  for (const auto &ch : channels) {
    const auto &target = member(ch, "target");
    const auto &sampler = samplers.at(static_cast<std::size_t>(member(ch, "sampler").number));
    const auto values = accessorRows(g, member(sampler, "output").number);
    REQUIRE(values.size() == 2);
    if (member(target, "path").str() == "rotation") {
      sawRotation = true;
      CHECK(member(target, "node").number == child);
      CHECK(values.back().at(1) == doctest::Approx(std::sin(0.75)));
    } else {
      sawFov = true;
      const auto &pointer = member(member(target, "extensions"), "KHR_animation_pointer");
      CHECK(member(pointer, "pointer").str() == "/cameras/0/perspective/yfov");
      CHECK(values.front().at(0) == 0.00005f);
      CHECK(values.back().at(0) == 3.14158f);
    }
  }
  CHECK(sawRotation);
  CHECK(sawFov);
}

TEST_CASE("glb: geographic position animation is reported and retains the static camera") {
  const Glb g = exportScene(
      "<GeoViewpoint DEF='Survey' position='0 0 50'>"
      "<GeoOrigin geoCoords='0 0 10' rotateYUp='true'/></GeoViewpoint>"
      "<TimeSensor DEF='Clock'/><GeoPositionInterpolator DEF='Fly' key='0 1' "
      "keyValue='0 0 50, 1 0 50'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Fly' toField='set_fraction'/>"
      "<ROUTE fromNode='Fly' fromField='geovalue_changed' toNode='Survey' toField='set_position'/>");
  CHECK(g.report.skippedAnimationRoutes == 1);
  CHECK(g.report.animationChannels == 0);
  const auto json = x3d::json::parseComplete(g.json);
  const auto &camera = member(*json, "nodes").at(0);
  CHECK(member(camera, "matrix").at(13).number == 40);
}

namespace {
const char *kAnimated =
    "<Transform translation='10 0 0'>"
    "  <Transform DEF='Spin' translation='1 2 3' center='0 1 0'>"
    "    <Transform translation='0 0 1'><Shape DEF='A'><Box/></Shape></Transform>"
    "  </Transform></Transform>"
    "<Transform translation='-5 0 0'><Transform USE='Spin'/></Transform>"
    "<Shape DEF='Still'><Cone/></Shape>"
    "<TimeSensor DEF='Clock' cycleInterval='4' loop='true'/>"
    "<OrientationInterpolator DEF='Rot' key='0 0.5 1' "
    "  keyValue='0 1 0 0  0 1 0 3.14159265  0 1 0 0'/>"
    "<PositionInterpolator DEF='Pos' key='0 0.5 0.5 1' "
    "  keyValue='1 2 3  1 4 3  0 0 0  1 2 3'/>"
    "<ColorInterpolator DEF='Col' key='0 1' keyValue='1 0 0 0 1 0'/>"
    "<Material DEF='M'/>"
    "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Rot' toField='set_fraction'/>"
    "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Pos' toField='set_fraction'/>"
    "<ROUTE fromNode='Rot' fromField='value_changed' toNode='Spin' toField='set_rotation'/>"
    "<ROUTE fromNode='Pos' fromField='value_changed' toNode='Spin' toField='translation'/>"
    "<ROUTE fromNode='Col' fromField='value_changed' toNode='M' toField='diffuseColor'/>";

// The floats of the accessor with index `accessor`, read through the JSON by
// position: accessors are written in order, each over its own buffer view.
std::vector<float> floatsAt(const Glb &g, std::size_t byteOffset, std::size_t n) {
  std::vector<float> out(n);
  REQUIRE(byteOffset + n * 4 <= g.bin.size());
  std::memcpy(out.data(), g.bin.data() + byteOffset, n * 4);
  return out;
}
} // namespace

TEST_CASE("glb: an interpolator-driven Transform becomes an animated node") {
  const Glb g = exportScene(kAnimated);
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 4); // rotation + translation, two placements
  CHECK(g.report.skippedAnimationRoutes == 0);
  // The ColorInterpolator drives a Material no exported shape uses.
  CHECK(g.report.skippedAnimationChannels == 1);
  CHECK(g.report.nodes == 3);

  // The plain Transform above Spin is a matrix node; Spin is TRS with the
  // centre folded into the translation and undone by a child.
  CHECK(has(g.json, "{\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,10,0,0,1],\"children\":[1]}"));
  CHECK(count(g.json, "{\"name\":\"Spin\",\"translation\":[1,3,3],"
                      "\"rotation\":[0,0,0,1],\"scale\":[1,1,1],\"children\":[") == 2);
  CHECK(count(g.json, "{\"translation\":[0,-1,0],\"children\":[") == 2);
  // The shape below keeps the plain Transform between it and Spin.
  CHECK(count(g.json, "\"name\":\"A\",\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,1,1]") == 2);
  // The unanimated shape is still a root with no parent.
  CHECK(has(g.json, "\"name\":\"Still\"}"));

  CHECK(has(g.json, "\"animations\":[{\"name\":\"Clock\",\"channels\":["));
  CHECK(count(g.json, "\"path\":\"rotation\"") == 2);
  CHECK(count(g.json, "\"path\":\"translation\"") == 2);
  CHECK(count(g.json, "\"interpolation\":\"LINEAR\"") == 2);
  // Sample data is not vertex data: its buffer views carry no target.
  CHECK(count(g.json, "\"type\":\"SCALAR\",\"min\":[0],\"max\":[4]") == 2);

  // The samples are the last four views: translation times, translation
  // values, rotation times, rotation values.
  const std::size_t rotT = 3 * 4, rotV = 3 * 16, posT = 4 * 4, posV = 4 * 12;
  const std::size_t end = g.bin.size() - rotV - rotT;
  const auto times = floatsAt(g, end - posV - posT, 4);
  CHECK(times[0] == 0.0f);
  CHECK(times[1] == 2.0f);          // key 0.5 x cycleInterval 4
  CHECK(times[2] > 2.0f);           // the repeated key, nudged forward
  CHECK(times[2] < 2.0001f);
  CHECK(times[3] == 4.0f);
  const auto positions = floatsAt(g, end - posV, 12);
  CHECK(positions[1] == 3.0f);      // y: 2 + centre 1
  CHECK(positions[4] == 5.0f);
  CHECK(positions[7] == 1.0f);      // 0 + centre 1
  const auto quats = floatsAt(g, g.bin.size() - rotV, 12);
  CHECK(quats[3] == doctest::Approx(1.0f));  // no rotation
  CHECK(std::fabs(quats[5]) == doctest::Approx(1.0f)); // half turn about Y
  CHECK(quats[7] == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(quats[11] == doctest::Approx(1.0f));
  (void)rotT;
}

TEST_CASE("glb: scaleOrientation on an animated Transform uses helper nodes") {
  const Glb g = exportScene(
      "<Transform DEF='Arm' scaleOrientation='0 0 1 0.5' scale='1 3 1' center='1 0 0'>"
      "  <Shape><Sphere/></Shape></Transform>"
      "<PositionInterpolator DEF='Scl' key='0 1' keyValue='1 3 1  2 1 2'/>"
      "<ROUTE fromNode='Scl' fromField='value_changed' toNode='Arm' toField='scale'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 1);
  // trs { T + C, R } -> scale { SR, S } -> tail { SR^-1(-C), SR^-1 } -> mesh
  CHECK(has(g.json, "{\"name\":\"Arm\",\"translation\":[1,0,0],"
                    "\"rotation\":[0,0,0,1],\"children\":[1]}"));
  CHECK(has(g.json, "{\"rotation\":[0,0,0.247403959,0.968912422],"
                    "\"scale\":[1,3,1],\"children\":[2]}"));
  CHECK(has(g.json, "{\"translation\":[-0.87758255,0.47942555,0],"
                    "\"rotation\":[0,0,-0.247403959,0.968912422],\"children\":[3]}"));
  // The scale channel aims at the node that carries the scale.
  CHECK(has(g.json, "\"target\":{\"node\":1,\"path\":\"scale\"}"));
  // No TimeSensor: an unnamed animation one second long.
  CHECK(has(g.json, "\"animations\":[{\"channels\":["));
  CHECK(has(g.json, "\"max\":[1]"));
}

TEST_CASE("glb: animation that cannot be exported is counted, not written") {
  const Glb g = exportScene(
      "<Transform DEF='Hidden'/><Shape><Box/></Shape>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 1 1 1'/>"
      "<PositionInterpolator DEF='Bad' key='0 1' keyValue='0 0 0'/>"
      "<Transform DEF='T'><Shape><Cone/></Shape></Transform>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Hidden' toField='translation'/>"
      "<ROUTE fromNode='Bad' fromField='value_changed' toNode='T' toField='translation'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='T' toField='bboxCenter'/>");
  CHECK(g.report.animations == 0);
  CHECK(g.report.skippedAnimationChannels == 1); // Hidden has no shape under it
  CHECK(g.report.skippedAnimationRoutes == 2);   // short keyValue; bboxCenter
  // The report counts and names the same things.
  CHECK(g.report.skippedChannelTargets.size() == 1);
  CHECK(g.report.skippedRouteNodes.size() == 2);
  CHECK(!has(g.json, "\"animations\""));
  CHECK(!has(g.json, "\"children\""));
}

TEST_CASE("glb: cameras and lights ride animated Transforms") {
  const Glb g = exportScene(
      "<Transform translation='0 5 0'>"
      "  <Transform DEF='Arm' translation='1 0 0'>"
      "    <Transform translation='0 0 2'>"
      "      <Viewpoint DEF='Cam' position='0 0 3'/>"
      "      <SpotLight DEF='Lamp' location='0 1 0' direction='0 -1 0'/>"
      "    </Transform>"
      "    <DirectionalLight direction='1 0 0'/>"
      "  </Transform></Transform>"
      "<PointLight DEF='Fixed' location='7 0 0'/>"
      "<Shape><Box/></Shape>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='1 0 0 4 0 0'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Arm' toField='translation'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 1);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.cameras == 1);
  CHECK(g.report.lights == 3);
  // The camera is a child of Arm carrying what lies between: the plain
  // Transform and its own position.
  CHECK(has(g.json, "{\"camera\":0,\"name\":\"Cam\","
                    "\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,5,1]}"));
  // The spot light keeps its local placement under a node for the plain
  // Transform; the directional light hangs straight off Arm.
  CHECK(has(g.json, "{\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,2,1],\"children\":["));
  CHECK(has(g.json, "\"name\":\"Lamp\",\"translation\":[0,1,0],\"rotation\":["));
  // The light outside the animated branch is still a world-space root.
  CHECK(has(g.json, "{\"extensions\":{\"KHR_lights_punctual\":{\"light\":2}},"
                    "\"translation\":[7,0,0]}"));
  // Arm has three children (camera, lamp frame, directional light) besides
  // nothing else: no shape sits under it.
  CHECK(has(g.json, "{\"name\":\"Arm\",\"translation\":[1,0,0],\"rotation\":[0,0,0,1],"
                    "\"scale\":[1,1,1],\"children\":["));
}

TEST_CASE("glb: a Viewpoint's pose and a light's location animate") {
  const Glb g = exportScene(
      "<Transform translation='0 0 -4'>"
      "  <Viewpoint DEF='Fly' position='0 1 0' orientation='0 1 0 1.5707963'/>"
      "  <PointLight DEF='Bulb' location='0 2 0'/>"
      "</Transform>"
      "<OrthoViewpoint DEF='Still'/>"
      "<SpotLight DEF='Aim'/>"
      "<Shape><Box/></Shape>"
      "<TimeSensor DEF='Tour' cycleInterval='10'/>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='0 1 0 0 1 9'/>"
      "<OrientationInterpolator DEF='O' key='0 1' keyValue='0 1 0 0 0 1 0 1'/>"
      "<ROUTE fromNode='Tour' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
      "<ROUTE fromNode='Tour' fromField='fraction_changed' toNode='O' toField='set_fraction'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Fly' toField='set_position'/>"
      "<ROUTE fromNode='O' fromField='value_changed' toNode='Fly' toField='set_orientation'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Bulb' toField='location'/>"
      // No glTF property: a light's attenuation.
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Aim' toField='attenuation'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 3);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.skippedAnimationRoutes == 1);
  CHECK(has(g.json, "\"animations\":[{\"name\":\"Tour\""));
  // Both sit under one-off nodes for the enclosing Transform, as TRS nodes.
  CHECK(count(g.json, "{\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,-4,1],\"children\":[") == 2);
  CHECK(has(g.json, "\"name\":\"Fly\",\"translation\":[0,1,0],\"rotation\":[0,0.70710"));
  CHECK(has(g.json, "\"name\":\"Bulb\",\"translation\":[0,2,0]}"));
  CHECK(count(g.json, "\"path\":\"translation\"") == 2);
  CHECK(count(g.json, "\"path\":\"rotation\"") == 1);
  // The untouched viewpoint and light stay plain roots.
  CHECK(has(g.json, "\"name\":\"Still\",\"matrix\":["));
}

TEST_CASE("glb: material colours and transparency animate through pointers") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material DEF='M' diffuseColor='1 0 0' transparency='0'/>"
      "</Appearance><Box/></Shape>"
      // Same values, not animated: stays a separate glTF material.
      "<Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance><Sphere/></Shape>"
      "<TimeSensor DEF='Fade' cycleInterval='2'/>"
      "<ColorInterpolator DEF='C' key='0 1' keyValue='1 0 0 0 0 1'/>"
      "<ScalarInterpolator DEF='T' key='0 0.5 1' keyValue='0 0.5 1'/>"
      "<ScalarInterpolator DEF='E' key='0 1' keyValue='0 1'/>"
      "<ROUTE fromNode='Fade' fromField='fraction_changed' toNode='C' toField='set_fraction'/>"
      "<ROUTE fromNode='Fade' fromField='fraction_changed' toNode='T' toField='set_fraction'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='M' toField='diffuseColor'/>"
      "<ROUTE fromNode='T' fromField='value_changed' toNode='M' toField='transparency'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='M' toField='emissiveColor'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.materials == 2);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.skippedAnimationRoutes == 0);
  // Colour and transparency share baseColorFactor: one VEC4 channel.
  CHECK(g.report.pointerChannels == 2);
  CHECK(has(g.json, "\"extensionsUsed\":[\"KHR_animation_pointer\"]"));
  CHECK(has(g.json, "\"pointer\":\"/materials/0/pbrMetallicRoughness/baseColorFactor\""));
  CHECK(has(g.json, "\"pointer\":\"/materials/0/emissiveFactor\""));
  // The animated material blends and writes its (black) emissive factor.
  CHECK(has(g.json, "\"emissiveFactor\":[0,0,0],\"alphaMode\":\"BLEND\""));
  // HSV colours are densified: 8 steps per key interval; the transparency
  // keys (0, 1, 2 s) fall on that grid, so 9 samples over 2 s.
  CHECK(has(g.json, "\"count\":9,\"type\":\"SCALAR\",\"min\":[0],\"max\":[2]"));
  CHECK(has(g.json, "\"count\":9,\"type\":\"VEC4\""));

  // The VEC4 output is the first sampler's: red opaque, through magenta
  // (HSV), to blue fully transparent.
  const std::size_t times = 9 * 4;
  const std::size_t vec4 = 9 * 16, vec3 = 9 * 12;
  const auto v = floatsAt(g, g.bin.size() - vec3 - times - vec4, 36);
  CHECK(v[0] == 1.0f);
  CHECK(v[2] == 0.0f);
  CHECK(v[3] == 1.0f);
  CHECK(v[16] == doctest::Approx(1.0f)); // middle sample: magenta, half alpha
  CHECK(v[18] == doctest::Approx(1.0f));
  CHECK(v[19] == doctest::Approx(0.5f));
  CHECK(v[34] == 1.0f);
  CHECK(v[35] == 0.0f);
}

TEST_CASE("glb: physical material, light and camera properties animate") {
  const Glb g = exportScene(
      "<Shape><Appearance><PhysicalMaterial DEF='P' metallic='0' roughness='1'/>"
      "</Appearance><Box/></Shape>"
      "<SpotLight DEF='S' beamWidth='0.2' cutOffAngle='0.5' radius='10'/>"
      "<DirectionalLight DEF='D'/>"
      "<Viewpoint DEF='V'/>"
      "<TimeSensor DEF='Clock' cycleInterval='4'/>"
      "<ScalarInterpolator DEF='A' key='0 1' keyValue='0 1'/>"
      "<ScalarInterpolator DEF='Cone' key='0 1' keyValue='0.5 2'/>"
      "<ColorInterpolator DEF='Col' key='0 1' keyValue='1 1 1 1 0 0'/>"
      "<PositionInterpolator DEF='Dir' key='0 1' keyValue='0 0 -1 1 0 0'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='A' toField='set_fraction'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='P' toField='metallic'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='P' toField='roughness'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='S' toField='intensity'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='S' toField='radius'/>"
      "<ROUTE fromNode='Cone' fromField='value_changed' toNode='S' toField='cutOffAngle'/>"
      "<ROUTE fromNode='Col' fromField='value_changed' toNode='S' toField='color'/>"
      "<ROUTE fromNode='Dir' fromField='value_changed' toNode='D' toField='direction'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='V' toField='fieldOfView'/>");
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(has(g.json, "/materials/0/pbrMetallicRoughness/metallicFactor"));
  CHECK(has(g.json, "/materials/0/pbrMetallicRoughness/roughnessFactor"));
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/intensity"));
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/range"));
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/color"));
  // A moving cutoff clamps the beam width with it: both cone angles move.
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/spot/innerConeAngle"));
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/spot/outerConeAngle"));
  CHECK(has(g.json, "\"pointer\":\"/cameras/0/perspective/yfov\""));
  // The directional light's direction turns its node.
  CHECK(count(g.json, "\"path\":\"rotation\"") == 1);
  CHECK(g.report.pointerChannels == 8);
  CHECK(g.report.animationChannels == 9);
}

TEST_CASE("glb: an animated centre and scaleOrientation move the helper nodes") {
  const Glb g = exportScene(
      "<Transform DEF='Pivot'><Shape><Box/></Shape></Transform>"
      "<PositionInterpolator DEF='C' key='0 1' keyValue='0 0 0 0 2 0'/>"
      "<OrientationInterpolator DEF='SO' key='0 1' keyValue='0 0 1 0 0 0 1 1'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='Pivot' toField='center'/>"
      "<ROUTE fromNode='SO' fromField='value_changed' toNode='Pivot' toField='scaleOrientation'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.skippedAnimationChannels == 0);
  // Zero at export time, but animated: trs -> scale -> tail helpers exist.
  CHECK(has(g.json, "{\"name\":\"Pivot\",\"translation\":[0,0,0],"
                    "\"rotation\":[0,0,0,1],\"children\":[1]}"));
  // trs translation (T + C), scale rotation (SR), tail rotation (SR^-1) and
  // tail translation (SR^-1(-C)).
  CHECK(g.report.animationChannels == 4);
  CHECK(has(g.json, "\"target\":{\"node\":0,\"path\":\"translation\"}"));
  CHECK(has(g.json, "\"target\":{\"node\":1,\"path\":\"rotation\"}"));
  CHECK(has(g.json, "\"target\":{\"node\":2,\"path\":\"rotation\"}"));
  CHECK(has(g.json, "\"target\":{\"node\":2,\"path\":\"translation\"}"));
  // The tail translation is a rotated vector, so it is densified.
  CHECK(has(g.json, "\"count\":9,\"type\":\"VEC3\""));
}

TEST_CASE("glb: spline and squad interpolators are sampled") {
  const Glb g = exportScene(
      "<Transform DEF='Path'><Shape><Box/></Shape></Transform>"
      "<SplinePositionInterpolator DEF='S' key='0 0.5 1' keyValue='0 0 0 1 1 0 2 0 0'/>"
      "<SquadOrientationInterpolator DEF='Q' key='0 0.5 1' "
      "  keyValue='0 1 0 0 0 1 0 1 0 1 0 2'/>"
      "<ROUTE fromNode='S' fromField='value_changed' toNode='Path' toField='translation'/>"
      "<ROUTE fromNode='Q' fromField='value_changed' toNode='Path' toField='rotation'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.animationChannels == 2);
  // Two key intervals of 8 steps each, plus the last key.
  CHECK(count(g.json, "\"count\":17,\"type\":\"SCALAR\"") == 2);
}

TEST_CASE("glb: a colour animation on a shape with vertex colours is skipped") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material DEF='M'/></Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "<Color color='1 0 0 0 1 0 0 0 1'/></IndexedFaceSet></Shape>"
      "<ColorInterpolator DEF='C' key='0 1' keyValue='1 0 0 0 1 0'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='M' toField='diffuseColor'/>");
  CHECK(g.report.animations == 0);
  CHECK(g.report.skippedAnimationChannels == 1);
}

TEST_CASE("glb: NURBS curve interpolators are sampled along the curve") {
  const Glb g = exportScene(
      "<Transform DEF='Car'><Shape><Box/></Shape></Transform>"
      "<NurbsPositionInterpolator DEF='N' order='3'>"
      "  <Coordinate containerField='controlPoint' point='0 0 0 1 2 0 2 0 0'/>"
      "</NurbsPositionInterpolator>"
      "<NurbsOrientationInterpolator DEF='O' order='3'>"
      "  <Coordinate containerField='controlPoint' point='0 0 0 1 2 0 2 0 0'/>"
      "</NurbsOrientationInterpolator>"
      "<ROUTE fromNode='N' fromField='value_changed' toNode='Car' toField='translation'/>"
      "<ROUTE fromNode='O' fromField='value_changed' toNode='Car' toField='rotation'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.animationChannels == 2);
  CHECK(count(g.json, "\"count\":65,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1]") == 2);
  // The curve starts at its first control point and ends at its last.
  CHECK(has(g.json, "\"count\":65,\"type\":\"VEC3\""));
}

TEST_CASE("glb: a GeoPositionInterpolator's local position is sampled") {
  const Glb g = exportScene(
      "<Transform DEF='Plane'><Shape><Box/></Shape></Transform>"
      "<GeoPositionInterpolator DEF='G' geoSystem='\"GD\" \"WE\"' key='0 1' "
      "  keyValue='0 0 0 0 1 0'/>"
      "<ROUTE fromNode='G' fromField='value_changed' toNode='Plane' toField='translation'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.animationChannels == 1);
  CHECK(has(g.json, "\"count\":9,\"type\":\"SCALAR\""));
}

TEST_CASE("glb: ROUTEs inside PROTO instances are exported") {
  const Glb g = exportScene(
      "<ProtoDeclare name='Spinner'><ProtoBody><Group>"
      "  <Transform DEF='Arm'><Shape><Box/></Shape></Transform>"
      "  <TimeSensor DEF='Clock' cycleInterval='4' loop='true'/>"
      "  <PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 1 0 0'/>"
      "  <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
      "  <ROUTE fromNode='P' fromField='value_changed' toNode='Arm' toField='translation'/>"
      "</Group></ProtoBody></ProtoDeclare>"
      "<ProtoInstance name='Spinner'/>"
      "<Transform translation='5 0 0'><ProtoInstance name='Spinner'/></Transform>");
  CHECK(g.report.animations == 2);
  CHECK(g.report.animationChannels == 2);
  CHECK(count(g.json, "\"max\":[4]") == 2);
}

TEST_CASE("glb: a ROUTE to a PROTO interface field follows its IS connection") {
  const Glb g = exportScene(
      "<ProtoDeclare name='Mover'><ProtoInterface>"
      "  <field name='place' type='SFVec3f' accessType='inputOutput' value='0 0 0'/>"
      "  <field name='fraction' type='SFFloat' accessType='inputOnly'/>"
      "</ProtoInterface><ProtoBody><Transform>"
      "  <IS><connect nodeField='translation' protoField='place'/></IS>"
      "  <Transform DEF='Inner'><Shape><Box/></Shape></Transform>"
      "  <PositionInterpolator DEF='In' key='0 1' keyValue='0 0 0 0 1 0' containerField='metadata'/>"
      "</Transform><PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 0 1 0'>"
      "  <IS><connect nodeField='set_fraction' protoField='fraction'/></IS></PositionInterpolator>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Inner' toField='translation'/>"
      "</ProtoBody></ProtoDeclare>"
      "<ProtoInstance DEF='M' name='Mover'/><TimeSensor DEF='Clock' cycleInterval='3'/>"
      "<PositionInterpolator DEF='Q' key='0 1' keyValue='0 0 0 1 0 0'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Q' toField='set_fraction'/>"
      "<ROUTE fromNode='Q' fromField='value_changed' toNode='M' toField='set_place'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='M' toField='fraction'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 2);
  CHECK(count(g.json, "\"max\":[3]") == 2);
}

TEST_CASE("glb: an interpolator driven by something other than a TimeSensor is counted") {
  const Glb g = exportScene(
      "<TimeSensor DEF='Clock'/><EaseInEaseOut DEF='E' key='0 1' easeInEaseOut='0 0.4 0.4 0'/>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 1 0 0'/>"
      "<Transform DEF='T'><Shape><Box/></Shape></Transform>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='E' toField='set_fraction'/>"
      "<ROUTE fromNode='E' fromField='modifiedFraction_changed' toNode='P' toField='set_fraction'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='T' toField='translation'/>");
  CHECK(g.report.animations == 0);
  CHECK(g.report.skippedAnimationRoutes == 1);
}

TEST_CASE("glb: ROUTEs inside a loaded Inline are exported") {
  const sdk::InlineResolver resolve = [](const auto &, const auto &) {
    return std::make_shared<sdk::Scene>(
        sdk::parseDocument("<X3D profile='Full' version='4.0'><Scene>"
                           "<Transform DEF='Arm'><Shape><Box/></Shape></Transform>"
                           "<TimeSensor DEF='Clock' cycleInterval='4'/>"
                           "<PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 1 0 0'/>"
                           "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
                           "<ROUTE fromNode='P' fromField='value_changed' toNode='Arm' toField='translation'/>"
                           "</Scene></X3D>",
                           sdk::Encoding::XML)
            .scene);
  };
  sdk::X3DDocument doc = sdk::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Inline url='\"arm.x3d\"'/></Scene></X3D>",
      sdk::Encoding::XML, "", {}, resolve);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  sdk::SceneExtractor ex(ctx, doc.scene);
  sdk::GltfWriteReport report;
  sdk::writeGlb(ex, ex.fullSnapshot().added, {}, &report);
  CHECK(report.animations == 1);
  CHECK(report.animationChannels == 1);
}

namespace {
// `scale` of Grow goes from its authored value to 2 2 2.
std::string growing(const std::string &body, const std::string &from = "0 0 0") {
  return body + "<TimeSensor DEF='Clock'/><PositionInterpolator DEF='P' key='0 1' keyValue='" +
         from + " 2 2 2'/>"
         "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
         "<ROUTE fromNode='P' fromField='value_changed' toNode='Grow' toField='scale'/>";
}
} // namespace

TEST_CASE("glb: a shape that an animation grows from zero scale is exported") {
  const Glb g = exportScene(growing(
      "<Shape DEF='Shown'><Cone/></Shape><Transform translation='10 0 0'>"
      "<Transform DEF='Grow' translation='1 2 3' scale='0 0 0'>"
      "<Transform translation='0 0 1'><Shape DEF='A'><Box/></Shape></Transform>"
      "</Transform></Transform>"));
  CHECK(g.report.animationChannels == 1);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.nodes == 2);
  CHECK(has(g.json, "{\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,10,0,0,1],\"children\":["));
  // Hidden until it grows; the shape below keeps its own size and place.
  CHECK(has(g.json, "{\"name\":\"Grow\",\"translation\":[1,2,3],\"rotation\":[0,0,0,1],"
                    "\"scale\":[0,0,0],\"children\":["));
  CHECK(has(g.json, "\"name\":\"A\",\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,1,1]"));
  CHECK(!has(g.json, "nan"));
  CHECK(!has(g.json, "inf"));
}

TEST_CASE("glb: a zero scale grows about its centre and along its scaleOrientation") {
  // The placement below the animated node is the one a scale of 1 there would have.
  const auto scene = [](const char *scale) {
    return growing(std::string("<Transform DEF='Grow' center='1 0 0' scaleOrientation='0 0 1 0.5' "
                               "scale='") + scale +
                   "'><Shape DEF='A'><Box/></Shape>"
                   "<PointLight DEF='L' location='0 1 0'/></Transform>");
  };
  const Glb hidden = exportScene(scene("2 0 2"));
  const Glb shown = exportScene(scene("2 1 2"));
  CHECK(hidden.report.animationChannels == 1);
  CHECK(hidden.report.lights == shown.report.lights);
  std::string expected = shown.json;
  const std::string one = "\"scale\":[2,1,2]", zero = "\"scale\":[2,0,2]";
  REQUIRE(count(expected, one) == 1);
  expected.replace(expected.find(one), one.size(), zero);
  CHECK(hidden.json == expected);
}

TEST_CASE("glb: a zero scale that no animation grows still hides its shapes") {
  const Glb g = exportScene(growing(
      "<Shape DEF='Mesh'><Box/></Shape>"
      "<Transform scale='0 0 0'><Shape DEF='Never'><Sphere/></Shape></Transform>"
      "<Transform DEF='Grow' scale='0 0 0'>"
      "<Shape USE='Mesh'/>"
      "<Transform scale='1 0 1'><Shape DEF='Flat'><Cone/></Shape></Transform></Transform>"));
  CHECK(g.report.nodes == 2); // Mesh by itself and in Grow
  CHECK(!has(g.json, "Never"));
  CHECK(!has(g.json, "Flat"));
  CHECK(g.report.skippedAnimationChannels == 0);
}

TEST_SUITE_END();
