// Playout monitor for an eight-second lower third at 25 fps. An unscheduled
// four-second cutaway should hold the last frame, then resume without a skip.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
constexpr auto overlay = R"(<X3D profile="Immersive" version="4.1">
  <Scene>
    <TimeSensor DEF="Cue" cycleInterval="8" pauseTime="3"/>
    <PositionInterpolator DEF="Wipe" key="0 1" keyValue="0 0 0 200 0 0"/>
    <Transform DEF="Marker"><Shape><Box size="1 5 1"/></Shape></Transform>
    <ROUTE fromNode="Cue" fromField="fraction_changed" toNode="Wipe" toField="set_fraction"/>
    <ROUTE fromNode="Wipe" fromField="value_changed" toNode="Marker" toField="set_translation"/>
  </Scene>
</X3D>)";
}

int main() try {
  constexpr int fps = 25, hold = 3 * fps, back = 7 * fps, end = 12 * fps;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(overlay, sdk::Encoding::XML));
  const auto cue = session->scene().defs.at("Cue");
  const auto initial = session->fullSnapshot();
  if (initial.added.size() != 1)
    throw std::runtime_error("expected one wipe marker");
  const auto id = initial.added.front();

  std::cout << "wall_frame,program_frame,paused\n";
  for (int frame = 0; frame <= end + fps; ++frame) {
    // X3D compares the most recent commands. Setting both times up front
    // would supersede the pause. Arm the return during the cutaway.
    if (frame == hold + fps &&
        session->context().postEvent(cue.get(), "set_resumeTime",
                                     double(back) / fps) !=
            sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not arm the return to air");
    session->tick(double(frame) / fps);
    session->delta();
    const auto x =
        session->extractor().item(id).worldTransform.transformPoint({}).x;
    const bool paused = sdk::readField<bool>(*cue, "isPaused").value();
    const bool active = sdk::readField<bool>(*cue, "isActive").value();
    const bool cutaway = frame >= hold && frame < back;
    const int program = frame < hold ? frame
                        : cutaway    ? hold - 1
                                     : std::min(frame - (back - hold), 8 * fps);
    if (frame % fps == 0)
      std::cout << frame << ',' << x << ',' << paused << '\n';
    if (paused != cutaway || active != (frame < end) ||
        !(std::abs(x - program) < 0.001f))
      throw std::runtime_error("wipe or cue state out of sync at frame " +
                               std::to_string(frame));
  }
  if (sdk::readField<double>(*cue, "cycleCompleteTime").value() !=
          double(end) / fps ||
      sdk::readField<double>(*cue, "elapsedTime").value() != 8)
    throw std::runtime_error("wall and on-air durations disagree");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Broadcast cue failed: " << e.what() << '\n';
  return 1;
}
