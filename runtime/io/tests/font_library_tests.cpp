// FontLibrary (X3D 4.1 Text component) through the stb_truetype backend: the
// extractor lists the libraries, StbttFontLibrary fetches and registers their
// fonts under the files' family names and the `family` alias, and Text that
// names them is laid out again once they load.
#include "FontMetrics.hpp"
#include "RuntimeSession.hpp"
#include "StbttFontLibrary.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::runtime::io::stbtt::StbttFontLibrary;

namespace {

std::string fontDir() { return std::string(FIXTURES_DIR); }

std::vector<std::uint8_t> readBytes(const std::string &path) {
  std::ifstream f(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// Serves fixture fonts by file name; `hold` answers Pending instead.
struct Fetcher {
  bool hold = false;
  std::vector<ResourceRequest> asked;
  ResourceResolver resolver() {
    return [this](const ResourceRequest &q) {
      asked.push_back(q);
      if (hold) return AssetResult::makePending();
      if (q.url == "notafont.ttf") return AssetResult::makeReady({1, 2, 3, 4});
      auto bytes = readBytes(fontDir() + "/" + q.url);
      return bytes.empty() ? AssetResult::makeFailed() : AssetResult::makeReady(std::move(bytes));
    };
  }
};

std::unique_ptr<RuntimeSession> session(const std::string &body, FontMetrics fm) {
  SessionOptions options;
  options.meshOptions.fontMetrics = std::move(fm);
  return RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + body +
                                "</Scene></X3D>"),
      std::move(options));
}

// Width of the laid-out Text in the scene (its textBounds output).
float textWidth(RuntimeSession &s) {
  for (RenderItemId id = 0; id < s.extractor().itemCount(); ++id) {
    const auto &item = s.extractor().item(id);
    if (item.geometry.node && item.geometry.node->nodeTypeName() == "Text")
      return x3d::runtime::geombounds::getField<x3d::core::SFVec2f>(*item.geometry.node,
                                                                    "textBounds", {})
          .x;
  }
  return -1.0f;
}

const char *kScene = R"(
<FontLibrary DEF='Lib' family='Body' url='"missing.ttf" "LiberationMono-Regular.ttf"'/>
<Shape><Text string='"WWWW"'><FontStyle family='"Body"'/></Text></Shape>)";

} // namespace

TEST_CASE("FontLibrary: extractor lists libraries with load TRUE") {
  auto s = session(R"(
<FontLibrary DEF='A' family='Body' url='"a.ttf" "b.ttf"'/>
<FontLibrary DEF='Off' load='false' url='"c.ttf"'/>
<Transform><FontLibrary DEF='B' url='"d.ttf"'/></Transform>)",
                   makeMonospaceStub());
  s->fullSnapshot();
  const auto libs = s->extractor().fontLibraries();
  REQUIRE(libs.size() == 2);
  CHECK(libs[0].node == s->scene().resolve("A").get());
  CHECK(libs[0].family == "Body");
  CHECK(libs[0].urls == std::vector<std::string>{"a.ttf", "b.ttf"});
  CHECK(libs[1].node == s->scene().resolve("B").get());
  CHECK(libs[1].family.empty());
}

TEST_CASE("FontLibrary: fonts load under the alias and the file's family name") {
  Fetcher fetch;
  StbttFontLibrary fonts({}, fetch.resolver());
  auto s = session(kScene, fonts.metrics());
  s->fullSnapshot();
  CHECK(fonts.update(s->extractor().fontLibraries()));
  REQUIRE(fetch.asked.size() == 2); // the first candidate fails, the second loads
  CHECK(fetch.asked[0].kind == AssetKind::Font);
  CHECK(fetch.asked[0].field == "url");
  CHECK(fetch.asked[1].candidate == 1);
  const auto families = fonts.families();
  CHECK(families == std::vector<std::string>{"Body", "Liberation Mono"});

  const FontMetrics fm = fonts.metrics();
  const auto viaAlias = fm(FontKey{"Body", "PLAIN", 'W'});
  const auto viaName = fm(FontKey{"Liberation Mono", "PLAIN", 'W'});
  REQUIRE(viaAlias.ready());
  REQUIRE(viaName.ready());
  CHECK(viaAlias.metrics.advanceEm == doctest::Approx(viaName.metrics.advanceEm));
  CHECK(viaAlias.metrics.advanceEm == doctest::Approx(0.6).epsilon(0.01)); // monospace
  // A style the file lacks is served by its PLAIN face.
  CHECK(fm(FontKey{"Body", "BOLD", 'W'}).ready());
  CHECK(fm(FontKey{"Unknown", "PLAIN", 'W'}).failed());

  // Unchanged descriptions load nothing again.
  CHECK_FALSE(fonts.update(s->extractor().fontLibraries()));
  CHECK(fetch.asked.size() == 2);
  CHECK(fonts.diagnostics().empty());
}

TEST_CASE("FontLibrary: Text waits for a loading font and is laid out when it arrives") {
  Fetcher fetch;
  fetch.hold = true;
  StbttFontLibrary fonts({}, fetch.resolver());
  auto s = session(kScene, fonts.metrics());
  s->fullSnapshot();
  // Text laid out before the library was known drew nothing (no SERIF face).
  CHECK(textWidth(*s) < 0.0f);
  CHECK(fonts.update(s->extractor().fontLibraries()));
  CHECK(fonts.metrics()(FontKey{"Body", "PLAIN", 'W'}).pending());
  s->extractor().invalidateText();
  s->tick(0.1);
  s->delta();
  CHECK(textWidth(*s) < 0.0f); // still waiting for the font

  // The font arrives: Text is laid out again in it on the next delta.
  fetch.hold = false;
  CHECK(fonts.update(s->extractor().fontLibraries()));
  s->extractor().invalidateText();
  s->tick(0.2);
  const auto d = s->delta();
  CHECK(d.added.size() == 1);
  const float monoWidth = textWidth(*s);
  CHECK(monoWidth > 0.0f);

  // Retargeting the library to another file changes the layout again.
  auto lib = s->scene().resolve("Lib");
  s->context().postEvent(lib.get(), "url",
                         std::any(x3d::core::MFString{"LiberationSans-Regular.ttf"}));
  s->tick(0.3);
  s->delta();
  CHECK(fonts.update(s->extractor().fontLibraries()));
  s->extractor().invalidateText();
  s->tick(0.4);
  s->delta();
  CHECK(textWidth(*s) != doctest::Approx(monoWidth));
}

TEST_CASE("FontLibrary: unreadable fonts are reported") {
  Fetcher fetch;
  StbttFontLibrary fonts({}, fetch.resolver());
  auto s = session(R"(
<FontLibrary DEF='Gone' url='"missing.ttf"'/>
<FontLibrary DEF='Bad' family='Bad' url='"notafont.ttf"'/>)",
                   fonts.metrics());
  s->fullSnapshot();
  fonts.update(s->extractor().fontLibraries());
  const auto diags = fonts.diagnostics();
  REQUIRE(diags.size() == 2);
  CHECK(diags[0].reason == ResourceDiagnostic::Reason::Unresolved);
  CHECK(diags[0].nodeDEF == "Gone");
  CHECK(diags[1].reason == ResourceDiagnostic::Reason::Malformed);
  CHECK(diags[1].url == "notafont.ttf");
  CHECK(fonts.metrics()(FontKey{"Bad", "PLAIN", 'A'}).failed());
}

TEST_CASE("FontLibrary: builtin faces serve families no library provides") {
  Fetcher fetch;
  StbttFontLibrary fonts({{"SANS", fontDir() + "/LiberationSans-Regular.ttf"}},
                         fetch.resolver(), 32);
  CHECK(fonts.atlas().ok);
  const auto before = fonts.atlasRevision();
  const FontMetrics fm = fonts.metrics();
  CHECK(fm(FontKey{"SANS", "PLAIN", 'A'}).ready());
  CHECK(fm(FontKey{"SANS", "PLAIN", 'A'}).metrics.hasAtlasUv);

  auto s = session(R"(<FontLibrary family='SANS' url='"LiberationMono-Regular.ttf"'/>)", fm);
  s->fullSnapshot();
  CHECK(fonts.update(s->extractor().fontLibraries()));
  CHECK(fonts.atlasRevision() != before);
  // The library's font wins the family over the builtin one.
  CHECK(fm(FontKey{"SANS", "PLAIN", 'i'}).metrics.advanceEm == doctest::Approx(0.6).epsilon(0.01));
}
