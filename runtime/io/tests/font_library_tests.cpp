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
  CHECK(fm(FontKey{"Liberation Mono", "PLAIN", 'i'}).ready());
}

// 4.1 draft §15.2.2.2: fonts introduced by a FontLibrary shall not replace
// those of "SANS", "SERIF" and "TYPEWRITER".
TEST_CASE("FontLibrary: a library does not replace SERIF, SANS or TYPEWRITER") {
  for (const std::string family : {"SERIF", "SANS", "TYPEWRITER"}) {
    CAPTURE(family);
    const FontKey key{family, "PLAIN", 'i'};
    const std::string scene =
        "<FontLibrary family='" + family + "' url='\"LiberationMono-Regular.ttf\"'/>";
    Fetcher fetch;
    fetch.hold = true;
    StbttFontLibrary fonts({{family, fontDir() + "/LiberationSans-Regular.ttf"}}, fetch.resolver());
    StbttFontLibrary bare({}, fetch.resolver()); // a host without that font
    const float before = fonts.metrics()(key).metrics.advanceEm;
    auto s = session(scene, fonts.metrics());
    s->fullSnapshot();
    const auto libraries = s->extractor().fontLibraries();
    fonts.update(libraries);
    bare.update(libraries);
    CHECK(bare.metrics()(key).failed()); // nothing to wait for

    fetch.hold = false;
    CHECK(fonts.update(libraries));
    CHECK(bare.update(libraries));
    CHECK(fonts.metrics()(key).metrics.advanceEm == before);
    CHECK(bare.metrics()(key).failed());
    CHECK(fonts.families() == std::vector<std::string>{"Liberation Mono"});
    // The font keeps the name its file gives it.
    CHECK(fonts.metrics()(FontKey{"Liberation Mono", "PLAIN", 'i'}).metrics.advanceEm ==
          doctest::Approx(0.6).epsilon(0.01));
  }
}

namespace {

// The files the Inlines of the tests below load, by url.
using Files = std::map<std::string, std::string>;

std::shared_ptr<Scene> load(const Files &files, const std::vector<std::string> &urls) {
  const auto found = urls.empty() ? files.end() : files.find(urls.front());
  if (found == files.end()) return nullptr;
  auto doc = x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene>" +
                                       found->second + "</Scene></X3D>");
  return std::make_shared<Scene>(std::move(doc.scene));
}

// `whole`: a file arrives with its own Inlines loaded, as the SDK's loaders give it.
std::unique_ptr<RuntimeSession> inlined(const std::string &body, const Files &files, FontMetrics fm,
                                        bool whole = false) {
  InlineResolver resolver;
  if (whole)
    resolver = [files](const auto &urls, const std::string &) {
      auto scene = load(files, urls);
      std::vector<InlineWarning> warnings;
      if (scene)
        expandInlines(*scene, [&](const auto &nested, const std::string &) { return load(files, nested); },
                      "", warnings);
      return scene;
    };
  else
    resolver = [files](const auto &urls, const std::string &) { return load(files, urls); };
  SessionOptions options;
  options.meshOptions.fontMetrics = std::move(fm);
  options.inlineResolver = std::move(resolver);
  return RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + body +
                                "</Scene></X3D>"),
      std::move(options));
}

std::string text(const std::string &def, const std::string &family) {
  return "<Shape><Text DEF='" + def + "' string='\"iiii\"'><FontStyle family='\"" + family +
         "\"'/></Text></Shape>";
}

// The drawn width of the Text named `def`, or -1 when it is not drawn.
float widthOf(RuntimeSession &s, const std::string &def) {
  for (RenderItemId id = 0; id < s.extractor().itemCount(); ++id) {
    const auto &item = s.extractor().item(id);
    if (item.geometry.node && item.geometry.node->getDEF() == def)
      return x3d::runtime::geombounds::getField<x3d::core::SFVec2f>(*item.geometry.node,
                                                                    "textBounds", {}).x;
  }
  return -1.0f;
}

void layOut(RuntimeSession &s, StbttFontLibrary &fonts) {
  s.fullSnapshot();
  for (double t : {0.1, 0.2, 0.3}) { // Inlines load in a tick, then their fonts
    s.tick(t);
    s.delta();
    if (fonts.update(s.extractor().fontLibraries())) s.extractor().invalidateText();
  }
  s.tick(0.4);
  s.delta();
}

constexpr float kMono = 4 * 0.6f; // "iiii" in the monospace font; narrower in SERIF's
const char *kMonoBody = "<FontLibrary family='Body' url='\"LiberationMono-Regular.ttf\"'/>";

} // namespace

TEST_CASE("FontLibrary: an Inline does not see the fonts of the scene it is in") {
  Fetcher fetch;
  StbttFontLibrary fonts({{"SERIF", fontDir() + "/LiberationSans-Regular.ttf"}}, fetch.resolver());
  auto s = inlined(kMonoBody + text("Outer", "Body") + "<Inline url='\"child.x3d\"'/>",
                   {{"child.x3d", text("Inner", "Body") + text("ByFileName", "Liberation Mono")}},
                   fonts.metrics());
  layOut(*s, fonts);
  CHECK(widthOf(*s, "Outer") == doctest::Approx(kMono).epsilon(0.01));
  CHECK(widthOf(*s, "Inner") > 0.0f);
  CHECK(widthOf(*s, "Inner") < 0.6f * kMono);
  CHECK(widthOf(*s, "ByFileName") == doctest::Approx(widthOf(*s, "Inner")));
}

TEST_CASE("FontLibrary: a scene uses the fonts of its Inlines, however deep") {
  Fetcher fetch;
  StbttFontLibrary fonts({{"SERIF", fontDir() + "/LiberationSans-Regular.ttf"}}, fetch.resolver());
  auto s = inlined(text("Outer", "Body") + "<Inline url='\"middle.x3d\"'/><Inline url='\"sibling.x3d\"'/>",
                   {{"middle.x3d", text("Middle", "Body") + "<Inline url='\"leaf.x3d\"'/>"},
                    {"leaf.x3d", kMonoBody + text("Leaf", "Body")},
                    {"sibling.x3d", text("Sibling", "Body")}},
                   fonts.metrics());
  layOut(*s, fonts);
  const auto libraries = s->extractor().fontLibraries();
  REQUIRE(libraries.size() == 1);
  CHECK(libraries[0].scopes.size() == 3);
  CHECK(libraries[0].scopes.back() == 0);
  for (const char *def : {"Outer", "Middle", "Leaf"}) {
    CAPTURE(def);
    CHECK(widthOf(*s, def) == doctest::Approx(kMono).epsilon(0.01));
  }
  CHECK(widthOf(*s, "Sibling") < 0.6f * kMono);
}

TEST_CASE("FontLibrary: two files can give one family name to different fonts") {
  Fetcher fetch;
  StbttFontLibrary fonts({}, fetch.resolver(), 32); // through the atlas too
  auto s = inlined(kMonoBody + text("Outer", "Body") + "<Inline url='\"child.x3d\"'/>",
                   {{"child.x3d", "<FontLibrary family='Body' url='\"LiberationSans-Regular.ttf\"'/>" +
                                      text("Inner", "Body")}},
                   fonts.metrics());
  layOut(*s, fonts);
  CHECK(widthOf(*s, "Outer") == doctest::Approx(kMono).epsilon(0.01));
  CHECK(widthOf(*s, "Inner") > 0.0f);
  CHECK(widthOf(*s, "Inner") < 0.6f * kMono);
}

TEST_CASE("FontLibrary: the Text of an InlineGeometry is in the file it came from") {
  Fetcher fetch;
  StbttFontLibrary fonts({{"SERIF", fontDir() + "/LiberationSans-Regular.ttf"}}, fetch.resolver());
  auto s = inlined(std::string(kMonoBody) + "<Shape><InlineGeometry url='\"text.x3d\"'/></Shape>",
                   {{"text.x3d", text("Loaded", "Body")}}, fonts.metrics());
  layOut(*s, fonts);
  CHECK(widthOf(*s, "Loaded") > 0.0f);
  CHECK(widthOf(*s, "Loaded") < 0.6f * kMono);
}

TEST_CASE("FontLibrary: the Text of an InlineGeometry uses the fonts of its own file") {
  Fetcher fetch;
  StbttFontLibrary fonts({{"SERIF", fontDir() + "/LiberationSans-Regular.ttf"}}, fetch.resolver());
  // The font is beside the Text, in an Inline beside it, or in a file further in.
  const std::pair<const std::string, std::string> sibling{"sibling.x3d", text("Sibling", "Body")};
  const Files direct{{"text.x3d", kMonoBody + text("Loaded", "Body")}, sibling};
  const Files beside{{"text.x3d", text("Loaded", "Body") + "<Inline url='\"fonts.x3d\"'/>"},
                     {"fonts.x3d", kMonoBody}, sibling};
  const Files nested{{"text.x3d", "<Shape><InlineGeometry url='\"inner.x3d\"'/></Shape>"},
                     {"inner.x3d", kMonoBody + text("Loaded", "Body")}, sibling};
  struct Case {
    Files files;
    std::size_t scopes;
  };
  for (const Case &c : {Case{direct, 2}, Case{beside, 3}, Case{nested, 3}}) {
    CAPTURE(c.scopes);
    auto s = inlined("<Shape DEF='S'><InlineGeometry url='\"text.x3d\"'/></Shape>" + text("Outer", "Body") +
                         "<Inline url='\"sibling.x3d\"'/>",
                     c.files, fonts.metrics(), true);
    layOut(*s, fonts);
    const auto libraries = s->extractor().fontLibraries();
    REQUIRE(libraries.size() == 1);
    CHECK(libraries[0].scopes.size() == c.scopes);
    CHECK(widthOf(*s, "Loaded") == doctest::Approx(kMono).epsilon(0.01));
    CHECK(widthOf(*s, "Outer") == doctest::Approx(kMono).epsilon(0.01));
    CHECK(widthOf(*s, "Sibling") < 0.6f * kMono);

    // The font goes with the geometry.
    REQUIRE(s->removeNode(nullptr, "", 0));
    s->tick(0.5);
    s->fullSnapshot();
    CHECK(s->extractor().fontLibraries().empty());
  }
}

TEST_CASE("FontLibrary: a PROTO instance is in the file that places it") {
  Fetcher fetch;
  StbttFontLibrary fonts({{"SERIF", fontDir() + "/LiberationSans-Regular.ttf"}}, fetch.resolver());
  auto s = inlined("<ProtoDeclare name='P'><ProtoBody><Group>" + text("InProto", "Body") +
                       "</Group></ProtoBody></ProtoDeclare>" + kMonoBody +
                       "<ProtoInstance name='P'/>",
                   {}, fonts.metrics());
  layOut(*s, fonts);
  const auto found = s->extractor().fontLibraries();
  REQUIRE(found.size() == 1);
  CHECK(found[0].scopes == std::vector<FontScope>{0});
  CHECK(textWidth(*s) == doctest::Approx(kMono).epsilon(0.01));
}
