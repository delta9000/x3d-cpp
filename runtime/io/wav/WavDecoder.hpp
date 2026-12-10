// WavDecoder.hpp — reference AudioDecoder for RIFF/WAVE (ADR-0050).
// Reads PCM 8/16/24/32-bit integer and 32-bit IEEE float, any channel count,
// and converts interleaved samples to channel planes. It lives under runtime/io and
// is injected by the application (SoundSystem::setAudioDecoder).
#ifndef X3D_RUNTIME_IO_WAV_DECODER_HPP
#define X3D_RUNTIME_IO_WAV_DECODER_HPP

#include "AudioDecoder.hpp"

#include <cstdint>
#include <cstring>
#include <optional>
#include <vector>

namespace x3d::runtime::io::wav {

namespace detail {
inline std::uint32_t le32(const std::uint8_t *p) {
  return std::uint32_t(p[0]) | std::uint32_t(p[1]) << 8 | std::uint32_t(p[2]) << 16 |
         std::uint32_t(p[3]) << 24;
}
inline std::uint16_t le16(const std::uint8_t *p) {
  return static_cast<std::uint16_t>(p[0] | p[1] << 8);
}
struct WaveChunks {
  std::uint16_t format = 0;
  std::uint16_t channels = 0;
  std::uint16_t bits = 0;
  std::uint16_t blockAlign = 0;
  std::uint32_t rate = 0;
  const std::uint8_t *data = nullptr;
  std::size_t dataSize = 0;

  bool linearPcm() const {
    return (format == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) ||
           (format == 3 && bits == 32);
  }
};

inline WaveChunks waveChunks(const std::vector<std::uint8_t> &bytes, bool strict) {
  WaveChunks wave;
  if (bytes.size() < 12 || std::memcmp(bytes.data(), "RIFF", 4) != 0 ||
      std::memcmp(bytes.data() + 8, "WAVE", 4) != 0)
    return wave;
  std::size_t end = bytes.size();
  if (strict) {
    const auto riffSize = le32(bytes.data() + 4);
    if (riffSize < 4 || riffSize > end - 8) return {};
    end = std::size_t(riffSize) + 8;
  }
  std::size_t pos = 12;
  while (end - pos >= 8) {
    const auto size = le32(bytes.data() + pos + 4);
    const std::size_t body = pos + 8;
    if (size > end - body) {
      if (strict) return {};
      break;
    }
    const auto *chunk = bytes.data() + body;
    if (std::memcmp(bytes.data() + pos, "fmt ", 4) == 0 && size >= 16) {
      wave.format = le16(chunk);
      wave.channels = le16(chunk + 2);
      wave.rate = le32(chunk + 4);
      wave.blockAlign = le16(chunk + 12);
      wave.bits = le16(chunk + 14);
      if (wave.format == 0xFFFE && size >= 26) {
        if (strict) {
          // KSDATAFORMAT_SUBTYPE_PCM and IEEE_FLOAT share this GUID suffix.
          constexpr std::uint8_t suffix[]{0, 0, 0, 0, 0x10, 0, 0x80, 0,
                                          0, 0xAA, 0, 0x38, 0x9B, 0x71};
          if (size < 40 || le16(chunk + 16) < 22 || le16(chunk + 16) > size - 18 ||
              std::memcmp(chunk + 26, suffix, sizeof(suffix)) != 0)
            return {};
        }
        wave.format = le16(chunk + 24);
      }
    } else if (std::memcmp(bytes.data() + pos, "data", 4) == 0) {
      wave.data = chunk;
      wave.dataSize = size;
    }
    pos = body + size;
    // A chunk can only be followed by a new chunk at an even offset.
    if ((size & 1u) && pos < end) ++pos;
  }
  if (strict && pos != end) return {};
  return wave;
}
} // namespace detail

struct WavDuration {
  std::size_t frames;
  std::uint32_t sampleRate;
};

/// Inspect a complete linear PCM WAV without allocating a decoded sample buffer.
inline std::optional<WavDuration> inspectPcmWav(const std::vector<std::uint8_t> &bytes) {
  const auto wave = detail::waveChunks(bytes, true);
  const auto frameBytes = std::size_t(wave.bits / 8u) * wave.channels;
  if (!wave.linearPcm() || !wave.data || !wave.rate || !frameBytes ||
      wave.blockAlign != frameBytes || wave.dataSize % frameBytes != 0)
    return std::nullopt;
  return WavDuration{wave.dataSize / frameBytes, wave.rate};
}

inline DecodedAudio decodeWav(const std::vector<std::uint8_t> &b) {
  using detail::le16;
  using detail::le32;
  DecodedAudio out;
  const auto wave = detail::waveChunks(b, false);
  const auto [format, channels, bits, blockAlign, rate, data, dataSize] = wave;
  const bool flt = format == 3;
  if (!data || channels == 0 || rate == 0 || !wave.linearPcm()) return out;
  const std::size_t bytesPer = bits / 8u;
  const std::size_t frames = dataSize / (bytesPer * channels);
  out.samples.resize(frames * channels);
  for (std::size_t c = 0; c < channels; ++c) {
    for (std::size_t f = 0; f < frames; ++f) {
      const std::uint8_t *s = data + (f * channels + c) * bytesPer;
      double v = 0.0;
      if (flt) {
        float x;
        std::memcpy(&x, s, 4);
        v = x;
      } else if (bits == 8) {
        v = (double(s[0]) - 128.0) / 128.0; // 8-bit WAV is unsigned
      } else if (bits == 16) {
        v = double(static_cast<std::int16_t>(le16(s))) / 32768.0;
      } else if (bits == 24) {
        std::int32_t x = std::int32_t(s[0]) | std::int32_t(s[1]) << 8 | std::int32_t(s[2]) << 16;
        if (x & 0x800000) x -= 0x1000000;
        v = double(x) / 8388608.0;
      } else {
        v = double(static_cast<std::int32_t>(le32(s))) / 2147483648.0;
      }
      out.samples[c * frames + f] = static_cast<float>(v);
    }
  }
  out.channels = channels;
  out.sampleRate = static_cast<float>(rate);
  out.ok = true;
  return out;
}

/// The reference decoder as an AudioDecoder for SoundSystem::setAudioDecoder.
inline AudioDecoder makeWavDecoder() { return [](const std::vector<std::uint8_t> &b) { return decodeWav(b); }; }

} // namespace x3d::runtime::io::wav

#endif // X3D_RUNTIME_IO_WAV_DECODER_HPP
