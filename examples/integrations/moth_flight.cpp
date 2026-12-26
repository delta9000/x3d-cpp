// Count forward passages through a moving 2 cm slit in a synthetic
// wind-tunnel recording. Each key holds the moth and slit centre in cm.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFVec2f;

int main() try {
  // One frame per 100 ms. The tracker lost the moth at frame four.
  constexpr auto recording = R"(<X3D profile="Full" version="4.0"><Scene>
    <TimeSensor DEF="Replay" cycleInterval="0.8"/>
    <CoordinateInterpolator2D DEF="Pair" key="0 .125 .25 .375 .625 .75 .875 1"
        keyValue="-2 2   0 0
                   1 2   1 0
                   4 2   2 0
                   1 0   3 0
                   7 0   5 0
                   5 0   6 0
                  10 2   7 0
                   6 0   8 0"/>
    <ROUTE fromNode="Replay" fromField="fraction_changed" toNode="Pair" toField="set_fraction"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(recording, sdk::Encoding::XML));
  const auto &track = *session->scene().defs.at("Pair");
  const auto keys = sdk::readField<x3d::core::MFFloat>(track, "key").value();
  std::optional<SFVec2f> previous;
  int passages = 0, misses = 0, gaps = 0;
  for (int frame = 0; frame <= 8; ++frame) {
    session->tick(frame / 10.0);
    const auto pair =
        sdk::readField<x3d::core::MFVec2f>(track, "value_changed").value();
    if (pair.size() != 2 || pair[1].x != frame)
      throw std::runtime_error("lost the moving reference");
    const SFVec2f p{pair[0].x - pair[1].x, pair[0].y - pair[1].y};

    // Fractions are exact eighths. A plausible interpolated position in
    // the slit does not count as a sighting. Break the track on both sides.
    if (!std::binary_search(keys.begin(), keys.end(), frame / 8.f)) {
      if (frame != 4 || p.x != 0 || p.y != 0)
        throw std::runtime_error("unexpected position in the recording gap");
      std::cout << frame * 100 << " ms, interpolated at slit centre, skipped\n";
      previous.reset();
      ++gaps;
      continue;
    }

    // Count an arrival exactly on the plane once, on the incoming segment.
    if (previous && previous->x < 0 && p.x >= 0) {
      const double fraction = -previous->x / (p.x - previous->x);
      const double height = std::lerp(previous->y, p.y, fraction);
      const double ms = 100 * (frame - 1 + fraction);
      const bool inside = std::abs(height) <= 1;
      std::cout << ms << " ms, " << height << " cm above centre, "
                << (inside ? "passage" : "miss") << '\n';
      // At 100 ms the moth is above the slit. From 600 to 700 ms it
      // gains 4 cm on the slit, closing a 1 cm deficit in 25 ms.
      if (inside) {
        ++passages;
        if (!(std::abs(ms - 625) < .001 && std::abs(height - .5) < 1e-5))
          throw std::runtime_error("incorrect transit time or height");
      } else {
        ++misses;
        if (ms != 100 || height != 2)
          throw std::runtime_error("unexpected miss");
      }
    }
    previous = p;
  }
  if (passages != 1 || misses != 1 || gaps != 1)
    throw std::runtime_error("wrong passage, miss or dropout count");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Moth flight failed: " << e.what() << '\n';
  return 1;
}
