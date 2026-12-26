// Place percussion cues at the first frame the tip of the stick reaches
// the drumhead. A held strike must not trigger a second sound.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
namespace imp = sdk::importer;

int main() {
  imp::ImportScene source;
  auto &take = source.bvh.emplace();
  take.name = "Snare";
  take.frameDuration = 1.0 / 64;
  // The BVH intermediate form uses cumulative rest positions in metres.
  take.joints = {{"Grip", -1, {0, 0.4f, 0}, {}, {"Xposition"}},
                 {"Stick", 0, {0, 0.4f, 0}, {{0.4f, 0.4f, 0}}, {"Zrotation"}}};
  take.values = {0, 0, 0, -45, 0, -90, 0, -90, 0.1f, -60, 0.1f, -90, 0.1f, 0};
  sdk::ImportOptions options;
  options.textures = false;
  options.bvhMetresPerUnit = 0.01;
  auto imported = imp::importScene(std::move(source), "", options);
  if (imported.report.emit.joints != 2 || imported.report.emit.humanoids != 1)
    return 1;
  auto session = sdk::RuntimeSession::create(std::move(imported.document));
  const auto tip = session->scene().defs.at("Stick_end");
  bool touching = false;
  std::vector<int> cues;
  for (int frame = 0; frame < 7; ++frame) {
    session->tick(frame / 64.);
    auto p = session->context().worldTransformAny(tip.get()).transformPoint({});
    if (frame == 0 && !(std::abs(p.y - 0.4f) < 1e-5f))
      return 1;
    bool contact = std::abs(p.y) < 0.001f;
    if (contact && !touching) {
      cues.push_back(frame);
      std::cout << "Hit at " << 1000. * frame / 64 << " ms, " << p.x * 1000
                << " mm from centre\n";
      if (!(std::abs(p.x - (frame == 2 ? 0.f : 0.1f)) < 1e-5f))
        return 1;
    }
    touching = contact;
  }
  return cues == std::vector<int>{2, 5} ? 0 : 1;
}
