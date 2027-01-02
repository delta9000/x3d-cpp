// Export of cameras, lights, backgrounds and fog.
#include "gltf_writer_test_detail.hpp"

#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

using namespace x3d::test::gltf_writer_detail;

TEST_SUITE_BEGIN("gltf_writer_environment");

TEST_CASE("glb: lights become KHR_lights_punctual nodes aimed in world space") {
  const Glb g = exportScene(
      "<DirectionalLight direction='1 0 0' color='1 0.5 0' intensity='0.5' global='true'/>"
      "<Transform translation='0 3 0'>"
      "  <PointLight location='1 0 0' radius='7'/>"
      "  <SpotLight direction='0 -1 0' beamWidth='2' cutOffAngle='0.5'/>"
      "</Transform><Shape><Box/></Shape>");
  CHECK(g.report.lights == 3);
  CHECK(g.report.nodes == 1); // items only
  CHECK(has(g.json, "\"extensionsUsed\":[\"KHR_materials_unlit\",\"KHR_lights_punctual\"]"));
  CHECK(has(g.json, "{\"type\":\"directional\",\"color\":[1,0.5,0],\"intensity\":0.5}"));
  CHECK(has(g.json, "{\"type\":\"point\",\"color\":[1,1,1],\"intensity\":1,\"range\":7}"));
  // beamWidth > cutOffAngle: inner is pulled just inside outer.
  CHECK(has(g.json, "\"outerConeAngle\":0.5}"));
  CHECK(has(g.json, "\"innerConeAngle\":0.49999"));
  // -Z turned to +X is a quarter turn about -Y: (0, -sin45, 0, cos45).
  CHECK(has(g.json, "\"rotation\":[0,-0.707106781,0,0.707106781]"));
  CHECK(has(g.json, "\"translation\":[1,3,0]"));
  // -Z turned to -Y is a quarter turn about -X.
  CHECK(has(g.json, "\"translation\":[0,3,0],\"rotation\":[-0.707106781,0,0,0.707106781]"));
}

TEST_CASE("glb: viewpoints become cameras, the bound one first") {
  const Glb g = exportScene(
      "<Transform translation='0 0 5'>"
      "  <Viewpoint DEF='Side' description='side view' position='1 2 3' "
      "    fieldOfView='0.5' nearDistance='0.25' farDistance='80'/></Transform>"
      "<OrthoViewpoint DEF='Top' fieldOfView='-2 -1 2 1' position='0 9 0'/>"
      "<GeoViewpoint/><Shape><Box/></Shape>");
  CHECK(g.report.cameras == 3);
  CHECK(g.report.skippedViewpoints == 0);
  CHECK(has(g.json,
            "\"cameras\":[{\"type\":\"perspective\",\"perspective\":"
            "{\"yfov\":0.5,\"znear\":0.25,\"zfar\":80},\"name\":\"side view\"}"));
  CHECK(has(g.json, "{\"type\":\"orthographic\",\"orthographic\":"
                    "{\"xmag\":2,\"ymag\":1,\"znear\":0,\"zfar\":10000},"
                    "\"name\":\"Top\"}"));
  CHECK(has(g.json, "{\"camera\":0,\"name\":\"side view\","
                    "\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,1,2,8,1]}"));
  CHECK(has(g.json, "0,9,0,1]}"));
}

TEST_CASE("glb: GeoViewpoint uses its GeoOrigin and geographic tangent frame") {
  const Glb g = exportScene(
      "<Transform translation='1 2 3'>"
      "  <GeoViewpoint DEF='Survey' geoSystem='&quot;GD&quot; &quot;WE&quot; &quot;longitude_first&quot;'"
      "    position='2 1 50' orientation='0 0 1 1.5707963268' fieldOfView='0.625'>"
      "    <GeoOrigin geoSystem='&quot;GC&quot;' geoCoords='6378147 0 0' rotateYUp='true'/>"
      "  </GeoViewpoint>"
      "</Transform>"
      "<Viewpoint DEF='Other'/>");
  REQUIRE(g.report.cameras == 2);
  const auto json = x3d::json::parseComplete(g.json);
  const auto &camera = member(*json, "cameras").at(0);
  CHECK(member(camera, "name").str() == "Survey");
  CHECK(member(member(camera, "perspective"), "yfov").number == 0.625);
  const auto &node = member(*json, "nodes").at(0);
  CHECK(member(node, "camera").number == 0);
  const auto &m = member(node, "matrix").array();
  REQUIRE(m.size() == 16);

  // WGS84 geodetic to ECEF, then map the equatorial origin's east/up/south
  // axes to +Y/+X/-Z in ECEF. The origin is 10 m above the ellipsoid.
  constexpr double a = 6378137.0;
  constexpr double f = 1.0 / 298.257223563;
  constexpr double e2 = f * (2.0 - f);
  const double lat = std::acos(-1.0) / 180.0, lon = 2 * lat;
  const double n = a / std::sqrt(1.0 - e2 * std::sin(lat) * std::sin(lat));
  CHECK(m[12].number == doctest::Approx(1 + (n + 50) * std::cos(lat) * std::sin(lon)).epsilon(1e-7));
  CHECK(m[13].number == doctest::Approx(2 + (n + 50) * std::cos(lat) * std::cos(lon) - (a + 10)).epsilon(1e-7));
  CHECK(m[14].number == doctest::Approx(3 - (n * (1.0 - e2) + 50) * std::sin(lat)).epsilon(1e-7));
  // A quarter-turn about the camera's tangent +Z sends its +X to geodetic up.
  CHECK(m[0].number == doctest::Approx(std::cos(lat) * std::sin(lon)).epsilon(1e-6));
  CHECK(m[1].number == doctest::Approx(std::cos(lat) * std::cos(lon)).epsilon(1e-6));
  CHECK(m[2].number == doctest::Approx(-std::sin(lat)).epsilon(1e-6));
}

TEST_CASE("glb: non-finite perspective fields produce a usable projection") {
  sdk::GltfSceneExtras extras;
  auto &camera = extras.cameras.emplace_back();
  camera.znear = camera.zfar = std::numeric_limits<float>::infinity();
  camera.yfov = std::numeric_limits<float>::quiet_NaN();
  const auto bytes = sdk::writeGlb({}, extras);
  const auto json = x3d::json::parseComplete(bytes.substr(20, u32(bytes, 12)));
  const auto &projection = member(member(*json, "cameras").at(0), "perspective");
  CHECK(member(projection, "yfov").number == doctest::Approx(std::acos(-1) / 4));
  CHECK(member(projection, "znear").number == 0.1);
  CHECK_FALSE(projection.member("zfar"));
}

TEST_CASE("glb: bound Background writes gradients, the clear colour and six images") {
  const Glb g = exportScene(
      "<Background skyColor='1 0 0, 0 1 0, 0 0 1' skyAngle='0.25 1'"
      "    groundColor='1 1 1, 0 0 0' groundAngle='0.5' transparency='0.25'"
      "    frontUrl='&quot;front.png&quot;' backUrl='&quot;back.png&quot;'"
      "    leftUrl='&quot;left.png&quot;' rightUrl='&quot;right.png&quot;'"
      "    topUrl='&quot;top.jpg&quot;' bottomUrl='&quot;bottom.jpeg&quot;'/>"
      "<Background skyColor='0 0 0' frontUrl='&quot;ignored.png&quot;'/>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &scene = member(*json, "scenes").at(0);
  const auto &x3d = member(member(scene, "extras"), "x3d");
  CHECK(member(x3d, "format").number == 1);
  const auto &bg = member(x3d, "background");
  CHECK(member(bg, "type").str() == "Background");
  CHECK(member(bg, "transparency").number == 0.25);
  const auto &skyAngle = member(bg, "skyAngle").array();
  REQUIRE(skyAngle.size() == 2);
  CHECK(skyAngle[0].number == 0.25);
  CHECK(skyAngle[1].number == 1);
  const auto &skyColor = member(bg, "skyColor").array();
  REQUIRE(skyColor.size() == 3);
  for (std::size_t i = 0; i < skyColor.size(); ++i)
    for (std::size_t j = 0; j < 3; ++j)
      CHECK(skyColor[i].at(j).number == (i == j ? 1 : 0));
  CHECK(member(bg, "groundAngle").at(0).number == 0.5);
  CHECK(member(bg, "groundColor").at(0).at(2).number == 1);
  const auto &clear = member(x3d, "clearColor").array();
  REQUIRE(clear.size() == 3);
  CHECK(clear[0].number == 1);
  CHECK(clear[1].number == 0);
  CHECK(clear[2].number == 0);
  const auto &faces = member(bg, "faces");
  const auto &images = member(*json, "images").array();
  REQUIRE(images.size() == 6);
  for (const auto &[face, uri] : {std::pair{"front", "front.png"}, {"back", "back.png"},
                                 {"left", "left.png"}, {"right", "right.png"},
                                 {"top", "top.jpg"}, {"bottom", "bottom.jpeg"}}) {
    const auto image = static_cast<std::size_t>(member(faces, face).number);
    CHECK(member(images.at(image), "uri").str() == uri);
  }
  CHECK(g.report.externalImages == 6);
  CHECK(!json->member("textures"));
}

TEST_CASE("glb: environment and first camera use the active layer's live binding") {
  const Glb g = exportScene(
      "<Background skyColor='1 0 0'/><Fog visibilityRange='10'/><Viewpoint DEF='Root'/>"
      "<LayerSet activeLayer='2' order='1 2'>"
      "  <Layer><Background skyColor='0 1 0'/><Fog visibilityRange='20'/><Viewpoint/></Layer>"
      "  <Layer><TextureBackground skyColor='0 0 1'/><Fog visibilityRange='30'/>"
      "    <GeoViewpoint description='Map' nearDistance='0.125' farDistance='900'/>"
      "  </Layer></LayerSet>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &env = member(member(member(*json, "scenes").at(0), "extras"), "x3d");
  CHECK(member(member(env, "background"), "type").str() == "TextureBackground");
  CHECK(member(env, "clearColor").at(2).number == 1);
  CHECK(member(member(env, "fog"), "visibilityRange").number == 30);
  const auto &camera = member(*json, "cameras").at(0);
  CHECK(member(camera, "name").str() == "Map");
  CHECK(member(member(camera, "perspective"), "znear").number == 0.125);
  CHECK(member(member(camera, "perspective"), "zfar").number == 900);
}

TEST_CASE("glb: exporting a background leaves its change available to the host") {
  auto doc = sdk::parseDocument("<X3D><Scene><Background DEF='Sky'/></Scene></X3D>",
                                sdk::Encoding::XML);
  auto session = sdk::RuntimeSession::create(std::move(doc));
  auto &ex = session->extractor();
  const auto frame = ex.fullSnapshot();
  (void)sdk::writeGlb(ex, frame.added);
  CHECK(ex.background().backgroundChanged);
  (void)sdk::writeGlb(ex, frame.added);
  CHECK_FALSE(ex.background().backgroundChanged);
  session->context().postEvent(session->scene().resolve("Sky").get(), "transparency", 0.5f);
  session->tick(1);
  const auto changed = sdk::gltfExtrasFrom(ex);
  REQUIRE(changed.background);
  CHECK(changed.background->transparency == 0.5f);
  CHECK(ex.background().backgroundChanged);
}

TEST_CASE("glb: panorama URLs use the first readable image and share its bytes") {
  sdk::GltfWriteOptions options;
  std::vector<std::string> asked;
  options.readImage = [&](const std::string &url, const std::string &) {
    asked.push_back(url);
    return url == "sky.JPG" ? std::string("\xff\xd8\xff-sky") : std::string{};
  };
  const Glb g = exportScene(
      "<Background frontUrl='\"missing.png\" \"sky.JPG\" \"unused.png\"' backUrl='\"sky.JPG\"'/>",
      options);
  CHECK(asked == std::vector<std::string>{"missing.png", "sky.JPG"});
  CHECK(g.report.embeddedImages == 1);
  CHECK(g.report.externalImages == 0);
  CHECK(g.bin.find("\xff\xd8\xff-sky") != std::string::npos);
  CHECK(has(g.json, "\"faces\":{\"front\":0,\"back\":0}"));
}

TEST_CASE("glb: decoded panorama pixels survive an unavailable PNG URL") {
  sdk::SessionOptions options;
  options.textureResolver = [](const std::string &url) {
    if (url == "available.gif")
      return sdk::TexturePixelResult::makeReady(sdk::TexturePixels{1, 1, {1, 2, 3, 255}});
    return sdk::TexturePixelResult::makeFailed();
  };
  auto doc = sdk::parseDocument(
      "<X3D><Scene><Background rightUrl='\"missing.png\" \"available.gif\"'/></Scene></X3D>",
      sdk::Encoding::XML);
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  const auto frame = session->fullSnapshot();
  sdk::GltfWriteReport report;
  const auto glb = sdk::writeGlb(session->extractor(), frame.added, {}, &report);
  CHECK(report.externalImages == 0);
  CHECK(report.embeddedImages == 1);
  CHECK(has(glb, "\"faces\":{\"right\":0}"));
}

TEST_CASE("glb: TextureBackground faces share the image pipeline") {
  const Glb g = exportScene(
      "<TextureBackground transparency='0.5'>"
      "  <PixelTexture containerField='frontTexture' image='1 1 3 0x123456'/>"
      "  <ImageTexture containerField='backTexture' url='&quot;back.png&quot;'/>"
      "  <MovieTexture containerField='leftTexture' url='&quot;movie.mp4&quot;'/>"
      "</TextureBackground>");
  CHECK(has(g.json, "\"background\":{\"type\":\"TextureBackground\""));
  CHECK(has(g.json, "\"transparency\":0.5,\"faces\":{\"front\":0,\"back\":1}"));
  CHECK(has(g.json, "\"images\":[{\"bufferView\":0,\"mimeType\":\"image/png\"},{\"uri\":\"back.png\"}]"));
  CHECK(g.bin.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0);
  CHECK(g.report.embeddedImages == 1);
  CHECK(g.report.externalImages == 1);
  CHECK(g.report.droppedTextures == 1);
}

TEST_CASE("glb: large finite scales retain a finite global and local fog range") {
  const Glb g = exportScene(
      "<Transform scale='1e20 1e20 1e20'><Fog visibilityRange='2'/>"
      "<LocalFog visibilityRange='3'/><LocalFog visibilityRange='1e20'/></Transform>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &scene = member(*json, "scenes").at(0);
  const auto &env = member(member(scene, "extras"), "x3d");
  CHECK(member(member(env, "fog"), "visibilityRange").number / 1e20 == doctest::Approx(2));
  const auto &node = member(*json, "nodes").at(0);
  const auto &locals = member(member(member(node, "extras"), "x3d"), "localFogs").array();
  CHECK(member(locals.at(0), "visibilityRange").number / 1e20 == doctest::Approx(3));
  CHECK(member(locals.at(1), "visibilityRange").number / std::numeric_limits<float>::max() ==
        doctest::Approx(1));
}

TEST_CASE("glb: bound Fog writes its exponential mode and world range") {
  const Glb g = exportScene(
      "<Transform scale='2 2 2'><Fog fogType='EXPONENTIAL' color='0.25 0.5 0.75'"
      " visibilityRange='15'/></Transform><Fog visibilityRange='200'/>");
  CHECK(has(g.json, "\"fog\":{\"fogType\":\"EXPONENTIAL\",\"color\":[0.25,0.5,0.75],"
                    "\"visibilityRange\":30}"));
  CHECK(count(g.json, "\"fogType\"") == 1);
}

TEST_CASE("glb: LocalFog extras follow enclosing placements and leave siblings outside") {
  const Glb g = exportScene(
      "<LocalFog visibilityRange='200'/>"
      "<Transform scale='2 2 2'>"
      "  <Group DEF='Scope'>"
      "    <LocalFog visibilityRange='20'/>"
      "    <LocalFog enabled='false' visibilityRange='99'/>"
      "    <Shape DEF='Inside'><Box/></Shape>"
      "    <Group DEF='Inner'><LocalFog fogType='EXPONENTIAL' visibilityRange='10'/>"
      "      <Shape DEF='Nested'><Box/></Shape>"
      "    </Group>"
      "  </Group>"
      "</Transform>"
      "<Transform translation='10 0 0'><Group USE='Scope'/></Transform>"
      "<Shape DEF='Outside'><Box/></Shape>"
      "<Group DEF='Empty'><LocalFog visibilityRange='55'/></Group>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &nodes = member(*json, "nodes").array();
  const auto &scene = member(*json, "scenes").at(0);
  auto fogsOf = [](const x3d::json::Value &owner) {
    CHECK(member(member(member(owner, "extras"), "x3d"), "format").number == 1);
    return member(member(member(owner, "extras"), "x3d"), "localFogs").array();
  };
  REQUIRE(fogsOf(scene).size() == 1);
  CHECK(member(fogsOf(scene)[0], "visibilityRange").number == 200);
  const auto &roots = member(scene, "nodes").array();
  REQUIRE(roots.size() == 4);
  for (std::size_t i = 0; i < 2; ++i) {
    const auto &scope = nodes.at(static_cast<std::size_t>(roots[i].number));
    CHECK(member(scope, "name").str() == "Scope");
    const auto &fogs = fogsOf(scope);
    REQUIRE(fogs.size() == 1);
    CHECK(member(fogs[0], "visibilityRange").number == (i == 0 ? 40 : 20));
    const auto &children = member(scope, "children").array();
    REQUIRE(children.size() == 2);
    CHECK(member(nodes.at(static_cast<std::size_t>(children[0].number)), "name").str() == "Inside");
    const auto &inner = nodes.at(static_cast<std::size_t>(children[1].number));
    CHECK(member(inner, "name").str() == "Inner");
    CHECK(member(fogsOf(inner).at(0), "fogType").str() == "EXPONENTIAL");
    CHECK(member(fogsOf(inner).at(0), "visibilityRange").number == (i == 0 ? 20 : 10));
  }
  const auto &outside = nodes.at(static_cast<std::size_t>(roots[2].number));
  CHECK(member(outside, "name").str() == "Outside");
  CHECK(!outside.member("extras"));
  const auto &empty = nodes.at(static_cast<std::size_t>(roots[3].number));
  CHECK(member(empty, "name").str() == "Empty");
  CHECK(member(fogsOf(empty).at(0), "visibilityRange").number == 55);
}

TEST_CASE("glb: reference lists and collision proxies create no extra fog placements") {
  const Glb g = exportScene(
      "<Collision><Group containerField='proxy'><LocalFog visibilityRange='80'/></Group>"
      "<Shape><Box/></Shape></Collision>"
      "<MetadataSet><LocalFog containerField='value' visibilityRange='90'/></MetadataSet>"
      "<HAnimHumanoid><HAnimJoint DEF='J' containerField='skeleton'>"
      "<HAnimSegment><LocalFog visibilityRange='12'/><Shape><Box/></Shape></HAnimSegment>"
      "</HAnimJoint><HAnimJoint USE='J' containerField='joints'/></HAnimHumanoid>");
  CHECK(count(g.json, "\"localFogs\"") == 1);
  CHECK(has(g.json, "\"visibilityRange\":12"));
  const auto json = x3d::json::parseComplete(g.json);
  const auto &scene = member(*json, "scenes").at(0);
  CHECK_FALSE(scene.member("extras"));
}

TEST_CASE("glb: a fog scope keeps a static light's extracted world pose") {
  const Glb g = exportScene(
      "<Viewpoint position='10 0 0'/>"
      "<Group DEF='Scope'><LocalFog visibilityRange='20'/>"
      "  <Billboard><PointLight location='0 0 2'/></Billboard>"
      "</Group>");
  REQUIRE(g.report.lights == 1);
  const auto json = x3d::json::parseComplete(g.json);
  const auto &nodes = member(*json, "nodes").array();
  const auto &scope = nodes.at(0);
  CHECK(member(scope, "name").str() == "Scope");
  const auto light = static_cast<std::size_t>(member(scope, "children").at(0).number);
  const auto &p = member(nodes.at(light), "translation").array();
  CHECK(p.at(0).number == doctest::Approx(2));
  CHECK(std::fabs(p.at(2).number) < 1e-6);
}

TEST_CASE("glb: a scene with no viewpoint or light writes neither section") {
  const Glb g = exportScene("<Shape><Box/></Shape>");
  CHECK(g.report.cameras == 0);
  CHECK(g.report.lights == 0);
  CHECK(!has(g.json, "\"cameras\""));
  CHECK(!has(g.json, "\"extras\""));
  CHECK(!has(g.json, "KHR_lights_punctual"));
}

TEST_CASE("glb: spot cones stay within pi/2 as written") {
  const Glb g = exportScene("<SpotLight beamWidth='1.5707964' cutOffAngle='1.5707964'/>");
  const auto json = x3d::json::parseComplete(g.json);
  REQUIRE(json);
  const auto &light = member(member(member(*json, "extensions"), "KHR_lights_punctual"), "lights").at(0);
  const auto &spot = member(light, "spot");
  CHECK(member(spot, "outerConeAngle").number <= std::numbers::pi / 2);
  CHECK(member(spot, "innerConeAngle").number < member(spot, "outerConeAngle").number);
}

TEST_CASE("glb: a light with no radius lights nothing and is left out") {
  // Without a range a glTF light would reach everything.
  const Glb g = exportScene("<PointLight radius='0'/><PointLight radius='2'/>"
                            "<SpotLight radius='0'/><DirectionalLight/>");
  CHECK(g.report.lights == 2);
  CHECK(count(g.json, "\"range\":") == 1);
}

TEST_SUITE_END();
