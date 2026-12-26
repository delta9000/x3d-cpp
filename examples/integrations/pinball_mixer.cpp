// Budget two simultaneous effects for a virtual pinball table. The two
// bumpers share one authored sound. The bonus ramp folds away during play.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <string>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
   <Transform translation="-1 0 0">
     <SpatialSound DEF="Bump" priority="0.6"><OscillatorSource/></SpatialSound>
   </Transform>
   <Transform translation="1 0 0"><SpatialSound USE="Bump"/></Transform>
   <Sound DEF="Roll" priority="0.1"><OscillatorSource/></Sound>
   <Switch DEF="Ramp" whichChoice="-1">
     <SpatialSound DEF="Bonus" priority="1">
       <Gain><OscillatorSource DEF="Chime" pauseTime="2"/></Gain>
     </SpatialSound>
   </Switch>
 </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto sound = std::make_shared<audio::SoundSystem>(
      std::make_shared<audio::RecordingBackend>());
  for (const auto *name : {"Bump", "Roll", "Bonus"})
    sound->attach(doc.scene.defs.at(name).get(), ctx);
  ctx.addSystem(sound);
  sound->setMaxVoices(2);
  const auto table = [&](double t, bool raised, const std::string &expected) {
    ctx.tick(t);
    std::string playing;
    for (const auto &voice : sound->voices()) {
      const auto &name = voice.node->getDEF();
      if (name == "Bonus" && voice.traversed != raised)
        return false;
      if (voice.playing)
        playing += name + " ";
    }
    std::cout << t << " s, " << sound->voices().size()
              << " voices enrolled, playing " << playing << '\n';
    return sound->voices().size() == 3 && playing == expected;
  };
  if (!table(0, false, "Bump Roll "))
    return 1;
  auto *ramp = doc.scene.defs.at("Ramp").get();
  if (ctx.writeField(ramp, "whichChoice", x3d::core::SFInt32{0}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  if (!table(1, true, "Bonus Bump ") || !table(2, true, "Bump Roll "))
    return 1;
  if (ctx.writeField(doc.scene.defs.at("Chime").get(), "resumeTime", 3.0) !=
          sdk::FieldWriteResult::Ok ||
      !table(3, true, "Bonus Bump "))
    return 1;
  sound->setMaxVoices(0); // Uncapped replay for the operator.
  return table(4, true, "Bonus Bump Roll ") ? 0 : 1;
}
