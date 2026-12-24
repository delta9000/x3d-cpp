#include "SoundSystem.hpp"

#include "Attenuation.hpp"
#include "SoundFieldConstraints.hpp"

#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include "x3d/nodes/X3DTimeDependentNode.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace x3d::runtime {

void SoundSystem::setListener(x3d::nodes::ListenerPointSource *listener) { hostListener_ = listener; }

x3d::nodes::ListenerPointSource *SoundSystem::listener() const noexcept {
  return hostListener_ ? hostListener_ : defaultListener_;
}

void SoundSystem::setMaxVoices(std::size_t count) { maxVoices_ = count; }

std::size_t SoundSystem::maxVoices() const { return maxVoices_; }

const std::vector<SoundVoice> &SoundSystem::voices() const { return voices_; }

/** @brief Map the §16 DistanceModelChoices enum to the seam's DistanceModel. */
DistanceModel SoundSystem::mapDistanceModel(DistanceModelChoices dm) {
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
NodeParams SoundSystem::buildPannerParams(x3d::nodes::SpatialSound *ss,
                                          x3d::nodes::ListenerPointSource *listener,
                                          const X3DExecutionContext &ctx,
                                          const X3DExecutionContext::SoundPlacement *placement) {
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

Mat4 SoundSystem::listenerPose(const x3d::nodes::ListenerPointSource &listener,
                               const X3DExecutionContext &ctx) {
  if (listener.getTrackCurrentView())
    return ctx.viewMatrix(ctx.layerOf(&listener)).inverse();
  const auto orientation = listener.getOrientation();
  const auto rotation = std::hypot(orientation.x, orientation.y, orientation.z) > 1e-12
      ? Mat4::rotation(orientation) : Mat4::identity();
  return ctx.worldTransformAny(&listener) * Mat4::translation(listener.getPosition()) * rotation;
}

void SoundSystem::applyListenerPose(NodeParams &p, const Mat4 &pose) {
  const auto eye = pose.transformPoint({0, 0, 0});
  const auto forward = pose.transformDirection({0, 0, -1});
  const auto up = pose.transformDirection({0, 1, 0});
  p.listenerPosition[0] = eye.x; p.listenerPosition[1] = eye.y; p.listenerPosition[2] = eye.z;
  p.listenerForward[0] = forward.x; p.listenerForward[1] = forward.y; p.listenerForward[2] = forward.z;
  p.listenerUp[0] = up.x; p.listenerUp[1] = up.y; p.listenerUp[2] = up.z;
}

void SoundSystem::pushSpatialSound(x3d::nodes::SpatialSound &node, NodeHandle handle,
                                   double now, X3DExecutionContext &ctx,
                                   x3d::nodes::ListenerPointSource *listener) {
  const NodeParams p = buildPannerParams(&node, listener, ctx);
  pushListenerPanner(node, handle, now, ctx, listener, p);
}

void SoundSystem::pushListenerPanner(const X3DNode &emitter, NodeHandle handle,
                                     double now, const X3DExecutionContext &ctx,
                                     const x3d::nodes::ListenerPointSource *listener, const NodeParams &p,
                                     const X3DExecutionContext::SoundPlacement *placement) {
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

void SoundSystem::releasePlacementPanner(NodeHandle handle) {
  spatialMotion_.erase(handle);
  backend_->removeNode(handle);
}

void SoundSystem::updatePlacementInputs(X3DNode &emitter, PlacementVoice &placement) {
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

void SoundSystem::mutePlacement(NodeHandle handle) {
  backend_->setParam(handle, Param::Gain, 0.0f);
  backend_->setParam(handle, Param::DopplerEnabled, 0.0f);
  spatialMotion_.erase(handle);
}

// Mix scene emitters from this listener's own pose. The panners share
// authored audio nodes with the audible graph but keep independent DSP paths.
void SoundSystem::updateListenerMixes(double now, X3DExecutionContext &ctx,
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
void SoundSystem::activeSources(X3DNode *node, std::size_t depth,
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

double SoundSystem::updateAudiblePanners(AudibleEmitter &emitter, NodeHandle destination, double now,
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
    auto *listener = hostListener_ ? hostListener_ : sceneListenerForLayer(layer, ctx);
    NodeParams p = classic ? soundPannerParams(classic, ctx, placement)
                           : buildPannerParams(spatial, listener, ctx, placement);
    // §16.4.13: the listener's dopplerEnabled shifts every moving source. A
    // Sound is heard from the view, so its shift follows motion along that line.
    if (classic) p.dopplerEnabled = listener && listener->getDopplerEnabled();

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
    pushListenerPanner(*emitter.node, handle, now, ctx, classic ? nullptr : listener, p, placement);
    level = std::max(level, classic ? p.intensity * ellipsoidAttenuation(p) : listenerLevel(p));
  }
  if (!primaryTraversed) mutePlacement(emitter.panner);
  return level;
}

// §16.2.2: rank the Sound and SpatialSound voices and enable the
// destinations of those that fit under maxVoices_.
void SoundSystem::rankVoices(double now, X3DExecutionContext &ctx,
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

// The Sound's world location / direction and the viewer pose, as geometry.
// Pass the attenuation ray in the Sound's frame so it sees the authored ellipsoids.
NodeParams SoundSystem::soundPannerParams(x3d::nodes::Sound *snd, X3DExecutionContext &ctx,
                                          const X3DExecutionContext::SoundPlacement *placement,
                                          const x3d::nodes::ListenerPointSource *listener) {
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

void SoundSystem::pushPannerPose(NodeHandle h, const NodeParams &p) {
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

x3d::nodes::ListenerPointSource *SoundSystem::sceneListenerForLayer(
    const X3DNode *layer, const X3DExecutionContext &ctx) const {
  for (auto *candidate : sceneListeners_)
    if (candidate->getEnabled() && candidate->getIsActive() && ctx.layerOf(candidate) == layer)
      return candidate;
  return nullptr;
}

x3d::nodes::ListenerPointSource *SoundSystem::listenerFor(
    const X3DNode &source, const X3DExecutionContext &ctx) const {
  return hostListener_ ? hostListener_ : sceneListenerForLayer(ctx.layerOf(&source), ctx);
}

} // namespace x3d::runtime
