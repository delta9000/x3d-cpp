// SpatialSound panning, listener selection, and Doppler.
#include "AudioBackend.hpp"
#include "RecordingBackend.hpp"
#include "SoundSystem.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"
#include "dsp/BuiltinDspBackend.hpp"
#include "dsp_metrics.hpp"
#include "sound_test_detail.hpp"
#include "x3d/nodes/Layer.hpp"
#include "x3d/nodes/LayerSet.hpp"
#include "x3d/nodes/ListenerPointSource.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::goertzel;
using x3d::test::rmsL;
using x3d::test::rmsR;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_spatial");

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

TEST_CASE("ListenerPointSource Doppler shifts a moving classic Sound") {
  auto sound = std::make_shared<Sound>();
  sound->setChildren({oscillator(900.0f)});
  sound->setLocation({0.0f, 0.0f, -100.0f});
  for (auto set : {&Sound::setMinFront, &Sound::setMinBack}) (sound.get()->*set)(500.0f);
  for (auto set : {&Sound::setMaxFront, &Sound::setMaxBack}) (sound.get()->*set)(1000.0f);
  auto listener = std::make_shared<ListenerPointSource>();
  listener->setTrackCurrentView(true);
  listener->setDopplerEnabled(true);
  SoundScene rig({sound, listener});
  CHECK(goertzel(rig.mono(4800), 900.0, kRate) > 0.45);

  // 900 * 343 / (343 - 34.3) = 1000 Hz.
  rig.ctx.postEvent(sound.get(), "location", SFVec3f{0.0f, 0.0f, -65.7f});
  rig.ctx.tick(1);
  const auto moved = rig.mono(4800);
  CHECK(goertzel(moved, 1000.0, kRate) > 0.45);
  CHECK(goertzel(moved, 900.0, kRate) < 0.01);

  rig.ctx.postEvent(listener.get(), "dopplerEnabled", SFBool{false});
  rig.ctx.postEvent(sound.get(), "location", SFVec3f{0.0f, 0.0f, -31.4f});
  rig.ctx.tick(2);
  CHECK(goertzel(rig.mono(4800), 900.0, kRate) > 0.45);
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

TEST_SUITE_END();
