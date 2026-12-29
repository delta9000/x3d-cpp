#include "Picture.hpp"

#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include <array>
#include <memory>
#include <string>

using namespace x3d::runtime;
using x3d::cpuraster::Picture;
using x3d::cpuraster::PictureMaker;

namespace {

struct World {
  PictureMaker maker;
  std::unique_ptr<RuntimeSession> session;

  explicit World(const std::string &body) {
    SessionOptions options;
    maker.configure(options, ".");
    session = RuntimeSession::create(
        x3d::codec::parseDocument("<X3D profile='Immersive' version='4.0'><Scene>" + body +
                                  "</Scene></X3D>"),
        std::move(options));
    session->tick(0);
  }
  Picture draw(const ViewRequest &request = {}) {
    return maker.draw(*session, sessionView(*session, request), {64, 48, 1});
  }
  const X3DNode *node(const char *def) { return session->scene().resolve(def).get(); }
};

std::array<int, 3> pixel(const Picture &p, int x, int y) {
  const auto at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(p.width) + static_cast<std::size_t>(x)) * 4;
  return {p.rgba[at], p.rgba[at + 1], p.rgba[at + 2]};
}

std::string reason(const std::string &body) {
  World world(body);
  const auto picture = world.draw();
  CHECK(picture.empty());
  REQUIRE(!picture.reasons.empty());
  return picture.reasons.front();
}

std::string shape(const char *material, const char *geometry = "<Box/>") {
  return std::string("<Shape><Appearance>") + material + "</Appearance>" + geometry + "</Shape>";
}

constexpr const char *kRed = "<UnlitMaterial emissiveColor='1 0 0'/>";
constexpr const char *kView = "<Viewpoint position='0 0 10'/>";

} // namespace

TEST_CASE("A picture shows the scene from the view asked for") {
  World world(std::string(kView) + "<Viewpoint DEF='Side' position='10 0 0' orientation='0 1 0 1.5708'/>"
              "<Transform translation='0 0 -5'>" + shape("<UnlitMaterial emissiveColor='0 0 1'/>", "<Box size='1 9 1'/>") +
              "</Transform>" + shape(kRed));
  const auto front = world.draw();
  CHECK_FALSE(front.empty());
  CHECK(front.reasons.empty());
  CHECK(front.shapes == 2);
  CHECK(front.inView == 2);
  CHECK(front.coverage > 0.02);
  CHECK(front.coverage < 0.5);
  CHECK(pixel(front, 32, 24) == std::array{255, 0, 0});
  CHECK(front.png().substr(1, 3) == "PNG");

  // From the side the far box stands to the left of the near one, unbound.
  const auto side = world.draw({.viewpoint = world.node("Side")});
  CHECK(pixel(side, 32, 24) == std::array{255, 0, 0});
  CHECK(side.rgba != front.rgba);
  CHECK(world.draw().rgba == front.rgba);
}

TEST_CASE("Levels of detail follow the camera of the picture") {
  World world("<Viewpoint DEF='Far' position='0 0 100' fieldOfView='.05'/>"
              "<Viewpoint DEF='Near' position='0 0 5'/>"
              "<LOD range='20'>" + shape(kRed) + shape("<UnlitMaterial emissiveColor='0 1 0'/>") + "</LOD>");
  CHECK(pixel(world.draw(), 32, 24) == std::array{0, 255, 0});
  CHECK(pixel(world.draw({.viewpoint = world.node("Near")}), 32, 24) == std::array{255, 0, 0});
  CHECK(pixel(world.draw(), 32, 24) == std::array{0, 255, 0});
  CHECK(world.session->context().viewCount() == 0);
}

TEST_CASE("An empty picture says why") {
  const std::string view = kView;
  CHECK(reason(view + "<Group/>").starts_with("the scene draws no shapes"));
  CHECK(reason(view + "<Switch whichChoice='-1'>" + shape(kRed) + "</Switch>").starts_with("the scene draws no shapes"));
  CHECK(reason("<Viewpoint position='0 0 10' orientation='0 1 0 3.14159'/>" + shape(kRed)) ==
        "the one shape is behind the camera");
  CHECK(reason(view + "<Transform translation='90 0 0'>" + shape(kRed) + "</Transform>") ==
        "the one shape is outside the view");
  CHECK(reason(view + "<NavigationInfo visibilityLimit='5'/>" + shape(kRed))
            .starts_with("the one shape is farther away than the view reaches, 5 "));
  CHECK(reason(view + shape("<Material transparency='1'/>")) == "every shape in view has transparency 1");
  CHECK(reason("<Viewpoint position='0 0 0'/>" + shape(kRed)).starts_with("the camera is inside a shape"));
  CHECK(reason(view + shape(kRed, "<IndexedFaceSet coordIndex='0 2 1'><Coordinate point='-1 0 0 1 0 0 0 1 0'/>"
                                  "</IndexedFaceSet>")).find("faces point away") != std::string::npos);
  CHECK(reason(view + "<NavigationInfo headlight='false'/>" + shape("<Material/>"))
            .starts_with("no light reaches the shapes"));
  CHECK(reason(view + shape("<UnlitMaterial emissiveColor='0 0 0'/>")) ==
        "the shapes in view have the colour of the background");
}

TEST_CASE("Letters do not pick up the edge of their neighbours in the atlas") {
  World world("<Viewpoint position='0 0 4'/><Shape><Appearance><UnlitMaterial/></Appearance>"
              "<Text string='\"i\"'/></Shape>");
  const auto picture = world.maker.draw(*world.session, sessionView(*world.session), {640, 480, 4});
  // The letter i is one column of ink: nothing may stand apart to its right.
  int gaps = 0;
  bool ink = false;
  for (int x = 0; x < picture.width; ++x) {
    bool column = false;
    for (int y = 0; y < picture.height; ++y) column |= pixel(picture, x, y)[0] > 0;
    gaps += ink && !column;
    ink = column;
  }
  CHECK(gaps == 1);
}
