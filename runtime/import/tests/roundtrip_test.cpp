// roundtrip_test.cpp — the import oracle for the built-in glTF backend:
// X3D -> glb (the SDK's exporter) -> importFile -> X3D, compared frame by
// frame (RoundTripOracle.hpp).
#include "RoundTripOracle.hpp"

#include <iterator>

using namespace roundtrip;

TEST_CASE("roundtrip: static geometry, materials, lights and viewpoint") {
  RoundTrip rt = roundTrip(
      "<Viewpoint position='1 2 9' orientation='0 1 0 0.2' fieldOfView='0.9'/>"
      "<DirectionalLight direction='0 -1 -0.5' color='1 0.9 0.8' intensity='0.7' global='true'/>"
      "<Transform translation='-2 0 0' rotation='0 0 1 0.5'>"
      "  <PointLight location='0 3 0' intensity='0.5' radius='20' global='true'/>"
      "  <Shape DEF='S'><Appearance><Material diffuseColor='1 0 0' transparency='0.25'/></Appearance>"
      "    <Box size='1 2 3'/></Shape>"
      "</Transform>"
      "<Transform translation='2 0 0' scale='2 1 1'>"
      "  <SpotLight location='0 4 0' direction='0 -1 0' cutOffAngle='0.6' beamWidth='0.3' global='true'/>"
      "  <Shape USE='S'/>"
      "  <Shape><Appearance><PhysicalMaterial baseColor='0.2 0.4 0.6' metallic='0.3' roughness='0.7'/>"
      "  </Appearance><Sphere radius='0.5'/></Shape>"
      "</Transform>"
      "<Shape><Appearance><UnlitMaterial emissiveColor='0 1 0'/></Appearance>"
      "  <IndexedFaceSet coordIndex='0 1 2 3 -1' solid='false'>"
      "    <Coordinate point='0 0 0 1 0 0 1 1 0 0 1 0'/></IndexedFaceSet></Shape>"
      "<Shape><IndexedLineSet coordIndex='0 1 2 -1'><Coordinate point='0 0 1 1 0 1 1 1 1'/></IndexedLineSet></Shape>"
      "<Shape><PointSet><Coordinate point='3 3 3 4 4 4 5 5 5'/></PointSet></Shape>",
      "static");
  CHECK(rt.imported.report.backend == "gltf");
  CHECK(rt.imported.report.emit.lights == 3);
  CHECK(rt.imported.report.emit.viewpoints == 1);
  compareOver(rt, {0.0});
}

TEST_CASE("roundtrip: shear between animated transforms preserves box corners") {
  // The static scale and rotation cannot share one glTF matrix. Exercise both
  // the placement of a mesh and the frame above another animation target.
  const std::string boxes =
      "<Transform DEF='Slide'>"
      "  <Transform scale='2 1 1'><Transform rotation='0 0 1 0.785398163'>"
      "    <Shape DEF='BoxShape'><Appearance><Material/></Appearance><Box/></Shape>"
      "    <Transform DEF='Spin' translation='0 3 0'><Shape USE='BoxShape'/></Transform>"
      "  </Transform></Transform>"
      "</Transform>";
  std::string animation;
  SUBCASE("static") {}
  SUBCASE("animated") {
    animation =
        "<TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>"
        "<PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0  2 0 0'/>"
        "<OrientationInterpolator DEF='R' key='0 1' keyValue='0 1 0 0  0 1 0 1'/>"
        "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
        "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='R' toField='set_fraction'/>"
        "<ROUTE fromNode='P' fromField='value_changed' toNode='Slide' toField='translation'/>"
        "<ROUTE fromNode='R' fromField='value_changed' toNode='Spin' toField='rotation'/>";
  }
  RoundTrip rt = roundTrip(boxes + animation, animation.empty() ? "shear" : "shear-animated");
  CHECK(rt.exportReport.animationChannels == (animation.empty() ? 0 : 2));
  // Inspect each local transform before the importer can compensate for shear.
  for (const auto &node : rt.imported.scene.nodes) {
    const auto &m = node.localTransform.m;
    const auto dot = [&](std::size_t i, std::size_t j) {
      return m[i] * m[j] + m[i + 1] * m[j + 1] + m[i + 2] * m[j + 2];
    };
    for (std::size_t i = 0; i < 12; i += 4) {
      CHECK(dot(i, i) > 0);
      for (std::size_t j = i + 4; j < 12; j += 4)
        CHECK(std::abs(dot(i, j)) <= 1e-5f * std::sqrt(dot(i, i) * dot(j, j)));
    }
  }
  compareOver(rt, {0.0, 0.5, 1.5}, 1e-4f);
}

TEST_CASE("roundtrip: glTF environment and geographic camera") {
  const std::string background =
      " skyColor='1 0 0, 0 1 0, 0 0 1' skyAngle='0.25 1'"
      " groundColor='0.5 0.25 0.75, 0 0 0' groundAngle='0.5' transparency='0.25'";
  std::string backdrop, name;
  SUBCASE("Background keeps its type") {
    const fs::path dir = fs::temp_directory_path() / "x3d_import_roundtrip";
    fs::create_directories(dir);
    fs::copy_file(fs::path(X3D_REPO_ROOT) / "runtime/io/tests/fixtures/texture/rgba_gradient.png",
                  dir / "panorama.png", fs::copy_options::overwrite_existing);
    backdrop = "<Background" + background + " topUrl='&quot;panorama.png&quot;'/>";
    name = "background";
  }
  SUBCASE("TextureBackground plans embedded images") {
    backdrop = "<TextureBackground" + background + ">"
        "<PixelTexture containerField='topTexture' image='1 1 3 0x123456'/>"
        "</TextureBackground>";
    name = "texture-background";
  }

  const bool textured = name == "texture-background";
  const std::string angle = textured ? "0.0001" : "1.5707963";
  RoundTrip rt = roundTrip(
      "<Transform rotation='0 1 0 " + angle + "' scale='2 3 4' translation='7 8 9'>" +
      backdrop + "</Transform>" +
      "<GeoViewpoint description='Survey' position='37.25 -122.1 110' fieldOfView='0.625'"
      "    orientation='0 1 0 0.5'>"
      "  <GeoOrigin geoCoords='37.25 -122.1 10' rotateYUp='true'/>"
      "</GeoViewpoint>"
      "<Transform scale='2 3 4'>"
      "  <Fog fogType='EXPONENTIAL' color='0.25 0.5 0.75' visibilityRange='20'/>"
      "  <LocalFog visibilityRange='1'/><LocalFog color='1 0 0' visibilityRange='4'/>"
      "  <Viewpoint description='Other'/>"
      "  <Shape><Box/></Shape>"
      "  <Transform translation='5 0 0'>"
      "    <LocalFog fogType='EXPONENTIAL' color='0 1 0' visibilityRange='3'/>"
      "    <Shape><Box/></Shape>"
      "  </Transform>"
      "</Transform>"
      "<Transform translation='20 0 0'><Shape><Box/></Shape></Transform>"
      "<LocalFog color='0 0 1' visibilityRange='100'/><LocalFog visibilityRange='500'/>",
      name);

  REQUIRE(rt.imported.scene.background);
  REQUIRE(rt.imported.scene.fog);
  REQUIRE(rt.imported.report.emit.viewpoints == 2);
  const std::string xml = sdk::XmlWriter{}.writeDocument(rt.imported.document);
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto &ex = session->extractor();
  const auto bg = ex.background();
  REQUIRE(bg.node);
  CHECK(bg.node->nodeTypeName() == (textured ? "TextureBackground" : "Background"));
  CHECK(bg.transparency == 0.25f);
  const auto front = bg.orientation.transformPoint({0, 0, -1});
  CHECK(std::abs(front.x + std::sin(std::stof(angle))) < 1e-6f);
  CHECK(std::abs(front.y) < 1e-6f);
  CHECK(std::abs(front.z + std::cos(std::stof(angle))) < 1e-6f);
  CHECK(bg.skyAngle == std::vector<float>{0.25f, 1.0f});
  CHECK(bg.groundAngle == std::vector<float>{0.5f});
  REQUIRE(bg.skyColor.size() == 3);
  CHECK(bg.skyColor[1].g == 1.0f);
  REQUIRE(bg.groundColor.size() == 2);
  CHECK(bg.groundColor[0].b == 0.75f);
  REQUIRE(bg.top.url.size() == 1);
  CHECK(rt.imported.report.textures.written == 1);
  const auto path = fs::temp_directory_path() / "x3d_import_roundtrip" / bg.top.url[0];
  std::ifstream image(path, std::ios::binary);
  REQUIRE(image.good());
  const std::vector<unsigned char> bytes(std::istreambuf_iterator<char>{image}, {});
  if (textured) {
    REQUIRE(rt.imported.scene.embedded.size() == 1);
    CHECK(bytes == rt.imported.scene.embedded[0].bytes);
    // The PixelTexture PNG uses a stored deflate block in IDAT.
    const std::string png(bytes.begin(), bytes.end());
    const auto idat = png.find("IDAT");
    REQUIRE(idat != std::string::npos);
    CHECK(png.substr(idat + 11, 4) == std::string("\0\x12\x34\x56", 4));
  } else {
    std::ifstream source(fs::path(X3D_REPO_ROOT) / "runtime/io/tests/fixtures/texture/rgba_gradient.png",
                         std::ios::binary);
    REQUIRE(source.good());
    const std::vector<unsigned char> expected(std::istreambuf_iterator<char>{source}, {});
    CHECK(bytes == expected);
  }

  const auto fog = ex.fog();
  CHECK(fog.fogType == sdk::FogDesc::Type::Exponential);
  CHECK(fog.color.r == 0.25f);
  CHECK(fog.color.g == 0.5f);
  CHECK(fog.color.b == 0.75f);
  CHECK(fog.visibilityRange == 60);
  const auto snapshot = ex.fullSnapshot();
  REQUIRE(snapshot.added.size() == 3);
  const auto &localFogs = ex.snapshotLocalFogs();
  REQUIRE(localFogs.size() == 5);
  for (const auto id : snapshot.added) {
    const auto &item = ex.item(id);
    CAPTURE(item.worldTransform.m[12]);
    REQUIRE(item.localFog >= 0);
    const auto &local = localFogs.at(static_cast<std::size_t>(item.localFog));
    if (item.worldTransform.m[12] == 0) {
      CHECK(local.fogType == sdk::FogDesc::Type::Linear);
      CHECK(local.visibilityRange == 12);
      CHECK(local.color.r == 1.0f);
    } else if (item.worldTransform.m[12] == 10) {
      CHECK(local.fogType == sdk::FogDesc::Type::Exponential);
      CHECK(local.visibilityRange == 9);
      CHECK(local.color.g == 1.0f);
    } else {
      CHECK(item.worldTransform.m[12] == 20);
      CHECK(local.visibilityRange == 100);
      CHECK(local.color.b == 1.0f);
    }
  }
  REQUIRE(session->context().boundViewpoint());
  CHECK(session->context().boundViewpoint()->nodeTypeName() == "Viewpoint");
  CHECK(ex.camera().fieldOfView == 0.625f);
  compareOver(rt, {0.0});
}

TEST_CASE("roundtrip: geographic camera rotates in its tangent frame and zooms") {
  RoundTrip rt = roundTrip(
      "<Transform translation='3 1 2'>"
      "<GeoViewpoint DEF='Survey' description='Survey camera' position='50 35 240'"
      "  orientation='1 0 0 0.4' fieldOfView='0.00005' nearDistance='0.5' farDistance='120'>"
      "  <GeoOrigin geoCoords='50 35 190'/>"
      "</GeoViewpoint></Transform><Shape><Box/></Shape>"
      "<TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>"
      "<OrientationInterpolator DEF='Turn' key='0 1' keyValue='1 0 0 0.4, 0 1 0 1'/>"
      "<ScalarInterpolator DEF='Zoom' key='0 1' keyValue='0.00005 1.5'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Turn' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Zoom' toField='set_fraction'/>"
      "<ROUTE fromNode='Turn' fromField='value_changed' toNode='Survey' toField='orientation'/>"
      "<ROUTE fromNode='Zoom' fromField='value_changed' toNode='Survey' toField='fieldOfView'/>",
      "geo-camera-animation");
  REQUIRE(rt.imported.scene.cameras.size() == 1);
  const auto &camera = rt.imported.scene.cameras.front();
  CHECK(camera.name == "Survey camera");
  CHECK(camera.yfov == 0.00005f);
  CHECK(camera.znear == 0.5f);
  CHECK(camera.zfar == 120);
  CHECK(rt.imported.report.emit.interpolators == 2);
  compareOver(rt, {0.0, 0.3, 1.1, 1.9});
}

TEST_CASE("roundtrip: transform, material, light and camera animation") {
  RoundTrip rt = roundTrip(
      "<Viewpoint DEF='V' position='0 0 10'/>"
      "<Transform DEF='T'>"
      "  <Shape><Appearance><Material DEF='M' diffuseColor='1 1 1'/></Appearance><Box/></Shape>"
      "  <DirectionalLight DEF='L' direction='0 0 -1' global='true'/>"
      "</Transform>"
      "<TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>"
      "<PositionInterpolator DEF='P' key='0 0.5 1' keyValue='0 0 0  3 1 0  0 0 0'/>"
      "<OrientationInterpolator DEF='R' key='0 1' keyValue='0 1 0 0  0 1 0 3'/>"
      "<ColorInterpolator DEF='C' key='0 1' keyValue='1 0 0  0 0 1'/>"
      "<ScalarInterpolator DEF='I' key='0 1' keyValue='0.2 0.9'/>"
      "<ScalarInterpolator DEF='F' key='0 1' keyValue='0.6 1.2'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='R' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='C' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='I' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='F' toField='set_fraction'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='T' toField='translation'/>"
      "<ROUTE fromNode='R' fromField='value_changed' toNode='T' toField='rotation'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='M' toField='diffuseColor'/>"
      "<ROUTE fromNode='I' fromField='value_changed' toNode='L' toField='intensity'/>"
      "<ROUTE fromNode='F' fromField='value_changed' toNode='V' toField='fieldOfView'/>",
      "animated");
  CHECK(rt.exportReport.skippedAnimationRoutes == 0);
  CHECK(rt.imported.report.emit.timeSensors == 1);
  CHECK(rt.imported.report.emit.warnings.empty());
  compareOver(rt, {0.0, 0.35, 0.9, 1.6, 2.5});
}

TEST_CASE("roundtrip: coordinate animation comes back as morph weights") {
  RoundTrip rt = roundTrip(
      "<Shape><Appearance><Material/></Appearance>"
      "  <IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate DEF='K' point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet>"
      "</Shape>"
      "<TimeSensor DEF='Clock' cycleInterval='1' loop='true'/>"
      "<CoordinateInterpolator DEF='CI' key='0 0.5 1'"
      "  keyValue='0 0 0 1 0 0 0 1 0  0 0 0 2 0 0 0 2 0  0 0 1 1 0 1 0 1 1'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='CI' toField='set_fraction'/>"
      "<ROUTE fromNode='CI' fromField='value_changed' toNode='K' toField='point'/>",
      "morph");
  CHECK(rt.imported.scene.meshes.size() == 1);
  CHECK(rt.imported.scene.meshes[0].morphTargets.size() == 3);
  compareOver(rt, {0.0, 0.2, 0.5, 0.8});
}

TEST_CASE("roundtrip: a skinned humanoid with an animated joint") {
  enum class Fog { None, Group, Humanoid };
  bool nested = false, geographic = false;
  Fog fog = Fog::None;
  SUBCASE("skin directly under the humanoid") {}
  SUBCASE("skin under a group and a translated transform") { nested = true; }
  SUBCASE("skin in a geographic tangent frame") { geographic = true; }
  SUBCASE("skin under a group with a LocalFog") { fog = Fog::Group; }
  SUBCASE("LocalFog beside the skin in the humanoid") { fog = Fog::Humanoid; }
  const std::string localFog = "<LocalFog fogType='EXPONENTIAL' visibilityRange='5'/>";
  const std::string start = geographic
      ? "<GeoLocation containerField='skin' geoSystem='&quot;GC&quot;' geoCoords='6378137 0 0'>"
        "<GeoOrigin geoSystem='&quot;GC&quot;' geoCoords='6378137 0 0'/>"
      : nested ? "<Group containerField='skin'><Transform DEF='SkinFrame' translation='3 0 0'>"
      : fog == Fog::Group ? "<Group containerField='skin'>" + localFog
      : fog == Fog::Humanoid ? "<LocalFog containerField='skin' fogType='EXPONENTIAL' visibilityRange='5'/>"
      : "";
  const std::string end = geographic ? "</GeoLocation>"
      : nested ? "</Transform></Group>"
      : fog == Fog::Group ? "</Group>" : "";
  const std::string skinField = nested || geographic || fog == Fog::Group ? "" : " containerField='skin'";
  RoundTrip rt = roundTrip(
      "<HAnimHumanoid DEF='Hum' name='Capture performer' version='2.1' loa='2'"
      "    translation='1 2 3' center='1 0 -1' scaleOrientation='0 1 0 0.5' scale='1 1.5 0.8'"
      "    info='&quot;actor A&quot; &quot;take 2&quot;' skeletalConfiguration='Capture' jointBindingScales='1.3 0.9 1.1  0.8 1.2 1' jointBindingRotations='0 0 1 0.1  0 0 1 0.2'>"
      "  <HAnimJoint DEF='hip' name='pelvis/main' containerField='skeleton' center='0 0 0'"
      "      skinCoordIndex='1 2 3' skinCoordWeight='1 0.5 0.25'>"
      "    <HAnimJoint DEF='knee' center='0 1 0' scaleOrientation='0 1 0 0.5' scale='1.7 1 0.8' skinCoordIndex='2 3 4 5'"
      "        skinCoordWeight='0.5 0.5 1 1'/>"
      "  </HAnimJoint>"
      "  <HAnimJoint USE='hip' containerField='joints'/>"
      "  <HAnimJoint USE='knee' containerField='joints'/>"
      "  <Coordinate DEF='SkinC' containerField='skinCoord'"
      "      point='0 0 0 0.2 0 0 0 1 0 0.2 1 0 0 2 0 0.2 2 0'/>" +
      start + "<Shape" + skinField + "><Appearance><Material diffuseColor='0.5 0.5 1'/></Appearance>"
      "    <IndexedFaceSet coordIndex='0 1 3 2 -1 2 3 5 4 -1'>"
      "      <Coordinate USE='SkinC'/></IndexedFaceSet></Shape>" + end +
      "</HAnimHumanoid>"
      "<TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>"
      "<OrientationInterpolator DEF='Bend' key='0 1' keyValue='0 0 1 0.3  0 0 1 1.2'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Bend' toField='set_fraction'/>"
      "<ROUTE fromNode='Bend' fromField='value_changed' toNode='knee' toField='rotation'/>",
      geographic ? "hanim_identity_geo" : nested ? "hanim_identity_nested"
      : fog == Fog::Group ? "hanim_identity_fog_group" : fog == Fog::Humanoid ? "hanim_identity_fog"
      : "hanim_identity_direct");
  CHECK(rt.imported.report.emit.humanoids == 1);
  CHECK(rt.exportReport.skins == 1);
  if (fog != Fog::None) {
    // The LocalFog scope survives export and import around the skin. Its
    // range is reported in world units, so the humanoid's scale applies.
    std::vector<float> ranges;
    for (const auto *doc : {&rt.original, &rt.imported.document}) {
      auto session = sdk::RuntimeSession::create(sdk::parseDocument(
          sdk::XmlWriter{}.writeDocument(*doc), sdk::Encoding::XML));
      auto &ex = session->extractor();
      const auto snap = ex.fullSnapshot();
      REQUIRE(snap.added.size() == 1);
      const auto &item = ex.item(snap.added[0]);
      REQUIRE(item.skin);
      REQUIRE(item.localFog >= 0);
      const auto &scoped = ex.snapshotLocalFogs().at(static_cast<std::size_t>(item.localFog));
      CHECK(scoped.fogType == sdk::FogDesc::Type::Exponential);
      ranges.push_back(scoped.visibilityRange);
    }
    CHECK(ranges[1] == doctest::Approx(ranges[0]));
  }
  CHECK(rt.imported.report.emit.joints == 2);
  CHECK(rt.imported.report.emit.warnings.empty());
  const x3d::nodes::HAnimHumanoid *humanoid = nullptr;
  for (const auto &[def, node] : rt.imported.document.scene.defs)
    if (auto *h = dynamic_cast<const x3d::nodes::HAnimHumanoid *>(node.get())) humanoid = h;
  REQUIRE(humanoid);
  CHECK(humanoid->getName() == "Capture performer");
  CHECK(humanoid->getInfo() == x3d::core::MFString{"actor A", "take 2"});
  CHECK(humanoid->getSkeletalConfiguration() == "Capture");
  CHECK(humanoid->getLoa() == 2);
  CHECK(humanoid->getVersion() == x3d::core::HanimVersionChoices::_2_1);
  const auto &joints = humanoid->getJoints();
  REQUIRE(joints.size() == 2);
  const auto *hip = dynamic_cast<const x3d::nodes::HAnimJoint *>(joints[0].get());
  const auto *knee = dynamic_cast<const x3d::nodes::HAnimJoint *>(joints[1].get());
  REQUIRE(hip);
  REQUIRE(knee);
  CHECK(rt.imported.document.version == "4.1"); // for HAnim 2.1
  CHECK(hip->getName() == "pelvis/main");
  CHECK(knee->getName() == "knee");
  // Point 3 is held by three quarters. The rest is no joint of its own.
  // The importer repeats a point for each corner, and with it the weight.
  const auto &held = hip->getSkinCoordWeight();
  CHECK(std::set<float>(held.begin(), held.end()) == std::set<float>{0.25f, 0.5f, 1});
  // A LocalFog scope node beside the joints comes back as a skeleton Site.
  REQUIRE(humanoid->getSkeleton().size() == (fog == Fog::None ? 1u : 2u));
  CHECK(humanoid->getSites().size() == (fog == Fog::None ? 0u : 1u));
  // The nodes that hold a center and a scaleOrientation in glTF fold back into
  // the joint.
  CHECK(knee->getCenter().y == doctest::Approx(1));
  CHECK(knee->getScaleOrientation().angle == doctest::Approx(0.5));
  CHECK(knee->getScale().x == doctest::Approx(1.7));
  compareOver(rt, {0.0, 0.5, 1.3});
}

TEST_CASE("roundtrip: channels on a joint with a center reach the joint they came from") {
  struct Drive { std::string field, interpolator, keyValue; bool oriented; std::size_t joints; };
  const Drive drives[] = {
      {"rotation", "Orientation", "0 0 1 0.3  0 0 1 1.2", false, 2},
      {"translation", "Position", "0 0 0  1 2 3", false, 2},
      {"scale", "Position", "1 1 1  1 2 3", false, 2},
      {"rotation", "Orientation", "0 0 1 0.3  0 0 1 1.2", true, 2},
      {"translation", "Position", "0 0 0  1 2 3", true, 2},
      {"scale", "Position", "1 1 1  1 2 3", true, 2},
      // The glTF nodes around the joint move on their own here, so they stay.
      {"center", "Position", "0 1 0  1 0 0", false, 3},
      {"scaleOrientation", "Orientation", "0 0 1 0  0 0 1 1", false, 4},
  };
  bool hanim = true;
  std::string rig = "scale='0.5 0.5 0.5'";
  std::size_t basisJoints = 0;
  SUBCASE("in the source frame") { hanim = false; }
  SUBCASE("in an aligned rest frame") {}
  SUBCASE("in an aligned rest frame of a mirrored rig") { rig = "scale='0.5 -0.5 0.5'"; }
  SUBCASE("in an aligned rest frame of an uneven mirrored rig") {
    rig = "scale='-0.5 -0.25 -0.5'";
    basisJoints = 1;
  }
  for (const Drive &drive : drives)
  for (const std::string target : {"hip", "knee"}) {
    CAPTURE(target);
    CAPTURE(drive.field);
    CAPTURE(drive.oriented);
    const std::string orientation = drive.oriented ? " scaleOrientation='0 0 1 0.6'" : "";
    // A binding pose follows the live center and scaleOrientation in X3D, and
    // stays as it was at export in glTF, so those two are compared without one.
    const std::string binding = drive.field == "center" || drive.field == "scaleOrientation"
        ? "" : " jointBindingPositions='0.1 0.2 0.3  0 0.1 0' jointBindingRotations='0 0 1 0.1  0 1 0 0.2'"
               " jointBindingScales='1.3 0.9 1.1  0.8 1.2 1' skeletalConfiguration='Capture'";
    RoundTrip rt = roundTrip(
        "<Transform translation='1 2 3' rotation='1 0 0 -1.5707963' " + rig + ">"
        "<HAnimHumanoid DEF='Hum' name='Hum'" + binding + ">"
        "<HAnimJoint DEF='hip' name='humanoid_root' containerField='skeleton' center='0.5 0 0.25'"
        "    scale='1.5 1 0.75'" + orientation + " skinCoordIndex='0 1 2' skinCoordWeight='1 1 0.5'>"
        "  <HAnimJoint DEF='knee' name='l_hip' center='0 1 0' rotation='0 0 1 0.2' scale='1 1.25 1'" + orientation +
        "      skinCoordIndex='2 3' skinCoordWeight='0.5 1'>"
        "    <HAnimSegment name='l_thigh'><Shape><Appearance><Material/></Appearance><Box size='0.2 0.3 0.4'/></Shape>"
        "</HAnimSegment></HAnimJoint></HAnimJoint>"
        "<HAnimJoint USE='hip' containerField='joints'/><HAnimJoint USE='knee' containerField='joints'/>"
        "<Coordinate DEF='P' containerField='skinCoord' point='0 0 0  1 0 0  0 1 0  1 1 1'/>"
        "<Shape containerField='skin'><Appearance><Material/></Appearance>"
        "<IndexedFaceSet coordIndex='0 1 2 -1 1 3 2 -1' solid='false'><Coordinate USE='P'/></IndexedFaceSet></Shape>"
        "</HAnimHumanoid></Transform>"
        "<TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>"
        "<" + drive.interpolator + "Interpolator DEF='Drive' key='0 1' keyValue='" + drive.keyValue + "'/>"
        "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Drive' toField='set_fraction'/>"
        "<ROUTE fromNode='Drive' fromField='value_changed' toNode='" + target + "' toField='" + drive.field + "'/>",
        "joint_channels", imp::builtinBackends(), "", hanim);
    CHECK(rt.exportReport.animationChannels > 0);
    CHECK(rt.imported.report.emit.joints == drive.joints + basisJoints);
    CHECK(rt.imported.report.emit.humanoids == 1);
    for (const auto &[def, node] : rt.imported.document.scene.defs)
      if (const auto *joint = dynamic_cast<const x3d::nodes::HAnimJoint *>(node.get())) {
        const auto s = joint->getScale();
        CHECK((s.x > 0 && s.y > 0 && s.z > 0));
      }
    compareOver(rt, {0.0, 0.5, 1.3});
  }
}

TEST_CASE("roundtrip: binding poses at the edge of what a joint holds") {
  const std::string skin =
      "<Coordinate DEF='P' containerField='skinCoord' point='0 0 0  1 0 0  0 1 0'/>"
      "<Shape containerField='skin'><Appearance><Material/></Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 -1' solid='false'><Coordinate USE='P'/></IndexedFaceSet></Shape>"
      "</HAnimHumanoid>";
  const std::string weights = " skinCoordIndex='0 1 2' skinCoordWeight='1 1 1'";
  std::string human;
  std::size_t joints = 0;
  std::string configuration = "BASIC";
  SUBCASE("a sheared bind below a joint with an uneven scale") {
    human = "<HAnimHumanoid name='H' skeletalConfiguration='Rig' jointBindingRotations='0 0 1 0.6'"
            " jointBindingScales='1 2 1'>"
            "<HAnimJoint DEF='A' name='a' containerField='skeleton'><HAnimJoint name='b'>"
            "<HAnimJoint DEF='C' name='c' center='0 1 0' scale='1 1.5 1'" + weights + "/>"
            "</HAnimJoint></HAnimJoint>"
            "<HAnimJoint USE='A' containerField='joints'/><HAnimJoint USE='C' containerField='joints'/>";
    joints = 3; // one holds the bind
    configuration = "Rig";
  }
  SUBCASE("no binding pose stays none") {
    human = "<HAnimHumanoid name='H'><HAnimJoint DEF='A' name='a' containerField='skeleton' center='0 1 0'"
            " scale='1 2 1' scaleOrientation='1 2 3 1'" + weights + "/>"
            "<HAnimJoint USE='A' containerField='joints'/>";
    joints = 1;
  }
  SUBCASE("a named configuration without joints") {
    human = "<HAnimHumanoid name='H' skeletalConfiguration='Rig' jointBindingPositions='0 0 0'>";
    configuration = "Rig";
  }
  RoundTrip rt = roundTrip(human + skin, "bind_edges");
  CHECK(rt.imported.report.emit.joints == joints);
  CHECK(rt.imported.report.emit.warnings.empty());
  for (const auto &[def, node] : rt.imported.document.scene.defs)
    if (const auto *h = dynamic_cast<const x3d::nodes::HAnimHumanoid *>(node.get())) {
      CHECK(h->getSkeletalConfiguration() == configuration);
      CHECK(h->getJointBindingPositions().empty() == (configuration == "BASIC"));
    }
  compareOver(rt, {0.0}, 1e-4f);
}

TEST_CASE("roundtrip: a frame-only skin keeps its identity and unweighted geometry") {
  RoundTrip rt = roundTrip(
      "<HAnimHumanoid DEF='Figure' name='Rigid' translation='2 3 4'>"
      "<Coordinate DEF='Points' containerField='skinCoord' point='0 0 0 1 0 0 0 1 0'/>"
      "<Shape containerField='skin'><IndexedFaceSet coordIndex='0 1 2 -1'>"
      "<Coordinate USE='Points'/></IndexedFaceSet></Shape></HAnimHumanoid>", "frame_only");
  REQUIRE(rt.exportReport.skins == 1);
  REQUIRE(rt.imported.report.emit.humanoids == 1);
  CHECK(rt.imported.report.emit.joints == 0);
  const auto *h = dynamic_cast<const x3d::nodes::HAnimHumanoid *>(
      rt.imported.document.scene.resolve("Figure").get());
  REQUIRE(h);
  CHECK(h->getName() == "Rigid");
  CHECK(h->getJoints().empty());
  compareOver(rt, {0.0});
}
