// Frame a 1.8 m garment on a portrait display from two metres away.
// Compare static framing with the same field of view in a zoom track.
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <utility>

namespace sdk = x3d::sdk;
namespace imp = sdk::importer;

int main() {
  imp::ImportScene shoot;
  auto &camera = shoot.cameras.emplace_back();
  camera.aspectRatio = 0.5f;
  camera.yfov = 2 * std::atan(.75f);
  shoot.nodes.emplace_back().camera = 0;
  shoot.roots = {0};
  auto height = [&](double time) {
    auto session = sdk::RuntimeSession::create(imp::emitDocument(shoot));
    session->tick(0);
    if (time > 0)
      session->tick(time);
    session->fullSnapshot();
    const auto &view = session->extractor().camera();
    return 4. * std::tan(sdk::verticalFov(view, camera.aspectRatio) / 2.);
  };
  const double still = height(0);
  imp::AnimationChannel zoom;
  zoom.path = imp::AnimationChannel::Path::CameraYfov;
  zoom.target = 0;
  zoom.times = {0, 1, 2};
  zoom.values = {camera.yfov, 2 * std::atan(.5f), camera.yfov};
  shoot.animations.push_back({"Zoom", {zoom}});
  auto initial = height(0);
  const auto closeup = height(1);
  // Detect vertical keys reaching X3D's shorter-side field directly.
  // Only adapt a track that actually shows the mismatch.
  if (std::abs(closeup - 4) < 1e-5) {
    auto &keys = shoot.animations.front().channels.front().values;
    for (auto &angle : keys)
      angle = 2 * std::atan(camera.aspectRatio * std::tan(angle / 2));
  }
  const auto fitted = height(1);
  const double margin = (fitted - 1.8) / 2;
  std::cout << "Still " << still << " m, zoom start " << initial
            << " m, raw close-up " << closeup << " m, fitted margin "
            << 100 * margin << " cm per end\n";
  return std::abs(still - 3) < 1e-5 && std::abs(height(0) - still) < 1e-5 &&
                 std::abs(margin - .1) < 1e-5
             ? 0
             : 1;
}
