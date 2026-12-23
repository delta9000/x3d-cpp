#include "AudioBackend.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/Analyser.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/ChannelMerger.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::rms;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_analyser");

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

TEST_CASE("Analyser mixes wide input to mono by the speaker equations") {
  const auto measured = [](MFFloat frame) {
    auto source = buffer(frame);
    source->setNumberOfChannels(static_cast<int>(frame.size()));
    auto analyser = std::make_shared<Analyser>();
    analyser->setChildren({source});
    analyser->setFftSize(32);
    SoundScene rig({destination({analyser})});
    rig.stereo(32);
    const auto data = rig.sound->analyserData(*analyser);
    REQUIRE(data);
    return data->floatTimeDomainData.back();
  };
  CHECK(measured({0.5f, 0.25f}) == doctest::Approx(0.375));
  CHECK(measured({0.5f, 0.25f, 0.125f, 0.125f}) == doctest::Approx(0.25));
  // sqrt(1/2) (L + R) + C + (SL + SR) / 2, without LFE.
  CHECK(measured({0.5f, 0.25f, 0.125f, 1.0f, 0.25f, 0.125f}) ==
        doctest::Approx(0.75 * std::sqrt(0.5) + 0.125 + 0.1875));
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

TEST_SUITE_END();
