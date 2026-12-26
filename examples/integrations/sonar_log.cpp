// Locate a forward contact in synthetic two-hydrophone survey records.
// The listener represents the boat's heading. North is -Z and east is +X.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "x3d/extract.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace audio = x3d::runtime;

namespace {
double relativeBearing(const audio::NodeParams &p) {
  if (p.sampleChannels != 2 || p.samples.empty() || p.samples.size() % 2 ||
      !(p.sampleRate > 0))
    throw std::runtime_error("incomplete hydrophone pair");
  const auto peak = [](auto first, auto last) {
    const auto strongest = std::max_element(first, last, [](float a, float b) {
      return std::abs(a) < std::abs(b);
    });
    if (std::abs(*strongest) < 0.5f)
      throw std::runtime_error("no distinct arrival");
    return strongest - first;
  };
  // Consecutive planes hold all port samples, then all starboard samples.
  const auto split = p.samples.begin() + p.samples.size() / 2;
  const auto lag =
      peak(p.samples.begin(), split) - peak(split, p.samples.end());
  constexpr double waterSpeed = 1500, spacing = 0.75;
  const double dt = static_cast<double>(lag) / p.sampleRate;
  const double sine = dt * waterSpeed / spacing;
  if (!(std::abs(sine) <= 1))
    throw std::runtime_error("arrival lag exceeds array width");
  std::cout << "Port lag " << dt * 1e6 << " us\n";
  return std::asin(sine);
}
} // namespace

int main() try {
  constexpr auto survey = R"(<X3D version="4.0" profile="Full"><Scene>
    <ListenerPointSource DEF="Boat" orientation="0 1 0 -1.57079633" trackCurrentView="false"/>
    <SpatialSound>
      <BufferAudioSource DEF="Log" numberOfChannels="2" sampleRate="8000"
        buffer="0 0.1 0 -0.9 0 0 0 0   0 0.8 0 0.1 0 0 0 0"/>
    </SpatialSound>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(survey, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  sdk::attachStandardRuntime(doc.scene, ctx);
  auto graph = std::make_shared<audio::RecordingBackend>();
  auto sound = std::make_shared<audio::SoundSystem>(graph);
  for (const auto &node : doc.scene.rootNodes)
    sound->attach(node.get(), ctx);
  ctx.addSystem(sound);
  if (!ctx.setViewerWorldPose(sdk::Mat4::identity()))
    throw std::runtime_error("invalid chart view");
  ctx.tick(0);
  const auto &log = dynamic_cast<const x3d::nodes::BufferAudioSource &>(
      *doc.scene.defs.at("Log"));
  auto *boat = dynamic_cast<x3d::nodes::ListenerPointSource *>(
      doc.scene.defs.at("Boat").get());
  const auto buffer =
      std::ranges::find(graph->creates, audio::NodeKind::Buffer,
                        &audio::RecordingBackend::CreateOp::kind);
  if (!boat || sound->listener() != boat || buffer == graph->creates.end() ||
      log.getBufferLength() != 8 || log.getBufferDuration() != 0.001)
    throw std::runtime_error("missing survey pose or frame count");
  const double offset = relativeBearing(buffer->params);
  const auto check = [&](double expected) {
    const auto last = [&](audio::Param parameter) {
      for (auto it = graph->setParams.rbegin(); it != graph->setParams.rend();
           ++it)
        if (it->param == parameter)
          return it->value;
      throw std::runtime_error("missing listener heading");
    };
    const double heading = std::atan2(last(audio::Param::ListenerForwardX),
                                      -last(audio::Param::ListenerForwardZ));
    const double degrees = (heading + offset) * 180 / std::numbers::pi;
    std::cout << log.getBufferLength() << " frames, contact " << degrees
              << " degrees clockwise from north\n";
    if (!(std::abs(degrees - expected) < 1e-4))
      throw std::runtime_error("incorrect chart bearing");
  };
  check(120);
  graph->setParams.clear();
  if (ctx.writeField(boat, "trackCurrentView", true) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("cannot select chart view");
  ctx.tick(0.0005);
  check(30); // Tracking replaces the archived eastward heading with north.
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Sonar log: " << e.what() << '\n';
  return 1;
}
