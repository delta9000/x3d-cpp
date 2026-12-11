// MovieDecoder behavior across codecs and composition; see ADR-0041.
#include "MovieDecoder.hpp"
#include "MultiFormatMovieDecoder.hpp"
#include "PlMpegMovieDecoder.hpp"
#include "doctest/doctest.h"


#include <algorithm>
#include <cstdint>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

using namespace x3d::runtime::extract;

namespace {

std::vector<std::uint8_t> readFixture(const char *dir, const char *name) {
  std::string path = std::string(dir) + "/" + name;
  std::ifstream f(path, std::ios::binary);
  return std::vector<std::uint8_t>((std::istreambuf_iterator<char>(f)),
                                   std::istreambuf_iterator<char>());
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
  for (const auto &[name, seconds] : fixtures) {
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

TEST_CASE("pl_mpeg decodes a movie MP2 track to mono PCM") {
  // Existing redsquare.m1v is video-only; red_tone.mpg is a generated 32x32 red/MPEG-1 + 1 kHz MP2 fixture.
  // Regenerate (one command):
  //   ffmpeg -f lavfi -i color=c=red:s=32x32:r=25 -f lavfi -i sine=frequency=1000:sample_rate=32000
  //   -t 0.4 -c:v mpeg1video -b:v 100k -c:a mp2 -b:a 64k -f mpeg red_tone.mpg
  const auto decode = x3d::runtime::io::plmpeg::makePlMpegMovieAudioDecoder();
  const auto audio = decode(readFixture(PLMPEG_FIXTURES_DIR, "red_tone.mpg"));
  REQUIRE(audio.ok);
  CHECK(audio.sampleRate == 32000.0f);
  CHECK(audio.duration() > 0.35);
  CHECK(audio.duration() < 0.5);
  CHECK_FALSE(audio.samples.empty());
  CHECK_FALSE(decode(readFixture(PLMPEG_FIXTURES_DIR, "redsquare.m1v")).ok);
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
