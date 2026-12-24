#include "BuiltinDspBackendDetail.hpp"
#include "PeriodicWaveCoefficients.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <span>
#include <utility>

namespace x3d::runtime {

using namespace dsp_detail;

// Effective frequency after applying detune in cents: f * 2^(detune/1200).
double dsp_detail::detuned(double freqHz, double detuneCents) {
  return freqHz * std::pow(2.0, detuneCents / 1200.0);
}

namespace {

inline double customSample(std::span<const PeriodicHarmonic> harmonics, double phase) {
  double sample = 0.0;
  for (const auto &harmonic : harmonics) {
    const double angle = static_cast<double>(harmonic.index) * phase;
    sample += harmonic.cosine * std::cos(angle) + harmonic.sine * std::sin(angle);
  }
  return sample;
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

// Web Audio requires support for 8192 coefficients. Later ones are inaudible for
// any tone above 3 Hz at 48 kHz, and are ignored.
constexpr std::size_t kCoefficientCount = 8192;

// A custom wave with more harmonics than this plays from a table.
constexpr std::size_t kDirectHarmonics = 64;

struct BuiltinPeriodicWave {
  std::vector<PeriodicHarmonic> harmonics;
  double peak;
};

BuiltinPeriodicWave buildBuiltinWave(Waveform waveform) {
  std::vector<PeriodicHarmonic> harmonics;
  // Web Audio §1.28.6 defines odd functions using sine coefficients.
  for (std::size_t k = 1; k < kCoefficientCount; ++k) {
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

// One period of the harmonics divided by `peak`, kept until their number changes.
const std::vector<float> &waveSamples(Voice &voice, Waveform waveform,
                                      std::span<const PeriodicHarmonic> audible, double peak) {
  auto &table = voice.oscillatorTable;
  if (table.waveform == waveform && table.terms == audible.size()) return table.samples;

  table.waveform = waveform;
  table.terms = audible.size();
  table.samples.clear();
  if (!audible.empty()) {
    const auto grid = periodicGrid(audible);
    table.samples.reserve(grid.size());
    for (const auto &sample : grid) table.samples.push_back(static_cast<float>(sample.real() / peak));
  }
  return table.samples;
}

const std::vector<float> &builtinWaveSamples(Voice &voice, Waveform waveform, double phaseStep) {
  static const std::array waves{buildBuiltinWave(Waveform::Square), buildBuiltinWave(Waveform::Sawtooth),
                                buildBuiltinWave(Waveform::Triangle)};
  const auto &wave = waves[waveform == Waveform::Square ? 0 : waveform == Waveform::Sawtooth ? 1 : 2];
  return waveSamples(voice, waveform, audibleHarmonics(wave.harmonics, phaseStep), wave.peak);
}

// A Catmull-Rom cubic through the four nearest entries. It holds the highest
// harmonic of the grid within 1%, where a straight line loses up to 8%.
double tableSample(const std::vector<float> &table, double phase) {
  if (table.empty()) return 0.0;
  const double position = phase * (static_cast<double>(table.size()) / kTwoPi);
  const auto left = static_cast<std::size_t>(position);
  const auto mask = table.size() - 1;
  const double t = position - static_cast<double>(left);
  const double a = table[(left + mask) & mask], b = table[left & mask];
  const double c = table[(left + 1) & mask], d = table[(left + 2) & mask];
  return b + 0.5 * t * (c - a + t * (2.0 * a - 5.0 * b + 4.0 * c - d + t * (3.0 * (b - c) + d - a)));
}

} // namespace

// §16.4.16: positive harmonic indices carry cosine and sine coefficients.
// A missing array contributes zeros; the DC term is ignored.
void dsp_detail::preparePeriodicWave(Node &node) {
  auto &harmonics = node.harmonics;
  harmonics.clear();
  if (node.params.waveform != Waveform::Custom) return;
  const auto &real = node.params.optionsReal;
  const auto &imag = node.params.optionsImag;
  if (!validPeriodicWaveLengths(real.size(), imag.size())) return;
  const auto terms = std::min(std::max(real.size(), imag.size()), kCoefficientCount);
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

void BuiltinDspBackend::Impl::renderOscillator(Node &n, Voice &voice, const Pull &pull) {
  const NodeParams &p = n.params;
  AudioBlock &out = voice.block;
  out.clear(pull.frames, 1);
  if (!p.enabled || n.timeState != 1) return;
  const double inc = kTwoPi * detuned(p.frequency, p.detune) * pull.pitch / pull.sampleRate;
  if (!std::isfinite(inc)) return;
  out.providedFrames = pull.frames;
  const bool custom = p.waveform == Waveform::Custom;
  const bool sine = p.waveform == Waveform::Sine;
  const double phaseStep = std::abs(inc);
  const auto audible = audibleHarmonics(n.harmonics, phaseStep);
  const std::vector<float> *table = nullptr;
  if (custom && audible.size() > kDirectHarmonics)
    table = &waveSamples(voice, Waveform::Custom, audible, 1.0); // already scaled to a peak of 1
  else if (!custom && !sine)
    table = &builtinWaveSamples(voice, p.waveform, phaseStep);
  for (float &sample : out.samples) {
    double value = 0.0;
    if (table) value = tableSample(*table, voice.phase);
    else if (custom) value = customSample(audible, voice.phase);
    else if (phaseStep <= kPi) value = std::sin(voice.phase);
    sample = static_cast<float>(value * p.gain);
    voice.phase += inc;
    if (voice.phase >= kTwoPi || voice.phase < 0.0) {
      voice.phase = std::fmod(voice.phase, kTwoPi);
      if (voice.phase < 0.0) voice.phase += kTwoPi;
    }
  }
}

namespace {

// How far a Buffer may drift from the scene clock before it jumps to it. A
// host renders ahead of the scene by up to its device queue, but sound that
// falls behind is a pull it skipped.
constexpr double kMostAhead = 0.25, kMostBehind = 0.05;

// Frame `at` of a track, through a window read in the direction of play.
const float *trackFrame(const PcmTrack &track, Voice &voice, std::size_t at, bool backwards) {
  constexpr std::size_t kWindow = 1024;
  const auto channels = static_cast<std::size_t>(track.channels);
  if (at < voice.windowStart || (at - voice.windowStart) * channels >= voice.window.size()) {
    // The neighbour to interpolate with is the next frame either way.
    const std::size_t start = !backwards ? at : at < kWindow - 2 ? 0 : at - (kWindow - 2);
    const std::size_t count = std::min(kWindow, track.frames - start);
    voice.window.assign(count * channels, 0.0f);
    voice.windowStart = start;
    track.read(start, count, voice.window.data());
  }
  return voice.window.data() + (at - voice.windowStart) * channels;
}

} // namespace

void BuiltinDspBackend::Impl::renderBuffer(Node &n, Voice &voice, const Pull &pull) {
  const NodeParams &p = n.params;
  AudioBlock &out = voice.block;
  const int sourceChannels = std::max(1, p.track ? p.track.channels : p.sampleChannels);
  const int channels = clampChannels(sourceChannels);
  out.clear(pull.frames, channels);
  const auto &src = p.samples;
  const std::size_t sourceFrames = p.track ? p.track.frames : src.size() / sourceChannels;
  if (n.playState != 1 || sourceFrames == 0 || p.sampleRate <= 0.0f) return;
  const double step = n.rate * p.sampleRate * pull.pitch / pull.sampleRate;
  if (!std::isfinite(step)) return;
  const double length = static_cast<double>(sourceFrames);
  // A start at or past the buffer end loops the final playable sample.
  const bool loopAtEnd = p.loop && framesAt(p.loopStart, p.sampleRate) >= length;
  double lo = loopAtEnd ? length - 1.0 : 0.0, hi = length;
  if (p.loop) {
    const double start = framesAt(std::max(0.0f, p.loopStart), p.sampleRate);
    const double end = p.loopEnd > 0.0f ? framesAt(p.loopEnd, p.sampleRate) : length;
    if (start < end && start < length) {
      lo = start;
      hi = std::min(end, length);
    }
  }
  const bool oneShot = p.stopAtEnd && !p.loop;
  if (n.bufferClock && n.bufferClock != voice.observedBufferClock) {
    const double elapsed = *n.bufferClock;
    // A cursor that goes on keeps its Doppler phase.
    const double ahead = voice.renderedTo - elapsed;
    const bool restarted = !voice.observedBufferClock || elapsed < *voice.observedBufferClock;
    if (restarted || ahead > kMostAhead || ahead < -kMostBehind) {
      double frame = elapsed * n.rate * p.sampleRate;
      if (!oneShot) frame = std::isfinite(frame) ? std::fmod(frame, length) : 0.0;
      // Played backwards, it starts at the last frame.
      if (n.rate < 0.0) frame += length - 1.0;
      voice.cursor = oneShot ? std::clamp(frame, -1.0, length) : frame;
      voice.renderedTo = elapsed;
    }
    voice.observedBufferClock = n.bufferClock;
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
      float a, b;
      if (p.track) {
        // Copied first: reading the second frame can move the window.
        a = trackFrame(p.track, voice, i, step < 0.0)[channel];
        b = frac == 0.0 ? a : trackFrame(p.track, voice, next, step < 0.0)[channel];
      } else {
        const auto plane = channel * sourceFrames;
        a = src[plane + i];
        b = src[plane + next];
      }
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
}

void BuiltinDspBackend::Impl::renderStream(Node &n, Voice &voice, const Pull &pull) {
  const NodeParams &p = n.params;
  AudioBlock &out = voice.block;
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
    const int channels = p.input(pull.frames, static_cast<float>(pull.sampleRate), n.live);
    n.liveChannels = clampChannels(channels);
    n.measurements.channelCount = n.liveChannels;
    n.live.resize(static_cast<std::size_t>(pull.frames) * n.liveChannels, 0.0f);
  }
  out.clear(pull.frames, n.liveChannels);
  out.providedFrames = pull.frames;
  for (std::size_t i = 0; i < out.samples.size(); ++i)
    out.samples[i] = std::isfinite(n.live[i]) ? n.live[i] * p.gain : 0.0f;
}

void BuiltinDspBackend::setWaveform(NodeHandle node, const NodeParams &params) {
  auto it = impl_->nodes.find(node);
  if (it == impl_->nodes.end() || it->second.kind != NodeKind::Oscillator) return;
  Node &n = it->second;
  n.params.waveform = params.waveform;
  n.params.optionsReal = params.optionsReal;
  n.params.optionsImag = params.optionsImag;
  preparePeriodicWave(n);
  for (auto &[path, voice] : n.voices) voice.oscillatorTable = {};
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

} // namespace x3d::runtime
