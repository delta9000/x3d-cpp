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
#include "Attenuation.hpp"
#include "PeriodicWaveCoefficients.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <cstdint>
#include <span>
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
  int providedFrames = 0; // source or processor still supplies PCM, including zeros
  std::vector<float> samples;

  void clear(int frames, int width) {
    channels = width;
    providedFrames = 0;
    samples.assign(static_cast<std::size_t>(frames) * channels, 0.0f);
  }
};

// Web Audio's speaker layouts: mono, stereo (L R), quad (L R SL SR) and 5.1
// (L R C LFE SL SR).
bool speakerLayout(int channels) {
  return channels == 1 || channels == 2 || channels == 4 || channels == 6;
}

// Add one frame of `in` (width a) to `out` (width b) by the Web Audio
// speaker up-mix and down-mix rules.
void mixSpeakerFrame(float *out, int b, const float *in, int a) {
  constexpr float h = 0.7071067811865476f; // sqrt(1/2)
  if (a == 1) {
    if (b == 6) out[2] += in[0];          // centre
    else { out[0] += in[0]; out[1] += in[0]; } // stereo, quad: L and R
    return;
  }
  if (b == 1) {
    if (a == 2) out[0] += 0.5f * (in[0] + in[1]);
    else if (a == 4) out[0] += 0.25f * (in[0] + in[1] + in[2] + in[3]);
    else out[0] += h * (in[0] + in[1]) + in[2] + 0.5f * (in[4] + in[5]);
    return;
  }
  if (a == 2) { out[0] += in[0]; out[1] += in[1]; return; } // to quad or 5.1
  if (a == 4 && b == 2) {
    out[0] += 0.5f * (in[0] + in[2]);
    out[1] += 0.5f * (in[1] + in[3]);
  } else if (a == 4) { // to 5.1
    out[0] += in[0]; out[1] += in[1]; out[4] += in[2]; out[5] += in[3];
  } else if (b == 2) { // 5.1 to stereo
    out[0] += in[0] + h * (in[2] + in[4]);
    out[1] += in[1] + h * (in[2] + in[5]);
  } else { // 5.1 to quad
    out[0] += in[0] + h * in[2];
    out[1] += in[1] + h * in[2];
    out[2] += in[4];
    out[3] += in[5];
  }
}

void mixInto(AudioBlock &out, const AudioBlock &in,
             ChannelInterpretation interpretation) {
  out.providedFrames = std::max(out.providedFrames, in.providedFrames);
  if (out.channels == in.channels) {
    for (std::size_t i = 0; i < out.samples.size(); ++i)
      out.samples[i] += in.samples[i];
    return;
  }
  const int a = in.channels, b = out.channels;
  const std::size_t frames = out.samples.size() / static_cast<std::size_t>(b);
  if (interpretation == ChannelInterpretation::Speakers && speakerLayout(a) &&
      speakerLayout(b)) {
    for (std::size_t f = 0; f < frames; ++f)
      mixSpeakerFrame(&out.samples[f * b], b, &in.samples[f * a], a);
    return;
  }
  // Discrete: channel i feeds channel i; extra input channels drop and
  // extra output channels stay silent.
  const int shared = std::min(a, b);
  for (std::size_t f = 0; f < frames; ++f)
    for (int c = 0; c < shared; ++c) out.samples[f * b + c] += in.samples[f * a + c];
}

int clampChannels(int channels) { return std::clamp(channels, 1, kMaxAudioChannels); }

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

// Spherical-head HRTF (Brown and Duda 1998) for one panner voice: a shared
// history of the mono input and, per ear, the delays and head-shadow filter
// state of the previous block (delays glide across a block).
struct HrtfEar {
  double delay[6] = {};  // ITD + pinna echo delays in seconds, last block
  double x1 = 0.0, y1 = 0.0; // head-shadow one-pole/one-zero history
  double b0 = 1.0, b1 = 0.0, a1 = 0.0;
};

struct HrtfState {
  std::vector<float> ring;
  std::size_t write = 0;
  bool primed = false;
  HrtfEar ear[2]; // left, right
};

// WaveShaper oversampling: windowed-sinc interpolation and decimation filters
// with per-channel history.
struct OversampleState {
  int factor = 1;
  std::vector<float> up;   // N/L input taps per channel
  std::vector<float> down; // 2N shaped taps per channel (doubled ring)
  std::size_t upWrite = 0, downWrite = 0;
  int channels = 0;
};

struct OscillatorTable {
  Waveform waveform = Waveform::Sine;
  std::size_t terms = 0;
  std::vector<float> samples;
};

// A panner pulls its sources at its own pitch. State is per pull path so
// another panner or a dry connection to the same source can play independently.
struct Voice {
  AudioBlock block;
  std::uint64_t renderedAt = 0;
  std::uint64_t pannerPath = 0;
  double phase = 0.0;
  OscillatorTable oscillatorTable;
  double cursor = std::numeric_limits<double>::quiet_NaN();
  std::optional<double> observedBufferClock;
  double renderedTo = 0.0; // clip timeline seconds at the end of the last pull
  std::vector<BiquadHistory> biquad; // one per channel
  SampleHistory history; // Delay
  ConvolverState convolver;
  double gainDb = 0.0;
  AnalyserHistory analyser;
  HrtfState hrtf;
  OversampleState oversample;
  double tailFrames = 0.0; // remaining ring-out at tailRate
  double tailRate = 0.0;
  bool upstreamEnded = false;
  std::uint64_t stopEpoch = 0; // the node stop this voice's tail belongs to

  void clearProcessorHistory() {
    biquad.clear();
    history = {};
    convolver = {};
    oversample = {};
    gainDb = 0.0;
  }
};

struct PeriodicHarmonic {
  std::size_t index;
  double cosine;
  double sine;
};

struct Node {
  NodeKind kind = NodeKind::Oscillator;
  NodeParams params;
  std::vector<NodeHandle> inputs;
  std::unordered_map<std::uint64_t, Voice> voices;
  std::vector<PeriodicHarmonic> harmonics;
  double impulseScale = 1.0;
  bool normalizeImpulse = false;
  std::size_t partition = 0; // convolution block size B
  std::vector<std::vector<std::complex<double>>> irSpectra; // tail partitions
  int playState = 0;
  std::optional<double> bufferClock; // AudioClip elapsed time, when scene-driven
  int timeState = 1;
  double rate = 1.0;
  bool pulling = false;
  // Stream: the live input is pulled once per render call and shared by
  // every voice that reaches the source in that call.
  std::vector<float> live;
  int liveChannels = 1;
  std::vector<float> oversampleFilter; // WaveShaper, for the current factor
  // Each stop edge starts a ring-out of stopTail seconds on every voice.
  std::uint64_t stopEpoch = 0;
  double stopTail = 0.0;
  std::uint64_t liveAt = 0;
  AudioMeasurements measurements;
  std::optional<AnalyserData> analyserData;
};

inline double customSample(std::span<const PeriodicHarmonic> harmonics, double phase) {
  double sample = 0.0;
  for (const auto &harmonic : harmonics) {
    const double angle = static_cast<double>(harmonic.index) * phase;
    sample += harmonic.cosine * std::cos(angle) + harmonic.sine * std::sin(angle);
  }
  return sample;
}

// RBJ "Audio EQ Cookbook" biquad coefficients (normalized by a0). Implemented
// for LOWPASS + HIGHPASS; BANDPASS + NOTCH + ALLPASS
// included; the shelf/peaking types (which need a dB gain param the seam does
// not yet carry) fall back to a pass-through (b0=1) — a named extension point.
struct BiquadCoeffs {
  double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
};

BiquadCoeffs computeBiquad(FilterType type, double freqHz, double q,
                           double detuneCents, double gainDb, double sampleRate) {
  BiquadCoeffs c;
  if (!(sampleRate > 0.0)) return c;
  // Non-finite parameters pass the signal through rather than poison the state.
  const bool shelf = type == FilterType::Lowshelf || type == FilterType::Highshelf;
  const bool equalizer = shelf || type == FilterType::Peaking;
  if (!std::isfinite(freqHz) || !std::isfinite(detuneCents) ||
      (!shelf && !std::isfinite(q))) return c;
  if (equalizer && (!std::isfinite(gainDb) || gainDb == 0.0)) return c;
  // W3C Audio EQ Cookbook amplitude term. Shelves use the monotonic S = 1 slope.
  const double amplitude = equalizer ? std::pow(10.0, gainDb / 40.0) : 1.0;
  if (!std::isfinite(amplitude) || amplitude == 0.0) return c;
  double f0 = detuned(freqHz, detuneCents);
  // Clamp the cutoff into a sane open interval below Nyquist.
  double nyq = sampleRate * 0.5;
  if (!(f0 >= 1.0)) f0 = 1.0; // also 0 Hz times an infinite detune factor (NaN)
  if (f0 > nyq * 0.999) f0 = nyq * 0.999;

  double w0 = kTwoPi * f0 / sampleRate;
  double cosw0 = std::cos(w0);
  double sinw0 = std::sin(w0);
  double alpha = shelf ? 0.0 : sinw0 / (2.0 * std::max(q, 1e-4));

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
  case FilterType::Peaking:
    b0 = 1.0 + alpha * amplitude;
    b1 = a1 = -2.0 * cosw0;
    b2 = 1.0 - alpha * amplitude;
    a0 = 1.0 + alpha / amplitude;
    a2 = 1.0 - alpha / amplitude;
    break;
  case FilterType::Lowshelf:
  case FilterType::Highshelf: {
    const double sum = amplitude + 1.0;
    const double difference = amplitude - 1.0;
    const double slopeTerm = sinw0 * std::sqrt(2.0 * amplitude);
    const double signedCos = type == FilterType::Lowshelf ? cosw0 : -cosw0;
    const double sign = type == FilterType::Lowshelf ? 1.0 : -1.0;
    b0 = amplitude * (sum - difference * signedCos + slopeTerm);
    b1 = sign * 2.0 * amplitude * (difference - sum * signedCos);
    b2 = amplitude * (sum - difference * signedCos - slopeTerm);
    a0 = sum + difference * signedCos + slopeTerm;
    a1 = -sign * 2.0 * (difference + sum * signedCos);
    a2 = sum + difference * signedCos - slopeTerm;
    break;
  }
  }

  c.b0 = b0 / a0;
  c.b1 = b1 / a0;
  c.b2 = b2 / a0;
  c.a1 = a1 / a0;
  c.a2 = a2 / a0;
  if (!std::isfinite(c.b0) || !std::isfinite(c.b1) || !std::isfinite(c.b2) ||
      !std::isfinite(c.a1) || !std::isfinite(c.a2)) return {};
  return c;
}

} // namespace

namespace {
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

std::vector<std::complex<double>> periodicGrid(std::span<const PeriodicHarmonic> harmonics) {
  // An oversampled grid resolves the highest harmonic when finding the peak
  // or playing a table. The forward FFT uses a negative phase.
  const auto gridSize = std::max<std::size_t>(4096, 8 * std::bit_ceil(harmonics.back().index + 1));
  std::vector<std::complex<double>> grid(gridSize);
  for (const auto &harmonic : harmonics) {
    const std::complex<double> coefficient{0.5 * harmonic.cosine, 0.5 * harmonic.sine};
    grid[harmonic.index] = coefficient;
    grid[gridSize - harmonic.index] = std::conj(coefficient);
  }
  fft(grid);
  return grid;
}

double periodicPeak(std::span<const PeriodicHarmonic> harmonics) {
  double peak = 0.0;
  for (const auto &sample : periodicGrid(harmonics)) peak = std::max(peak, std::abs(sample.real()));
  return peak;
}

std::span<const PeriodicHarmonic> audibleHarmonics(
    std::span<const PeriodicHarmonic> harmonics, double phaseStep) {
  const auto end = std::upper_bound(harmonics.begin(), harmonics.end(), kPi,
      [phaseStep](double nyquist, const PeriodicHarmonic &harmonic) {
        return nyquist < harmonic.index * phaseStep;
      });
  return {harmonics.begin(), end};
}

// §16.4.16: positive harmonic indices carry cosine and sine coefficients.
// A missing array contributes zeros; the DC term is ignored.
void preparePeriodicWave(Node &node) {
  auto &harmonics = node.harmonics;
  harmonics.clear();
  if (node.params.waveform != Waveform::Custom) return;
  const auto &real = node.params.optionsReal;
  const auto &imag = node.params.optionsImag;
  if (!validPeriodicWaveLengths(real.size(), imag.size())) return;
  const auto terms = std::max(real.size(), imag.size());
  for (std::size_t k = 1; k < terms; ++k) {
    const double cosine = k < real.size() && std::isfinite(real[k]) ? real[k] : 0.0;
    const double sine = k < imag.size() && std::isfinite(imag[k]) ? imag[k] : 0.0;
    if (cosine != 0.0 || sine != 0.0) harmonics.push_back({k, cosine, sine});
  }
  if (harmonics.empty()) return;
  const double peak = periodicPeak(harmonics);
  for (auto &harmonic : harmonics) {
    harmonic.cosine /= peak;
    harmonic.sine /= peak;
  }
}

struct BuiltinPeriodicWave {
  std::vector<PeriodicHarmonic> harmonics;
  double peak;
};

BuiltinPeriodicWave buildBuiltinWave(Waveform waveform) {
  std::vector<PeriodicHarmonic> harmonics;
  // Web Audio §1.28.6 defines odd functions using sine coefficients.
  constexpr std::size_t coefficientCount = 8192;
  for (std::size_t k = 1; k < coefficientCount; ++k) {
    const bool odd = k % 2 != 0;
    const double angle = kPi * static_cast<double>(k);
    double coefficient = 0.0;
    if (waveform == Waveform::Sawtooth) coefficient = (odd ? 2.0 : -2.0) / angle;
    else if (odd && waveform == Waveform::Square) coefficient = 4.0 / angle;
    else if (odd) coefficient = (k % 4 == 1 ? 8.0 : -8.0) / (angle * angle);
    if (coefficient != 0.0) harmonics.push_back({k, 0.0, coefficient});
  }
  const double peak = periodicPeak(harmonics);
  return {std::move(harmonics), peak};
}

const std::vector<float> &builtinWaveSamples(Voice &voice, Waveform waveform, double phaseStep) {
  static const std::array waves{buildBuiltinWave(Waveform::Square), buildBuiltinWave(Waveform::Sawtooth),
                                buildBuiltinWave(Waveform::Triangle)};
  const auto &wave = waves[waveform == Waveform::Square ? 0 : waveform == Waveform::Sawtooth ? 1 : 2];
  const auto audible = audibleHarmonics(wave.harmonics, phaseStep);
  auto &table = voice.oscillatorTable;
  if (table.waveform == waveform && table.terms == audible.size()) return table.samples;

  table.waveform = waveform;
  table.terms = audible.size();
  table.samples.clear();
  if (!audible.empty()) {
    const auto grid = periodicGrid(audible);
    table.samples.reserve(grid.size());
    for (const auto &sample : grid) table.samples.push_back(static_cast<float>(sample.real() / wave.peak));
  }
  return table.samples;
}

double tableSample(const std::vector<float> &table, double phase) {
  if (table.empty()) return 0.0;
  const double position = phase * (static_cast<double>(table.size()) / kTwoPi);
  const auto left = static_cast<std::size_t>(position);
  const auto mask = table.size() - 1;
  return std::lerp(double(table[left & mask]), double(table[(left + 1) & mask]),
                   position - static_cast<double>(left));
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
    float mono = 0.0f;
    for (int c = 0; c < block.channels; ++c) mono += block.samples[i + c];
    mono /= static_cast<float>(block.channels);
    history.pcm[history.write] = mono * p.gain;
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
  node.normalizeImpulse = node.params.normalize;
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

// The WaveShaper's interpolation and decimation low-pass: 32 x L taps of a
// Blackman-windowed sinc with its cutoff at 0.45 of the original Nyquist,
// unity gain at DC. NONE leaves it empty.
void prepareOversample(Node &node) {
  const int factor = node.params.oversample;
  node.oversampleFilter.clear();
  for (auto &[path, voice] : node.voices) voice.oversample = {};
  if (factor <= 1) return;
  const std::size_t taps = 32 * static_cast<std::size_t>(factor);
  const double cutoff = 0.45 / factor; // cycles per oversampled sample
  const double centre = 0.5 * static_cast<double>(taps - 1);
  std::vector<double> h(taps);
  double sum = 0.0;
  for (std::size_t k = 0; k < taps; ++k) {
    const double t = static_cast<double>(k) - centre;
    const double sinc = 2.0 * cutoff * (t == 0.0 ? 1.0 : std::sin(kTwoPi * cutoff * t) /
                                                         (kTwoPi * cutoff * t));
    const double w = kTwoPi * static_cast<double>(k) / static_cast<double>(taps - 1);
    h[k] = sinc * (0.42 - 0.5 * std::cos(w) + 0.08 * std::cos(2.0 * w));
    sum += h[k];
  }
  node.oversampleFilter.resize(taps);
  for (std::size_t k = 0; k < taps; ++k)
    node.oversampleFilter[k] = static_cast<float>(h[k] / sum);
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
  const double gain = node.normalizeImpulse ? p.gain * node.impulseScale / sampleRate : p.gain;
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
    const int count = clampChannels(p.channelCount);
    switch (p.channelCountMode) {
    case ChannelCountMode::Max: return widest;
    case ChannelCountMode::ClampedMax: return std::min(widest, count);
    case ChannelCountMode::Explicit: return count;
    }
    return widest;
  }

  AudioBlock sumInputs(Node &n, const Pull &pull, int width = 0, int maxWidth = kMaxAudioChannels) {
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
    const int mixChannels = width == 0 ? mixWidth(n.params, std::max(1, widest)) : width;
    out.clear(pull.frames, std::min(mixChannels, maxWidth));
    for (const auto *input : inputs) mixInto(out, *input, n.params.channelInterpretation);
    return out;
  }

  void mergeChannels(Node &n, AudioBlock &out, const Pull &pull, float gain) {
    const int ports = static_cast<int>(
        std::min<std::size_t>(n.inputs.size(), kMaxAudioChannels));
    const int width = mixWidth(n.params, std::max(1, ports));
    out.clear(pull.frames, std::max(width, ports));
    n.measurements.channelCount = ports;
    AudioBlock mono;
    for (int port = 0; port < ports; ++port) {
      if (const auto *in = renderNode(n.inputs[port], pull)) {
        out.providedFrames = std::max(out.providedFrames, in->providedFrames);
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

    const bool classicSound = np.distanceModel == DistanceModel::Ellipsoid;
    if (!classicSound || np.independentPannerPath) {
      // Keep the same pull path when Doppler toggles so phase is continuous.
      if (voice.pannerPath == 0) voice.pannerPath = ++lastPannerPath;
      pull.path = voice.pannerPath;
      pull.pitch *= dopplerRatio(np, dx, dy, dz, d);
    }
    const bool binaural = np.hrtf && np.spatialize;
    AudioBlock in = sumInputs(n, pull, binaural ? 1 : 0, classicSound ? kMaxAudioChannels : 2);

    // 2. Distance (or ellipsoid), cone, intensity and gain (Attenuation.hpp).
    const double distGain = listenerLevel(np);

    // 3. Listener frame: right = forward x up, up re-orthogonalised.
    double fX = static_cast<double>(np.listenerForward[0]);
    double fY = static_cast<double>(np.listenerForward[1]);
    double fZ = static_cast<double>(np.listenerForward[2]);
    double uX = static_cast<double>(np.listenerUp[0]);
    double uY = static_cast<double>(np.listenerUp[1]);
    double uZ = static_cast<double>(np.listenerUp[2]);
    double rX = fY * uZ - fZ * uY;
    double rY = fZ * uX - fX * uZ;
    double rZ = fX * uY - fY * uX;
    const double rLen = std::sqrt(rX * rX + rY * rY + rZ * rZ);
    const double fLen = std::sqrt(fX * fX + fY * fY + fZ * fZ);

    // Source direction in listener coordinates: x right, y up, z forward.
    double sx = 0.0, sy = 0.0, sz = 1.0;
    const bool located = rLen > 1e-12 && fLen > 1e-12 && d > 1e-12;
    if (located) {
      rX /= rLen; rY /= rLen; rZ /= rLen;
      fX /= fLen; fY /= fLen; fZ /= fLen;
      // up' = right x forward
      uX = rY * fZ - rZ * fY;
      uY = rZ * fX - rX * fZ;
      uZ = rX * fY - rY * fX;
      const double srcX = dx / d, srcY = dy / d, srcZ = dz / d;
      sx = std::clamp(rX * srcX + rY * srcY + rZ * srcZ, -1.0, 1.0);
      sy = std::clamp(uX * srcX + uY * srcY + uZ * srcZ, -1.0, 1.0);
      sz = std::clamp(fX * srcX + fY * srcY + fZ * srcZ, -1.0, 1.0);
    }

    if (binaural) {
      voice.block.clear(pull.frames, 2);
      renderHrtf(voice, in, np, sx, sy, sz, distGain, pull.sampleRate);
      // Binaural delay and filter history can still contribute after EOF.
      voice.block.providedFrames = in.providedFrames;
      for (int frame = pull.frames; frame > in.providedFrames; --frame) {
        const auto sample = std::size_t(frame - 1) * 2;
        if (voice.block.samples[sample] != 0.0f || voice.block.samples[sample + 1] != 0.0f) {
          voice.block.providedFrames = frame;
          break;
        }
      }
      return;
    }
    voice.hrtf.primed = false;

    // Fold the rear hemisphere onto the front for both stereo pan laws.
    const double azimuth = np.spatialize && std::hypot(sx, sz) > 1e-12
        ? std::atan2(sx, std::abs(sz)) : 0.0;
    const double pan = 0.5 + azimuth / kPi;
    const bool squaredPan = classicSound && np.spatialize;
    const double gL = squaredPan ? 1.0 - pan * pan : std::cos(pan * (kPi / 2.0));
    const double gR = squaredPan ? 1.0 - (1.0 - pan) * (1.0 - pan) : std::sin(pan * (kPi / 2.0));

    if (in.channels > 1) {
      if (squaredPan) {
        for (std::size_t i = 0; i < in.samples.size(); i += in.channels) {
          in.samples[i] *= static_cast<float>(gL);
          in.samples[i + 1] *= static_cast<float>(gR);
        }
      } else if (!classicSound && azimuth != 0.0) {
        // Web Audio equal-power stereo panning keeps the near channel and
        // distributes the far channel to both speakers.
        const int nearChannel = azimuth > 0 ? 1 : 0;
        const int farChannel = 1 - nearChannel;
        const float crossGain = static_cast<float>(std::sin(std::abs(azimuth)));
        const float farGain = static_cast<float>(std::cos(azimuth));
        for (std::size_t i = 0; i < in.samples.size(); i += 2) {
          in.samples[i + nearChannel] += in.samples[i + farChannel] * crossGain;
          in.samples[i + farChannel] *= farGain;
        }
      }
      applyGain(in, static_cast<float>(distGain));
      voice.block = std::move(in);
      return;
    }

    voice.block.clear(pull.frames, 2);
    voice.block.providedFrames = in.providedFrames;
    for (std::size_t i = 0; i < in.samples.size(); ++i) {
      const double sample = in.samples[i] * distGain;
      voice.block.samples[2 * i] = static_cast<float>(sample * gL);
      voice.block.samples[2 * i + 1] = static_cast<float>(sample * gR);
    }
  }

  // Brown and Duda's structural HRTF ("A structural model for binaural sound
  // synthesis", IEEE TSAP 6(5), 1998): per ear, the Woodworth interaural time
  // delay of a spherical head, a one-pole/one-zero head-shadow filter set by
  // the angle of incidence, and five pinna echoes whose delays follow azimuth
  // and elevation. The ears sit on the listener's right axis; the head radius
  // is half the interauralDistance (0.0875 m by default). A source at the
  // listener's position is heard straight ahead.
  static void renderHrtf(Voice &voice, const AudioBlock &in, const NodeParams &np,
                         double sx, double sy, double sz, double distGain,
                         double sampleRate) {
    constexpr double c = 343.0;
    constexpr double alphaMin = 0.1, thetaMin = 150.0;
    constexpr double rho[5] = {0.5, -1.0, 0.5, -0.25, 0.25};
    constexpr double pinnaA[5] = {1.0, 5.0, 5.0, 5.0, 5.0};
    constexpr double pinnaB[5] = {2.0, 4.0, 7.0, 11.0, 13.0};
    constexpr double pinnaD[5] = {1.0, 0.5, 0.5, 0.5, 0.5};
    constexpr double kRad = kPi / 180.0;
    const double ear = std::isfinite(np.interauralDistance) && np.interauralDistance > 0.0f
        ? 0.5 * double(np.interauralDistance) : 0.0875;
    const double a = std::clamp(ear, 0.005, 1.0);
    auto &st = voice.hrtf;
    // Longest delay: the far-ear ITD plus the longest pinna echo.
    const double longest = a / c * (1.0 + kPi / 2.0) + 18.0 / 44100.0;
    const auto capacity = static_cast<std::size_t>(std::ceil(longest * sampleRate)) + 4;
    if (st.ring.size() != capacity) {
      st.ring.assign(capacity, 0.0f);
      st.write = 0;
      st.primed = false;
    }
    const double elevation = std::asin(std::clamp(sy, -1.0, 1.0)) / kRad; // degrees
    double target[2][6];
    for (int e = 0; e < 2; ++e) {
      const double side = e == 0 ? -1.0 : 1.0;
      // Incidence: the angle between the source and this ear's axis.
      const double gamma = std::acos(std::clamp(side * sx, -1.0, 1.0));
      target[e][0] = gamma < kPi / 2.0 ? a / c * (1.0 - std::cos(gamma))
                                       : a / c * (1.0 + gamma - kPi / 2.0);
      // Azimuth toward this ear, degrees, 0 straight ahead.
      const double azimuth = std::atan2(side * sx, sz) / kRad;
      for (int k = 0; k < 5; ++k) {
        const double samples44k = pinnaA[k] * std::cos(0.5 * azimuth * kRad) *
                                      std::sin(pinnaD[k] * (90.0 - elevation) * kRad) +
                                  pinnaB[k];
        target[e][k + 1] = target[e][0] + std::max(0.0, samples44k) / 44100.0;
      }
      // Head shadow H(s) = (beta + alpha s) / (beta + s), beta = 2c/a, by the
      // bilinear transform.
      const double alpha = (1.0 + alphaMin / 2.0) +
                           (1.0 - alphaMin / 2.0) * std::cos(gamma / kRad / thetaMin * kPi);
      const double beta = 2.0 * c / a;
      const double k2 = 2.0 * sampleRate;
      auto &h = st.ear[e];
      h.b0 = (beta + alpha * k2) / (beta + k2);
      h.b1 = (beta - alpha * k2) / (beta + k2);
      h.a1 = (beta - k2) / (beta + k2);
      if (!st.primed) std::copy(target[e], target[e] + 6, h.delay);
    }
    st.primed = true;
    const std::size_t size = st.ring.size();
    const auto read = [&](double delaySamples) {
      delaySamples = std::clamp(delaySamples, 0.0, double(size - 2));
      const auto whole = static_cast<std::size_t>(delaySamples);
      const double frac = delaySamples - double(whole);
      const std::size_t i0 = (st.write + size - whole) % size;
      const std::size_t i1 = i0 == 0 ? size - 1 : i0 - 1;
      return double(st.ring[i0]) + (double(st.ring[i1]) - st.ring[i0]) * frac;
    };
    const std::size_t frames = in.samples.size();
    for (std::size_t i = 0; i < frames; ++i) {
      st.ring[st.write] = std::isfinite(in.samples[i]) ? in.samples[i] : 0.0f;
      const double t = frames > 1 ? double(i + 1) / double(frames) : 1.0;
      for (int e = 0; e < 2; ++e) {
        auto &h = st.ear[e];
        double v = 0.0;
        for (int k = 0; k < 6; ++k) {
          const double delay = (h.delay[k] + (target[e][k] - h.delay[k]) * t) * sampleRate;
          v += (k == 0 ? 1.0 : rho[k - 1]) * read(delay);
        }
        const double y = h.b0 * v + h.b1 * h.x1 - h.a1 * h.y1;
        h.x1 = v;
        h.y1 = std::isfinite(y) ? y : 0.0;
        voice.block.samples[2 * i + e] = static_cast<float>(h.y1 * distGain);
      }
      st.write = (st.write + 1) % size;
    }
    for (int e = 0; e < 2; ++e) std::copy(target[e], target[e] + 6, st.ear[e].delay);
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

  static float renderCompressor(Voice &voice, const NodeParams &p, double sampleRate) {
    const double knee = std::max(0.0, double(p.knee));
    const double slope = 1.0 / std::max(1.0, double(p.ratio)) - 1.0;
    // §16.4.11 defines these times for a ten-decibel change in gain.
    const auto dbPerFrame = [sampleRate](float seconds) {
      return seconds > 0.0f ? 10.0 / (seconds * sampleRate)
                            : std::numeric_limits<double>::infinity();
    };
    const double attack = dbPerFrame(p.attack);
    const double release = dbPerFrame(p.release);
    auto &out = voice.block;
    const std::size_t channels = out.channels;
    bool hasSignal = false;
    for (std::size_t i = 0; i < out.samples.size(); i += channels) {
      double level = 0.0;
      for (std::size_t c = 0; c < channels; ++c)
        level = std::max(level, std::abs(double(out.samples[i + c])));
      double targetDb = 0.0;
      if (level > 0.0) {
        hasSignal = true;
        const double over = std::max(0.0, 20.0 * std::log10(level) - p.threshold);
        // A quadratic knee begins at threshold and meets the ratio line
        // with the same slope at threshold + knee.
        targetDb = slope * (over < knee ? over * over / (2.0 * knee) : over - 0.5 * knee);
      }
      voice.gainDb += std::clamp(targetDb - voice.gainDb, -attack, release);
      const double gain = p.gain * std::pow(10.0, voice.gainDb / 20.0);
      for (std::size_t c = 0; c < channels; ++c)
        out.samples[i + c] = static_cast<float>(out.samples[i + c] * gain);
    }
    return hasSignal ? static_cast<float>(voice.gainDb) : 0.0f;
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
      out.providedFrames = pull.frames;
      const bool custom = p.waveform == Waveform::Custom;
      const bool sine = p.waveform == Waveform::Sine;
      const double phaseStep = std::abs(inc);
      const auto audible = audibleHarmonics(n.harmonics, phaseStep);
      const auto *table = custom || sine ? nullptr : &builtinWaveSamples(voice, p.waveform, phaseStep);
      for (float &sample : out.samples) {
        double value = 0.0;
        if (custom) value = customSample(audible, voice.phase);
        else if (table) value = tableSample(*table, voice.phase);
        else if (phaseStep <= kPi) value = std::sin(voice.phase);
        sample = static_cast<float>(value * p.gain);
        voice.phase += inc;
        if (voice.phase >= kTwoPi || voice.phase < 0.0) {
          voice.phase = std::fmod(voice.phase, kTwoPi);
          if (voice.phase < 0.0) voice.phase += kTwoPi;
        }
      }
      return;
    }
    case NodeKind::Buffer: {
      const int sourceChannels = std::max(1, p.sampleChannels);
      const int channels = clampChannels(sourceChannels);
      out.clear(pull.frames, channels);
      const auto &src = p.samples;
      const std::size_t sourceFrames = src.size() / sourceChannels;
      if (n.playState != 1 || sourceFrames == 0 || p.sampleRate <= 0.0f) return;
      const double step = n.rate * p.sampleRate * pull.pitch / pull.sampleRate;
      if (!std::isfinite(step)) return;
      const double length = static_cast<double>(sourceFrames);
      // A start at or past the buffer end loops the final playable sample.
      const bool loopAtEnd = p.loop && double(p.loopStart) * p.sampleRate >= length;
      double lo = loopAtEnd ? length - 1.0 : 0.0, hi = length;
      if (p.loop) {
        const double start = std::max(0.0, double(p.loopStart)) * p.sampleRate;
        const double end = p.loopEnd > 0.0f ? double(p.loopEnd) * p.sampleRate : length;
        if (start < end && start < length) {
          lo = start;
          hi = std::min(end, length);
        }
      }
      const bool oneShot = p.stopAtEnd && !p.loop;
      if (n.bufferClock && n.bufferClock != voice.observedBufferClock) {
        const double elapsed = *n.bufferClock;
        // Keep the cursor (including Doppler phase) when the audio and scene
        // clocks agree to the nearest output sample.
        if (!voice.observedBufferClock || std::abs(elapsed - voice.renderedTo) > 0.5 / pull.sampleRate) {
          const double frame = elapsed * n.rate * p.sampleRate;
          voice.cursor = oneShot ? std::min(frame, length)
                                 : std::isfinite(frame) ? std::fmod(frame, length) : 0.0;
        }
        voice.observedBufferClock = n.bufferClock;
        voice.renderedTo = elapsed;
      }
      if (voice.observedBufferClock)
        voice.renderedTo += double(pull.frames) / pull.sampleRate;
      if (std::isnan(voice.cursor))
        voice.cursor = oneShot && step < 0.0 ? length - 1.0 : p.bufferStartFrame;
      if (!oneShot && !(voice.cursor >= 0.0 && voice.cursor < length))
        voice.cursor = step < 0.0 ? std::max(lo, hi - 1.0) : lo;
      for (std::size_t frame = 0; frame < out.samples.size(); frame += channels) {
        if (oneShot && (voice.cursor < 0.0 || voice.cursor >= length)) break;
        ++out.providedFrames;
        const auto i = std::min(static_cast<std::size_t>(voice.cursor), sourceFrames - 1);
        const auto next = (loopAtEnd || oneShot) && i == sourceFrames - 1 ? i : (i + 1) % sourceFrames;
        const double frac = voice.cursor - static_cast<double>(i);
        for (int channel = 0; channel < channels; ++channel) {
          const auto plane = channel * sourceFrames;
          const auto a = src[plane + i];
          const auto b = src[plane + next];
          out.samples[frame + channel] = static_cast<float>(p.gain * (a + (b - a) * frac));
        }
        voice.cursor += step;
        if (oneShot) continue;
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
      if (!p.input) {
        n.measurements.channelCount = 0;
        return;
      }
      if (!p.enabled || n.timeState != 1) return;
      // A live input cannot be read ahead, so a panner's Doppler pitch does
      // not apply to it.
      if (n.liveAt != renderPass) {
        n.liveAt = renderPass;
        n.live.clear();
        const int channels = p.input(pull.frames, pull.sampleRate, n.live);
        n.liveChannels = clampChannels(channels);
        n.measurements.channelCount = n.liveChannels;
        n.live.resize(static_cast<std::size_t>(pull.frames) * n.liveChannels, 0.0f);
      }
      out.clear(pull.frames, n.liveChannels);
      out.providedFrames = pull.frames;
      for (std::size_t i = 0; i < out.samples.size(); ++i)
        out.samples[i] = std::isfinite(n.live[i]) ? n.live[i] * p.gain : 0.0f;
      return;
    }
    case NodeKind::Panner:
      renderPanner(n, voice, pull);
      return;
    case NodeKind::ChannelMerger:
      // §16.3.1: a disabled merger passes its inputs through unmodified, mixed
      // as any node mixes them; enabled but not active renders silence.
      if (!p.enabled) {
        out = sumInputs(n, pull);
        return;
      }
      mergeChannels(n, out, pull, p.gain);
      if (n.timeState != 1) out.clear(pull.frames, out.channels);
      return;
    case NodeKind::Destination:
      if (p.maxChannelCount == 0) {
        n.measurements.channelCount = 0;
        out.clear(pull.frames, 1);
        return;
      }
      out = sumInputs(n, pull, 0, p.maxChannelCount);
      n.measurements.channelCount = std::min(n.measurements.channelCount, out.channels);
      break;
    default:
      out = sumInputs(n, pull);
      break;
    }

    // §16.4.1: timing and gain apply to analysis. The bus passes through.
    if (n.kind == NodeKind::Analyser) {
      if (p.enabled && n.timeState == 1) analyse(n, voice);
      return;
    }

    if (!p.enabled) {
      // A disabled destination renders silence; a disabled processor passes
      // its input through.
      if (n.kind == NodeKind::Destination) out.clear(pull.frames, out.channels);
      if (n.kind == NodeKind::Compressor) {
        n.measurements.reduction = 0.0f;
        voice.gainDb = 0.0;
      }
      return;
    }
    if (hasProcessingTail(n.kind)) {
      renderWithTail(n, voice, pull);
    } else if (n.timeState == 1) {
      processBlock(n, voice, pull);
    } else {
      out.clear(pull.frames, out.channels);
    }
  }

  static bool hasProcessingTail(NodeKind kind) {
    return kind == NodeKind::Biquad || kind == NodeKind::Delay ||
           kind == NodeKind::Compressor || kind == NodeKind::WaveShaper ||
           kind == NodeKind::Convolver;
  }

  static double tailDuration(float seconds) {
    return std::isfinite(seconds) && seconds > 0.0f ? double(seconds) : 0.0;
  }

  void renderWithTail(Node &n, Voice &voice, const Pull &pull) {
    AudioBlock &out = voice.block;
    if (n.timeState == 2) {
      out.clear(pull.frames, out.channels);
      if (n.kind == NodeKind::Compressor) n.measurements.reduction = 0.0f;
      return;
    }

    if (voice.tailRate != pull.sampleRate) {
      if (voice.tailRate > 0.0) voice.tailFrames *= pull.sampleRate / voice.tailRate;
      voice.tailRate = pull.sampleRate;
    }
    if (n.timeState == 0) {
      out.clear(pull.frames, out.channels);
      if (voice.stopEpoch != n.stopEpoch) {
        voice.stopEpoch = n.stopEpoch;
        const double stopFrames = n.stopTail * pull.sampleRate;
        voice.tailFrames = voice.upstreamEnded ? std::min(voice.tailFrames, stopFrames) : stopFrames;
      }
    } else {
      if (out.providedFrames > 0)
        voice.tailFrames = tailDuration(n.params.tailTime) * pull.sampleRate;
      voice.upstreamEnded = out.providedFrames < pull.frames;
    }

    // The tail follows the last input frame, even when a finite source
    // finishes partway through this pull.
    const int inputFrames = out.providedFrames;
    const int tailFrames = static_cast<int>(
        std::min(double(pull.frames - inputFrames), std::ceil(voice.tailFrames)));
    Pull processing = pull;
    processing.frames = inputFrames + tailFrames;
    if (processing.frames > 0) {
      const auto outputSize = out.samples.size();
      out.samples.resize(std::size_t(processing.frames) * out.channels);
      processBlock(n, voice, processing);
      out.samples.resize(outputSize, 0.0f);
    }
    out.providedFrames = processing.frames;
    voice.tailFrames = std::max(0.0, voice.tailFrames - tailFrames);
    if (inputFrames < pull.frames && voice.tailFrames == 0.0) {
      voice.clearProcessorHistory();
      if (n.kind == NodeKind::Compressor && processing.frames == 0)
        n.measurements.reduction = 0.0f;
    }
  }

  void processBlock(Node &n, Voice &voice, const Pull &pull) {
    const NodeParams &p = n.params;
    AudioBlock &out = voice.block;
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
    case NodeKind::Convolver:
      if (p.impulseResponse.empty())
        std::fill(out.samples.begin(), out.samples.end(), 0.0f);
      else
        convolve(voice, n, pull.sampleRate);
      break;
    case NodeKind::Biquad: {
      const auto c = computeBiquad(p.filterType, p.frequency, p.q, p.detune, p.gain, pull.sampleRate);
      if (voice.biquad.size() != static_cast<std::size_t>(out.channels))
        voice.biquad.assign(out.channels, BiquadHistory{});
      for (std::size_t i = 0; i < out.samples.size(); ++i) {
        auto &h = voice.biquad[i % out.channels];
        const double x = out.samples[i];
        double y = c.b0 * x + c.b1 * h.x1 + c.b2 * h.x2 - c.a1 * h.y1 - c.a2 * h.y2;
        if (!std::isfinite(y) || std::abs(y) > std::numeric_limits<float>::max()) {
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
        out.samples[i] = static_cast<float>(y);
      }
      break;
    }
    case NodeKind::Delay:
      renderDelay(voice, p, pull.sampleRate);
      applyGain(out, p.gain);
      break;
    case NodeKind::Compressor:
      n.measurements.reduction = renderCompressor(voice, p, pull.sampleRate);
      break;
    case NodeKind::WaveShaper: {
      if (p.curve.empty()) {
        applyGain(out, p.gain);
        break;
      }
      if (p.oversample > 1 && !n.oversampleFilter.empty()) {
        oversampleShape(n, voice);
        break;
      }
      for (float &sample : out.samples) {
        if (std::isnan(sample)) continue;
        sample = static_cast<float>(p.gain * shape(p.curve, sample));
      }
      break;
    }
    default:
      break;
    }
  }

  // Transfer curve lookup: x in [-1, 1] maps to index (N-1)/2 * (x+1) with
  // linear interpolation; out-of-range x clamps to the end values.
  static double shape(const std::vector<float> &curve, double x) {
    const auto last = curve.size() - 1;
    const double pos = 0.5 * static_cast<double>(last) * (std::clamp(x, -1.0, 1.0) + 1.0);
    const auto first = static_cast<std::size_t>(pos);
    const auto next = std::min(first + 1, last);
    const double frac = pos - static_cast<double>(first);
    return curve[first] + (curve[next] - curve[first]) * frac;
  }

  // Oversampled shaping: interpolate by L (zero-stuff and a windowed-sinc
  // low-pass, run polyphase), shape at the high rate, low-pass with the same
  // filter and keep every L-th sample. The filters add (N-1)/L input samples
  // of latency, 31.75 for both factors.
  static void oversampleShape(const Node &n, Voice &voice) {
    const NodeParams &p = n.params;
    const auto &h = n.oversampleFilter;
    const int factor = p.oversample;
    const std::size_t taps = h.size();
    const std::size_t phaseTaps = taps / factor;
    auto &block = voice.block;
    auto &st = voice.oversample;
    const int channels = block.channels;
    if (st.factor != factor || st.channels != channels) {
      st = {};
      st.factor = factor;
      st.channels = channels;
      st.up.assign(phaseTaps * channels, 0.0f);
      st.down.assign(2 * taps * channels, 0.0f);
    }
    const std::size_t frames = block.samples.size() / channels;
    for (std::size_t f = 0; f < frames; ++f) {
      for (int c = 0; c < channels; ++c) {
        float *up = &st.up[c * phaseTaps];
        float *down = &st.down[c * 2 * taps];
        const float x = block.samples[f * channels + c];
        up[st.upWrite] = std::isnan(x) ? 0.0f : x;
        std::size_t downWrite = st.downWrite;
        double y = 0.0;
        for (int phase = 0; phase < factor; ++phase) {
          // Interpolated sample: taps phase, phase+L, ... against x[n], x[n-1], ...
          double u = 0.0;
          std::size_t pos = st.upWrite;
          for (std::size_t j = 0; j < phaseTaps; ++j) {
            u += h[phase + j * factor] * factor * up[pos];
            pos = pos == 0 ? phaseTaps - 1 : pos - 1;
          }
          const auto shaped = static_cast<float>(shape(p.curve, u));
          down[downWrite] = shaped;
          down[downWrite + taps] = shaped;
          if (phase == factor - 1) {
            // The newest shaped sample sits at downWrite; the doubled ring
            // keeps the last `taps` contiguous.
            const float *window = &down[downWrite + 1];
            for (std::size_t k = 0; k < taps; ++k) y += h[taps - 1 - k] * window[k];
          }
          downWrite = (downWrite + 1) % taps;
        }
        block.samples[f * channels + c] = static_cast<float>(p.gain * y);
      }
      st.upWrite = (st.upWrite + 1) % phaseTaps;
      st.downWrite = (st.downWrite + factor) % taps;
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

  bool startRenderBlock(int frames, float sampleRate) {
    if (frames <= 0 || !std::isfinite(sampleRate) || sampleRate <= 0.0f) return false;
    ++renderPass;
    return true;
  }

  void render(NodeHandle destination, int frames, float sampleRate, int channels,
              std::vector<float> &out) {
    const bool started = startRenderBlock(frames, sampleRate);
    renderDestination(destination, frames, sampleRate, channels, started, out);
  }

  void renderDestination(NodeHandle destination, int frames, float sampleRate, int channels,
                         bool started, std::vector<float> &out) {
    AudioBlock output;
    output.clear(std::max(0, frames), channels);
    if (started) {
      if (const auto *block = renderNode(destination, {frames, sampleRate})) {
        const Node &node = nodes.at(destination);
        const int capacity = node.kind == NodeKind::Destination ? node.params.maxChannelCount : channels;
        if (channels <= capacity) {
          mixInto(output, *block, ChannelInterpretation::Speakers);
        } else if (capacity > 0) {
          AudioBlock device;
          device.clear(frames, capacity);
          mixInto(device, *block, ChannelInterpretation::Speakers);
          mixInto(output, device, ChannelInterpretation::Discrete);
        }
      }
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
  if (kind == NodeKind::Destination)
    n.params.maxChannelCount = std::clamp(params.maxChannelCount, 0, kMaxAudioChannels);
  if (kind == NodeKind::Convolver) prepareImpulse(n);
  if (kind == NodeKind::WaveShaper) {
    n.params.oversample = params.oversample == 4 ? 4 : params.oversample == 2 ? 2 : 1;
    prepareOversample(n);
  }
  if (kind == NodeKind::Oscillator && params.waveform == Waveform::Custom)
    preparePeriodicWave(n);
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

void BuiltinDspBackend::clearInputs(NodeHandle dst) {
  const auto it = impl_->nodes.find(dst);
  if (it != impl_->nodes.end()) it->second.inputs.clear();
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
  case Param::MaxChannelCount:
    if (it->second.kind == NodeKind::Destination && std::isfinite(value)) {
      const int capacity = static_cast<int>(std::clamp(value, 0.0f, float(kMaxAudioChannels)));
      it->second.params.maxChannelCount = capacity;
      auto &reported = it->second.measurements.channelCount;
      if (reported >= 0 || capacity == 0) reported = std::clamp(reported, 0, capacity);
    }
    break;
  case Param::BiquadFilterType:
    if (it->second.kind == NodeKind::Biquad &&
        value >= static_cast<float>(FilterType::Lowpass) &&
        value <= static_cast<float>(FilterType::Allpass))
      it->second.params.filterType = static_cast<FilterType>(value);
    break;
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
  case Param::EllipsoidLocalDistance: it->second.params.ellipsoidLocalDistance = value; break;
  case Param::EllipsoidLocalCosine:   it->second.params.ellipsoidLocalCosine   = value; break;
  case Param::Hrtf:              it->second.params.hrtf = value != 0.0f; break;
  case Param::InterauralDistance: it->second.params.interauralDistance = value; break;
  case Param::TailTime:          it->second.params.tailTime            = value; break;
  case Param::Oversample: {
    const int factor = value == 4.0f ? 4 : value == 2.0f ? 2 : 1;
    if (factor != it->second.params.oversample) {
      it->second.params.oversample = factor;
      prepareOversample(it->second);
    }
    break;
  }
  case Param::PlaybackState: {
    const int st = value == 1.0f ? 1 : value == 2.0f ? 2 : 0;
    Node &n = it->second;
    if (st == 0 && n.timeState != 0) {
      ++n.stopEpoch;
      n.stopTail = Impl::tailDuration(n.params.tailTime);
    }
    if (st != 0 && n.timeState == 0)
      for (auto &[path, voice] : n.voices) {
        voice.tailFrames = 0.0;
        voice.upstreamEnded = false;
        voice.stopEpoch = n.stopEpoch;
        if (Impl::hasProcessingTail(n.kind)) voice.clearProcessorHistory();
      }
    if (st == 0 && n.kind == NodeKind::Buffer) {
      n.params.bufferStartFrame = 0.0;
      n.bufferClock.reset();
      for (auto &[path, voice] : n.voices) {
        voice.cursor = std::numeric_limits<double>::quiet_NaN();
        voice.observedBufferClock.reset();
      }
    }
    if (st == 0 && n.kind == NodeKind::Oscillator)
      for (auto &[path, voice] : n.voices) voice.phase = 0.0;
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
  case Param::ChannelCount:
    if (std::isfinite(value))
      it->second.params.channelCount =
          clampChannels(static_cast<int>(std::clamp(value, 1.0f, float(kMaxAudioChannels))));
    break;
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
    // An index outside the bus selects a missing channel: silence.
    it->second.params.channelSelection =
        std::isfinite(value) && value >= 0.0f && value < float(kMaxAudioChannels)
            ? static_cast<int>(value) : -1;
    break;
  case Param::DistanceModel:
    if (value == static_cast<float>(DistanceModel::Linear))
      it->second.params.distanceModel = DistanceModel::Linear;
    else if (value == static_cast<float>(DistanceModel::Exponential))
      it->second.params.distanceModel = DistanceModel::Exponential;
    else if (value == static_cast<float>(DistanceModel::Ellipsoid))
      it->second.params.distanceModel = DistanceModel::Ellipsoid;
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
  preparePeriodicWave(n);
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

void BuiltinDspBackend::setWaveShaperCurve(NodeHandle node, const std::vector<float> &curve) {
  const auto it = impl_->nodes.find(node);
  if (it == impl_->nodes.end() || it->second.kind != NodeKind::WaveShaper) return;
  Node &n = it->second;
  if (n.params.curve == curve) return;
  const bool bypassChanged = n.params.curve.empty() != curve.empty();
  n.params.curve = curve;
  if (bypassChanged)
    for (auto &[path, voice] : n.voices) voice.oversample = {};
}

void BuiltinDspBackend::setBufferClock(NodeHandle node, double elapsed) {
  const auto it = impl_->nodes.find(node);
  if (it == impl_->nodes.end() || it->second.kind != NodeKind::Buffer) return;
  if (std::isfinite(elapsed) && elapsed >= 0.0) it->second.bufferClock = elapsed;
}

void BuiltinDspBackend::setAudioInput(NodeHandle node, AudioInputCallback input) {
  const auto it = impl_->nodes.find(node);
  if (it == impl_->nodes.end() || it->second.kind != NodeKind::Stream) return;
  it->second.params.input = std::move(input);
  it->second.measurements.channelCount = 0;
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

void BuiltinDspBackend::renderChannels(NodeHandle destination, int frames, float sampleRate,
                                       int channels, std::vector<float> &out) {
  impl_->render(destination, frames, sampleRate, clampChannels(channels), out);
}

void BuiltinDspBackend::renderChannelsBatch(std::span<const NodeHandle> destinations,
                                            int frames, float sampleRate, int channels,
                                            std::vector<std::vector<float>> &out) {
  out.resize(destinations.size());
  if (destinations.empty()) return;
  const bool started = impl_->startRenderBlock(frames, sampleRate);
  channels = clampChannels(channels);
  for (std::size_t i = 0; i < destinations.size(); ++i)
    impl_->renderDestination(destinations[i], frames, sampleRate, channels, started, out[i]);
}

} // namespace x3d::runtime
