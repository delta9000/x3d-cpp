// An MPEG-1 movie in memory. Codec headers stay private. See ADR-0041.
#ifndef X3D_RUNTIME_IO_PLMPEG_PLMPEG_MOVIE_HPP
#define X3D_RUNTIME_IO_PLMPEG_PLMPEG_MOVIE_HPP

#include "MovieDecoder.hpp" // x3d::runtime::extract::VideoFrame
#include "PcmTrack.hpp"     // x3d::runtime::PcmTrack

#include <cstdint>
#include <memory>
#include <span>

namespace x3d::runtime::io::plmpeg {

struct Streams;

/// The first video and MP2 sound streams of an MPEG-1 program stream, or an
/// MPEG-1 elementary video stream. Pictures decode one at a time; use frame()
/// and frameTime() on one thread at a time. The rest reads only what open()
/// found, so other threads may call it meanwhile.
class Movie {
public:
  /// Copies the streams out of `bytes`. Null when there is no MPEG-1 picture.
  static std::unique_ptr<Movie> open(std::span<const std::uint8_t> bytes);
  ~Movie();
  Movie(const Movie &) = delete;
  Movie &operator=(const Movie &) = delete;

  std::uint32_t width() const;
  std::uint32_t height() const;
  double frameRate() const;
  /// Seconds from the first picture to the end of the last.
  double duration() const;

  /// The picture shown at `seconds`; past the end (or infinity) the last one.
  /// Starts at the nearest earlier intra picture when that is less work than
  /// decoding on. Valid until the next call. Null when none decodes.
  const extract::VideoFrame *frame(double seconds);
  /// When the picture frame() last returned starts, in seconds.
  double frameTime() const;

  /// The sound track, as long as the pictures: cut, or silent past its end.
  /// Empty without one. It decodes as it is read and outlives the Movie. Each
  /// call makes an independent reader; use one on one thread at a time.
  PcmTrack sound() const;

private:
  struct Pictures;
  Movie(std::shared_ptr<const Streams> streams, std::unique_ptr<Pictures> pictures);
  std::shared_ptr<const Streams> streams_;
  std::unique_ptr<Pictures> pictures_;
};

} // namespace x3d::runtime::io::plmpeg

#endif // X3D_RUNTIME_IO_PLMPEG_PLMPEG_MOVIE_HPP
