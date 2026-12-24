#include "doctest/doctest.h"
#include "c_api_test_calls.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <string>

TEST_SUITE_BEGIN("c_api_audio");

TEST_CASE("C API pulls stereo audio at the current scene time") {
  const char xml[] = R"(<X3D version='4.1' profile='Full'><Scene>
    <Viewpoint position='0 0 0'/>
    <Sound location='0 0 0'>
      <OscillatorSource containerField='children' frequency='440' startTime='0.1'/>
    </Sound>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.enable_audio = 1;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK);

  constexpr uint32_t frames = 1024;
  constexpr float rate = 8000.0f;
  std::array<float, 2 * frames> block{};
  REQUIRE(x3d_session_render_audio(session, block.data(), frames, 2, rate) == X3D_OK);
  double energy = 0;
  double stereoError = 0;
  for (uint32_t i = 0; i < frames; ++i) {
    const double left = block[2 * i], right = block[2 * i + 1];
    energy += left * left;
    stereoError += (left - right) * (left - right);
  }
  REQUIRE(energy / frames > 0.01);
  CHECK(stereoError < 1e-6);

  // Find the peak across the nonnegative DFT bins of the left channel.
  uint32_t peakBin = 0;
  double peakPower = 0;
  for (uint32_t bin = 0; bin <= frames / 2; ++bin) {
    double real = 0, imaginary = 0;
    for (uint32_t i = 0; i < frames; ++i) {
      const double phase = 2 * std::numbers::pi * bin * i / frames;
      real += block[2 * i] * std::cos(phase);
      imaginary += block[2 * i] * std::sin(phase);
    }
    const double power = real * real + imaginary * imaginary;
    if (power > peakPower) {
      peakPower = power;
      peakBin = bin;
    }
  }
  CHECK(std::abs(peakBin * rate / frames - 440.0f) <= rate / frames);

  // The next block starts at sample 1024 even though the scene did not tick.
  std::array<float, 2> next{};
  REQUIRE(x3d_session_render_audio(session, next.data(), 1, 2, rate) == X3D_OK);
  const double step = 2 * std::numbers::pi * 440 / rate;
  const double expected = 2 * std::cos(step) * block[2 * frames - 2] - block[2 * frames - 4];
  CHECK(next[0] == doctest::Approx(expected));
  CHECK(next[1] == doctest::Approx(expected));
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API audio mixes every Sound in the scene") {
  const auto rms = [](const char *sounds) {
    const std::string xml = std::string("<X3D version='4.1' profile='Full'><Scene>"
                                        "<Viewpoint position='0 0 0'/>") + sounds + "</Scene></X3D>";
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.enable_audio = 1;
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 0.0) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK);
    std::array<float, 2048> block{};
    REQUIRE(x3d_session_render_audio(session, block.data(), 1024, 2, 8000) == X3D_OK);
    CHECK(x3d_session_destroy(session) == X3D_OK);
    double energy = 0;
    for (const float sample : block) energy += double(sample) * sample;
    return std::sqrt(energy / block.size());
  };
#define X3D_TEST_SOUND(where, hz)                                                                \
  "<Sound location='" where "'><OscillatorSource containerField='children' frequency='" hz       \
  "' startTime='0.1'/></Sound>"
  const double far = rms(X3D_TEST_SOUND("9000 0 0", "250"));
  const double low = rms(X3D_TEST_SOUND("0 0 0", "250"));
  const double high = rms(X3D_TEST_SOUND("0 0 0", "500"));
  CHECK(far == 0.0);
  REQUIRE(low > 0.1);
  // The first Sound is out of range; the later ones still play.
  CHECK(rms(X3D_TEST_SOUND("9000 0 0", "250") X3D_TEST_SOUND("0 0 0", "250")) == doctest::Approx(low));
  // Tones of different frequency add in power.
  CHECK(rms(X3D_TEST_SOUND("0 0 0", "250") X3D_TEST_SOUND("0 0 0", "500")) ==
        doctest::Approx(std::hypot(low, high)).epsilon(0.02));
#undef X3D_TEST_SOUND
}

TEST_CASE("C API audio opt-in and pull argument checks") {
  const char xml[] = "<X3D version='4.0' profile='Full'><Scene/></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  x3d_session *session = nullptr;
  std::array<float, 2> out{1.0f, 1.0f};
  SUBCASE("default options") {
    REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 2, 48000) == X3D_ERR_UNSUPPORTED);
  }
  SUBCASE("zero-initialized options") {
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 2, 48000) == X3D_ERR_UNSUPPORTED);
  }
  SUBCASE("older options end before the audio flag") {
    options.struct_size = offsetof(x3d_session_options, enable_audio);
    options.enable_audio = 1;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 2, 48000) == X3D_ERR_UNSUPPORTED);
  }
  SUBCASE("enabled without a destination") {
    options.enable_audio = 1;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    CHECK(x3d_session_render_audio(nullptr, out.data(), 1, 2, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, nullptr, 1, 2, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, out.data(), 0, 2, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, out.data(), 16385, 2, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 0, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 33, 48000) == X3D_ERR_ARGUMENT);
    for (float rate : {0.0f, -1.0f, 384001.0f, std::numeric_limits<float>::infinity(),
                       std::numeric_limits<float>::quiet_NaN()})
      CHECK(x3d_session_render_audio(session, out.data(), 1, 2, rate) == X3D_ERR_ARGUMENT);
    CHECK(out[0] == 1.0f);
    CHECK(out[1] == 1.0f);
    REQUIRE(x3d_session_render_audio(session, out.data(), 1, 2, 48000) == X3D_OK);
    CHECK(out[0] == 0.0f);
    CHECK(out[1] == 0.0f);
  }
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_SUITE_END();

TEST_CASE("C API audio hears the microphone and streams through the host") {
  const std::string xml = "<X3D version='4.1' profile='Full'><Scene><Viewpoint position='0 0 0'/>"
      "<Sound><MicrophoneSource DEF='Mic' containerField='children' mediaDeviceID='desk'/></Sound>"
      "<Sound><StreamAudioSource containerField='children' streamIdentifier='\"a\" \"b\"'/></Sound>"
      "<Sound><MicrophoneSource containerField='children' enabled='false'/></Sound></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  struct Heard {
    const x3d_node *microphone = nullptr;
    std::string device, streams;
    float rate = 0;
    int calls = 0;
    uint32_t channels = 1;
  } heard;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.enable_audio = 1;
  options.audio_input_user = &heard;
  options.audio_input_handler = [](void *user, const x3d_audio_input_request *request, size_t size,
                                   float *samples) -> uint32_t {
    auto &h = *static_cast<Heard *>(user);
    ++h.calls;
    if (size != sizeof *request || request->frames != 64) return 0;
    h.rate = request->sample_rate;
    if (!request->microphone) {
      for (size_t i = 0; i < request->stream_count; ++i)
        h.streams.append(request->streams[i].data, request->streams[i].size);
      return 0;
    }
    h.microphone = request->node;
    h.device = request->media_device_id;
    for (uint32_t i = 0; i < request->frames; ++i) samples[i] = 0.5f;
    return h.channels;
  };
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1.0) == X3D_OK);
  std::array<float, 128> block{};
  const auto peak = [&] {
    REQUIRE(x3d_session_render_audio(session, block.data(), 64, 2, 8000.0f) == X3D_OK);
    float loudest = 0;
    for (const float sample : block) loudest = std::max(loudest, std::abs(sample));
    return loudest;
  };
  CHECK(peak() > 0.1f);
  CHECK(heard.calls == 2);
  CHECK(heard.device == "desk");
  CHECK(heard.streams == "ab");
  CHECK(heard.rate == 8000.0f);
  const x3d_node *microphone = nullptr;
  REQUIRE(x3d_session_find_def(session, "Mic", &microphone) == X3D_OK);
  CHECK(heard.microphone == microphone);
  heard.channels = 3;
  peak();
  CHECK(peak() == 0.0f);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}
