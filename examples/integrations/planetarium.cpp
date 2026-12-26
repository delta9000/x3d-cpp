// Drive a planetarium sight with simulated head tracking. A fixed reticle
// in the foreground must never intercept the visitor's selection.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string_view>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto dome = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Box/></Shape>
    <LayerSet activeLayer="1" order="1 2">
      <Layer>
        <Background skyColor="0 0 0.05"/>
        <Viewpoint position="0 0 0"/>
        <Transform translation="0 0 -20">
          <Shape DEF="South"><Sphere radius="0.5"/></Shape>
        </Transform>
        <Transform translation="-20 0 0">
          <Shape DEF="East"><Sphere radius="0.5"/></Shape>
        </Transform>
      </Layer>
      <Layer pickable="false">
        <OrthoViewpoint position="0 0 3"/>
        <Shape><Disk2D outerRadius="0.02"/></Shape>
      </Layer>
    </LayerSet>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(dome, sdk::Encoding::XML));
  auto &ctx = session->context();
  auto &feed = session->extractor();
  ctx.setSurface({1024, 1024});
  constexpr std::array<std::string_view, 3> targets{"South", "", "East"};
  for (int step = 0; step < 3; ++step) {
    float yaw = step * std::numbers::pi_v<float> / 4;
    if (!ctx.setViewerWorldPose(sdk::Mat4::rotation({0, 1, 0, yaw})))
      throw std::runtime_error("rejected viewer rotation");
    session->tick(step);
    std::array<int, 3> draws{};
    for (auto id : session->fullSnapshot().added)
      ++draws.at(feed.item(id).layer);
    const auto layers = feed.layers();
    // Order indexes explicit layers from 1. The fallback box outside
    // LayerSet is in slot zero and must not be submitted.
    if (layers.size() != 2 || draws != std::array{0, 2, 1} ||
        layers[0].ordinal != 1 || !layers[0].active || layers[1].ordinal != 2 ||
        layers[1].pickable || !layers[1].background.skyColor.empty())
      throw std::runtime_error("incorrect dome composite");
    const auto sight = [](const sdk::LayerDesc &layer) {
      return sdk::cameraRay(layer.camera,
                            sdk::viewportRegion(layer.viewport, 1024, 1024),
                            512, 512);
    };
    auto front = sight(layers[1]);
    if (!(std::abs(front.origin.z - 3) < 1e-5f && front.direction.z < -0.9999f))
      throw std::runtime_error("reticle moved with visitor");
    ctx.setPointerLayerRays(
        {{layers[0].node, sight(layers[0])}, {layers[1].node, front}});
    const auto observed = ctx.pickPointer();
    if (observed.hit != !targets[step].empty() ||
        (observed.hit && (observed.layer != layers[0].node || !observed.node ||
                          observed.node->getDEF() != targets[step] ||
                          !(std::abs(observed.distance - 19.5f) < 1e-3f))))
      throw std::runtime_error("star alignment or layer picking failed");
    std::cout << 45 * step << " deg: "
              << (observed.hit ? observed.node->getDEF() : "clear sky") << '\n';
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Planetarium: " << error.what() << '\n';
  return 1;
}
