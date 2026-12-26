// Two consumers of one squash rally. Record distance at every sample
// and check what a display that skips the wall rebound can recover.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() {
  auto rally = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <Transform DEF="Ball" translation="-3 1 4">
        <Shape><Sphere radius="0.02" solid="true"/></Shape>
      </Transform>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  sdk::SceneExtractor recorder(rally->context(), rally->scene());
  const auto start = recorder.fullSnapshot();
  if (start.added.size() != 1 || rally->delta().added.size() != 1)
    return 1;
  const auto id = start.added.front();
  const auto centre = [](const auto &item) {
    return item.worldTransform.transformPoint({});
  };
  const auto metres = [](SFVec3f a, SFVec3f b) {
    return std::hypot(a.x - b.x, a.y - b.y, a.z - b.z);
  };
  const auto serve = centre(recorder.item(id));
  auto previous = serve;
  float travel = 0;
  auto *ball = rally->scene().defs.at("Ball").get();
  double time = 0;
  for (const auto p : {SFVec3f{0, 1, 0}, SFVec3f{3, 1, 4}}) {
    if (rally->context().writeField(ball, "translation", p) !=
        sdk::FieldWriteResult::Ok)
      return 2;
    time += .25;
    rally->tick(time);
    const auto step = recorder.delta();
    if (step.updatedTransform.size() != 1 ||
        step.updatedTransform.front() != id || step.replacement)
      return 3;
    const auto at = centre(recorder.item(id));
    travel += metres(previous, at);
    previous = at;
  }
  const auto catchup = rally->delta();
  if (catchup.replacement != sdk::ReplacementReason::MissedTick ||
      catchup.removed.size() != 1 || catchup.added.size() != 1)
    return 4;
  const auto finish = centre(rally->extractor().item(catchup.added.front()));
  const float chord = metres(serve, finish);
  std::cout << "Ball travel " << travel << " m at " << travel / time
            << " m/s, display chord " << chord << " m\n";
  return finish != previous || chord != 6 || travel != 10 ||
         rally->delta().replacement.has_value();
}
