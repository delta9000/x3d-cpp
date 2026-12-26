// Estimate packing foam from an orthographic depth target. The two blocks
// have flat tops, so each pixel centre represents its entire footprint.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto pack = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
   <Shape><Appearance>
    <RenderedTexture width="4" height="2" depthMap="true" repeatS="false" repeatT="false">
      <MetadataFloat containerField="metadata" name="pitch" reference="urn:foam:metres" value=".1"/>
      <TextureProperties containerField="textureProperties" boundaryModeS="CLAMP_TO_EDGE"
         boundaryModeT="CLAMP_TO_EDGE" magnificationFilter="NEAREST_PIXEL"/>
      <OrthoViewpoint position="0 0 1" fieldOfView="-.2 -.1 .2 .1"/>
      <Transform translation="-.1 0 .015"><Shape><Box size=".2 .2 .03"/></Shape></Transform>
      <Transform translation=".1 0 .025"><Shape><Box size=".2 .2 .05"/></Shape></Transform>
    </RenderedTexture>
   </Appearance><Rectangle2D/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  pack->tick(0);
  const auto frame = pack->fullSnapshot();
  auto &feed = pack->extractor();
  const auto map = feed.renderedTextures().at(0);
  if (!map.render || !map.depthMap)
    return 1;
  auto meta = sdk::readField<x3d::core::SFNode>(*map.node, "metadata").value();
  float pitch =
      sdk::readField<x3d::core::MFFloat>(*meta, "value").value().at(0);
  bool sharp = false;
  for (auto id : frame.added)
    if (!feed.item(id).renderedTexture) {
      const auto &ref = feed.item(id).material.textures.at(0);
      sharp = ref.rendered.node == map.node && !ref.repeatS && !ref.repeatT &&
              ref.extSampler.magnificationFilter ==
                  x3d::runtime::extract::MagFilter::NearestPixel;
    }
  const sdk::ViewportRegion screen{0, 0, map.width, map.height};
  auto height = [&](float x, float y) {
    const auto p = sdk::cameraRay(map.camera, screen, x, y).origin;
    float top = 0;
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      if (item.renderedTexture != map.node)
        continue;
      auto box = feed.localBounds(id).transformed(item.worldTransform);
      if (p.x >= box.min.x && p.x <= box.max.x && p.y >= box.min.y &&
          p.y <= box.max.y)
        top = std::max(top, box.max.z);
    }
    return top;
  };
  double litres = 0;
  for (int y = 0; y < map.height; ++y)
    for (int x = 0; x < map.width; ++x)
      litres += 1000 * pitch * pitch * height(x + .5f, y + .5f);
  std::cout << "Stepped insert displaces " << litres << " L\n";
  return !(sharp && std::abs(litres - 3.2) < 1e-4 &&
           height(1.5f, .5f) < height(2.5f, .5f));
}
