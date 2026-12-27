// §9.3.2 autoRefresh / autoRefreshTimeLimit on the url nodes other than Script
// (UrlRefreshSystem): the refresh clock, then each loader acting on a refresh
// through a RuntimeSession — url textures, MovieTexture, Inline, ShaderPart and
// FontLibrary. The sound sources are covered in sound_immersive_test.
#include "RuntimeSession.hpp"
#include "UrlRefreshSystem.hpp"
#include "Texture3D.hpp"
#include "AssetDocumentResolvers.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/Inline.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

namespace {

std::unique_ptr<RuntimeSession> session(const std::string &body, SessionOptions opts = {}) {
  return RuntimeSession::create(
      x3d::codec::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + body +
                                    "</Scene></X3D>",
                                x3d::codec::Encoding::XML),
      std::move(opts));
}

TexturePixels grey(std::uint8_t v) {
  TexturePixels p;
  p.width = p.height = 1;
  p.rgba = {v, v, v, 255};
  return p;
}

const TextureRef &texture(RuntimeSession &s) {
  REQUIRE(s.extractor().itemCount() == 1);
  const auto &textures = s.extractor().item(0).material.textures;
  REQUIRE_FALSE(textures.empty());
  return textures.front();
}

std::uint8_t shade(RuntimeSession &s) {
  const auto &px = texture(s).resolvedPixels;
  REQUIRE(px.ready());
  return px.pixels->rgba.at(0);
}

bool updatedMaterial(const RenderDelta &d) {
  return std::find(d.updatedMaterial.begin(), d.updatedMaterial.end(), 0u) !=
         d.updatedMaterial.end();
}

} // namespace

TEST_CASE("UrlRefreshTimer: interval, time limit and closing the window") {
  UrlRefreshTimer t;
  CHECK_FALSE(t.due(5.0, 1.0, 0.0)); // nothing loaded: no window
  t.loaded(10.0, 1.0);
  CHECK_FALSE(t.due(10.5, 1.0, 2.5));
  CHECK(t.due(11.0, 1.0, 2.5));
  CHECK_FALSE(t.due(11.5, 1.0, 2.5));
  t.loaded(11.1, 1.0); // the refreshed content arrived: the window stays put
  CHECK(t.due(12.1, 1.0, 2.5));
  CHECK_FALSE(t.due(13.1, 1.0, 2.5)); // 3.1 s since the window opened
  CHECK_FALSE(t.due(20.0, 1.0, 2.5)); // and it stays closed
  t.close();                          // a url change
  t.loaded(30.0, 1.0);
  CHECK(t.due(31.0, 1.0, 2.5));
  CHECK_FALSE(t.due(40.0, 0.0, 0.0)); // autoRefresh 0 disarms
  CHECK_FALSE(t.due(40.5, 1.0, 0.0)); // re-armed by a new interval
  CHECK(t.due(41.5, 1.0, 0.0));       // limit 0: no limit
}

TEST_CASE("ImageTexture autoRefresh resolves the url again until the time limit") {
  auto calls = std::make_shared<int>(0);
  SessionOptions opts;
  opts.textureResolver = [calls](const std::string &url) {
    if (url != "cam.png") return TexturePixelResult::makeFailed();
    return TexturePixelResult::makeReady(grey(static_cast<std::uint8_t>(++*calls)));
  };
  auto s = session("<Shape><Appearance><ImageTexture DEF='T' url='\"cam.png\"' autoRefresh='1'"
                   " autoRefreshTimeLimit='2.5'/></Appearance><Box/></Shape>",
                   std::move(opts));
  s->tick(0.0); // opens the window
  s->fullSnapshot();
  CHECK(*calls == 1);
  CHECK(shade(*s) == 1);
  CHECK(texture(*s).refreshGeneration == 0);

  s->tick(0.5);
  CHECK_FALSE(updatedMaterial(s->delta()));
  CHECK(*calls == 1);

  s->tick(1.0);
  CHECK(updatedMaterial(s->delta()));
  CHECK(*calls == 2);
  CHECK(shade(*s) == 2);
  CHECK(texture(*s).refreshGeneration == 1);

  s->tick(2.0);
  s->delta();
  CHECK(shade(*s) == 3);
  s->tick(3.0); // 3 s after the window opened: past autoRefreshTimeLimit
  s->delta();
  s->tick(4.0);
  s->delta();
  CHECK(*calls == 3);
  CHECK(shade(*s) == 3);
}

TEST_CASE("A refresh that is still loading keeps the previous surface") {
  auto pending = std::make_shared<bool>(false);
  SessionOptions opts;
  opts.textureResolver = [pending](const std::string &) {
    if (*pending) return TexturePixelResult::makePending();
    return TexturePixelResult::makeReady(grey(200));
  };
  auto s = session("<Shape><Appearance><ImageTexture url='\"cam.png\"' autoRefresh='1'/>"
                   "</Appearance><Box/></Shape>",
                   std::move(opts));
  s->tick(0.0);
  s->fullSnapshot();
  CHECK(shade(*s) == 200);
  *pending = true;
  s->tick(1.0);
  s->delta();
  CHECK(texture(*s).refreshGeneration == 1);
  CHECK(shade(*s) == 200);
}

TEST_CASE("ImageTexture3D skips incompatible data and disables the volume when URLs are cleared") {
  std::vector<std::string> requests;
  bool ready = false;
  SessionOptions opts;
  opts.textureResolver = [&](const std::string &url) {
    requests.push_back(url);
    if (url == "wrong.dds") {
      TexturePixels cube = grey(40);
      cube.layers = 6;
      cube.rgba.resize(24, 255);
      return TexturePixelResult::makeReady(std::move(cube));
    }
    if (url == "short.nrrd") {
      TexturePixels truncated = grey(20);
      truncated.depth = 2;
      return TexturePixelResult::makeReady(std::move(truncated));
    }
    if (url == "volume.nrrd") {
      if (!ready) return TexturePixelResult::makePending();
      TexturePixels voxels = grey(70);
      voxels.depth = 2;
      voxels.rgba.insert(voxels.rgba.end(), {90, 90, 90, 255});
      return TexturePixelResult::makeReady(std::move(voxels));
    }
    return TexturePixelResult::makeFailed();
  };
  auto s = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Shape><Appearance><ImageTexture3D DEF='Volume' load='false'
        url='"wrong.dds" "short.nrrd" "volume.nrrd" "unused.nrrd"'/></Appearance><Box/></Shape>
    </Scene></X3D>)"), std::move(opts));
  const auto node = s->scene().resolve("Volume");
  REQUIRE(node);
  s->tick(0);
  s->fullSnapshot();
  CHECK(requests.empty());
  CHECK_FALSE(volumeOf(texture(*s)));

  REQUIRE(s->context().writeField(node.get(), "load", SFBool{true}) == FieldWriteResult::Ok);
  s->tick(1);
  CHECK(updatedMaterial(s->delta()));
  CHECK(requests == MFString{"wrong.dds", "short.nrrd", "volume.nrrd"});
  CHECK(texture(*s).resolvedPixels.pending());

  requests.clear();
  ready = true;
  s->tick(2);
  CHECK(updatedMaterial(s->delta()));
  CHECK(requests == MFString{"wrong.dds", "short.nrrd", "volume.nrrd"});
  const auto volume = volumeOf(texture(*s));
  REQUIRE(volume);
  CHECK(volume->depth == 2);
  CHECK(volume->rgba == std::vector<std::uint8_t>{70, 70, 70, 255, 90, 90, 90, 255});

  requests.clear();
  REQUIRE(s->context().writeField(node.get(), "url", MFString{}) == FieldWriteResult::Ok);
  s->tick(3);
  CHECK(updatedMaterial(s->delta()));
  CHECK(s->extractor().item(0).material.textures.empty());
  CHECK(requests.empty());
}

TEST_CASE("ImageTexture3D pending refresh republishes voxels before the next refresh interval") {
  bool pending = false;
  std::uint8_t voxel = 30;
  SessionOptions opts;
  opts.textureResolver = [&](const std::string &) {
    return pending ? TexturePixelResult::makePending()
                   : TexturePixelResult::makeReady(grey(voxel));
  };
  auto s = session("<Shape><Appearance><ImageTexture3D url='\"volume.nrrd\"' "
                   "autoRefresh='2' autoRefreshTimeLimit='2'/>"
                   "</Appearance><Box/></Shape>", std::move(opts));
  s->tick(0);
  s->fullSnapshot();
  CHECK(shade(*s) == 30);

  pending = true;
  s->tick(2);
  CHECK(updatedMaterial(s->delta()));
  CHECK(texture(*s).refreshGeneration == 1);
  CHECK(shade(*s) == 30);

  pending = false;
  voxel = 75;
  s->tick(2.5);
  CHECK(updatedMaterial(s->delta()));
  CHECK(texture(*s).refreshGeneration == 1);
  CHECK(shade(*s) == 75);

  voxel = 120;
  s->tick(4);
  CHECK_FALSE(updatedMaterial(s->delta()));
  CHECK(shade(*s) == 75);
}

TEST_CASE("Decoded textures open the refresh window on success and reload the active URL first") {
  using enum TextureResolveStatus;
  for (const std::string type : {"ImageTexture", "ImageTexture3D", "ImageCubeMapTexture"}) {
    CAPTURE(type);
    std::vector<std::string> requests;
    TextureResolveStatus primary = Failed;
    TextureResolveStatus current = Pending;
    SessionOptions opts;
    opts.textureResolver = [&](const std::string &url) {
      requests.push_back(url);
      const auto status = url == "primary" ? primary : url == "current" ? current : Failed;
      if (status == Failed) return TexturePixelResult::makeFailed();
      if (status == Pending) return TexturePixelResult::makePending();
      auto pixels = grey(url == "primary" ? 40 : 80);
      if (type == "ImageTexture3D") pixels.depth = 2;
      if (type == "ImageCubeMapTexture") pixels.layers = 6;
      pixels.rgba.resize(pixels.depth * pixels.layers * 4, 255);
      return TexturePixelResult::makeReady(std::move(pixels));
    };
    auto s = session("<Shape><Appearance><" + type +
                     " DEF='T' url='\"primary\" \"current\" \"last\"' autoRefresh='2'/>"
                     "</Appearance><Box/></Shape>", std::move(opts));
    const auto node = s->scene().resolve("T");
    REQUIRE(node);
    const auto *scheduler = s->context().findSystem<UrlRefreshSystem>();
    REQUIRE(scheduler);
    s->tick(0);
    s->tick(3);
    CHECK(scheduler->generation(node.get()) == 0);
    CHECK(requests.empty());
    s->fullSnapshot();
    CHECK(requests == MFString{"primary", "current"});
    CHECK(texture(*s).resolvedPixels.pending());

    requests.clear();
    current = Ready;
    s->tick(6);
    REQUIRE(updatedMaterial(s->delta()));
    CHECK(requests == MFString{"primary", "current"});
    CHECK(texture(*s).refreshGeneration == 0);
    CHECK(shade(*s) == 80);

    requests.clear();
    primary = Ready;
    current = Pending;
    s->tick(7.75);
    CHECK_FALSE(updatedMaterial(s->delta()));
    CHECK(requests.empty());
    s->tick(8);
    REQUIRE(updatedMaterial(s->delta()));
    CHECK(requests == MFString{"current"});
    CHECK(texture(*s).refreshGeneration == 1);
    CHECK(shade(*s) == 80);

    requests.clear();
    s->tick(10);
    REQUIRE(updatedMaterial(s->delta()));
    CHECK(requests == MFString{"current"});
    CHECK(texture(*s).refreshGeneration == 1);

    requests.clear();
    current = Failed;
    s->tick(11);
    REQUIRE(updatedMaterial(s->delta()));
    CHECK(requests == MFString{"current", "primary"});
    CHECK(texture(*s).refreshGeneration == 1);
    CHECK(shade(*s) == 40);

    requests.clear();
    primary = Failed;
    s->tick(13);
    REQUIRE(updatedMaterial(s->delta()));
    CHECK(requests == MFString{"primary", "current", "last"});
    CHECK(texture(*s).refreshGeneration == 2);
    requests.clear();
    s->tick(15);
    CHECK_FALSE(updatedMaterial(s->delta()));
    CHECK(requests.empty());
  }
}

TEST_CASE("Host-decoded ImageTexture3D keeps URL refresh notifications") {
  auto s = session("<Shape><Appearance><ImageTexture3D url='\"volume.nrrd\"' autoRefresh='1'/>"
                   "</Appearance><Box/></Shape>");
  s->tick(0);
  s->fullSnapshot();
  CHECK(texture(*s).resolvedPixels.failed());
  CHECK(texture(*s).refreshGeneration == 0);
  s->tick(1);
  CHECK(updatedMaterial(s->delta()));
  CHECK(texture(*s).refreshGeneration == 1);
  CHECK(texture(*s).url == MFString{"volume.nrrd"});
}

TEST_CASE("autoRefresh 0, load FALSE and a url change do not refresh") {
  auto calls = std::make_shared<int>(0);
  SessionOptions opts;
  opts.textureResolver = [calls](const std::string &) {
    return TexturePixelResult::makeReady(grey(static_cast<std::uint8_t>(++*calls)));
  };
  auto s = session("<Shape><Appearance><ImageTexture DEF='T' url='\"a.png\"' autoRefresh='1'/>"
                   "</Appearance><Box/></Shape>"
                   "<Shape><Appearance><ImageTexture url='\"b.png\"'/></Appearance><Sphere/></Shape>",
                   std::move(opts));
  auto *tex = dynamic_cast<x3d::nodes::ImageTexture *>(s->scene().resolve("T").get());
  REQUIRE(tex);
  const auto *refresh = s->context().findSystem<UrlRefreshSystem>();
  REQUIRE(refresh);
  s->tick(0.0);
  s->fullSnapshot();
  // A url change seen at 0.8 restarts the window: no refresh at 1.0.
  REQUIRE(s->context().writeField(tex, "url", MFString{"c.png"}) == FieldWriteResult::Ok);
  s->tick(0.8);
  REQUIRE(updatedMaterial(s->delta()));
  CHECK(s->extractor().item(0).material.textures.at(0).resolvedUrl == "c.png");
  s->tick(1.0);
  CHECK(refresh->generation(tex) == 0);
  s->tick(1.8);
  CHECK(refresh->generation(tex) == 1);
  tex->setLoad(false);
  s->tick(3.0);
  s->tick(5.0);
  CHECK(refresh->generation(tex) == 1);
  CHECK(refresh->revision() == 1); // the autoRefresh 0 texture never refreshed
}

TEST_CASE("MovieTexture refs carry the refresh generation for the host's decoder") {
  auto s = session("<Shape><Appearance><MovieTexture url='\"clip.mp4\"' autoRefresh='2'/>"
                   "</Appearance><Box/></Shape>");
  s->tick(0.0);
  s->fullSnapshot();
  CHECK(texture(*s).source == TextureRef::Source::Movie);
  CHECK(texture(*s).refreshGeneration == 0);
  s->tick(2.0);
  CHECK(updatedMaterial(s->delta()));
  CHECK(texture(*s).refreshGeneration == 1);
}

TEST_CASE("Inline autoRefresh unloads the content and loads the url again") {
  auto loads = std::make_shared<int>(0);
  SessionOptions opts;
  opts.inlineResolver = [loads](const std::vector<std::string> &, const std::string &) {
    ++*loads;
    const std::string shape = *loads == 1 ? "<Box/>" : "<Sphere/>";
    auto doc = x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><Shape>" + shape + "</Shape></Scene></X3D>",
        x3d::codec::Encoding::XML);
    return std::make_shared<Scene>(std::move(doc.scene));
  };
  auto s = session("<Inline url='\"part.x3d\"' autoRefresh='1'/>", std::move(opts));
  s->tick(0.0);
  s->fullSnapshot();
  CHECK(*loads == 1);
  REQUIRE(s->extractor().itemCount() == 1);
  CHECK(s->extractor().item(0).geometry.node->nodeTypeName() == "Box");

  s->tick(0.5);
  s->delta();
  CHECK(*loads == 1);
  s->tick(1.0);
  s->delta();
  CHECK(*loads == 2);
  REQUIRE(s->extractor().itemCount() == 1);
  CHECK(s->extractor().item(0).geometry.node->nodeTypeName() == "Sphere");
  s->tick(2.0);
  s->delta();
  CHECK(*loads == 3);
}

TEST_CASE("an Inline url write restarts the preference list while ordinary ticks poll the pending entry") {
  std::vector<std::string> requests;
  bool ready = false;
  SessionOptions opts;
  opts.inlineResolver = [&](const MFString &urls, const std::string &) -> std::shared_ptr<Scene> {
    requests.push_back(urls.at(0));
    if (urls.at(0) == "later.x3d") throw InlinePendingError(urls.at(0));
    if (!ready) return nullptr;
    auto doc = x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>",
                                         x3d::codec::Encoding::XML);
    return std::make_shared<Scene>(std::move(doc.scene));
  };
  auto s = session(R"(<Inline DEF='I' url='"first.x3d" "later.x3d"'/>)", std::move(opts));
  s->tick(0);
  s->fullSnapshot();
  REQUIRE((requests == MFString{"first.x3d", "later.x3d"}));
  requests.clear();
  ready = true;
  s->tick(1);
  CHECK(requests == MFString{"later.x3d"});
  requests.clear();
  s->context().postEvent(s->scene().resolve("I").get(), "url", std::any(MFString{"first.x3d", "later.x3d"}));
  s->tick(2);
  s->delta();
  CHECK(requests == MFString{"first.x3d"});
  CHECK(s->extractor().itemCount() == 1);
}

TEST_CASE("a refused Inline cycle retries once per explicit url write") {
  int asked = 0;
  SessionOptions opts;
  opts.inlineResolver = [&](const MFString &, const std::string &) -> std::shared_ptr<Scene> {
    ++asked;
    throw InlineCycleError("cycle", "part.x3d");
  };
  auto doc = x3d::codec::parseDocument(
      R"(<X3D profile='Full' version='4.1'><Scene><Inline DEF='I' url='"part.x3d"'/></Scene></X3D>)",
      x3d::codec::Encoding::XML, "", {}, opts.inlineResolver);
  REQUIRE(asked == 1);
  auto s = RuntimeSession::create(std::move(doc), std::move(opts));
  const auto node = s->scene().resolve("I");
  REQUIRE(node);
  for (int tick = 0; tick < 9; ++tick) {
    if (tick == 3 || tick == 6)
      s->context().postEvent(node.get(), "url", std::any(MFString{"part.x3d"}));
    s->tick(tick);
    CAPTURE(tick);
    CHECK(asked == 1 + tick / 3);
  }
}

TEST_CASE("An Inline that failed to load loads when its url is written again") {
  int asked = 0;
  bool down = true;
  SessionOptions opts;
  opts.inlineResolver = [&](const std::vector<std::string> &, const std::string &) -> std::shared_ptr<Scene> {
    ++asked;
    if (down) return nullptr;
    auto doc = x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>", x3d::codec::Encoding::XML);
    return std::make_shared<Scene>(std::move(doc.scene));
  };
  auto s = session("<Inline DEF='I' url='\"part.x3d\"' autoRefresh='1'/>", std::move(opts));
  const auto write = [&] {
    s->context().postEvent(s->scene().resolve("I").get(), "url", std::any(MFString{"part.x3d"}));
  };
  s->tick(0.0);
  s->fullSnapshot();
  CHECK(s->extractor().itemCount() == 0);
  // No refresh follows a load that failed.
  const int first = asked;
  for (double now = 0.5; now < 4; now += 0.5) s->tick(now);
  CHECK(asked == first);

  write(); // still down: asked once more, and only once
  s->tick(4.0);
  s->tick(4.5);
  CHECK(asked == first + 1);

  down = false;
  write();
  s->tick(4.75);
  s->delta();
  CHECK(asked == first + 2);
  CHECK(s->extractor().itemCount() == 1);
}

TEST_CASE("ShaderPart autoRefresh stages only the scheduled source without relinking") {
  auto source = std::make_shared<std::string>("void main(){}");
  std::vector<std::string> requests;
  SessionOptions opts;
  opts.meshOptions.shaders.resolver = [source, &requests](const std::string &url, AssetKind) {
    requests.push_back(url);
    return AssetResult::makeReady(std::vector<std::uint8_t>(source->begin(), source->end()));
  };
  auto s = session("<Shape><Appearance><ComposedShader language='GLSL'>"
                   "<ShaderPart type='VERTEX' url='\"v.glsl\"'/>"
                   "<ShaderPart type='FRAGMENT' url='\"f.glsl\"' autoRefresh='1'/>"
                   "</ComposedShader></Appearance><Box/></Shape>",
                   std::move(opts));
  s->tick(0.0);
  s->fullSnapshot();
  REQUIRE(s->extractor().item(0).shaderProgram.has_value());
  CHECK(s->extractor().item(0).shaderProgram->stages[1].source == "void main(){}");
  requests.clear();
  *source = "void main(){discard;}";
  s->tick(0.5);
  s->delta();
  CHECK(s->extractor().item(0).shaderProgram->stages[1].source == "void main(){}");
  s->tick(1.0);
  (void)s->delta();
  REQUIRE(s->extractor().item(0).shaderProgram.has_value());
  CHECK(requests == std::vector<std::string>{"f.glsl"});
  CHECK(s->extractor().item(0).shaderProgram->stages[1].source == "void main(){}");
  CHECK(s->extractor().item(0).shaderProgram->stages[0].source == "void main(){}");
}

TEST_CASE("FontLibrary descriptors change on a refresh so the backend fetches again") {
  auto s = session("<FontLibrary family='Sign' url='\"sign.ttf\"' autoRefresh='1'/>");
  s->tick(0.0);
  s->fullSnapshot();
  auto fonts = s->extractor().fontLibraries();
  REQUIRE(fonts.size() == 1);
  CHECK(fonts[0].family == "Sign");
  CHECK(fonts[0].urls == MFString{"sign.ttf"});
  CHECK(fonts[0].refreshGeneration == 0);
  s->tick(1.0);
  const auto refreshed = s->extractor().fontLibraries();
  REQUIRE(refreshed.size() == 1);
  CHECK(refreshed[0].refreshGeneration == 1);
  CHECK_FALSE(refreshed[0] == fonts[0]);
}

TEST_CASE("A refresh tells the asset resolver to fetch again, a repeat request does not") {
  struct Request {
    std::string url;
    AssetKind kind;
    std::uint64_t refresh;
  };
  std::vector<Request> requests;
  bool pending = false;
  SessionOptions opts;
  opts.inlineResolver = x3d::codec::assetResolversFrom([&](const std::string &url, AssetKind kind) {
                          requests.push_back({url, kind, RefreshScope::current()});
                          if (pending) return AssetResult::makePending();
                          const std::string text = "<X3D><Scene><Group/></Scene></X3D>";
                          return AssetResult::makeReady({text.begin(), text.end()});
                        }).inlineScene;
  opts.textureResolver = [&](const std::string &url) {
    requests.push_back({url, AssetKind::Texture, RefreshScope::current()});
    return pending ? TexturePixelResult::makePending() : TexturePixelResult::makeReady(grey(1));
  };
  auto s = session("<Inline url='\"in.x3d\"' autoRefresh='1'/><Inline url='\"in.x3d\"'/>"
                   "<Shape><Appearance><ImageTexture url='\"cam.png\"' autoRefresh='1'/></Appearance><Box/></Shape>",
                   std::move(opts));
  const auto refreshes = [&](const std::string &url) {
    std::vector<std::uint64_t> r;
    for (const auto &q : requests)
      if (q.url == url) r.push_back(q.refresh);
    requests.clear();
    return r;
  };
  s->tick(0.0);
  s->fullSnapshot();
  const auto first = refreshes("in.x3d");
  CHECK_FALSE(first.empty());
  for (const auto r : first) CHECK(r == 0);

  pending = true;
  s->tick(1.0);
  s->delta();
  const auto textures = [&] {
    std::vector<std::uint64_t> r;
    for (const auto &q : requests)
      if (q.kind == AssetKind::Texture) r.push_back(q.refresh);
    return r;
  }();
  const auto due = refreshes("in.x3d");
  REQUIRE_FALSE(due.empty());
  REQUIRE_FALSE(textures.empty());
  CHECK(due.front() > 0);
  CHECK(textures.front() > 0);
  s->tick(1.5); // still loading: the same refresh asks again
  s->delta();
  for (const auto r : refreshes("in.x3d")) CHECK(r == due.front());
  CHECK(RefreshScope::current() == 0);
}

TEST_CASE("ImageTexture pending during empty geometry resolves on the first visible frame") {
  bool ready = false;
  SessionOptions options;
  options.textureResolver = [&](const std::string &) {
    return ready ? TexturePixelResult::makeReady(grey(42)) : TexturePixelResult::makePending();
  };
  auto s = session(R"(<Shape><Appearance><ImageTexture url='"a.png"'/></Appearance>
    <TriangleSet><Coordinate DEF='C' point='0 0 0 1 0 0 0 1 0'/></TriangleSet></Shape>)", options);
  const auto initial = s->fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  REQUIRE(texture(*s).resolvedPixels.pending());
  const auto c = s->scene().resolve("C");
  s->context().postEvent(c.get(), "point", MFVec3f{});
  s->tick(1);
  REQUIRE(s->delta().removed == initial.added);
  ready = true;
  s->context().postEvent(c.get(), "point", MFVec3f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}});
  s->tick(2);
  const auto delta = s->delta();
  REQUIRE(delta.added == initial.added);
  CHECK(delta.updatedMaterial.empty());
  SceneExtractor fresh(s->context(), s->scene(), {}, options.textureResolver);
  const auto snapshot = fresh.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  REQUIRE(fresh.item(snapshot.added.front()).material.textures.front().resolvedPixels.ready());
  CHECK(texture(*s).resolvedPixels.ready());
  s->tick(3);
  const auto next = s->delta();
  CHECK(next.updatedMaterial.empty());
  CHECK(shade(*s) == 42);
}
