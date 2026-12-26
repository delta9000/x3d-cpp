// A popcorn display polls a cached 32-sample window for each scoop.
// A paused display must ignore old transients still in that window.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
#include <optional>
namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
struct Capture : audio::RecordingBackend {
  audio::AnalyserData frame;
  std::optional<audio::AnalyserData>
  analyserData(audio::NodeHandle id) const override {
    for (const auto &op : creates)
      if (op.handle == id && op.kind == audio::NodeKind::Analyser &&
          !frame.floatTimeDomainData.empty())
        return frame;
    return std::nullopt;
  }
};
int main() {
  auto doc = sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene><AudioDestination>
 <Analyser DEF="Kettle" description="Kettle sampler" startTime="1" pauseTime="1.5"
   resumeTime=".5" stopTime="4" fftSize="32" frequencyBinCount="16" tailTime="0">
  <MetadataFloat containerField="metadata" name="pop" reference="urn:kettle:full-scale" value=".75"/>
 </Analyser></AudioDestination></Scene></X3D>)",
      sdk::Encoding::XML);
  auto &a = dynamic_cast<x3d::nodes::Analyser &>(*doc.scene.defs.at("Kettle"));
  float limit =
      dynamic_cast<const x3d::nodes::MetadataFloat &>(*a.getMetadata())
          .getValue()
          .at(0);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto capture = std::make_shared<Capture>();
  audio::SoundSystem sound(capture);
  sound.attach(doc.scene.rootNodes.at(0).get(), ctx);
  if (sound.analyserData(a))
    return 1;
  auto &samples = capture->frame.floatTimeDomainData;
  samples.resize(a.getFftSize());
  samples[1] = samples[2] = 1;
  samples[8] = .75f;
  int pops = 0, stale = 0;
  for (int t = 1; t <= 4; ++t) {
    if (t == 3) {
      if (ctx.writeField(&a, "resumeTime", 3.) != sdk::FieldWriteResult::Ok)
        return 1;
      samples[8] = .5f;
    }
    ctx.tick(t);
    auto window = sound.analyserData(a).value();
    if (a.getIsPaused() || !a.getIsActive()) {
      ++stale;
      continue;
    }
    float prev = 0;
    for (float x : window.floatTimeDomainData) {
      pops += prev < limit && x >= limit;
      prev = x;
    }
  }
  std::cout << a.X3DTimeDependentNode::getDescription() << ", " << pops
            << " pops, " << stale << " cached windows skipped, pause at "
            << a.getPauseTime() << " s\n";
  return pops == 3 && stale == 2 && a.getPauseTime() == 2 ? 0 : 1;
}
