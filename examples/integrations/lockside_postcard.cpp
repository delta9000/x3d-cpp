// A visitor records a short sound postcard from a model canal lock.
// Compare the active listening position and the postcard's usable time.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;
int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
 <StreamAudioDestination streamIdentifier='"postcard"'>
  <ListenerPointSource DEF="Visitor" description="Towpath" position="3 0 0" gain=".5"
   enabled="true" startTime="1" pauseTime="2" resumeTime=".5" stopTime="5"/>
 </StreamAudioDestination>
 <ListenerPointSource DEF="Bridge" position="0 0 0"/>
 <SpatialSound location="4 0 0" gain=".5" intensity=".5">
  <BufferAudioSource sampleRate="8000" numberOfChannels="1" buffer=".25 0" loop="true"/>
 </SpatialSound>
</Scene></X3D>)",
                                sdk::Encoding::XML);
  auto &visitor = dynamic_cast<x3d::nodes::ListenerPointSource &>(
      *doc.scene.defs.at("Visitor"));
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto sound = std::make_shared<audio::SoundSystem>(
      std::make_shared<audio::RecordingBackend>());
  for (auto &node : doc.scene.rootNodes)
    sound->attach(node.get(), ctx);
  ctx.addSystem(sound);
  int usable = 0;
  for (int t = 0; t <= 5; ++t) {
    if (t == 3)
      visitor.setResumeTime(4);
    ctx.tick(t);
    auto *listener = sound->listener();
    if (!listener ||
        listener->getDEF() != (t >= 1 && t < 5 ? "Visitor" : "Bridge"))
      return 1;
    if (visitor.getIsPaused() != (t == 2 || t == 3))
      return 1;
    if (listener == &visitor && !visitor.getIsPaused())
      ++usable;
    // Half intensity contributes -10 dB. Distance gain is 1 or 1/4.
    double db = 20 * std::log10(sound->voices().at(0).level);
    double expected = (listener == &visitor ? -22.0412 : -28.0618);
    if (!(std::abs(db - expected) < .001))
      return 1;
    std::cout << t << " s, " << listener->getDEF() << " " << db << " dB\n";
  }
  std::cout << visitor.X3DTimeDependentNode::getDescription() << " postcard "
            << usable << " s\n";
  return usable == 2 && visitor.getElapsedTime() == usable ? 0 : 1;
}
