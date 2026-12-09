// ISO/IEC 19775-1 §16 audio graph interface. See ADR-0026.
// DSP implementation and engine types remain private to each backend.
// Panners receive positions rather than channel gains so each backend chooses
// its attenuation model. Decoded PCM is supplied at Buffer creation; playback
// state and rate are updated separately. See ADR-0050.
#ifndef X3D_RUNTIME_AUDIO_BACKEND_HPP
#define X3D_RUNTIME_AUDIO_BACKEND_HPP

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <vector>

namespace x3d::runtime {

/**
 * @brief Opaque handle a backend returns from createNode() to identify one §16
 *        audio-graph node. Zero is the invalid handle.
 * @details The runtime never interprets the bits; it only passes a handle back
 *          to the same backend that minted it (to connect()/setParam()/render()).
 */
using NodeHandle = std::uint64_t;

inline constexpr NodeHandle kInvalidNodeHandle = 0;

/** @brief The widest audio bus: channel counts, merger inputs, splitter
 *         outputs and render widths are clamped to [1, 32], as in Web Audio. */
inline constexpr int kMaxAudioChannels = 32;

enum class NodeKind { Oscillator, Biquad, Gain, Destination, Panner, Buffer,
                      Delay,
                      Compressor,
                      WaveShaper, Analyser, Convolver, ChannelMerger,
                      ChannelSplitter, ChannelSelector, Stream };

/**
 * @brief Host-supplied live PCM input for a NodeKind::Stream source.
 * @details Called once per render block while the source plays. Write `frames`
 *          sample-frames at `sampleRate` Hz into `out` (interleaved when
 *          multichannel) and return the channel count, 1 to kMaxAudioChannels.
 *          Missing frames are silent. A null callback is a silent source.
 */
using AudioInputCallback =
    std::function<int(int frames, float sampleRate, std::vector<float> &out)>;

enum class ChannelCountMode { Max, ClampedMax, Explicit };
enum class ChannelInterpretation { Speakers, Discrete };

/** @brief Latest Analyser window, oldest sample first, and its FFT bins. */
struct AnalyserData {
  std::vector<float> floatFrequencyData;  ///< dB, FFT size / 2 bins.
  std::vector<float> floatTimeDomainData; ///< PCM, FFT size samples.
  std::vector<std::uint8_t> byteFrequencyData;
  std::vector<std::uint8_t> byteTimeDomainData;
};

/** @brief Scalar measurements from a node's latest render. A negative channel
 *         count or zero bin count means the measurement is unavailable. */
struct AudioMeasurements {
  int channelCount = -1;
  int frequencyBinCount = 0;
  std::optional<float> reduction; ///< Compressor gain change in dB.
};

/**
 * @brief Distance attenuation model for Panner nodes.
 * @details Mirrors the X3D 4.0 §16 DistanceModel choices. The backend applies
 *          the model using the positions from NodeParams; no precomputed gain
 *          may cross the seam. See the seam-purity note at the top of this file.
 *   - Linear:      gain = 1 - rolloffFactor * (d - refDist) / (maxDist - refDist)
 *   - Inverse:     gain = refDist / (refDist + rolloffFactor * (d - refDist))
 *   - Exponential: gain = (d / refDist)^(-rolloffFactor)
 *   - Ellipsoid:   the §16.4.17 Sound node model. Two ellipsoids with one focus
 *                  at the source, oriented along `direction`: full level inside
 *                  the inner (minFront/minBack), falling linearly in dB to
 *                  -20 dB at the outer (maxFront/maxBack), silent outside;
 *                  scaled by `intensity`; panned only when `spatialize`.
 */
enum class DistanceModel { Linear, Inverse, Exponential, Ellipsoid };

/**
 * @brief Oscillator waveform, in the runtime's own terms (mirrors X3D's
 *        PeriodicWaveTypeChoices). Custom = the harmonic terms carried in
 *        NodeParams::optionsReal/optionsImag (a §16.4.18 PeriodicWave whose
 *        type is CUSTOM). The seam never names a DSP-engine waveform.
 */
enum class Waveform { Sine, Square, Sawtooth, Triangle, Custom };

/**
 * @brief Biquad filter algorithm, in the runtime's own terms (mirrors X3D's
 *        BiquadTypeFilterChoices). The seam never names a DSP-engine filter type.
 */
enum class FilterType { Lowpass, Highpass, Bandpass, Lowshelf, Highshelf,
                        Peaking, Notch, Allpass };

/**
 * @brief A §16 node's initial parameters, described in the runtime's own terms.
 * @details A small tagged struct so the seam never names an engine param type.
 *          SoundSystem fills the fields relevant to the NodeKind from the §16
 *          node's accessors:
 *            - Oscillator:  frequency, detune (cents), gain, waveform
 *                           (optionsReal/optionsImag harmonic terms for
 *                           Waveform::Custom).
 *            - Biquad:      frequency (cutoff), q (qualityFactor), detune, gain,
 *                           filterType.
 *            - Gain:        gain.
 *            - Destination: maxChannelCount.
 *            - Buffer:      samples, sampleRate (PCM crosses once, ADR-0050),
 *                           loop, loopStart, loopEnd.
 *            - Stream:      input (the host's live PCM), gain, enabled.
 *            - Delay:       delayTime, maxDelayTime, enabled (a pure delay).
 *            - Compressor:  threshold, knee (dB), ratio, attack, release
 *                           (seconds), gain, enabled.
 *            - WaveShaper:  curve (the transfer curve — like Buffer's samples,
 *                           it crosses once, at createNode), gain, enabled,
 *                           oversample.
 *            - Processing nodes: tailTime.
 *            - Panner:      sourcePosition, listenerPosition, listenerForward,
 *                           listenerUp, distanceModel, referenceDistance,
 *                           maxDistance, rolloffFactor, hrtf,
 *                           interauralDistance. positions cross the seam
 *                           — the backend computes pan/attenuation from geometry.
 *                           A precomputed gainL/gainR/coefficient must not cross
 *                           the seam (see seam-purity note at top of file).
 *          Unused fields keep their defaults. Parameters describe authored
 *          values and geometry. DSP state stays in the backend.
 */
struct NodeParams {
  /** @brief Oscillator/biquad frequency in hertz. */
  float frequency = 440.0f;
  /** @brief Detune in cents (frequency *= 2^(detune/1200)). */
  float detune = 0.0f;
  /** @brief Quality factor (Q) for the biquad. */
  float q = 1.0f;
  /** @brief Gain in dB for Biquad nodes. Linear multiplier for other nodes. */
  float gain = 1.0f;
  /** @brief Whether this source or processing node is enabled. */
  bool enabled = true;
  /** @brief Oscillator waveform (Oscillator nodes). */
  Waveform waveform = Waveform::Sine;

  // Custom-waveform fields (Waveform::Custom, the §16.4.18 PeriodicWave)
  //
  // The real/imag harmonic terms cross once, here, like a Buffer's samples —
  // they are waveform data, not DSP state. Index 0 is the DC term (ignored);
  // harmonic k sums real[k]*cos(k*phase) + imag[k]*sin(k*phase), normalized so
  // the peak absolute value is 1 (Web Audio's default; X3D 4.0's PeriodicWave
  // exposes no disableNormalization toggle). Extra elements of the longer
  // array are ignored; arrays with no harmonics at all are the sine default.
  /** @brief Real (cosine) harmonic terms (Oscillator nodes). */
  std::vector<float> optionsReal;
  /** @brief Imaginary (sine) harmonic terms (Oscillator nodes). */
  std::vector<float> optionsImag;
  /** @brief Filter algorithm (Biquad nodes). */
  FilterType filterType = FilterType::Lowpass;
  /** @brief Destination capacity. AudioDestination supplies its authored limit. */
  int maxChannelCount = kMaxAudioChannels;
  /** @brief Delay duration in seconds (Delay nodes). Clamped to [0, maxDelayTime]. */
  float delayTime = 0.0f;
  /** @brief Maximum delay in seconds (Delay nodes) — bounds the ring buffer. */
  float maxDelayTime = 1.0f;

  // WaveShaper field (like Buffer's samples, the curve crosses once, here) ─
  /** @brief Transfer curve (WaveShaper nodes): input x in [-1,1] maps to index
   *         (N-1)/2*(x+1) with linear interpolation; out-of-range x clamps to
   *         the first/last value; empty = pass-through. */
  std::vector<float> curve;

  // Panner-only fields (unused / defaulted for all other node kinds)
  //
  // positions cross the seam; the backend derives pan/attenuation from geometry.
  // never pass a precomputed gainL/gainR/coefficient here — that would violate
  // the seam-purity contract and couple the runtime to a specific pan law.

  /** @brief Sound source position in world space (Panner nodes). */
  float sourcePosition[3]   = {0.0f, 0.0f, 0.0f};
  /** @brief Listener position in world space (Panner nodes). */
  float listenerPosition[3] = {0.0f, 0.0f, 0.0f};
  /** @brief Listener forward unit vector (Panner nodes). Default: -Z. */
  float listenerForward[3]  = {0.0f, 0.0f, -1.0f};
  /** @brief Listener up unit vector (Panner nodes). Default: +Y. */
  float listenerUp[3]       = {0.0f, 1.0f, 0.0f};
  /** @brief Distance attenuation model (Panner nodes). */
  DistanceModel distanceModel  = DistanceModel::Inverse;
  /** @brief Reference distance at which gain = 1.0 (Panner nodes). */
  float referenceDistance      = 1.0f;
  /** @brief Maximum distance beyond which attenuation stops (Panner nodes). */
  float maxDistance            = 10000.0f;
  /** @brief Rolloff rate multiplier (Panner nodes). */
  float rolloffFactor          = 1.0f;

  // Ellipsoid Panner fields (DistanceModel::Ellipsoid, the §16.4.17 Sound
  // node). Geometry only: the backend computes the attenuation.
  /** @brief Sound direction in world space. */
  float direction[3] = {0.0f, 0.0f, 1.0f};
  float minFront = 1.0f, minBack = 1.0f, maxFront = 10.0f, maxBack = 10.0f;
  /** @brief Listener distance from Sound.location in the ellipsoid's local frame.
   * A negative value uses the world-space ray and extents. Infinity mutes a
   * collapsed frame. When set, extents are in local units and the following
   * cosine gives the angle between the local listener ray and Sound.direction. */
  float ellipsoidLocalDistance = -1.0f;
  float ellipsoidLocalCosine = 1.0f;
  /** @brief Authored Sound or SpatialSound intensity in [0, 1]. */
  float intensity = 1.0f;
  /** @brief Sound.spatialize: pan by direction to the listener, else centred. */
  bool spatialize = true;

  // Buffer source fields (NodeKind::Buffer). The samples cross once, here. ─
  /** @brief PCM in consecutive channel planes with the same frame count. */
  std::vector<float> samples;
  /** @brief The samples' own rate in hertz. */
  float sampleRate = 44100.0f;
  /** @brief Loop region (BufferAudioSource): with `loop`, playback wraps from
   *         loopEnd back to loopStart, in seconds. A zero or oversized end
   *         means the buffer end. A start at or beyond that point repeats
   *         the final frame, and inverted in-range bounds loop the whole buffer. */
  bool loop = false;
  float loopStart = 0.0f, loopEnd = 0.0f;

  // Live input (NodeKind::Stream): StreamAudioSource or MicrophoneSource.
  AudioInputCallback input;

  // DynamicsCompressor fields (NodeKind::Compressor, §16.4.9)
  /** @brief Compression threshold in dB (DynamicsCompressor). */
  float threshold = -24.0f;
  /** @brief Soft-knee width in dB (DynamicsCompressor). */
  float knee = 30.0f;
  /** @brief Compression ratio applied above the threshold. */
  float ratio = 12.0f;
  /** @brief Attack time in seconds (DynamicsCompressor). */
  float attack = 0.003f;
  /** @brief Release time in seconds (DynamicsCompressor). */
  float release = 0.25f;

  // Analyser (§16.4.1).
  int fftSize = 2048;
  float minDecibels = -100.0f;
  float maxDecibels = -30.0f;
  float smoothingTimeConstant = 0.8f;

  // Convolver mono impulse response at the render sample rate.
  std::vector<float> impulseResponse;
  bool normalize = false;

  // Channel nodes, with a zero-based channel index for ChannelSelector.
  // channelCount is the configured mixing width, 1 to kMaxAudioChannels.
  int channelCount = 2;
  ChannelCountMode channelCountMode = ChannelCountMode::Max;
  ChannelInterpretation channelInterpretation = ChannelInterpretation::Speakers;
  int channelSelection = 0;

  // SpatialSound Panner motion, in metres per second.
  /** @brief Keep a separate upstream playback cursor for a listener's panner. */
  bool independentPannerPath = false;
  bool dopplerEnabled = false;
  float sourceVelocity[3] = {};
  float listenerVelocity[3] = {};
  float coneInnerAngle = 6.2832f, coneOuterAngle = 6.2832f, coneOuterGain = 0.0f;

  // SpatialSound HRTF (Panner): binaural rendering from a spherical head
  // model instead of equal-power panning. interauralDistance is the
  // listener's ear spacing in metres; 0 means the default head.
  bool hrtf = false;
  float interauralDistance = 0.0f;

  /** @brief Processing nodes: seconds of output after the node stops, with
   *         silent input, so delays, filters and reverbs ring out. */
  float tailTime = 0.0f;

  /** @brief WaveShaper oversampling factor: 1 (NONE), 2 or 4. */
  int oversample = 1;

  /** @brief Number of channel planes in a Buffer's samples. */
  int sampleChannels = 1;

  /** @brief A non-looping Buffer outputs silence after the last playable frame. */
  bool stopAtEnd = false;
  /** @brief Initial position in PCM frames, for a clip decoded while active. */
  double bufferStartFrame = 0.0;
};

/**
 * @brief Which scalar a setParam() call updates (for route-animated fields).
 * @details SoundSystem reads a node's (possibly cascade-animated) field each
 *          tick and pushes it as one of these. The set mirrors NodeParams'
 *          animatable scalars.
 *          PositionX/Y/Z are Panner-specific: each tick the source position is
 *          pushed as three separate setParam calls so route-animated motion works
 *          without expanding the seam to SFVec3f.
 */
enum class Param {
  Frequency, Detune, Q, Gain, PositionX, PositionY, PositionZ,
  // Ellipsoid Panner (per tick): the listener is the moving viewer, and the
  // Sound's direction / intensity may be route-animated.
  ListenerPositionX, ListenerPositionY, ListenerPositionZ,
  ListenerForwardX, ListenerForwardY, ListenerForwardZ,
  ListenerUpX, ListenerUpY, ListenerUpZ,
  DirectionX, DirectionY, DirectionZ, Intensity,
  // Buffer source: 0 = stopped (rewinds), 1 = playing, 2 = paused (holds the
  // position); rate = playback speed (AudioClip.pitch), negative plays in
  // reverse. The source loops when it runs past its end — the time lifecycle
  // stops a non-looping clip. Loop (0/1), LoopStart and LoopEnd (seconds) set
  // the loop region.
  PlaybackState, PlaybackRate, Enabled, Loop, LoopStart, LoopEnd,
  // Delay node: the delay duration and its maximum (the ring-buffer bound).
  DelayTime, MaxDelayTime,
  // DynamicsCompressor (§16.4.9): threshold/knee in dB, ratio, attack/release
  // in seconds.
  Threshold, Knee, Ratio, Attack, Release,
  FftSize, MinDecibels, MaxDecibels, SmoothingTimeConstant, Normalize,
  ChannelCount, ChannelCountMode, ChannelInterpretation, ChannelSelection,
  DopplerEnabled, SourceVelocityX, SourceVelocityY, SourceVelocityZ,
  ListenerVelocityX, ListenerVelocityY, ListenerVelocityZ, DistanceModel,
  ReferenceDistance, MaxDistance, RolloffFactor, ConeInnerAngle, ConeOuterAngle, ConeOuterGain,
  // Ellipsoid Panner extents (§16.4.17 Sound minFront..maxBack).
  MinFront, MinBack, MaxFront, MaxBack,
  // SpatialSound HRTF (0/1) and the listener's ear spacing in metres.
  Hrtf, InterauralDistance,
  // Processing-node tail in seconds; WaveShaper oversampling factor (1, 2, 4).
  TailTime, Oversample,
  EllipsoidLocalDistance, EllipsoidLocalCosine,
  BiquadFilterType, // a FilterType value
  MaxChannelCount // Destination capacity, including zero
};

/**
 * @brief Abstract audio backend: owns an audio-processing graph, renders it.
 * @details One backend instance owns many nodes, each addressed by a NodeHandle,
 *          wired by connect() into a directed graph that flows inputs -> output.
 *          The lifecycle mirrors the §16 graph SoundSystem reads:
 *            - createNode(): one per §16 node (OscillatorSource / BiquadFilter /
 *              Gain / AudioDestination), with its initial NodeParams.
 *            - connect(dst, src): wire `src` as an input feeding into `dst`
 *              (matching §16 `children` = inputs; the graph flows children ->
 *              parent up to the destination).
 *            - setParam(): update one animatable scalar (route-animation each
 *              tick).
 *            - render(): pull `frames` mono samples from `destination` at
 *              `sampleRate` into `out`. The output target is the backend's
 *              concern (a buffer here; a device / network in a real backend).
 *
 *          The backend owns all engine/DSP state internally and tears it down in
 *          its destructor. The runtime owns the backend's lifetime via a
 *          shared_ptr held by SoundSystem.
 */
class AudioBackend {
public:
  virtual ~AudioBackend() = default;

  /**
   * @brief Create one audio-graph node of the given kind with initial params.
   * @return A non-zero NodeHandle on success, kInvalidNodeHandle on failure.
   */
  virtual NodeHandle createNode(NodeKind kind, const NodeParams &params) = 0;

  /** @brief Release a detached node and its edges. Fixed-graph backends can
   *         retain the silent handle until their own destruction. */
  virtual void removeNode(NodeHandle node) { setParam(node, Param::Gain, 0.0f); }

  /**
   * @brief Wire `src` as an input feeding into `dst` (§16 children = inputs).
   * @details Both handles must already have been created. A node may have many
   *          inputs (they sum). ChannelMerger assigns inputs to output channels
   *          in connection order. ChannelSplitter exposes its channels to
   *          ChannelSelector nodes through ordinary connections.
   */
  virtual void connect(NodeHandle dst, NodeHandle src) = 0;

  /**
   * @brief Drop every input edge of `dst`, so the runtime can wire its
   *        current inputs again after an authored routing list changes.
   */
  virtual void clearInputs(NodeHandle dst) = 0;

  /**
   * @brief Update one animatable scalar on a node (route-animation each tick).
   */
  virtual void setParam(NodeHandle node, Param param, float value) = 0;

  /**
   * @brief Replace an Oscillator node's waveform: `params.waveform` and, for
   *        Waveform::Custom, `params.optionsReal`/`optionsImag` (the other
   *        fields are ignored). Called when the authored periodicWave changes
   *        after creation; the oscillator keeps its phase.
   */
  virtual void setWaveform(NodeHandle node, const NodeParams &params) = 0;

  /**
   * @brief Replace a Convolver's authored mono impulse response.
   * @details The backend copies it and starts with empty convolution history.
   */
  virtual void setImpulseResponse(NodeHandle, const std::vector<float> &) {}

  /** @brief Set a WaveShaper's transfer curve. An empty curve bypasses shaping. */
  virtual void setWaveShaperCurve(NodeHandle, const std::vector<float> &) {}

  /** @brief Supply the current elapsed scene time of an active decoded clip.
   * @details A backend can align the next block to this clock after skipped
   *          pulls. Repeating the same scene time leaves continuous pulls alone. */
  virtual void setBufferClock(NodeHandle, double) {}

  /** @brief Replace a Stream source's live input (null = silent). */
  virtual void setAudioInput(NodeHandle, AudioInputCallback) {}

  /** @brief Copy the Analyser data from the latest nonempty render, if any. */
  virtual std::optional<AnalyserData> analyserData(NodeHandle) const {
    return std::nullopt;
  }

  virtual AudioMeasurements measurements(NodeHandle) const { return {}; }

  /**
   * @brief Render `frames` mono samples pulled through the graph from
   *        `destination`, at `sampleRate` Hz, into `out` (resized to `frames`).
   * @details A fixed graph + fixed params + fixed sampleRate must be
   *          deterministic so a rendered buffer is byte-reproducible.
   */
  virtual void render(NodeHandle destination, int frames, float sampleRate,
                      std::vector<float> &out) = 0;

  /**
   * @brief Render `frames` stereo sample-pairs (interleaved L,R,L,R,…) from
   *        `destination` into `outLR` (resized to `2*frames`).
   * @details Backends without spatial panning duplicate mono into both channels.
   *
   *          outLR[2*i]   = left  sample for frame i
   *          outLR[2*i+1] = right sample for frame i
   */
  virtual void renderStereo(NodeHandle destination, int frames, float sampleRate,
                             std::vector<float> &outLR) = 0;

  /**
   * @brief Render `frames` interleaved frames of `channels` channels (1 to
   *        kMaxAudioChannels) from `destination` into `out`.
   * @details The destination's bus is mixed to the requested width with the
   *          speaker rules (mono, stereo, quad, 5.1) or, for other widths,
   *          discretely. A destination capacity below the requested width
   *          leaves the excess lanes silent. The default renders stereo into
   *          the first two channels and leaves the rest silent.
   */
  virtual void renderChannels(NodeHandle destination, int frames, float sampleRate,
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

  /**
   * @brief Render one block for a set of destinations in the given order.
   * @details A backend with shared graph state should sample each live input
   *          once per block while retaining separate spatial processing paths.
   *          The default delegates to existing backends one destination at a time.
   */
  virtual void renderChannelsBatch(std::span<const NodeHandle> destinations,
                                   int frames, float sampleRate, int channels,
                                   std::vector<std::vector<float>> &out) {
    out.resize(destinations.size());
    for (std::size_t i = 0; i < destinations.size(); ++i)
      renderChannels(destinations[i], frames, sampleRate, channels, out[i]);
  }
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_AUDIO_BACKEND_HPP
