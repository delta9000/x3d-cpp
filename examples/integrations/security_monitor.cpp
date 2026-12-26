// Check a loading dock monitor without a renderer. The sliding gate moves
// at 2 m/s, the camera refreshes at 4 Hz and the recorder requests two stills.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto dock = R"(<X3D profile="Full" version="4.1"><Scene>
    <Viewpoint position="0 0 3"/>
    <Shape>
      <Appearance>
        <RenderedTexture DEF="Dock" width="640" height="360" singleFrame="false"
          updateInterval="0.25" url='"gate.png"' replaceImage="false" maxNumberFrames="2">
          <Viewpoint position="12 0 6" fieldOfView="1.570796327"/>
          <Transform DEF="Slide" translation="15 0 0">
            <Shape><Rectangle2D size="2 3"/></Shape>
          </Transform>
        </RenderedTexture>
      </Appearance>
      <Rectangle2D size="1.6 0.9"/>
    </Shape>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(dock, sdk::Encoding::XML));
  auto &feed = session->extractor();
  const auto camera = session->scene().defs.at("Dock");
  const auto slide = session->scene().defs.at("Slide");
  float displayedLeft = 0;
  for (int step = 0; step <= 4; ++step) {
    const double time = step / 8.;
    if (session->context().postEvent(
            slide.get(), "set_translation",
            x3d::core::SFVec3f{15 + step * 0.25f, 0, 0}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("gate motion rejected");
    session->tick(time);
    const auto frame = session->fullSnapshot();
    const auto targets = feed.renderedTextures();
    if (frame.added.size() != 2 || targets.size() != 1 ||
        targets.front().node != camera.get())
      throw std::runtime_error("missing monitor or camera scene");
    const auto &target = targets.front();

    // Both placements arrive together. Only the monitor samples the camera.
    sdk::Aabb gate;
    bool connected = false;
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      if (item.renderedTexture == target.node)
        gate = feed.localBounds(id).transformed(item.worldTransform);
      else if (!item.renderedTexture) {
        const auto &tex = item.material.textures.at(0);
        connected = tex.source == sdk::TextureRef::Source::Rendered &&
                    tex.rendered.node == target.node;
      }
    }
    if (gate.empty || !connected || target.width != 640 || target.height != 360)
      throw std::runtime_error("incorrect camera routing or resolution");

    // Intersect the image edges with the gate plane. At 6 m, the 90 degree
    // vertical field covers 12 m, giving 360 / 12 = 30 pixels per metre.
    const sdk::ViewportRegion sensor{0, 0, target.width, target.height};
    auto edge = [&](float x) {
      const auto ray =
          sdk::cameraRay(target.camera, sensor, x, target.height / 2.f);
      if (!(ray.direction.z < 0))
        throw std::runtime_error("camera faces away from the gate");
      return ray.pointAt((gate.min.z - ray.origin.z) / ray.direction.z).x;
    };
    const float left = edge(0);
    const float scale = target.width / (edge(target.width) - left);
    const float liveLeft = (gate.min.x - left) * scale;
    if (target.render)
      displayedLeft = liveLeft;
    if (target.render != (step % 2 == 0) ||
        !(std::abs(gate.size().x * scale - 60) < 0.01f &&
          std::abs(liveLeft - (380 + step * 7.5f)) < 0.01f &&
          std::abs(displayedLeft - (380 + (step / 2) * 15)) < 0.01f))
      throw std::runtime_error("wrong gate coverage or refresh time");

    // This host checks the requests in memory and writes no files.
    const auto &capture = target.output;
    const auto active = sdk::readField<bool>(*camera, "isActive");
    if (!active || *active != (step <= 2) ||
        capture.write != (step == 0 || step == 2) ||
        (capture.write &&
         (capture.frame != step / 2 + 1 ||
          capture.urls.at(0) !=
              "gate" + std::to_string(capture.frame) + ".png")))
      throw std::runtime_error("incorrect recording schedule");
    std::cout << time << " s, gate at " << liveLeft << " px, monitor at "
              << displayedLeft << " px, "
              << (capture.write ? capture.urls.front() : "no capture") << '\n';
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Security monitor: " << error.what() << '\n';
  return 1;
}
