// Rendering model: each node is pulled for `frames` samples per
// render() call. render() walks the destination's inputs depth-first; each node
// computes its block from its inputs' blocks (sources generate; biquads filter;
// gains scale; the destination sums). Per-call block processing keeps a node's
// own state (oscillator phase, biquad history) so successive render() calls on a
// persistent backend continue the waveform seamlessly — and a fresh backend with
// the same graph + params renders byte-identically (determinism).

#include "BuiltinDspBackendDetail.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace x3d::runtime {

using dsp_detail::AudioBlock;
using dsp_detail::mixInto;
using dsp_detail::Node;

namespace {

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

} // namespace

void dsp_detail::mixInto(AudioBlock &out, const AudioBlock &in,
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

int dsp_detail::clampChannels(int channels) { return std::clamp(channels, 1, kMaxAudioChannels); }

// Resolve the input width before mixing, so each edge is converted once.
int BuiltinDspBackend::Impl::mixWidth(const NodeParams &p, int widest) {
  const int count = dsp_detail::clampChannels(p.channelCount);
  switch (p.channelCountMode) {
  case ChannelCountMode::Max: return widest;
  case ChannelCountMode::ClampedMax: return std::min(widest, count);
  case ChannelCountMode::Explicit: return count;
  }
  return widest;
}

AudioBlock BuiltinDspBackend::Impl::sumInputs(Node &n, const Pull &pull, int width, int maxWidth) {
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

void BuiltinDspBackend::Impl::mergeChannels(Node &n, AudioBlock &out, const Pull &pull, float gain) {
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

void BuiltinDspBackend::Impl::renderSamples(Node &n, Voice &voice, const Pull &pull) {
  const NodeParams &p = n.params;
  AudioBlock &out = voice.block;
  switch (n.kind) {
  case NodeKind::Oscillator:
    renderOscillator(n, voice, pull);
    return;
  case NodeKind::Buffer:
    renderBuffer(n, voice, pull);
    return;
  case NodeKind::Stream:
    renderStream(n, voice, pull);
    return;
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

const AudioBlock *BuiltinDspBackend::Impl::renderNode(NodeHandle h, const Pull &pull) {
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

bool BuiltinDspBackend::Impl::startRenderBlock(int frames, float sampleRate) {
  if (frames <= 0 || !std::isfinite(sampleRate) || sampleRate <= 0.0f) return false;
  ++renderPass;
  return true;
}

void BuiltinDspBackend::Impl::render(NodeHandle destination, int frames, float sampleRate,
                                     int channels, std::vector<float> &out) {
  const bool started = startRenderBlock(frames, sampleRate);
  renderDestination(destination, frames, sampleRate, channels, started, out);
}

void BuiltinDspBackend::Impl::renderDestination(NodeHandle destination, int frames, float sampleRate,
                                                int channels, bool started, std::vector<float> &out) {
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
          dsp_detail::clampChannels(static_cast<int>(std::clamp(value, 1.0f, float(kMaxAudioChannels))));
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
  impl_->render(destination, frames, sampleRate, dsp_detail::clampChannels(channels), out);
}

void BuiltinDspBackend::renderChannelsBatch(std::span<const NodeHandle> destinations,
                                            int frames, float sampleRate, int channels,
                                            std::vector<std::vector<float>> &out) {
  out.resize(destinations.size());
  if (destinations.empty()) return;
  const bool started = impl_->startRenderBlock(frames, sampleRate);
  channels = dsp_detail::clampChannels(channels);
  for (std::size_t i = 0; i < destinations.size(); ++i)
    impl_->renderDestination(destinations[i], frames, sampleRate, channels, started, out[i]);
}

} // namespace x3d::runtime
