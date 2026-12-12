// §16 Analyser, Convolver, channel routing, and SpatialSound Doppler.
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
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
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/OscillatorSource.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/WaveShaper.hpp"
#include "x3d/nodes/X3DSoundSourceNode.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
#include "x3d/nodes/Layer.hpp"
#include "x3d/nodes/LayerSet.hpp"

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

std::shared_ptr<BufferAudioSource> buffer(MFFloat samples) {
  auto source = std::make_shared<BufferAudioSource>();
  source->setBuffer(std::move(samples));
  source->setSampleRate(kRate);
  source->setLoop(true);
  return source;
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
  int binEvents = 0;
  rig.ctx.addNodeFieldWriteListener(analyser.get(), [&](const FieldAddress &field) {
    if (field.field == "frequencyBinCount") ++binEvents;
  });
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
  rig.ctx.tick(4.0);
  CHECK(binEvents == 2);
}

TEST_CASE("Convolver applies a mono impulse response across render blocks") {
  MFFloat samples(32, 0.0f);
  samples[0] = 1.0f;
  auto impulse = buffer(samples);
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
    CHECK(rig.mono(32)[0] == 0.5f);

    // A same-value write installs the IR again under the current flag.
    rig.ctx.postEvent(convolver.get(), "buffer", MFFloat{0.5f});
    rig.ctx.tick(2.25);
    const auto normalized = doctest::Approx(0.00125 * 44100.0 / kRate).epsilon(1e-6);
    CHECK(rig.mono(32)[0] == normalized);

    // The two writes belong to one tick. The buffer captures the flag
    // at the time of the buffer write.
    REQUIRE(rig.ctx.writeField(convolver.get(), "buffer", MFFloat{1.0f}) == FieldWriteResult::Ok);
    REQUIRE(rig.ctx.writeField(convolver.get(), "normalize", SFBool{false}) == FieldWriteResult::Ok);
    rig.ctx.tick(2.5);
    CHECK(rig.mono(32)[0] == normalized);

    convolver->setBuffer(MFFloat{1.0f});
    rig.ctx.tick(2.75);
    CHECK(rig.mono(32)[0] == 1.0f);

    rig.ctx.postEvent(convolver.get(), "enabled", SFBool{false});
    rig.ctx.tick(3.0);
    CHECK(rig.mono(32) == samples);
  }
}

TEST_CASE("Convolver normalization calibrates to power and render rate on every channel") {
  for (const float sampleRate : {44100.0f, 48000.0f}) {
    CAPTURE(sampleRate);
    auto src = buffer({1.0f, 0.0f, 0.0f, 0.5f});
    src->setNumberOfChannels(2);
    src->setSampleRate(sampleRate);
    auto convolver = std::make_shared<Convolver>();
    convolver->setBuffer({0.25f, 0.5f});
    convolver->setNormalize(true);
    convolver->setGain(0.5f);
    convolver->setChildren({src});
    SoundScene rig({destination({convolver})});
    std::vector<float> out;
    rig.sound->renderStereo(2, sampleRate, out);
    REQUIRE(out.size() == 4);
    const double rmsPower = std::sqrt((0.25 * 0.25 + 0.5 * 0.5) / 2.0);
    const double scale = 0.5 * 0.00125 * 44100.0 / (sampleRate * rmsPower);
    CHECK(out[0] == doctest::Approx(0.25 * scale).epsilon(1e-7));
    CHECK(out[1] == 0.0f);
    CHECK(out[2] == doctest::Approx(0.5 * scale).epsilon(1e-7));
    CHECK(out[3] == doctest::Approx(0.125 * scale).epsilon(1e-7));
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

TEST_CASE("ChannelMerger downmixes each multichannel input in its own slot") {
  auto stereo = buffer({0.25f, 0.75f});
  stereo->setNumberOfChannels(2);
  auto quad = buffer({0.125f, 0.25f, 0.375f, 0.5f});
  quad->setNumberOfChannels(4);
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({stereo, quad});
  SoundScene rig({destination({merger})});
  CHECK(rig.stereo(1) == MFFloat{0.5f, 0.3125f});
  rig.ctx.tick(0.25);
  CHECK(merger->getChannelCount() == 2);
  rig.ctx.postEvent(merger.get(), "channelInterpretation", ChannelInterpretationChoices::DISCRETE);
  rig.ctx.tick(0.5);
  CHECK(rig.stereo(1) == MFFloat{0.25f, 0.125f});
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

TEST_CASE("Split mono convolvers and a merger render a stereo response matrix") {
  auto source = buffer({1, 0, 0, 0, 0, 0, 0, 0,
                        0, 1, 0, 0, 0, 0, 0, 0});
  source->setNumberOfChannels(2);
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({source});
  auto inputLeft = std::make_shared<Gain>();
  auto inputRight = std::make_shared<Gain>();
  splitter->setOutputs({inputLeft, inputRight});

  const auto filter = [](const SFNode &input, MFFloat response) {
    auto convolver = std::make_shared<Convolver>();
    convolver->setBuffer(std::move(response));
    convolver->setChildren({input});
    return convolver;
  };
  auto outputLeft = std::make_shared<Gain>();
  outputLeft->setChildren({filter(inputLeft, {0.5f}), filter(inputRight, {0, 0.25f})});
  auto outputRight = std::make_shared<Gain>();
  outputRight->setChildren({filter(inputLeft, {0, 0, -0.125f}), filter(inputRight, {0, 0, 0.75f})});
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({outputLeft, outputRight});
  SoundScene rig({destination({merger}), splitter});

  CHECK(rig.stereo(2) == MFFloat{0.5f, 0, 0, 0});
  CHECK(rig.stereo(3) == MFFloat{0.25f, -0.125f, 0, 0.75f, 0, 0});
  rig.ctx.tick(1);
  CHECK(merger->getChannelCount() == 2);
}

TEST_CASE("ChannelSplitter preserves sparse output indices across width changes") {
  MFFloat samples(kMaxAudioChannels, 0.0f);
  samples.front() = 0.125f;
  samples.back() = 0.75f;
  auto source = buffer(std::move(samples));
  source->setNumberOfChannels(kMaxAudioChannels);
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({source});
  auto first = std::make_shared<Gain>();
  auto last = std::make_shared<Gain>();
  auto overflow = std::make_shared<Gain>();
  MFNode outputs(kMaxAudioChannels + 1);
  outputs.front() = first;
  outputs[kMaxAudioChannels - 1] = last;
  outputs.back() = overflow;
  splitter->setOutputs(outputs);
  SoundScene rig({splitter, destination({first}), destination({last}), destination({overflow})});
  CHECK(rig.mono(1, 0) == MFFloat{0.125f});
  CHECK(rig.mono(1, 1) == MFFloat{0.75f});
  CHECK(rig.mono(1, 2) == MFFloat{0.0f});
  rig.ctx.tick(0.25);
  CHECK(splitter->getChannelCount() == kMaxAudioChannels);

  source->setBuffer(MFFloat{0.25f, 0.75f});
  source->setNumberOfChannels(2);
  outputs.front().reset();
  outputs[1] = first;
  splitter->setOutputs(outputs);
  rig.ctx.tick(0.5);
  CHECK(rig.mono(1, 0) == MFFloat{0.75f});
  CHECK(rig.mono(1, 1) == MFFloat{0.0f});
  rig.ctx.tick(0.75);
  CHECK(splitter->getChannelCount() == 2);

  splitter->setEnabled(false);
  splitter->setGain(0.25f);
  rig.ctx.tick(1.0);
  CHECK(rig.mono(1, 0) == MFFloat{0.5f});
  CHECK(rig.mono(1, 1) == MFFloat{0.5f});
  CHECK(rig.mono(1, 2) == MFFloat{0.5f});
}

TEST_CASE("Channel meters publish in graph enrollment order") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({0.5f}), buffer({0.25f})});
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({merger});

  std::vector<std::string> events;
  SoundScene rig({destination({selector})});
  rig.ctx.addNodeFieldWriteListener(selector.get(), [&](const FieldAddress &field) {
    if (field.field == "channelCount") events.emplace_back("Selector");
  });
  rig.ctx.addNodeFieldWriteListener(merger.get(), [&](const FieldAddress &field) {
    if (field.field == "channelCount") events.emplace_back("Merger");
  });
  rig.stereo(16);
  rig.ctx.tick(0.125);
  CHECK(events == std::vector<std::string>{"Selector", "Merger"});
}

TEST_CASE("ChannelSelector uses the configured width and Web Audio mix rules") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({oscillator(400.0f), oscillator(800.0f)});
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({merger});
  selector->setChannelSelection(1);

  SUBCASE("MAX selects the second channel and reports both input channels") {
    SoundScene rig({destination({selector})});
    auto out = rig.stereo(4800);
    CHECK(goertzel(ear(out, 0), 800.0, kRate) == doctest::Approx(1.0));
    CHECK(goertzel(ear(out, 1), 400.0, kRate) < 1e-5);
    rig.ctx.postEvent(selector.get(), "channelSelection", SFInt32{0});
    rig.ctx.tick(1.0);
    out = rig.stereo(4800);
    CHECK(goertzel(ear(out, 1), 400.0, kRate) == doctest::Approx(1.0));
    CHECK(selector->getChannelCount() == 2);
  }
  SUBCASE("EXPLICIT expands mono with SPEAKERS and zero-fills with DISCRETE") {
    selector->setChildren({oscillator(800.0f)});
    selector->setChannelCountMode(ChannelCountModeChoices::EXPLICIT);
    // A previous runtime observation must never configure the next attachment.
    selector->emitChannelCount(1);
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

TEST_CASE("ChannelSelector accepts the last supported index and bypasses when disabled") {
  MFFloat samples(kMaxAudioChannels, 0.0f);
  samples.front() = 0.125f;
  samples[1] = 0.25f;
  samples.back() = 0.75f;
  auto source = buffer(std::move(samples));
  source->setNumberOfChannels(kMaxAudioChannels);
  auto selector = std::make_shared<ChannelSelector>();
  selector->setChildren({source});
  selector->setGain(0.5f);
  selector->setChannelSelection(kMaxAudioChannels - 1);
  SoundScene rig({destination({selector})});
  CHECK(rig.stereo(1) == MFFloat{0.375f, 0.375f});
  rig.ctx.tick(0.25);
  CHECK(selector->getChannelCount() == kMaxAudioChannels);
  rig.ctx.postEvent(selector.get(), "channelSelection", SFInt32{2147483647});
  rig.ctx.tick(0.5);
  CHECK(rig.stereo(1) == MFFloat{0.0f, 0.0f});
  rig.ctx.postEvent(selector.get(), "enabled", false);
  rig.ctx.tick(0.75);
  CHECK(rig.stereo(1) == MFFloat{0.125f, 0.25f});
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
    rig.ctx.postEvent(source.get(), "dopplerEnabled", SFBool{false});
    rig.ctx.postEvent(listener.get(), "dopplerEnabled", SFBool{true});
    rig.ctx.postEvent(listener.get(), "position", SFVec3f{34.3f, 0.0f, 0.0f});
    rig.ctx.tick(1.0);
    // 900 * (343 + 34.3) / 343 = 990 Hz.
    CHECK(std::abs(peakHz(rig.mono(frames)) - 990) <= 10);
  }
}

TEST_CASE("Analyser resizing reads earlier PCM and clamps FFT and byte ranges") {
  auto analyser = std::make_shared<Analyser>();
  analyser->setFftSize(47);
  analyser->setSmoothingTimeConstant(0);
  analyser->setMinDecibels(0);
  analyser->setMaxDecibels(0);
  analyser->setChildren({buffer({0.1f})});
  SoundScene rig({destination({analyser})});
  Analyser unattached;
  CHECK_FALSE(rig.sound->analyserData(unattached));
  rig.mono(1);
  auto data = rig.sound->analyserData(*analyser);
  REQUIRE(data);
  REQUIRE(data->floatTimeDomainData.size() == 32);
  CHECK(data->floatTimeDomainData.front() == 0);
  CHECK(data->floatTimeDomainData.back() == 0.1f);

  rig.mono(63);
  rig.ctx.postEvent(analyser.get(), "fftSize", SFInt32{64});
  rig.ctx.tick(1);
  rig.mono(1);
  data = rig.sound->analyserData(*analyser);
  REQUIRE(data);
  CHECK(data->floatTimeDomainData == MFFloat(64, 0.1f));
  const double db = 20.0 * std::log10(0.1 * 0.42);
  REQUIRE(data->floatFrequencyData.size() == 32);
  REQUIRE(data->byteFrequencyData.size() == 32);
  CHECK(data->floatFrequencyData[0] == doctest::Approx(db));
  CHECK(data->byteFrequencyData[0] == 255); // DC exceeds the fallback ceiling of -30 dB.
  CHECK(data->byteFrequencyData[1] == static_cast<int>(255 * (20 * std::log10(0.025) + 100) / 70));

  rig.ctx.postEvent(analyser.get(), "fftSize", SFInt32{65536});
  rig.ctx.tick(2);
  rig.mono(1);
  data = rig.sound->analyserData(*analyser);
  REQUIRE(data);
  CHECK(data->floatFrequencyData.size() == 16384);
  rig.ctx.postEvent(analyser.get(), "fftSize", SFInt32{0});
  rig.ctx.tick(3);
  rig.mono(1);
  data = rig.sound->analyserData(*analyser);
  REQUIRE(data);
  CHECK(data->floatFrequencyData.size() == 16);
}

TEST_CASE("Analyser measures gained PCM and passes stereo output through") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({1}), buffer({-1})});
  auto analyser = std::make_shared<Analyser>();
  analyser->setChildren({merger});
  analyser->setFftSize(32);
  analyser->setGain(0.5f);
  SoundScene rig({destination({analyser})});
  CHECK(rig.stereo(1) == MFFloat{1.0f, -1.0f});
  auto data = rig.sound->analyserData(*analyser);
  REQUIRE(data);
  CHECK(data->floatTimeDomainData == MFFloat(32, 0));
  CHECK(data->floatFrequencyData == MFFloat(16, -std::numeric_limits<float>::infinity()));
  CHECK(data->byteFrequencyData == std::vector<std::uint8_t>(16, 0));
  rig.ctx.postEvent(analyser.get(), "enabled", false);
  rig.ctx.postEvent(merger.get(), "gain", 0.25f);
  rig.ctx.tick(1);
  CHECK(rig.stereo(1) == MFFloat{0.25f, -0.25f});
  // Change the mono content as well so an unwanted measurement is observable.
  auto left = std::dynamic_pointer_cast<BufferAudioSource>(merger->getChildren()[0]);
  rig.ctx.postEvent(left.get(), "gain", 0.0f);
  rig.ctx.tick(2);
  CHECK(rig.stereo(1) == MFFloat{0, -0.25f});
  auto bypass = rig.sound->analyserData(*analyser);
  REQUIRE(bypass);
  CHECK(bypass->floatTimeDomainData == data->floatTimeDomainData);
}

TEST_CASE("Analyser timing controls measurement without silencing PCM") {
  auto source = buffer({1.0f});
  auto analyser = std::make_shared<Analyser>();
  analyser->setChildren({source});
  analyser->setFftSize(32);
  analyser->setGain(0.25f);
  analyser->setStartTime(1);
  analyser->setPauseTime(2);
  analyser->setStopTime(4);
  SoundScene rig({destination({analyser})});
  const auto analyserData = [&] { return rig.sound->analyserData(*analyser); };

  CHECK(rig.ctx.postEvent(analyser.get(), "tailTime", SFTime{1.0}) == FieldWriteResult::Filtered);
  CHECK(rig.mono(1) == MFFloat{1.0f});
  CHECK_FALSE(analyserData());
  rig.ctx.tick(1);
  CHECK(rig.mono(1) == MFFloat{1.0f});
  REQUIRE(analyserData());
  CHECK(analyserData()->floatTimeDomainData.back() == 0.25f);
  rig.ctx.postEvent(source.get(), "gain", SFFloat{0.5f});
  rig.ctx.tick(2);
  CHECK(analyser->getIsPaused());
  CHECK(rig.mono(1) == MFFloat{0.5f});
  REQUIRE(analyserData());
  CHECK(analyserData()->floatTimeDomainData.back() == 0.25f);
  rig.ctx.postEvent(analyser.get(), "resumeTime", SFTime{3});
  rig.ctx.tick(3);
  CHECK(rig.mono(1) == MFFloat{0.5f});
  REQUIRE(analyserData());
  CHECK(analyserData()->floatTimeDomainData.back() == 0.125f);
  rig.ctx.postEvent(source.get(), "gain", SFFloat{1.0f});
  rig.ctx.tick(4);
  CHECK_FALSE(analyser->getIsActive());
  CHECK(rig.mono(1) == MFFloat{1.0f});
  REQUIRE(analyserData());
  CHECK(analyserData()->floatTimeDomainData.back() == 0.125f);
  CHECK(analyser->getTailTime() == 0);
}

TEST_CASE("Convolver respects start, pause, resume and stop times") {
  auto convolver = std::make_shared<Convolver>();
  convolver->setBuffer({1});
  convolver->setChildren({buffer({1})});
  convolver->setGain(0.25f);
  convolver->setStartTime(1);
  convolver->setPauseTime(2);
  convolver->setStopTime(4);
  SoundScene rig({destination({convolver})});
  CHECK(rig.mono(1) == MFFloat{0});
  rig.ctx.tick(1);
  CHECK(convolver->getIsActive());
  CHECK(rig.mono(1) == MFFloat{0.25f});
  rig.ctx.tick(2);
  CHECK(convolver->getIsPaused());
  CHECK(rig.mono(1) == MFFloat{0});
  rig.ctx.postEvent(convolver.get(), "resumeTime", SFTime{3});
  rig.ctx.tick(3);
  CHECK_FALSE(convolver->getIsPaused());
  CHECK(rig.mono(1) == MFFloat{0.25f});
  rig.ctx.tick(4);
  CHECK_FALSE(convolver->getIsActive());
  CHECK(convolver->getElapsedTime() == 2);
  CHECK(rig.mono(1) == MFFloat{0});
}

TEST_CASE("Oscillator and buffer sources render only during active unpaused time") {
  auto tone = oscillator(12000);
  auto samples = buffer({0, 1, 0, -1});
  const std::vector<std::shared_ptr<X3DSoundSourceNode>> sources{tone, samples};
  const MFFloat expected{0, 1, 0, -1};
  for (const auto &source : sources) {
    CAPTURE(source->nodeTypeName());
    source->setStartTime(1);
    source->setPauseTime(2);
    source->setStopTime(4);
    SoundScene rig({destination({source})});
    const auto audible = [&] {
      const auto pcm = rig.mono(4);
      REQUIRE(pcm.size() == expected.size());
      for (std::size_t i = 0; i < pcm.size(); ++i)
        CHECK(pcm[i] == doctest::Approx(expected[i]).epsilon(1e-5));
    };
    CHECK(rig.mono(4) == MFFloat(4, 0.0f));
    rig.ctx.tick(1);
    CHECK(source->getIsActive());
    audible();
    rig.ctx.tick(2);
    CHECK(source->getIsPaused());
    CHECK(rig.mono(4) == MFFloat(4, 0.0f));
    rig.ctx.postEvent(source.get(), "resumeTime", SFTime{3});
    rig.ctx.tick(3);
    CHECK_FALSE(source->getIsPaused());
    audible();
    rig.ctx.tick(4);
    CHECK_FALSE(source->getIsActive());
    CHECK(source->getElapsedTime() == 2);
    CHECK(rig.mono(4) == MFFloat(4, 0.0f));
  }
}

TEST_CASE("Timed sound processors gate their signal and bypass when disabled") {
  auto biquad = std::make_shared<BiquadFilter>();
  biquad->setType(BiquadTypeFilterChoices::LOWSHELF);
  biquad->setFrequency(4000);
  biquad->setGain(-6);
  biquad->setChildren({buffer({0.5f})});
  auto delay = std::make_shared<Delay>();
  delay->setGain(0.5f);
  delay->setChildren({buffer({0.5f})});
  auto compressor = std::make_shared<DynamicsCompressor>();
  compressor->setGain(0.5f);
  compressor->setChildren({buffer({0.5f})});
  auto gain = std::make_shared<Gain>();
  gain->setGain(0.5f);
  gain->setChildren({buffer({0.5f})});
  auto shaper = std::make_shared<WaveShaper>();
  shaper->setGain(0.5f);
  shaper->setCurve({-1, 1});
  shaper->setChildren({buffer({0.5f})});
  auto convolver = std::make_shared<Convolver>();
  convolver->setBuffer({0.5f});
  convolver->setChildren({buffer({0.5f})});

  const std::vector<std::shared_ptr<X3DSoundProcessingNode>> processors{
      biquad, delay, compressor, gain, shaper, convolver};
  for (const auto &processor : processors) {
    CAPTURE(processor->nodeTypeName());
    processor->setStartTime(1);
    processor->setPauseTime(2);
    processor->setStopTime(4);
    SoundScene rig({destination({processor})});
    CHECK(rig.mono(1) == MFFloat{0});
    rig.ctx.tick(1);
    CHECK(processor->getIsActive());
    const auto first = rig.mono(512).back();
    CHECK(first > 0.0f);
    CHECK(first < 0.49f);
    rig.ctx.tick(2);
    CHECK(processor->getIsPaused());
    CHECK(rig.mono(1) == MFFloat{0});
    rig.ctx.postEvent(processor.get(), "resumeTime", SFTime{3});
    rig.ctx.tick(3);
    CHECK_FALSE(processor->getIsPaused());
    CHECK(rig.mono(512).back() == doctest::Approx(first));
    rig.ctx.tick(4);
    CHECK_FALSE(processor->getIsActive());
    CHECK(processor->getElapsedTime() == 2);
    CHECK(rig.mono(1) == MFFloat{0});
    rig.ctx.postEvent(processor.get(), "enabled", SFBool{false});
    rig.ctx.tick(5);
    CHECK(rig.mono(4) == MFFloat(4, 0.5f));
  }
}

TEST_CASE("Gain applies linear amplification at activation without a tail") {
  auto gain = std::make_shared<Gain>();
  gain->setChildren({buffer({0.5f})});
  gain->setStartTime(1);
  gain->setStopTime(2);
  gain->setGain(2.0f);
  SoundScene rig({destination({gain})});
  CHECK(rig.ctx.postEvent(gain.get(), "tailTime", SFTime{1.0}) == FieldWriteResult::Filtered);
  CHECK(rig.mono(1) == MFFloat{0.0f});
  rig.ctx.tick(1.0);
  CHECK(rig.mono(1) == MFFloat{1.0f});
  rig.ctx.postEvent(gain.get(), "gain", SFFloat{-0.5f});
  rig.ctx.tick(1.5);
  CHECK(rig.mono(1) == MFFloat{-0.25f});
  rig.ctx.tick(2.0);
  CHECK(rig.mono(1) == MFFloat{0.0f});
  CHECK(gain->getTailTime() == 0);
}

TEST_CASE("Typed sound processor setters enforce the concrete zero tail") {
  Gain gain;
  Analyser analyser;
  X3DSoundProcessingNode &gainBase = gain;
  X3DSoundProcessingNode &analyserBase = analyser;
  const SFTime nonzero = 0.5;
  CHECK_THROWS_AS(gain.setTailTime(nonzero), std::out_of_range);
  CHECK_THROWS_AS(gainBase.setTailTime(SFTime{0.25}), std::out_of_range);
  CHECK_THROWS_AS(analyser.setTailTime(nonzero), std::out_of_range);
  CHECK_THROWS_AS(analyserBase.setTailTime(SFTime{0.25}), std::out_of_range);
  CHECK_NOTHROW(gainBase.setTailTime(SFTime{0}));
  CHECK_NOTHROW(analyserBase.setTailTime(SFTime{0}));
  CHECK(gain.getTailTime() == 0);
  CHECK(analyser.getTailTime() == 0);

  Convolver convolver;
  X3DSoundProcessingNode &convolverBase = convolver;
  CHECK_NOTHROW(convolverBase.setTailTime(nonzero));
  CHECK(convolverBase.getTailTime() == nonzero);
  CHECK_THROWS_AS(convolverBase.setTailTime(SFTime{-1}), std::out_of_range);
}

TEST_CASE("Convolver isolates stereo histories and clears the tail on IR replacement or stop") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({1, 0, 0}), buffer({0, 1, 0})});
  auto convolver = std::make_shared<Convolver>();
  convolver->setChildren({merger});
  convolver->setBuffer({0, 1});
  SoundScene rig({destination({convolver})});
  CHECK(rig.stereo(1) == MFFloat{0, 0});
  SUBCASE("unchanged IR keeps the tail across ticks") {
    rig.ctx.tick(1);
    CHECK(rig.stereo(2) == MFFloat{1, 0, 0, 1});
  }
  SUBCASE("same-length replacement drops pending taps") {
    rig.ctx.postEvent(convolver.get(), "buffer", MFFloat{0, 0.5f});
    rig.ctx.tick(1);
    CHECK(rig.stereo(2) == MFFloat{0, 0, 0, 0.5f});
    rig.ctx.postEvent(convolver.get(), "buffer", MFFloat{});
    rig.ctx.tick(2);
    CHECK(rig.stereo(3) == MFFloat(6, 0));
  }
  SUBCASE("a new activation starts with empty history") {
    rig.ctx.postEvent(convolver.get(), "stopTime", SFTime{1});
    rig.ctx.tick(1);
    rig.ctx.postEvent(convolver.get(), "startTime", SFTime{2});
    rig.ctx.tick(2);
    CHECK(convolver->getIsActive());
    CHECK(rig.stereo(1) == MFFloat{0, 0});
  }
}

TEST_CASE("Channel mixing follows every speaker layout and count mode") {
  constexpr float h = 0.7071067811865476f;
  const MFFloat mono{0.125f};
  const MFFloat stereo{0.125f, 0.25f};
  const MFFloat quad{0.125f, 0.25f, 0.375f, 0.5f};
  const MFFloat surround{0.125f, 0.25f, 0.375f, 0.5f, 0.625f, 0.75f};
  struct Conversion {
    MFFloat input;
    MFFloat expected;
  };
  // Web Audio 1.0 sections 4.4 and 4.5. Values identify each input channel,
  // including the LFE channel, which must disappear on down-mix.
  const std::vector<Conversion> conversions{
      {mono, {mono[0], mono[0]}},
      {mono, {mono[0], mono[0], 0, 0}},
      {mono, {0, 0, mono[0], 0, 0, 0}},
      {stereo, {stereo[0], stereo[1], 0, 0}},
      {stereo, {stereo[0], stereo[1], 0, 0, 0, 0}},
      {quad, {quad[0], quad[1], 0, 0, quad[2], quad[3]}},
      {stereo, {0.5f * (stereo[0] + stereo[1])}},
      {quad, {0.25f * (quad[0] + quad[1] + quad[2] + quad[3])}},
      {surround, {h * (surround[0] + surround[1]) + surround[2] +
                  0.5f * (surround[4] + surround[5])}},
      {quad, {0.5f * (quad[0] + quad[2]), 0.5f * (quad[1] + quad[3])}},
      {surround, {surround[0] + h * (surround[2] + surround[4]),
                  surround[1] + h * (surround[2] + surround[5])}},
      {surround, {surround[0] + h * surround[2], surround[1] + h * surround[2],
                  surround[4], surround[5]}},
      {quad, {quad[0], quad[1], quad[2]}},
      {{quad[0], quad[1], quad[2]}, {quad[0], quad[1], quad[2], 0}},
  };

  for (const auto &[input, expected] : conversions) {
    const int inputWidth = static_cast<int>(input.size());
    const int targetWidth = static_cast<int>(expected.size());
    CAPTURE(inputWidth);
    CAPTURE(targetWidth);
    BuiltinDspBackend dsp;
    NodeParams source;
    source.samples = input;
    source.sampleChannels = inputWidth;
    source.sampleRate = kRate;
    const auto sourceHandle = dsp.createNode(NodeKind::Buffer, source);
    dsp.setParam(sourceHandle, Param::PlaybackState, 1);
    NodeParams mixer;
    mixer.channelCount = targetWidth;
    const auto mix = dsp.createNode(NodeKind::Gain, mixer);
    dsp.connect(mix, sourceHandle);
    const auto probe = dsp.createNode(NodeKind::ChannelSelector, {});
    dsp.connect(probe, mix);

    auto verify = [&](ChannelCountMode mode, ChannelInterpretation interpretation,
                      const MFFloat &samples) {
      CAPTURE(static_cast<int>(mode));
      CAPTURE(static_cast<int>(interpretation));
      dsp.setParam(mix, Param::ChannelCountMode, static_cast<float>(mode));
      dsp.setParam(mix, Param::ChannelInterpretation, static_cast<float>(interpretation));
      // Read each lane through a selector so the final render's own conversion
      // cannot stand in for mixing at the Gain node.
      for (std::size_t i = 0; i <= samples.size(); ++i) {
        CAPTURE(i);
        dsp.setParam(probe, Param::ChannelSelection, static_cast<float>(i));
        MFFloat out;
        dsp.render(probe, 1, kRate, out);
        REQUIRE(out.size() == 1);
        CHECK(out[0] == doctest::Approx(i < samples.size() ? samples[i] : 0.0f));
      }
    };

    verify(ChannelCountMode::Max, ChannelInterpretation::Speakers, input);
    verify(ChannelCountMode::ClampedMax, ChannelInterpretation::Speakers,
           targetWidth < inputWidth ? expected : input);
    verify(ChannelCountMode::Explicit, ChannelInterpretation::Speakers, expected);
    verify(ChannelCountMode::Max, ChannelInterpretation::Discrete, input);
    MFFloat discrete = input;
    discrete.resize(std::min(input.size(), expected.size()));
    verify(ChannelCountMode::ClampedMax, ChannelInterpretation::Discrete, discrete);
    discrete.resize(expected.size());
    verify(ChannelCountMode::Explicit, ChannelInterpretation::Discrete, discrete);
  }
}

TEST_CASE("The backend's configured count controls clamped stereo downmix") {
  BuiltinDspBackend dsp;
  NodeParams constant;
  constant.samples = {1};
  constant.sampleRate = kRate;
  const auto right = dsp.createNode(NodeKind::Buffer, constant);
  dsp.setParam(right, Param::PlaybackState, 1);
  const auto merger = dsp.createNode(NodeKind::ChannelMerger, {});
  dsp.connect(merger, dsp.createNode(NodeKind::Gain, {}));
  dsp.connect(merger, right);
  NodeParams p;
  p.channelCount = 1;
  p.channelCountMode = ChannelCountMode::ClampedMax;
  const auto selector = dsp.createNode(NodeKind::ChannelSelector, p);
  dsp.connect(selector, merger);
  MFFloat out;
  dsp.render(selector, 1, kRate, out);
  CHECK(out == MFFloat{0.5f});
  dsp.setParam(selector, Param::ChannelInterpretation, static_cast<float>(ChannelInterpretation::Discrete));
  dsp.render(selector, 1, kRate, out);
  CHECK(out == MFFloat{0});
  dsp.setParam(selector, Param::ChannelCount, 2);
  dsp.setParam(selector, Param::ChannelSelection, 1);
  dsp.render(selector, 1, kRate, out);
  CHECK(out == MFFloat{1});

  dsp.setParam(merger, Param::ChannelCount, 1);
  dsp.setParam(merger, Param::ChannelCountMode, static_cast<float>(ChannelCountMode::ClampedMax));
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{0.5f});
  dsp.setParam(merger, Param::ChannelInterpretation, static_cast<float>(ChannelInterpretation::Discrete));
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{0});
}

TEST_CASE("A shared pending media source feeds both merger slots after one decode") {
  auto clip = std::make_shared<AudioClip>();
  auto movie = std::make_shared<MovieTexture>();
  SFNode source;
  SUBCASE("audio clip") { clip->setUrl({"clip"}); source = clip; }
  SUBCASE("movie audio") { movie->setUrl({"movie"}); source = movie; }
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({source, source});
  auto dest = destination({merger});
  bool ready = false;
  int decodes = 0;
  SoundSystem sound(std::make_shared<BuiltinDspBackend>());
  X3DExecutionContext ctx;
  sound.setAssetResolver([&](const auto &, auto) {
    return ready ? extract::AssetResult::makeReady({1}) : extract::AssetResult::makePending();
  });
  const auto decode = [&](const auto &) {
    ++decodes;
    DecodedAudio audio;
    audio.ok = true;
    audio.sampleRate = kRate;
    audio.samples = {1, -0.5f};
    return audio;
  };
  sound.setAudioDecoder(decode);
  sound.setMovieAudioDecoder(decode);
  sound.attach(dest.get(), ctx);
  clip->emitIsActive(true);
  movie->emitIsActive(true);
  ready = true;
  sound.update(0, ctx);
  CHECK(decodes == 1);
  MFFloat out;
  sound.renderStereo(2, kRate, out);
  CHECK(out == MFFloat{1, 1, -0.5f, -0.5f});
}

TEST_CASE("DynamicsCompressor publishes the applied reduction after a stereo render") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({nullptr, buffer({1})});
  auto compressor = std::make_shared<DynamicsCompressor>();
  compressor->setChildren({merger});
  compressor->setThreshold(-12);
  compressor->setRatio(2);
  compressor->setKnee(0);
  compressor->setAttack(0);
  SoundScene rig({destination({compressor})});
  auto out = rig.stereo(1);
  REQUIRE(out.size() == 2);
  CHECK(out[0] == 0);
  CHECK(out[1] == doctest::Approx(std::pow(10.0, -6.0 / 20.0)));
  rig.ctx.tick(1);
  CHECK(compressor->getReduction() == doctest::Approx(6));
  auto right = std::dynamic_pointer_cast<BufferAudioSource>(merger->getChildren()[1]);
  rig.ctx.postEvent(right.get(), "gain", SFFloat{0.0f});
  rig.ctx.tick(1.25);
  CHECK(rig.stereo(1) == MFFloat{0, 0});
  rig.ctx.tick(1.5);
  CHECK(compressor->getReduction() == 0);
  rig.ctx.postEvent(right.get(), "gain", SFFloat{1.0f});
  rig.ctx.postEvent(compressor.get(), "enabled", false);
  rig.ctx.tick(2);
  CHECK(rig.stereo(1) == MFFloat{0, 1});
  rig.ctx.tick(3);
  CHECK(compressor->getReduction() == 0);
}

TEST_CASE("Splitting and merging apply each gain once and detach removes live taps") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({1}), buffer({-1})});
  auto splitter = std::make_shared<ChannelSplitter>();
  splitter->setChildren({merger});
  auto receiver = std::make_shared<ChannelSelector>();
  splitter->setOutputs({nullptr, receiver});
  SoundScene rig({splitter, destination({receiver})});
  rig.ctx.postEvent(merger.get(), "gain", 0.5f);
  rig.ctx.postEvent(splitter.get(), "gain", 0.25f);
  rig.ctx.postEvent(receiver.get(), "gain", 0.5f);
  rig.ctx.tick(1);
  CHECK(rig.mono(1) == MFFloat{-0.0625f});
  rig.sound->detach(splitter.get(), rig.ctx);
  CHECK(rig.mono(1) == MFFloat{0});
  rig.sound->attach(splitter.get(), rig.ctx);
  rig.sound->attach(splitter.get(), rig.ctx);
  CHECK(rig.mono(1) == MFFloat{-0.0625f});
}

TEST_CASE("A failed panner does not consume a destination index or prevent retry") {
  struct FailPanner : RecordingBackend {
    bool fail = true;
    NodeHandle createNode(NodeKind kind, const NodeParams &params) override {
      if (fail && kind == NodeKind::Panner) return kInvalidNodeHandle;
      return RecordingBackend::createNode(kind, params);
    }
  };
  auto backend = std::make_shared<FailPanner>();
  SoundSystem sound(backend);
  X3DExecutionContext ctx;
  SFNode root;
  SUBCASE("classic sound") { root = std::make_shared<Sound>(); }
  SUBCASE("spatial sound") { root = std::make_shared<SpatialSound>(); }
  sound.attach(root.get(), ctx);
  CHECK(sound.destinationCount() == 0);
  backend->fail = false;
  sound.attach(root.get(), ctx);
  sound.attach(root.get(), ctx);
  CHECK(sound.destinationCount() == 1);
  CHECK(backend->connects.size() == 1);
}

TEST_CASE("SpatialSound Doppler uses transformed PCM velocity and resets on a repeated timestamp") {
  MFFloat samples(160);
  for (std::size_t i = 0; i < samples.size(); ++i)
    samples[i] = static_cast<float>(std::sin(2 * std::acos(-1.0) * 3 * i / samples.size()));
  auto source = std::make_shared<SpatialSound>();
  source->setChildren({buffer(samples)}); // 900 Hz
  source->setRolloffFactor(0);
  source->setDopplerEnabled(true);
  auto transform = std::make_shared<Transform>();
  transform->setChildren({source});
  transform->setTranslation({100, 0, 0});
  // Enrol the nested SpatialSound as the render destination.
  SoundScene rig({transform});
  rig.sound->attach(source.get(), rig.ctx);
  rig.ctx.tick(0);
  const auto strength = [&](double hz) { return goertzel(rig.mono(4800), hz, kRate); };
  CHECK(strength(900) > 0.45);
  rig.ctx.postEvent(transform.get(), "translation", SFVec3f{65.7f, 0, 0});
  rig.ctx.tick(1);
  CHECK(strength(1000) > 0.45);
  rig.ctx.postEvent(transform.get(), "translation", SFVec3f{31.4f, 0, 0});
  rig.ctx.tick(1);
  CHECK(strength(900) > 0.45);
}

TEST_CASE("SpatialSound uses the selected listener pose, cone and distance parameters") {
  auto source = std::make_shared<SpatialSound>();
  source->setChildren({buffer({1})});
  source->setLocation({4, 0, 0});
  source->setDirection({-1, 0, 0});
  source->setConeInnerAngle(0);
  source->setConeOuterAngle(static_cast<float>(std::acos(-1.0)));
  source->setConeOuterGain(0.2f);
  auto listener = std::make_shared<ListenerPointSource>();
  SUBCASE("distance, gain, intensity and direction follow field updates") {
    SoundScene rig({source, listener}, listener.get());
    CHECK(rmsR(rig.stereo(1)) == doctest::Approx(0.25));
    rig.ctx.postEvent(source.get(), "distanceModel", DistanceModelChoices::LINEAR);
    rig.ctx.postEvent(source.get(), "referenceDistance", SFFloat{2});
    rig.ctx.postEvent(source.get(), "maxDistance", SFFloat{6});
    rig.ctx.postEvent(source.get(), "rolloffFactor", SFFloat{0.5});
    rig.ctx.postEvent(source.get(), "gain", SFFloat{0.5});
    rig.ctx.postEvent(source.get(), "intensity", SFFloat{0.5});
    rig.ctx.postEvent(listener.get(), "gain", SFFloat{0.5});
    rig.ctx.tick(1);
    // Linear distance gain, the two authored linear gains, and -10 dB intensity.
    const double expected = 0.75 * 0.5 * 0.5 * std::sqrt(0.1);
    CHECK(rmsR(rig.stereo(1)) == doctest::Approx(expected));
    rig.ctx.postEvent(source.get(), "direction", SFVec3f{1, 0, 0});
    rig.ctx.tick(2);
    CHECK(rmsR(rig.stereo(1)) == doctest::Approx(expected * 0.2));
    rig.ctx.postEvent(source.get(), "direction", SFVec3f{-1, 1, 0});
    rig.ctx.tick(3);
    CHECK(rmsR(rig.stereo(1)) == doctest::Approx(expected * 0.6));
    rig.ctx.postEvent(source.get(), "coneInnerAngle", SFFloat{3});
    rig.ctx.postEvent(source.get(), "coneOuterAngle", SFFloat{6});
    rig.ctx.tick(4);
    CHECK(rmsR(rig.stereo(1)) == doctest::Approx(expected));
  }
  SUBCASE("view tracking replaces the authored pose") {
    listener->setOrientation({0, 1, 0, static_cast<float>(std::acos(-1.0))});
    source->setRolloffFactor(0);
    SoundScene rig({source, listener}, listener.get());
    CHECK(rmsL(rig.stereo(1)) == doctest::Approx(1));
    rig.ctx.setViewerWorldPose(Mat4::translation({8, 0, 0}));
    rig.ctx.postEvent(listener.get(), "trackCurrentView", true);
    rig.ctx.tick(1);
    const auto out = rig.stereo(1);
    CHECK(rmsL(out) == doctest::Approx(0.2));
    CHECK(rmsR(out) < 1e-6);
  }
  SUBCASE("without a ListenerPointSource the listener is the current view") {
    source->setRolloffFactor(0);
    SoundScene rig({source});
    // §16.4.13: from the unbound viewer at (0 0 10) the source at (4 0 0) is
    // to the right; from (8 0 0) it is to the left, behind its own cone.
    CHECK(rmsR(rig.stereo(1)) > rmsL(rig.stereo(1)));
    rig.ctx.setViewerWorldPose(Mat4::translation({8, 0, 0}));
    rig.ctx.tick(1);
    const auto out = rig.stereo(1);
    CHECK(rmsL(out) == doctest::Approx(0.2));
    CHECK(rmsR(out) < 1e-6);
  }
  SUBCASE("spatialize false centres the attenuated signal") {
    source->setSpatializeUnchecked(false);
    SoundScene rig({source, listener}, listener.get());
    const auto out = rig.stereo(1);
    CHECK(rmsL(out) == doctest::Approx(0.25 / std::sqrt(2.0)));
    CHECK(rmsR(out) == doctest::Approx(rmsL(out)));
  }
}

TEST_CASE("A scene ListenerPointSource is heard from without host registration") {
  // §16.4.13: the source at (4 0 0) faces -X with a 0.2 outer cone.
  auto source = std::make_shared<SpatialSound>();
  source->setChildren({buffer({1})});
  source->setLocation({4, 0, 0});
  source->setDirection({-1, 0, 0});
  source->setConeInnerAngle(0);
  source->setConeOuterAngle(static_cast<float>(std::acos(-1.0)));
  source->setConeOuterGain(0.2f);
  source->setRolloffFactor(0);
  // Turned to face +Z, so the source is on its left.
  auto turned = std::make_shared<ListenerPointSource>();
  turned->setOrientation({0, 1, 0, static_cast<float>(std::acos(-1.0))});
  // Facing -Z at (8 0 0): the source is on its left, behind its cone.
  auto behind = std::make_shared<ListenerPointSource>();
  behind->setPosition({8, 0, 0});
  const auto heardLeft = [](SoundScene &rig, double left) {
    const auto out = rig.stereo(1);
    CHECK(rmsL(out) == doctest::Approx(left));
    CHECK(rmsR(out) < 1e-6);
  };
  const auto heardFromView = [](SoundScene &rig) {
    // The unbound viewer at (0 0 10) hears the source on its right.
    const auto out = rig.stereo(1);
    CHECK(rmsR(out) > rmsL(out));
  };

  SUBCASE("the first enabled listener in scene order is used") {
    SoundScene rig({source, turned, behind});
    CHECK(rig.sound->listener() == turned.get());
    CHECK(turned->getIsActive());
    heardLeft(rig, 1);
    rig.ctx.postEvent(turned.get(), "enabled", false);
    rig.ctx.tick(1);
    CHECK(rig.sound->listener() == behind.get());
    heardLeft(rig, 0.2);
    rig.ctx.postEvent(behind.get(), "enabled", false);
    rig.ctx.tick(2);
    CHECK(rig.sound->listener() == nullptr);
    heardFromView(rig);
    rig.ctx.postEvent(turned.get(), "enabled", true);
    rig.ctx.tick(3);
    CHECK(rig.sound->listener() == turned.get());
    heardLeft(rig, 1);
  }
  SUBCASE("a stopped listener is not used") {
    SoundScene rig({source, turned});
    heardLeft(rig, 1);
    rig.ctx.postEvent(turned.get(), "stopTime", SFTime{1});
    rig.ctx.tick(1);
    CHECK_FALSE(turned->getIsActive());
    rig.ctx.tick(2);
    CHECK(rig.sound->listener() == nullptr);
    heardFromView(rig);
  }
  SUBCASE("the host override wins until it is dropped") {
    SoundScene rig({source, turned}, behind.get());
    heardLeft(rig, 0.2);
    rig.sound->setListener(nullptr);
    rig.ctx.tick(1);
    CHECK(rig.sound->listener() == turned.get());
    heardLeft(rig, 1);
  }
  SUBCASE("a detached listener is not used") {
    SoundScene rig({source, turned});
    rig.sound->detach(turned.get(), rig.ctx);
    rig.ctx.tick(1);
    CHECK(rig.sound->listener() == nullptr);
    heardFromView(rig);
  }
}

TEST_CASE("SpatialSound destinations hear simultaneous listeners in their own layers") {
  auto firstSource = std::make_shared<SpatialSound>();
  auto secondSource = std::make_shared<SpatialSound>();
  for (const auto &source : {firstSource, secondSource}) {
    source->setChildren({buffer({1.0f})});
    source->setLocation({1.0f, 0.0f, 0.0f});
    source->setRolloffFactor(0.0f);
  }
  auto firstListener = std::make_shared<ListenerPointSource>();
  auto secondListener = std::make_shared<ListenerPointSource>();
  secondListener->setPosition({2.0f, 0.0f, 0.0f});
  auto firstLayer = std::make_shared<Layer>();
  auto secondLayer = std::make_shared<Layer>();
  firstLayer->setChildren({firstListener, firstSource});
  secondLayer->setChildren({secondListener, secondSource});
  auto layers = std::make_shared<LayerSet>();
  layers->setLayers({firstLayer, secondLayer});
  layers->setOrder({1, 2});

  Scene scene;
  scene.rootNodes = {layers};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachStandardRuntime(scene, ctx);
  auto sound = std::make_shared<SoundSystem>(std::make_shared<BuiltinDspBackend>());
  for (X3DNode *node : std::array<X3DNode *, 4>{firstListener.get(), secondListener.get(),
                                             firstSource.get(), secondSource.get()})
    sound->attach(node, ctx);
  ctx.addSystem(sound);
  ctx.tick(0);
  REQUIRE(ctx.layerOf(firstSource.get()) == firstLayer.get());
  REQUIRE(ctx.layerOf(secondSource.get()) == secondLayer.get());
  CHECK(firstListener->getIsActive());
  CHECK(secondListener->getIsActive());

  std::vector<float> out;
  sound->renderStereo(1, kRate, out, 0);
  CHECK(rmsL(out) < 1e-6);
  CHECK(rmsR(out) == doctest::Approx(1.0));
  sound->renderStereo(1, kRate, out, 1);
  CHECK(rmsL(out) == doctest::Approx(1.0));
  CHECK(rmsR(out) < 1e-6);

  ctx.postEvent(secondListener.get(), "enabled", false);
  ctx.tick(1);
  sound->renderStereo(1, kRate, out, 1);
  CHECK(rmsR(out) > rmsL(out));
  sound->renderStereo(1, kRate, out, 0);
  CHECK(rmsL(out) < 1e-6);
  CHECK(rmsR(out) == doctest::Approx(1.0));

  REQUIRE(ctx.postEvent(layers.get(), "order", MFInt32{1}) == FieldWriteResult::Ok);
  ctx.tick(2);
  sound->renderStereo(1, kRate, out, 1);
  CHECK(out == MFFloat{0, 0});
}

TEST_CASE("ListenerPointSource Doppler shifts a stationary source as the listener moves") {
  auto source = std::make_shared<SpatialSound>();
  source->setChildren({oscillator(900.0f)});
  source->setLocation({0.0f, 0.0f, -50.0f});
  source->setRolloffFactor(0.0f);
  auto listener = std::make_shared<ListenerPointSource>();
  listener->setDopplerEnabled(true);
  SoundScene rig({source, listener});
  CHECK(goertzel(rig.mono(4800), 900.0, kRate) > 0.45);

  rig.ctx.postEvent(listener.get(), "position", SFVec3f{0.0f, 0.0f, -34.3f});
  rig.ctx.tick(1);
  const auto moved = rig.mono(4800);
  CHECK(goertzel(moved, 990.0, kRate) > 0.45);
  CHECK(goertzel(moved, 900.0, kRate) < 0.01);
}

TEST_CASE("Invalid render rates and lengths preserve the latest analyser window") {
  BuiltinDspBackend dsp;
  const auto analyser = dsp.createNode(NodeKind::Analyser, {});
  dsp.connect(analyser, dsp.createNode(NodeKind::Oscillator, {}));
  MFFloat out;
  dsp.renderStereo(analyser, 3, std::numeric_limits<float>::infinity(), out);
  CHECK(out == MFFloat(6, 0));
  CHECK_FALSE(dsp.analyserData(analyser));
  dsp.render(analyser, 8, kRate, out);
  const auto previous = dsp.analyserData(analyser);
  REQUIRE(previous);
  dsp.render(analyser, -1, kRate, out);
  CHECK(out.empty());
  dsp.render(analyser, 10, 0, out);
  CHECK(out == MFFloat(10, 0));
  const auto current = dsp.analyserData(analyser);
  REQUIRE(current);
  CHECK(current->floatTimeDomainData == previous->floatTimeDomainData);
  dsp.render(kInvalidNodeHandle, 1, kRate, out);
  CHECK(out == MFFloat{0});
}

TEST_CASE("A nonfinite impulse tap is silent and an unchanged IR retains its tail") {
  auto convolver = std::make_shared<Convolver>();
  convolver->setChildren({buffer({1, 0})});
  convolver->setBuffer({std::numeric_limits<float>::quiet_NaN(), 1});
  SoundScene rig({destination({convolver})});
  CHECK(rig.mono(1) == MFFloat{0});
  rig.ctx.tick(1);
  CHECK(rig.mono(1) == MFFloat{1});
}

TEST_CASE("Fractional delay wraps at the start of the ring on both channels") {
  auto merger = std::make_shared<ChannelMerger>();
  merger->setChildren({buffer({1, 0, 0}), buffer({0, 1, 0})});
  auto delay = std::make_shared<Delay>();
  delay->setChildren({merger});
  delay->setMaxDelayTime(1);
  delay->setDelayTime(1e-25);
  SoundScene rig({destination({delay})});
  CHECK(rig.stereo(1) == MFFloat{1, 0});
  rig.ctx.postEvent(delay.get(), "delayTime", SFTime{0.5 / kRate});
  rig.ctx.tick(1);
  const auto out = rig.stereo(1);
  REQUIRE(out.size() == 2);
  CHECK(out[0] == doctest::Approx(0.5));
  CHECK(out[1] == doctest::Approx(0.5));
}

TEST_CASE("Doppler bounds the radial speed and ignores transverse motion") {
  BuiltinDspBackend dsp;
  NodeParams pcm;
  for (int i = 0; i < 64; ++i) pcm.samples.push_back(i / 64.0f);
  pcm.sampleRate = kRate;
  const auto source = dsp.createNode(NodeKind::Buffer, pcm);
  dsp.setParam(source, Param::PlaybackState, 1);
  NodeParams spatial;
  spatial.dopplerEnabled = true;
  spatial.rolloffFactor = 0;
  spatial.sourcePosition[0] = 1;
  double step = 1;
  SUBCASE("approaching above the speed of sound") {
    spatial.sourceVelocity[0] = -700;
    step = 20;
  }
  SUBCASE("transverse motion") { spatial.sourceVelocity[1] = 700; }
  SUBCASE("receding source") { spatial.sourceVelocity[0] = 343; step = 1 / 1.95; }
  const auto panner = dsp.createNode(NodeKind::Panner, spatial);
  dsp.connect(panner, source);
  MFFloat out;
  dsp.renderStereo(panner, 2, kRate, out);
  REQUIRE(out.size() == 4);
  CHECK(out[3] == doctest::Approx(step / 64));
}

TEST_CASE("Convolver with a long impulse response matches direct convolution across odd blocks") {
  // 9,000 taps run through the partitioned FFT path (B = 256), with render
  // blocks that start and end inside partitions.
  std::uint32_t seed = 12345;
  const auto noise = [&seed] {
    seed = seed * 1664525u + 1013904223u;
    return static_cast<float>(seed >> 8) / static_cast<float>(1u << 24) * 2.0f - 1.0f;
  };
  MFFloat input(997), ir(9000);
  for (auto &v : input) v = noise();
  for (std::size_t i = 0; i < ir.size(); ++i)
    ir[i] = 0.02f * noise() * static_cast<float>(std::exp(-double(i) / 3000.0));
  auto convolver = std::make_shared<Convolver>();
  convolver->setChildren({buffer(input)});
  convolver->setBuffer(ir);
  SoundScene rig({destination({convolver})});

  std::vector<float> output;
  for (int frames : {1, 127, 1000, 4097, 256, 3, 9000, 5519}) {
    const auto block = rig.mono(frames);
    output.insert(output.end(), block.begin(), block.end());
  }
  double worst = 0.0;
  for (std::size_t n = 0; n < output.size(); ++n) {
    double expected = 0.0;
    for (std::size_t k = 0; k <= n && k < ir.size(); ++k)
      expected += double(ir[k]) * input[(n - k) % input.size()];
    worst = std::max(worst, std::abs(expected - output[n]));
  }
  CHECK(worst < 1e-4);
}

TEST_CASE("SpatialSound Doppler ignores jumps") {
  MFFloat samples(160);
  for (std::size_t i = 0; i < samples.size(); ++i)
    samples[i] = static_cast<float>(std::sin(2 * std::acos(-1.0) * 3 * i / samples.size()));
  auto source = std::make_shared<SpatialSound>();
  source->setChildren({buffer(samples)}); // 900 Hz
  source->setRolloffFactor(0);
  source->setDopplerEnabled(true);

  SUBCASE("a source step faster than sound is a teleport") {
    auto transform = std::make_shared<Transform>();
    transform->setChildren({source});
    transform->setTranslation({100, 0, 0});
    SoundScene rig({transform});
    rig.sound->attach(source.get(), rig.ctx);
    rig.ctx.tick(0);
    const auto strength = [&](double hz) { return goertzel(rig.mono(4800), hz, kRate); };
    CHECK(strength(900) > 0.45);
    rig.ctx.postEvent(transform.get(), "translation", SFVec3f{1100, 0, 0});
    rig.ctx.tick(1);
    CHECK(strength(900) > 0.45);
  }
  SUBCASE("binding another viewpoint moves a tracking listener without velocity") {
    source->setLocation({0, 0, -100});
    auto near = std::make_shared<Viewpoint>();
    near->setPosition({0, 0, 0});
    auto far = std::make_shared<Viewpoint>();
    far->setPosition({0, 0, 50});
    auto listener = std::make_shared<ListenerPointSource>();
    listener->setTrackCurrentView(true);
    SoundScene rig({near, far, source, listener}, listener.get());
    rig.ctx.tick(1);
    const auto strength = [&](double hz) { return goertzel(ear(rig.stereo(4800), 0), hz, kRate); };
    CHECK(strength(900) > 0.2);
    rig.ctx.postEvent(far.get(), "set_bind", SFBool{true});
    rig.ctx.tick(2);
    CHECK(rig.ctx.boundViewpoint() == far.get());
    CHECK(strength(900) > 0.2);
    CHECK(strength(785) < 0.05);
  }
}

TEST_CASE("A disabled merger passes its input without gain; an inactive one is silent") {
  BuiltinDspBackend dsp;
  NodeParams constant;
  constant.samples = {1};
  constant.sampleRate = kRate;
  const auto left = dsp.createNode(NodeKind::Buffer, constant);
  dsp.setParam(left, Param::PlaybackState, 1);
  NodeParams mp;
  mp.gain = 0.25f;
  const auto merger = dsp.createNode(NodeKind::ChannelMerger, mp);
  dsp.connect(merger, left);
  MFFloat out;
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{0.25f});
  dsp.setParam(merger, Param::Enabled, 0);
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{1});
  dsp.setParam(merger, Param::Enabled, 1);
  dsp.setParam(merger, Param::PlaybackState, 0);
  dsp.render(merger, 1, kRate, out);
  CHECK(out == MFFloat{0});
}

TEST_CASE("A non-finite sample or parameter does not poison a BiquadFilter") {
  BuiltinDspBackend dsp;
  NodeParams bp;
  bp.samples = {std::numeric_limits<float>::quiet_NaN(), 1, 1, 1, 1, 1, 1, 1};
  bp.sampleRate = kRate;
  const auto src = dsp.createNode(NodeKind::Buffer, bp);
  dsp.setParam(src, Param::PlaybackState, 1);
  NodeParams fp;
  fp.frequency = 1000;
  const auto filter = dsp.createNode(NodeKind::Biquad, fp);
  dsp.connect(filter, src);
  MFFloat out;
  dsp.render(filter, 8, kRate, out);
  REQUIRE(out.size() == 8);
  CHECK(out[0] == 0.0f);
  for (float s : out) CHECK(std::isfinite(s));
  // The filter runs again on the following samples (the last one blends the
  // looped NaN back in, so stop before it).
  CHECK(out[1] > 0.0f);
  CHECK(out[6] > out[1]);

  // A NaN cutoff passes the input through.
  dsp.setParam(filter, Param::Frequency, std::numeric_limits<float>::quiet_NaN());
  dsp.render(filter, 8, kRate, out);
  for (float s : out) CHECK((s == 1.0f || s == 0.0f));
}
