// MediaTimeSystem.hpp — the X3DTimeDependentNode lifecycle for media nodes
// (ISO/IEC 19775-1 §8.2.4, §16.4.2 AudioClip, §16.4.5 BufferAudioSource,
// §18.4.2 MovieTexture).
// AudioClip, BufferAudioSource and MovieTexture are time-dependent:
// startTime / stopTime / pauseTime / resumeTime / loop drive isActive, isPaused
// and elapsedTime exactly as for a TimeSensor. This System reuses the shared
// clock machine (X3DTimeDependentSystem) with the media nodes' own reads:
//   * enabled   — X3DSoundSourceNode.enabled;
//   * loop      — the node's loop field;
//   * cycle     — one pass of the media: duration divided by the playback rate
//                 (AudioClip.pitch, BufferAudioSource.playbackRate x detune,
//                 MovieTexture.speed). Until the duration is known
//                 (duration_changed is -1 before the media is loaded; a
//                 BufferAudioSource without an authored sampleRate has no
//                 knowable seconds) the node plays until its stopTime. One
//                 with a startTime before X3DExecutionContext::startedAt()
//                 waits for the duration, as it may have ended long ago.
// Decoding and playback are separate (the AudioBackend / MovieDecoder seams);
// this System supplies timing outputs and the movie position for frame decoders.
#ifndef X3D_RUNTIME_MEDIA_TIME_SYSTEM_HPP
#define X3D_RUNTIME_MEDIA_TIME_SYSTEM_HPP

#include "X3DExecutionContext.hpp"
#include "NodeKind.hpp"
#include "X3DTimeDependentSystem.hpp"

#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/MovieTexture.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <unordered_map>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


// §18.4.2: the consumer reports duration after loading media; the SDK does not open it.
inline void reportMovieDuration(X3DExecutionContext &ctx, x3d::nodes::MovieTexture &movie,
                                SFTime seconds) {
  ctx.postOutputEvent(&movie, "duration_changed", std::any(seconds));
}

class MediaTimeSystem : public X3DTimeDependentSystem {
public:
  ~MediaTimeSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(x3d::nodes::X3DNode *node, X3DExecutionContext &ctx) override {
    if (!hasNodeKind(node, kKindMediaTime)) return;
    auto *media = dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node);
    if (!media) return;
    if (filterContext_ != &ctx) {
      // §16.4.2 / §18.4.2: active pitch and speed inputs (MovieTexture: both) are ignored, including
      // ROUTEs; §16.4.5 models BufferAudioSource the same way (playbackRate +
      // detune are captured at activation).
      ctx.addInputFilter([](const FieldAddress &a, const std::any &) {
        if (a.field == "pitch")
          if (auto *clip = dynamic_cast<x3d::nodes::AudioClip *>(a.node))
            return !clip->X3DTimeDependentNode::getIsActive();
        if (a.field == "speed" || a.field == "pitch")
          if (auto *movie = dynamic_cast<x3d::nodes::MovieTexture *>(a.node))
            return !movie->X3DTimeDependentNode::getIsActive();
        if (a.field == "playbackRate" || a.field == "detune")
          if (auto *b = dynamic_cast<x3d::nodes::BufferAudioSource *>(a.node))
            return !b->X3DTimeDependentNode::getIsActive();
        return true;
      });
      filterContext_ = &ctx;
    }
    if (auto *movie = dynamic_cast<x3d::nodes::MovieTexture *>(media);
        movie && !rates_.contains(media)) {
      movies_.push_back(movie);
      const double duration = movie->getDuration_changed();
      if (duration > 0.0 && std::isfinite(duration)) reportMovieDuration(ctx, *movie, duration);
      else movie->emitDuration_changed(-1.0);
      ctx.addNodeFieldWriteListener(movie, ctx.guardCallback(*this, [this, &ctx, movie](const FieldAddress &write) {
        if (write.field != "url" && write.field != "load") return;
        movieFrames_.erase(movie);
        if (movie->getDuration_changed() != -1.0) reportMovieDuration(ctx, *movie, -1.0);
      }));
    }
    rates_[media] = authoredRate(media);
    X3DTimeDependentSystem::attach(node, ctx);
  }

  void update(double now, X3DExecutionContext &ctx) override {
    for (auto &[node, rate] : rates_)
      if (!node->getIsActive()) rate = authoredRate(node);
    X3DTimeDependentSystem::update(now, ctx);
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    rates_.erase(dynamic_cast<x3d::nodes::X3DTimeDependentNode *>(node));
    if (auto *movie = dynamic_cast<x3d::nodes::MovieTexture *>(node)) {
      movieFrames_.erase(movie);
      std::erase(movies_, movie);
    }
    X3DTimeDependentSystem::detach(node, ctx);
  }

  double playbackRate(const x3d::nodes::X3DTimeDependentNode *node) const {
    auto it = rates_.find(node);
    return it == rates_.end() ? authoredRate(node) : it->second;
  }

  /// The MovieTextures in the scene, in the order they joined it.
  const std::vector<x3d::nodes::MovieTexture *> &movies() const { return movies_; }

  /// Source-media seconds for the current picture, including frozen states.
  /// Positive infinity asks for the last frame when duration is still unknown.
  double movieFrameTime(const x3d::nodes::MovieTexture &movie) const {
    const double duration = movie.getDuration_changed();
    const bool known = std::isfinite(duration) && duration > 0.0;
    const auto found = movieFrames_.find(&movie);
    if (found == movieFrames_.end())
      return movie.getSpeed() < 0.0f
          ? (known ? duration : std::numeric_limits<double>::infinity()) : 0.0;
    const auto &sample = found->second;
    if (sample.speed == 0.0) return 0.0;
    if (!known)
      return sample.speed < 0.0 ? std::numeric_limits<double>::infinity()
                                : sample.elapsed * sample.speed;
    double position;
    if (sample.hadDuration) {
      position = duration * sample.fraction;
    } else {
      const double elapsed = sample.elapsed * std::fabs(sample.speed);
      position = sample.loop ? std::fmod(elapsed, duration) : std::min(elapsed, duration);
    }
    return sample.speed < 0.0 ? duration - position : position;
  }

protected:
  void emitCycleOutputs(x3d::nodes::X3DTimeDependentNode *node, double fraction,
                        double, double elapsed, X3DExecutionContext &) override {
    saveMovieFrame(node, fraction, elapsed);
  }

  void samplePause(x3d::nodes::X3DTimeDependentNode *node, double fraction,
                   double elapsed) override {
    saveMovieFrame(node, fraction, elapsed);
  }

  bool readEnabled(x3d::nodes::X3DTimeDependentNode *node) const override {
    if (auto *a = dynamic_cast<x3d::nodes::AudioClip *>(node)) return a->getEnabled();
    if (auto *m = dynamic_cast<x3d::nodes::MovieTexture *>(node)) return m->getEnabled();
    if (auto *b = dynamic_cast<x3d::nodes::BufferAudioSource *>(node)) return b->getEnabled();
    return true;
  }
  bool readLoop(x3d::nodes::X3DTimeDependentNode *node) const override {
    if (auto *a = dynamic_cast<x3d::nodes::AudioClip *>(node)) return a->getLoop();
    if (auto *m = dynamic_cast<x3d::nodes::MovieTexture *>(node)) return m->getLoop();
    if (auto *b = dynamic_cast<x3d::nodes::BufferAudioSource *>(node)) return b->getLoop();
    return false;
  }
  double readCycleInterval(x3d::nodes::X3DTimeDependentNode *node) const override {
    double duration = -1.0;
    if (auto *a = dynamic_cast<x3d::nodes::AudioClip *>(node)) {
      duration = a->getDuration_changed();
    } else if (auto *m = dynamic_cast<x3d::nodes::MovieTexture *>(node)) {
      duration = m->getDuration_changed();
    } else if (auto *b = dynamic_cast<x3d::nodes::BufferAudioSource *>(node)) {
      // §16.4.5: duration is the frame count divided by sample rate.
      // For a URL asset the sound system publishes both after decoding.
      const auto channels = static_cast<std::size_t>(std::max(1, b->getNumberOfChannels()));
      const double frames = b->getBuffer().empty() ? double(std::max(0, b->getLength()))
                                                   : double(b->getBuffer().size() / channels);
      if (b->getSampleRate() > 0.0f && frames > 0.0)
        duration = frames / b->getSampleRate();
    }
    const double rate = playbackRate(node);
    // Unknown duration (or a stopped / reversed rate): play until stopTime.
    if (!(duration > 0.0) || !(std::fabs(rate) > 0.0))
      return std::numeric_limits<double>::infinity();
    return duration / std::fabs(rate);
  }

  bool awaitsCycleInterval(x3d::nodes::X3DTimeDependentNode *node) const override {
    return std::fabs(playbackRate(node)) > 0.0 && std::isinf(readCycleInterval(node));
  }

private:
  struct MovieFrameSample {
    double elapsed;
    double speed;
    double fraction;
    bool hadDuration;
    bool loop;
  };

  void saveMovieFrame(x3d::nodes::X3DTimeDependentNode *node, double fraction,
                      double elapsed) {
    const auto *movie = dynamic_cast<x3d::nodes::MovieTexture *>(node);
    if (!movie) return;
    const double duration = movie->getDuration_changed();
    const bool loop = movie->getLoop();
    // TimeSensor emits 1 at a looping boundary. A movie starts its new cycle.
    if (loop && fraction == 1.0) fraction = 0.0;
    movieFrames_.insert_or_assign(movie, MovieFrameSample{
        std::max(elapsed, 0.0), playbackRate(node), fraction,
        std::isfinite(duration) && duration > 0.0, loop});
  }

  static double authoredRate(const x3d::nodes::X3DTimeDependentNode *node) {
    if (const auto *clip = dynamic_cast<const x3d::nodes::AudioClip *>(node)) {
      const auto rate = clip->getPitch();
      return std::isfinite(rate) && rate > 0.0f ? rate : 1.0f;
    }
    if (auto *m = dynamic_cast<const x3d::nodes::MovieTexture *>(node)) return m->getSpeed();
    // §16.4.5: computedPlaybackRate = playbackRate * 2^(detune/1200).
    if (auto *b = dynamic_cast<const x3d::nodes::BufferAudioSource *>(node))
      return b->getPlaybackRate() * std::pow(2.0, b->getDetune() / 1200.0);
    return 1.0;
  }

  X3DExecutionContext *filterContext_ = nullptr;
  std::unordered_map<const x3d::nodes::X3DTimeDependentNode *, double> rates_;
  std::vector<x3d::nodes::MovieTexture *> movies_;
  std::unordered_map<const x3d::nodes::MovieTexture *, MovieFrameSample> movieFrames_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_MEDIA_TIME_SYSTEM_HPP
