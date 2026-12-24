#include "SoundSystem.hpp"

#include "MediaTimeSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "dsp/SoundSystemDetail.hpp"

#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/MicrophoneSource.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/PeriodicWave.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <exception>
#include <new>
#include <utility>

namespace x3d::runtime {

void SoundSystem::setAssetResolver(extract::AssetResolver r) { resolver_ = std::move(r); }

void SoundSystem::setAudioDecoder(AudioDecoder d) { decoder_ = std::move(d); }

void SoundSystem::setMovieAudioDecoder(AudioDecoder d) { movieAudioDecoder_ = std::move(d); }

void SoundSystem::setAudioInputOpener(AudioInputOpener opener) {
  inputOpener_ = std::move(opener);
  if (!backend_) return;
  for (const auto &[handle, request] : streamInputs_)
    backend_->setAudioInput(handle, openInput(request));
}

/// The UrlRefreshSystem generation of `node` (0 without one).
std::uint64_t SoundSystem::refreshGeneration(const X3DNode *node) const {
  const auto *refresh = ctx_ ? ctx_->findSystem<UrlRefreshSystem>() : nullptr;
  return refresh ? refresh->generation(node) : 0;
}

bool SoundSystem::loadsFromUrl(const x3d::nodes::BufferAudioSource &node) {
  return node.getBuffer().empty() && !node.getUrl().empty();
}

/// Remember the refresh generation for a newly loaded AudioClip or MovieTexture.
void SoundSystem::noteLoaded(X3DNode *node) {
  mediaGeneration_[node] = refreshGeneration(node);
}

/**
 * @brief §9.3.2 autoRefresh (UrlRefreshSystem): decode a refreshed
 *        MovieTexture audio track again
 *        and swap the new Buffer in.
 * @details The url list is fetched from the top. A Pending fetch keeps the
 *          old Buffer and asks again next tick; a failed one keeps it. The
 *          nodes that take the media as an input are rewired to the new
 *          Buffer, which starts from the media's current lifecycle state.
 */
void SoundSystem::refreshMedia() {
  if (mediaGeneration_.empty()) return;
  std::vector<X3DNode *> due;
  for (const auto &[node, generation] : mediaGeneration_)
    if (generation != refreshGeneration(node) && map_.count(node)) due.push_back(node);
  std::sort(due.begin(), due.end(), [this](X3DNode *a, X3DNode *b) {
    return map_.at(a) < map_.at(b);
  });
  for (X3DNode *node : due) {
    NodeHandle fresh = kInvalidNodeHandle;
    const auto result = loadMovieAudio(dynamic_cast<x3d::nodes::MovieTexture *>(node), fresh);
    if (result == ClipLoad::Pending) continue;
    mediaGeneration_[node] = refreshGeneration(node);
    if (result != ClipLoad::Ready) continue;
    replaceMediaBuffer(node, fresh);
  }
}

void SoundSystem::replaceMediaBuffer(X3DNode *node, NodeHandle fresh) {
  const NodeHandle old = map_.at(node);
  map_[node] = fresh;
  std::vector<X3DNode *> receivers;
  for (const auto &[receiver, routing] : routing_)
    if (std::find(routing.inputs.begin(), routing.inputs.end(), node) != routing.inputs.end())
      receivers.push_back(receiver);
  std::sort(receivers.begin(), receivers.end(), [this](X3DNode *a, X3DNode *b) {
    return inputHandle(a) < inputHandle(b);
  });
  for (X3DNode *receiver : receivers) rewire(receiver);
  releaseHandle(old);
}

/**
 * @brief The PeriodicWave in `osc`'s periodicWave field, or null.
 * @details Read when the oscillator's backend node is created (attach()):
 *          the seam takes the waveform as a creation parameter, not a
 *          per-tick one. The four standard types map onto the seam's
 *          Waveform enum; CUSTOM carries the optionsReal/optionsImag
 *          harmonic terms. SoundSystem does no waveform math (the backend
 *          synthesizes).
 */
const x3d::nodes::PeriodicWave *SoundSystem::periodicWaveFor(
    const x3d::nodes::OscillatorSource *osc) {
  // §16.3.3: a disabled PeriodicWave is not used, so the oscillator plays a sine.
  const auto *wave = dynamic_cast<const x3d::nodes::PeriodicWave *>(osc->getPeriodicWave().get());
  return wave && wave->getEnabled() ? wave : nullptr;
}

/**
 * @brief Re-send `osc`'s waveform when its periodicWave field, or the wave
 *        node's type/options, changed since it was last sent.
 */
void SoundSystem::pushWaveform(const x3d::nodes::OscillatorSource *osc, NodeHandle handle) {
  NodeParams p;
  p.waveform = Waveform::Sine;
  if (const auto *w = periodicWaveFor(osc)) applyPeriodicWave(p, *w);
  WaveState now{p.waveform, p.optionsReal, p.optionsImag};
  auto &sent = waveforms_[handle];
  if (sent == now) return;
  sent = std::move(now);
  backend_->setWaveform(handle, p);
}

/** @brief Map a §16.4.18 PeriodicWave onto oscillator NodeParams. */
void SoundSystem::applyPeriodicWave(NodeParams &p, const x3d::nodes::PeriodicWave &w) {
  switch (w.getType()) {
  case PeriodicWaveTypeChoices::SINE:     p.waveform = Waveform::Sine;     break;
  case PeriodicWaveTypeChoices::SQUARE:   p.waveform = Waveform::Square;   break;
  case PeriodicWaveTypeChoices::SAWTOOTH: p.waveform = Waveform::Sawtooth; break;
  case PeriodicWaveTypeChoices::TRIANGLE: p.waveform = Waveform::Triangle; break;
  case PeriodicWaveTypeChoices::CUSTOM:
    p.optionsReal = w.getOptionsReal();
    p.optionsImag = w.getOptionsImag();
    // No authored harmonics -> the sine default (§16: periodicWave NULL).
    p.waveform = p.optionsReal.empty() && p.optionsImag.empty()
                     ? Waveform::Sine
                     : Waveform::Custom;
    break;
  }
}

void SoundSystem::pushAudioClipParams(x3d::nodes::AudioClip *clip, NodeHandle handle,
                                      const X3DExecutionContext &ctx) {
  // Playback follows the §8.2.4 lifecycle outputs (MediaTimeSystem).
  const bool active = clip->X3DTimeDependentNode::getIsActive();
  const bool paused = clip->X3DTimeDependentNode::getIsPaused();
  backend_->setParam(handle, Param::PlaybackState, !active ? 0.0f : paused ? 2.0f : 1.0f);
  // §16.4.2: retain the pitch captured at activation.
  if (!active) fallbackPitch_[clip] = clip->getPitch();
  backend_->setParam(handle, Param::PlaybackRate, audioClipRate(clip));
  backend_->setParam(handle, Param::Gain, clip->getGain());
  backend_->setParam(handle, Param::Loop, clip->getLoop() ? 1.0f : 0.0f);
  if (active && ctx.findSystem<MediaTimeSystem>())
    backend_->setBufferClock(handle, clip->getElapsedTime());
}

AudioStreamRequest SoundSystem::streamRequest(const X3DNode *node) {
  AudioStreamRequest r;
  r.node = node;
  if (auto *sas = dynamic_cast<const x3d::nodes::StreamAudioSource *>(node)) {
    r.kind = AudioStreamRequest::Kind::Stream;
    r.streamIdentifier = sas->getStreamIdentifier();
  } else if (auto *mic = dynamic_cast<const x3d::nodes::MicrophoneSource *>(node)) {
    r.kind = AudioStreamRequest::Kind::Microphone;
    r.mediaDeviceID = mic->getMediaDeviceID();
  }
  return r;
}

AudioInputCallback SoundSystem::openInput(const AudioStreamRequest &r) const {
  return inputOpener_ ? inputOpener_(r) : AudioInputCallback{};
}

NodeHandle SoundSystem::createStream(const X3DNode *node, float gain, bool enabled) {
  NodeParams p;
  p.gain = gain;
  p.enabled = enabled;
  auto request = streamRequest(node);
  p.input = openInput(request);
  const NodeHandle handle = backend_->createNode(NodeKind::Stream, p);
  if (handle != kInvalidNodeHandle) streamInputs_.emplace(handle, std::move(request));
  return handle;
}

/** @brief Per tick: level, lifecycle, and a reopen when the stream changes. */
void SoundSystem::pushStream(x3d::nodes::X3DSoundSourceNode &src, NodeHandle handle) {
  backend_->setParam(handle, Param::Gain, src.getGain());
  backend_->setParam(handle, Param::Enabled, src.getEnabled() ? 1.0f : 0.0f);
  pushTimeState(&src, handle);
  auto request = streamRequest(&src);
  auto &sent = streamInputs_[handle];
  if (sent == request) return;
  backend_->setAudioInput(handle, openInput(request));
  sent = std::move(request);
}

// §16.4.5: computedPlaybackRate = playbackRate * 2^(detune/1200) (detune in
// cents). A negative rate plays in reverse.
float SoundSystem::bufferAudioRate(x3d::nodes::BufferAudioSource *bas) {
  return bas->getPlaybackRate() * std::pow(2.0f, bas->getDetune() / 1200.0f);
}

NodeHandle SoundSystem::createAuthoredBuffer(x3d::nodes::BufferAudioSource *bas) {
  const float rate = bas->getSampleRate();
  const int channels = std::max(1, bas->getNumberOfChannels());
  const NodeHandle handle = createBuffer(bas, bas->getBuffer(), rate, channels);
  if (handle != kInvalidNodeHandle)
    authoredBuffers_.insert_or_assign(bas, AuthoredBuffer{bas->getBuffer(), rate, channels});
  return handle;
}

void SoundSystem::refreshBufferSources() {
  std::vector<X3DNode *> sources;
  for (X3DNode *node : nodeOrder_)
    if (dynamic_cast<x3d::nodes::AudioClip *>(node) || dynamic_cast<x3d::nodes::BufferAudioSource *>(node))
      sources.push_back(node);

  const auto sameSample = [](float a, float b) { return a == b || (std::isnan(a) && std::isnan(b)); };
  for (X3DNode *source : sources) {
    if (auto *clip = dynamic_cast<x3d::nodes::AudioClip *>(source)) {
      if (const auto fresh = updateUrlBuffer(clip); fresh != kInvalidNodeHandle)
        replaceMediaBuffer(clip, fresh);
      continue;
    }
    auto *bas = dynamic_cast<x3d::nodes::BufferAudioSource *>(source);
    NodeHandle fresh = kInvalidNodeHandle;
    if (loadsFromUrl(*bas)) {
      fresh = updateUrlBuffer(bas);
      if (fresh != kInvalidNodeHandle) authoredBuffers_.erase(bas);
    } else {
      const auto it = authoredBuffers_.find(bas);
      if (it != authoredBuffers_.end() && sameSample(it->second.rate, bas->getSampleRate()) &&
          it->second.channels == std::max(1, bas->getNumberOfChannels()) &&
          std::equal(it->second.samples.begin(), it->second.samples.end(),
                     bas->getBuffer().begin(), bas->getBuffer().end(), sameSample))
        continue;
      fresh = createAuthoredBuffer(bas);
      if (fresh != kInvalidNodeHandle) urlBuffers_.erase(bas);
    }
    if (fresh != kInvalidNodeHandle) replaceMediaBuffer(bas, fresh);
  }
}

// Publish duration from the PCM frame count and effective sample rate.
NodeHandle SoundSystem::createBuffer(x3d::nodes::BufferAudioSource *bas, std::vector<float> samples,
                                     float rate, int sourceChannels) {
  NodeParams bp;
  bp.sampleChannels = std::min(sourceChannels, kMaxAudioChannels);
  const std::size_t sourceFrames = samples.size() / sourceChannels;
  samples.resize(sourceFrames * bp.sampleChannels);
  bp.samples = std::move(samples);
  bp.sampleRate = rate > 0.0f ? rate : 44100.0f;
  bp.gain = bas->getGain();
  bp.loop = bas->getLoop();
  bp.stopAtEnd = true;
  bp.loopStart = bas->getLoopStart();
  bp.loopEnd = bas->getLoopEnd();
  const auto frames = static_cast<SFInt32>(sourceFrames);
  const NodeHandle handle = backend_->createNode(NodeKind::Buffer, bp);
  if (handle != kInvalidNodeHandle && ctx_) {
    if (sourceFrames != 0 && bas->getBuffer().empty() && bas->getSampleRate() != rate)
      ctx_->postEvent(bas, "sampleRate", std::any(SFFloat{rate}));
    const SFTime duration = rate > 0.0f ? static_cast<double>(sourceFrames) / rate : 0.0;
    if (bas->getBufferDuration() != duration)
      ctx_->postEvent(bas, "bufferDuration", std::any(duration));
    if (bas->getLength() != frames) ctx_->postOutputEvent(bas, "length", std::any(SFInt32{frames}));
    if (bas->getBufferlength() != frames)
      ctx_->postOutputEvent(bas, "bufferlength", std::any(SFInt32{frames}));
    // §16.4.5 spells it bufferLength; the UOM's bufferlength is kept for old scenes.
    if (bas->getBufferLength() != frames)
      ctx_->postOutputEvent(bas, "bufferLength", std::any(SFInt32{frames}));
    const SFInt32 channels = sourceFrames != 0 ? bp.sampleChannels : 0;
    if (bas->getChannelCount() != channels)
      ctx_->postOutputEvent(bas, "channelCount", std::any(channels));
  }
  return handle;
}

// A pending candidate keeps precedence. Fetch and decode failures make
// only that candidate uninterpretable and allow the remaining URLs.
SoundSystem::ClipLoad SoundSystem::decodeAudioUrls(const X3DNode *source, const MFString &urls, extract::AssetKind kind,
                                                   const AudioDecoder &decoder, DecodedAudio &audio,
                                                   std::string *selected) {
  if (!resolver_ || !decoder) return ClipLoad::Pending;
  const extract::RefreshScope refreshing(ctx_ ? refreshTickOf(*ctx_, source) : 0);
  for (const auto &url : urls) {
    if (url.empty()) continue;
    try {
      const auto result = resolver_(url, kind);
      if (result.pending()) return ClipLoad::Pending;
      if (!result.ready()) continue;
      audio = decoder(result.bytes);
      if (audio.duration() > 0.0 && std::isfinite(audio.sampleRate)) {
        if (selected) *selected = url;
        return ClipLoad::Ready;
      }
    } catch (const std::bad_alloc &) {
      throw;
    } catch (const std::exception &) {
      // A transport or decoder may report rejection by throwing.
    }
  }
  return ClipLoad::Failed;
}

NodeHandle SoundSystem::createUrlBuffer(x3d::nodes::BufferAudioSource *source, DecodedAudio audio) {
  return createBuffer(source, std::move(audio.samples), audio.sampleRate, audio.channels);
}

float SoundSystem::audioClipRate(x3d::nodes::AudioClip *clip) const {
  const auto *media = ctx_ ? ctx_->findSystem<MediaTimeSystem>() : nullptr;
  const float rate = media ? static_cast<float>(media->playbackRate(clip)) : fallbackPitch_.at(clip);
  return std::isfinite(rate) && rate > 0.0f ? rate : 1.0f;
}

NodeHandle SoundSystem::createUrlBuffer(x3d::nodes::AudioClip *clip, DecodedAudio audio) {
  const SFTime duration = audio.duration();
  NodeParams bp;
  bp.sampleChannels = audio.channels;
  bp.samples = std::move(audio.samples);
  bp.sampleRate = audio.sampleRate;
  bp.gain = clip->getGain();
  bp.loop = clip->getLoop();
  bp.stopAtEnd = true;
  if (duration > 0.0 && clip->getIsActive()) {
    const double sourceTime = clip->getElapsedTime() * audioClipRate(clip);
    if (std::isfinite(sourceTime) && sourceTime > 0.0) {
      const double offset = bp.loop ? std::fmod(sourceTime, duration) : sourceTime;
      bp.bufferStartFrame = offset * bp.sampleRate;
    }
  }
  const auto handle = backend_->createNode(NodeKind::Buffer, bp);
  if (handle != kInvalidNodeHandle && ctx_ &&
      (clip->getDuration_changed() != duration || (duration > 0.0 && !urlBuffers_.contains(clip))))
    ctx_->postOutputEvent(clip, "duration_changed", std::any(duration));
  return handle;
}

SoundSystem::ClipLoad SoundSystem::loadMovieAudio(x3d::nodes::MovieTexture *movie, NodeHandle &out) {
  if (!movie->getLoad()) return ClipLoad::Pending;
  DecodedAudio audio;
  const auto status = decodeAudioUrls(movie, movie->getUrl(), extract::AssetKind::Movie,
                                      movieAudioDecoder_, audio);
  if (status != ClipLoad::Ready) return status;
  NodeParams bp;
  bp.sampleChannels = audio.channels;
  bp.samples = std::move(audio.samples);
  bp.sampleRate = audio.sampleRate;
  bp.gain = movie->getGain();
  out = backend_->createNode(NodeKind::Buffer, bp);
  // X3D 4.1 MovieTexture.hasSound: an audio track decoded, so the file
  // has one. FALSE is the host's to report (reportMovieHasSound): a decode
  // failure does not prove the file has no audio.
  if (ctx_ && !movie->getHasSound())
    ctx_->postOutputEvent(movie, "hasSound", std::any(SFBool{true}));
  return out == kInvalidNodeHandle ? ClipLoad::Failed : ClipLoad::Ready;
}

/** @brief A loading asset no longer connects to `handle` when it is ready. */
void SoundSystem::forgetPendingParent(NodeHandle handle) {
  const auto forgetParent = [handle](auto &pending) {
    for (auto &entry : pending) std::erase(entry.parents, handle);
    std::erase_if(pending, [](const auto &entry) { return entry.parents.empty(); });
  };
  forgetParent(pendingMovies_);
}

} // namespace x3d::runtime
