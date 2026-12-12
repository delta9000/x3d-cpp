#include "WavDecoder.hpp"
#include "doctest/doctest.h"
#include "sound_test_detail.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::test::sound_detail;

TEST_SUITE_BEGIN("sound_wav_decoder");

TEST_CASE("wav") {
  const DecodedAudio a = io::wav::decodeWav(makeWav16(8000, 2, 4000));
  CHECK_MESSAGE((a.ok), "wav: 16-bit stereo decodes");
  CHECK(a.channels == 2);
  REQUIRE(a.samples.size() == 8000);
  CHECK(a.samples[4002] == a.samples[2]);
  CHECK_MESSAGE((a.sampleRate == 8000.0f), "wav: sample rate read from fmt");
  CHECK_MESSAGE((std::fabs(a.duration() - 0.5) < 1e-9), "wav: duration = frames / rate");
  CHECK_MESSAGE((std::fabs(a.samples[2] - 16384.0f / 32768.0f) < 1e-3f),
                "wav: 16-bit scaled to [-1,1]");
  CHECK_MESSAGE((!io::wav::decodeWav({'n', 'o', 'p', 'e'}).ok), "wav: garbage is rejected");
  std::vector<std::uint8_t> trunc = makeWav16(8000, 1, 100);
  trunc.resize(30);
  CHECK_MESSAGE((!io::wav::decodeWav(trunc).ok), "wav: a truncated header is rejected");
}

TEST_CASE("reference WAV decoder preserves samples at four integer PCM widths") {
  for (int bytes : {1, 2, 3, 4}) {
    CAPTURE(bytes);
    auto wav = pcmHeader(24000, 1, bytes, 3);
    const auto midpoint = std::uint32_t{1} << (bytes * 8 - 1);
    for (const auto sample : {std::uint32_t{0} - midpoint / 2, std::uint32_t{0}, midpoint / 2}) {
      const auto encoded = bytes == 1 ? sample + midpoint : sample;
      for (int byte = 0; byte < bytes; ++byte) wav.push_back(std::uint8_t(encoded >> (byte * 8)));
    }
    if (wav.size() % 2) wav.push_back(0);
    const auto decoded = io::wav::decodeWav(wav);
    REQUIRE(decoded.ok);
    CHECK(decoded.samples == std::vector<float>{-0.5f, 0.0f, 0.5f});
    CHECK(decoded.sampleRate == 24000.0f);
    CHECK(decoded.duration() == doctest::Approx(3.0 / 24000));
  }
}

TEST_SUITE_END();
