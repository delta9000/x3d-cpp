// runtime/io/plmpeg/PlMpegMovieDecoder.cpp — the one translation unit that meets
// pl_mpeg. PL_MPEG_IMPLEMENTATION is defined exactly here so the codec lives in a
// single isolated object file and never leaks past the x3d_plmpeg target.
//
// MPEG-1 Systems streams are demultiplexed into their video bytes. The same
// sequential decoder handles those bytes and elementary MPEG-1 Video streams.
#include "PlMpegMovieDecoder.hpp"

#include <algorithm> // std::swap_ranges
#include <cstddef>
#include <cstdint>
#include <cstdlib> // std::malloc / std::calloc / std::free
#include <cstring> // std::memcpy
#include <map>
#include <memory>
#include <string>
#include <utility>

// Zeroed, so that a stream which never fills its reference frames shows black
// instead of old heap contents.
#define PLM_MALLOC(size) std::calloc(1, size)
#define PLM_REALLOC(p, size) std::realloc(p, size)
#define PLM_FREE(p) std::free(p)
#define PL_MPEG_IMPLEMENTATION
#include "pl_mpeg.h" // vendor/pl_mpeg.h with vendor/pl_mpeg-bounds.patch applied

namespace x3d::runtime::io::plmpeg {
namespace {

using x3d::runtime::extract::AssetKind;
using x3d::runtime::extract::AssetResolver;
using x3d::runtime::extract::FrameResult;
using x3d::runtime::extract::MovieDecoder;
using x3d::runtime::extract::VideoFrame;

struct PlmDeleter {
  void operator()(plm_t *p) const {
    if (p) plm_destroy(p);
  }
};
struct PlmVideoDeleter {
  void operator()(plm_video_t *p) const {
    if (p) plm_video_destroy(p); // owns its plm_buffer (destroy_when_done)
  }
};
using PlmPtr = std::unique_ptr<plm_t, PlmDeleter>;
using PlmVideoPtr = std::unique_ptr<plm_video_t, PlmVideoDeleter>;

// The retained bytes let a backwards seek rebuild the sequential decoder.
struct Context {
  std::vector<std::uint8_t> rawBytes;
  PlmVideoPtr video;
  double duration = -1.0;
  double lastDecodedTime = -1.0;
  bool haveFrame = false;
  VideoFrame lastFrame;
  bool failed = false;
};

// (Re)create a raw-video decoder over a fresh malloc'd copy of `bytes` that the
// decoder owns (free_when_done=1). The Context keeps `bytes` as an untouched master
// so it can rebuild on a backward seek; each decoder gets its own buffer, so there
// is no shared-memory aliasing between the old and new decoder during a rebuild.
// Returns nullptr on a malformed stream.
PlmVideoPtr makeRawVideo(const std::vector<std::uint8_t> &bytes) {
  const std::size_t n = bytes.size();
  auto *buf = static_cast<std::uint8_t *>(std::malloc(n));
  if (!buf) return nullptr;
  std::memcpy(buf, bytes.data(), n);
  plm_buffer_t *pbuf =
      plm_buffer_create_with_memory(buf, n, /*free_when_done=*/1);
  plm_video_t *vid =
      pbuf ? plm_video_create_with_buffer(pbuf, /*destroy_when_done=*/1) : nullptr;
  if (!vid || plm_video_get_width(vid) <= 0 || plm_video_get_height(vid) <= 0) {
    if (vid)
      plm_video_destroy(vid); // frees buf
    else if (pbuf)
      plm_buffer_destroy(pbuf); // frees buf
    else
      std::free(buf);
    return nullptr;
  }
  return PlmVideoPtr(vid);
}

// First start code in the first few KB: 0xBA => program stream, 0xB3 => raw video
// elementary stream. A program stream's first start code is the pack header, which
// precedes any sequence header, so returning on the first match disambiguates.
char detectStreamKind(const std::vector<std::uint8_t> &b) {
  const std::size_t limit = b.size() < 8192 ? b.size() : 8192;
  for (std::size_t i = 0; i + 3 < limit; ++i) {
    if (b[i] == 0 && b[i + 1] == 0 && b[i + 2] == 1) {
      if (b[i + 3] == 0xBA) return 'P'; // pack header -> program stream
      if (b[i + 3] == 0xB3) return 'V'; // sequence header -> raw video
    }
  }
  return 0;
}

std::vector<std::uint8_t> demuxVideo(std::vector<std::uint8_t> &program) {
  auto *buffer = plm_buffer_create_with_memory(program.data(), program.size(), 0);
  if (!buffer) return {};
  std::unique_ptr<plm_demux_t, decltype(&plm_demux_destroy)> demux(
      plm_demux_create(buffer, 1), &plm_demux_destroy);
  if (!demux) {
    plm_buffer_destroy(buffer);
    return {};
  }
  std::vector<std::uint8_t> video;
  while (auto *packet = plm_demux_decode(demux.get()))
    if (packet->type == PLM_DEMUX_PACKET_VIDEO_1 && packet->length != 0)
      video.insert(video.end(), packet->data, packet->data + packet->length);
  return video;
}

double videoDuration(const std::vector<std::uint8_t> &bytes, double framesPerSecond) {
  if (!(framesPerSecond > 0.0)) return -1.0;
  std::size_t frames = 0;
  for (std::size_t i = 3; i < bytes.size(); ++i)
    if (bytes[i - 3] == 0 && bytes[i - 2] == 0 && bytes[i - 1] == 1 && bytes[i] == 0)
      ++frames;  // MPEG-1 picture start code
  return frames ? static_cast<double>(frames) / framesPerSecond : -1.0;
}

// frame -> bottom-left-origin RGBA8 (the seam contract); pl_mpeg writes top-left.
VideoFrame toBottomLeftRgba(plm_frame_t *frame) {
  VideoFrame out;
  out.width = frame->width;
  out.height = frame->height;
  const std::size_t stride = static_cast<std::size_t>(frame->width) * 4;
  // Pre-fill 0xFF so the alpha byte ends up 255 (opaque): plm_frame_to_rgba writes
  // R,G,B and leaves the alpha component untouched, so a zero-filled buffer would
  // yield a fully transparent frame.
  out.rgba.assign(stride * frame->height, 0xFF);
  plm_frame_to_rgba(frame, out.rgba.data(), static_cast<int>(stride));
  for (std::uint32_t y = 0; y < frame->height / 2; ++y) {
    std::uint8_t *a = out.rgba.data() + static_cast<std::size_t>(y) * stride;
    std::uint8_t *b = out.rgba.data() +
                      static_cast<std::size_t>(frame->height - 1 - y) * stride;
    std::swap_ranges(a, a + stride, b);
  }
  return out;
}

} // namespace

AudioDecoder makePlMpegMovieAudioDecoder(std::size_t maxSamples) {
  return [maxSamples](const std::vector<std::uint8_t> &bytes) -> DecodedAudio {
    if (bytes.empty()) return {};
    auto *copy = static_cast<std::uint8_t *>(std::malloc(bytes.size()));
    if (!copy) return {};
    std::memcpy(copy, bytes.data(), bytes.size());
    PlmPtr plm(plm_create_with_memory(copy, bytes.size(), /*free_when_done=*/1));
    if (!plm) { std::free(copy); return {}; }
    if (plm_get_num_audio_streams(plm.get()) == 0) return {};
    plm_set_video_enabled(plm.get(), 0);
    DecodedAudio out;
    while (plm_samples_t *frame = plm_decode_audio(plm.get())) {
      if (out.sampleRate <= 0.0f) out.sampleRate = static_cast<float>(plm_get_samplerate(plm.get()));
      if (frame->count > maxSamples - out.samples.size()) return {};
      for (unsigned i = 0; i < frame->count; ++i)
        out.samples.push_back(0.5f * (frame->interleaved[2 * i] + frame->interleaved[2 * i + 1]));
    }
    out.ok = out.sampleRate > 0.0f && !out.samples.empty();
    return out;
  };
}

MovieDecoder makePlMpegMovieDecoder(AssetResolver resolver) {
  // Shared so the returned std::function stays copyable while every copy talks to
  // the same per-URL context cache (sequential decode needs a persistent decoder).
  auto cache = std::make_shared<std::map<std::string, Context>>();

  return [cache, resolver](const std::string &url,
                           double mediaTimeSeconds) -> FrameResult {
    auto it = cache->find(url);
    if (it == cache->end()) {
      // First sight of this URL: fetch the encoded bytes and open a context.
      if (!resolver) {
        (*cache)[url].failed = true;
        return FrameResult::makeFailed();
      }
      AssetResolver res = resolver;
      auto asset = res(url, AssetKind::Movie);
      if (asset.pending())
        return FrameResult::makePending(); // not cached: retry next frame.
      if (!asset.ready() || asset.bytes.empty()) {
        (*cache)[url].failed = true;
        return FrameResult::makeFailed();
      }

      const char kind = detectStreamKind(asset.bytes);
      Context ctx;
      if (kind == 'V') ctx.rawBytes = std::move(asset.bytes);
      else if (kind == 'P') ctx.rawBytes = demuxVideo(asset.bytes);
      if (!ctx.rawBytes.empty()) ctx.video = makeRawVideo(ctx.rawBytes);
      if (!ctx.video) {
        (*cache)[url].failed = true;
        return FrameResult::makeFailed();
      }
      ctx.duration = videoDuration(ctx.rawBytes, plm_video_get_framerate(ctx.video.get()));
      it = cache->emplace(url, std::move(ctx)).first;
    }

    Context &ctx = it->second;
    if (ctx.failed) return FrameResult::makeFailed();

    const double t = mediaTimeSeconds >= 0.0 ? mediaTimeSeconds : 0.0;

    // Seeking backwards (loop wrap / re-render): rebuild the decoder from the
    // retained bytes. plm_video_rewind does not recover after the stream has hit
    // EOF, so a fresh decoder is the reliable rewind.
    if (t + 1e-9 < ctx.lastDecodedTime) {
      ctx.video = makeRawVideo(ctx.rawBytes);
      ctx.lastDecodedTime = -1.0;
      ctx.haveFrame = false;
      if (!ctx.video) return FrameResult::makeFailed();
    }
    plm_video_t *vid = ctx.video.get();
    if (!vid) return FrameResult::makeFailed();

    // Decode forward while the next frame's time is still <= t; the decoder's
    // internal time is the time of the frame about to be decoded. Convert only the
    // final frame. plm_video_get_time advances by 1/fps per decode, so this lands
    // on the greatest frame time <= t (and on the last frame at/after EOF).
    plm_frame_t *cur = nullptr;
    while (!plm_video_has_ended(vid) &&
           (!ctx.haveFrame || plm_video_get_time(vid) <= t + 1e-9)) {
      plm_frame_t *f = plm_video_decode(vid);
      if (!f) break;
      cur = f;
      ctx.haveFrame = true;
      ctx.lastDecodedTime = f->time;
    }
    if (cur) ctx.lastFrame = toBottomLeftRgba(cur);
    if (!ctx.haveFrame) return FrameResult::makeFailed();
    return FrameResult::makeReady(ctx.lastFrame, ctx.duration);
  };
}

} // namespace x3d::runtime::io::plmpeg
