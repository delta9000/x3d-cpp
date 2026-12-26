// Mix a seasonal moisture baseline with a recent survey, then invert it
// and mask out roads. Each linear grayscale cell covers one hectare.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;

int main() {
  constexpr auto parcels = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance>
      <MultiTexture DEF="Soil" description="Relative dryness on farmland"
        alpha=".75" color=".2 .2 .2" source='"FACTOR"' mode='"BLENDFACTORALPHA"'
        function='"COMPLEMENT"'>
        <PixelTexture image="8 1 1 0 85 170 255 0 85 170 255"/>
        <PixelTexture image="8 1 1 255 255 255 255 0 255 255 0"/>
      </MultiTexture>
    </Appearance><Rectangle2D size="800 100"/></Shape>
  </Scene></X3D>)";
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(parcels, sdk::Encoding::XML));
  auto frame = s->fullSnapshot();
  if (frame.added.size() != 1)
    return 1;
  const auto id = frame.added.front();
  const auto size = s->extractor().localBounds(id).size();
  auto dryArea = [&]() {
    const auto &layers = s->extractor().item(id).material.textures;
    if (layers.size() != 2)
      return -1.;
    const auto &survey = layers.front(), &land = layers.back();
    if (!survey.multiStage || survey.multiSource != "FACTOR" ||
        survey.multiMode != "BLENDFACTORALPHA" ||
        survey.multiFunction != "COMPLEMENT" || land.multiMode != "MODULATE" ||
        !land.multiSource.empty() || !land.multiFunction.empty())
      return -1.;
    int dry = 0;
    for (int i = 0; i < 8; ++i) {
      const double moisture =
          std::lerp(survey.multiColor.r, survey.inlinePixels.data.at(i) / 255.,
                    survey.multiAlpha);
      const double score = (1 - moisture) * land.inlinePixels.data.at(i) / 255.;
      dry += score > .6;
    }
    return dry * size.x * size.y / (8 * 10000.);
  };
  const auto recent = dryArea();
  // The survey drops out. Weight zero leaves the baseline and road mask.
  auto *blend = s->scene().defs.at("Soil").get();
  if (s->context().postEvent(blend, "set_alpha", 0.f) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(1);
  if (s->delta().updatedMaterial.size() != 1)
    return 1;
  const auto fallback = dryArea();
  std::cout << "Dry area with survey " << recent << " ha, baseline alone "
            << fallback << " ha\n";
  return recent == 3 && fallback == 6 ? 0 : 1;
}
