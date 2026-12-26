// Freeze a two-deck theatre's simulated ticket counter after two refreshes.
// The table starts unloaded until the ticket office opens.
#include "Texture3D.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto doc = sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene><Shape><Appearance>
 <ImageTexture3D DEF="Sales" description="Matinee" url='"memory:count"' load="false"
 autoRefresh="1" autoRefreshTimeLimit="2.5">
  <MetadataInteger containerField="metadata" name="seats" reference="urn:theatre:capacity" value="200"/>
  <TextureProperties boundaryModeR="CLAMP_TO_EDGE"/>
 </ImageTexture3D>
</Appearance><Box/></Shape></Scene></X3D>)",
      sdk::Encoding::XML);
  int reads = 0;
  sdk::SessionOptions opts;
  opts.textureResolver = [&](const std::string &url) {
    if (url != "memory:count")
      return sdk::TexturePixelResult::makeFailed();
    sdk::TexturePixels data;
    data.width = data.height = data.components = 1;
    data.depth = 2;
    ++reads;
    for (int base : {30, 60}) {
      auto n = static_cast<std::uint8_t>(base + 10 * reads);
      data.rgba.insert(data.rgba.end(), {n, n, n, 255});
    }
    return sdk::TexturePixelResult::makeReady(std::move(data));
  };
  auto hall = sdk::RuntimeSession::create(std::move(doc), std::move(opts));
  auto sales = hall->scene().defs.at("Sales");
  auto label = sdk::readField<std::string>(*sales, "description").value();
  auto info = sdk::readField<x3d::core::SFNode>(*sales, "metadata").value();
  int seats = sdk::readField<x3d::core::MFInt32>(*info, "value").value().at(0);
  hall->tick(0);
  auto id = hall->fullSnapshot().added.at(0);
  if (reads || hall->context().writeField(sales.get(), "load", true) !=
                   sdk::FieldWriteResult::Ok)
    return 1;
  auto sold = [&](double t) {
    hall->tick(t);
    hall->delta();
    auto &ref = hall->extractor().item(id).material.textures.at(0);
    auto chart = ex::volumeOf(ref).value();
    long sum = 0;
    for (float level : {0.f, 1.f})
      sum += std::lround(255 * ex::sampleVolume(chart, .5f, .5f, level, false,
                                                false, ref.repeatR, false)[0]);
    return sum;
  };
  if (sold(1) != 110 || sold(1.5) != 110 || sold(2) != 130 || sold(3) != 150)
    return 2;
  auto final = sold(4);
  std::cout << label << " sold " << 100. * final / seats << "% after " << reads
            << " reads\n";
  return !(reads == 3 && final == 150 && seats == 200);
}
