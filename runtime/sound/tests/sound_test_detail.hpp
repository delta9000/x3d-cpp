#ifndef X3D_SOUND_TESTS_SOUND_TEST_DETAIL_HPP
#define X3D_SOUND_TESTS_SOUND_TEST_DETAIL_HPP

#include "SoundSystem.hpp"
#include "SoundTimeSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"
#include "dsp/BuiltinDspBackend.hpp"
#include "x3d/nodes/AudioDestination.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace x3d::test::sound_detail {

using core::MFFloat;
using core::MFNode;
using core::SFNode;
using nodes::AudioDestination;
using nodes::BufferAudioSource;
using nodes::ListenerPointSource;
using nodes::OscillatorSource;
using nodes::X3DNode;
using runtime::attachStandardRuntime;
using runtime::BuiltinDspBackend;
using runtime::Scene;
using runtime::SoundSystem;
using runtime::SoundTimeSystem;
using runtime::X3DExecutionContext;

inline constexpr float kRate = 48000.0f;
inline constexpr int kFrames = 256;

struct SoundScene {
  Scene scene;
  X3DExecutionContext ctx;
  std::shared_ptr<SoundSystem> sound =
      std::make_shared<SoundSystem>(std::make_shared<BuiltinDspBackend>());

  explicit SoundScene(MFNode roots, ListenerPointSource *listener = nullptr) {
    scene.rootNodes = std::move(roots);
    ctx.buildSceneGraph(scene);
    attachStandardRuntime(scene, ctx);
    sound->setListener(listener);
    for (const auto &root : scene.rootNodes)
      sound->attach(root.get(), ctx);
    ctx.addSystem(sound);
    ctx.tick(0.0);
  }

  std::vector<float> mono(int frames, std::size_t destination = 0) {
    std::vector<float> out;
    sound->render(frames, kRate, out, destination);
    return out;
  }

  std::vector<float> stereo(int frames) {
    std::vector<float> out;
    sound->renderStereo(frames, kRate, out);
    return out;
  }
};

inline std::shared_ptr<OscillatorSource> oscillator(float frequency) {
  auto osc = std::make_shared<OscillatorSource>();
  osc->setFrequency(frequency);
  return osc;
}

inline std::shared_ptr<BufferAudioSource> buffer(MFFloat samples) {
  auto source = std::make_shared<BufferAudioSource>();
  source->setBuffer(std::move(samples));
  source->setSampleRate(kRate);
  source->setLoop(true);
  return source;
}

inline std::shared_ptr<AudioDestination> destination(MFNode inputs) {
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(std::move(inputs));
  return dest;
}

inline std::vector<float> ear(const std::vector<float> &stereo, std::size_t channel) {
  std::vector<float> mono;
  mono.reserve(stereo.size() / 2);
  for (std::size_t i = channel; i < stereo.size(); i += 2)
    mono.push_back(stereo[i]);
  return mono;
}

template <class Node> SFNode asNode(const std::shared_ptr<Node> &n) {
  return std::static_pointer_cast<X3DNode>(n);
}

struct LiveScene {
  X3DExecutionContext ctx;
  std::shared_ptr<SoundTimeSystem> clock = std::make_shared<SoundTimeSystem>();
  std::shared_ptr<SoundSystem> sound =
      std::make_shared<SoundSystem>(std::make_shared<BuiltinDspBackend>());

  LiveScene() { ctx.addSystem(clock); }
  void step(double t) {
    ctx.tick(t);
    sound->update(t, ctx);
    ctx.process(); // deliver the outputs update posted
  }
};

inline float mean(const std::vector<float> &v) {
  double s = 0.0;
  for (float x : v) s += x;
  return v.empty() ? 0.0f : static_cast<float>(s / double(v.size()));
}

inline std::vector<std::uint8_t> pcmHeader(int rate, int channels, int bytesPerSample, int frames) {
  std::vector<std::uint8_t> b;
  auto u32 = [&](std::uint32_t v) { for (int i = 0; i < 4; ++i) b.push_back(std::uint8_t(v >> (8 * i))); };
  auto u16 = [&](std::uint16_t v) { b.push_back(std::uint8_t(v)); b.push_back(std::uint8_t(v >> 8)); };
  const int frameBytes = channels * bytesPerSample;
  const auto data = std::uint32_t(frames * frameBytes);
  b.insert(b.end(), {'R', 'I', 'F', 'F'}); u32(36 + data + (data & 1u));
  b.insert(b.end(), {'W', 'A', 'V', 'E', 'f', 'm', 't', ' '}); u32(16);
  u16(1); u16(std::uint16_t(channels)); u32(std::uint32_t(rate));
  u32(std::uint32_t(rate * frameBytes)); u16(std::uint16_t(frameBytes)); u16(bytesPerSample * 8);
  b.insert(b.end(), {'d', 'a', 't', 'a'}); u32(data);
  return b;
}

// A RIFF/WAVE file: `channels` interleaved 16-bit PCM of a 1 kHz sine at `rate`.
inline std::vector<std::uint8_t> makeWav16(int rate, int channels, int frames) {
  auto b = pcmHeader(rate, channels, 2, frames);
  for (int i = 0; i < frames; ++i) {
    const auto sample = std::uint16_t(std::int16_t(std::lround(
        16384.0 * std::sin(2.0 * 3.14159265358979 * 1000.0 * i / rate))));
    for (int c = 0; c < channels; ++c) {
      b.push_back(std::uint8_t(sample));
      b.push_back(std::uint8_t(sample >> 8));
    }
  }
  return b;
}

} // namespace x3d::test::sound_detail

#endif // X3D_SOUND_TESTS_SOUND_TEST_DETAIL_HPP
