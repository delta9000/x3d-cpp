// A line-following toy reads a four-bit turn instruction on a maze wall.
// Test whether a flag shading one sensor can flip the turn.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  auto maze = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <TextureProjector DEF="Turn" description="west junction" on="false" intensity=".8"
      color=".1 .2 .5" ambientIntensity=".1" shadows="true" shadowIntensity=".75"
      location="0 0 .2" direction="0 0 -1" fieldOfView=".48995733">
      <MetadataInteger containerField="metadata" name="trigger" reference="urn:maze:blue-percent" value="20"/>
      <PixelTexture containerField="texture" image="4 1 1 255 0 255 255"/>
    </TextureProjector>
    <Transform translation="-.075 0 .1"><Shape><Box size=".01 .02 .005"/></Shape></Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  maze->fullSnapshot();
  auto &feed = maze->extractor();
  auto *turn = maze->scene().defs.at("Turn").get();
  if (!feed.projectors().empty() ||
      maze->context().writeField(turn, "on", true) != sdk::FieldWriteResult::Ok)
    return 1;
  maze->tick(1);
  maze->delta();
  const auto p = feed.projectors().at(0);
  const auto meta =
      sdk::readField<x3d::core::SFNode>(*turn, "metadata").value();
  const auto trigger =
      sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
  int clear = 0, actual = 0;
  for (int i = 0; i < 4; ++i) {
    float s, t, x = (i - 1.5f) * .1f;
    if (!p.project({x, 0, 0}, s, t))
      return 2;
    auto ray = maze->context().pick({p.worldLocation, {x, 0, -.2f}});
    if (ray.budgetExceeded)
      return 3;
    float filter =
        p.color.b * p.texture.inlinePixels.data.at(int(4 * s)) / 255.f;
    auto bit = [&](bool shaded) {
      float direct =
          p.intensity * (shaded && p.shadows ? 1 - p.shadowIntensity : 1);
      return 100 * filter * (direct + p.ambientIntensity) >= trigger;
    };
    clear = 2 * clear + bit(false);
    actual = 2 * actual + bit(ray.hit);
  }
  std::cout << sdk::readField<std::string>(*turn, "description").value()
            << " 4-bit command " << clear << " becomes " << actual
            << " under flag\n";
  return clear != 11 || actual != 3;
}
