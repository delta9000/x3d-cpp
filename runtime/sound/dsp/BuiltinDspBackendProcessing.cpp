#include "BuiltinDspBackendDetail.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace x3d::runtime {

using namespace dsp_detail;

namespace {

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

void inverseFft(std::vector<std::complex<double>> &values) {
  for (auto &v : values) v = std::conj(v);
  fft(values);
  const double scale = 1.0 / static_cast<double>(values.size());
  for (auto &v : values) v = std::conj(v) * scale;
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
      c.input.assign(2 * b, 0.0);
      c.fdl.assign(partitions, std::vector<std::complex<double>>(2 * b));
      c.tail.assign(b, 0.0);
    }
  }
  const std::size_t headTaps = std::min(b, ir.size());
  const double gain = node.normalizeImpulse ? p.gain * node.impulseScale / sampleRate : p.gain;
  std::vector<std::complex<double>> work(partitions ? 2 * b : 0);
  const std::size_t frames = block.samples.size() / channels;
  for (std::size_t frame = 0; frame < frames;) {
    const auto count = std::min(frames - frame, b - state.fill);
    for (std::size_t channel = 0; channel < channels; ++channel) {
      auto &c = state.channels[channel];
      auto *input = c.input.data() + b + state.fill;
      auto *sum = c.tail.data() + state.fill;
      for (std::size_t i = 0; i < count; ++i)
        input[i] = block.samples[(frame + i) * channels + channel];

      // The overlap-save input already holds the previous B samples. Apply
      // four taps per pass over the outputs to reduce loads and stores,
      // keeping the tail first and the taps in order for every sample.
      std::size_t tap = 0;
      for (; tap + 4 <= headTaps; tap += 4) {
        const double h0 = ir[tap], h1 = ir[tap + 1], h2 = ir[tap + 2], h3 = ir[tap + 3];
        const auto *delayed = input - tap - 3;
        for (std::size_t i = 0; i < count; ++i)
          sum[i] = sum[i] + h0 * delayed[i + 3] + h1 * delayed[i + 2]
                          + h2 * delayed[i + 1] + h3 * delayed[i];
      }
      for (; tap < headTaps; ++tap) {
        const auto *delayed = input - tap;
        for (std::size_t i = 0; i < count; ++i)
          sum[i] += double(ir[tap]) * delayed[i];
      }
      for (std::size_t i = 0; i < count; ++i)
        block.samples[(frame + i) * channels + channel] = static_cast<float>(sum[i] * gain);
    }
    frame += count;
    state.fill += count;
    if (state.fill < b) continue;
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
      } else {
        std::fill(c.tail.begin(), c.tail.end(), 0.0);
      }
      std::copy(c.input.begin() + b, c.input.end(), c.input.begin());
    }
  }
}

constexpr double kMaxDelaySeconds = 180.0;

void renderDelay(Voice &voice, const NodeParams &p, double sampleRate) {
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

float renderCompressor(Voice &voice, const NodeParams &p, double sampleRate) {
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

// Transfer curve lookup: x in [-1, 1] maps to index (N-1)/2 * (x+1) with
// linear interpolation; out-of-range x clamps to the end values.
double shape(const std::vector<float> &curve, double x) {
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
void oversampleShape(const Node &n, Voice &voice) {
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

} // namespace

// Web Audio's equal-power scaling for a mono IR. The IR's rate is the
// render rate because the X3D buffer field carries samples without a rate.
// Also splits the IR into partitions of B taps and transforms partitions
// 1..P-1 once, so rendering costs O(B + L/B) per sample instead of O(L).
void dsp_detail::prepareImpulse(Node &node) {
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
void dsp_detail::prepareOversample(Node &node) {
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

void dsp_detail::applyGain(AudioBlock &out, float gain) {
  for (float &sample : out.samples) sample *= gain;
}

bool BuiltinDspBackend::Impl::hasProcessingTail(NodeKind kind) {
  return kind == NodeKind::Biquad || kind == NodeKind::Delay ||
         kind == NodeKind::Compressor || kind == NodeKind::WaveShaper ||
         kind == NodeKind::Convolver;
}

double BuiltinDspBackend::Impl::tailDuration(float seconds) {
  return std::isfinite(seconds) && seconds > 0.0f ? double(seconds) : 0.0;
}

double BuiltinDspBackend::Impl::framesAt(float seconds, double rate) {
  const double frames = seconds * rate, whole = std::round(frames);
  const double rounding = std::numeric_limits<float>::epsilon() * std::abs(frames);
  return std::abs(frames - whole) <= rounding ? whole : frames;
}

void BuiltinDspBackend::Impl::renderWithTail(Node &n, Voice &voice, const Pull &pull) {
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
      const double stopFrames = framesAt(static_cast<float>(n.stopTail), pull.sampleRate);
      voice.tailFrames = voice.upstreamEnded ? std::min(voice.tailFrames, stopFrames) : stopFrames;
    }
  } else {
    if (out.providedFrames > 0)
      voice.tailFrames = framesAt(static_cast<float>(tailDuration(n.params.tailTime)), pull.sampleRate);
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

void BuiltinDspBackend::Impl::processBlock(Node &n, Voice &voice, const Pull &pull) {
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

} // namespace x3d::runtime
