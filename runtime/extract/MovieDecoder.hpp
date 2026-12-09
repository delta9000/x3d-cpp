// runtime/extract/MovieDecoder.hpp — the MovieDecoder seam (ADR-0041).
//
// MovieTexture frame decode is a consumer-side seam, exactly like TextureResolver
// (ADR-0024) and FontMetrics (ADR-0025): the SDK core never links a video codec.
// The extractor surfaces a MovieTexture as TextureRef::Source::Movie (url +
// sampler descriptor) and the X3DTimeDependentSystem drives its time-dependent
// fields (startTime/stopTime/loop/speed -> isActive/elapsedTime). What this seam
// adds is the frame-decode path: given a movie URL and the media time the consumer
// already computed, return the RGB(A) frame to upload as a texture.
//
// threading / ownership contract (mirrors the other seams):
//   * The callback is owned by the consumer; the SDK never invokes it and never
//     opens a media file or links a codec internally. A consumer can call
//     decodeMovieCandidates to apply the URL list and frame contract.
//   * It is called for each attempted URL with the media time (seconds into
//     the clip) the consumer derived from the time-dependent
//     lifecycle. The backend owns a per-URL decoder context internally — sequential
//     decode is cheap; seeking is the expensive path.
//   * Status mirrors AssetResolver/TextureResolver:
//       - Ready   -> upload `frame` (tightly packed RGBA8, bottom-left origin / GL).
//       - Pending -> not decoded yet; keep the previously uploaded frame; the
//                    render loop must not block.
//       - Failed  -> no data; white / last-frame fallback.
//   * EOF with loop=FALSE holds the last frame; loop=TRUE wraps. The media time
//     the consumer passes already reflects any loop wrap, so the backend just
//     decodes the requested time. Positive infinity requests the final frame
//     before a duration is known.
//
#ifndef X3D_RUNTIME_EXTRACT_MOVIE_DECODER_HPP
#define X3D_RUNTIME_EXTRACT_MOVIE_DECODER_HPP

#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <new>
#include <span>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace x3d::runtime::extract {

// One decoded video frame. `rgba` is tightly packed RGBA8 (4 bytes/pixel,
// width*height*4 bytes) with a bottom-left origin so it uploads directly as a GL
// texture with no flip — the same convention as TexturePixelResult.
struct VideoFrame {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::vector<std::uint8_t> rgba;
};

// Lifecycle of a single decode request. Pending is the "not yet" state that keeps
// the render loop non-blocking.
enum class FrameStatus { Ready, Pending, Failed };

// status + frame. For Pending/Failed `frame` is empty.
struct FrameResult {
  FrameStatus status = FrameStatus::Failed;
  VideoFrame frame;
  double durationSeconds = -1.0; // normal clip duration, or unknown

  bool ready() const { return status == FrameStatus::Ready; }
  bool pending() const { return status == FrameStatus::Pending; }
  bool failed() const { return status == FrameStatus::Failed; }

  static FrameResult makeReady(VideoFrame f, double durationSeconds = -1.0) {
    return FrameResult{FrameStatus::Ready, std::move(f), durationSeconds};
  }
  static FrameResult makePending() {
    return FrameResult{FrameStatus::Pending, {}};
  }
  static FrameResult makeFailed() { return FrameResult{FrameStatus::Failed, {}}; }
};

// the callback type. (url, mediaTimeSeconds) -> FrameResult. Copyable value type
// so it threads through the consumer's render state identically to AssetResolver /
// FontMetrics. Owned by the consumer; the SDK never calls it.
using MovieDecoder =
    std::function<FrameResult(const std::string &url, double mediaTimeSeconds)>;

/// Apply §9.3.2 to a movie's URL list. Pending retains precedence and
/// identifies the candidate so the consumer can keep its uploaded frame.
/// On exhaustion, chosen receives urls.size(). The consumer supplies a
/// decoder bound to the document base and can limit the frame dimensions.
inline FrameResult decodeMovieCandidates(
    const MovieDecoder &decoder, std::span<const std::string> urls,
    double mediaTimeSeconds, std::size_t *chosen = nullptr,
    std::uint32_t maxSide = std::numeric_limits<std::uint32_t>::max()) {
  if (chosen) *chosen = urls.size();
  if (!decoder) return FrameResult::makeFailed();
  for (std::size_t i = 0; i < urls.size(); ++i) {
    if (urls[i].empty()) continue;
    try {
      auto result = decoder(urls[i], mediaTimeSeconds);
      if (result.failed()) continue;
      if (result.ready()) {
        const auto &frame = result.frame;
        // Division keeps byte-count validation safe for arbitrary dimensions.
        if (!frame.width || !frame.height || frame.width > maxSide || frame.height > maxSide ||
            frame.rgba.size() % 4 != 0 || (frame.rgba.size() / 4) % frame.width != 0 ||
            (frame.rgba.size() / 4) / frame.width != frame.height)
          continue;
      }
      if (chosen) *chosen = i;
      return result;
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &) {
      // A transport or decoder rejection applies to this candidate.
    }
  }
  return FrameResult::makeFailed();
}

// Default seam value: a decoder that never produces a frame (always Failed). Used
// when no backend is wired — movie-textured surfaces fall back to white/last, the
// same always-safe behaviour as an unwired TextureResolver.
inline MovieDecoder makeNullMovieDecoder() {
  return [](const std::string &, double) { return FrameResult::makeFailed(); };
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_MOVIE_DECODER_HPP
