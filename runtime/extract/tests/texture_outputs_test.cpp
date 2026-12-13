// X3D 4.1 texture outputs: width/height/colorDepth (+ depth, hasSound) are sent
// once a texture loads (TextureOutputs.hpp).
#include "RuntimeSessionDecl.hpp"
#include "TextureOutputs.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"
#include "x3d/nodes/IntegerTrigger.hpp"
#include "x3d/nodes/MovieTexture.hpp"

#include "doctest/doctest.h"

#include <array>
#include <memory>
#include <string>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

namespace {

TexturePixels surface(std::uint32_t w, std::uint32_t h,
                      std::array<std::uint8_t, 4> px) {
  TexturePixels p;
  p.width = w;
  p.height = h;
  for (std::uint32_t i = 0; i < w * h; ++i) p.rgba.insert(p.rgba.end(), px.begin(), px.end());
  return p;
}

template <class T> T *find(Scene &scene, const std::string &def) {
  return dynamic_cast<T *>(scene.resolve(def).get());
}

} // namespace

TEST_CASE("colorDepthOf: the decoder's channel count, else inferred from RGBA8") {
  CHECK(colorDepthOf(surface(1, 1, {9, 9, 9, 255})) == 1);
  CHECK(colorDepthOf(surface(1, 1, {9, 9, 9, 128})) == 2);
  CHECK(colorDepthOf(surface(1, 1, {9, 8, 9, 255})) == 3);
  CHECK(colorDepthOf(surface(1, 1, {9, 8, 9, 0})) == 4);
  auto told = surface(1, 1, {9, 9, 9, 255});
  told.components = 3; // an RGB file whose pixels happen to be grey
  CHECK(colorDepthOf(told) == 3);
  CHECK(colorDepthOf(TexturePixels{}) == 0);
}

TEST_CASE("RuntimeSession sends ImageTexture width/height/colorDepth after the load") {
  const char *xml = R"X3D(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><ImageTexture DEF='T' url='"a.png"'/></Appearance><Box/></Shape>
    <IntegerTrigger DEF='Trig'/>
    <ROUTE fromNode='T' fromField='width' toNode='Trig' toField='set_integerKey'/>
  </Scene></X3D>)X3D";
  SessionOptions opts;
  opts.textureResolver = [](const std::string &url) {
    if (url == "a.png") return TexturePixelResult::makeReady(surface(4, 2, {1, 2, 3, 255}));
    if (url == "b.png") return TexturePixelResult::makeReady(surface(8, 8, {7, 7, 7, 255}));
    return TexturePixelResult::makeFailed();
  };
  auto s = RuntimeSession::create(
      x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML), std::move(opts));
  auto *tex = find<x3d::nodes::ImageTexture>(s->scene(), "T");
  auto *trig = find<x3d::nodes::IntegerTrigger>(s->scene(), "Trig");
  REQUIRE(tex);
  REQUIRE(trig);

  s->tick(0.0);
  CHECK(tex->getWidth() == 0); // nothing before the load
  s->fullSnapshot();
  s->tick(0.1);
  CHECK(tex->getWidth() == 4);
  CHECK(tex->getHeight() == 2);
  CHECK(tex->getColorDepth() == 3);
  CHECK(trig->getIntegerKey() == 4); // the outputs ROUTE like any other

  // A new url reloads and resends; a re-extraction of the same surface does not.
  s->context().postEvent(tex, "url", std::any(MFString{"b.png"}));
  s->tick(0.2);
  s->delta();
  s->tick(0.3);
  CHECK(tex->getWidth() == 8);
  CHECK(tex->getHeight() == 8);
  CHECK(tex->getColorDepth() == 1);
  trig->setIntegerKey(-5);
  s->fullSnapshot();
  s->tick(0.4);
  CHECK(trig->getIntegerKey() == -5);
}

TEST_CASE("a failed load sends nothing") {
  const char *xml = R"X3D(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><ImageTexture DEF='T' url='"missing.png"'/></Appearance><Box/></Shape>
  </Scene></X3D>)X3D";
  auto s = RuntimeSession::create(x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML));
  s->fullSnapshot();
  s->tick(0.1);
  auto *tex = find<x3d::nodes::ImageTexture>(s->scene(), "T");
  REQUIRE(tex);
  CHECK(tex->getWidth() == 0);
  CHECK(tex->getColorDepth() == 0);
}

TEST_CASE("RuntimeSession sends ImageTexture3D width/height/depth/colorDepth after the load") {
  const char *xml = R"X3D(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><ImageTexture3D DEF='V' url='"v.nrrd"'/></Appearance><Box/></Shape>
  </Scene></X3D>)X3D";
  SessionOptions opts;
  opts.textureResolver = [](const std::string &url) {
    if (url != "v.nrrd") return TexturePixelResult::makeFailed();
    TexturePixels p = surface(4, 2, {5, 5, 5, 200});
    p.rgba.insert(p.rgba.end(), p.rgba.begin(), p.rgba.end()); // a second slice
    p.rgba.insert(p.rgba.end(), p.rgba.begin(), p.rgba.begin() + 32); // a third
    p.depth = 3;
    return TexturePixelResult::makeReady(std::move(p));
  };
  auto s = RuntimeSession::create(
      x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML), std::move(opts));
  auto *tex = find<x3d::nodes::ImageTexture3D>(s->scene(), "V");
  REQUIRE(tex);
  s->fullSnapshot();
  s->tick(0.1);
  CHECK(tex->getWidth() == 4);
  CHECK(tex->getHeight() == 2);
  CHECK(tex->getDepth() == 3);
  CHECK(tex->getColorDepth() == 2);
}

TEST_CASE("hosts report movie and 3D texture loads") {
  X3DExecutionContext ctx;
  auto movie = std::make_shared<x3d::nodes::MovieTexture>();
  auto volume = std::make_shared<x3d::nodes::ImageTexture3D>();
  reportTextureLoaded(ctx, *movie, {320, 240, 3, 0});
  reportMovieHasSound(ctx, *movie, true);
  reportTextureLoaded(ctx, *volume, {16, 32, 2, 64});
  ctx.process();
  CHECK(movie->getWidth() == 320);
  CHECK(movie->getHeight() == 240);
  CHECK(movie->getColorDepth() == 3);
  CHECK(movie->getHasSound());
  CHECK(volume->getWidth() == 16);
  CHECK(volume->getHeight() == 32);
  CHECK(volume->getDepth() == 64);
  CHECK(volume->getColorDepth() == 2);
}
