#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "cpuraster/SceneRender.hpp"

#include "doctest/doctest.h"

#include <fstream>
#include <iterator>
#include <utility>
#include <vector>

namespace cr = x3d::cpuraster;
namespace rt = x3d::runtime;

namespace {

std::string readFile(const std::string &path) {
  std::ifstream file(path, std::ios::binary);
  REQUIRE(file.is_open());
  return {std::istreambuf_iterator<char>{file},
          std::istreambuf_iterator<char>{}};
}

void replace(std::string &text, const std::string &from,
             const std::string &to) {
  const auto pos = text.find(from);
  REQUIRE(pos != std::string::npos);
  text.replace(pos, from.size(), to);
}

cr::Framebuffer render(const std::string &xml, int width = 64,
                       int height = 48, int samples = 1) {
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
  session->context().setSurface({width, height});
  session->extractor().fullSnapshot();
  cr::RenderOptions options;
  options.width = width;
  options.height = height;
  options.samples = samples;
  return cr::renderScene(session->context(), session->extractor(), options);
}

void checkPixel(const cr::Framebuffer &frame, int x, int y,
                cr::glsl::vec3 expected) {
  CAPTURE(x);
  CAPTURE(y);
  const auto actual = frame.colorAt(x, y);
  CHECK(actual.x == doctest::Approx(expected.x).epsilon(0.005));
  CHECK(actual.y == doctest::Approx(expected.y).epsilon(0.005));
  CHECK(actual.z == doctest::Approx(expected.z).epsilon(0.005));
}

} // namespace

TEST_CASE("reverse depth preserves distant detail and honours finite limits") {
  const auto dir = std::string(X3D_CPURASTER_TEST_DIR) + "/../../web/webgpu/scenes/reverse-z/";
  for (int samples : {1, 4}) {
    CAPTURE(samples);
    auto xml = readFile(dir + "ten-km.x3d");
    const auto pair = render(xml, 96, 96, samples);
    replace(xml, "visibilityLimit=\"50000\"", "visibilityLimit=\"0\"");
    const auto infinitePair = render(xml, 96, 96, samples);
    const auto unlimited = render(readFile(dir + "unlimited.x3d"), 96, 96, samples);
    const auto finite = render(readFile(dir + "finite.x3d"), 96, 96, samples);
    for (int k = 0; k < samples; ++k) {
      CHECK(pair.sampleDepth(48, 48, k) * 10000 ==
            doctest::Approx(0.1 * 40000 / 49999.9).epsilon(1e-7));
      CHECK(infinitePair.sampleDepth(48, 48, k) * 10000 == doctest::Approx(0.1).epsilon(1e-7));
      CHECK(unlimited.sampleDepth(48, 48, k) * 5000 == doctest::Approx(0.1).epsilon(1e-7));
      CHECK(unlimited.sampleDepth(84, 48, k) * 50000 == doctest::Approx(0.1).epsilon(1e-7));
      CHECK(finite.sampleDepth(72, 48, k) == 0);
    }
    checkPixel(pair, 48, 48, {0, 1, 0});
    checkPixel(infinitePair, 48, 48, {0, 1, 0});
    checkPixel(unlimited, 48, 48, {0, 1, 0});
    checkPixel(unlimited, 84, 48, {0, 0, 1});
    checkPixel(finite, 24, 48, {0, 1, 0});
    checkPixel(finite, 72, 48, {0, 0, 0});
  }
}

TEST_CASE("orthographic depth fits each unlimited view and respects a finite farDistance") {
  std::string scene = R"(<X3D profile='Full' version='4.1'><Scene>
    <OrthoViewpoint position='0 0 50000' nearDistance='1'/>
    <Background skyColor='0 0 0'/>
    <Shape><Appearance><UnlitMaterial emissiveColor='0 1 0'/></Appearance><Rectangle2D/></Shape>
  </Scene></X3D>)";
  const auto frame = render(scene);
  checkPixel(frame, 32, 24, {0, 1, 0});
  CHECK(frame.depth(32, 24) == doctest::Approx(50000.0 / 99999.0));
  replace(scene, "<OrthoViewpoint", "<OrthoViewpoint farDistance='40000'");
  checkPixel(render(scene), 32, 24, {0, 0, 0});
}

TEST_CASE("CPU renderer rejects placements before material setup in the item's view") {
  const auto scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <OrthoViewpoint position='0 0 5' fieldOfView='-2 -2 2 2' nearDistance='1' farDistance='8'/>
    <Transform translation='12 0 0'><Shape DEF='Shared'><Box/></Shape></Transform>
    <Transform translation='-12 0 0'><Shape USE='Shared'/></Transform>
    <Transform translation='0 12 0'><Shape USE='Shared'/></Transform>
    <Transform translation='0 -12 0'><Shape USE='Shared'/></Transform>
    <Transform translation='0 0 6'><Shape USE='Shared'/></Transform>
    <Transform translation='0 0 -6'><Shape USE='Shared'/></Transform>
    <Group>
      <ClipPlane plane='0 1 0 0'/>
      <ClipPlane plane='1 0 0 -2'/>
      <Shape USE='Shared'/>
    </Group>
    <ClipPlane enabled='false' plane='0 1 0 -10'/>
    <Transform translation='2.5 0 0' scale='-1 1 1'><Shape USE='Shared'/></Transform>
    <Viewport clipBoundary='0 1 0 0.25'>
      <Transform translation='-5 0 0'><Shape USE='Shared'/></Transform>
    </Viewport>
  </Scene></X3D>)";
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(scene));
  session->context().setSurface({64, 64});
  REQUIRE(session->fullSnapshot().added.size() == 9);
  cr::RenderOptions options;
  options.width = options.height = 64;
  std::vector<float> draws;
  options.authorShaderFor = [&](const auto &item, const auto &, bool) {
    draws.push_back(item.worldTransform.m[12]);
    return cr::FragmentShader{};
  };
  const auto frame = cr::renderScene(session->context(), session->extractor(), options);
  CHECK(draws == std::vector<float>{2.5f, -5.0f});
  checkPixel(frame, 60, 32, {1, 1, 1});
  checkPixel(frame, 12, 8, {1, 1, 1});
}

TEST_CASE("CPU renderer retains clipped placements whose edge samples can still pass") {
  // At width 16, x=0.0625 is the centre of pixel 8. Coverage snaps the
  // left edge at 0.065 onto that centre. ClipPlane tests interpolate
  // at the original coordinates and can pass outside the vertex bounds.
  auto edge = [](const std::string &plane, const std::string &points, int samples) {
    const auto xml = R"(<X3D profile='Full' version='4.0'><Scene>
      <OrthoViewpoint position='0 0 5' fieldOfView='-1 -1 1 1' nearDistance='0.1' farDistance='6'/>
      <Background skyColor='0 0 0'/>)" + plane + R"(
      <Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance>
        <IndexedFaceSet coordIndex='0 1 2 3 -1'><Coordinate point=')" + points +
        "'/></IndexedFaceSet></Shape></Scene></X3D>";
    auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
    session->context().setSurface({16, 16});
    session->fullSnapshot();
    cr::RenderOptions options;
    options.width = options.height = 16;
    options.samples = samples;
    const auto frame = cr::renderScene(session->context(), session->extractor(), options);
    return frame.resolved()[(8 * 16 + 8) * 4];
  };
  CHECK(edge("<ClipPlane plane='-1 0 0 0.063'/>",
             "0.065 -1 0, 1 -1 0, 1 1 0, 0.065 1 0", 1) == 255);
  CHECK(edge("", "0.065 -1 -1.001, 1 -1 -4, 1 1 -4, 0.065 1 -1.001", 1) == 0);
  // A sample left of the right edge is covered, but the pixel centre
  // (where ClipPlane is evaluated) is to the right of the plane.
  CHECK(edge("<ClipPlane plane='1 0 0 -0.05'/>",
             "-1 -1 0, 0.03 -1 0, 0.03 1 0, -1 1 0", 4) == 64);
}

TEST_CASE("CPU renderer depth-tests off-axis Billboard ScreenGroup pixels") {
  std::string scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint position='0 0 10' fieldOfView='1.5707963'/>
    <Transform translation='0 0 -2'><Shape>
      <Appearance><UnlitMaterial emissiveColor='0 0 1'/></Appearance>
      <Box size='20 20 0.01'/>
    </Shape></Transform>
    <Transform translation='4 0 0'><Billboard axisOfRotation='0 0 0'><ScreenGroup>
      <Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance>
        <Box size='20 12 0.01'/>
      </Shape>
    </ScreenGroup></Billboard></Transform>
    <Transform translation='2.08 0 2'><Shape>
      <Appearance><UnlitMaterial emissiveColor='0 1 0'/></Appearance>
      <Box size='0.96 2 0.01'/>
    </Shape></Transform>
  </Scene></X3D>)";
  const auto frame = render(scene, 100, 100);
  checkPixel(frame, 58, 50, {0, 0, 1}); // outside the label
  checkPixel(frame, 62, 50, {0, 1, 0}); // foreground geometry occludes the label
  checkPixel(frame, 70, 50, {1, 0, 0}); // label occludes background geometry
  checkPixel(frame, 79, 50, {1, 0, 0}); // last column of the twenty-pixel label
  checkPixel(frame, 80, 50, {0, 0, 1});
  checkPixel(frame, 70, 55, {1, 0, 0});
  checkPixel(frame, 70, 56, {0, 0, 1});

  replace(scene, "position='0 0 10'", "position='0 0 20'");
  const auto distant = render(scene, 100, 100);
  checkPixel(distant, 49, 53, {0, 0, 1});
  checkPixel(distant, 50, 53, {1, 0, 0});
  checkPixel(distant, 69, 53, {1, 0, 0});
  checkPixel(distant, 70, 53, {0, 0, 1});
}

TEST_CASE("CPU renderer composites LayerSet backgrounds and geometry in "
          "viewport order") {
  const std::string dir = X3D_CPURASTER_TEST_DIR;
  auto scene = readFile(dir + "/assets/layer_compositing.x3d");

  SUBCASE("golden frame replaces color and depth inside the second layer's "
          "viewport") {
    const auto frame = render(scene);
    std::string ppm = "P6\n64 48\n255\n";
    for (int y = frame.height() - 1; y >= 0; --y)
      for (int x = 0; x < frame.width(); ++x) {
        const auto offset = (y * frame.width() + x) * 4;
        ppm.append(
            reinterpret_cast<const char *>(frame.pixels().data() + offset), 3);
      }
    const auto golden = readFile(dir + "/golden/layer_compositing.ppm");
    CHECK(std::equal(ppm.begin(), ppm.end(), golden.begin(), golden.end()));
    checkPixel(frame, 31, 24, {0, 1, 0});
    checkPixel(frame, 32, 24, {1, 1, 0});
    checkPixel(frame, 48, 40, {0, 0, 1});
  }
  SUBCASE("the active layer does not affect compositing") {
    const auto first = render(scene);
    replace(scene, "activeLayer='1'", "activeLayer='2'");
    CHECK(render(scene).pixels() == first.pixels());
  }
  SUBCASE("reversing order paints the full-size first layer on top") {
    replace(scene, "order='1 2'", "order='2 1'");
    const auto frame = render(scene);
    checkPixel(frame, 48, 24, {0, 1, 0});
    checkPixel(frame, 48, 40, {1, 0, 0});
  }
  SUBCASE("layer zero can cover the frame with a background and no geometry") {
    replace(scene, "order='1 2'", "order='1 2 0'");
    const auto frame = render(scene);
    checkPixel(frame, 16, 24, {1, 0, 1});
    checkPixel(frame, 48, 40, {1, 0, 1});
  }
  SUBCASE(
      "missing background preserves earlier color and clears earlier depth") {
    replace(scene, "<Background skyColor='0 0 1'/>", "");
    const auto frame = render(scene, 63);
    checkPixel(frame, 30, 24, {0, 1, 0});
    checkPixel(frame, 31, 24, {1, 1, 0});
    checkPixel(frame, 48, 30, {0, 1, 0});
    checkPixel(frame, 48, 40, {1, 0, 0});
  }
  SUBCASE("TextureBackground blends its color at the layer's opacity") {
    replace(scene, "<Background skyColor='0 0 1'/>",
            "<TextureBackground skyColor='0 0 1' transparency='0.5'/>");
    checkPixel(render(scene), 48, 40, {0.502f, 0, 0.502f});
  }
  SUBCASE("repeating a translucent layer blends it twice") {
    replace(scene, "order='1 2'", "order='1 2 99 2'");
    replace(scene, "<Background skyColor='0 0 1'/>",
            "<TextureBackground skyColor='0 0 1' transparency='0.5'/>");
    checkPixel(render(scene), 48, 40, {0.25f, 0, 0.75f});
  }
  SUBCASE("a USE in another layer slot draws the same geometry and bindings") {
    replace(scene, "<Layer>", "<Layer DEF='World'>");
    replace(scene, "</LayerSet>", "<Layer USE='World'/></LayerSet>");
    replace(scene, "order='1 2'", "order='2 3'");
    const auto frame = render(scene);
    checkPixel(frame, 48, 24, {0, 1, 0});
    checkPixel(frame, 48, 40, {1, 0, 0});
  }
  SUBCASE("invisible and empty layers preserve the accumulated frame") {
    replace(scene, "<Layer>", "<Layer visible='false'>");
    checkPixel(render(scene), 16, 24, {0, 0, 0});
    replace(scene, "<Layer visible='false'>", "<Layer>");
    replace(scene, "<LayoutLayer>", "<LayoutLayer visible='false'>");
    const auto hidden = render(scene);
    checkPixel(hidden, 48, 24, {0, 1, 0});
    replace(scene, "<LayoutLayer visible='false'>", "<LayoutLayer>");
    replace(scene, "0.5 1 0 1", "0.8 0.2 0 1");
    CHECK(render(scene).pixels() == hidden.pixels());
  }
  SUBCASE("panorama alpha is independent of the sky and ground transparency") {
    replace(scene, "<Background skyColor='0 0 1'/>",
            "<TextureBackground skyColor='0 0 1' transparency='1'>"
            "<PixelTexture containerField='frontTexture' image='1 1 4 0x00ff0080'/>"
            "</TextureBackground>");
    checkPixel(render(scene), 48, 40, {0.498f, 0.502f, 0});
    replace(scene, "transparency='1'", "transparency='0.5'");
    checkPixel(render(scene), 48, 40, {0.249f, 0.502f, 0.249f});
  }
  SUBCASE("nearDistance takes precedence over half the avatar radius") {
    replace(scene, "<LayoutLayer>", "<LayoutLayer><NavigationInfo avatarSize='24 1.6 0.75'/>");
    checkPixel(render(scene), 48, 24, {0, 0, 1});
    replace(scene, "position='6 0 10'", "position='6 0 10' nearDistance='1'");
    checkPixel(render(scene), 48, 24, {1, 1, 0});
  }
  SUBCASE("a layer without a far limit includes geometry beyond the default far plane") {
    replace(scene, "position='6 0 10'", "position='6 0 30000' nearDistance='12000'");
    checkPixel(render(scene), 48, 24, {1, 1, 0});
    replace(scene, "6 0 30000", "6 0 8000");
    checkPixel(render(scene), 48, 24, {0, 0, 1});
  }
  SUBCASE("the upper layer uses its own rotated panorama") {
    replace(scene, "<Background skyColor='0 0 1'/>",
            "<Transform rotation='0 1 0 3.14159265'>"
            "<TextureBackground skyColor='0 0 1'>"
            "<PixelTexture containerField='backTexture' image='1 1 3 0x00ffff'/>"
            "</TextureBackground></Transform>");
    const auto frame = render(scene);
    checkPixel(frame, 48, 40, {0, 1, 1});
    checkPixel(frame, 16, 40, {1, 0, 0});
  }
  SUBCASE("Fog and NavigationInfo follow the drawing layer") {
    replace(scene, "<Background skyColor='0 0 1'/>",
            "<Background skyColor='0 0 1'/><Fog color='0 1 1' "
            "visibilityRange='1'/>");
    checkPixel(render(scene), 48, 24, {0, 1, 1});
    checkPixel(render(scene), 16, 24, {0, 1, 0});

    replace(scene, "<Fog", "<NavigationInfo visibilityLimit='5'/><Fog");
    checkPixel(render(scene), 48, 24, {0, 0, 1});
    replace(scene, "position='6 0 10'", "position='6 0 10' farDistance='20'");
    checkPixel(render(scene), 48, 24, {0, 1, 1});
  }
  SUBCASE("both sky and ground ramps are sampled in the bound background frame") {
    replace(scene, "<Background skyColor='0 0 1'/>",
            "<Transform rotation='1 0 0 0.78539816'>"
            "<Background skyColor='1 0 0  0 0 1' skyAngle='3.14159265' "
            "groundColor='0 1 0  1 1 0' groundAngle='1.57079633'/></Transform>");
    checkPixel(render(scene), 48, 40, {0.5f, 1, 0});
    replace(scene, "1 0 0 0.78539816", "1 0 0 -0.78539816");
    checkPixel(render(scene), 48, 40, {0.75f, 0, 0.25f});
  }
  SUBCASE("a bound NavigationInfo can turn off the layer's headlight") {
    replace(scene, "<UnlitMaterial emissiveColor='1 1 0'/>",
            "<Material diffuseColor='1 1 0'/>");
    checkPixel(render(scene), 48, 24, {1, 1, 0});
    replace(
        scene, "<Background skyColor='0 0 1'/>",
        "<Background skyColor='0 0 1'/><NavigationInfo headlight='false'/>");
    replace(scene, "<Background skyColor='1 0 0'/>",
            "<Background skyColor='1 0 0'/><DirectionalLight global='true'/>");
    checkPixel(render(scene), 48, 24, {0, 0, 0});
  }
}

TEST_CASE(
    "CPU renderer draws pixel layout frames into their composed viewport") {
  const auto frame = render(R"xml(
    <X3D profile='Full' version='4.0'><Scene>
      <LayerSet order='1'>
        <LayoutLayer>
          <Viewport clipBoundary='0.5 1 0 1'/>
          <Background skyColor='0 0 0'/>
          <LayoutGroup>
            <Viewport clipBoundary='0 1 0.5 1'/>
            <Layout scaleMode='"PIXEL"'/>
            <Shape>
              <Appearance><UnlitMaterial emissiveColor='1 1 1'/></Appearance>
              <Rectangle2D size='8 8'/>
            </Shape>
          </LayoutGroup>
        </LayoutLayer>
      </LayerSet>
    </Scene></X3D>
  )xml",
                            100, 80);
  int whitePixels = 0;
  for (int y = 0; y < frame.height(); ++y)
    for (int x = 0; x < frame.width(); ++x)
      if (frame.colorAt(x, y).x > 0.99f)
        ++whitePixels;
  CHECK(whitePixels == 64);
  checkPixel(frame, 75, 60, {1, 1, 1});
  checkPixel(frame, 75, 40, {0, 0, 0});
}

TEST_CASE("layer pointer rays use displayed viewports, clip distances and active camera") {
  namespace layers = x3d::examples;
  auto xml = readFile(std::string(X3D_CPURASTER_TEST_DIR) + "/assets/layer_compositing.x3d");
  replace(xml, "activeLayer='1'", "activeLayer='2'");
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
  auto &ctx = session->context();
  auto &extractor = session->extractor();
  extractor.fullSnapshot();
  auto passes = layers::planLayers(extractor, 128, 96, [](auto) { return true; });
  REQUIRE(passes.size() == 2);
  auto &overlay = passes.back();
  overlay.layer.camera.nearPlane = 1;
  auto feed = [&](double x, double y) {
    layers::feedLayerPointer(ctx, passes, x, y, 64, 48, 128, 96);
  };
  feed(48, 24);
  const auto &state = ctx.pointerState();
  REQUIRE(state.layerRays.size() == 2);
  CHECK(state.screenX == doctest::Approx(0.5));
  CHECK(state.screenY == doctest::Approx(0.5));
  CHECK(state.ray.origin.x == doctest::Approx(6));
  CHECK(state.ray.origin.z == doctest::Approx(9));
  REQUIRE(ctx.pickPointer().hit);
  CHECK(ctx.pickPointer().layer == overlay.layer.node);
  overlay.layer.camera.farPlane = 5;
  feed(48, 24);
  REQUIRE(ctx.pickPointer().hit);
  CHECK(ctx.pickPointer().layer == passes.front().layer.node);
  overlay.layer.camera.farPlane = 100;
  overlay.layer.pickable = false;
  feed(48, 24);
  CHECK(ctx.pickPointer().layer == passes.front().layer.node);
  overlay.layer.pickable = true;

  feed(32, 0); // inclusive top-left edge at 2x framebuffer scale
  CHECK(state.present);
  CHECK(state.layerRays.back().pickDistance > 0);
  CHECK(state.screenX == doctest::Approx(0));
  CHECK(state.screenY == doctest::Approx(1));
  feed(31, 24); // keep the overlay bearing for a grabbed drag
  CHECK(state.layerRays.back().pickDistance == 0);
  CHECK(state.rayFor(overlay.layer.node).origin.x < 5);
  overlay.layer.camera.ortho = false;
  feed(56, 12);
  CHECK(state.ray.direction.x > 0);
  CHECK(state.ray.direction.y > 0);
  CHECK(state.ray.direction.z < 0);
  CHECK(std::hypot(state.ray.direction.x, state.ray.direction.y, state.ray.direction.z) ==
        doctest::Approx(1));
  CHECK(state.ray.origin.z == doctest::Approx(9));
  feed(64, 24);
  CHECK_FALSE(state.present);
  feed(48, 48);
  CHECK_FALSE(state.present);
  layers::feedLayerPointer(ctx, passes, 0, 0, 0, 0, 0, 0);
  CHECK_FALSE(state.present);
  CHECK(state.layerRays.empty());
}

TEST_CASE("layer pass membership follows USE, light placements and the live item set") {
  namespace layers = x3d::examples;
  auto xml = readFile(std::string(X3D_CPURASTER_TEST_DIR) + "/assets/layer_compositing.x3d");
  replace(xml, "<Layer>", "<Layer DEF='Shared'><DirectionalLight/><PointLight/><SpotLight/>");
  replace(xml, "<LayoutLayer>", "<LayoutLayer><SpotLight/>");
  replace(xml, "</LayerSet>", "<Layer USE='Shared'/></LayerSet>");
  replace(xml, "order='1 2'", "order='2 3 3'");
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
  auto &extractor = session->extractor();
  extractor.fullSnapshot();
  const auto passes = layers::planLayers(extractor, 64, 48, [&](auto id) {
    return extractor.item(id).layer == 1;
  });
  REQUIRE(passes.size() == 3);
  CHECK(passes[0].items.empty());
  REQUIRE(passes[0].lights.size() == 1);
  CHECK(passes[0].lights[0].type == rt::extract::LightDesc::Type::Spot);
  REQUIRE(passes[1].items.size() == 1);
  CHECK(passes[1].lights.size() == 3);
  CHECK(passes[1].items == passes[2].items);
  CHECK(passes[1].layer.ordinal == 3);
  CHECK(passes[2].layer.ordinal == 3);
}

TEST_CASE("camera projection preserves small displaced ortho extents and large clip distances") {
  namespace layers = x3d::examples;
  rt::extract::CameraDesc camera;
  camera.ortho = true;
  camera.orthoFieldOfView = {2e-8f, -1e-8f, 4e-8f, 1e-8f};
  const auto p = x3d::runtime::extract::projection(camera, 2);
  CHECK(p.m[0] == doctest::Approx(5e7));
  CHECK(p.m[5] == doctest::Approx(1e8));
  CHECK(p.m[12] == doctest::Approx(-1.5));
  camera.ortho = false;
  camera.fieldOfView = 1.57079632679f;
  camera.nearPlane = 1e20f;
  camera.farPlane = 2e20f;
  const auto portrait = x3d::runtime::extract::projection(camera, 0.5f);
  CHECK(portrait.m[0] == doctest::Approx(1));
  CHECK(portrait.m[5] == doctest::Approx(0.5));
  CHECK(portrait.m[14] == doctest::Approx(-4e20));
}

TEST_CASE("CPU renderer centers off-axis orthographic geometry with uniform pixel scale") {
  const std::string scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <Background skyColor='0 0 1'/>
    <OrthoViewpoint fieldOfView='2 -3 6 -1'/>
    <Transform translation='4 -2 0'>
      <Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance>
        <Box size='1 1 1'/>
      </Shape>
    </Transform>
  </Scene></X3D>)";
  const auto wide = render(scene, 120, 60);
  const auto tall = render(scene, 60, 120);
  for (const auto *image : {&wide, &tall}) {
    const int cx = image->width() / 2, cy = image->height() / 2;
    const int inside = image->width() > image->height() ? 14 : 6;
    const int outside = inside + 3;
    checkPixel(*image, cx, cy, {1, 0, 0});
    checkPixel(*image, cx - inside, cy, {1, 0, 0});
    checkPixel(*image, cx, cy + inside, {1, 0, 0});
    checkPixel(*image, cx + outside, cy, {0, 0, 1});
    checkPixel(*image, cx, cy - outside, {0, 0, 1});
  }
}

TEST_CASE("CPU Text samples appearance and glyph coverage independently after a texture transform") {
  const std::string scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <Background skyColor='0 0 1'/>
    <OrthoViewpoint fieldOfView='-1 -1 1 1'/>
    <Shape>
      <Appearance>
        <UnlitMaterial emissiveColor='1 1 1'/>
        <PixelTexture image='2 1 3 0xff0000 0x00ff00'>
          <TextureProperties boundaryModeS='CLAMP_TO_EDGE'
            magnificationFilter='NEAREST_PIXEL' minificationFilter='NEAREST_PIXEL'/>
        </PixelTexture>
        <TextureTransform DEF='Map'/>
      </Appearance>
      <Text string='"X"'><FontStyle justify='"END" "FIRST"'/></Text>
    </Shape>
  </Scene></X3D>)";
  rt::SessionOptions sessionOptions;
  sessionOptions.meshOptions.fontMetrics = [](const rt::extract::FontKey &) {
    rt::extract::GlyphMetrics glyph;
    glyph.advanceEm = 1.0f;
    glyph.hasAtlasUv = true;
    glyph.u0 = 0.125f;
    glyph.u1 = 0.875f;
    glyph.v1 = 1.0f;
    return rt::extract::GlyphResult::makeReady(glyph);
  };
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(scene),
                                             std::move(sessionOptions));
  session->context().setSurface({64, 64});
  const auto initial = session->fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  const auto id = initial.added.front();
  const auto initialMesh = session->extractor().item(id).mesh;

  cr::RenderOptions options;
  options.width = options.height = 64;
  auto draw = [&] {
    return cr::renderScene(session->context(), session->extractor(), options);
  };
  const auto cells = draw();
  checkPixel(cells, 8, 32, {1, 0, 0});
  checkPixel(cells, 24, 32, {0, 1, 0});

  const std::uint8_t coverage[] = {255, 255, 255, 255, 255, 255, 255, 0};
  const auto atlas = cr::Texture::fromRGBA8(coverage, 2, 1, false, false, false);
  options.glyphAtlas = &atlas;
  const auto glyph = draw();
  checkPixel(glyph, 8, 32, {1, 0, 0});
  checkPixel(glyph, 24, 32, {0, 0, 1});

  const auto transform = session->scene().resolve("Map");
  REQUIRE(transform);
  REQUIRE(session->context().writeField(transform.get(), "translation",
                                        x3d::core::SFVec2f{0.5f, 0}) ==
          rt::FieldWriteResult::Ok);
  session->tick(1);
  const auto delta = session->delta();
  REQUIRE(delta.updatedGeometry.size() == 1);
  CHECK(delta.updatedGeometry.front() == id);
  const auto updatedMesh = session->extractor().item(id).mesh;
  CHECK(updatedMesh->texcoords == initialMesh->texcoords);
  CHECK(updatedMesh->texcoordSets.at(0).at(0).x == doctest::Approx(0.5f));

  const auto transformed = draw();
  checkPixel(transformed, 8, 32, {0, 1, 0});
  checkPixel(transformed, 24, 32, {0, 0, 1});
}

TEST_CASE("CPU raster composites intensity-alpha and RGBA volume texels") {
  struct TexelCase {
    const char *image;
    cr::glsl::vec3 expected;
  };
  const TexelCase cases[] = {
      {"1 1 1 1 0x40", {64.0f / 255, 64.0f / 255, 64.0f / 255}},
      {"2 1 1 1 0xff80", {128.0f / 255, 128.0f / 255, 1}},
      {"3 1 1 1 0xff4000", {1, 64.0f / 255, 0}},
      {"4 1 1 1 0xff000080", {128.0f / 255, 0, 127.0f / 255}},
  };
  for (const auto &test : cases) {
    CAPTURE(test.image);
    const auto scene = std::string{R"(<X3D profile='Full' version='4.0'><Scene>
      <Background skyColor='0 0 1'/>
      <OrthoViewpoint fieldOfView='-1 -1 1 1'/>
      <Shape>
        <Appearance alphaMode='BLEND'>
          <UnlitMaterial emissiveColor='1 1 1'/>
          <PixelTexture3D image=')"} + test.image + R"('/>
        </Appearance>
        <TriangleSet><Coordinate point='-1 -1 0, 1 -1 0, 0 1 0'/></TriangleSet>
      </Shape>
    </Scene></X3D>)";
    checkPixel(render(scene, 64, 64), 32, 32, test.expected);
  }
}

TEST_CASE("CPU renderer headlight follows viewer rotation and honors NavigationInfo across profiles") {
  for (const std::string profile : {"Interchange", "Interactive", "Immersive", "MPEG4Interactive",
                                    "CADInterchange", "MedicalInterchange", "Full"}) {
    for (const bool rotated : {false, true}) {
      for (const bool enabled : {false, true}) {
        CAPTURE(profile);
        CAPTURE(rotated);
        CAPTURE(enabled);
        const std::string view = rotated
            ? "<Viewpoint position='10 0 0' orientation='0 1 0 1.57079633'/>"
            : "<Viewpoint position='0 0 10'/>";
        const std::string nav = enabled ? "<NavigationInfo/>" : "<NavigationInfo headlight='false'/>";
        const auto frame = render("<X3D version='4.0' profile='" + profile + "'><Scene>" +
            view + nav + R"(
  <Shape><Appearance><Material diffuseColor='0.2 0.5 0.8' ambientIntensity='1'/></Appearance>
    <Box/>
  </Shape>
</Scene></X3D>)");
        checkPixel(frame, frame.width() / 2, frame.height() / 2,
                   enabled ? cr::glsl::vec3{0.2f, 0.5f, 0.8f} : cr::glsl::vec3{0, 0, 0});
      }
    }
  }
}

TEST_CASE("CPU renderer applies scaled NavigationInfo near and far planes to the collision volume") {
  for (const bool limited : {false, true}) {
    CAPTURE(limited);
    const auto scene = std::string(R"(<X3D profile='Full' version='4.0'><Scene>
  <Background skyColor='0 0 0'/>
  <Transform scale='2 2 2'><Viewpoint position='0 0 0'/></Transform>
  <NavigationInfo avatarSize='1 1.6 0.75' visibilityLimit=')") + (limited ? "4" : "0") + R"('/>
  <Transform translation='0 0 -0.5'>
    <Shape><Appearance><UnlitMaterial emissiveColor='1 1 0'/></Appearance><Box size='0.2 0.2 0.1'/></Shape>
  </Transform>
  <Transform translation='0 0 -1.5'>
    <Shape><Appearance><UnlitMaterial emissiveColor='0 1 0'/></Appearance><Box size='0.2 0.4 0.1'/></Shape>
  </Transform>
  <Collision><Transform translation='0 0 -3'>
    <Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance><Box size='1 1 0.1'/></Shape>
  </Transform></Collision>
  <Transform translation='1.25 0 -6'>
    <Shape><Appearance><UnlitMaterial emissiveColor='1 1 1'/></Appearance><Box size='0.5 0.5 0.1'/></Shape>
  </Transform>
  <Transform translation='3 0 -10'>
    <Shape><Appearance><UnlitMaterial emissiveColor='0 0 1'/></Appearance><Box size='0.7 0.7 0.1'/></Shape>
  </Transform>
</Scene></X3D>)";
    const auto frame = render(scene, 72, 72);
    checkPixel(frame, 36, 36, {0, 1, 0}); // inside the avatar, past the near plane
    checkPixel(frame, 24, 36, {1, 0, 0}); // outside the collision radius
    checkPixel(frame, 54, 36, {1, 1, 1}); // six world units is inside the scaled limit
    checkPixel(frame, 62, 36, limited ? cr::glsl::vec3{0, 0, 0} : cr::glsl::vec3{0, 0, 1});
  }
}

TEST_CASE("regional clears intersect each framebuffer row") {
  cr::Framebuffer frame(3, 2);
  frame.clear({0, 0, 0});
  for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 3; ++x) frame.setDepth(x, y, 1);
  frame.fillColor(-5, -2, 2, 4, {1, 0, 0});
  frame.fillColor(2, 0, 5, 1, {0, 1, 0});
  frame.clearDepth(2, 0, 5, 1);
  frame.clearDepth(3, 1, std::numeric_limits<int>::max(), 1);
  checkPixel(frame, 0, 0, {0, 0, 0});
  checkPixel(frame, 2, 0, {0, 1, 0});
  CHECK(frame.depth(2, 0) == 0);
  CHECK(frame.depth(1, 0) == 1);
  CHECK(frame.depth(0, 1) == 1);
  CHECK(frame.depth(2, 1) == 1);
}

TEST_CASE("line and point footprints stay in their composed viewport") {
  cr::Framebuffer frame(12, 8);
  frame.clear({0, 0, 0});
  cr::Rasterizer raster(frame, {3, 1, 6, 6, 1});
  const auto identity = cr::glsl::mat4::identity();
  rt::extract::CameraDesc camera;
  camera.fieldOfView = 1.5f;
  camera.nearPlane = 1;
  camera.farPlane = 10;
  camera.farLimited = true;
  const cr::glsl::mat4 projection(cr::render_detail::reverseProjection(camera, 1));
  std::vector<cr::Vertex> vertices(2);
  vertices[0].pos = {0, 0, 2}; // behind the eye
  vertices[1].pos = {0, 0, -3};
  raster.drawLines(vertices, {0, 1}, identity, identity, projection, {1, 0, 0, 1},
                   false, 1e20f);
  checkPixel(frame, 2, 4, {0, 0, 0});
  checkPixel(frame, 3, 1, {1, 0, 0});
  checkPixel(frame, 8, 6, {1, 0, 0});
  checkPixel(frame, 9, 4, {0, 0, 0});
  frame.clear({0, 0, 0});
  raster.drawPoints(vertices, {1}, identity, identity, projection, {0, 1, 0, 1},
                    false, 1e20f, {1, 0, 0}, 1, 1e20f);
  checkPixel(frame, 3, 1, {0, 1, 0});
  checkPixel(frame, 8, 6, {0, 1, 0});
  checkPixel(frame, 6, 7, {0, 0, 0});
}

TEST_CASE("pixel layouts use the integer height of a thin viewport") {
  const auto frame = render(R"xml(
    <X3D profile='Full' version='4.0'><Scene><LayerSet order='1'><LayoutLayer>
      <Viewport clipBoundary='0 1 0.249 0.251'/>
      <LayoutGroup><Layout scaleMode='"PIXEL"'/>
        <Shape><Appearance><UnlitMaterial emissiveColor='1 1 1'/></Appearance>
          <Rectangle2D size='8 2'/></Shape>
      </LayoutGroup>
    </LayoutLayer></LayerSet></Scene></X3D>)xml", 100, 80);
  checkPixel(frame, 45, 19, {0, 0, 0});
  checkPixel(frame, 46, 19, {1, 1, 1});
  checkPixel(frame, 53, 19, {1, 1, 1});
  checkPixel(frame, 54, 19, {0, 0, 0});
}

TEST_CASE("nested empty viewports stay empty and full extents fit an int") {
  using namespace rt::extract;
  ViewportFractions reversed{0.75f, 0.25f, 0, 1};
  CHECK(viewportRegion(reversed.nested(reversed), 64, 48).empty());
  const int limit = std::numeric_limits<int>::max();
  const auto full = viewportRegion({}, limit, limit);
  CHECK(full.width == limit);
  CHECK(full.height == limit);
}

TEST_CASE("a LayoutLayer's content is drawn only inside its rectangle (36.4.3)") {
  // A Rectangle2D twice the size of the layer's centred half-size rectangle.
  const auto frame = render(
      "<X3D profile='Full' version='4.0'><Scene><LayerSet order='1'><LayoutLayer>"
      "<Layout containerField='layout' size='0.5' sizeUnits='\"FRACTION\"' "
      "scaleMode='\"FRACTION\"'/>"
      "<Shape><Appearance><Material diffuseColor='0 0 0' emissiveColor='1 0 0'/></Appearance>"
      "<Rectangle2D size='2 2'/></Shape></LayoutLayer></LayerSet></Scene></X3D>");
  // The rectangle spans x 16..47 and y 12..35 of the 64 x 48 frame.
  checkPixel(frame, 16, 12, {1, 0, 0});
  checkPixel(frame, 47, 35, {1, 0, 0});
  for (const auto &at : {std::pair{15, 24}, std::pair{48, 24}, std::pair{32, 11},
                        std::pair{32, 36}, std::pair{2, 2}}) {
    CAPTURE(at.first);
    CAPTURE(at.second);
    CHECK(frame.colorAt(at.first, at.second).x < 0.5f);
  }
}

TEST_CASE("CPU renderer keeps a Layout rectangle at fixed viewport pixels across projections") {
  const std::string scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <LayerSet order='1'><LayoutLayer>
      <Viewport containerField='viewport' clipBoundary='0.25 0.75 0.25 0.75'/>
      <Layout align='"LEFT" "TOP"' sizeUnits='"PIXEL"' size='12 8' scaleMode='"PIXEL"'/>
      <Background skyColor='0 0 1'/>
      <Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance>
        <Rectangle2D size='12 8'/>
      </Shape>
    </LayoutLayer></LayerSet>
  </Scene></X3D>)";
  for (const auto *view : {"", "<OrthoViewpoint position='4 3 12' orientation='0 0 1 0.6' fieldOfView='1 2 5 8'/>",
                          "<Viewpoint position='0 0 -5' orientation='0 1 0 1' fieldOfView='0.48'/>"}) {
    CAPTURE(view);
    auto authored = scene;
    replace(authored, "<Background", std::string(view) + "<Background");
    const auto frame = render(authored, 80, 64);
    checkPixel(frame, 20, 40, {1, 0, 0});
    checkPixel(frame, 31, 47, {1, 0, 0});
    checkPixel(frame, 32, 43, {0, 0, 1});
    checkPixel(frame, 24, 39, {0, 0, 1});
  }
}

TEST_CASE("layer pointer uses the off-axis near plane and wall clip range exactly once") {
  namespace layers = x3d::examples;
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D><Scene><Viewpoint position='0 0 10'/><Transform translation='5 0 0'>"
      "<Shape><Box/></Shape></Transform></Scene></X3D>"));
  auto &ctx = session->context();
  // Same wall, first with far distance 5, then reverse Z with infinite far.
  for (bool infinite : {false, true}) {
    rt::Mat4 wall{{2,0,0,0, 0,2,0,0, 1,0,-1.25f,-1, 0,0,-1.25f,0}};
    if (infinite) {
      wall.m[10] = 0;
      wall.m[14] = 1;
    }
    const auto clip = wall * rt::Mat4::translation({0,0,-10});
    REQUIRE(session->setViewVolumes(std::span(&clip, 1), {}, rt::ClipDepth::ZeroToOne));
    session->fullSnapshot(0);
    auto passes = layers::planLayers(session->extractor(), 128, 96, [](auto) { return true; });
    layers::feedLayerPointer(ctx, passes, 32, 24, 64, 48, 128, 96);
    CHECK(ctx.pointerState().ray.origin.z == doctest::Approx(9));
    CHECK(ctx.pickPointer().hit == infinite);
  }
}

TEST_CASE("bboxDisplay draws a white box aligned with the world, also around hidden content") {
  // The Group's box is 2 units across at the origin, whatever the rotation above it.
  const auto scene = [](const std::string &rotation, const std::string &fields) {
    return "<X3D version='4.1' profile='Full'><Scene><OrthoViewpoint position='0 0 10' fieldOfView='-2 -2 2 2'/>"
           "<Transform rotation='" + rotation + "'><Group bboxCenter='0 0 0' bboxSize='2 2 2' " + fields + ">"
           "<Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance><Box size='1 1 1'/></Shape>"
           "</Group></Transform></Scene></X3D>";
  };
  const auto lit = [](const cr::Framebuffer &frame, int x, int y) {
    const auto c = frame.colorAt(x, y);
    return c.x > 0.9f && c.y > 0.9f && c.z > 0.9f;
  };
  // One unit is 16 pixels, so an edge at x = 1 falls on column 47 or 48.
  const auto edgeAt = [&](const cr::Framebuffer &frame, int x) {
    return lit(frame, x - 1, 32) || lit(frame, x, 32);
  };

  const auto off = render(scene("0 0 1 0", ""), 64, 64);
  CHECK_FALSE(edgeAt(off, 48));
  checkPixel(off, 32, 32, {1, 0, 0});

  const auto on = render(scene("0 0 1 0", "bboxDisplay='true'"), 64, 64);
  CHECK(edgeAt(on, 48));
  CHECK(edgeAt(on, 16));
  checkPixel(on, 32, 32, {1, 0, 0}); // Lines only: the content shows through.
  checkPixel(on, 44, 32, {0, 0, 0});

  const auto hidden = render(scene("0 0 1 0", "bboxDisplay='true' visible='false'"), 64, 64);
  CHECK(edgeAt(hidden, 48));
  checkPixel(hidden, 32, 32, {0, 0, 0});

  // Turned by 45 degrees the box reaches 1.414 units, and its sides stay upright.
  const auto turned = render(scene("0 0 1 0.785398", "bboxDisplay='true'"), 64, 64);
  CHECK_FALSE(edgeAt(turned, 48));
  CHECK((lit(turned, 54, 12) || lit(turned, 55, 12)));
  CHECK((lit(turned, 54, 50) || lit(turned, 55, 50)));
}
