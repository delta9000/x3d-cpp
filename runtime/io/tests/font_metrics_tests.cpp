// Glyph metrics and failure handling with stb_truetype; see ADR-0025.
#include "FontMetrics.hpp"
#include "StbttFontMetrics.hpp"
#include "doctest/doctest.h"

#include <map>
#include <string>
#include <thread>
#include <vector>

using namespace x3d::runtime::extract;

namespace {

std::string fontDir() { return std::string(FIXTURES_DIR); }

std::map<std::string, std::string> liberationFaces() {
  return {
      {"SERIF", fontDir() + "/LiberationSerif-Regular.ttf"},
      {"SANS", fontDir() + "/LiberationSans-Regular.ttf"},
      {"TYPEWRITER", fontDir() + "/LiberationMono-Regular.ttf"},
  };
}

// Codepoints present in Liberation's cmap, and one guaranteed absent.
constexpr std::uint32_t kPresent[] = {'A', 'i', 'M', ' ', '0'};
constexpr std::uint32_t kAbsentEmoji = 0x1F600;  // 😀 — not in Liberation.

}  // namespace

TEST_CASE("font metrics: stb_truetype glyph metrics and failures") {
  FontMetrics fm = x3d::runtime::io::stbtt::makeStbttFontMetrics(liberationFaces());
  CHECK((static_cast<bool>(fm)));

  for (std::uint32_t cp : kPresent) {
    CAPTURE(cp);
    const GlyphResult g = fm(FontKey{"SANS", "PLAIN", cp});
    CHECK((g.ready()));
    CHECK((g.metrics.advanceEm > 0.0f));
    CHECK((g.metrics.advanceEm < 2.0f));
    CHECK((g.metrics.hasAtlasUv == false));
  }

  CHECK((fm(FontKey{"SANS", "PLAIN", kAbsentEmoji}).failed()));   //.notdef → Failed
  CHECK((fm(FontKey{"UNMAPPED", "PLAIN", 'A'}).failed()));        // family not in map
  CHECK((fm(FontKey{"SANS", "BOLD", 'A'}).failed()));            // style out of scope
}

TEST_CASE("font metrics: threads share one FontMetrics from its first use") {
  // Two sessions given the same options may ask from different threads
  // (native-host-contract.md, "Sharing callbacks between sessions").
  const auto faces = liberationFaces();
  FontMetrics alone = x3d::runtime::io::stbtt::makeStbttFontMetrics(faces);
  std::vector<GlyphResult> expected;
  for (const auto& [family, path] : faces) expected.push_back(alone(FontKey{family, "PLAIN", 'A'}));

  for (int round = 0; round < 20; ++round) {
    FontMetrics shared = x3d::runtime::io::stbtt::makeStbttFontMetrics(faces);
    std::vector<std::vector<GlyphResult>> got(4);
    std::vector<std::thread> threads;
    for (auto& mine : got)
      threads.emplace_back([&, copy = shared] {
        for (const auto& [family, path] : faces) mine.push_back(copy(FontKey{family, "PLAIN", 'A'}));
      });
    for (auto& thread : threads) thread.join();
    for (const auto& mine : got)
      for (std::size_t i = 0; i < expected.size(); ++i) {
        CHECK(mine[i].ready());
        CHECK(mine[i].metrics.advanceEm == expected[i].metrics.advanceEm);
      }
  }
}
