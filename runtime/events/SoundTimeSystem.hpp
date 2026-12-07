// SoundTimeSystem.hpp — shared §8.2.4 clock lifecycle for time-dependent
// source (oscillator, stream, microphone, listener) and processing nodes in the §16
// audio graph.
#ifndef X3D_RUNTIME_SOUND_TIME_SYSTEM_HPP
#define X3D_RUNTIME_SOUND_TIME_SYSTEM_HPP

#include "X3DExecutionContext.hpp"
#include "X3DTimeDependentSystem.hpp"

#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/MicrophoneSource.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/StreamAudioSource.hpp"
#include "x3d/nodes/X3DSoundProcessingNode.hpp"

#include <limits>

namespace x3d::runtime {

class SoundTimeSystem : public X3DTimeDependentSystem {
public:
  ~SoundTimeSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(x3d::nodes::X3DNode *node, X3DExecutionContext &ctx) override {
    if (dynamic_cast<x3d::nodes::OscillatorSource *>(node) ||
        dynamic_cast<x3d::nodes::StreamAudioSource *>(node) ||
        dynamic_cast<x3d::nodes::MicrophoneSource *>(node) ||
        dynamic_cast<x3d::nodes::ListenerPointSource *>(node) ||
        dynamic_cast<x3d::nodes::X3DSoundProcessingNode *>(node))
      X3DTimeDependentSystem::attach(node, ctx);
  }

protected:
  bool readEnabled(x3d::nodes::X3DTimeDependentNode *node) const override {
    if (auto *n = dynamic_cast<x3d::nodes::OscillatorSource *>(node)) return n->getEnabled();
    if (auto *n = dynamic_cast<x3d::nodes::StreamAudioSource *>(node)) return n->getEnabled();
    if (auto *n = dynamic_cast<x3d::nodes::MicrophoneSource *>(node)) return n->getEnabled();
    if (auto *n = dynamic_cast<x3d::nodes::ListenerPointSource *>(node)) return n->getEnabled();
    if (auto *n = dynamic_cast<x3d::nodes::X3DSoundProcessingNode *>(node))
      return n->getEnabled();
    return true;
  }
  double readCycleInterval(x3d::nodes::X3DTimeDependentNode *) const override {
    return std::numeric_limits<double>::infinity();
  }
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SOUND_TIME_SYSTEM_HPP
