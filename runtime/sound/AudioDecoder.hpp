// AudioDecoder.hpp — the audio decode seam (ADR-0050).
// An AudioClip's or MovieTexture's bytes (fetched through the AssetResolver seam) become planar PCM
// here, app-side, before crossing the AudioBackend seam once as a Buffer node.
// The application injects a decoder, such as the reference WAV reader in
// runtime/io/wav, as it does for texture and movie decoding.
#ifndef X3D_RUNTIME_AUDIO_DECODER_HPP
#define X3D_RUNTIME_AUDIO_DECODER_HPP

#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace x3d::runtime {

/// Samples (frames times channels) a compressed file may decode to by default:
/// 1 GiB of PCM, about 50 minutes of 44.1 kHz stereo.
inline constexpr std::size_t kMaxDecodedAudioSamples = std::size_t{1} << 28;

/// Decoded audio at `sampleRate` in consecutive channel planes of equal length.
/// Existing mono decoders can omit `channels`. `ok` is false on unsupported
/// or malformed input.
struct DecodedAudio {
  bool ok = false;
  std::vector<float> samples;
  float sampleRate = 0.0f;
  int channels = 1;

  double duration() const {
    if (!ok || !(sampleRate > 0.0f) || channels <= 0 || samples.size() % channels != 0)
      return -1.0;
    return static_cast<double>(samples.size() / channels) / sampleRate;
  }
};

using AudioDecoder = std::function<DecodedAudio(const std::vector<std::uint8_t> &bytes)>;

/// Tries each decoder in order and returns the first successful result.
inline AudioDecoder firstAudioDecoderOf(std::vector<AudioDecoder> decoders) {
  return [decoders = std::move(decoders)](const std::vector<std::uint8_t> &bytes) {
    for (const AudioDecoder &decode : decoders)
      if (DecodedAudio audio = decode(bytes); audio.ok) return audio;
    return DecodedAudio{};
  };
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_AUDIO_DECODER_HPP
