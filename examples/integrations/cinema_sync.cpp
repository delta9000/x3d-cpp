// Check a cinema's rewind cue with a synthetic 24 fps proxy. One RGBA
// pixel encodes the frame number. The host never opens a file or device.
#include "MediaTimeSystem.hpp"
#include "MovieDecoder.hpp"
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;
namespace media = x3d::runtime::extract;
namespace {
constexpr auto screen = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape><Appearance>
    <MovieTexture url='"master.mpg" "proxy.mpg"' startTime="2" speed="-2"/>
  </Appearance><Box size="8 4.5 0.05"/></Shape>
</Scene></X3D>)";

struct Cue {
  double wall, source;
  int frame;
  bool playing;
};
constexpr Cue cues[] = {{1, 4, 95, false},      {2, 4, 95, true},
                        {2.25, 3.5, 84, true},  {3, 2, 48, true},
                        {3.875, 0.25, 6, true}, {4, 0, 0, false},
                        {5, 0, 0, false}};
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(screen, sdk::Encoding::XML));
  session->fullSnapshot();
  const auto movie = [&] {
    const auto list = session->extractor().movies();
    if (list.size() != 1 || !list.front().node)
      throw std::runtime_error("expected one movie on the screen");
    return list.front();
  };

  bool waiting = true;
  const media::MovieDecoder decode = [&](const std::string &url, double t) {
    if (url == "master.mpg" && waiting)
      return media::FrameResult::makePending();
    if (url != "proxy.mpg" || !(t >= 0))
      return media::FrameResult::makeFailed();
    // Before a reverse clip opens, +infinity means its final frame.
    // Once loaded, exactly 4 s also selects frame 95, never 96.
    const auto frame = static_cast<std::uint8_t>(std::min(t * 24, 95.0));
    return media::FrameResult::makeReady({1, 1, {frame, 0, 0, 255}}, 4.0);
  };
  const auto first = movie();
  std::size_t chosen = 0;
  if (first.time != std::numeric_limits<double>::infinity() ||
      !media::decodeMovieCandidates(decode, first.urls, first.time, &chosen)
           .pending() ||
      chosen != 0)
    throw std::runtime_error("pending master lost priority during rewind");
  waiting = false;
  const auto proxy =
      media::decodeMovieCandidates(decode, first.urls, first.time, &chosen);
  if (!proxy.ready() || chosen != 1 || proxy.frame.rgba.at(0) != 95)
    throw std::runtime_error("missing last frame of fallback proxy");

  auto &ctx = session->context();
  auto &node = *first.node;
  sdk::reportTextureLoaded(ctx, node, {1, 1, 4});
  sdk::reportMovieHasSound(ctx, node, true);
  x3d::runtime::reportMovieDuration(ctx, node, proxy.durationSeconds);

  std::cout << first.urls.at(chosen) << "\nwall_s,source_s,frame,playing\n";
  for (const auto &cue : cues) {
    session->tick(cue.wall);
    session->delta();
    if (node.getWidth() != 1 || node.getHeight() != 1 ||
        node.getColorDepth() != 4 || !node.getHasSound() ||
        node.getDuration_changed() != 4)
      throw std::runtime_error("missing proxy metadata after tick");
    const auto shot = movie();
    const auto sample =
        media::decodeMovieCandidates(decode, shot.urls, shot.time);
    if (!sample.ready() || !(std::abs(shot.time - cue.source) < 1e-8) ||
        sample.frame.rgba.at(0) != cue.frame ||
        node.getIsActive() != cue.playing)
      throw std::runtime_error("missed rewind cue at " +
                               std::to_string(cue.wall) + " s");
    std::cout << cue.wall << ',' << shot.time << ','
              << int(sample.frame.rgba[0]) << ',' << node.getIsActive() << '\n';
  }
  // A new URL invalidates duration, but fields from the last successful
  // load may linger. Bind metadata to the source that supplied it.
  if (ctx.writeField(&node, "url", x3d::core::MFString{"next.mpg"}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not replace movie");
  session->tick(6);
  session->delta();
  const auto next = movie();
  if (next.urls.at(0) != "next.mpg")
    throw std::runtime_error("previous movie is still selected");
  std::cout << "Awaiting " << next.urls.front() << ", duration "
            << node.getDuration_changed() << ", width " << node.getWidth()
            << ", colour depth " << node.getColorDepth() << ", sound "
            << node.getHasSound() << '\n';
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Cinema sync failed: " << e.what() << '\n';
  return 1;
}
