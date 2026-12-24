// The one translation unit that meets pl_mpeg.
#include "PlMpegMovie.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <utility>
#include <vector>

// Zeroed, so that a stream which never fills its reference frames shows black
// instead of old heap contents. pl_mpeg does not check for a failed allocation.
namespace {
void *plmAllocate(std::size_t size) {
  void *p = std::calloc(1, size);
  if (!p) throw std::bad_alloc();
  return p;
}
void *plmReallocate(void *old, std::size_t size) {
  void *p = std::realloc(old, size);
  if (!p) throw std::bad_alloc();
  return p;
}
} // namespace
#define PLM_MALLOC(size) plmAllocate(size)
#define PLM_REALLOC(p, size) plmReallocate(p, size)
#define PLM_FREE(p) std::free(p)
#define PL_MPEG_IMPLEMENTATION
#include "pl_mpeg.h" // vendor/pl_mpeg.h with vendor/pl_mpeg-bounds.patch applied

namespace x3d::runtime::io::plmpeg {
namespace {

using Bytes = std::vector<std::uint8_t>;

template <auto Destroy> struct Deleter {
  template <class T> void operator()(T *p) const { Destroy(p); }
};
using VideoPtr = std::unique_ptr<plm_video_t, Deleter<&plm_video_destroy>>;
using AudioPtr = std::unique_ptr<plm_audio_t, Deleter<&plm_audio_destroy>>;
using DemuxPtr = std::unique_ptr<plm_demux_t, Deleter<&plm_demux_destroy>>;
using BufferPtr = std::unique_ptr<plm_buffer_t, Deleter<&plm_buffer_destroy>>;

constexpr std::size_t kSamples = PLM_AUDIO_SAMPLES_PER_FRAME;

// pl_mpeg only reads a fixed buffer it does not own.
BufferPtr bufferOver(std::span<const std::uint8_t> bytes) {
  return BufferPtr(plm_buffer_create_with_memory(const_cast<std::uint8_t *>(bytes.data()),
                                                 bytes.size(), /*free_when_done=*/0));
}
template <auto Create> auto *decoderOver(std::span<const std::uint8_t> bytes) {
  auto buffer = bufferOver(bytes);
  auto *decoder = Create(buffer.get(), /*destroy_when_done=*/1);
  buffer.release();
  return decoder;
}

// The next start code (00 00 01 xx) at or after `from`: the index of xx.
std::size_t nextCode(std::span<const std::uint8_t> b, std::size_t from) {
  for (std::size_t i = from + 3; i < b.size(); ++i)
    if (b[i - 1] == 1 && b[i - 2] == 0 && b[i - 3] == 0) return i;
  return b.size();
}

} // namespace

// Where decoding can start: an intra picture.
struct SeekPoint {
  std::size_t offset;   // of its start code
  std::size_t picture;  // pictures in the stream before it
  // The first picture in display order that needs nothing from before it: the
  // B pictures stored right after an intra picture may show before it.
  std::size_t clean;
};

struct Streams {
  Bytes video;
  std::vector<SeekPoint> seekPoints;
  std::size_t pictures = 0;
  double frameRate = 0.0;

  Bytes audio;
  std::vector<std::size_t> audioFrames; // offsets of the MP2 frames
  int channels = 1;
  int sampleRate = 0;
  double audioStart = 0.0; // the sound's first sample, seconds after the first picture

  double duration() const { return static_cast<double>(pictures) / frameRate; }
};

namespace {

// 0xBA: a program stream's pack header. 0xB3: an elementary video stream's
// sequence header. A program stream starts with its pack header.
bool isProgramStream(std::span<const std::uint8_t> b, bool &video) {
  b = b.first(std::min<std::size_t>(b.size(), 8192));
  for (std::size_t i = nextCode(b, 0); i < b.size(); i = nextCode(b, i)) {
    if (b[i] == 0xBA) return true;
    if (b[i] == 0xB3) {
      video = true;
      return false;
    }
  }
  return false;
}

void demultiplex(std::span<const std::uint8_t> program, Streams &out) {
  const DemuxPtr demux(decoderOver<&plm_demux_create>(program));
  double videoStart = PLM_PACKET_INVALID_TS, audioStart = PLM_PACKET_INVALID_TS;
  while (const auto *packet = plm_demux_decode(demux.get())) {
    const bool video = packet->type == PLM_DEMUX_PACKET_VIDEO_1;
    if (packet->length == 0 || (!video && packet->type != PLM_DEMUX_PACKET_AUDIO_1)) continue;
    auto &stream = video ? out.video : out.audio;
    auto &start = video ? videoStart : audioStart;
    if (stream.empty()) start = packet->pts;
    stream.insert(stream.end(), packet->data, packet->data + packet->length);
  }
  // A larger offset is a broken time stamp, not a late sound track.
  if (videoStart != PLM_PACKET_INVALID_TS && audioStart != PLM_PACKET_INVALID_TS &&
      std::fabs(audioStart - videoStart) < 10.0)
    out.audioStart = audioStart - videoStart;
}

void indexPictures(Streams &s) {
  // Points this far apart keep the index small beside a hostile stream.
  constexpr std::size_t kSpacing = 1024;
  const std::span<const std::uint8_t> b = s.video;
  constexpr std::size_t kNone = std::numeric_limits<std::size_t>::max();
  std::size_t open = kNone; // the seek point whose B pictures are being counted
  for (std::size_t i = nextCode(b, 0); i < b.size(); i = nextCode(b, i)) {
    if (b[i] != PLM_START_PICTURE) continue;
    const int type = i + 2 < b.size() ? (b[i + 2] >> 3) & 7 : 0;
    if (type != PLM_VIDEO_PICTURE_TYPE_B) open = kNone;
    else if (open != kNone) ++s.seekPoints[open].clean;
    const std::size_t offset = i - 3;
    if (type == PLM_VIDEO_PICTURE_TYPE_INTRA &&
        (s.seekPoints.empty() || offset - s.seekPoints.back().offset >= kSpacing)) {
      open = s.seekPoints.size();
      s.seekPoints.push_back({offset, s.pictures, s.pictures});
    }
    ++s.pictures;
  }
}

// The size of the MP2 frame whose header starts at `at`, or 0.
std::size_t audioFrameSize(const Bytes &b, std::size_t at) {
  if (at + 4 > b.size() || b[at] != 0xFF || (b[at + 1] & 0xFE) != 0xFC) return 0;
  const int bitRate = b[at + 2] >> 4, sampleRate = (b[at + 2] >> 2) & 3;
  if (bitRate == 0 || bitRate == 15 || sampleRate == 3) return 0;
  return static_cast<std::size_t>(144000 * PLM_AUDIO_BIT_RATE[bitRate - 1] /
                                  PLM_AUDIO_SAMPLE_RATE[sampleRate]) + ((b[at + 2] >> 1) & 1);
}

void indexAudio(Streams &s) {
  const Bytes &b = s.audio;
  for (std::size_t at = 0; at + 4 <= b.size();) {
    const std::size_t size = audioFrameSize(b, at);
    const std::size_t end = at + size;
    const int rate = size ? PLM_AUDIO_SAMPLE_RATE[(b[at + 2] >> 2) & 3] : 0;
    // The sync bits can also occur in a frame, so another header or the end of
    // the stream has to follow.
    if (!size || end > b.size() || (s.sampleRate && rate != s.sampleRate) ||
        (end + 4 <= b.size() && !audioFrameSize(b, end))) {
      ++at;
      continue;
    }
    if (s.audioFrames.empty()) {
      s.sampleRate = rate;
      s.channels = b[at + 3] >> 6 == PLM_AUDIO_MODE_MONO ? 1 : 2;
    }
    s.audioFrames.push_back(at);
    at = end;
  }
}

// Decodes one MP2 frame at a time, and holds the last one.
class SoundReader {
public:
  explicit SoundReader(std::shared_ptr<const Streams> streams)
      : streams_(std::move(streams)), audio_(decoderOver<&plm_audio_create_with_buffer>(streams_->audio)),
        start_(std::llround(streams_->audioStart * streams_->sampleRate)) {}

  void read(std::size_t first, std::size_t count, float *out) {
    const int channels = streams_->channels;
    std::fill_n(out, count * channels, 0.0f);
    auto from = static_cast<std::int64_t>(first) - start_;
    const auto end = std::min(from + static_cast<std::int64_t>(count),
                              static_cast<std::int64_t>(streams_->audioFrames.size() * kSamples));
    if (from < 0) {
      out += std::min(-from, static_cast<std::int64_t>(count)) * channels;
      from = 0;
    }
    while (from < end) {
      const auto frame = static_cast<std::size_t>(from) / kSamples;
      const auto in = static_cast<std::size_t>(from) % kSamples;
      const auto take = std::min(kSamples - in, static_cast<std::size_t>(end - from));
      const float *samples = decoded(frame);
      for (std::size_t i = 0; samples && i < take; ++i)
        for (int c = 0; c < channels; ++c) out[i * channels + c] = samples[2 * (in + i) + c];
      out += take * channels;
      from += static_cast<std::int64_t>(take);
    }
  }

private:
  // Interleaved stereo, or null for a frame that does not decode.
  const float *decoded(std::size_t frame) {
    if (frame != held_) {
      // The synthesis filter carries over from the frame before.
      if (frame != held_ + 1 && frame > 0) decode(frame - 1);
      ok_ = decode(frame);
      held_ = frame;
    }
    return ok_ ? audio_->samples.interleaved : nullptr;
  }
  bool decode(std::size_t frame) {
    auto *audio = audio_.get();
    plm_buffer_seek(audio->buffer, streams_->audioFrames[frame]);
    // The offsets are right, so the bit rate may change from frame to frame.
    audio->has_header = 0;
    audio->next_frame_data_size = 0;
    return plm_audio_decode(audio) != nullptr;
  }

  std::shared_ptr<const Streams> streams_;
  AudioPtr audio_;
  std::int64_t start_; // where the first sample plays
  std::size_t held_ = std::numeric_limits<std::size_t>::max() - 1;
  bool ok_ = false;
};

} // namespace

struct Movie::Pictures {
  VideoPtr video;
  extract::VideoFrame frame; // bottom row first
  bool any = false;
  std::size_t shown = std::numeric_limits<std::size_t>::max(); // the picture last asked for
  double time = 0.0;

  std::size_t next() const { return static_cast<std::size_t>(video->frames_decoded); }

  void seek(const SeekPoint &point) {
    auto *v = video.get();
    plm_buffer_seek(v->buffer, point.offset);
    v->start_code = -1;
    v->has_reference_frame = 0;
    v->picture_type = 0;
    v->frames_decoded = static_cast<int>(point.picture);
    v->time = static_cast<double>(point.picture) / v->framerate;
    // B pictures at the very start have nothing to refer to: black, as at first.
    if (point.picture == 0)
      std::memset(v->frames_data, 0,
                  3 * (static_cast<std::size_t>(v->luma_width) * v->luma_height +
                       2 * static_cast<std::size_t>(v->chroma_width) * v->chroma_height));
  }

  void convert(plm_frame_t *source) {
    const auto stride = static_cast<int>(source->width) * 4;
    frame.width = source->width;
    frame.height = source->height;
    // plm_frame_to_rgba leaves alpha alone. It writes 2 x 2 blocks, so an odd
    // last row or column stays as it is here.
    frame.rgba.assign(static_cast<std::size_t>(stride) * source->height, 0xFF);
    plm_frame_to_rgba(source, frame.rgba.data(), stride);
    auto *rows = frame.rgba.data();
    for (std::size_t y = 0, n = source->height; y < n / 2; ++y)
      std::swap_ranges(rows + y * stride, rows + (y + 1) * stride, rows + (n - 1 - y) * stride);
  }
};

Movie::Movie(std::shared_ptr<const Streams> streams, std::unique_ptr<Pictures> pictures)
    : streams_(std::move(streams)), pictures_(std::move(pictures)) {}
Movie::~Movie() = default;

std::unique_ptr<Movie> Movie::open(std::span<const std::uint8_t> bytes) {
  auto streams = std::make_shared<Streams>();
  bool video = false;
  if (isProgramStream(bytes, video)) demultiplex(bytes, *streams);
  else if (video) streams->video.assign(bytes.begin(), bytes.end());
  if (streams->video.empty()) return nullptr;

  auto pictures = std::make_unique<Pictures>();
  pictures->video.reset(decoderOver<&plm_video_create_with_buffer>(streams->video));
  auto *decoder = pictures->video.get();
  streams->frameRate = plm_video_get_framerate(decoder);
  if (plm_video_get_width(decoder) <= 0 || plm_video_get_height(decoder) <= 0 ||
      !(streams->frameRate > 0.0))
    return nullptr;
  indexPictures(*streams);
  if (streams->pictures == 0 || streams->pictures > std::numeric_limits<int>::max()) return nullptr;
  indexAudio(*streams);
  return std::unique_ptr<Movie>(new Movie(std::move(streams), std::move(pictures)));
}

std::uint32_t Movie::width() const { return static_cast<std::uint32_t>(pictures_->video->width); }
std::uint32_t Movie::height() const { return static_cast<std::uint32_t>(pictures_->video->height); }
double Movie::frameRate() const { return streams_->frameRate; }
double Movie::duration() const { return streams_->duration(); }
double Movie::frameTime() const { return pictures_->time; }

const extract::VideoFrame *Movie::frame(double seconds) {
  auto &p = *pictures_;
  const auto &s = *streams_;
  // The small addition keeps 0.04 s at 25 pictures a second on picture 1.
  const double at = std::floor((seconds > 0.0 ? seconds : 0.0) * s.frameRate + 1e-6);
  const auto last = s.pictures - 1;
  const auto want = at < static_cast<double>(last) ? static_cast<std::size_t>(at) : last;
  if (want == p.shown) return p.any ? &p.frame : nullptr;

  const auto after = std::upper_bound(s.seekPoints.begin(), s.seekPoints.end(), want,
                                      [](std::size_t w, const SeekPoint &q) { return w < q.clean; });
  const SeekPoint start{0, 0, 0};
  const SeekPoint &point = after == s.seekPoints.begin() ? start : *(after - 1);
  if (want < p.next() || point.picture > p.next()) p.seek(point);

  plm_frame_t *decoded = nullptr;
  while (p.next() <= want) {
    auto *next = plm_video_decode(p.video.get());
    if (!next) break; // a stream with fewer pictures than start codes holds its last
    decoded = next;
  }
  p.shown = want;
  if (decoded) {
    p.convert(decoded);
    p.any = true;
    p.time = decoded->time;
  }
  return p.any ? &p.frame : nullptr;
}

PcmTrack Movie::sound() const {
  if (streams_->audioFrames.empty()) return {};
  auto reader = std::make_shared<SoundReader>(streams_);
  PcmTrack track;
  track.channels = streams_->channels;
  track.sampleRate = static_cast<float>(streams_->sampleRate);
  track.frames = static_cast<std::size_t>(std::llround(streams_->duration() * streams_->sampleRate));
  track.read = [reader](std::size_t first, std::size_t count, float *out) {
    reader->read(first, count, out);
  };
  return track;
}

} // namespace x3d::runtime::io::plmpeg
