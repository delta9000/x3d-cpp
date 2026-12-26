// Build a red/cyan registration strip. Binary alpha encodes coverage
// in each eye. Give coincident marks a 40/60 red/cyan balance.
#include "Volume.hpp"
#include "VolumeTrace.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
namespace vol = x3d::runtime::extract;

int main() {
  auto xml = R"(<X3D version="4.0" profile="Full"><Scene>
  <VolumeData dimensions="4 1 1">
   <PixelTexture3D containerField="voxels" image="2 4 1 1 0xffff 0xffff 0xff00 0xff00"/>
   <ComposedVolumeStyle enabled="true">
    <ShadedVolumeStyle lighting="false" phaseFunction="NONE" enabled="true">
     <Material containerField="material" diffuseColor="1 0 0" transparency="0"/>
    </ShadedVolumeStyle>
    <BlendedVolumeStyle enabled="true" weightFunction1="TABLE" weightFunction2="TABLE"
          weightConstant1=".5" weightConstant2=".5">
     <PixelTexture3D containerField="voxels" image="2 4 1 1 0xff00 0xffff 0xffff 0xff00"/>
     <PixelTexture containerField="weightTransferFunction1" image="2 2 1 0 255 0 102"/>
     <PixelTexture containerField="weightTransferFunction2" image="2 2 1 0 0 255 153"/>
     <ShadedVolumeStyle containerField="renderStyle" lighting="false">
       <Material containerField="material" diffuseColor="0 1 1"/>
     </ShadedVolumeStyle>
    </BlendedVolumeStyle>
   </ComposedVolumeStyle>
  </VolumeData></Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  if (snapshot.truncated || snapshot.added.size() != 1)
    return 1;
  const auto &strip = session->extractor().item(snapshot.added.front()).volume;
  if (!strip)
    return 2;
  const auto chart = vol::prepareVolume(*strip);
  const auto mark = [](const vol::PreparedVolume &v, float x) {
    return vol::traceVolume(v, {x, 0, -.5}, {0, 0, 1});
  };
  const auto left = mark(chart, -1.5), both = mark(chart, -.5),
             right = mark(chart, .5), blank = mark(chart, 1.5);
  if (!(left.r == 1 && left.g == 0 && right.r == 0 && right.g == 1 &&
        right.b == 1 && blank.a == 0))
    return 3;
  // Constant weights halve isolated marks and mix in the absent eye.
  auto fixed = *strip;
  auto &blend = fixed.styles.at(0).styles.at(1);
  blend.weightFunction1 = blend.weightFunction2 =
      vol::VolumeStyle::WeightFunction::Constant;
  const auto ghost = mark(vol::prepareVolume(fixed), -1.5);
  std::cout << "Overlap red " << 100 * both.r << "%, cyan " << 100 * both.g
            << "%, isolated opacity " << left.a << " vs " << ghost.a << '\n';
  return std::abs(both.r - .4) < 1e-5 && std::abs(both.g - .6) < 1e-5 &&
                 both.g == both.b && left.a == 1 && right.a == 1 &&
                 ghost.a == .5f && ghost.g == .5f
             ? 0
             : 4;
}
