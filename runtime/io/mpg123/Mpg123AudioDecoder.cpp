#include "Mpg123AudioDecoder.hpp"

#include <mpg123.h>

#include <algorithm>
#include <array>
#include <memory>
#include <utility>

namespace x3d::runtime::io::mpg123 {

namespace {

struct Close {
  void operator()(mpg123_handle *h) const { mpg123_delete(h); }
};

DecodedAudio decode(const std::vector<std::uint8_t> &bytes, std::size_t maxSamples) {
  // Needed before 1.27, harmless and thread-safe after; the static runs it once.
  static const bool ready = mpg123_init() == MPG123_OK;
  if (!ready || bytes.empty()) return {};
  const std::unique_ptr<mpg123_handle, Close> h(mpg123_new(nullptr, nullptr));
  if (!h || mpg123_param(h.get(), MPG123_ADD_FLAGS, MPG123_QUIET, 0.0) != MPG123_OK ||
      mpg123_format_none(h.get()) != MPG123_OK)
    return {};
  const long *rates = nullptr;
  std::size_t rateCount = 0;
  mpg123_rates(&rates, &rateCount);
  for (std::size_t i = 0; i < rateCount; ++i)
    if (mpg123_format(h.get(), rates[i], MPG123_MONO | MPG123_STEREO, MPG123_ENC_FLOAT_32) !=
        MPG123_OK)
      return {};
  if (mpg123_open_feed(h.get()) != MPG123_OK) return {};

  std::vector<float> interleaved;
  std::array<float, 8192> block;
  long rate = 0;
  int channels = 0;
  // Small pieces keep the library's own copy of the input small.
  constexpr std::size_t kFeed = 65536;
  for (std::size_t at = 0; at < bytes.size();) {
    const std::size_t size = std::min(kFeed, bytes.size() - at);
    if (mpg123_feed(h.get(), bytes.data() + at, size) != MPG123_OK) return {};
    at += size;
    for (;;) {
      std::size_t done = 0;
      const int result = mpg123_read(h.get(), reinterpret_cast<unsigned char *>(block.data()),
                                     sizeof(block), &done);
      const std::size_t samples = done / sizeof(float);
      if (samples > maxSamples - interleaved.size()) return {};
      interleaved.insert(interleaved.end(), block.data(), block.data() + samples);
      if (result == MPG123_NEW_FORMAT) {
        long newRate = 0;
        int newChannels = 0, encoding = 0;
        if (mpg123_getformat(h.get(), &newRate, &newChannels, &encoding) != MPG123_OK ||
            encoding != MPG123_ENC_FLOAT_32 || newRate <= 0 || newChannels < 1 ||
            (channels != 0 && (newRate != rate || newChannels != channels)))
          return {};
        rate = newRate;
        channels = newChannels;
      } else if (result == MPG123_NEED_MORE || result == MPG123_DONE) {
        break;
      } else if (result != MPG123_OK) {
        return {};
      }
    }
  }
  if (channels == 0 || interleaved.empty()) return {};

  DecodedAudio out;
  const auto width = static_cast<std::size_t>(channels);
  const std::size_t frames = interleaved.size() / width;
  if (channels == 1) {
    out.samples = std::move(interleaved);
  } else {
    out.samples.resize(frames * width);
    for (std::size_t c = 0; c < width; ++c)
      for (std::size_t f = 0; f < frames; ++f)
        out.samples[c * frames + f] = interleaved[f * width + c];
  }
  out.channels = channels;
  out.sampleRate = static_cast<float>(rate);
  out.ok = true;
  return out;
}

} // namespace

AudioDecoder makeMpg123AudioDecoder(std::size_t maxSamples) {
  return [maxSamples](const std::vector<std::uint8_t> &bytes) { return decode(bytes, maxSamples); };
}

} // namespace x3d::runtime::io::mpg123
