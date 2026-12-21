#include "SoundSystem.hpp"

#include "SoundFieldConstraints.hpp"
#include "dsp/SoundSystemDetail.hpp"

#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/ChannelMerger.hpp"
#include "x3d/nodes/ChannelSplitter.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/StreamAudioDestination.hpp"
#include "x3d/nodes/X3DSoundDestinationNode.hpp"

#include <algorithm>
#include <any>
#include <typeinfo>
#include <utility>

namespace x3d::runtime {

SoundSystem::SoundSystem(std::shared_ptr<AudioBackend> backend)
    : backend_(std::move(backend)) {}

void SoundSystem::attach(X3DNode *node, X3DExecutionContext &ctx) {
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

void SoundSystem::detach(X3DNode *node, X3DExecutionContext &ctx) {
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

void SoundSystem::setAudioOutputSink(AudioOutputSink sink) {
  outputSink_ = sink ? std::make_shared<AudioOutputSink>(std::move(sink)) : nullptr;
}

void SoundSystem::renderStreams(int frames, float sampleRate, int channels) {
  renderDestinationBatch(frames, sampleRate, channels, nullptr);
}

void SoundSystem::renderAllDestinations(int frames, float sampleRate, int channels,
                                        std::vector<std::vector<float>> &audible) {
  renderDestinationBatch(frames, sampleRate, channels, &audible);
}

void SoundSystem::renderMix(int frames, float sampleRate, int channels, std::vector<float> &out) {
  std::vector<std::vector<float>> blocks;
  renderDestinationBatch(frames, sampleRate, channels, &blocks);
  out.clear();
  for (const auto &block : blocks) {
    if (out.size() < block.size()) out.resize(block.size(), 0.0f);
    for (std::size_t i = 0; i < block.size(); ++i) out[i] += block[i];
  }
}

std::size_t SoundSystem::streamDestinationCount() const { return streamDestinations_.size(); }

std::string SoundSystem::mediaDeviceID(std::size_t destIndex) const {
  if (destIndex >= destinations_.size()) return {};
  for (const auto &[node, handle] : rootDest_)
    if (handle == destinations_[destIndex])
      if (auto *dest = dynamic_cast<const x3d::nodes::AudioDestination *>(node))
        return dest->getMediaDeviceID();
  return {};
}

void SoundSystem::renderStereo(int frames, float sampleRate, std::vector<float> &outLR,
                               std::size_t destIndex) {
  if (!backend_ || destIndex >= destinations_.size()) {
    outLR.clear();
    return;
  }
  backend_->renderStereo(destinations_[destIndex], frames, sampleRate, outLR);
  if (!zeroCapacity_.contains(destinations_[destIndex])) rendered_.insert(destinations_[destIndex]);
}

void SoundSystem::renderChannels(int frames, float sampleRate, int channels, std::vector<float> &out,
                                 std::size_t destIndex) {
  if (!backend_ || destIndex >= destinations_.size()) {
    out.clear();
    return;
  }
  backend_->renderChannels(destinations_[destIndex], frames, sampleRate,
                           std::clamp(channels, 1, kMaxAudioChannels), out);
  if (!zeroCapacity_.contains(destinations_[destIndex])) rendered_.insert(destinations_[destIndex]);
}

void SoundSystem::update(double now, X3DExecutionContext &ctx) {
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

void SoundSystem::render(int frames, float sampleRate, std::vector<float> &out,
                         std::size_t destIndex) {
  if (!backend_ || destIndex >= destinations_.size()) {
    out.clear();
    return;
  }
  backend_->render(destinations_[destIndex], frames, sampleRate, out);
  if (!zeroCapacity_.contains(destinations_[destIndex])) rendered_.insert(destinations_[destIndex]);
}

std::size_t SoundSystem::nodeCount() const { return map_.size(); }

std::size_t SoundSystem::destinationCount() const { return destinations_.size(); }

void SoundSystem::renderDestinationBatch(int frames, float sampleRate, int channels,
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
 * @brief Wire a node's authored inputs into `handle`: its children (a
 *        merger through one slot per child), a Sound's source, and a
 *        splitter's outputs. Records the lists so update() can rewire the
 *        node when a route or script changes them.
 */
void SoundSystem::wireInputs(X3DNode *node, NodeHandle handle) {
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

void SoundSystem::wireSplitterOutputs(x3d::nodes::ChannelSplitter &splitter, NodeHandle handle) {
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

SoundSystem::Routing SoundSystem::routingOf(X3DNode *node) {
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
void SoundSystem::releasePorts(X3DNode *node) {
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
void SoundSystem::rewireChanged() {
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
void SoundSystem::rewire(X3DNode *node) {
  const NodeHandle handle = inputHandle(node);
  if (handle == kInvalidNodeHandle) return;
  releasePorts(node);
  forgetPendingParent(handle);
  backend_->clearInputs(handle);
  wireInputs(node, handle);
}

void SoundSystem::rememberNode(X3DNode *node, NodeHandle handle) {
  if (map_.emplace(node, handle).second) nodeOrder_.push_back(node);
}

/** @brief The handle a node's inputs connect to: a Sound's panner, or its own. */
NodeHandle SoundSystem::inputHandle(X3DNode *node) const {
  if (const auto it = map_.find(node); it != map_.end()) return it->second;
  for (const auto &emitter : audibleEmitters_)
    if (emitter.node == node) return emitter.panner;
  return kInvalidNodeHandle;
}

void SoundSystem::releaseHandle(NodeHandle handle) {
  // A backend may recycle this handle while a child asset is still loading.
  forgetPendingParent(handle);
  backend_->removeNode(handle);
}

} // namespace x3d::runtime
