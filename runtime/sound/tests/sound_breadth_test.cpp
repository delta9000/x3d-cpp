// §16 Analyser, Convolver, channel routing, and SpatialSound Doppler.
#include "SoundSystem.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"

#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::test;

namespace {
constexpr float kRate = 48000.0f;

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

std::shared_ptr<OscillatorSource> oscillator(float frequency) {
  auto osc = std::make_shared<OscillatorSource>();
  osc->setFrequency(frequency);
  return osc;
}

std::shared_ptr<AudioDestination> destination(MFNode inputs) {
  auto dest = std::make_shared<AudioDestination>();
  dest->setChildren(std::move(inputs));
  return dest;
}

std::vector<float> ear(const std::vector<float> &stereo, std::size_t channel) {
  std::vector<float> mono;
  mono.reserve(stereo.size() / 2);
  for (std::size_t i = channel; i < stereo.size(); i += 2)
    mono.push_back(stereo[i]);
  return mono;
}
} // namespace

TEST_CASE(
    "Analyser passes PCM through and reports the FFT peak and time data") {
  constexpr int size = 1024;
  constexpr int peak = 16;
  auto osc = oscillator(kRate * peak / size);
  auto analyser = std::make_shared<Analyser>();
  analyser->setChildren({osc});
  analyser->setFftSize(size);
  analyser->setMinDecibels(-40.0f);
  analyser->setMaxDecibels(0.0f);
  analyser->setSmoothingTimeConstant(0.0f);

  SoundScene rig({destination({analyser})});
  CHECK_FALSE(rig.sound->analyserData(*analyser).has_value());
  const auto first = rig.mono(size / 2);
  const auto second = rig.mono(size / 2);
  const auto data = rig.sound->analyserData(*analyser);
  REQUIRE(data);
  REQUIRE(data->floatFrequencyData.size() == size / 2);
  REQUIRE(data->byteFrequencyData.size() == size / 2);
  REQUIRE(data->floatTimeDomainData.size() == size);
  REQUIRE(data->byteTimeDomainData.size() == size);
  CHECK(std::equal(first.begin(), first.end(),
                   data->floatTimeDomainData.begin()));
  CHECK(std::equal(second.begin(), second.end(),
                   data->floatTimeDomainData.begin() + size / 2));
  CHECK(rms(data->floatTimeDomainData) == doctest::Approx(std::sqrt(0.5)));
  const auto top = std::max_element(data->floatFrequencyData.begin(),
                                    data->floatFrequencyData.end());
  CHECK(top - data->floatFrequencyData.begin() == peak);
  CHECK(data->floatFrequencyData[peak] ==
        doctest::Approx(20.0 * std::log10(0.21)));
  CHECK(data->byteFrequencyData[peak] == 168);
  CHECK(data->byteTimeDomainData[0] == 128);
  CHECK(data->byteTimeDomainData[16] == 255);
  CHECK(data->byteTimeDomainData[48] == 0);

  rig.ctx.postEvent(analyser.get(), "smoothingTimeConstant", SFFloat{1.0f});
  rig.ctx.postEvent(osc.get(), "gain", SFFloat{0.0f});
  rig.ctx.tick(1.0);
  CHECK(analyser->getFrequencyBinCount() == size / 2);
  CHECK(analyser->getChannelCount() == 1);
  CHECK(rms(rig.mono(size)) == 0.0);
  const auto smoothed = rig.sound->analyserData(*analyser);
  REQUIRE(smoothed);
  CHECK(smoothed->floatFrequencyData[peak] == data->floatFrequencyData[peak]);

  rig.ctx.postEvent(analyser.get(), "fftSize", SFInt32{512});
  rig.ctx.tick(2.0);
  rig.mono(16);
  rig.ctx.tick(3.0);
  CHECK(analyser->getFrequencyBinCount() == 256);
}

TEST_CASE("Convolver applies a mono impulse response across render blocks") {
  auto impulse = std::make_shared<BufferAudioSource>();
  MFFloat samples(32, 0.0f);
  samples[0] = 1.0f;
  impulse->setBuffer(samples);
  impulse->setSampleRate(kRate);
  impulse->setLoop(true);
  auto convolver = std::make_shared<Convolver>();
  convolver->setChildren({impulse});

  SUBCASE("a unit delta is identity") {
    convolver->setBuffer({1.0f});
    SoundScene rig({destination({convolver})});
    CHECK(rig.mono(32) == samples);
  }
  SUBCASE("a delayed delta retains input between blocks") {
    convolver->setBuffer({0.0f, 0.0f, 0.0f, 1.0f});
    SoundScene rig({destination({convolver})});
    CHECK(rms(rig.mono(2)) == 0.0);
    auto output = rig.mono(30);
    REQUIRE(output.size() == 30);
    CHECK(output[1] == 1.0f);
    CHECK(rms(output) == doctest::Approx(1.0 / std::sqrt(30.0)));

    rig.ctx.postEvent(convolver.get(), "buffer", MFFloat{0.5f});
    rig.ctx.tick(1.0);
    CHECK(rig.mono(32)[0] == 0.5f);

    rig.ctx.postEvent(convolver.get(), "normalize", SFBool{true});
    rig.ctx.tick(2.0);
    CHECK(rig.mono(32)[0] ==
          doctest::Approx(0.00125 * 44100.0 / kRate).epsilon(1e-6));

    rig.ctx.postEvent(convolver.get(), "enabled", SFBool{false});
    rig.ctx.tick(3.0);
    CHECK(rig.mono(32) == samples);
  }
}

TEST_CASE(
    "ChannelMerger assigns input slots and preserves stereo through Gain") {
  auto merger = std::make_shared<ChannelMerger>();
  auto left = oscillator(400.0f);
  auto right = oscillator(800.0f);
  SUBCASE("two tones go to separate ears") {
    merger->setChildren({left, right});
    auto gain = std::make_shared<Gain>();
    gain->setChildren({merger});
    gain->setGain(0.5f);
    SoundScene rig({destination({gain})});
    const auto out = rig.stereo(4800);
    CHECK(goertzel(ear(out, 0), 400.0, kRate) == doctest::Approx(0.5));
    CHECK(goertzel(ear(out, 0), 800.0, kRate) < 1e-5);
    CHECK(goertzel(ear(out, 1), 400.0, kRate) < 1e-5);
    CHECK(goertzel(ear(out, 1), 800.0, kRate) == doctest::Approx(0.5));
    rig.ctx.tick(1.0);
    CHECK(merger->getChannelCount() == 2);
  }
  SUBCASE("an empty left input leaves the right input in its slot") {
    merger->setChildren({nullptr, right});
    SoundScene rig({destination({merger})});
    const auto out = rig.stereo(4800);
    CHECK(rmsL(out) == 0.0);
    CHECK(goertzel(ear(out, 1), 800.0, kRate) == doctest::Approx(1.0));
  }
}

TEST_CASE("ChannelSplitter outputs feed the corresponding receiving nodes") {
  auto stereo = std::make_shared<ChannelMerger>();
  stereo->setChildren({oscillator(400.0f), oscillator(800.0f)});
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({stereo});
  auto left = std::make_shared<Gain>();
  auto right = std::make_shared<Gain>();
  splitter->setOutputs({left, right});

  auto swapped = std::make_shared<ChannelMerger>();
  swapped->setChildren({right, left});
  SoundScene rig({destination({swapped}), splitter});
  const auto out = rig.stereo(4800);
  CHECK(goertzel(ear(out, 0), 800.0, kRate) == doctest::Approx(1.0));
  CHECK(goertzel(ear(out, 0), 400.0, kRate) < 1e-5);
  CHECK(goertzel(ear(out, 1), 400.0, kRate) == doctest::Approx(1.0));
  CHECK(goertzel(ear(out, 1), 800.0, kRate) < 1e-5);
}

TEST_CASE("ChannelSelector uses the configured width and Web Audio mix rules") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({oscillator(400.0f), oscillator(800.0f)});
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({merger});
  selector->setChannelSelection(1);

  SUBCASE("MAX selects the second channel and publishes a mono output width") {
    selector->emitChannelCount(
        1); // MAX follows the input width even with a count of one.
    SoundScene rig({destination({selector})});
    auto out = rig.stereo(4800);
    CHECK(goertzel(ear(out, 0), 800.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(ear(out, 1), 400.0, kRate) < 1e-5);
    rig.ctx.postEvent(selector.get(), "channelSelection", SFInt32{0});
    rig.ctx.tick(1.0);
    out = rig.stereo(4800);
    CHECK(goertzel(ear(out, 1), 400.0, kRate) == doctest::Approx(1.0));
    CHECK(selector->getChannelCount() == 1);
  }
  SUBCASE("CLAMPED_MAX downmixes with SPEAKERS and truncates with DISCRETE") {
    selector->setChannelCountMode(ChannelCountModeChoices::CLAMPED_MAX);
    selector->emitChannelCount(1);
    selector->setChannelSelection(0);
    SoundScene rig({destination({selector})});
    auto out = rig.mono(4800);
    CHECK(goertzel(out, 400.0, kRate) == doctest::Approx(0.5));
    CHECK(goertzel(out, 800.0, kRate) == doctest::Approx(0.5));
    rig.ctx.postEvent(selector.get(), "channelInterpretation",
                      ChannelInterpretationChoices::DISCRETE);
    rig.ctx.tick(1.0);
    out = rig.mono(4800);
    CHECK(goertzel(out, 400.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(out, 800.0, kRate) < 1e-5);
  }
  SUBCASE("EXPLICIT expands mono with SPEAKERS and zero-fills with DISCRETE") {
    selector->setChildren({oscillator(800.0f)});
    selector->setChannelCountMode(ChannelCountModeChoices::EXPLICIT);
    SoundScene rig({destination({selector})});
    CHECK(goertzel(rig.mono(4800), 800.0, kRate) == doctest::Approx(1.0));
    rig.ctx.postEvent(selector.get(), "channelInterpretation",
                      ChannelInterpretationChoices::DISCRETE);
    rig.ctx.tick(1.0);
    CHECK(rms(rig.mono(4800)) == 0.0);
  }
  SUBCASE("a selection outside the stereo width is silent") {
    selector->setChannelSelection(2);
    SoundScene rig({destination({selector})});
    CHECK(rms(rig.mono(4800)) == 0.0);
  }
}

TEST_CASE("SpatialSound Doppler uses tick motion without retuning a shared dry "
          "source") {
  constexpr int frames = 4800;
  auto osc = oscillator(900.0f);
  auto source = std::make_shared<SpatialSound>();
  source->setChildren({osc});
  source->setLocation({100.0f, 0.0f, 0.0f});
  source->setRolloffFactor(0.0f);
  source->setDopplerEnabled(true);
  auto listener = std::make_shared<ListenerPointSource>();
  SoundScene rig({source, listener, destination({osc})}, listener.get());

  const auto peakHz = [&](const std::vector<float> &pcm) {
    int best = 850;
    double strongest = 0.0;
    for (int hz = 850; hz <= 1050; hz += 10) {
      const double strength = goertzel(pcm, hz, kRate);
      if (strength > strongest) {
        best = hz;
        strongest = strength;
      }
    }
    CHECK(strongest > 0.2);
    return best;
  };

  CHECK(peakHz(rig.mono(frames)) == 900);
  SUBCASE("the source approaches at one tenth of the speed of sound") {
    rig.ctx.postEvent(source.get(), "location", SFVec3f{65.7f, 0.0f, 0.0f});
    rig.ctx.tick(1.0);
    // 900 * 343 / (343 - 34.3) = 1000 Hz. A 0.1-second window resolves 10 Hz.
    CHECK(std::abs(peakHz(rig.mono(frames)) - 1000) <= 10);
    CHECK(peakHz(rig.mono(frames, 1)) == 900);
    rig.ctx.postEvent(source.get(), "dopplerEnabled", SFBool{false});
    rig.ctx.postEvent(source.get(), "location", SFVec3f{31.4f, 0.0f, 0.0f});
    rig.ctx.tick(2.0);
    CHECK(peakHz(rig.mono(frames)) == 900);
  }
  SUBCASE("the listener approaches a stationary source") {
    rig.ctx.postEvent(listener.get(), "position", SFVec3f{34.3f, 0.0f, 0.0f});
    rig.ctx.tick(1.0);
    // 900 * (343 + 34.3) / 343 = 990 Hz.
    CHECK(std::abs(peakHz(rig.mono(frames)) - 990) <= 10);
  }
}
