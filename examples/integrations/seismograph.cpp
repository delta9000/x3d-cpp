// Replay a 100 Hz ground velocity record. Point markers and a continuous
// strip chart should agree even when several samples arrive between frames.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto scene = R"(<X3D profile="Immersive" version="4.0"><Scene>
    <Shape><PointSet><Coordinate DEF="Samples"/></PointSet></Shape>
    <Shape><LineSet vertexCount="8"><Coordinate DEF="Trace"
      point="-80 0 0 -70 0 0 -60 0 0 -50 0 0 -40 0 0 -30 0 0 -20 0 0 -10 0 0"/>
    </LineSet></Shape>
    <ROUTE fromNode="Samples" fromField="point_changed" toNode="Trace" toField="set_point"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(scene, sdk::Encoding::XML));
  const auto &defs = session->scene().defs;
  const auto samples = defs.at("Samples");
  using Window = x3d::core::MFVec3f;
  auto buffer = sdk::readField<Window>(*defs.at("Trace"), "point").value();
  if (buffer.size() != 8)
    throw std::runtime_error("incorrect window length");

  const auto append = [&](float velocity) {
    const auto time = buffer.back().x + 10; // milliseconds
    buffer.erase(buffer.begin());
    buffer.push_back({time, velocity, 0});
  };
  const auto post = [&] {
    if (session->context().postEvent(samples.get(), "set_point", buffer) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("recorder update rejected");
  };
  // Test what happens if the recorder posts each sample separately. The
  // source stores both successive writes but the ROUTE fires once per tick.
  append(1);
  post();
  append(-4);
  post();
  session->tick(0.01);
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 2)
    throw std::runtime_error("missing markers or strip chart");
  const auto latest = sdk::readField<Window>(*samples, "point").value().at(7);
  const auto chart =
      sdk::readField<Window>(*defs.at("Trace"), "point").value().at(7);
  std::cout << "Two posts, one tick: recorder " << latest.x << " ms, chart "
            << chart.x << " ms\n";
  if (latest.x != 10 || latest.y != -4 || chart.x != 0 || chart.y != 1)
    throw std::runtime_error("unexpected simultaneous delivery");

  // Collect each burst on the host, then transfer its complete window once.
  const auto display = [&](float expectedPeak, float expectedTime) {
    post();
    session->tick(buffer.back().x / 1000.);
    const auto delta = session->delta();
    if (delta.truncated || delta.updatedGeometry.size() != 2)
      throw std::runtime_error("incomplete waveform refresh");
    for (auto id : delta.updatedGeometry) {
      const auto &mesh = session->extractor().item(id).mesh;
      if (!mesh || mesh->positions.size() != buffer.size())
        throw std::runtime_error("missing seismograph samples");
      float peak = -1, time = 0;
      for (std::size_t i = 0; i < buffer.size(); ++i) {
        const auto p = mesh->positions[i];
        if (p.x != buffer[i].x || p.y != buffer[i].y)
          throw std::runtime_error("marker or trace out of sync");
        if (std::abs(p.y) > peak) {
          peak = std::abs(p.y);
          time = p.x;
        }
      }
      if (peak != expectedPeak || time != expectedTime)
        throw std::runtime_error("incorrect peak ground velocity");
      if (mesh->topology == sdk::Topology::Lines)
        std::cout << "Window ending " << buffer.back().x << " ms, peak " << peak
                  << " mm/s at " << time << " ms\n";
    }
  };
  for (float v : std::array{3.f, 0.f, -2.f, -7.f, 1.f, 0.f})
    append(v);
  display(7, 50);
  for (int i = 0; i < 8; ++i)
    append(0);
  display(0, 80); // The transient has scrolled off the chart.
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Seismograph failed: " << e.what() << '\n';
  return 1;
}
