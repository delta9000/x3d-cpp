// Time an amber beacon sweeping across a model snowplough. Track the
// brightest face of a synthetic six-direction sensor at two-second intervals.
#include "EnvironmentLight.hpp"
#include "x3d/nodes/ImageCubeMapTexture.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <iostream>
#include <string>
#include <utility>
namespace sdk = x3d::sdk;
int main() {
  auto doc = sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene><Shape><Appearance>
<ImageCubeMapTexture DEF="Recorder" description="Roof beacon" url='"memory:amber"' load="false"
 autoRefresh="2" autoRefreshTimeLimit="4.5">
 <TextureProperties containerField="textureProperties" generateMipMaps="false" magnificationFilter="NEAREST_PIXEL"/>
</ImageCubeMapTexture></Appearance><Sphere/></Shape></Scene></X3D>)",
      sdk::Encoding::XML);
  int lit = 0, captures = 0;
  sdk::SessionOptions options;
  options.textureResolver = [&](const std::string &url) {
    if (url != "memory:amber")
      return sdk::TexturePixelResult::makeFailed();
    sdk::TexturePixels cube{1, 1, {}};
    cube.layers = 6;
    for (int i = 0; i < 6; ++i)
      cube.rgba.insert(cube.rgba.end(), {30, 20, 0, 255});
    cube.rgba.at(lit * 4) = 240;
    ++captures;
    return sdk::TexturePixelResult::makeReady(std::move(cube));
  };
  auto rig = sdk::RuntimeSession::create(std::move(doc), std::move(options));
  auto &sensor = dynamic_cast<x3d::nodes::ImageCubeMapTexture &>(
      *rig->scene().defs.at("Recorder"));
  rig->tick(0);
  const auto id = rig->fullSnapshot().added.at(0);
  if (captures || rig->context().postEvent(&sensor, "set_load", true) !=
                      sdk::FieldWriteResult::Ok)
    return 1;
  int previous = -1, turns = 0, time = 1, last = 1;
  for (int face : {0, 3, 1, 2}) {
    lit = face;
    rig->tick(time);
    rig->delta();
    const auto &ref = rig->extractor().item(id).material.textures.at(0);
    auto faces = x3d::runtime::extract::cubeFacesOf(ref);
    if (!faces || ref.sampler.generateMipmaps)
      return 1;
    const auto hot =
        std::ranges::max_element(*faces, {},
                                 [](const auto &f) { return f.rgba.at(0); }) -
        faces->begin();
    if (hot != (lit == 2 ? 1 : lit))
      return 1;
    if (previous != -1 && hot != previous) {
      ++turns;
      last = time;
    }
    previous = hot;
    time += 2;
  }
  if (last == 1)
    return 1;
  const auto rpm = turns * 90 * 60. / (360 * (last - 1));
  std::cout << sensor.X3DUrlObject::getDescription() << ", " << captures
            << " samples, " << rpm << " rpm\n";
  return rpm == 7.5 && captures == 3 ? 0 : 1;
}
