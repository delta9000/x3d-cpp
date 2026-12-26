// Choose a palette gain for a game marble illuminated from opposite
// sides. The two palette contributions add before display clamping.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace ex = x3d::runtime::extract;
int main() {
  auto game = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
<DirectionalLight direction="0 0 -1"/><DirectionalLight direction="0 0 1"/>
<VolumeData>
 <PixelTexture3D containerField="voxels" image="1 1 1 1 90"/>
 <ToneMappedVolumeStyle enabled="true" coolColor=".6 .3 .1 1" warmColor=".8 .4 .2 1">
  <MetadataFloat containerField="metadata" name="channelCeiling" reference="urn:arcade:palette" value=".98"/>
  <PixelTexture3D containerField="surfaceNormals" image="3 1 1 1 0xeb80bf"/>
 </ToneMappedVolumeStyle>
</VolumeData></Scene></X3D>)",
                         sdk::Encoding::XML));
  auto id = game->fullSnapshot().added.at(0);
  auto &feed = game->extractor();
  auto marble = *feed.item(id).volume;
  auto &palette = marble.styles.at(0);
  auto target =
      sdk::readField<x3d::core::SFNode>(*palette.node, "metadata").value();
  double ceiling =
      sdk::readField<x3d::core::MFFloat>(*target, "value").value().at(0);
  ex::VolumeTraceOptions opts;
  for (auto i : feed.lightsOf(id))
    opts.lights.push_back(feed.snapshotLights().at(i));
  if (opts.lights.size() != 2)
    return 1;
  auto probe = ex::prepareVolume(marble);
  auto sample = [&]() {
    return ex::traceVolume(probe, {0, 0, 1}, {0, 0, -1}, opts);
  };
  if (sample().r != 1)
    return 2;
  double gain = ceiling / (palette.coolColor.r + palette.warmColor.r);
  for (auto c : {&palette.coolColor, &palette.warmColor}) {
    c->r *= gain;
    c->g *= gain;
    c->b *= gain;
  }
  auto out = sample();
  std::cout << "Palette gain " << 100 * gain << "%, red channel " << 100 * out.r
            << "%\n";
  palette.enabled = false;
  return !(std::abs(gain - .7) < 1e-6 && std::abs(out.r - .98) < 1e-6 &&
           std::abs(out.g - .49) < 1e-6 && std::abs(out.b - .21) < 1e-6 &&
           sample().a == 0);
}
