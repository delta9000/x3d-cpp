// MovieDecoder behavior across codecs and composition; see ADR-0041.
#include "MovieDecoder.hpp"
#include "MultiFormatMovieDecoder.hpp"
#include "PlMpegMovie.hpp"
#include "PlMpegMovieDecoder.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace x3d::runtime::extract;
using x3d::runtime::io::plmpeg::Movie;

namespace {

std::vector<std::uint8_t> readFixture(const char *dir, const char *name) {
  std::string path = std::string(dir) + "/" + name;
  std::ifstream f(path, std::ios::binary);
  return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)),
                                   std::istreambuf_iterator<char>());
}

std::vector<float> samples(const x3d::runtime::PcmTrack &track, std::size_t first, std::size_t count) {
  std::vector<float> out(count * static_cast<std::size_t>(track.channels));
  track.read(first, count, out.data());
  return out;
}

AssetResolver readyResolver(std::vector<std::uint8_t> bytes) {
  return [bytes = std::move(bytes)](const std::string &, AssetKind) {
    return AssetResult::makeReady(bytes);
  };
}

// A backend is a factory: (resolver) -> MovieDecoder. The contract is identical
// across backends; only the reference bytes + their decoded dimensions differ.
using Backend = std::function<MovieDecoder(AssetResolver)>;

void runContract(const Backend &make, const std::vector<std::uint8_t> &validBytes,
                 unsigned w, unsigned h) {
  REQUIRE(!validBytes.empty());

  // Ready: a tight, opaque, correctly-sized frame.
  auto dec = make(readyResolver(validBytes));
  FrameResult r = dec("clip", 0.0);
  REQUIRE(r.ready());
  CHECK(r.frame.width == w);
  CHECK(r.frame.height == h);
  CHECK(r.frame.rgba.size() == static_cast<std::size_t>(w) * h * 4);
  // Solid-red clip: centre pixel's red dominates (loose — lossy YUV), opaque alpha.
  const std::size_t c = (static_cast<std::size_t>(h / 2) * w + w / 2) * 4;
  CHECK(r.frame.rgba[c + 0] > r.frame.rgba[c + 1]);
  CHECK(r.frame.rgba[c + 0] > r.frame.rgba[c + 2]);
  CHECK(r.frame.rgba[c + 3] == 255);

  // EOF holds the last frame (does not blank).
  FrameResult eof = dec("clip", 999.0);
  REQUIRE(eof.ready());
  CHECK(eof.frame.width == w);

  // Backward seek (incl. straight after EOF) rewinds and still yields a frame.
  CHECK(dec("clip", 0.5).ready());
  FrameResult back = dec("clip", 0.0);
  REQUIRE(back.ready());
  CHECK(back.frame.width == w);

  // Pending resolver -> Pending (retry next frame).
  CHECK(make([](const std::string &, AssetKind) {
            return AssetResult::makePending();
          })("later", 0.0)
            .pending());

  // Failed / missing -> Failed.
  CHECK(make([](const std::string &, AssetKind) {
            return AssetResult::makeFailed();
          })("missing", 0.0)
            .failed());

  // Garbage bytes -> Failed, and cached (no crash on retry).
  auto garbage = make(readyResolver({1, 2, 3, 4, 5, 6, 7, 8, 9, 10}));
  CHECK(garbage("junk", 0.0).failed());
  CHECK(garbage("junk", 0.1).failed());

  // Null resolver never crashes, always Failed.
  CHECK(make(AssetResolver{})("x", 0.0).failed());
}

// A MovieDecoder written FROM SCRATCH against only the public header + std — no
// codec, no external dependency. "Valid" input begins with the ASCII magic
// "FAKEMOV1"; anything else (garbage / wrong format) -> Failed. It honors the
// resolver tri-state and produces a solid-red w×h opaque frame. If this passes the
// same runContract as the real codecs, the seam carries zero codec coupling.
MovieDecoder makeFakeMovieDecoder(AssetResolver resolver, unsigned w, unsigned h) {
  struct State { bool decided = false; bool ok = false; };
  auto states = std::make_shared<std::map<std::string, State>>();
  static const std::uint8_t kMagic[8] = {'F', 'A', 'K', 'E', 'M', 'O', 'V', '1'};
  return [resolver = std::move(resolver), states, w, h](const std::string &url,
                                                       double) -> FrameResult {
    State &s = (*states)[url];
    if (!s.decided) {
      if (!resolver) { s.decided = true; s.ok = false; return FrameResult::makeFailed(); }
      AssetResolver r = resolver;
      AssetResult a = r(url, AssetKind::Movie);
      if (a.pending()) return FrameResult::makePending(); // not decided: retry.
      s.ok = a.ready() && a.bytes.size() >= 8 &&
             std::equal(kMagic, kMagic + 8, a.bytes.begin());
      s.decided = true;
    }
    if (!s.ok) return FrameResult::makeFailed();
    VideoFrame f;
    f.width = w;
    f.height = h;
    f.rgba.assign(static_cast<std::size_t>(w) * h * 4, 0);
    for (std::size_t i = 0; i < static_cast<std::size_t>(w) * h; ++i) {
      f.rgba[i * 4 + 0] = 200; // red dominant
      f.rgba[i * 4 + 3] = 255; // opaque
    }
    return FrameResult::makeReady(std::move(f));
  };
}

std::vector<std::uint8_t> fakeBytes() {
  std::vector<std::uint8_t> b = {'F', 'A', 'K', 'E', 'M', 'O', 'V', '1'};
  b.resize(64, 0); // magic + padding
  return b;
}

} // namespace

TEST_CASE("MovieDecoder contract: pl_mpeg / MPEG-1 (Backend A)") {
  runContract(
      [](AssetResolver r) {
        return x3d::runtime::io::plmpeg::makePlMpegMovieDecoder(std::move(r));
      },
      readFixture(PLMPEG_FIXTURES_DIR, "redsquare.m1v"), 32, 32);
}

TEST_CASE("pl_mpeg reports the complete picture duration in MPEG-1 Video and Systems") {
  namespace backend = x3d::runtime::io::plmpeg;
  const std::pair<const char *, double> fixtures[] = {{"redsquare.m1v", 1.0}, {"red_tone.mpg", 0.4}};
  for (const auto &fixture : fixtures) {
    const char *name = fixture.first; // not a structured binding: clang 14 cannot capture them
    const double seconds = fixture.second;
    CAPTURE(name);
    const auto decoder = backend::makePlMpegMovieDecoder(
        readyResolver(readFixture(PLMPEG_FIXTURES_DIR, name)));
    const auto first = decoder(name, 0.0);
    REQUIRE(first.ready());
    CHECK(first.durationSeconds == doctest::Approx(seconds));
    const auto last = decoder(name, std::numeric_limits<double>::infinity());
    REQUIRE(last.ready());
    CHECK(last.durationSeconds == first.durationSeconds);
    REQUIRE(decoder(name, 0.0).ready());
  }
}

TEST_CASE("Movie reads its MP2 track as long as its pictures") {
  // redsquare.m1v is video only. Regenerate red_tone.mpg with:
  //   ffmpeg -f lavfi -i color=c=red:s=32x32:r=25 -f lavfi -i sine=frequency=1000:sample_rate=32000
  //   -t 0.4 -c:v mpeg1video -b:v 100k -c:a mp2 -b:a 64k -f mpeg red_tone.mpg
  const auto movie = Movie::open(readFixture(PLMPEG_FIXTURES_DIR, "red_tone.mpg"));
  REQUIRE(movie);
  const auto sound = movie->sound();
  REQUIRE(sound);
  CHECK(sound.channels == 1);
  CHECK(sound.sampleRate == 32000.0f);
  CHECK(sound.frames == 12800);
  const auto pcm = samples(sound, 0, sound.frames);
  // The lavfi sine has amplitude 1/8. Skip the encoder's delay.
  float loudest = 0.0f;
  int rises = 0;
  for (std::size_t i = 3200; i < 9600; ++i) {
    loudest = std::max(loudest, pcm[i]);
    rises += pcm[i - 1] < 0.0f && pcm[i] >= 0.0f;
  }
  CHECK(loudest == doctest::Approx(0.125).epsilon(0.05));
  CHECK(std::abs(rises - 200) <= 1); // 1 kHz for 0.2 s

  const auto silent = Movie::open(readFixture(PLMPEG_FIXTURES_DIR, "redsquare.m1v"));
  REQUIRE(silent);
  CHECK_FALSE(silent->sound());
}

// Regenerate gop_stereo.mpg, which has B pictures and five intra pictures, with:
//   ffmpeg -f lavfi -i testsrc=s=48x32:r=25 -f lavfi -i "aevalsrc=
//   '0.5*sin(2*PI*(300+200*t)*t)|0.25*sin(2*PI*900*t)':s=32000" -t 2 -c:v mpeg1video -b:v 80k
//   -g 12 -bf 2 -c:a mp2 -b:a 64k -f mpeg gop_stereo.mpg
TEST_CASE("Movie shows the same picture however it is reached") {
  const auto bytes = readFixture(PLMPEG_FIXTURES_DIR, "gop_stereo.mpg");
  const auto movie = Movie::open(bytes);
  REQUIRE(movie);
  CHECK(movie->width() == 48);
  CHECK(movie->height() == 32);
  CHECK(movie->frameRate() == 25.0);
  CHECK(movie->duration() == doctest::Approx(2.0));
  std::vector<std::vector<std::uint8_t>> pictures;
  for (int i = 0; i < 50; ++i) {
    const auto *frame = movie->frame((i + 0.5) / 25.0);
    REQUIRE(frame);
    CHECK(movie->frameTime() == doctest::Approx(i / 25.0));
    pictures.push_back(frame->rgba);
  }
  CHECK(pictures.front() != pictures.back());
  CHECK(movie->frame(1e300)->rgba == pictures.back());
  CHECK(movie->frame(-1.0)->rgba == pictures.front());

  const auto other = Movie::open(bytes);
  for (int step = 1, i = 0; step < 200; ++step) {
    i = (i + 7 * step) % 50;
    CAPTURE(i);
    REQUIRE(other->frame(i / 25.0)->rgba == pictures[static_cast<std::size_t>(i)]);
  }
  for (int i = 49; i >= 0; --i) REQUIRE(other->frame(i / 25.0)->rgba == pictures[static_cast<std::size_t>(i)]);
}

TEST_CASE("Movie ends with the reference picture its last B pictures precede") {
  // 16x16, stored in the order black I, gray I, B: the gray one shows last.
  const std::vector<std::uint8_t> sequence{0, 0, 1, 0xB3, 1, 0, 0x10, 0x13, 0xFF, 0xFF, 0xE0, 0};
  const std::vector<std::uint8_t> black{0, 0, 1, 0, 0, 0x0F, 0xFF, 0xF8};
  const std::vector<std::uint8_t> gray{0, 0, 1, 0, 0,    0x0F, 0xFF, 0xF8, 0,
                                       0, 1, 1, 0x0B, 0x94, 0xA5, 0x22, 0x20};
  const std::vector<std::uint8_t> between{0, 0, 1, 0, 0, 0x1F, 0xFF, 0xF8, 0x88};
  const auto stream = [&](std::initializer_list<std::vector<std::uint8_t>> pictures) {
    auto out = sequence;
    for (const auto &p : pictures) out.insert(out.end(), p.begin(), p.end());
    out.insert(out.end(), {0, 0, 1, 0xB7});
    out.resize(out.size() + 140, 0xFF); // the decoder's minimum header size
    return out;
  };
  const auto alone = Movie::open(stream({gray}));
  REQUIRE(alone);
  const auto expected = alone->frame(0.0)->rgba;
  const auto movie = Movie::open(stream({black, gray, between}));
  REQUIRE(movie);
  CHECK(movie->frame(0.0)->rgba != expected);
  const auto *last = movie->frame(std::numeric_limits<double>::infinity());
  REQUIRE(last);
  CHECK(last->rgba == expected);
  CHECK(movie->frameTime() == doctest::Approx(2.0 / movie->frameRate()));
}

TEST_CASE("Movie sound is the same however it is reached, and outlives the movie") {
  auto movie = Movie::open(readFixture(PLMPEG_FIXTURES_DIR, "gop_stereo.mpg"));
  REQUIRE(movie);
  const auto sound = movie->sound(), other = movie->sound();
  movie.reset();
  REQUIRE(sound);
  CHECK(sound.channels == 2);
  CHECK(sound.frames == 64000);
  const auto whole = samples(sound, 0, sound.frames);
  double left = 0.0, right = 0.0;
  for (std::size_t i = 6400; i < 57600; ++i) {
    left += whole[2 * i] * whole[2 * i];
    right += whole[2 * i + 1] * whole[2 * i + 1];
  }
  CHECK(std::sqrt(left / 51200) == doctest::Approx(0.5 / std::sqrt(2.0)).epsilon(0.05));
  CHECK(std::sqrt(right / 51200) == doctest::Approx(0.25 / std::sqrt(2.0)).epsilon(0.05));
  for (std::size_t first = 63000, step = 0; step < 60; ++step, first = (first + 23456) % 63000) {
    CAPTURE(first);
    const auto part = samples(other, first, 1000);
    for (std::size_t i = 0; i < part.size(); ++i)
      REQUIRE(part[i] == doctest::Approx(whole[2 * first + i]).epsilon(1e-6));
  }
}

TEST_CASE("MovieDecoder contract: a FROM-SCRATCH std-only backend") {
  // The seam is implementable by any downstream with only the header + std.
  runContract([](AssetResolver r) { return makeFakeMovieDecoder(std::move(r), 8, 8); },
              fakeBytes(), 8, 8);
}

TEST_CASE("MovieDecoder: the multi-format composer is itself a conforming backend") {
  // The composer (sniff -> dispatch) must satisfy the same contract end-to-end.
  auto m1v = readFixture(PLMPEG_FIXTURES_DIR, "redsquare.m1v");
  Backend composed = [](AssetResolver r) {
    std::map<MovieFormat, MovieDecoder> backends;
    backends[MovieFormat::Mpeg1] =
        x3d::runtime::io::plmpeg::makePlMpegMovieDecoder(r);
    return makeMultiFormatMovieDecoder(std::move(r), std::move(backends));
  };
  runContract(composed, m1v, 32, 32);
}

TEST_CASE("MovieDecoder: composer routes each container to its backend by magic") {
  auto m1v = readFixture(PLMPEG_FIXTURES_DIR, "redsquare.m1v");
  std::map<std::string, std::vector<std::uint8_t>> files;
  files["a.m1v"] = m1v;
  // One resolver serves every url/format (keyed by url).
  AssetResolver multi = [files](const std::string &u, AssetKind) {
    auto it = files.find(u);
    return it != files.end() ? AssetResult::makeReady(it->second)
                             : AssetResult::makeFailed();
  };
  std::map<MovieFormat, MovieDecoder> backends;
  backends[MovieFormat::Mpeg1] =
      x3d::runtime::io::plmpeg::makePlMpegMovieDecoder(multi);
  auto dec = makeMultiFormatMovieDecoder(multi, std::move(backends));

  FrameResult a = dec("a.m1v", 0.0); // MPEG magic -> pl_mpeg
  REQUIRE(a.ready());
  CHECK(a.frame.width == 32);
  CHECK(dec("nope", 0.0).failed()); // unreadable -> Failed (not a routing crash)
}

TEST_CASE("MovieDecoder: truncated input fails without crashing") {
  auto m1v = readFixture(PLMPEG_FIXTURES_DIR, "redsquare.m1v");
  for (std::size_t k : {std::size_t{1}, std::size_t{4}, std::size_t{16},
                        std::size_t{64}, m1v.size() / 2}) {
    std::vector<std::uint8_t> trunc(m1v.begin(),
                                    m1v.begin() + std::min(k, m1v.size()));
    FrameResult r =
        x3d::runtime::io::plmpeg::makePlMpegMovieDecoder(readyResolver(trunc))("x",
                                                                               0.0);
    CHECK((r.failed() || r.ready())); // defined result, never a crash/UB.
  }
}

TEST_CASE("pl_mpeg stays inside its buffers on corrupt streams") {
  using Bytes = std::vector<std::uint8_t>;
  const auto join = [](std::initializer_list<Bytes> parts) {
    Bytes out;
    for (const Bytes &p : parts) out.insert(out.end(), p.begin(), p.end());
    return out;
  };
  const auto decode = [](Bytes bytes) {
    const auto dec = x3d::runtime::io::plmpeg::makePlMpegMovieDecoder(readyResolver(std::move(bytes)));
    return dec("clip", 1.0);
  };
  // A 16x16 stream of one macroblock per picture. The end code and filler
  // satisfy the decoder's minimum header size.
  const Bytes sequence{0, 0, 1, 0xB3, 1, 0, 0x10, 0x13, 0xFF, 0xFF, 0xE0, 0};
  const Bytes intra{0, 0, 1, 0, 0, 0x0F, 0xFF, 0xF8, 0, 0, 1, 1, 0x0B, 0x94, 0xA5, 0x22, 0x20};
  Bytes end{0, 0, 1, 0xB7};
  end.resize(144, 0xFF);
  REQUIRE(decode(join({sequence, intra, intra, intra, end})).ready());

  // A predicted macroblock whose half-pel vector reaches past the last row.
  const Bytes halfPel{0, 0, 1, 0, 0, 0x17, 0xFF, 0xF8, 0x80, 0, 0, 1, 1, 0x0A, 0x48, 0x80};
  CHECK(decode(join({sequence, intra, halfPel, halfPel, halfPel, halfPel, end})).ready());

  // An invalid address increment leaves the slice before macroblock 0.
  const Bytes before{0, 0, 1, 0, 0, 0x0F, 0xFF, 0xF8, 0, 0, 1, 1, 8, 3, 0x29, 0x4A, 0x44, 0x40};
  CHECK(decode(join({sequence, before, end})).ready());

  // A picture without slices shows a zeroed frame, not old heap contents.
  const auto blank = decode(join({sequence, {0, 0, 1, 0, 0, 0x0F, 0xFF, 0xF8}, end}));
  REQUIRE(blank.ready());
  for (std::size_t i = 0; i < blank.frame.rgba.size(); i += 4) {
    REQUIRE(blank.frame.rgba[i] == 0);
    REQUIRE(blank.frame.rgba[i + 2] == 0);
  }

  // MP2: the "free format" bit rate index 0, which has no table entry.
  auto freeFormat = readFixture(PLMPEG_FIXTURES_DIR, "red_tone.mpg");
  for (std::size_t i = 0; i + 2 < freeFormat.size(); ++i)
    if (freeFormat[i] == 0xFF && freeFormat[i + 1] == 0xFD) freeFormat[i + 2] &= 0x0F;
  const auto quiet = Movie::open(freeFormat);
  REQUIRE(quiet);
  CHECK_FALSE(quiet->sound());

  // Sound without a picture is not a movie.
  Bytes silent{0, 0, 1, 0xBA, 0x21, 0, 1, 0, 1, 0x80, 0, 1, // pack header
               0, 0, 1, 0xBB, 0, 8, 0x80, 0, 1, 4, 0, 0xFF, 0xC0, 0xE0, 0x20};
  for (int packet = 0; packet < 2; ++packet) {
    silent.insert(silent.end(), {0, 0, 1, 0xC0, 0, 41, 0x0F});
    silent.insert(silent.end(), 40, 0);
  }
  CHECK_FALSE(Movie::open(silent));
}

TEST_CASE("MovieDecoder advances past rejected frames and stops at pending URLs") {
  const std::vector<std::string> urls{"", "transport.mpg", "empty.mpg", "short.mpg",
                                      "oversized.mpg", "missing-6.mpg", "missing-7.mpg",
                                      "missing-8.mpg", "waiting.mpg", "playable.mpg"};
  std::vector<std::string> tried;
  bool pending = true;
  const MovieDecoder decoder = [&](const std::string &url, double time) {
    CHECK(time == 0.125);
    tried.push_back(url);
    if (url == "transport.mpg") throw std::runtime_error("transport failed");
    if (url == "empty.mpg") return FrameResult::makeReady({0, 0, {}});
    if (url == "short.mpg") return FrameResult::makeReady({2, 1, {255, 0, 0, 255}});
    if (url == "oversized.mpg")
      return FrameResult::makeReady({3, 1, std::vector<std::uint8_t>(12, 255)});
    if (url == "waiting.mpg" && pending) return FrameResult::makePending();
    if (url == "playable.mpg") return FrameResult::makeReady({1, 1, {255, 0, 0, 255}});
    return FrameResult::makeFailed();
  };
  std::size_t chosen = 0;
  CHECK(decodeMovieCandidates(decoder, urls, 0.125, &chosen, 2).pending());
  CHECK(chosen == 8);
  CHECK(tried == std::vector<std::string>(urls.begin() + 1, urls.end() - 1));
  pending = false;
  tried.clear();
  const auto ready = decodeMovieCandidates(decoder, urls, 0.125, &chosen, 2);
  REQUIRE(ready.ready());
  CHECK(ready.frame.rgba == std::vector<std::uint8_t>{255, 0, 0, 255});
  CHECK(chosen == 9);
  CHECK(tried == std::vector<std::string>(urls.begin() + 1, urls.end()));

  CHECK(decodeMovieCandidates(makeNullMovieDecoder(), urls, 0.125, &chosen).failed());
  CHECK(chosen == urls.size());
}

TEST_CASE("MovieDecoder: the default null decoder always fails safe") {
  MovieDecoder d = makeNullMovieDecoder();
  CHECK(d("anything", 0.0).failed());
}
