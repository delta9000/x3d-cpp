// PcmTrack.hpp: sound a Buffer source reads while it plays, for a track too
// long to hold decoded (ADR-0052).
#ifndef X3D_RUNTIME_PCM_TRACK_HPP
#define X3D_RUNTIME_PCM_TRACK_HPP

#include <cstddef>
#include <functional>

namespace x3d::runtime {

struct PcmTrack {
  int channels = 1;
  float sampleRate = 0.0f;
  std::size_t frames = 0;
  /// Writes `count` interleaved frames from `first` on to `out`; the range lies
  /// within `frames`. Called from the thread that renders, inside the call.
  std::function<void(std::size_t first, std::size_t count, float *out)> read;

  explicit operator bool() const { return read && frames != 0 && channels > 0 && sampleRate > 0.0f; }
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PCM_TRACK_HPP
