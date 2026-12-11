// Reads the ISO/IEC 19775-1 §16 audio graph and drives AudioBackend.
// A node's `children` are its inputs. Each edge connects child to parent.
// update() reads animated fields into setParam.
// DSP implementation and engine types remain private to the backend.
//
// Classic Sound (§16.4.17) uses a Destination <- ellipsoid Panner <- source
// graph. Camera pose, source pose, and world-scaled ellipsoid sizes cross as
// positions. AudioClip bytes are resolved and decoded into PCM once at
// Buffer creation; Pending fetches retry each tick. See ADR-0050.
// Playback follows the AudioClip lifecycle and pitch through MediaTimeSystem.
// BufferAudioSource (§16.4.5) preserves planar PCM channels, honors looping,
// and captures playbackRate x detune at activation. MovieTexture uses an
// injected movie-audio decoder and the same Buffer lifecycle path.
// StreamAudioSource and MicrophoneSource pull live PCM from a host opener;
// StreamAudioDestination graphs render to a host sink (AudioStreams.hpp).
#ifndef X3D_RUNTIME_SOUND_SYSTEM_HPP
#define X3D_RUNTIME_SOUND_SYSTEM_HPP

#include "SoundFieldConstraints.hpp"
#include "Attenuation.hpp"
#include "AudioBackend.hpp"
#include "AudioDecoder.hpp"
#include "AudioStreams.hpp"
#include "AssetResolver.hpp"

#include "X3DExecutionContext.hpp"
#include "MediaTimeSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/BiquadFilter.hpp"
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
#include "x3d/nodes/PeriodicWave.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/StreamAudioDestination.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/WaveShaper.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include "x3d/nodes/X3DTimeDependentNode.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <new>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <type_traits>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

/**
 * @brief One Sound or SpatialSound as a voice (§16.2.2), as SoundSystem
 *        ranked it on the last update.
 */
struct SoundVoice {
  /// The Sound or SpatialSound.
  const X3DNode *node = nullptr;
  /// Its destination index for render(), renderStereo() and renderChannels().
  std::size_t destination = 0;
  /// The authored priority, clamped to [0, 1].
  float priority = 0.0f;
  /// Its `enabled` field. A disabled voice is silent and never active.
  bool enabled = true;
  /// A classic Sound is audible only through a traversed scene placement.
  bool traversed = true;
  /// A source feeding it (through any processing nodes) is active and not paused.
  bool active = false;
  /// The latest startTime of its active sources.
  double startTime = 0.0;
  /// Its ranking level at the listener: intensity times ellipsoid attenuation
  /// for classic Sound. SpatialSound uses distance, cone, intensity and gain.
  double level = 0.0;
  /// Selected to play under maxVoices(); an unselected voice's destination
  /// is disabled and renders silence.
  bool playing = false;
};

/**
 * @brief Drives the §16 Sound audio graph through an abstract AudioBackend.
 * @details attach() walks an AudioDestination's `children` graph into backend
 *          nodes + connections; update() re-reads each node's animatable fields
 *          and pushes them as setParam. Inert (a clean no-op) when constructed
 *          without a backend, so the System can always be attached.
 */
class SoundSystem : public System {
public:
  /**
   * @brief Construct with the backend (null -> inert).
   * @param backend The audio DSP implementation. Shared so a test can hold it
   *        and so the System retains it for the graph's lifetime.
   */
  explicit SoundSystem(std::shared_ptr<AudioBackend> backend)
      : backend_(std::move(backend)) {}

  // System interface.

  /**
   * @brief Enroll an AudioDestination, Sound, SpatialSound, or ChannelSplitter.
   * @details Builds the upstream graph and wires any splitter outputs.
   *          Sound and SpatialSound get a synthetic destination and panner.
   *          A standalone splitter gets no render destination of its own.
   */
  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!backend_ || rootDest_.contains(node)) return;
    ctx_ = &ctx;

    if (auto *lps = dynamic_cast<x3d::nodes::ListenerPointSource *>(node)) {
      // §16.4.13: a scene listener is heard from without host registration.
      if (std::find(sceneListeners_.begin(), sceneListeners_.end(), lps) == sceneListeners_.end())
        sceneListeners_.push_back(lps);
      defaultListener_ = sceneListenerForLayer(nullptr, ctx);
      return;
    }

    if (auto *snd = dynamic_cast<x3d::nodes::Sound *>(node)) {
      // Classic Sound: Destination <- Ellipsoid Panner <- source.
      NodeParams dp;
      NodeHandle destHandle = backend_->createNode(NodeKind::Destination, dp);
      if (destHandle == kInvalidNodeHandle) return;
      NodeHandle panner = backend_->createNode(NodeKind::Panner, soundPannerParams(snd, ctx));
      if (panner == kInvalidNodeHandle) {
        backend_->removeNode(destHandle);
        return;
      }
      destinations_.push_back(destHandle);
      rootDest_[snd] = destHandle;
      auxiliary_[snd] = {destHandle, panner};
      backend_->connect(destHandle, panner);
      audibleEmitters_.push_back({snd, panner, {}, {}});
      wireInputs(snd, panner);
      return;
    }

    if (auto *dest = dynamic_cast<x3d::nodes::StreamAudioDestination *>(node)) {
      // A stream destination renders to the host sink, not the audible list.
      auto dp = channelParams(*dest);
      dp.enabled = dest->getEnabled();
      NodeHandle destHandle = backend_->createNode(NodeKind::Destination, dp);
      if (destHandle == kInvalidNodeHandle) return;
      rememberNode(dest, destHandle);
      rootDest_[dest] = destHandle;
      streamDestinations_.push_back({dest, destHandle});
      wireInputs(dest, destHandle);
      return;
    }

    if (auto *dest = dynamic_cast<x3d::nodes::AudioDestination *>(node)) {
      auto dp = channelParams(*dest);
      dp.enabled = dest->getEnabled();
      dp.maxChannelCount = dest->getMaxChannelCount();
      NodeHandle destHandle = backend_->createNode(NodeKind::Destination, dp);
      if (destHandle == kInvalidNodeHandle) return;
      rememberNode(dest, destHandle);
      rootDest_[dest] = destHandle;
      destinations_.push_back(destHandle);
      if (dp.maxChannelCount <= 0) zeroCapacity_.insert(destHandle);
      wireInputs(dest, destHandle);
      return;
    }

    if (auto *ss = dynamic_cast<x3d::nodes::SpatialSound *>(node)) {
      // SpatialSound: create a synthetic Destination + Panner, wire the
      // SpatialSound's audio children through the Panner.
      NodeParams dp;
      NodeHandle destHandle = backend_->createNode(NodeKind::Destination, dp);
      if (destHandle == kInvalidNodeHandle) return;
      const NodeHandle panner = buildChild(ss, destHandle);
      if (panner == kInvalidNodeHandle) {
        backend_->removeNode(destHandle);
        return;
      }
      audibleEmitters_.push_back({ss, panner, {}, {}});
      destinations_.push_back(destHandle);
      rootDest_[ss] = destHandle;
      auxiliary_[ss].push_back(destHandle);
    } else if (auto *splitter = dynamic_cast<x3d::nodes::ChannelSplitter *>(node)) {
      // A splitter can feed nodes under a destination through its outputs
      // even when the destination graph does not list the splitter as a child.
      buildChild(splitter, kInvalidNodeHandle);
    }
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (auto it = rootDest_.find(node); it != rootDest_.end()) {
      zeroCapacity_.erase(it->second);
      destinations_.erase(std::remove(destinations_.begin(), destinations_.end(), it->second),
                          destinations_.end());
      rootDest_.erase(it);
    }
    std::erase_if(streamDestinations_,
                  [node](const StreamDestination &d) { return d.node == node; });
    for (auto &mix : listenerMixes_) {
      const auto *listener = mix.first; // not a binding: the lambda captures it (clang 14)
      std::erase_if(mix.second, [&](const auto &entry) {
        if (listener != node &&
            std::find(entry.first.begin(), entry.first.end(), node) == entry.first.end()) return false;
        releasePlacementPanner(entry.second.handle);
        return true;
      });
    }
    listenerMixes_.erase(node);
    for (auto &emitter : audibleEmitters_) {
      std::erase_if(emitter.additional, [&](const auto &entry) {
        if (emitter.node != node &&
            std::find(entry.first.begin(), entry.first.end(), node) == entry.first.end()) return false;
        releasePlacementPanner(entry.second.handle);
        return true;
      });
      if (std::find(emitter.path.begin(), emitter.path.end(), node) != emitter.path.end()) {
        emitter.path.clear();
        spatialMotion_.erase(emitter.panner);
      }
    }
    std::erase_if(audibleEmitters_, [node](const auto &emitter) { return emitter.node == node; });
    const auto removed = [node](const auto &entry) { return entry.source == node; };
    std::erase_if(pendingMovies_, removed);
    fallbackPitch_.erase(dynamic_cast<x3d::nodes::AudioClip *>(node));
    fallbackSpeed_.erase(dynamic_cast<x3d::nodes::MovieTexture *>(node));
    if (auto *bas = dynamic_cast<x3d::nodes::BufferAudioSource *>(node)) {
      fallbackRate_.erase(bas);
      authoredBuffers_.erase(bas);
    }
    urlBuffers_.erase(node);
    mediaGeneration_.erase(node);
    std::erase(sceneListeners_, node);
    if (hostListener_ == node) hostListener_ = nullptr;
    defaultListener_ = sceneListenerForLayer(nullptr, ctx);
    releasePorts(node);
    routing_.erase(node);
    if (const auto m = map_.find(node); m != map_.end()) {
      waveforms_.erase(m->second);
      impulseRevisions_.erase(m->second);
      spatialMotion_.erase(m->second);
      streamInputs_.erase(m->second);
      tapInputs_.erase(m->second);
      releaseHandle(m->second);
      map_.erase(m);
      std::erase(nodeOrder_, node);
    }
    if (const auto it = auxiliary_.find(node); it != auxiliary_.end()) {
      for (NodeHandle h : it->second) releaseHandle(h);
      auxiliary_.erase(it);
    }
  }

  /**
   * @brief Override the listener for SpatialSound in every layer.
   * @details Without an override each layer uses its first enabled, active
   *          scene listener, or its viewer when it has none. Null drops the
   *          override. The node must outlive the override.
   */
  void setListener(x3d::nodes::ListenerPointSource *listener) { hostListener_ = listener; }

  /** @brief Listener for the default layer. Null means its current view. */
  [[nodiscard]] x3d::nodes::ListenerPointSource *listener() const noexcept {
    return hostListener_ ? hostListener_ : defaultListener_;
  }

  /** @brief Byte oracle for AudioClip urls (null -> no clip loads). */
  void setAssetResolver(extract::AssetResolver r) { resolver_ = std::move(r); }
  /** @brief AudioClip decoder (null / default -> clips stay silent). */
  void setAudioDecoder(AudioDecoder d) { decoder_ = std::move(d); }
  /** @brief MovieTexture audio decoder (null / default -> movies stay silent). */
  void setMovieAudioDecoder(AudioDecoder d) { movieAudioDecoder_ = std::move(d); }

  /**
   * @brief Live input opener for StreamAudioSource and MicrophoneSource
   *        (null -> those sources are silent). Reopens every attached source.
   */
  void setAudioInputOpener(AudioInputOpener opener) {
    inputOpener_ = std::move(opener);
    if (!backend_) return;
    for (const auto &[handle, request] : streamInputs_)
      backend_->setAudioInput(handle, openInput(request));
  }

  /** @brief Receiver for StreamAudioDestination blocks (null -> none render). */
  void setAudioOutputSink(AudioOutputSink sink) {
    outputSink_ = sink ? std::make_shared<AudioOutputSink>(std::move(sink)) : nullptr;
  }

  /**
   * @brief Render every StreamAudioDestination and pass each block to the sink.
   * @details `channels` is the interleaved width, 1 to kMaxAudioChannels
   *          (mono, stereo, quad and 5.1 mix by the speaker rules). A
   *          destination rendered here reports isActive TRUE on the next
   *          update while it is enabled. No-op without a backend or sink.
   */
  void renderStreams(int frames, float sampleRate, int channels = 2) {
    renderDestinationBatch(frames, sampleRate, channels, nullptr);
  }

  /**
   * @brief Render all audible destinations and any stream sinks in one block.
   * @details Audible buffers follow the same destination index order as
   *          renderChannels. Stream destinations are delivered to the current
   *          sink. Use this entry point to play and record the same block.
   */
  void renderAllDestinations(int frames, float sampleRate, int channels,
                             std::vector<std::vector<float>> &audible) {
    renderDestinationBatch(frames, sampleRate, channels, &audible);
  }

  /** @brief Number of attached StreamAudioDestination nodes. */
  std::size_t streamDestinationCount() const { return streamDestinations_.size(); }

  /**
   * @brief The mediaDeviceID of the indexed audible destination: the
   *        AudioDestination's authored device, empty for Sound and
   *        SpatialSound or an out-of-range index.
   */
  std::string mediaDeviceID(std::size_t destIndex = 0) const {
    if (destIndex >= destinations_.size()) return {};
    for (const auto &[node, handle] : rootDest_)
      if (handle == destinations_[destIndex])
        if (auto *dest = dynamic_cast<const x3d::nodes::AudioDestination *>(node))
          return dest->getMediaDeviceID();
    return {};
  }

  /**
   * @brief Render one AudioDestination's graph to a stereo interleaved buffer.
   * @details Renders the i-th enrolled destination (default the first).
   *          Inert (clears outLR) without a backend or destination.
   */
  void renderStereo(int frames, float sampleRate, std::vector<float> &outLR,
                    std::size_t destIndex = 0) {
    if (!backend_ || destIndex >= destinations_.size()) {
      outLR.clear();
      return;
    }
    backend_->renderStereo(destinations_[destIndex], frames, sampleRate, outLR);
    if (!zeroCapacity_.contains(destinations_[destIndex])) rendered_.insert(destinations_[destIndex]);
  }

  /**
   * @brief Render one destination's graph to `channels` interleaved channels
   *        (1 to kMaxAudioChannels), mixed by the speaker rules for mono,
   *        stereo, quad and 5.1 and discretely otherwise.
   * @details Renders the i-th enrolled destination (default the first).
   *          Lanes beyond the destination capacity are silent.
   *          Inert (clears `out`) without a backend or destination.
   */
  void renderChannels(int frames, float sampleRate, int channels, std::vector<float> &out,
                      std::size_t destIndex = 0) {
    if (!backend_ || destIndex >= destinations_.size()) {
      out.clear();
      return;
    }
    backend_->renderChannels(destinations_[destIndex], frames, sampleRate,
                             std::clamp(channels, 1, kMaxAudioChannels), out);
    if (!zeroCapacity_.contains(destinations_[destIndex])) rendered_.insert(destinations_[destIndex]);
  }

  /** @brief Copy the Analyser data from the most recent render of this node. */
  std::optional<AnalyserData> analyserData(x3d::nodes::Analyser &node) const {
    const auto it = map_.find(&node);
    return it == map_.end() ? std::nullopt : backend_->analyserData(it->second);
  }

  /**
   * @brief Re-read every mapped node's animatable fields -> setParam.
   * @details Param animation rides the inbound cascade: an author routes an
   *          interpolator into (e.g.) Gain.gain; the cascade writes the field;
   *          here we read the current field each tick and push it to the backend.
   *          Publishes changed analyser bin counts and channel output widths.
   */
  void update(double now, X3DExecutionContext &ctx) override {
    if (!backend_) return;
    ctx_ = &ctx;
    defaultListener_ = sceneListenerForLayer(nullptr, ctx);
    retryPending(pendingMovies_, &SoundSystem::loadMovieAudio);
    refreshMedia();
    refreshBufferSources();
    rewireChanged();
    for (X3DNode *node : nodeOrder_) pushParams(node, map_.at(node), now, ctx);
    std::optional<std::vector<X3DExecutionContext::SoundInstance>> instances;
    if (!audibleEmitters_.empty() || !listenerMixes_.empty()) instances = ctx.visibleSoundInstances();
    rankVoices(now, ctx, instances);
    updateListenerMixes(now, ctx, instances);
    // §16.4.3, §16.4.19: a destination is active while enabled and rendered
    // since the previous update.
    for (X3DNode *node : nodeOrder_) {
      auto *dest = dynamic_cast<x3d::nodes::X3DSoundDestinationNode *>(node);
      if (!dest) continue;
      const NodeHandle handle = rootDest_.at(node);
      const bool active = dest->getEnabled() && !zeroCapacity_.contains(handle) && rendered_.contains(handle);
      if (dest->getIsActive() != active)
        ctx.postOutputEvent(dest, "isActive", std::any(SFBool{active}));
    }
    rendered_.clear();
  }

  /**
   * @brief Render one AudioDestination's graph to a mono buffer (for tests/embed).
   * @details Renders the i-th enrolled AudioDestination (default the first).
   *          Inert (clears `out`) without a backend or destination.
   */
  void render(int frames, float sampleRate, std::vector<float> &out,
              std::size_t destIndex = 0) {
    if (!backend_ || destIndex >= destinations_.size()) {
      out.clear();
      return;
    }
    backend_->render(destinations_[destIndex], frames, sampleRate, out);
    if (!zeroCapacity_.contains(destinations_[destIndex])) rendered_.insert(destinations_[destIndex]);
  }

  std::size_t nodeCount() const { return map_.size(); }

  /**
   * @brief Play at most `count` Sound and SpatialSound voices at once
   *        (0, the default: no limit).
   * @details §16.2.2: on each update the active voices are ranked by
   *          decreasing priority, then, for priority above 0.5, by increasing
   *          time since startTime, then by decreasing level at the listener.
   *          The first `count` play; the destinations of the rest are
   *          disabled until they rank in again.
   */
  void setMaxVoices(std::size_t count) { maxVoices_ = count; }
  std::size_t maxVoices() const { return maxVoices_; }

  /** @brief Every enrolled Sound and SpatialSound, ranked as of the last
   *         update: active voices in §16.2.2 order, then inactive ones. */
  const std::vector<SoundVoice> &voices() const { return voices_; }

  std::size_t destinationCount() const { return destinations_.size(); }

private:
  void renderDestinationBatch(int frames, float sampleRate, int channels,
                              std::vector<std::vector<float>> *audible) {
    if (audible) audible->clear();
    if (!backend_ || (!audible && !outputSink_)) return;

    channels = std::clamp(channels, 1, kMaxAudioChannels);
    const auto sink = outputSink_;
    const auto streams = sink ? streamDestinations_ : std::vector<StreamDestination>{};
    std::vector<NodeHandle> handles;
    if (audible) handles = destinations_;
    const std::size_t audibleCount = handles.size();
    handles.reserve(audibleCount + streams.size());
    for (const auto &stream : streams) handles.push_back(stream.handle);

    std::vector<std::vector<float>> blocks;
    backend_->renderChannelsBatch(handles, frames, sampleRate, channels, blocks);
    if (audible) {
      audible->reserve(audibleCount);
      for (std::size_t i = 0; i < audibleCount; ++i) {
        if (!zeroCapacity_.contains(handles[i])) rendered_.insert(handles[i]);
        audible->push_back(std::move(blocks[i]));
      }
    }
    for (std::size_t i = 0; i < streams.size(); ++i) {
      const auto &stream = streams[i];
      // An earlier sink callback can detach a destination in this batch.
      const auto active = rootDest_.find(stream.node);
      if (active == rootDest_.end() || active->second != stream.handle) continue;
      rendered_.insert(stream.handle);
      AudioStreamOutput out;
      out.node = stream.node;
      out.streamIdentifier = &stream.node->getStreamIdentifier();
      out.mediaDeviceID = &stream.node->getMediaDeviceID();
      out.frames = std::max(0, frames);
      out.channels = channels;
      out.sampleRate = sampleRate;
      out.samples = &blocks[audibleCount + i];
      (*sink)(out);
    }
  }

  /**
   * @brief Create the backend node for one §16 node, recurse its children, and
   *        connect this node -> its parent.
   * @return The created handle (or kInvalidNodeHandle if the node is not a supported
   *         §16 node — it is skipped, its subtree not built).
   */
  NodeHandle buildChild(X3DNode *node, NodeHandle parent) {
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
      p.impulseResponse = convolver->getBuffer();
      p.normalize = convolver->getNormalize();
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
      const auto load = attachMedia(movie, parent, handle, pendingMovies_, &SoundSystem::loadMovieAudio);
      if (load != ClipLoad::Ready) return kInvalidNodeHandle;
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
   * @brief Wire a node's authored inputs into `handle`: its children (a
   *        merger through one slot per child), a Sound's source, and a
   *        splitter's outputs. Records the lists so update() can rewire the
   *        node when a route or script changes them.
   */
  void wireInputs(X3DNode *node, NodeHandle handle) {
    Routing routing = routingOf(node);
    routing_[node] = routing;
    if (auto *merger = dynamic_cast<x3d::nodes::ChannelMerger *>(node)) {
      const auto &children = merger->getChildren();
      const auto slots = std::min<std::size_t>(kMaxAudioChannels, children.size());
      for (std::size_t i = 0; i < slots; ++i) {
        // The input slot stays in place even when a child is null or loads later.
        const NodeHandle slot = backend_->createNode(NodeKind::Gain, {});
        if (slot == kInvalidNodeHandle) break;
        ports_[node].push_back(slot);
        buildChild(children[i].get(), slot);
        backend_->connect(handle, slot);
      }
    } else {
      for (X3DNode *child : routing.inputs) buildChild(child, handle);
    }
    if (auto *splitter = dynamic_cast<x3d::nodes::ChannelSplitter *>(node))
      wireSplitterOutputs(*splitter, handle);
    // Splitter taps feeding this node survive its rewiring.
    if (const auto taps = tapInputs_.find(handle); taps != tapInputs_.end())
      for (NodeHandle tap : taps->second) backend_->connect(handle, tap);
  }

  void wireSplitterOutputs(x3d::nodes::ChannelSplitter &splitter, NodeHandle handle) {
    const auto &outputs = splitter.getOutputs();
    for (std::size_t i = 0; i < outputs.size(); ++i) {
      const NodeHandle receiver = buildChild(outputs[i].get(), kInvalidNodeHandle);
      if (receiver == kInvalidNodeHandle) continue;
      NodeParams p;
      // An output beyond the bus is silent while enabled but still bypasses.
      p.channelSelection = i < kMaxAudioChannels ? static_cast<int>(i) : -1;
      p.enabled = splitter.getEnabled();
      const NodeHandle tap = backend_->createNode(NodeKind::ChannelSelector, p);
      if (tap == kInvalidNodeHandle) continue;
      ports_[&splitter].push_back(tap);
      tapInputs_[receiver].push_back(tap);
      backend_->connect(tap, handle);
      backend_->connect(receiver, tap);
    }
  }

  /** @brief The authored routing lists of a node, as identities. */
  struct Routing {
    std::vector<X3DNode *> inputs;
    std::vector<X3DNode *> outputs;
    bool operator==(const Routing &) const = default;
  };

  static Routing routingOf(X3DNode *node) {
    // AudioClip is a leaf. Avoid testing it against every graph node type.
    if (typeid(*node) == typeid(x3d::nodes::AudioClip)) return {};
    Routing r;
    if (auto *snd = dynamic_cast<x3d::nodes::Sound *>(node)) {
      // §16.4.17: `source` plus the additional audio-graph inputs in `children`.
      if (const auto &src = snd->getSource(); src && isClassicSoundSource(*src))
        r.inputs.push_back(src.get());
      for (const auto &child : snd->getChildren())
        if (child) r.inputs.push_back(child.get());
      return r;
    }
    for (const auto &child : childrenOf(node)) r.inputs.push_back(child.get());
    if (auto *splitter = dynamic_cast<x3d::nodes::ChannelSplitter *>(node))
      for (const auto &out : splitter->getOutputs()) r.outputs.push_back(out.get());
    return r;
  }

  /** @brief Release a merger's slots and a splitter's taps. */
  void releasePorts(X3DNode *node) {
    const auto it = ports_.find(node);
    if (it == ports_.end()) return;
    for (NodeHandle port : it->second) {
      for (auto &[receiver, taps] : tapInputs_) std::erase(taps, port);
      releaseHandle(port);
    }
    ports_.erase(it);
    std::erase_if(tapInputs_, [](const auto &entry) { return entry.second.empty(); });
  }

  /**
   * @brief Rewire every node whose children, source or outputs changed since
   *        it was wired. New inputs are built; dropped ones stop feeding it.
   */
  void rewireChanged() {
    std::vector<X3DNode *> changed;
    for (const auto &[node, routing] : routing_)
      if (routingOf(node) != routing) changed.push_back(node);
    // routing_ is unordered: rewire in handle order so the graph is the same
    // on every run.
    std::sort(changed.begin(), changed.end(), [this](X3DNode *a, X3DNode *b) {
      return inputHandle(a) < inputHandle(b);
    });
    for (X3DNode *node : changed) rewire(node);
  }

  /** @brief Drop a node's input connections and wire its current inputs. */
  void rewire(X3DNode *node) {
    const NodeHandle handle = inputHandle(node);
    if (handle == kInvalidNodeHandle) return;
    releasePorts(node);
    forgetPendingParent(handle);
    backend_->clearInputs(handle);
    wireInputs(node, handle);
  }

  /// The UrlRefreshSystem generation of `node` (0 without one).
  std::uint64_t refreshGeneration(const X3DNode *node) const {
    const auto *refresh = ctx_ ? ctx_->findSystem<UrlRefreshSystem>() : nullptr;
    return refresh ? refresh->generation(node) : 0;
  }

  void rememberNode(X3DNode *node, NodeHandle handle) {
    if (map_.emplace(node, handle).second) nodeOrder_.push_back(node);
  }

  static bool loadsFromUrl(const x3d::nodes::BufferAudioSource &node) {
    return node.getBuffer().empty() && !node.getUrl().empty();
  }

  /// Remember the refresh generation for a newly loaded AudioClip or MovieTexture.
  void noteLoaded(X3DNode *node) {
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
  void refreshMedia() {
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

  void replaceMediaBuffer(X3DNode *node, NodeHandle fresh) {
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

  /** @brief The handle a node's inputs connect to: a Sound's panner, or its own. */
  NodeHandle inputHandle(X3DNode *node) const {
    if (const auto it = map_.find(node); it != map_.end()) return it->second;
    for (const auto &emitter : audibleEmitters_)
      if (emitter.node == node) return emitter.panner;
    return kInvalidNodeHandle;
  }

  template <class ChannelNode>
  static NodeParams channelParams(const ChannelNode &node) {
    NodeParams p;
    p.gain = node.getGain();
    p.enabled = node.getEnabled();
    p.channelCountMode = channelMode(node.getChannelCountMode());
    p.channelInterpretation = channelInterpretation(node.getChannelInterpretation());
    if constexpr (std::is_base_of_v<x3d::nodes::X3DSoundProcessingNode, ChannelNode>)
      p.tailTime = tailSeconds(node);
    return p;
  }

  /**
   * @brief A processing node's tailTime in seconds; negative or non-finite is
   *        0. Gain and Analyser always have a zero tail (§16.4.12, §16.4.1).
   */
  static float tailSeconds(const x3d::nodes::X3DSoundProcessingNode &node) {
    if (dynamic_cast<const x3d::nodes::Gain *>(&node) ||
        dynamic_cast<const x3d::nodes::Analyser *>(&node))
      return 0.0f;
    const double t = node.getTailTime();
    return std::isfinite(t) && t > 0.0 ? static_cast<float>(t) : 0.0f;
  }

  static int oversampleFactor(core::WaveShaperOversampleChoices value) {
    switch (value) {
    case core::WaveShaperOversampleChoices::_2X: return 2;
    case core::WaveShaperOversampleChoices::_4X: return 4;
    case core::WaveShaperOversampleChoices::NONE: return 1;
    }
    return 1;
  }

  static ChannelCountMode channelMode(ChannelCountModeChoices mode) {
    switch (mode) {
    case ChannelCountModeChoices::CLAMPED_MAX: return ChannelCountMode::ClampedMax;
    case ChannelCountModeChoices::EXPLICIT: return ChannelCountMode::Explicit;
    case ChannelCountModeChoices::MAX: return ChannelCountMode::Max;
    }
    return ChannelCountMode::Max;
  }

  static ChannelInterpretation channelInterpretation(ChannelInterpretationChoices value) {
    return value == ChannelInterpretationChoices::DISCRETE
        ? ChannelInterpretation::Discrete : ChannelInterpretation::Speakers;
  }

  template <class ChannelNode>
  static void publishChannelCount(ChannelNode &node, int count, X3DExecutionContext &ctx) {
    if (count >= 0 && node.getChannelCount() != count)
      ctx.postOutputEvent(&node, "channelCount", std::any(SFInt32{count}));
  }

  template <class ChannelNode>
  AudioMeasurements pushChannelParams(ChannelNode &node, NodeHandle handle, X3DExecutionContext &ctx) {
    backend_->setParam(handle, Param::Gain, node.getGain());
    backend_->setParam(handle, Param::ChannelCountMode,
                       static_cast<float>(channelMode(node.getChannelCountMode())));
    backend_->setParam(handle, Param::ChannelInterpretation,
                       static_cast<float>(channelInterpretation(node.getChannelInterpretation())));
    const auto meters = backend_->measurements(handle);
    publishChannelCount(node, meters.channelCount, ctx);
    return meters;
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
  static const x3d::nodes::PeriodicWave *periodicWaveFor(
      const x3d::nodes::OscillatorSource *osc) {
    // §16.3.3: a disabled PeriodicWave is not used, so the oscillator plays a sine.
    const auto *wave = dynamic_cast<const x3d::nodes::PeriodicWave *>(osc->getPeriodicWave().get());
    return wave && wave->getEnabled() ? wave : nullptr;
  }

  /**
   * @brief Re-send `osc`'s waveform when its periodicWave field, or the wave
   *        node's type/options, changed since it was last sent.
   */
  void pushWaveform(const x3d::nodes::OscillatorSource *osc, NodeHandle handle) {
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
  static void applyPeriodicWave(NodeParams &p, const x3d::nodes::PeriodicWave &w) {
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

  /** @brief A §16 node's `children` (its inputs), empty for an OscillatorSource. */
  static MFNode childrenOf(X3DNode *node) {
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

  void pushAudioClipParams(x3d::nodes::AudioClip *clip, NodeHandle handle,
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

  /** @brief Push a node's current animatable fields to the backend (per tick). */
  void pushParams(X3DNode *node, NodeHandle handle, double now, X3DExecutionContext &ctx) {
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
      backend_->setParam(handle, Param::PlaybackState, !active ? 0.0f : paused ? 2.0f : 1.0f);
      const auto *media = ctx_ ? ctx_->findSystem<MediaTimeSystem>() : nullptr;
      if (!active) fallbackSpeed_[movie] = movie->getSpeed() * movie->getPitch();
      // MediaTimeSystem holds pitch while the movie is active, so it is the captured value.
      backend_->setParam(handle, Param::PlaybackRate,
                         media ? static_cast<float>(media->playbackRate(movie) * movie->getPitch())
                               : fallbackSpeed_[movie]);
      backend_->setParam(handle, Param::Gain, movie->getGain());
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

  static AudioStreamRequest streamRequest(const X3DNode *node) {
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

  AudioInputCallback openInput(const AudioStreamRequest &r) const {
    return inputOpener_ ? inputOpener_(r) : AudioInputCallback{};
  }

  NodeHandle createStream(const X3DNode *node, float gain, bool enabled) {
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
  void pushStream(x3d::nodes::X3DSoundSourceNode &src, NodeHandle handle) {
    backend_->setParam(handle, Param::Gain, src.getGain());
    backend_->setParam(handle, Param::Enabled, src.getEnabled() ? 1.0f : 0.0f);
    pushTimeState(&src, handle);
    auto request = streamRequest(&src);
    auto &sent = streamInputs_[handle];
    if (sent == request) return;
    backend_->setAudioInput(handle, openInput(request));
    sent = std::move(request);
  }

  void pushTimeState(x3d::nodes::X3DTimeDependentNode *tdn, NodeHandle handle) {
    const bool active = tdn->getIsActive();
    const bool paused = tdn->getIsPaused();
    backend_->setParam(handle, Param::PlaybackState,
                       !active ? 0.0f : paused ? 2.0f : 1.0f);
  }

  /** @brief Map the §16 BiquadTypeFilterChoices enum to the seam's FilterType. */
  static FilterType mapFilterType(BiquadTypeFilterChoices t) {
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

  /** @brief Map the §16 DistanceModelChoices enum to the seam's DistanceModel. */
  static DistanceModel mapDistanceModel(DistanceModelChoices dm) {
    switch (dm) {
    case DistanceModelChoices::LINEAR:      return DistanceModel::Linear;
    case DistanceModelChoices::INVERSE:     return DistanceModel::Inverse;
    case DistanceModelChoices::EXPONENTIAL: return DistanceModel::Exponential;
    }
    return DistanceModel::Inverse;
  }

  /**
   * @brief Build a NodeParams for a Panner from a SpatialSound + optional
   *        ListenerPointSource. positions only — no precomputed gain/pan
   *        coefficient (seam-purity contract).
   * @details This is SDK-side plumbing: read the X3D SFRotation axis-angle from
   *          the listener, apply it to the default forward (0,0,-1) and up
   *          (0,1,0) vectors, and write the resulting unit vectors into the
   *          NodeParams. All spatial DSP (distance model, azimuth, pan law)
   *          is performed inside the backend from these positions.
   */
  static NodeParams buildPannerParams(x3d::nodes::SpatialSound *ss,
                                      x3d::nodes::ListenerPointSource *listener,
                                      const X3DExecutionContext &ctx,
                                      const X3DExecutionContext::SoundPlacement *placement = nullptr) {
    NodeParams p;

    // Source position: SpatialSound.location (SFVec3f).
    const Mat4 sourceWorld = placement ? placement->world : ctx.worldTransformAny(ss);
    const SFVec3f loc = sourceWorld.transformPoint(ss->getLocation());
    const auto direction = sourceWorld.transformDirection(ss->getDirection());
    p.direction[0] = direction.x; p.direction[1] = direction.y; p.direction[2] = direction.z;
    p.coneInnerAngle = ss->getConeInnerAngle();
    p.coneOuterAngle = ss->getConeOuterAngle();
    p.coneOuterGain = ss->getConeOuterGain();
    // §16.3.3: a disabled SpatialSound produces no sound.
    p.gain = !ss->getEnabled() ? 0.0f : ss->getGain() * (listener ? listener->getGain() : 1.0f);
    p.intensity = ss->getIntensity();
    p.spatialize = ss->getSpatialize();
    p.sourcePosition[0] = loc.x;
    p.sourcePosition[1] = loc.y;
    p.sourcePosition[2] = loc.z;

    // Distance model parameters.
    p.distanceModel      = mapDistanceModel(ss->getDistanceModel());
    p.referenceDistance  = ss->getReferenceDistance();
    p.maxDistance        = ss->getMaxDistance();
    p.rolloffFactor      = ss->getRolloffFactor();
    p.dopplerEnabled = ss->getDopplerEnabled() || (listener && listener->getDopplerEnabled());
    p.hrtf = ss->getEnableHRTF();
    p.interauralDistance = listener ? listener->getInterauralDistance() : 0.0f;

    const Mat4 pose = listener ? listenerPose(*listener, ctx)
                               : ctx.viewMatrix(placement ? placement->layer : ctx.layerOf(ss)).inverse();
    applyListenerPose(p, pose);
    return p;
  }

  static Mat4 listenerPose(const x3d::nodes::ListenerPointSource &listener,
                           const X3DExecutionContext &ctx) {
    if (listener.getTrackCurrentView())
      return ctx.viewMatrix(ctx.layerOf(&listener)).inverse();
    const auto orientation = listener.getOrientation();
    const auto rotation = std::hypot(orientation.x, orientation.y, orientation.z) > 1e-12
        ? Mat4::rotation(orientation) : Mat4::identity();
    return ctx.worldTransformAny(&listener) * Mat4::translation(listener.getPosition()) * rotation;
  }

  static void applyListenerPose(NodeParams &p, const Mat4 &pose) {
    const auto eye = pose.transformPoint({0, 0, 0});
    const auto forward = pose.transformDirection({0, 0, -1});
    const auto up = pose.transformDirection({0, 1, 0});
    p.listenerPosition[0] = eye.x; p.listenerPosition[1] = eye.y; p.listenerPosition[2] = eye.z;
    p.listenerForward[0] = forward.x; p.listenerForward[1] = forward.y; p.listenerForward[2] = forward.z;
    p.listenerUp[0] = up.x; p.listenerUp[1] = up.y; p.listenerUp[2] = up.z;
  }

  /// Speed of sound in m/s; a per-tick step at or above it is a jump.
  static constexpr double kDopplerJumpSpeed = 343.0;

  struct PoseSample {
    double time;
    std::uint64_t tick;
    SFVec3f source;
    SFVec3f listener;
    const x3d::nodes::X3DNode *view = nullptr; // bound viewpoint a tracking listener follows
    const x3d::nodes::ListenerPointSource *listenerNode = nullptr;
  };
  struct Motion {
    std::optional<PoseSample> previous;
    std::optional<PoseSample> current;
  };

  void pushSpatialSound(x3d::nodes::SpatialSound &node, NodeHandle handle,
                        double now, X3DExecutionContext &ctx,
                        x3d::nodes::ListenerPointSource *listener) {
    const NodeParams p = buildPannerParams(&node, listener, ctx);
    pushListenerPanner(node, handle, now, ctx, listener, p);
  }

  void pushListenerPanner(const X3DNode &emitter, NodeHandle handle,
                          double now, const X3DExecutionContext &ctx,
                          const x3d::nodes::ListenerPointSource *listener, const NodeParams &p,
                          const X3DExecutionContext::SoundPlacement *placement = nullptr) {
    const auto *layer = listener ? ctx.layerOf(listener)
        : placement ? placement->layer : ctx.layerOf(&emitter);
    const auto *view = listener && !listener->getTrackCurrentView() ? nullptr : ctx.boundViewpoint(layer);
    const PoseSample sample{now, ctx.tickGeneration(),
                            {p.sourcePosition[0], p.sourcePosition[1], p.sourcePosition[2]},
                            {p.listenerPosition[0], p.listenerPosition[1], p.listenerPosition[2]},
                            view, listener};
    auto &motion = spatialMotion_[handle];
    if (motion.current &&
        (motion.current->tick != sample.tick || motion.current->time != sample.time))
      motion.previous = motion.current;
    // A listener or viewpoint switch is a jump for this panner.
    if (motion.previous && (motion.previous->view != sample.view ||
                            motion.previous->listenerNode != sample.listenerNode))
      motion.previous.reset();
    motion.current = sample;

    SFVec3f sourceVelocity{}, listenerVelocity{};
    if (motion.previous && now > motion.previous->time) {
      const double dt = now - motion.previous->time;
      // Motion at or above the speed of sound has no finite Doppler ratio. A
      // step that fast is a jump (a teleporting Transform, a viewpoint jump or
      // a write to its position), so it contributes no velocity.
      const auto velocity = [dt](const SFVec3f &current, const SFVec3f &previous) {
        const SFVec3f v{static_cast<float>((double(current.x) - previous.x) / dt),
                        static_cast<float>((double(current.y) - previous.y) / dt),
                        static_cast<float>((double(current.z) - previous.z) / dt)};
        const double speed = std::hypot(double(v.x), double(v.y), double(v.z));
        return std::isfinite(speed) && speed < kDopplerJumpSpeed ? v : SFVec3f{};
      };
      sourceVelocity = velocity(sample.source, motion.previous->source);
      listenerVelocity = velocity(sample.listener, motion.previous->listener);
    }
    pushPannerPose(handle, p);
    backend_->setParam(handle, Param::Gain, p.gain);
    backend_->setParam(handle, Param::DistanceModel, static_cast<float>(p.distanceModel));
    backend_->setParam(handle, Param::ReferenceDistance, p.referenceDistance);
    backend_->setParam(handle, Param::MaxDistance, p.maxDistance);
    backend_->setParam(handle, Param::RolloffFactor, p.rolloffFactor);
    backend_->setParam(handle, Param::ConeInnerAngle, p.coneInnerAngle);
    backend_->setParam(handle, Param::ConeOuterAngle, p.coneOuterAngle);
    backend_->setParam(handle, Param::ConeOuterGain, p.coneOuterGain);
    backend_->setParam(handle, Param::DopplerEnabled, p.dopplerEnabled ? 1.0f : 0.0f);
    backend_->setParam(handle, Param::Hrtf, p.hrtf ? 1.0f : 0.0f);
    backend_->setParam(handle, Param::InterauralDistance, p.interauralDistance);
    backend_->setParam(handle, Param::SourceVelocityX, sourceVelocity.x);
    backend_->setParam(handle, Param::SourceVelocityY, sourceVelocity.y);
    backend_->setParam(handle, Param::SourceVelocityZ, sourceVelocity.z);
    backend_->setParam(handle, Param::ListenerVelocityX, listenerVelocity.x);
    backend_->setParam(handle, Param::ListenerVelocityY, listenerVelocity.y);
    backend_->setParam(handle, Param::ListenerVelocityZ, listenerVelocity.z);
  }

  struct PlacementVoice {
    NodeHandle handle;
    std::vector<NodeHandle> inputs;
  };

  void releasePlacementPanner(NodeHandle handle) {
    spatialMotion_.erase(handle);
    releaseHandle(handle);
  }

  void updatePlacementInputs(X3DNode &emitter, PlacementVoice &placement) {
    std::vector<NodeHandle> inputs;
    for (X3DNode *input : routingOf(&emitter).inputs) {
      const auto mapped = map_.find(input);
      if (mapped != map_.end()) inputs.push_back(mapped->second);
    }
    if (const auto taps = tapInputs_.find(inputHandle(&emitter)); taps != tapInputs_.end())
      inputs.insert(inputs.end(), taps->second.begin(), taps->second.end());
    if (placement.inputs == inputs) return;
    backend_->clearInputs(placement.handle);
    for (NodeHandle input : inputs) backend_->connect(placement.handle, input);
    placement.inputs = std::move(inputs);
  }

  void mutePlacement(NodeHandle handle) {
    backend_->setParam(handle, Param::Gain, 0.0f);
    backend_->setParam(handle, Param::DopplerEnabled, 0.0f);
    spatialMotion_.erase(handle);
  }

  // Mix scene emitters from this listener's own pose. The panners share
  // authored audio nodes with the audible graph but keep independent DSP paths.
  void updateListenerMixes(double now, X3DExecutionContext &ctx,
                           const std::optional<std::vector<X3DExecutionContext::SoundInstance>> &instances) {
    if (listenerMixes_.empty()) return;
    const auto topology = ctx.sceneTopologyRevision();
    const bool topologyChanged = topology != listenerMixTopology_;
    listenerMixTopology_ = topology;
    for (X3DNode *node : nodeOrder_) {
      const auto mix = listenerMixes_.find(node);
      if (mix == listenerMixes_.end()) continue;
      auto *listener = dynamic_cast<x3d::nodes::ListenerPointSource *>(node);
      if (!listener) continue;
      const NodeHandle output = map_.at(node);
      const auto *layer = ctx.layerOf(listener);
      backend_->setParam(output, Param::Enabled,
                         listener->getEnabled() && listener->getIsActive() &&
                             !listener->getIsPaused() ? 1.0f : 0.0f);

      std::unordered_set<extract::PathKey, extract::PathKeyHash> current;
      const auto mixInstance = [&](const extract::PathKey &path,
                                   const X3DExecutionContext::SoundPlacement *placement) {
        auto *emitter = const_cast<X3DNode *>(path.back());
        if (!rootDest_.contains(emitter) && !map_.contains(emitter)) return;
        const auto *emitterLayer = placement ? placement->layer : ctx.layerOf(emitter);
        if (emitterLayer != layer) return;

        NodeParams p;
        if (auto *classic = dynamic_cast<x3d::nodes::Sound *>(emitter)) {
          p = soundPannerParams(classic, ctx, placement, listener);
          p.gain = classic->getEnabled() ? listener->getGain() : 0.0f;
          p.dopplerEnabled = listener->getDopplerEnabled();
        } else if (auto *spatial = dynamic_cast<x3d::nodes::SpatialSound *>(emitter)) {
          p = buildPannerParams(spatial, listener, ctx, placement);
        } else {
          return;
        }
        current.insert(path);
        auto entry = mix->second.find(path);
        if (entry == mix->second.end()) {
          p.independentPannerPath = true;
          const NodeHandle handle = backend_->createNode(NodeKind::Panner, p);
          if (handle == kInvalidNodeHandle) return;
          entry = mix->second.emplace(path, PlacementVoice{handle, {}}).first;
          backend_->connect(output, handle);
        }
        PlacementVoice &capture = entry->second;
        updatePlacementInputs(*emitter, capture);
        pushListenerPanner(*emitter, capture.handle, now, ctx, listener, p);
      };
      if (instances) {
        for (const auto &instance : *instances) mixInstance(instance.path, &instance.placement);
      } else {
        for (const auto &voice : voices_) mixInstance({voice.node}, nullptr);
      }
      std::erase_if(mix->second, [&](const auto &entry) {
        if (current.contains(entry.first)) return false;
        if (!topologyChanged) {
          // A Switch or LOD can temporarily hide a placement without detaching it.
          mutePlacement(entry.second.handle);
          return false;
        }
        releasePlacementPanner(entry.second.handle);
        return true;
      });
    }
  }

  // The active sources feeding `node`, through processing nodes: whether any
  // plays, and the latest startTime among them.
  static void activeSources(X3DNode *node, std::size_t depth,
                            std::unordered_set<const X3DNode *> &seen, bool &active,
                            double &startTime) {
    if (!node || depth > kMaxVoiceDepth || !seen.insert(node).second) return;
    if (dynamic_cast<x3d::nodes::X3DSoundSourceNode *>(node) != nullptr ||
        dynamic_cast<x3d::nodes::MovieTexture *>(node) != nullptr) {
      auto *tdn = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node);
      if (tdn && tdn->getIsActive() && !tdn->getIsPaused()) {
        startTime = active ? std::max(startTime, double(tdn->getStartTime()))
                           : double(tdn->getStartTime());
        active = true;
      }
      return;
    }
    for (X3DNode *input : routingOf(node).inputs)
      activeSources(input, depth + 1, seen, active, startTime);
  }

  /// Deepest audio graph followed when looking for a voice's sources.
  static constexpr std::size_t kMaxVoiceDepth = 64;

  using PlacementPanners = std::unordered_map<extract::PathKey, PlacementVoice, extract::PathKeyHash>;

  struct AudibleEmitter {
    X3DNode *node;
    NodeHandle panner;
    extract::PathKey path;
    PlacementPanners additional;
  };

  double updateAudiblePanners(AudibleEmitter &emitter, NodeHandle destination, double now,
                              X3DExecutionContext &ctx,
                              const std::vector<const X3DExecutionContext::SoundInstance *> &instances,
                              bool topologyChanged) {
    auto *classic = dynamic_cast<x3d::nodes::Sound *>(emitter.node);
    auto *spatial = dynamic_cast<x3d::nodes::SpatialSound *>(emitter.node);

    std::unordered_set<extract::PathKey, extract::PathKeyHash> current;
    for (const auto *instance : instances)
      if (instance) current.insert(instance->path);
    if (topologyChanged && !current.contains(emitter.path)) {
      emitter.path.clear();
      spatialMotion_.erase(emitter.panner);
    }
    std::erase_if(emitter.additional, [&](const auto &entry) {
      if (current.contains(entry.first)) return false;
      if (!topologyChanged) {
        mutePlacement(entry.second.handle);
        return false;
      }
      releasePlacementPanner(entry.second.handle);
      return true;
    });

    double level = 0.0;
    bool primaryTraversed = false;
    for (const auto *instance : instances) {
      const auto *placement = instance ? &instance->placement : nullptr;
      const auto *layer = placement ? placement->layer : ctx.layerOf(emitter.node);
      auto *listener = spatial ? (hostListener_ ? hostListener_ : sceneListenerForLayer(layer, ctx)) : nullptr;
      const NodeParams p = classic ? soundPannerParams(classic, ctx, placement)
                                   : buildPannerParams(spatial, listener, ctx, placement);

      NodeHandle handle = emitter.panner;
      if (instance) {
        const auto &path = instance->path;
        auto proxy = emitter.additional.find(path);
        if (proxy == emitter.additional.end() && emitter.path.empty()) emitter.path = path;
        if (emitter.path != path) {
          if (proxy == emitter.additional.end()) {
            const NodeHandle extra = backend_->createNode(NodeKind::Panner, p);
            if (extra == kInvalidNodeHandle) continue;
            proxy = emitter.additional.emplace(path, PlacementVoice{extra, {}}).first;
            backend_->connect(destination, extra);
          }
          updatePlacementInputs(*emitter.node, proxy->second);
          handle = proxy->second.handle;
        }
      }
      primaryTraversed |= handle == emitter.panner;
      if (classic) {
        pushPannerPose(handle, p);
        backend_->setParam(handle, Param::Gain, p.gain);
        level = std::max(level, p.intensity * ellipsoidAttenuation(p));
      } else {
        pushListenerPanner(*spatial, handle, now, ctx, listener, p, placement);
        level = std::max(level, listenerLevel(p));
      }
    }
    if (!primaryTraversed) mutePlacement(emitter.panner);
    return level;
  }

  // §16.2.2: rank the Sound and SpatialSound voices and enable the
  // destinations of those that fit under maxVoices_.
  void rankVoices(double now, X3DExecutionContext &ctx,
                  const std::optional<std::vector<X3DExecutionContext::SoundInstance>> &instances) {
    voices_.clear();
    auto add = [&](X3DNode *node, bool enabled, float priority, double level, bool traversed = true) {
      const auto dest = rootDest_.find(node);
      if (dest == rootDest_.end()) return;
      const auto at = std::find(destinations_.begin(), destinations_.end(), dest->second);
      if (at == destinations_.end()) return;
      SoundVoice v;
      v.node = node;
      v.destination = static_cast<std::size_t>(at - destinations_.begin());
      v.priority = std::isfinite(priority) ? std::clamp(priority, 0.0f, 1.0f) : 0.0f;
      v.level = level;
      std::unordered_set<const X3DNode *> seen;
      // §16.3.3: a disabled Sound or SpatialSound is silent and holds no voice.
      if (enabled && traversed) {
        activeSources(node, 0, seen, v.active, v.startTime);
        // §16.2.2 names the media in Sound.source as the recency key.
        if (const auto *classic = dynamic_cast<const x3d::nodes::Sound *>(node); v.active && classic) {
          const auto &source = classic->getSource();
          if (const auto *timed = dynamic_cast<const x3d::nodes::X3DTimeDependentNode *>(source.get());
              timed && isClassicSoundSource(*source))
            v.startTime = timed->getStartTime();
        }
      }
      v.enabled = enabled;
      v.traversed = traversed;
      voices_.push_back(v);
    };
    std::unordered_map<const X3DNode *, std::vector<const X3DExecutionContext::SoundInstance *>> byEmitter;
    if (instances)
      for (const auto &instance : *instances)
        byEmitter[instance.path.back()].push_back(&instance);
    const auto topology = ctx.sceneTopologyRevision();
    const bool topologyChanged = topology != audibleMixTopology_;
    audibleMixTopology_ = topology;
    for (auto &emitter : audibleEmitters_) {
      auto &placements = byEmitter[emitter.node];
      auto *classic = dynamic_cast<x3d::nodes::Sound *>(emitter.node);
      if (!instances || (!classic && !ctx.sceneNodes().contains(emitter.node)))
        placements.push_back(nullptr);
      const double level = updateAudiblePanners(emitter, rootDest_.at(emitter.node), now, ctx,
                                                placements, topologyChanged);
      const bool traversed = !placements.empty();
      if (classic)
        add(classic, classic->getEnabled(), classic->getPriority(), level, traversed);
      else if (auto *spatial = dynamic_cast<x3d::nodes::SpatialSound *>(emitter.node))
        add(spatial, spatial->getEnabled(), spatial->getPriority(), level, traversed);
    }
    // rootDest_ is unordered: start from destination order so ties stay put.
    std::sort(voices_.begin(), voices_.end(),
              [](const SoundVoice &a, const SoundVoice &b) { return a.destination < b.destination; });
    std::stable_sort(voices_.begin(), voices_.end(), [](const SoundVoice &a, const SoundVoice &b) {
      if (a.active != b.active) return a.active;
      if (a.priority != b.priority) return a.priority > b.priority;
      if (a.priority > 0.5f && a.startTime != b.startTime)
        return a.startTime > b.startTime;
      return a.level > b.level;
    });
    std::size_t playing = 0;
    for (SoundVoice &v : voices_) {
      v.playing = v.active && (maxVoices_ == 0 || playing < maxVoices_);
      if (v.playing) ++playing;
      // An inactive voice is silent anyway; keep it enabled so it starts
      // with its first block.
      // Disable only the destination output. It still pulls its inputs, so
      // traversal changes do not reset or freeze the playback position.
      const bool enabled = v.enabled && v.traversed && (maxVoices_ == 0 || v.playing || !v.active);
      backend_->setParam(destinations_[v.destination], Param::Enabled, enabled ? 1.0f : 0.0f);
    }
  }

  template<class Media>
  struct PendingSource {
    Media *source;
    std::vector<NodeHandle> parents;
  };
  enum class ClipLoad { Ready, Pending, Failed };

  // §16.4.5: computedPlaybackRate = playbackRate * 2^(detune/1200) (detune in
  // cents). A negative rate plays in reverse.
  static float bufferAudioRate(x3d::nodes::BufferAudioSource *bas) {
    return bas->getPlaybackRate() * std::pow(2.0f, bas->getDetune() / 1200.0f);
  }

  struct AuthoredBuffer {
    MFFloat samples;
    float rate;
    int channels;
  };

  NodeHandle createAuthoredBuffer(x3d::nodes::BufferAudioSource *bas) {
    const float rate = bas->getSampleRate();
    const int channels = std::max(1, bas->getNumberOfChannels());
    const NodeHandle handle = createBuffer(bas, bas->getBuffer(), rate, channels);
    if (handle != kInvalidNodeHandle)
      authoredBuffers_.insert_or_assign(bas, AuthoredBuffer{bas->getBuffer(), rate, channels});
    return handle;
  }

  void refreshBufferSources() {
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
  NodeHandle createBuffer(x3d::nodes::BufferAudioSource *bas, std::vector<float> samples,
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
  ClipLoad decodeAudioUrls(const MFString &urls, extract::AssetKind kind,
                           const AudioDecoder &decoder, DecodedAudio &audio,
                           std::string *selected = nullptr) {
    if (!resolver_ || !decoder) return ClipLoad::Pending;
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

  struct UrlBuffer {
    MFString urls;
    std::uint64_t generation;
    bool load;
    bool pending;
    std::string selected;
  };

  // An explicit URL or load change releases the old audio. Auto-refresh
  // keeps the last PCM while retrying and starts with the selected URL.
  template<class Source>
  NodeHandle updateUrlBuffer(Source *source) {
    const auto it = urlBuffers_.find(source);
    const bool load = source->getLoad();
    const auto &urls = source->getUrl();
    const auto generation = refreshGeneration(source);
    const bool changed = it == urlBuffers_.end() || it->second.urls != urls || it->second.load != load;
    if (!changed) {
      const bool refresh = !it->second.selected.empty() && it->second.generation != generation;
      if (!load || (!it->second.pending && !refresh)) return kInvalidNodeHandle;
    }

    auto requested = urls;
    auto candidates = requested;
    if (!changed && !it->second.selected.empty()) {
      const auto selected = std::find(candidates.begin(), candidates.end(), it->second.selected);
      if (selected != candidates.end()) std::rotate(candidates.begin(), selected, selected + 1);
    }

    DecodedAudio audio;
    std::string selected;
    const auto status = load ? decodeAudioUrls(candidates, extract::AssetKind::Audio, decoder_, audio, &selected)
                             : ClipLoad::Failed;
    const bool pending = status == ClipLoad::Pending;
    NodeHandle fresh = kInvalidNodeHandle;
    if (status == ClipLoad::Ready || changed) {
      fresh = createUrlBuffer(source, status == ClipLoad::Ready ? std::move(audio) : DecodedAudio{});
      if (fresh == kInvalidNodeHandle) return fresh;
    }
    if (pending && !changed) selected = it->second.selected;
    urlBuffers_.insert_or_assign(source, UrlBuffer{std::move(requested), generation, load, pending, std::move(selected)});
    return fresh;
  }

  NodeHandle createUrlBuffer(x3d::nodes::BufferAudioSource *source, DecodedAudio audio) {
    return createBuffer(source, std::move(audio.samples), audio.sampleRate, audio.channels);
  }

  float audioClipRate(x3d::nodes::AudioClip *clip) const {
    const auto *media = ctx_ ? ctx_->findSystem<MediaTimeSystem>() : nullptr;
    const float rate = media ? static_cast<float>(media->playbackRate(clip)) : fallbackPitch_.at(clip);
    return std::isfinite(rate) && rate > 0.0f ? rate : 1.0f;
  }

  NodeHandle createUrlBuffer(x3d::nodes::AudioClip *clip, DecodedAudio audio) {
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

  ClipLoad loadMovieAudio(x3d::nodes::MovieTexture *movie, NodeHandle &out) {
    if (!movie->getLoad()) return ClipLoad::Pending;
    DecodedAudio audio;
    const auto status = decodeAudioUrls(movie->getUrl(), extract::AssetKind::Movie,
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

  template<class Media, class Load>
  ClipLoad attachMedia(Media *source, NodeHandle parent, NodeHandle &handle,
                       std::vector<PendingSource<Media>> &pending, Load load) {
    for (auto &entry : pending) {
      if (entry.source == source) {
        entry.parents.push_back(parent);
        return ClipLoad::Pending;
      }
    }
    const auto result = (this->*load)(source, handle);
    if (result == ClipLoad::Pending) pending.push_back({source, {parent}});
    if (result == ClipLoad::Ready) noteLoaded(source);
    return result;
  }

  void releaseHandle(NodeHandle handle) {
    // A backend may recycle this handle while a child asset is still loading.
    forgetPendingParent(handle);
    backend_->removeNode(handle);
  }

  /** @brief A loading asset no longer connects to `handle` when it is ready. */
  void forgetPendingParent(NodeHandle handle) {
    const auto forgetParent = [handle](auto &pending) {
      for (auto &entry : pending) std::erase(entry.parents, handle);
      std::erase_if(pending, [](const auto &entry) { return entry.parents.empty(); });
    };
    forgetParent(pendingMovies_);
  }

  template<class Media, class Load>
  void retryPending(std::vector<PendingSource<Media>> &pending, Load load) {
    for (auto it = pending.begin(); it != pending.end();) {
      NodeHandle handle = kInvalidNodeHandle;
      const auto result = (this->*load)(it->source, handle);
      if (result == ClipLoad::Pending) { ++it; continue; }
      if (result == ClipLoad::Ready) {
        rememberNode(it->source, handle);
        noteLoaded(it->source);
        for (NodeHandle parent : it->parents)
          if (parent != kInvalidNodeHandle) backend_->connect(parent, handle);
      }
      it = pending.erase(it);
    }
  }

  // The Sound's world location / direction and the viewer pose, as geometry.
  // Pass the attenuation ray in the Sound's frame so it sees the authored ellipsoids.
  static NodeParams soundPannerParams(x3d::nodes::Sound *snd, X3DExecutionContext &ctx,
                                     const X3DExecutionContext::SoundPlacement *placement = nullptr,
                                     const x3d::nodes::ListenerPointSource *listener = nullptr) {
    NodeParams p;
    p.distanceModel = DistanceModel::Ellipsoid;
    const Mat4 w = placement ? placement->world : ctx.worldTransformAny(snd);
    const SFVec3f loc = w.transformPoint(snd->getLocation());
    const SFVec3f dir = w.transformDirection(snd->getDirection());
    p.sourcePosition[0] = loc.x; p.sourcePosition[1] = loc.y; p.sourcePosition[2] = loc.z;
    p.direction[0] = dir.x; p.direction[1] = dir.y; p.direction[2] = dir.z;
    p.minFront = snd->getMinFront();
    p.minBack = snd->getMinBack();
    p.maxFront = snd->getMaxFront();
    p.maxBack = snd->getMaxBack();
    p.intensity = snd->getIntensity();
    p.spatialize = snd->getSpatialize();
    // §35: a Sound is heard from the viewer of its own layer.
    const auto *layer = placement ? placement->layer : ctx.layerOf(snd);
    const Mat4 pose = listener ? listenerPose(*listener, ctx) : ctx.viewMatrix(layer).inverse();
    applyListenerPose(p, pose);
    const SFVec3f eye{p.listenerPosition[0], p.listenerPosition[1], p.listenerPosition[2]};
    // An affine transform scales every segment on this ray by the same amount.
    // The ratio between the two boundaries is therefore the same in local space.
    p.ellipsoidLocalDistance = std::numeric_limits<float>::infinity();
    if (const auto inverse = w.tryInverse()) {
      const SFVec3f ray = inverse->transformDirection(SFVec3f{eye.x - loc.x, eye.y - loc.y, eye.z - loc.z});
      const auto &axis = snd->getDirection();
      const double distance = std::hypot(double(ray.x), double(ray.y), double(ray.z));
      const double axisLength = std::hypot(double(axis.x), double(axis.y), double(axis.z));
      p.ellipsoidLocalDistance = static_cast<float>(distance);
      if (distance > 0 && axisLength > 0) {
        const double dot = double(ray.x) * axis.x + double(ray.y) * axis.y + double(ray.z) * axis.z;
        p.ellipsoidLocalCosine = static_cast<float>(dot / (distance * axisLength));
      }
    }
    return p;
  }

  void pushPannerPose(NodeHandle h, const NodeParams &p) {
    backend_->setParam(h, Param::DirectionX, p.direction[0]);
    backend_->setParam(h, Param::DirectionY, p.direction[1]);
    backend_->setParam(h, Param::DirectionZ, p.direction[2]);
    backend_->setParam(h, Param::Intensity, p.intensity);
    if (p.distanceModel == DistanceModel::Ellipsoid) {
      // §16.4.17: minFront..maxBack are inputOutput, so routes may animate them.
      backend_->setParam(h, Param::MinFront, p.minFront);
      backend_->setParam(h, Param::MinBack, p.minBack);
      backend_->setParam(h, Param::MaxFront, p.maxFront);
      backend_->setParam(h, Param::MaxBack, p.maxBack);
      backend_->setParam(h, Param::EllipsoidLocalDistance, p.ellipsoidLocalDistance);
      backend_->setParam(h, Param::EllipsoidLocalCosine, p.ellipsoidLocalCosine);
    }
    backend_->setParam(h, Param::PositionX, p.sourcePosition[0]);
    backend_->setParam(h, Param::PositionY, p.sourcePosition[1]);
    backend_->setParam(h, Param::PositionZ, p.sourcePosition[2]);
    backend_->setParam(h, Param::ListenerPositionX, p.listenerPosition[0]);
    backend_->setParam(h, Param::ListenerPositionY, p.listenerPosition[1]);
    backend_->setParam(h, Param::ListenerPositionZ, p.listenerPosition[2]);
    backend_->setParam(h, Param::ListenerForwardX, p.listenerForward[0]);
    backend_->setParam(h, Param::ListenerForwardY, p.listenerForward[1]);
    backend_->setParam(h, Param::ListenerForwardZ, p.listenerForward[2]);
    backend_->setParam(h, Param::ListenerUpX, p.listenerUp[0]);
    backend_->setParam(h, Param::ListenerUpY, p.listenerUp[1]);
    backend_->setParam(h, Param::ListenerUpZ, p.listenerUp[2]);
  }

  std::vector<AudibleEmitter> audibleEmitters_;
  std::uint64_t audibleMixTopology_ = 0;
  std::size_t maxVoices_ = 0;
  std::vector<SoundVoice> voices_;
  std::vector<PendingSource<x3d::nodes::MovieTexture>> pendingMovies_;
  std::unordered_map<x3d::nodes::AudioClip *, float> fallbackPitch_;
  std::unordered_map<x3d::nodes::MovieTexture *, float> fallbackSpeed_;
  std::unordered_map<x3d::nodes::BufferAudioSource *, float> fallbackRate_;
  std::unordered_map<x3d::nodes::BufferAudioSource *, AuthoredBuffer> authoredBuffers_;
  std::unordered_map<X3DNode *, UrlBuffer> urlBuffers_;
  // Oscillator handle -> the waveform last sent to the backend.
  struct WaveState {
    Waveform waveform = Waveform::Sine;
    std::vector<float> real, imag;
    bool operator==(const WaveState &) const = default;
  };
  std::unordered_map<NodeHandle, WaveState> waveforms_;
  std::unordered_map<NodeHandle, std::uint64_t> impulseRevisions_;
  std::unordered_map<NodeHandle, Motion> spatialMotion_;
  extract::AssetResolver resolver_;
  AudioDecoder decoder_;
  AudioDecoder movieAudioDecoder_;
  AudioInputOpener inputOpener_;
  std::shared_ptr<AudioOutputSink> outputSink_;
  // Stream source handle -> the request its current input was opened for.
  std::unordered_map<NodeHandle, AudioStreamRequest> streamInputs_;
  struct StreamDestination {
    x3d::nodes::StreamAudioDestination *node;
    NodeHandle handle;
  };
  std::vector<StreamDestination> streamDestinations_;
  // Destination handles rendered since the previous update (isActive).
  std::unordered_set<NodeHandle> rendered_;
  std::unordered_set<NodeHandle> zeroCapacity_;
  X3DExecutionContext *ctx_ = nullptr;

  std::shared_ptr<AudioBackend> backend_;
  // §16 node -> backend handle. unordered_map iteration order is unspecified, so
  // update() must stay order-independent (setParam is idempotent per node — it
  // is). Graph construction order (attach) is deterministic: it follows the
  // children recursion, not this map.
  std::unordered_map<X3DNode *, NodeHandle> map_;
  // Graph enrollment follows scene and input order. Keep event publication
  // independent of the iteration order of the pointer-keyed lookup table.
  std::vector<X3DNode *> nodeOrder_;
  std::unordered_map<X3DNode *, NodeHandle> rootDest_;
  std::unordered_map<X3DNode *, std::vector<NodeHandle>> auxiliary_;
  // Merger slots and splitter taps, rebuilt when the node is rewired.
  std::unordered_map<X3DNode *, std::vector<NodeHandle>> ports_;
  // Receiver handle -> the splitter taps that feed it.
  std::unordered_map<NodeHandle, std::vector<NodeHandle>> tapInputs_;
  // url-loaded media -> the UrlRefreshSystem generation of its Buffer's content.
  std::unordered_map<X3DNode *, std::uint64_t> mediaGeneration_;
  // The routing lists each node was last wired from.
  std::unordered_map<X3DNode *, Routing> routing_;
  std::vector<NodeHandle> destinations_;
  // Listener graph node -> its separately positioned scene emitters.
  std::unordered_map<X3DNode *, PlacementPanners> listenerMixes_;
  std::uint64_t listenerMixTopology_ = 0;
  // Listener nodes attach() saw, in scene order.
  std::vector<x3d::nodes::ListenerPointSource *> sceneListeners_;
  // setListener's override, ahead of the scene's listeners.
  x3d::nodes::ListenerPointSource *hostListener_ = nullptr;
  x3d::nodes::ListenerPointSource *defaultListener_ = nullptr;

  x3d::nodes::ListenerPointSource *sceneListenerForLayer(
      const X3DNode *layer, const X3DExecutionContext &ctx) const {
    for (auto *candidate : sceneListeners_)
      if (candidate->getEnabled() && candidate->getIsActive() && ctx.layerOf(candidate) == layer)
        return candidate;
    return nullptr;
  }

  x3d::nodes::ListenerPointSource *listenerFor(
      const X3DNode &source, const X3DExecutionContext &ctx) const {
    return hostListener_ ? hostListener_ : sceneListenerForLayer(ctx.layerOf(&source), ctx);
  }

};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SOUND_SYSTEM_HPP
