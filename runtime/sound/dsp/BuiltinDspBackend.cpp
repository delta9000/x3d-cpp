// BuiltinDspBackend.cpp — the only translation unit with DSP in the sound seam.
// All audio math (oscillator phase accumulators, RBJ "Audio EQ Cookbook" biquad
// coefficients + per-sample difference equation + filter state, gain multiply,
// destination summing, the topological render pull) lives here. The seam
// (AudioBackend.hpp) and the System (SoundSystem.hpp) stay DSP-free.
//
// Rendering model: each node is pulled for `frames` samples per
// render() call. render() walks the destination's inputs depth-first; each node
// computes its block from its inputs' blocks (sources generate; biquads filter;
// gains scale; the destination sums). Per-call block processing keeps a node's
// own state (oscillator phase, biquad history) so successive render() calls on a
// persistent backend continue the waveform seamlessly — and a fresh backend with
// the same graph + params renders byte-identically (determinism).

#include "BuiltinDspBackend.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::runtime {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

// Effective frequency after applying detune in cents: f * 2^(detune/1200).
inline double detuned(double freqHz, double detuneCents) {
  return freqHz * std::pow(2.0, detuneCents / 1200.0);
}

struct AudioBlock {
  int channels = 1;
  std::vector<float> samples;

  void clear(int frames, int width) {
    channels = width;
    samples.assign(static_cast<std::size_t>(frames) * channels, 0.0f);
  }
};

void mixInto(AudioBlock &out, const AudioBlock &in,
             ChannelInterpretation interpretation) {
  if (out.channels == in.channels) {
    for (std::size_t i = 0; i < out.samples.size(); ++i)
      out.samples[i] += in.samples[i];
    return;
  }
  const bool speakers = interpretation == ChannelInterpretation::Speakers;
  if (out.channels == 2) {
    for (std::size_t i = 0; i < in.samples.size(); ++i) {
      out.samples[2 * i] += in.samples[i];
      if (speakers) out.samples[2 * i + 1] += in.samples[i];
    }
  } else {
    for (std::size_t i = 0; i < out.samples.size(); ++i)
      out.samples[i] += speakers ? 0.5f * in.samples[2 * i] + 0.5f * in.samples[2 * i + 1]
                                : in.samples[2 * i];
  }
}

struct BiquadHistory {
  double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
};

struct SampleHistory {
  AudioBlock ring;
  std::size_t write = 0;

  void resize(std::size_t frames, int channels) {
    if (ring.channels == channels && ring.samples.size() == frames * channels)
      return;
    ring.channels = channels;
    ring.samples.assign(frames * channels, 0.0f);
    write = 0;
  }
};

struct AnalyserHistory {
  // A larger FFT can look back over samples received with a smaller FFT.
  static constexpr std::size_t capacity = 32768;
  std::vector<float> pcm;
  std::vector<double> magnitudes;
  std::size_t write = 0;
};

// Uniformly partitioned convolution (overlap-save) for one channel. The first
// partition runs in direct form so the output has no added latency; partitions
// 1..P-1 run in the frequency domain, one block behind, from a delay line of
// input spectra.
struct ConvolverChannel {
  std::vector<float> head;                            // last B inputs, ring
  std::vector<double> input;                          // previous + current block
  std::vector<std::vector<std::complex<double>>> fdl; // input spectra, ring
  std::vector<double> tail;                           // tail output for this block
  std::size_t fdlWrite = 0;
};

struct ConvolverState {
  std::size_t partition = 0;
  std::size_t fill = 0; // samples of the current block received
  std::size_t headWrite = 0;
  std::vector<ConvolverChannel> channels;
};

// A panner pulls its sources at its own pitch. State is per pull path so
// another panner or a dry connection to the same source can play independently.
struct Voice {
  AudioBlock block;
  std::uint64_t renderedAt = 0;
  std::uint64_t pannerPath = 0;
  double phase = 0.0;
  double cursor = 0.0;
  BiquadHistory biquad[2];
  SampleHistory history; // Delay
  ConvolverState convolver;
  double gainDb = 0.0;
  AnalyserHistory analyser;
};

struct Node {
  NodeKind kind = NodeKind::Oscillator;
  NodeParams params;
  std::vector<NodeHandle> inputs;
  std::unordered_map<std::uint64_t, Voice> voices;
  double customGain = 0.0;
  double impulseScale = 1.0;
  std::size_t partition = 0; // convolution block size B
  std::vector<std::vector<std::complex<double>>> irSpectra; // tail partitions
  int playState = 0;
  int timeState = 1;
  double rate = 1.0;
  bool pulling = false;
  // Stream: the live input is pulled once per render call and shared by
  // every voice that reaches the source in that call.
  std::vector<float> live;
  int liveChannels = 1;
  std::uint64_t liveAt = 0;
  AudioMeasurements measurements;
  std::optional<AnalyserData> analyserData;
};

// Band-unlimited waveforms can alias above the Nyquist frequency.
inline double oscSample(Waveform w, double phase) {
  // phase in [0, 2pi).
  switch (w) {
  case Waveform::Sine:
    return std::sin(phase);
  case Waveform::Square:
    return phase < kPi ? 1.0 : -1.0;
  case Waveform::Sawtooth:
    return 2.0 * (phase / kTwoPi) - 1.0;  // -1..+1 ramp
  case Waveform::Triangle: {
    double t = phase / kTwoPi;  // 0..1
    return 4.0 * std::fabs(t - 0.5) - 1.0;  // \/ shape, -1..+1 (+1 at phase 0)
  }
  case Waveform::Custom:
    return 0.0;  // never routed here: the caller sums customSample() instead
  }
  return 0.0;
}

// §16.4.18 PeriodicWave (Web Audio semantics): harmonic k contributes
// real[k]*cos(k*phase) + imag[k]*sin(k*phase) for k = 1..N-1 (index 0 is the
// DC term, ignored), normalized so the wave's peak absolute value is 1 —
// Web Audio's default; X3D 4.0's PeriodicWave exposes no disableNormalization
// toggle. Extra elements of the longer array are ignored. The normalization
// gain is computed once at createNode by scanning one period.
constexpr int kPeakScanPoints = 4096;

double periodicWaveGain(const NodeParams &np) {
  const std::size_t nTerms =
      std::min(np.optionsReal.size(), np.optionsImag.size());
  if (nTerms <= 1) return 0.0;  // no harmonics (DC only) -> silence
  double peak = 0.0;
  for (int i = 0; i < kPeakScanPoints; ++i) {
    const double t = kTwoPi * double(i) / double(kPeakScanPoints);
    double x = 0.0;
    for (std::size_t k = 1; k < nTerms; ++k) {
      const double kw = double(k) * t;
      x += double(np.optionsReal[k]) * std::cos(kw) +
           double(np.optionsImag[k]) * std::sin(kw);
    }
    peak = std::max(peak, std::fabs(x));
  }
  return peak > 1e-12 ? 1.0 / peak : 0.0;  // an all-zero wave is silent
}

inline double customSample(const NodeParams &np, double gain, double phase) {
  double x = 0.0;
  const std::size_t nTerms =
      std::min(np.optionsReal.size(), np.optionsImag.size());
  for (std::size_t k = 1; k < nTerms; ++k) {
    const double kw = double(k) * phase;
    x += double(np.optionsReal[k]) * std::cos(kw) +
         double(np.optionsImag[k]) * std::sin(kw);
  }
  return x * gain;
}

// RBJ "Audio EQ Cookbook" biquad coefficients (normalized by a0). Implemented
// for LOWPASS + HIGHPASS; BANDPASS + NOTCH + ALLPASS
// included; the shelf/peaking types (which need a dB gain param the seam does
// not yet carry) fall back to a pass-through (b0=1) — a named extension point.
struct BiquadCoeffs {
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

BiquadCoeffs computeBiquad(FilterType type, double freqHz, double q,
                           double detuneCents, double sampleRate) {
  BiquadCoeffs c;
  if (!(sampleRate > 0.0)) return c;
  // Non-finite parameters pass the signal through rather than poison the state.
  if (!std::isfinite(freqHz) || !std::isfinite(detuneCents) || !std::isfinite(q)) return c;
  double f0 = detuned(freqHz, detuneCents);
  // Clamp the cutoff into a sane open interval below Nyquist.
  double nyq = sampleRate * 0.5;
  if (!(f0 >= 1.0)) f0 = 1.0; // also 0 Hz times an infinite detune factor (NaN)
  if (f0 > nyq * 0.999) f0 = nyq * 0.999;
  if (q < 1e-4) q = 1e-4;

  double w0 = kTwoPi * f0 / sampleRate;
  double cosw0 = std::cos(w0);
  double sinw0 = std::sin(w0);
  double alpha = sinw0 / (2.0 * q);

  double a0 = 1.0 + alpha;
  double b0 = 0, b1 = 0, b2 = 0, a1 = 0, a2 = 0;

  switch (type) {
  case FilterType::Lowpass:
    b0 = (1.0 - cosw0) / 2.0;
    b1 = 1.0 - cosw0;
    b2 = (1.0 - cosw0) / 2.0;
    a1 = -2.0 * cosw0;
    a2 = 1.0 - alpha;
    break;
  case FilterType::Highpass:
    b0 = (1.0 + cosw0) / 2.0;
    b1 = -(1.0 + cosw0);
    b2 = (1.0 + cosw0) / 2.0;
    a1 = -2.0 * cosw0;
    a2 = 1.0 - alpha;
    break;
  case FilterType::Bandpass:  // constant 0 dB peak gain
    b0 = alpha;
    b1 = 0.0;
    b2 = -alpha;
    a1 = -2.0 * cosw0;
    a2 = 1.0 - alpha;
    break;
  case FilterType::Notch:
    b0 = 1.0;
    b1 = -2.0 * cosw0;
    b2 = 1.0;
    a1 = -2.0 * cosw0;
    a2 = 1.0 - alpha;
    break;
  case FilterType::Allpass:
    b0 = 1.0 - alpha;
    b1 = -2.0 * cosw0;
    b2 = 1.0 + alpha;
    a1 = -2.0 * cosw0;
    a2 = 1.0 - alpha;
    break;
  case FilterType::Lowshelf:
  case FilterType::Highshelf:
  case FilterType::Peaking:
    // Need a dB gain parameter the seam does not yet carry -> pass-through.
    return BiquadCoeffs{1, 0, 0, 0, 0};
  }

  c.b0 = b0 / a0;
  c.b1 = b1 / a0;
  c.b2 = b2 / a0;
  c.a1 = a1 / a0;
  c.a2 = a2 / a0;
  return c;
}

} // namespace

namespace {
// §16.4.17 Sound attenuation: two ellipsoids with one focus at the source,
// oriented along `direction`. Along the line from the source to the listener at
// angle theta from the direction, an ellipsoid of front/back extents F/B reaches
// 2FB / ((F+B) - (F-B)cos theta). Full level inside the inner ellipsoid, a
// linear-in-dB fall to -20 dB at the outer, silence beyond; times intensity.
double ellipsoidGain(const NodeParams &np) {
  const double vx = double(np.listenerPosition[0]) - np.sourcePosition[0];
  const double vy = double(np.listenerPosition[1]) - np.sourcePosition[1];
  const double vz = double(np.listenerPosition[2]) - np.sourcePosition[2];
  const double d = std::sqrt(vx * vx + vy * vy + vz * vz);
  const double dl = std::sqrt(double(np.direction[0]) * np.direction[0] +
                              double(np.direction[1]) * np.direction[1] +
                              double(np.direction[2]) * np.direction[2]);
  double cosT = 1.0;
  if (d > 1e-12 && dl > 1e-12)
    cosT = (vx * np.direction[0] + vy * np.direction[1] + vz * np.direction[2]) / (d * dl);
  auto reach = [cosT](double front, double back) {
    const double denom = (front + back) - (front - back) * cosT;
    return denom > 1e-12 ? 2.0 * front * back / denom : 0.0;
  };
  const double rMin = reach(np.minFront, np.minBack);
  const double rMax = reach(np.maxFront, np.maxBack);
  double g;
  if (d <= rMin) g = 1.0;
  else if (d >= rMax || rMax <= rMin) g = 0.0;
  else g = std::pow(10.0, (-20.0 * (d - rMin) / (rMax - rMin)) / 20.0);
  return g * np.intensity;
}

double dopplerRatio(const NodeParams &p, double x, double y, double z, double distance) {
  if (!p.dopplerEnabled || !(distance > 1e-12)) return 1.0;
  constexpr double speedOfSound = 343.0;
  constexpr double radialLimit = 0.95 * speedOfSound;
  const auto radial = [&](const float (&velocity)[3]) {
    const double speed = (x * velocity[0] + y * velocity[1] + z * velocity[2]) / distance;
    return std::isfinite(speed) ? std::clamp(speed, -radialLimit, radialLimit) : 0.0;
  };
  return (speedOfSound + radial(p.listenerVelocity)) /
         (speedOfSound + radial(p.sourceVelocity));
}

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
    for (std::size_t i = 0; i < size; i += length) {
      std::complex<double> rotation{1.0};
      for (std::size_t j = i; j < i + length / 2; ++j) {
        const auto even = values[j];
        const auto odd = rotation * values[j + length / 2];
        values[j] = even + odd;
        values[j + length / 2] = even - odd;
        rotation *= step;
      }
    }
  }
}

void inverseFft(std::vector<std::complex<double>> &values) {
  for (auto &v : values) v = std::conj(v);
  fft(values);
  const double scale = 1.0 / static_cast<double>(values.size());
  for (auto &v : values) v = std::conj(v) * scale;
}

std::uint8_t toByte(double value) {
  if (std::isnan(value)) return 0;
  return static_cast<std::uint8_t>(std::clamp(value, 0.0, 255.0));
}

void analyse(Node &node, Voice &voice) {
  const NodeParams &p = node.params;
  const auto size = std::bit_floor(static_cast<unsigned>(std::clamp(p.fftSize, 32, 32768)));
  auto &history = voice.analyser;
  if (history.pcm.empty()) history.pcm.resize(AnalyserHistory::capacity);
  if (history.magnitudes.size() != size / 2)
    history.magnitudes.assign(size / 2, 0.0);
  const auto &block = voice.block;
  for (std::size_t i = 0; i < block.samples.size(); i += block.channels) {
    float mono = block.samples[i];
    if (block.channels == 2) mono = 0.5f * mono + 0.5f * block.samples[i + 1];
    history.pcm[history.write] = mono;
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

// Web Audio's equal-power scaling for a mono IR. The IR's rate is the
// render rate because the X3D buffer field carries samples without a rate.
// Also splits the IR into partitions of B taps and transforms partitions
// 1..P-1 once, so rendering costs O(B + L/B) per sample instead of O(L).
void prepareImpulse(Node &node) {
  auto &ir = node.params.impulseResponse;
  node.irSpectra.clear();
  node.partition = 0;
  if (ir.empty()) return;
  double energy = 0.0;
  for (float &tap : ir) {
    if (!std::isfinite(tap)) tap = 0.0f;
    energy += double(tap) * tap;
  }
  const double rms = std::sqrt(energy / static_cast<double>(ir.size()));
  node.impulseScale = (0.00125 * 44100.0) / std::max(rms, 0.000125);

  // B ~ sqrt(8L) balances the direct head (B MACs per sample) against the
  // spectral tail (about 8L/B real operations per sample).
  const auto ideal = static_cast<std::size_t>(std::sqrt(8.0 * static_cast<double>(ir.size())));
  const std::size_t b = std::clamp<std::size_t>(std::bit_ceil(std::max<std::size_t>(ideal, 1)),
                                                64, 4096);
  node.partition = b;
  for (std::size_t start = b; start < ir.size(); start += b) {
    std::vector<std::complex<double>> spectrum(2 * b);
    const std::size_t end = std::min(ir.size(), start + b);
    for (std::size_t i = start; i < end; ++i) spectrum[i - start] = ir[i];
    fft(spectrum);
    node.irSpectra.push_back(std::move(spectrum));
  }
}

void convolve(Voice &voice, const Node &node, double sampleRate) {
  const auto &p = node.params;
  const auto &ir = p.impulseResponse;
  const std::size_t b = node.partition;
  auto &block = voice.block;
  auto &state = voice.convolver;
  const std::size_t channels = block.channels;
  const std::size_t partitions = node.irSpectra.size();
  if (state.partition != b || state.channels.size() != channels) {
    state = {};
    state.partition = b;
    state.channels.resize(channels);
    for (auto &c : state.channels) {
      c.head.assign(b, 0.0f);
      c.input.assign(2 * b, 0.0);
      c.fdl.assign(partitions, std::vector<std::complex<double>>(2 * b));
      c.tail.assign(b, 0.0);
    }
  }
  const std::size_t headTaps = std::min(b, ir.size());
  const double gain = p.normalize ? p.gain * node.impulseScale / sampleRate : p.gain;
  std::vector<std::complex<double>> work(partitions ? 2 * b : 0);
  for (std::size_t frame = 0; frame < block.samples.size(); frame += channels) {
    for (std::size_t channel = 0; channel < channels; ++channel) {
      auto &c = state.channels[channel];
      const float x = block.samples[frame + channel];
      c.head[state.headWrite] = x;
      c.input[b + state.fill] = x;
      double sum = c.tail[state.fill];
      std::size_t pos = state.headWrite;
      for (std::size_t tap = 0; tap < headTaps; ++tap) {
        sum += double(ir[tap]) * c.head[pos];
        pos = pos == 0 ? b - 1 : pos - 1;
      }
      block.samples[frame + channel] = static_cast<float>(sum * gain);
    }
    state.headWrite = (state.headWrite + 1) % b;
    if (++state.fill < b) continue;
    state.fill = 0;
    // A block completed: add its spectrum to the delay line, then form the
    // next block's tail from partitions k = 1..P-1 and the k-1 older spectra.
    for (auto &c : state.channels) {
      if (partitions) {
        auto &slot = c.fdl[c.fdlWrite];
        for (std::size_t i = 0; i < 2 * b; ++i) slot[i] = c.input[i];
        fft(slot);
        std::fill(work.begin(), work.end(), std::complex<double>{});
        for (std::size_t k = 0; k < partitions; ++k) {
          const auto &x = c.fdl[(c.fdlWrite + partitions - k) % partitions];
          const auto &h = node.irSpectra[k];
          for (std::size_t i = 0; i < 2 * b; ++i) work[i] += x[i] * h[i];
        }
        inverseFft(work);
        for (std::size_t i = 0; i < b; ++i) c.tail[i] = work[b + i].real();
        c.fdlWrite = (c.fdlWrite + 1) % partitions;
      }
      std::copy(c.input.begin() + b, c.input.end(), c.input.begin());
    }
  }
}
} // namespace

struct BuiltinDspBackend::Impl {
  std::unordered_map<NodeHandle, Node> nodes;
  NodeHandle lastHandle = kInvalidNodeHandle;
  std::uint64_t renderPass = 0;
  std::uint64_t lastPannerPath = 0;

  struct Pull {
    int frames;
    double sampleRate;
    std::uint64_t path = 0;
    double pitch = 1.0;
  };

  // Resolve the input width before mixing, so each edge is converted once.
  static int mixWidth(const NodeParams &p, int widest) {
    const int count = std::clamp(p.channelCount, 1, 2);
    switch (p.channelCountMode) {
    case ChannelCountMode::Max: return widest;
    case ChannelCountMode::ClampedMax: return std::min(widest, count);
    case ChannelCountMode::Explicit: return count;
    }
    return widest;
  }

  AudioBlock sumInputs(Node &n, const Pull &pull, int width = 0) {
    int widest = 0;
    std::vector<const AudioBlock *> inputs;
    inputs.reserve(n.inputs.size());
    for (NodeHandle src : n.inputs) {
      if (const auto *input = renderNode(src, pull)) {
        widest = std::max(widest, input->channels);
        inputs.push_back(input);
      }
    }
    AudioBlock out;
    n.measurements.channelCount = widest;
    out.clear(pull.frames, width == 0 ? mixWidth(n.params, std::max(1, widest)) : width);
    for (const auto *input : inputs) mixInto(out, *input, n.params.channelInterpretation);
    return out;
  }

  void mergeChannels(Node &n, AudioBlock &out, const Pull &pull, float gain) {
    const int ports = static_cast<int>(std::min<std::size_t>(n.inputs.size(), 2));
    const int width = mixWidth(n.params, std::max(1, ports));
    out.clear(pull.frames, std::max(width, ports));
    n.measurements.channelCount = ports;
    AudioBlock mono;
    for (int port = 0; port < ports; ++port) {
      if (const auto *in = renderNode(n.inputs[port], pull)) {
        mono.clear(pull.frames, 1);
        mixInto(mono, *in, n.params.channelInterpretation);
        for (std::size_t frame = 0; frame < mono.samples.size(); ++frame)
          out.samples[frame * out.channels + port] = mono.samples[frame] * gain;
      }
    }
    if (width < out.channels) {
      mono.clear(pull.frames, width);
      mixInto(mono, out, n.params.channelInterpretation);
      out = std::move(mono);
    }
  }

  void renderPanner(Node &n, Voice &voice, Pull pull) {
    const NodeParams &np = n.params;
    const double dx = double(np.sourcePosition[0]) - np.listenerPosition[0];
    const double dy = double(np.sourcePosition[1]) - np.listenerPosition[1];
    const double dz = double(np.sourcePosition[2]) - np.listenerPosition[2];
    const double d = std::sqrt(dx * dx + dy * dy + dz * dz);

    if (np.distanceModel != DistanceModel::Ellipsoid) {
      // Keep the same pull path when Doppler toggles so phase is continuous.
      if (voice.pannerPath == 0) voice.pannerPath = ++lastPannerPath;
      pull.path = voice.pannerPath;
      pull.pitch *= dopplerRatio(np, dx, dy, dz, d);
    }
    const AudioBlock in = sumInputs(n, pull, 1);

    // Defensive: referenceDistance <= 0 would produce NaN in the inverse
    // and exponential formulae (division by zero / 0^-rolloff).  Clamp to
    // a small positive floor so the math stays well-defined.
    double ref    = static_cast<double>(np.referenceDistance);
    if (ref <= 0.0) ref = 1e-6;
    double maxD   = static_cast<double>(np.maxDistance);
    double rollof = static_cast<double>(np.rolloffFactor);

    // 2. Distance gain
    double distGain = 1.0;
    switch (np.distanceModel) {
    case DistanceModel::Ellipsoid:
      distGain = ellipsoidGain(np); // §16.4.17 Sound node
      break;
    case DistanceModel::Linear: {
      // gain = 1 - rolloff * (clamp(d, ref, max) - ref) / (max - ref)
      // clamped to [0, 1].
      double dClamped = d < ref ? ref : (d > maxD ? maxD : d);
      double denom = maxD - ref;
      if (denom > 1e-12)
        distGain = 1.0 - rollof * (dClamped - ref) / denom;
      else
        distGain = 1.0;
      if (distGain < 0.0) distGain = 0.0;
      break;
    }
    case DistanceModel::Inverse: {
      // gain = ref / (ref + rolloff * (max(d, ref) - ref))
      double dEffective = d < ref ? ref : d;
      double denom = ref + rollof * (dEffective - ref);
      distGain = (denom > 1e-12) ? ref / denom : 1.0;
      break;
    }
    case DistanceModel::Exponential: {
      // gain = (max(d, ref) / ref) ^ (-rolloff)
      double dEffective = d < ref ? ref : d;
      distGain = std::pow(dEffective / ref, -rollof);
      break;
    }
    }

    if (np.distanceModel != DistanceModel::Ellipsoid) {
      // X3D cone angles are full angles in radians, centred on the source axis.
      const auto &axis = np.direction;
      const double length = std::hypot(double(axis[0]), double(axis[1]), double(axis[2]));
      if (length > 0 && d > 0) {
        const double cosine = -(axis[0] * dx + axis[1] * dy + axis[2] * dz) / (length * d);
        const double angle = 2.0 * std::acos(std::clamp(cosine, -1.0, 1.0));
        const double inner = np.coneInnerAngle;
        const double outer = std::max(inner, double(np.coneOuterAngle));
        if (angle > inner)
          distGain *= angle >= outer ? np.coneOuterGain
              : std::lerp(1.0, double(np.coneOuterGain), (angle - inner) / (outer - inner));
      }
      distGain *= double(np.intensity) * np.gain;
    }

    // 3. Azimuth in listener frame
    // right = normalize(cross(listenerForward, listenerUp))
    double fX = static_cast<double>(np.listenerForward[0]);
    double fY = static_cast<double>(np.listenerForward[1]);
    double fZ = static_cast<double>(np.listenerForward[2]);
    double uX = static_cast<double>(np.listenerUp[0]);
    double uY = static_cast<double>(np.listenerUp[1]);
    double uZ = static_cast<double>(np.listenerUp[2]);

    // cross(forward, up) = right ear direction
    double rX = fY * uZ - fZ * uY;
    double rY = fZ * uX - fX * uZ;
    double rZ = fX * uY - fY * uX;
    double rLen = std::sqrt(rX * rX + rY * rY + rZ * rZ);

    double azNorm = 0.0;  // default: centered (degenerate, d=0, or not spatialized)
    if (np.spatialize && rLen > 1e-12 && d > 1e-12) {
      // Normalize right vector and source direction
      rX /= rLen; rY /= rLen; rZ /= rLen;
      double srcX = dx / d, srcY = dy / d, srcZ = dz / d;
      // Azimuth normal = dot(srcDir, right), clamped to [-1, 1]
      azNorm = rX * srcX + rY * srcY + rZ * srcZ;
      if (azNorm < -1.0) azNorm = -1.0;
      if (azNorm >  1.0) azNorm =  1.0;
    }

    // 4. Equal-power pan
    // theta in [0, pi/2]: 0 = full left, pi/4 = center, pi/2 = full right
    double theta = (azNorm * 0.5 + 0.5) * (kPi / 2.0);
    double gL = std::cos(theta);
    double gR = std::sin(theta);

    voice.block.clear(pull.frames, 2);
    for (std::size_t i = 0; i < in.samples.size(); ++i) {
      const double sample = in.samples[i] * distGain;
      voice.block.samples[2 * i] = static_cast<float>(sample * gL);
      voice.block.samples[2 * i + 1] = static_cast<float>(sample * gR);
    }
  }

  static constexpr double kMaxDelaySeconds = 180.0;

  static void renderDelay(Voice &voice, const NodeParams &p, double sampleRate) {
    // Delay duration is linearly interpolated between sample positions. Like
    // Web Audio's DelayNode, maxDelayTime is capped below three minutes, which
    // bounds the history a scene can make the backend allocate.
    const double maxDelay = std::clamp(double(p.maxDelayTime), 0.0, kMaxDelaySeconds) * sampleRate;
    if (!(maxDelay < static_cast<double>(voice.history.ring.samples.max_size() /
                                         voice.block.channels)) || !std::isfinite(p.delayTime))
      return;
    const auto cap = static_cast<std::size_t>(std::ceil(maxDelay)) + 1;
    const double delay = std::clamp(double(p.delayTime) * sampleRate, 0.0, maxDelay);
    auto &block = voice.block;
    auto &history = voice.history;
    const std::size_t channels = block.channels;
    history.resize(cap, block.channels);
    const auto whole = static_cast<std::size_t>(delay);
    const double frac = delay - static_cast<double>(whole);
    for (std::size_t i = 0; i < block.samples.size(); i += channels) {
      const auto recent = (history.write + cap - whole) % cap;
      const auto older = recent == 0 ? cap - 1 : recent - 1;
      for (std::size_t c = 0; c < channels; ++c) {
        history.ring.samples[history.write * channels + c] = block.samples[i + c];
        const double a = history.ring.samples[recent * channels + c];
        const double b = history.ring.samples[older * channels + c];
        block.samples[i + c] = static_cast<float>(a + (b - a) * frac);
      }
      history.write = (history.write + 1) % cap;
    }
  }

  static void renderCompressor(Voice &voice, const NodeParams &p, double sampleRate) {
    const double knee = std::max(0.0, double(p.knee));
    const double slope = 1.0 / std::max(1.0, double(p.ratio)) - 1.0;
    const double attack = std::exp(-1.0 / (std::max(0.0, double(p.attack)) * sampleRate));
    const double release = std::exp(-1.0 / (std::max(0.0, double(p.release)) * sampleRate));
    auto &out = voice.block;
    const std::size_t channels = out.channels;
    for (std::size_t i = 0; i < out.samples.size(); i += channels) {
      double level = std::abs(double(out.samples[i]));
      if (channels == 2) level = std::max(level, std::abs(double(out.samples[i + 1])));
      double targetDb = 0.0;
      if (level > 1e-12) {
        const double over = 20.0 * std::log10(level) - p.threshold;
        if (2.0 * over >= knee) {
          targetDb = slope * over;
        } else if (2.0 * over > -knee) {
          const double shifted = over + 0.5 * knee;
          targetDb = slope * shifted * shifted / (2.0 * knee);
        }
      }
      const double a = targetDb < voice.gainDb ? attack : release;
      voice.gainDb += (1.0 - a) * (targetDb - voice.gainDb);
      const double gain = p.gain * std::pow(10.0, voice.gainDb / 20.0);
      for (std::size_t c = 0; c < channels; ++c)
        out.samples[i + c] = static_cast<float>(out.samples[i + c] * gain);
    }
  }

  static void applyGain(AudioBlock &out, float gain) {
    for (float &sample : out.samples) sample *= gain;
  }

  void renderSamples(Node &n, Voice &voice, const Pull &pull) {
    const NodeParams &p = n.params;
    AudioBlock &out = voice.block;
    switch (n.kind) {
    case NodeKind::Oscillator: {
      out.clear(pull.frames, 1);
      if (!p.enabled || n.timeState != 1) return;
      const double inc = kTwoPi * detuned(p.frequency, p.detune) * pull.pitch / pull.sampleRate;
      if (!std::isfinite(inc)) return;
      const bool custom = p.waveform == Waveform::Custom;
      for (float &sample : out.samples) {
        const double s = custom ? customSample(p, n.customGain, voice.phase)
                                : oscSample(p.waveform, voice.phase);
        sample = static_cast<float>(s * p.gain);
        voice.phase += inc;
        if (voice.phase >= kTwoPi) {
          voice.phase -= kTwoPi;
          if (voice.phase >= kTwoPi) voice.phase = std::fmod(voice.phase, kTwoPi);
        }
      }
      return;
    }
    case NodeKind::Buffer: {
      out.clear(pull.frames, 1);
      const auto &src = p.samples;
      if (n.playState != 1 || src.empty() || p.sampleRate <= 0.0f) return;
      const double step = n.rate * p.sampleRate * pull.pitch / pull.sampleRate;
      if (!std::isfinite(step)) return;
      const double length = static_cast<double>(src.size());
      // The loop region in frames; anything degenerate loops the whole buffer.
      double lo = 0.0, hi = length;
      if (p.loop) {
        const double start = std::max(0.0, double(p.loopStart)) * p.sampleRate;
        const double end = p.loopEnd > 0.0f ? double(p.loopEnd) * p.sampleRate : length;
        if (start < end && start < length) {
          lo = start;
          hi = std::min(end, length);
        }
      }
      for (float &sample : out.samples) {
        const auto i = std::min(static_cast<std::size_t>(voice.cursor), src.size() - 1);
        const auto next = (i + 1) % src.size();
        const double frac = voice.cursor - static_cast<double>(i);
        sample = static_cast<float>(p.gain * (src[i] + (src[next] - src[i]) * frac));
        voice.cursor += step;
        // Crossing an edge carries at most one step past it, so a playhead
        // that starts outside the region enters it at the far edge.
        const double span = hi - lo;
        if (step > 0.0 && voice.cursor >= hi)
          voice.cursor = lo + std::fmod(std::min(voice.cursor - hi, step), span);
        else if (step < 0.0 && voice.cursor < lo)
          voice.cursor = hi - std::fmod(std::min(lo - voice.cursor, -step), span);
        if (!(voice.cursor >= 0.0 && voice.cursor < length)) voice.cursor = lo;
      }
      return;
    }
    case NodeKind::Stream: {
      out.clear(pull.frames, 1);
      if (!p.enabled || n.timeState != 1 || !p.input) return;
      // A live input cannot be read ahead, so a panner's Doppler pitch does
      // not apply to it.
      if (n.liveAt != renderPass) {
        n.liveAt = renderPass;
        n.live.clear();
        const int channels = p.input(pull.frames, pull.sampleRate, n.live);
        n.liveChannels = channels == 2 ? 2 : 1;
        n.live.resize(static_cast<std::size_t>(pull.frames) * n.liveChannels, 0.0f);
      }
      out.clear(pull.frames, n.liveChannels);
      for (std::size_t i = 0; i < out.samples.size(); ++i)
        out.samples[i] = std::isfinite(n.live[i]) ? n.live[i] * p.gain : 0.0f;
      return;
    }
    case NodeKind::Panner:
      renderPanner(n, voice, pull);
      return;
    case NodeKind::ChannelMerger:
      // As for the other processors: disabled passes the merged input through
      // without gain; enabled but not active renders silence.
      mergeChannels(n, out, pull, p.enabled ? p.gain : 1.0f);
      if (p.enabled && n.timeState != 1) std::fill(out.samples.begin(), out.samples.end(), 0.0f);
      return;
    default:
      out = sumInputs(n, pull);
      break;
    }

    if (n.kind == NodeKind::Compressor && (!p.enabled || n.timeState != 1)) {
      n.measurements.reduction = 0.0f;
      voice.gainDb = 0.0;
    }
    if (!p.enabled) {
      // A disabled destination renders silence; a disabled processor passes
      // its input through.
      if (n.kind == NodeKind::Destination) std::fill(out.samples.begin(), out.samples.end(), 0.0f);
      return;
    }
    if (n.timeState != 1) {
      std::fill(out.samples.begin(), out.samples.end(), 0.0f);
      return;
    }

    switch (n.kind) {
    case NodeKind::Destination:
    case NodeKind::Gain:
    case NodeKind::ChannelSplitter:
      applyGain(out, p.gain);
      break;
    case NodeKind::ChannelSelector: {
      const int channel = p.channelSelection;
      for (int i = 0; i < pull.frames; ++i) {
        out.samples[i] = channel >= 0 && channel < out.channels
            ? out.samples[static_cast<std::size_t>(i) * out.channels + channel] * p.gain
            : 0.0f;
      }
      out.channels = 1;
      out.samples.resize(pull.frames);
      break;
    }
    case NodeKind::Analyser:
      // The meter sees the input, and the processing gain scales the output.
      analyse(n, voice);
      applyGain(out, p.gain);
      break;
    case NodeKind::Convolver:
      if (p.impulseResponse.empty())
        std::fill(out.samples.begin(), out.samples.end(), 0.0f);
      else
        convolve(voice, n, pull.sampleRate);
      break;
    case NodeKind::Biquad: {
      const auto c = computeBiquad(p.filterType, p.frequency, p.q, p.detune, pull.sampleRate);
      for (std::size_t i = 0; i < out.samples.size(); ++i) {
        auto &h = voice.biquad[i % out.channels];
        const double x = out.samples[i];
        double y = c.b0 * x + c.b1 * h.x1 + c.b2 * h.x2 - c.a1 * h.y1 - c.a2 * h.y2;
        if (!std::isfinite(y)) {
          // One non-finite sample would otherwise stay in the feedback state
          // forever: drop it and restart the filter from silence.
          h = BiquadHistory{};
          out.samples[i] = 0.0f;
          continue;
        }
        h.x2 = h.x1;
        h.x1 = x;
        h.y2 = h.y1;
        h.y1 = y;
        out.samples[i] = static_cast<float>(y * p.gain);
      }
      break;
    }
    case NodeKind::Delay:
      renderDelay(voice, p, pull.sampleRate);
      applyGain(out, p.gain);
      break;
    case NodeKind::Compressor:
      renderCompressor(voice, p, pull.sampleRate);
      n.measurements.reduction = static_cast<float>(voice.gainDb);
      break;
    case NodeKind::WaveShaper: {
      const auto &curve = p.curve;
      if (curve.empty()) break;
      const auto last = curve.size() - 1;
      for (float &sample : out.samples) {
        if (std::isnan(sample)) continue;
        const double pos = 0.5 * static_cast<double>(last) *
                           (std::clamp(double(sample), -1.0, 1.0) + 1.0);
        const auto first = static_cast<std::size_t>(pos);
        const auto next = std::min(first + 1, last);
        const double frac = pos - static_cast<double>(first);
        sample = static_cast<float>(p.gain * (curve[first] + (curve[next] - curve[first]) * frac));
      }
      break;
    }
    default:
      break;
    }
  }

  const AudioBlock *renderNode(NodeHandle h, const Pull &pull) {
    const auto it = nodes.find(h);
    if (it == nodes.end() || it->second.pulling) return nullptr;
    Node &n = it->second;
    Voice &voice = n.voices[pull.path];
    if (voice.renderedAt != renderPass) {
      n.pulling = true;
      struct Guard {
        bool &pulling;
        ~Guard() { pulling = false; }
      } guard{n.pulling};
      renderSamples(n, voice, pull);
      voice.renderedAt = renderPass;
    }
    return &voice.block;
  }

  void render(NodeHandle destination, int frames, float sampleRate, int channels,
              std::vector<float> &out) {
    frames = std::max(0, frames);
    AudioBlock output;
    output.clear(frames, channels);
    if (frames > 0 && std::isfinite(sampleRate) && sampleRate > 0.0f) {
      ++renderPass;
      if (const auto *block = renderNode(destination, {frames, sampleRate}))
        mixInto(output, *block, ChannelInterpretation::Speakers);
    }
    out = std::move(output.samples);
  }
};

BuiltinDspBackend::BuiltinDspBackend() : impl_(std::make_unique<Impl>()) {}
BuiltinDspBackend::~BuiltinDspBackend() = default;

NodeHandle BuiltinDspBackend::createNode(NodeKind kind,
                                         const NodeParams &params) {
  NodeHandle h = ++impl_->lastHandle;
  Node n;
  n.kind = kind;
  n.params = params;
  if (kind == NodeKind::Convolver) prepareImpulse(n);
  if (kind == NodeKind::Oscillator && params.waveform == Waveform::Custom)
    n.customGain = periodicWaveGain(params);
  impl_->nodes.emplace(h, std::move(n));
  return h;
}

void BuiltinDspBackend::removeNode(NodeHandle handle) {
  const auto it = impl_->nodes.find(handle);
  if (it == impl_->nodes.end()) return;
  std::vector<std::uint64_t> paths;
  for (const auto &[key, voice] : it->second.voices)
    if (voice.pannerPath) paths.push_back(voice.pannerPath);
  impl_->nodes.erase(it);
  for (auto &[key, node] : impl_->nodes) {
    if (node.kind == NodeKind::ChannelMerger)
      std::replace(node.inputs.begin(), node.inputs.end(), handle, kInvalidNodeHandle);
    else
      std::erase(node.inputs, handle);
  }
  // A detached panner also owns playback histories on its shared upstream nodes.
  while (!paths.empty()) {
    const auto path = paths.back();
    paths.pop_back();
    for (auto &[key, node] : impl_->nodes) {
      if (auto voice = node.voices.find(path); voice != node.voices.end()) {
        if (voice->second.pannerPath) paths.push_back(voice->second.pannerPath);
        node.voices.erase(voice);
      }
    }
  }
}

void BuiltinDspBackend::connect(NodeHandle dst, NodeHandle src) {
  auto it = impl_->nodes.find(dst);
  if (it == impl_->nodes.end() || !impl_->nodes.contains(src)) return;
  it->second.inputs.push_back(src);
}

void BuiltinDspBackend::setParam(NodeHandle node, Param param, float value) {
  auto it = impl_->nodes.find(node);
  if (it == impl_->nodes.end()) return;
  switch (param) {
  case Param::Frequency:  it->second.params.frequency          = value; break;
  case Param::Detune:     it->second.params.detune             = value; break;
  case Param::Q:          it->second.params.q                  = value; break;
  case Param::Gain:       it->second.params.gain               = value; break;
  case Param::Enabled:
    if (it->second.kind == NodeKind::Convolver && it->second.params.enabled && value == 0)
      for (auto &[path, voice] : it->second.voices) voice.convolver = {};
    it->second.params.enabled = value != 0.0f;
    break;
  case Param::PositionX:  it->second.params.sourcePosition[0]  = value; break;
  case Param::PositionY:  it->second.params.sourcePosition[1]  = value; break;
  case Param::PositionZ:  it->second.params.sourcePosition[2]  = value; break;
  case Param::ListenerPositionX: it->second.params.listenerPosition[0] = value; break;
  case Param::ListenerPositionY: it->second.params.listenerPosition[1] = value; break;
  case Param::ListenerPositionZ: it->second.params.listenerPosition[2] = value; break;
  case Param::ListenerForwardX:  it->second.params.listenerForward[0]  = value; break;
  case Param::ListenerForwardY:  it->second.params.listenerForward[1]  = value; break;
  case Param::ListenerForwardZ:  it->second.params.listenerForward[2]  = value; break;
  case Param::ListenerUpX:       it->second.params.listenerUp[0]       = value; break;
  case Param::ListenerUpY:       it->second.params.listenerUp[1]       = value; break;
  case Param::ListenerUpZ:       it->second.params.listenerUp[2]       = value; break;
  case Param::DirectionX:        it->second.params.direction[0]        = value; break;
  case Param::DirectionY:        it->second.params.direction[1]        = value; break;
  case Param::DirectionZ:        it->second.params.direction[2]        = value; break;
  case Param::Intensity:         it->second.params.intensity           = value; break;
  case Param::MinFront:          it->second.params.minFront            = value; break;
  case Param::MinBack:           it->second.params.minBack             = value; break;
  case Param::MaxFront:          it->second.params.maxFront            = value; break;
  case Param::MaxBack:           it->second.params.maxBack             = value; break;
  case Param::PlaybackState: {
    const int st = value == 1.0f ? 1 : value == 2.0f ? 2 : 0;
    if (st == 0 && it->second.timeState != 0 && it->second.kind == NodeKind::Convolver)
      for (auto &[path, voice] : it->second.voices) voice.convolver = {};
    if (st == 0 && it->second.kind == NodeKind::Buffer)
      for (auto &[path, voice] : it->second.voices) voice.cursor = 0.0;
    it->second.playState = st;
    it->second.timeState = st;
    break;
  }
  case Param::PlaybackRate: it->second.rate = value; break;
  case Param::Loop:         it->second.params.loop = value != 0.0f; break;
  case Param::LoopStart:    it->second.params.loopStart = value; break;
  case Param::LoopEnd:      it->second.params.loopEnd = value; break;
  case Param::DelayTime:    it->second.params.delayTime = value; break;
  case Param::MaxDelayTime: it->second.params.maxDelayTime = value; break;
  case Param::Threshold:    it->second.params.threshold = value; break;
  case Param::Knee:         it->second.params.knee      = value; break;
  case Param::Ratio:        it->second.params.ratio     = value; break;
  case Param::Attack:       it->second.params.attack    = value; break;
  case Param::Release:      it->second.params.release   = value; break;
  case Param::FftSize:
    if (std::isfinite(value))
      it->second.params.fftSize = static_cast<int>(std::clamp(value, 32.0f, 32768.0f));
    break;
  case Param::MinDecibels: it->second.params.minDecibels = value; break;
  case Param::MaxDecibels: it->second.params.maxDecibels = value; break;
  case Param::SmoothingTimeConstant:
    it->second.params.smoothingTimeConstant = value;
    break;
  case Param::Normalize: it->second.params.normalize = value != 0.0f; break;
  case Param::ChannelCount: it->second.params.channelCount = value >= 2.0f ? 2 : 1; break;
  case Param::ChannelCountMode:
    if (value == static_cast<float>(ChannelCountMode::Explicit))
      it->second.params.channelCountMode = ChannelCountMode::Explicit;
    else if (value == static_cast<float>(ChannelCountMode::ClampedMax))
      it->second.params.channelCountMode = ChannelCountMode::ClampedMax;
    else
      it->second.params.channelCountMode = ChannelCountMode::Max;
    break;
  case Param::ChannelInterpretation:
    it->second.params.channelInterpretation =
        value == static_cast<float>(ChannelInterpretation::Discrete)
            ? ChannelInterpretation::Discrete : ChannelInterpretation::Speakers;
    break;
  case Param::ChannelSelection:
    it->second.params.channelSelection = value == 0.0f ? 0 : value == 1.0f ? 1 : -1;
    break;
  case Param::DistanceModel:
    if (value == static_cast<float>(DistanceModel::Linear))
      it->second.params.distanceModel = DistanceModel::Linear;
    else if (value == static_cast<float>(DistanceModel::Exponential))
      it->second.params.distanceModel = DistanceModel::Exponential;
    else
      it->second.params.distanceModel = DistanceModel::Inverse;
    break;
  case Param::ReferenceDistance: it->second.params.referenceDistance = value; break;
  case Param::MaxDistance: it->second.params.maxDistance = value; break;
  case Param::RolloffFactor: it->second.params.rolloffFactor = value; break;
  case Param::ConeInnerAngle: it->second.params.coneInnerAngle = value; break;
  case Param::ConeOuterAngle: it->second.params.coneOuterAngle = value; break;
  case Param::ConeOuterGain: it->second.params.coneOuterGain = value; break;
  case Param::DopplerEnabled: it->second.params.dopplerEnabled = value != 0.0f; break;
  case Param::SourceVelocityX: it->second.params.sourceVelocity[0] = value; break;
  case Param::SourceVelocityY: it->second.params.sourceVelocity[1] = value; break;
  case Param::SourceVelocityZ: it->second.params.sourceVelocity[2] = value; break;
  case Param::ListenerVelocityX: it->second.params.listenerVelocity[0] = value; break;
  case Param::ListenerVelocityY: it->second.params.listenerVelocity[1] = value; break;
  case Param::ListenerVelocityZ: it->second.params.listenerVelocity[2] = value; break;
  }
}

void BuiltinDspBackend::setWaveform(NodeHandle node, const NodeParams &params) {
  auto it = impl_->nodes.find(node);
  if (it == impl_->nodes.end() || it->second.kind != NodeKind::Oscillator) return;
  Node &n = it->second;
  n.params.waveform = params.waveform;
  n.params.optionsReal = params.optionsReal;
  n.params.optionsImag = params.optionsImag;
  n.customGain =
      params.waveform == Waveform::Custom ? periodicWaveGain(n.params) : 0.0;
}

void BuiltinDspBackend::setImpulseResponse(NodeHandle node,
                                           const std::vector<float> &samples) {
  const auto it = impl_->nodes.find(node);
  if (it == impl_->nodes.end() || it->second.kind != NodeKind::Convolver) return;
  Node &n = it->second;
  n.params.impulseResponse = samples;
  prepareImpulse(n);
  for (auto &[path, voice] : n.voices) voice.convolver = {};
}

void BuiltinDspBackend::setAudioInput(NodeHandle node, AudioInputCallback input) {
  const auto it = impl_->nodes.find(node);
  if (it == impl_->nodes.end() || it->second.kind != NodeKind::Stream) return;
  it->second.params.input = std::move(input);
  it->second.live.clear();
  it->second.liveAt = 0;
}

std::optional<AnalyserData> BuiltinDspBackend::analyserData(NodeHandle node) const {
  const auto it = impl_->nodes.find(node);
  return it == impl_->nodes.end() ? std::nullopt : it->second.analyserData;
}

AudioMeasurements BuiltinDspBackend::measurements(NodeHandle node) const {
  const auto it = impl_->nodes.find(node);
  return it == impl_->nodes.end() ? AudioMeasurements{} : it->second.measurements;
}

void BuiltinDspBackend::render(NodeHandle destination, int frames,
                               float sampleRate, std::vector<float> &out) {
  impl_->render(destination, frames, sampleRate, 1, out);
}

void BuiltinDspBackend::renderStereo(NodeHandle destination, int frames,
                                     float sampleRate, std::vector<float> &outLR) {
  impl_->render(destination, frames, sampleRate, 2, outLR);
}

} // namespace x3d::runtime
