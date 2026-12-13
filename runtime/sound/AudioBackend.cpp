#include "AudioBackend.hpp"

#include <cstddef>

namespace x3d::runtime {

AudioBackend::~AudioBackend() = default;

void AudioBackend::removeNode(NodeHandle node) { setParam(node, Param::Gain, 0.0f); }

void AudioBackend::setImpulseResponse(NodeHandle, const std::vector<float> &) {}

void AudioBackend::setWaveShaperCurve(NodeHandle, const std::vector<float> &) {}

void AudioBackend::setBufferClock(NodeHandle, double) {}

void AudioBackend::setAudioInput(NodeHandle, AudioInputCallback) {}

std::optional<AnalyserData> AudioBackend::analyserData(NodeHandle) const {
  return std::nullopt;
}

AudioMeasurements AudioBackend::measurements(NodeHandle) const { return {}; }

void AudioBackend::renderChannels(NodeHandle destination, int frames, float sampleRate,
                                  int channels, std::vector<float> &out) {
  channels = channels < 1 ? 1 : channels > kMaxAudioChannels ? kMaxAudioChannels : channels;
  if (channels == 1) return render(destination, frames, sampleRate, out);
  std::vector<float> lr;
  renderStereo(destination, frames, sampleRate, lr);
  const std::size_t count = lr.size() / 2;
  out.assign(count * static_cast<std::size_t>(channels), 0.0f);
  for (std::size_t i = 0; i < count; ++i) {
    out[i * channels] = lr[2 * i];
    out[i * channels + 1] = lr[2 * i + 1];
  }
}

void AudioBackend::renderChannelsBatch(std::span<const NodeHandle> destinations,
                                       int frames, float sampleRate, int channels,
                                       std::vector<std::vector<float>> &out) {
  out.resize(destinations.size());
  for (std::size_t i = 0; i < destinations.size(); ++i)
    renderChannels(destinations[i], frames, sampleRate, channels, out[i]);
}

} // namespace x3d::runtime
