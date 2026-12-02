// roundtrip_test.cpp — the import oracle for the built-in glTF backend:
// X3D -> glb (the SDK's exporter) -> importFile -> X3D, compared frame by
// frame (RoundTripOracle.hpp).
#include "RoundTripOracle.hpp"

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

  RoundTrip rt = roundTrip(
      backdrop +
      "<GeoViewpoint description='Survey' position='37.25 -122.1 110' fieldOfView='0.625'"
      "    orientation='0 1 0 0.5'>"
      "  <GeoOrigin geoCoords='37.25 -122.1 10' rotateYUp='true'/>"
      "</GeoViewpoint>"
      "<Transform scale='2 3 4'>"
      "  <Fog fogType='EXPONENTIAL' color='0.25 0.5 0.75' visibilityRange='20'/>"
      "  <LocalFog color='1 0 0' visibilityRange='4'/>"
      "  <Viewpoint description='Other'/>"
      "  <Shape><Box/></Shape>"
      "  <Transform translation='5 0 0'>"
      "    <LocalFog fogType='EXPONENTIAL' color='0 1 0' visibilityRange='3'/>"
      "    <Shape><Box/></Shape>"
      "  </Transform>"
      "</Transform>"
      "<Transform translation='20 0 0'><Shape><Box/></Shape></Transform>"
      "<LocalFog color='0 0 1' visibilityRange='100'/>",
      name);

  REQUIRE(rt.imported.scene.background);
  REQUIRE(rt.imported.scene.fog);
  REQUIRE(rt.imported.report.emit.viewpoints == 2);
  const std::string xml = sdk::XmlWriter{}.writeDocument(rt.imported.document);
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto &ex = session->extractor();
  const auto bg = ex.background();
  REQUIRE(bg.node);
  const bool textured = name == "texture-background";
  CHECK(bg.node->nodeTypeName() == (textured ? "TextureBackground" : "Background"));
  CHECK(bg.transparency == 0.25f);
  CHECK(bg.skyAngle == std::vector<float>{0.25f, 1.0f});
  CHECK(bg.groundAngle == std::vector<float>{0.5f});
  REQUIRE(bg.skyColor.size() == 3);
  CHECK(bg.skyColor[1].g == 1.0f);
  REQUIRE(bg.groundColor.size() == 2);
  CHECK(bg.groundColor[0].b == 0.75f);
  REQUIRE(bg.top.url.size() == 1);
  CHECK(rt.imported.report.textures.written == 1);
  const auto path = fs::temp_directory_path() / "x3d_import_roundtrip" / bg.top.url[0];
  std::array<char, 8> signature{};
  std::ifstream(path, std::ios::binary).read(signature.data(), signature.size());
  CHECK(std::string(signature.data(), signature.size()) == std::string("\x89PNG\r\n\x1a\n", 8));

  const auto fog = ex.fog();
  CHECK(fog.fogType == sdk::FogDesc::Type::Exponential);
  CHECK(fog.color.r == 0.25f);
  CHECK(fog.color.g == 0.5f);
  CHECK(fog.color.b == 0.75f);
  CHECK(fog.visibilityRange == 60);
  const auto snapshot = ex.fullSnapshot();
  REQUIRE(snapshot.added.size() == 3);
  const auto &localFogs = ex.snapshotLocalFogs();
  REQUIRE(localFogs.size() == 3);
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
  RoundTrip rt = roundTrip(
      "<HAnimHumanoid DEF='Hum' name='Hum' version='2.0'>"
      "  <HAnimJoint DEF='hip' name='hip' containerField='skeleton' center='0 0 0'"
      "      skinCoordIndex='0 1 2 3' skinCoordWeight='1 1 0.5 0.5'>"
      "    <HAnimJoint DEF='knee' name='knee' center='0 1 0' skinCoordIndex='2 3 4 5'"
      "        skinCoordWeight='0.5 0.5 1 1'/>"
      "  </HAnimJoint>"
      "  <HAnimJoint USE='hip' containerField='joints'/>"
      "  <HAnimJoint USE='knee' containerField='joints'/>"
      "  <Coordinate DEF='SkinC' containerField='skinCoord'"
      "      point='0 0 0 0.2 0 0 0 1 0 0.2 1 0 0 2 0 0.2 2 0'/>"
      "  <Group containerField='skin'><LocalFog fogType='EXPONENTIAL' visibilityRange='5'/>"
      "  <Shape><Appearance><Material diffuseColor='0.5 0.5 1'/></Appearance>"
      "    <IndexedFaceSet coordIndex='0 1 3 2 -1 2 3 5 4 -1'>"
      "      <Coordinate USE='SkinC'/></IndexedFaceSet></Shape>"
      "  </Group>"
      "</HAnimHumanoid>"
      "<TimeSensor DEF='Clock' cycleInterval='2' loop='true'/>"
      "<OrientationInterpolator DEF='Bend' key='0 1' keyValue='0 0 1 0  0 0 1 1.2'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Bend' toField='set_fraction'/>"
      "<ROUTE fromNode='Bend' fromField='value_changed' toNode='knee' toField='rotation'/>",
      "skin");
  CHECK(rt.imported.report.emit.humanoids == 1);
  CHECK(rt.exportReport.skins == 1);
  for (const auto *doc : {&rt.original, &rt.imported.document}) {
    auto session = sdk::RuntimeSession::create(sdk::parseDocument(
        sdk::XmlWriter{}.writeDocument(*doc), sdk::Encoding::XML));
    auto &ex = session->extractor();
    const auto snap = ex.fullSnapshot();
    REQUIRE(snap.added.size() == 1);
    const auto &item = ex.item(snap.added[0]);
    REQUIRE(item.skin);
    REQUIRE(item.localFog >= 0);
    const auto &fog = ex.snapshotLocalFogs().at(static_cast<std::size_t>(item.localFog));
    CHECK(fog.fogType == sdk::FogDesc::Type::Exponential);
    CHECK(fog.visibilityRange == 5);
  }
  compareOver(rt, {0.0, 0.5, 1.3});
}
