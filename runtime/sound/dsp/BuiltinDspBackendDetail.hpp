#ifndef X3D_RUNTIME_BUILTIN_DSP_BACKEND_DETAIL_HPP
#define X3D_RUNTIME_BUILTIN_DSP_BACKEND_DETAIL_HPP

#include "BuiltinDspBackend.hpp"

#include <algorithm>
#include <complex>
#include <cstdint>
#include <limits>
#include <optional>
#include <unordered_map>
#include <vector>

namespace x3d::runtime {

namespace dsp_detail {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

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

struct BiquadHistory {
  double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
};

// The last `capacity` frames of a signal. The ring grows as frames arrive, so
// a scene that asks for a long history costs no more than what it has played.
struct SampleHistory {
  AudioBlock ring;
  std::size_t capacity = 0;
  std::size_t write = 0;

  std::size_t size() const { return ring.samples.size() / static_cast<std::size_t>(ring.channels); }

  /// Make room for `frames` more. A new capacity or width starts afresh.
  void reserve(std::size_t frames, std::size_t wanted, int channels) {
    if (ring.channels != channels || capacity != wanted) {
      ring.channels = channels;
      ring.samples.clear();
      capacity = wanted;
      write = 0;
    }
    // Below its capacity the ring has not wrapped: frames from `write` on are zero.
    if (size() < capacity && size() <= write + frames)
      ring.samples.resize(std::min(capacity, std::max(write + frames + 1, 2 * size())) * channels, 0.0f);
  }

  /// The sample `age` frames before the one at `write`, zero if none has arrived.
  float at(std::size_t age, std::size_t channel) const {
    const auto frames = size();
    if (age >= frames) return 0.0f;
    return ring.samples[(write >= age ? write - age : write + frames - age) * ring.channels + channel];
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
  std::vector<double> input;                          // previous + current block
  std::vector<std::vector<std::complex<double>>> fdl; // input spectra, ring
  std::vector<double> tail;                           // tail output for this block
  std::size_t fdlWrite = 0;
};

struct ConvolverState {
  std::size_t partition = 0;
  std::size_t fill = 0; // samples of the current block received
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
  std::vector<float> window; // interleaved frames of a PcmTrack around the cursor
  std::size_t windowStart = 0;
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

int clampChannels(int channels);
/// Add `in` to `out`, converted to its width (Web Audio up-mix and down-mix).
void mixInto(AudioBlock &out, const AudioBlock &in, ChannelInterpretation interpretation);
double detuned(double freqHz, double detuneCents);
void applyGain(AudioBlock &out, float gain);
void fft(std::vector<std::complex<double>> &values);
void preparePeriodicWave(Node &node);
void prepareImpulse(Node &node);
void prepareOversample(Node &node);
void analyse(Node &node, Voice &voice);

} // namespace dsp_detail

struct BuiltinDspBackend::Impl {
  using AudioBlock = dsp_detail::AudioBlock;
  using Node = dsp_detail::Node;
  using Voice = dsp_detail::Voice;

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

  static int mixWidth(const NodeParams &p, int widest);
  AudioBlock sumInputs(Node &n, const Pull &pull, int width = 0, int maxWidth = kMaxAudioChannels);
  void mergeChannels(Node &n, AudioBlock &out, const Pull &pull, float gain);

  static void renderOscillator(Node &n, Voice &voice, const Pull &pull);
  static void renderBuffer(Node &n, Voice &voice, const Pull &pull);
  void renderStream(Node &n, Voice &voice, const Pull &pull);
  void renderPanner(Node &n, Voice &voice, Pull pull);

  static bool hasProcessingTail(NodeKind kind);
  static double tailDuration(float seconds);
  /// `seconds` as frames at `rate`. A single-precision time lies slightly off the
  /// whole frame its author meant, so a result within that rounding is the frame.
  static double framesAt(float seconds, double rate);
  void renderWithTail(Node &n, Voice &voice, const Pull &pull);
  void processBlock(Node &n, Voice &voice, const Pull &pull);

  void renderSamples(Node &n, Voice &voice, const Pull &pull);
  const AudioBlock *renderNode(NodeHandle h, const Pull &pull);
  bool startRenderBlock(int frames, float sampleRate);
  void render(NodeHandle destination, int frames, float sampleRate, int channels,
              std::vector<float> &out);
  void renderDestination(NodeHandle destination, int frames, float sampleRate, int channels,
                         bool started, std::vector<float> &out);
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_BUILTIN_DSP_BACKEND_DETAIL_HPP
