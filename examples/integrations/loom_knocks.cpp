// Inspect one synthetic shuttle knock per second. Ignore the loud
// transients on either side of a bobbin change while capture is paused.
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/nodes/MicrophoneSource.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <vector>

namespace sdk = x3d::sdk;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <AudioDestination>
    <MicrophoneSource DEF="Reed" description="Linen loom" enabled="false" gain=".5"
        startTime="1" pauseTime="3" resumeTime=".5" stopTime="7">
      <MetadataFloat containerField="metadata" name="threshold" reference="urn:loom:full-scale" value=".3"/>
    </MicrophoneSource>
  </AudioDestination>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto &reed =
      dynamic_cast<x3d::nodes::MicrophoneSource &>(*doc.scene.defs.at("Reed"));
  float threshold =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*reed.getMetadata())
          .getValue()
          .at(0);
  const float peaks[] = {1, .8f, .4f, 1, 1, -.7f, .6f, 1};
  std::vector<int> missed;
  int inspected = 0;
  for (int second = 0; second < 8; ++second) {
    if (second == 1)
      reed.setEnabled(true);
    if (second == 4)
      reed.setResumeTime(5);
    ctx.tick(second);
    if (reed.getIsPaused() != (second == 3 || second == 4))
      return 1;
    if (!reed.getIsActive() || reed.getIsPaused())
      continue;
    ++inspected;
    if (std::abs(peaks[second]) * reed.getGain() < threshold)
      missed.push_back(second);
  }
  std::cout << reed.X3DTimeDependentNode::getDescription() << ", " << inspected
            << " picks, " << missed.size() << " weak, " << reed.getElapsedTime()
            << " s inspected\n";
  return inspected == 4 && missed == std::vector<int>{2} &&
                 reed.getElapsedTime() == 4 && !reed.getIsActive()
             ? 0
             : 1;
}
