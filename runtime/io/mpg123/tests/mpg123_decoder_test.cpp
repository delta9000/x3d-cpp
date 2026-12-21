#include "Mpg123AudioDecoder.hpp"

#include "WavDecoder.hpp"
#include "doctest/doctest.h"

#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using x3d::runtime::DecodedAudio;
using x3d::runtime::firstAudioDecoderOf;
using x3d::runtime::io::mpg123::makeMpg123AudioDecoder;

namespace {

// 0.5 s at 44.1 kHz: 0.5 sin(440 Hz) on the left, 0.25 sin(880 Hz) on the right.
std::vector<std::uint8_t> stereoClip() {
  std::ifstream in(std::string(X3D_MPG123_FIXTURES) + "/stereo.mp3", std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

// Amplitude of `hz` in channel `c`, away from the ends.
double amplitude(const DecodedAudio &a, std::size_t c, double hz) {
  const std::size_t frames = a.samples.size() / static_cast<std::size_t>(a.channels);
  double re = 0.0, im = 0.0;
  constexpr std::size_t skip = 4410, count = 8820; // whole periods of both tones
  for (std::size_t f = skip; f < skip + count; ++f) {
    const double phase = 6.283185307179586 * hz * static_cast<double>(f) / a.sampleRate;
    re += a.samples[c * frames + f] * std::cos(phase);
    im += a.samples[c * frames + f] * std::sin(phase);
  }
  return 2.0 * std::hypot(re, im) / count;
}

} // namespace

TEST_CASE("mpg123: a stereo MP3 decodes to separate channel planes at its own rate") {
  const DecodedAudio a = makeMpg123AudioDecoder()(stereoClip());
  REQUIRE(a.ok);
  CHECK(a.channels == 2);
  CHECK(a.sampleRate == 44100.0f);
  CHECK(a.duration() == doctest::Approx(0.5)); // no encoder padding, so loops are seamless
  CHECK(amplitude(a, 0, 440.0) == doctest::Approx(0.5).epsilon(0.03));
  CHECK(amplitude(a, 1, 880.0) == doctest::Approx(0.25).epsilon(0.03));
  CHECK(amplitude(a, 0, 880.0) < 0.02);
}

TEST_CASE("mpg123: input that is not MPEG audio and oversized output are rejected") {
  const auto decode = makeMpg123AudioDecoder();
  CHECK_FALSE(decode({}).ok);
  CHECK_FALSE(decode(std::vector<std::uint8_t>(200000, 0x55)).ok);
  const auto clip = stereoClip();
  REQUIRE(clip.size() > 1000);
  CHECK_FALSE(makeMpg123AudioDecoder(1000)(clip).ok);
  CHECK(makeMpg123AudioDecoder(44100)(clip).ok);
  // A truncated or damaged file never reads past its bytes.
  for (std::size_t n = 0; n < clip.size(); n += 97) decode({clip.begin(), clip.begin() + static_cast<std::ptrdiff_t>(n)});
  for (std::size_t n = 0; n < clip.size(); n += 13) {
    auto damaged = clip;
    damaged[n] ^= 0xFF;
    decode(damaged);
  }
}

TEST_CASE("mpg123: decoders chain, the first that reads the file wins") {
  const auto chain = firstAudioDecoderOf({x3d::runtime::io::wav::makeWavDecoder(), makeMpg123AudioDecoder()});
  CHECK(chain(stereoClip()).ok);
  const std::vector<std::uint8_t> wav{'R', 'I', 'F', 'F', 40, 0, 0, 0, 'W', 'A', 'V', 'E',
                                      'f', 'm', 't', ' ', 16, 0, 0, 0, 1, 0, 1, 0,
                                      0x40, 0x1F, 0, 0, 0x80, 0x3E, 0, 0, 2, 0, 16, 0,
                                      'd', 'a', 't', 'a', 4, 0, 0, 0, 0, 0x40, 0, 0xC0};
  const DecodedAudio a = chain(wav);
  REQUIRE(a.ok);
  CHECK(a.sampleRate == 8000.0f);
  CHECK(a.samples == std::vector<float>{0.5f, -0.5f});
  CHECK_FALSE(chain({1, 2, 3}).ok);
}
