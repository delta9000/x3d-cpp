// AudioDecoder.hpp — the audio decode seam (ADR-0050).
// An AudioClip's or MovieTexture's bytes (fetched through the AssetResolver seam) become planar PCM
// here, app-side, before crossing the AudioBackend seam once as a Buffer node.
// IO-free: the SDK ships only the null default; a concrete decoder (e.g. the
// reference WAV reader in runtime/io/wav, or a full codec library) is injected
// from the application layer, like the texture and movie decoders.
#ifndef X3D_RUNTIME_AUDIO_DECODER_HPP
#define X3D_RUNTIME_AUDIO_DECODER_HPP

#include <cstdint>
#include <functional>
#include <vector>

namespace x3d::runtime {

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

/// The IO-free default: decodes nothing (every AudioClip stays silent).
inline AudioDecoder makeNullAudioDecoder() {
  return [](const std::vector<std::uint8_t> &) { return DecodedAudio{}; };
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_AUDIO_DECODER_HPP
