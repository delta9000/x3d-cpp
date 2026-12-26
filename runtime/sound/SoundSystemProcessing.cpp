// Map X3D graph nodes to backend nodes and update their processing parameters and meters.

#include "SoundSystem.hpp"

#include "MediaTimeSystem.hpp"
#include "dsp/SoundSystemDetail.hpp"

#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BiquadFilter.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/ChannelMerger.hpp"
#include "x3d/nodes/ChannelSelector.hpp"
#include "x3d/nodes/ChannelSplitter.hpp"
#include "x3d/nodes/Convolver.hpp"
#include "x3d/nodes/Delay.hpp"
#include "x3d/nodes/DynamicsCompressor.hpp"
#include "x3d/nodes/Gain.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/MicrophoneSource.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/StreamAudioDestination.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/WaveShaper.hpp"
#include "x3d/nodes/X3DSoundChannelNode.hpp"
#include "x3d/nodes/X3DSoundDestinationNode.hpp"
#include "x3d/nodes/X3DSoundProcessingNode.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include "x3d/nodes/X3DTimeDependentNode.hpp"

#include <any>
#include <cmath>
#include <typeinfo>

namespace x3d::runtime {

std::optional<AnalyserData> SoundSystem::analyserData(x3d::nodes::Analyser &node) const {
  const auto it = map_.find(&node);
  return it == map_.end() ? std::nullopt : backend_->analyserData(it->second);
}

/**
 * @brief Create the backend node for one §16 node, recurse its children, and
 *        connect this node -> its parent.
 * @return The created handle (or kInvalidNodeHandle if the node is not a supported
 *         §16 node — it is skipped, its subtree not built).
 */
NodeHandle SoundSystem::buildChild(X3DNode *node, NodeHandle parent) {
  if (!node) return kInvalidNodeHandle;
  if (auto it = map_.find(node); it != map_.end()) {
    if (parent != kInvalidNodeHandle) backend_->connect(parent, it->second);
    return it->second;
  }

  NodeHandle handle = kInvalidNodeHandle;
  if (auto *osc = dynamic_cast<x3d::nodes::OscillatorSource *>(node)) {
    NodeParams p;
    p.frequency = osc->getFrequency();
    p.detune = osc->getDetune();
    p.gain = osc->getGain();
    p.enabled = osc->getEnabled();
    p.waveform = Waveform::Sine;  // §16 default: no periodicWave -> sine
    // §16.4.18: the authored periodicWave (X3D 4.1) shapes the oscillator.
    if (const auto *w = periodicWaveFor(osc)) applyPeriodicWave(p, *w);
    handle = backend_->createNode(NodeKind::Oscillator, p);
    if (handle != kInvalidNodeHandle) waveforms_[handle] = WaveState{p.waveform, p.optionsReal, p.optionsImag};
  } else if (auto *biq = dynamic_cast<x3d::nodes::BiquadFilter *>(node)) {
    auto p = channelParams(*biq);
    p.frequency = biq->getFrequency();
    p.q = biq->getQualityFactor();
    p.detune = biq->getDetune();
    p.enabled = biq->getEnabled();
    p.filterType = mapFilterType(biq->getType());
    handle = backend_->createNode(NodeKind::Biquad, p);
  } else if (auto *gain = dynamic_cast<x3d::nodes::Gain *>(node)) {
    auto p = channelParams(*gain);
    p.enabled = gain->getEnabled();
    handle = backend_->createNode(NodeKind::Gain, p);
  } else if (auto *delay = dynamic_cast<x3d::nodes::Delay *>(node)) {
    auto p = channelParams(*delay);
    p.delayTime = static_cast<float>(delay->getDelayTime());
    p.maxDelayTime = static_cast<float>(delay->getMaxDelayTime());
    p.enabled = delay->getEnabled();
    handle = backend_->createNode(NodeKind::Delay, p);
  } else if (auto *cmp = dynamic_cast<x3d::nodes::DynamicsCompressor *>(node)) {
    auto p = channelParams(*cmp);
    p.threshold = cmp->getThreshold();
    p.knee = cmp->getKnee();
    p.ratio = cmp->getRatio();
    p.attack = static_cast<float>(cmp->getAttack());
    p.release = static_cast<float>(cmp->getRelease());
    p.enabled = cmp->getEnabled();
    handle = backend_->createNode(NodeKind::Compressor, p);
  } else if (auto *ws = dynamic_cast<x3d::nodes::WaveShaper *>(node)) {
    // Seed the backend with the authored transfer curve.
    auto p = channelParams(*ws);
    p.curve = ws->getCurve();
    p.oversample = oversampleFactor(ws->getOversample());
    p.enabled = ws->getEnabled();
    handle = backend_->createNode(NodeKind::WaveShaper, p);
  } else if (auto *analyser = dynamic_cast<x3d::nodes::Analyser *>(node)) {
    auto p = channelParams(*analyser);
    p.fftSize = analyser->getFftSize();
    p.minDecibels = analyser->getMinDecibels();
    p.maxDecibels = analyser->getMaxDecibels();
    p.smoothingTimeConstant = analyser->getSmoothingTimeConstant();
    p.enabled = analyser->getEnabled();
    handle = backend_->createNode(NodeKind::Analyser, p);
  } else if (auto *convolver = dynamic_cast<x3d::nodes::Convolver *>(node)) {
    auto p = channelParams(*convolver);
    convolver->commitBuffer();
    p.impulseResponse = convolver->getBuffer();
    p.normalize = convolver->bufferNormalization();
    p.enabled = convolver->getEnabled();
    handle = backend_->createNode(NodeKind::Convolver, p);
    if (handle != kInvalidNodeHandle)
      impulseRevisions_.emplace(handle, convolver->bufferRevision());
  } else if (auto *merger = dynamic_cast<x3d::nodes::ChannelMerger *>(node)) {
    handle = backend_->createNode(NodeKind::ChannelMerger, channelParams(*merger));
  } else if (auto *splitter = dynamic_cast<x3d::nodes::ChannelSplitter *>(node)) {
    handle = backend_->createNode(NodeKind::ChannelSplitter, channelParams(*splitter));
  } else if (auto *selector = dynamic_cast<x3d::nodes::ChannelSelector *>(node)) {
    auto p = channelParams(*selector);
    p.channelSelection = selector->getChannelSelection();
    handle = backend_->createNode(NodeKind::ChannelSelector, p);
  } else if (auto *clip = dynamic_cast<x3d::nodes::AudioClip *>(node)) {
    // Keep an enrolled silent Buffer while the selected clip is unavailable.
    fallbackPitch_[clip] = clip->getPitch();
    handle = updateUrlBuffer(clip);
  } else if (auto *movie = dynamic_cast<x3d::nodes::MovieTexture *>(node)) {
    fallbackSpeed_[movie] = movie->getSpeed() * movie->getPitch();
    handle = createMovieBuffer(*movie);
  } else if (auto *bas = dynamic_cast<x3d::nodes::BufferAudioSource *>(node)) {
    // BufferAudioSource (§16.4.5): the authored `buffer` MFFloat is
    // PCM — feed the same Buffer node an AudioClip decodes into. An empty
    // buffer loads the url asset instead.
    fallbackRate_[bas] = bufferAudioRate(bas);
    handle = loadsFromUrl(*bas) ? updateUrlBuffer(bas) : createAuthoredBuffer(bas);
  } else if (auto *listener = dynamic_cast<x3d::nodes::ListenerPointSource *>(node)) {
    attach(listener, *ctx_);
    NodeParams p;
    p.enabled = listener->getEnabled() && listener->getIsActive() && !listener->getIsPaused();
    handle = backend_->createNode(NodeKind::Destination, p);
    if (handle != kInvalidNodeHandle) listenerMixes_.try_emplace(listener);
  } else if (auto *sas = dynamic_cast<x3d::nodes::StreamAudioSource *>(node)) {
    // §16.4.20: live PCM from the host. channelCountMode and
    // channelInterpretation govern input mixing, and a source has no inputs.
    handle = createStream(node, sas->getGain(), sas->getEnabled());
  } else if (auto *mic = dynamic_cast<x3d::nodes::MicrophoneSource *>(node)) {
    handle = createStream(node, mic->getGain(), mic->getEnabled());
  } else if (auto *ss = dynamic_cast<x3d::nodes::SpatialSound *>(node)) {
    // SpatialSound as an audio-graph child (§16 allows nesting): insert a
    // Panner carrying the resolved positions. The SpatialSound's own
    // children (audio sources) feed into the Panner. positions cross the
    // seam; no gain is computed here (seam-purity contract).
    NodeParams pp = buildPannerParams(ss, listenerFor(*ss, *ctx_), *ctx_);
    handle = backend_->createNode(NodeKind::Panner, pp);
  } else {
    // Unsupported audio nodes and their subtrees are skipped.
    return kInvalidNodeHandle;
  }
  if (handle == kInvalidNodeHandle) return kInvalidNodeHandle;

  rememberNode(node, handle);
  wireInputs(node, handle);
  if (parent != kInvalidNodeHandle) backend_->connect(parent, handle);
  return handle;
}

/**
 * @brief A processing node's tailTime in seconds; negative or non-finite is
 *        0. Gain and Analyser always have a zero tail (§16.4.12, §16.4.1).
 */
float SoundSystem::tailSeconds(const x3d::nodes::X3DSoundProcessingNode &node) {
  if (dynamic_cast<const x3d::nodes::Gain *>(&node) ||
      dynamic_cast<const x3d::nodes::Analyser *>(&node))
    return 0.0f;
  const double t = node.getTailTime();
  return std::isfinite(t) && t > 0.0 ? static_cast<float>(t) : 0.0f;
}

int SoundSystem::oversampleFactor(core::WaveShaperOversampleChoices value) {
  switch (value) {
  case core::WaveShaperOversampleChoices::_2X: return 2;
  case core::WaveShaperOversampleChoices::_4X: return 4;
  case core::WaveShaperOversampleChoices::NONE: return 1;
  }
  return 1;
}

ChannelCountMode SoundSystem::channelMode(ChannelCountModeChoices mode) {
  switch (mode) {
  case ChannelCountModeChoices::CLAMPED_MAX: return ChannelCountMode::ClampedMax;
  case ChannelCountModeChoices::EXPLICIT: return ChannelCountMode::Explicit;
  case ChannelCountModeChoices::MAX: return ChannelCountMode::Max;
  }
  return ChannelCountMode::Max;
}

ChannelInterpretation SoundSystem::channelInterpretation(ChannelInterpretationChoices value) {
  return value == ChannelInterpretationChoices::DISCRETE
      ? ChannelInterpretation::Discrete : ChannelInterpretation::Speakers;
}

template <class ChannelNode>
void SoundSystem::publishChannelCount(ChannelNode &node, int count, X3DExecutionContext &ctx) {
  if (count >= 0 && node.getChannelCount() != count)
    ctx.postOutputEvent(&node, "channelCount", std::any(SFInt32{count}));
}

template <class ChannelNode>
AudioMeasurements SoundSystem::pushChannelParams(ChannelNode &node, NodeHandle handle, X3DExecutionContext &ctx) {
  backend_->setParam(handle, Param::Gain, node.getGain());
  backend_->setParam(handle, Param::ChannelCountMode,
                     static_cast<float>(channelMode(node.getChannelCountMode())));
  backend_->setParam(handle, Param::ChannelInterpretation,
                     static_cast<float>(channelInterpretation(node.getChannelInterpretation())));
  const auto meters = backend_->measurements(handle);
  publishChannelCount(node, meters.channelCount, ctx);
  return meters;
}

/** @brief A §16 node's `children` (its inputs), empty for an OscillatorSource. */
MFNode SoundSystem::childrenOf(X3DNode *node) {
  if (auto *dest = dynamic_cast<x3d::nodes::AudioDestination *>(node)) return dest->getChildren();
  if (auto *dest = dynamic_cast<x3d::nodes::StreamAudioDestination *>(node))
    return dest->getChildren();
  if (auto *merger = dynamic_cast<x3d::nodes::ChannelMerger *>(node)) return merger->getChildren();
  if (auto *analyser = dynamic_cast<x3d::nodes::Analyser *>(node)) return analyser->getChildren();
  if (auto *biq = dynamic_cast<x3d::nodes::BiquadFilter *>(node)) return biq->getChildren();
  if (auto *gain = dynamic_cast<x3d::nodes::Gain *>(node)) return gain->getChildren();
  if (auto *delay = dynamic_cast<x3d::nodes::Delay *>(node)) return delay->getChildren();
  if (auto *cmp = dynamic_cast<x3d::nodes::DynamicsCompressor *>(node))
    return cmp->getChildren();
  if (auto *convolver = dynamic_cast<x3d::nodes::Convolver *>(node)) return convolver->getChildren();
  if (auto *selector = dynamic_cast<x3d::nodes::ChannelSelector *>(node)) return selector->getChildren();
  if (auto *splitter = dynamic_cast<x3d::nodes::ChannelSplitter *>(node)) return splitter->getChildren();
  if (auto *ws = dynamic_cast<x3d::nodes::WaveShaper *>(node)) return ws->getChildren();
  if (auto *ss = dynamic_cast<x3d::nodes::SpatialSound *>(node)) return ss->getChildren();
  return MFNode{};  // OscillatorSource is a leaf source (no inputs)
}

/** @brief Push a node's current animatable fields to the backend (per tick). */
void SoundSystem::pushParams(X3DNode *node, NodeHandle handle, double now, X3DExecutionContext &ctx) {
  if (typeid(*node) == typeid(x3d::nodes::AudioClip)) {
    pushAudioClipParams(dynamic_cast<x3d::nodes::AudioClip *>(node), handle, ctx);
    return;
  }
  // Before the lifecycle state, so a stop on this tick rings out for the
  // current tailTime.
  if (auto *proc = dynamic_cast<x3d::nodes::X3DSoundProcessingNode *>(node))
    backend_->setParam(handle, Param::TailTime, tailSeconds(*proc));
  if (auto *osc = dynamic_cast<x3d::nodes::OscillatorSource *>(node)) {
    pushWaveform(osc, handle);
    backend_->setParam(handle, Param::Frequency, osc->getFrequency());
    backend_->setParam(handle, Param::Detune, osc->getDetune());
    backend_->setParam(handle, Param::Gain, osc->getGain());
    backend_->setParam(handle, Param::Enabled, osc->getEnabled() ? 1.0f : 0.0f);
    pushTimeState(osc, handle);
  } else if (auto *biq = dynamic_cast<x3d::nodes::BiquadFilter *>(node)) {
    backend_->setParam(handle, Param::Frequency, biq->getFrequency());
    backend_->setParam(handle, Param::Q, biq->getQualityFactor());
    backend_->setParam(handle, Param::BiquadFilterType,
                       static_cast<float>(mapFilterType(biq->getType())));
    backend_->setParam(handle, Param::Detune, biq->getDetune());
    pushChannelParams(*biq, handle, ctx);
    backend_->setParam(handle, Param::Enabled, biq->getEnabled() ? 1.0f : 0.0f);
    pushTimeState(biq, handle);
  } else if (auto *gain = dynamic_cast<x3d::nodes::Gain *>(node)) {
    pushChannelParams(*gain, handle, ctx);
    backend_->setParam(handle, Param::Enabled, gain->getEnabled() ? 1.0f : 0.0f);
    pushTimeState(gain, handle);
  } else if (auto *delay = dynamic_cast<x3d::nodes::Delay *>(node)) {
    backend_->setParam(handle, Param::DelayTime,
                       static_cast<float>(delay->getDelayTime()));
    backend_->setParam(handle, Param::MaxDelayTime,
                       static_cast<float>(delay->getMaxDelayTime()));
    pushChannelParams(*delay, handle, ctx);
    backend_->setParam(handle, Param::Enabled, delay->getEnabled() ? 1.0f : 0.0f);
    pushTimeState(delay, handle);
  } else if (auto *cmp = dynamic_cast<x3d::nodes::DynamicsCompressor *>(node)) {
    backend_->setParam(handle, Param::Threshold, cmp->getThreshold());
    backend_->setParam(handle, Param::Knee, cmp->getKnee());
    backend_->setParam(handle, Param::Ratio, cmp->getRatio());
    backend_->setParam(handle, Param::Attack, static_cast<float>(cmp->getAttack()));
    backend_->setParam(handle, Param::Release, static_cast<float>(cmp->getRelease()));
    const auto meters = pushChannelParams(*cmp, handle, ctx);
    if (meters.reduction) {
      // §16.4.11 publishes the nonnegative amount of attenuation.
      const SFFloat reduction = std::abs(*meters.reduction);
      if (cmp->getReduction() != reduction)
        ctx.postOutputEvent(cmp, "reduction", std::any(reduction));
    }
    backend_->setParam(handle, Param::Enabled, cmp->getEnabled() ? 1.0f : 0.0f);
    pushTimeState(cmp, handle);
  } else if (auto *ws = dynamic_cast<x3d::nodes::WaveShaper *>(node)) {
    pushChannelParams(*ws, handle, ctx);
    backend_->setParam(handle, Param::Oversample,
                       static_cast<float>(oversampleFactor(ws->getOversample())));
    backend_->setWaveShaperCurve(handle, ws->getCurve());
    backend_->setParam(handle, Param::Enabled, ws->getEnabled() ? 1.0f : 0.0f);
    pushTimeState(ws, handle);
  } else if (auto *analyser = dynamic_cast<x3d::nodes::Analyser *>(node)) {
    const auto meters = pushChannelParams(*analyser, handle, ctx);
    backend_->setParam(handle, Param::Enabled, analyser->getEnabled() ? 1.0f : 0.0f);
    backend_->setParam(handle, Param::FftSize, static_cast<float>(analyser->getFftSize()));
    backend_->setParam(handle, Param::MinDecibels, analyser->getMinDecibels());
    backend_->setParam(handle, Param::MaxDecibels, analyser->getMaxDecibels());
    backend_->setParam(handle, Param::SmoothingTimeConstant, analyser->getSmoothingTimeConstant());
    pushTimeState(analyser, handle);
    if (meters.frequencyBinCount > 0 && analyser->getFrequencyBinCount() != meters.frequencyBinCount)
      ctx.postPhysicalEvent(analyser, "frequencyBinCount", std::any(SFInt32{meters.frequencyBinCount}));
  } else if (auto *convolver = dynamic_cast<x3d::nodes::Convolver *>(node)) {
    pushChannelParams(*convolver, handle, ctx);
    backend_->setParam(handle, Param::Enabled, convolver->getEnabled() ? 1.0f : 0.0f);
    auto &sentRevision = impulseRevisions_.at(handle);
    if (const auto revision = convolver->bufferRevision(); sentRevision != revision) {
      backend_->setParam(handle, Param::Normalize, convolver->bufferNormalization() ? 1.0f : 0.0f);
      backend_->setImpulseResponse(handle, convolver->getBuffer());
      sentRevision = revision;
    }
    pushTimeState(convolver, handle);
  } else if (auto *channel = dynamic_cast<x3d::nodes::X3DSoundChannelNode *>(node)) {
    pushChannelParams(*channel, handle, ctx);
    // §16.3.1: a disabled channel node passes its input through unmodified.
    backend_->setParam(handle, Param::Enabled, channel->getEnabled() ? 1.0f : 0.0f);
    // A disabled splitter sends its whole input to every output.
    if (dynamic_cast<x3d::nodes::ChannelSplitter *>(channel))
      if (const auto taps = ports_.find(channel); taps != ports_.end())
        for (const NodeHandle tap : taps->second)
          backend_->setParam(tap, Param::Enabled, channel->getEnabled() ? 1.0f : 0.0f);
    if (auto *selector = dynamic_cast<x3d::nodes::ChannelSelector *>(channel))
      backend_->setParam(handle, Param::ChannelSelection,
                         static_cast<float>(selector->getChannelSelection()));
  } else if (auto *ss = dynamic_cast<x3d::nodes::SpatialSound *>(node)) {
    if (!rootDest_.contains(ss))
      pushSpatialSound(*ss, handle, now, ctx, listenerFor(*ss, ctx));
  } else if (auto *clip = dynamic_cast<x3d::nodes::AudioClip *>(node)) {
    pushAudioClipParams(clip, handle, ctx);
  } else if (auto *movie = dynamic_cast<x3d::nodes::MovieTexture *>(node)) {
    // §16.4.17 / §18.4.2: movie audio follows its active/paused state, and
    // plays at speed x pitch, both captured at activation, scaled by gain.
    const bool active = movie->X3DTimeDependentNode::getIsActive();
    const bool paused = movie->X3DTimeDependentNode::getIsPaused();
    const auto *media = ctx_ ? ctx_->findSystem<MediaTimeSystem>() : nullptr;
    if (!active) fallbackSpeed_[movie] = movie->getSpeed() * movie->getPitch();
    // MediaTimeSystem holds pitch while the movie is active, so it is the captured value.
    const float rate = media ? static_cast<float>(media->playbackRate(movie) * movie->getPitch())
                             : fallbackSpeed_[movie];
    // At speed 0 the picture stands still, and so does the sound.
    backend_->setParam(handle, Param::PlaybackState,
                       !active ? 0.0f : paused || rate == 0.0f ? 2.0f : 1.0f);
    backend_->setParam(handle, Param::PlaybackRate, rate);
    backend_->setParam(handle, Param::Gain, movie->getGain());
    backend_->setParam(handle, Param::Loop, movie->getLoop() ? 1.0f : 0.0f);
    if (active && media) backend_->setBufferClock(handle, movie->getElapsedTime());
  } else if (auto *bas = dynamic_cast<x3d::nodes::BufferAudioSource *>(node)) {
    // §16.4.5: playback follows the §8.2.4 lifecycle outputs (MediaTimeSystem);
    // playbackRate x detune is captured at activation, like AudioClip.pitch.
    const bool active = bas->X3DTimeDependentNode::getIsActive();
    const bool paused = bas->X3DTimeDependentNode::getIsPaused();
    backend_->setParam(handle, Param::PlaybackState, !active ? 0.0f : paused ? 2.0f : 1.0f);
    const auto *media = ctx_ ? ctx_->findSystem<MediaTimeSystem>() : nullptr;
    if (!active) fallbackRate_[bas] = bufferAudioRate(bas);
    backend_->setParam(handle, Param::PlaybackRate,
                       media ? static_cast<float>(media->playbackRate(bas)) : fallbackRate_[bas]);
    backend_->setParam(handle, Param::Gain, bas->getGain());
    backend_->setParam(handle, Param::Loop, bas->getLoop() ? 1.0f : 0.0f);
    backend_->setParam(handle, Param::LoopStart, bas->getLoopStart());
    backend_->setParam(handle, Param::LoopEnd, bas->getLoopEnd());
  } else if (auto *sas = dynamic_cast<x3d::nodes::StreamAudioSource *>(node)) {
    pushStream(*sas, handle);
    publishChannelCount(*sas, backend_->measurements(handle).channelCount, ctx);
  } else if (auto *mic = dynamic_cast<x3d::nodes::MicrophoneSource *>(node)) {
    pushStream(*mic, handle);
  } else if (auto *dest = dynamic_cast<x3d::nodes::X3DSoundDestinationNode *>(node)) {
    if (auto *audible = dynamic_cast<x3d::nodes::AudioDestination *>(dest)) {
      const int capacity = audible->getMaxChannelCount();
      if (capacity <= 0)
        zeroCapacity_.insert(handle);
      else
        zeroCapacity_.erase(handle);
      backend_->setParam(handle, Param::MaxChannelCount, static_cast<float>(capacity));
    }
    pushChannelParams(*dest, handle, ctx);
    backend_->setParam(handle, Param::Enabled, dest->getEnabled() ? 1.0f : 0.0f);
  }
}

void SoundSystem::pushTimeState(x3d::nodes::X3DTimeDependentNode *tdn, NodeHandle handle) {
  const bool active = tdn->getIsActive();
  const bool paused = tdn->getIsPaused();
  backend_->setParam(handle, Param::PlaybackState,
                     !active ? 0.0f : paused ? 2.0f : 1.0f);
}

/** @brief Map the §16 BiquadTypeFilterChoices enum to the seam's FilterType. */
FilterType SoundSystem::mapFilterType(BiquadTypeFilterChoices t) {
  switch (t) {
  case BiquadTypeFilterChoices::LOWPASS: return FilterType::Lowpass;
  case BiquadTypeFilterChoices::HIGHPASS: return FilterType::Highpass;
  case BiquadTypeFilterChoices::BANDPASS: return FilterType::Bandpass;
  case BiquadTypeFilterChoices::LOWSHELF: return FilterType::Lowshelf;
  case BiquadTypeFilterChoices::HIGHSHELF: return FilterType::Highshelf;
  case BiquadTypeFilterChoices::PEAKING: return FilterType::Peaking;
  case BiquadTypeFilterChoices::NOTCH: return FilterType::Notch;
  case BiquadTypeFilterChoices::ALLPASS: return FilterType::Allpass;
  }
  return FilterType::Lowpass;
}

} // namespace x3d::runtime
