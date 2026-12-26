// A weather atlas samples a tiny synthetic movie one texel beyond
// each map edge. Longitude wraps and latitude pins to the polar row.
#include "MovieDecoder.hpp"
#include "x3d/nodes/MetadataDouble.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
namespace tex = x3d::runtime::extract;
int main() {
  auto viewer = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<Shape><Appearance><MovieTexture url='"memory:mars"' description="Mars thermal map"
 repeatS="false" repeatT="false">
 <MetadataDouble containerField="metadata" name="offset" reference="urn:thermal:kelvin" value="140"/>
 <TextureProperties boundaryModeS="REPEAT" boundaryModeT="CLAMP_TO_EDGE" magnificationFilter="NEAREST_PIXEL"/>
</MovieTexture></Appearance><Sphere/></Shape></Scene></X3D>)",
                         sdk::Encoding::XML));
  viewer->tick(0);
  const auto id = viewer->fullSnapshot().added.at(0);
  const auto &scene = viewer->extractor();
  const auto film = scene.movies().at(0);
  const auto &map = *film.node;
  auto offset =
      dynamic_cast<const x3d::nodes::MetadataDouble &>(*map.getMetadata())
          .getValue()
          .at(0);
  const auto &t = scene.item(id).material.textures.at(0);
  if (map.getRepeatS() || map.getRepeatT() || !t.repeatS || t.repeatT ||
      !map.getTextureProperties() ||
      t.extSampler.magnificationFilter != tex::MagFilter::NearestPixel)
    return 1;
  const auto decoded = tex::decodeMovieCandidates(
      [](const std::string &url, double time) {
        if (url != "memory:mars" || time != 0)
          return tex::FrameResult::makeFailed();
        return tex::FrameResult::makeReady(
            {2,
             2,
             {10, 0, 0, 255, 20, 0, 0, 255, 30, 0, 0, 255, 40, 0, 0, 255}});
      },
      film.urls, film.time);
  if (!decoded.ready())
    return 1;
  auto temperature = [&](double s, double v) {
    auto pixel = [](double uv, bool repeat) {
      if (repeat)
        uv -= std::floor(uv);
      return std::clamp(int(std::floor(uv * 2)), 0, 1);
    };
    int i = pixel(s, t.repeatS) + 2 * pixel(v, t.repeatT);
    return offset + decoded.frame.rgba.at(4 * i);
  };
  auto north = temperature(1.25, 1.25), south = temperature(-.25, -.25);
  std::cout << map.X3DUrlObject::getDescription() << ", north " << north
            << " K, south " << south << " K\n";
  return north == 170 && south == 160 ? 0 : 1;
}
