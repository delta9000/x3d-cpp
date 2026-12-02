#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "cpuraster/SceneRender.hpp"

#include "doctest/doctest.h"

#include <fstream>
#include <iterator>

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
                       int height = 48) {
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(xml));
  session->context().setSurface({width, height});
  session->extractor().fullSnapshot();
  cr::RenderOptions options;
  options.width = width;
  options.height = height;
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
