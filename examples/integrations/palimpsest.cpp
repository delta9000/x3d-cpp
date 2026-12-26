// Read a scraped initial beneath a later vertical stroke on a synthetic
// parchment. Visible and near-infrared scans are registered, linear greys.
#include "x3d/session.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  // Bottom row first. The vertical stroke absorbs in both bands. Old
  // ink absorbs 60 counts more in visible light. A bright speck at top
  // right has the opposite sign and must stay out of the transcription.
  constexpr auto folio = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance>
      <MultiTexture DEF="Bands" mode='"REPLACE"'>
        <PixelTexture DEF="Visible" image="5 4 1
          200 140 20 140 200
          200 140 80 200 200
          200 140 80 200 200
          200 140 80 200 255"/>
        <PixelTexture DEF="Infrared" image="5 4 1
          200 200 80 200 200
          200 200 80 200 200
          200 200 80 200 200
          200 200 80 200 190"/>
      </MultiTexture>
    </Appearance><Rectangle2D size="0.005 0.004"/></Shape>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(folio, sdk::Encoding::XML));

  const auto transcribe = [&](const std::string &expectedMode) {
    const auto frame = session->fullSnapshot();
    if (frame.truncated || frame.added.size() != 1)
      throw std::runtime_error("missing manuscript fragment");
    const auto &item = session->extractor().item(frame.added.front());
    // Appearance.texture exposes two stages directly. The host combines
    // their samples using the modes reported by the material descriptor.
    const auto &layers = item.material.textures;
    if (layers.size() != 2 || layers[0].multiMode != "REPLACE" ||
        layers[1].multiMode != expectedMode)
      throw std::runtime_error("incorrect band modes");
    for (const auto &layer : layers) {
      const auto &image = layer.inlinePixels;
      if (!layer.multiStage ||
          layer.source != sdk::TextureRef::Source::Inline || image.width != 5 ||
          image.height != 4 || image.numComponents != 1 ||
          image.data.size() != 20)
        throw std::runtime_error("invalid greyscale scan");
    }
    const auto &mode = layers[1].multiMode;
    std::string mask;
    for (int row = 3; row >= 0; --row) {
      for (int col = 0; col < 5; ++col) {
        const int i = row * 5 + col;
        const int vis = layers[0].inlinePixels.data[i];
        const int ir = layers[1].inlinePixels.data[i];
        // SUBTRACT takes the new texture minus the previous stage.
        const int value =
            mode == "SUBTRACT" ? std::max(0, ir - vis) : ir * vis / 255;
        mask += value >= 50 ? '#' : '.';
      }
      mask += '\n';
    }
    std::cout << mode << " selects "
              << std::count(mask.begin(), mask.end(), '#') << " pixels\n"
              << mask;
    return mask;
  };

  const auto initial = transcribe("MODULATE");
  if (initial != "##.##\n##.##\n##.##\n##.##\n")
    throw std::runtime_error("unexpected contrast from default second stage");
  auto *bands = session->scene().defs.at("Bands").get();
  const x3d::core::MFString modes{"REPLACE", "SUBTRACT"};
  if (session->context().writeField(bands, "mode", modes) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not subtract spectral bands");
  session->tick(1);
  if (transcribe("SUBTRACT") != ".#...\n.#...\n.#...\n.###.\n")
    throw std::runtime_error("could not recover the initial L");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Parchment reading failed: " << e.what() << '\n';
  return 1;
}
