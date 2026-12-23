#include "BuiltinDspBackendDetail.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace x3d::runtime {

namespace dsp_detail {

void fft(std::vector<std::complex<double>> &values) {
  const std::size_t size = values.size();
  for (std::size_t i = 1, j = 0; i < size; ++i) {
    std::size_t bit = size / 2;
    for (; (j & bit) != 0; bit /= 2) j ^= bit;
    j ^= bit;
    if (i < j) std::swap(values[i], values[j]);
  }
  for (std::size_t length = 2; length <= size; length *= 2) {
    const auto step = std::polar(1.0, -kTwoPi / static_cast<double>(length));
    // Share each rotation across butterflies at the same offset. Work in
    // groups of 1024 bins (16 KiB), or one full butterfly span if larger.
    const auto group = std::clamp<std::size_t>(1024, length, size);
    for (std::size_t base = 0; base < size; base += group) {
      std::complex<double> rotation{1.0};
      for (std::size_t offset = 0; offset < length / 2; ++offset) {
        for (std::size_t j = base + offset; j < base + group; j += length) {
          auto &even = values[j];
          auto &odd = values[j + length / 2];
          const auto rotated = rotation * odd;
          odd = even - rotated;
          even += rotated;
        }
        rotation *= step;
      }
    }
  }
}

namespace {

std::uint8_t toByte(double value) {
  if (std::isnan(value)) return 0;
  return static_cast<std::uint8_t>(std::clamp(value, 0.0, 255.0));
}

} // namespace

void analyse(Node &node, Voice &voice) {
  const NodeParams &p = node.params;
  const auto size = std::bit_floor(static_cast<unsigned>(std::clamp(p.fftSize, 32, 32768)));
  auto &history = voice.analyser;
  if (history.pcm.empty()) history.pcm.resize(AnalyserHistory::capacity);
  if (history.magnitudes.size() != size / 2)
    history.magnitudes.assign(size / 2, 0.0);
  // Web Audio §1.8.4 mixes to mono as speakers, whatever the node's own
  // channel settings.
  AudioBlock mono;
  mono.clear(static_cast<int>(voice.block.samples.size() / voice.block.channels), 1);
  mixInto(mono, voice.block, ChannelInterpretation::Speakers);
  for (const float sample : mono.samples) {
    history.pcm[history.write] = sample * p.gain;
    history.write = (history.write + 1) % history.pcm.size();
  }

  if (!node.analyserData) node.analyserData.emplace();
  auto &data = *node.analyserData;
  data.floatTimeDomainData.resize(size);
  data.byteTimeDomainData.resize(size);
  std::vector<std::complex<double>> bins(size);
  const auto oldest = history.write + history.pcm.size() - size;
  for (std::size_t i = 0; i < size; ++i) {
    const double sample = history.pcm[(oldest + i) % history.pcm.size()];
    data.floatTimeDomainData[i] = static_cast<float>(sample);
    data.byteTimeDomainData[i] = toByte(128.0 * (1.0 + sample));
    const double angle = kTwoPi * static_cast<double>(i) / size;
    const double blackman = 0.42 - 0.50 * std::cos(angle) + 0.08 * std::cos(2.0 * angle);
    bins[i] = sample * blackman;
  }
  fft(bins);

  const double smoothing = std::isfinite(p.smoothingTimeConstant)
      ? std::clamp(p.smoothingTimeConstant, 0.0f, 1.0f) : 0.8;
  const bool validRange = std::isfinite(p.minDecibels) && std::isfinite(p.maxDecibels) &&
                          p.minDecibels < p.maxDecibels;
  const double minDb = validRange ? p.minDecibels : -100.0;
  const double maxDb = validRange ? p.maxDecibels : -30.0;
  node.measurements.frequencyBinCount = static_cast<int>(size / 2);
  data.floatFrequencyData.resize(size / 2);
  data.byteFrequencyData.resize(size / 2);
  for (std::size_t k = 0; k < size / 2; ++k) {
    double &magnitude = history.magnitudes[k];
    magnitude = smoothing * magnitude + (1.0 - smoothing) * std::abs(bins[k]) / size;
    if (!std::isfinite(magnitude)) magnitude = 0.0;
    const double db = 20.0 * std::log10(magnitude);
    data.floatFrequencyData[k] = static_cast<float>(db);
    data.byteFrequencyData[k] = toByte(255.0 * (db - minDb) / (maxDb - minDb));
  }
}

} // namespace dsp_detail

std::optional<AnalyserData> BuiltinDspBackend::analyserData(NodeHandle node) const {
  const auto it = impl_->nodes.find(node);
  return it == impl_->nodes.end() ? std::nullopt : it->second.analyserData;
}

AudioMeasurements BuiltinDspBackend::measurements(NodeHandle node) const {
  const auto it = impl_->nodes.find(node);
  return it == impl_->nodes.end() ? AudioMeasurements{} : it->second.measurements;
}

} // namespace x3d::runtime
