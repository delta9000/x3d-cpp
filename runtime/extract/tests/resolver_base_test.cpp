// Resolver URL provenance through the public session wiring. No files or decoders.
#include "x3d/session.hpp"
#include "AssetDocumentResolvers.hpp"
#include "TextureExtract.hpp"
#include "doctest/doctest.h"

#include <map>
#include <set>
#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace {
namespace sdk = x3d::sdk;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

std::string document(const std::string &body) {
  return "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
}

const std::string shape = R"(<Shape><Appearance>
  <ImageTexture DEF='Image' url='"missing" "shared.png"'/>
  </Appearance><Box/></Shape>)";

TexturePixelResult pixel() {
  return TexturePixelResult::makeReady(TexturePixels{1, 1, {1, 2, 3, 255}});
}

TEST_CASE("resolver base: Inline and PROTO origins reach texture and asset callbacks") {
  const std::map<std::string, std::string> files{
      {"/scene/child/child.x3d", document(shape + R"(
        <LoadSensor><ImageTexture containerField='children' url='"shared.png"'/>
          <MovieTexture containerField='children' url='"shared.png"'/></LoadSensor>)")},
      {"/scene/library/widget.x3d", document(
          "<ProtoDeclare name='Widget'><ProtoBody>" + shape +
          "</ProtoBody></ProtoDeclare>")}};
  sdk::AssetResolver assets = [&](const auto &url, sdk::AssetKind) {
    auto it = files.find(url);
    return it == files.end() ? sdk::AssetResult::makeFailed()
        : sdk::AssetResult::makeReady({it->second.begin(), it->second.end()});
  };
  auto loaders = x3d::codec::assetResolversFrom(assets);
  auto doc = sdk::parseDocument(document(shape + R"(
    <ExternProtoDeclare name='Widget' url='"library/widget.x3d#Widget"'/>
    <ProtoInstance name='Widget'/>
    <Inline url='"child/child.x3d"'/>)"), sdk::Encoding::XML,
      "/scene", loaders.proto, loaders.inlineScene);
  REQUIRE(doc.protoWarnings.empty());
  REQUIRE(doc.inlineWarnings.empty());

  // A host-authored node with no provenance must use the session fallback.
  auto rootImage = doc.scene.resolve("Image");
  REQUIRE(rootImage);
  doc.scene.nodeBaseUrls.erase(rootImage);
  std::map<std::pair<std::string, std::string>, int> textureCalls;
  std::set<std::tuple<std::string, sdk::AssetKind, std::string>> assetCalls;
  sdk::SessionOptions options;
  options.baseUrl = "/fallback";
  options.textureResolver = [](const auto &) {
    FAIL("contextual texture callback must take precedence");
    return TexturePixelResult::makeFailed();
  };
  options.assetResolver = [](const auto &, auto) {
    FAIL("contextual asset callback must take precedence");
    return AssetResult::makeFailed();
  };
  options.textureResolverWithBase = [&](const auto &url, const auto &base) {
    ++textureCalls[{url, base}];
    return url == "missing" ? TexturePixelResult::makeFailed() : pixel();
  };
  options.assetResolverWithBase = [&](const auto &url, auto kind, const auto &base) {
    assetCalls.emplace(url, kind, base);
    return sdk::AssetResult::makeReady({1});
  };
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 3);
  std::set<std::string> bases;
  for (auto id : snapshot.added) {
    const auto &ref = session->extractor().item(id).material.textures.front();
    bases.insert(ref.baseUrl);
    CHECK(ref.url == x3d::core::MFString{"missing", "shared.png"});
    CHECK(ref.resolvedPixels.ready());
  }
  CHECK(bases == std::set<std::string>{"/fallback", "/scene/child", "/scene/library"});
  for (const auto &base : bases) {
    CHECK(textureCalls[{"missing", base}] == 1);
    CHECK(textureCalls[{"shared.png", base}] == 1);
  }
  session->tick(0);
  CHECK(assetCalls == decltype(assetCalls){
      {"shared.png", sdk::AssetKind::Texture, "/scene/child"},
      {"shared.png", sdk::AssetKind::Movie, "/scene/child"}});
}

TEST_CASE("resolver base: external PROTO sources keep their base across encodings and late attachment") {
  const struct {
    const char *filename;
    const char *source;
  } cases[]{
      {"widget.x3d", R"(<X3D profile='Full' version='4.0'><Scene>
        <ProtoDeclare name='Widget'><ProtoBody>
          <Shape><Appearance><ImageTexture url='"missing" "tex.png"'/></Appearance><Box/></Shape>
          <LoadSensor><ImageTexture containerField='children' url='"probe.png"'/></LoadSensor>
        </ProtoBody></ProtoDeclare>
      </Scene></X3D>)"},
      {"widget.x3dj", R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{"-children":[
        {"ProtoDeclare":{"@name":"Widget","ProtoBody":{"-children":[
          {"Shape":{"-appearance":{"Appearance":{"-texture":{"ImageTexture":{"@url":["missing","tex.png"]}}}},
                    "-geometry":{"Box":{}}}},
          {"LoadSensor":{"-children":[{"ImageTexture":{"@url":["probe.png"]}}]}}
        ]}}}
      ]}}})"},
      {"widget.x3dv", R"(#X3D V4.0 utf8
        PROFILE Full
        PROTO Widget [] {
          Shape { appearance Appearance { texture ImageTexture { url ["missing" "tex.png"] } } geometry Box {} }
          LoadSensor { children [ ImageTexture { url ["probe.png"] } ] }
        }
      )"},
  };
  const std::string worldBase = "memory://project/world";
  const std::string libraryBase = "memory://project/library";
  for (const auto &entry : cases) {
    for (const bool defer : {false, true}) {
      CAPTURE(entry.filename);
      CAPTURE(defer);
      bool arrived = !defer;
      const std::string library = entry.source;
      const auto loaders = x3d::codec::assetResolversFrom([&](const auto &url, auto kind) {
        CHECK(url == libraryBase + "/" + entry.filename);
        CHECK(kind == sdk::AssetKind::ExternProto);
        if (!arrived) return AssetResult::makePending();
        return AssetResult::makeReady({library.begin(), library.end()});
      });
      const std::string world = document(std::string("<ExternProtoDeclare name='Widget' url='&quot;../library/") +
          entry.filename + "#Widget&quot;'/><ProtoInstance name='Widget'/>");
      auto loaded = sdk::loadDocument(world, sdk::Encoding::XML, worldBase, loaders.proto, loaders.inlineScene);
      REQUIRE(loaded.status == (defer ? sdk::LoadResult::Status::Pending : sdk::LoadResult::Status::Ok));
      std::vector<std::pair<std::string, std::string>> textureCalls;
      std::set<std::pair<std::string, std::string>> assetCalls;
      sdk::SessionOptions options;
      options.baseUrl = "memory://unused";
      options.protoResolver = loaders.proto;
      options.textureResolverWithBase = [&](const auto &url, const auto &base) {
        textureCalls.emplace_back(url, base);
        return url == "missing" ? TexturePixelResult::makeFailed() : pixel();
      };
      options.assetResolverWithBase = [&](const auto &url, auto kind, const auto &base) {
        CHECK(kind == sdk::AssetKind::Texture);
        assetCalls.emplace(url, base);
        return AssetResult::makeReady({1});
      };
      auto session = sdk::RuntimeSession::create(std::move(loaded.document), options);
      if (defer) {
        session->tick(0);
        CHECK(session->fullSnapshot().added.empty());
        CHECK(textureCalls.empty());
        CHECK(assetCalls.empty());
      }
      arrived = true;
      session->tick(1);
      session->tick(2);
      const auto snapshot = session->fullSnapshot();
      REQUIRE(snapshot.added.size() == 1);
      const auto &textures = session->extractor().item(snapshot.added.front()).material.textures;
      REQUIRE(textures.size() == 1);
      const auto &image = textures.front();
      CHECK(image.baseUrl == libraryBase);
      CHECK(image.resolvedPixels.ready());
      // The LoadSensor decodes its probe with the texture resolver too.
      const std::multiset<std::pair<std::string, std::string>> decoded(textureCalls.begin(), textureCalls.end());
      CHECK(decoded == decltype(decoded){{"missing", libraryBase}, {"probe.png", libraryBase}, {"tex.png", libraryBase}});
      CHECK(assetCalls == decltype(assetCalls){{"probe.png", libraryBase}});
    }
  }
}

TEST_CASE("resolver base: runtime Inline additions retain their texture base") {
  auto loaders = x3d::codec::assetResolversFrom([](const auto &, auto) {
    const auto text = document(shape);
    return AssetResult::makeReady({text.begin(), text.end()});
  });
  auto doc = sdk::parseDocument(document(
      R"(<Inline DEF='Lazy' load='false' url='"child/child.x3d"'/>)"),
      sdk::Encoding::XML, "/scene", loaders.proto, loaders.inlineScene);
  sdk::SessionOptions options;
  options.baseUrl = "/fallback";
  options.inlineResolver = loaders.inlineScene;
  options.textureResolverWithBase = [](const auto &url, const auto &base) {
    CHECK(base == "/scene/child");
    return url == "missing" ? TexturePixelResult::makeFailed() : pixel();
  };
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  CHECK(session->fullSnapshot().added.empty());
  REQUIRE(session->context().writeField(session->scene().resolve("Lazy").get(),
                                       "load", true) == FieldWriteResult::Ok);
  session->tick(0);
  const auto loaded = session->fullSnapshot();
  REQUIRE(loaded.added.size() == 1);
  CHECK(session->extractor().item(loaded.added.front())
            .material.textures.front().resolvedPixels.ready());
}

TEST_CASE("resolver base: Anchor activation retains eager and deferred Inline origins") {
  const auto child = document(R"(
    <Anchor DEF='ChildLink' url='"#Missing" "" "../next/world.x3d" "fallback.x3d"'
        parameter='"target=_blank" "flag=value"' description='child link'>
      <Shape><Box/></Shape>
    </Anchor>)");
  const auto loaders = x3d::codec::assetResolversFrom([&](const auto &url, auto kind) {
    CHECK(kind == sdk::AssetKind::Inline);
    CHECK(url == "/scene/child/child.x3d");
    return AssetResult::makeReady({child.begin(), child.end()});
  });
  for (const bool eager : {true, false}) {
    CAPTURE(eager);
    const auto scene = eager ? R"(<Inline DEF='Child' url='"child/child.x3d"'/>)"
                             : R"(<Inline DEF='Child' load='false' url='"child/child.x3d"'/>)";
    auto doc = sdk::parseDocument(document(scene), sdk::Encoding::XML,
                                  "/scene", loaders.proto, loaders.inlineScene);
    REQUIRE(doc.inlineWarnings.empty());
    sdk::SessionOptions options;
    options.interaction.anchors = true;
    options.inlineResolver = loaders.inlineScene;
    options.baseUrl = "/session-fallback";
    options.assetResolver = [](const auto &, auto) {
      FAIL("the SDK must not fetch Anchor URLs");
      return AssetResult::makeFailed();
    };
    unsigned calls = 0;
    options.anchorActivationHandler = [&](const sdk::AnchorActivation &activation) {
      ++calls;
      REQUIRE(activation.anchor);
      CHECK(activation.anchor->getDEF() == "ChildLink");
      CHECK(activation.url == x3d::core::MFString{"#Missing", "", "../next/world.x3d",
                                                 "fallback.x3d"});
      CHECK(activation.parameter == x3d::core::MFString{"target=_blank", "flag=value"});
      CHECK(activation.description == "child link");
      CHECK(activation.baseUrl == "/scene/child");
      REQUIRE(activation.requests.size() == activation.url.size());
      for (std::size_t i = 0; i < activation.requests.size(); ++i) {
        const auto &request = activation.requests[i];
        CHECK(request.url == activation.url[i]);
        CHECK(request.baseUrl == activation.baseUrl);
        CHECK(request.kind == sdk::AssetKind::Anchor);
        CHECK(request.source == activation.anchor);
        CHECK(request.field == "url");
        CHECK(request.candidate == i);
        CHECK(request.candidates == activation.url.size());
      }
    };
    auto session = sdk::RuntimeSession::create(std::move(doc), options);
    auto &ctx = session->context();
    if (!eager)
      REQUIRE(ctx.writeField(session->scene().resolve("Child").get(),
                             "load", true) == FieldWriteResult::Ok);
    session->tick(0);
    const sdk::Ray ray{{0, 0, 10}, {0, 0, -1}};
    REQUIRE(session->interactionTargets(ctx.pick(ray)).anchor);
    ctx.setPointerPresent(true);
    ctx.setPointer(ray);
    ctx.setPointerButton(true);
    session->tick(0.1);
    CHECK(session->anchorDiagnostics().empty());
    ctx.setPointerButton(false);
    session->tick(0.2);
    CHECK(calls == 1);
    const auto &diagnostics = session->anchorDiagnostics();
    REQUIRE(diagnostics.size() == 1);
    CHECK(diagnostics.front().reason == ResourceDiagnostic::Reason::Unresolved);
    CHECK(diagnostics.front().sourceUrl == "/scene/child");
    CHECK(diagnostics.front().url == "#Missing");
    CHECK(diagnostics.front().nodeType == "Anchor");
    CHECK(diagnostics.front().nodeDEF == "ChildLink");
    CHECK(diagnostics.front().field == "url");
  }
}

TEST_CASE("resolver base: Anchor retries the ordered list through its tenth URL") {
  const auto child = document(R"(
    <Viewpoint DEF='Local'/>
    <Anchor DEF='Link' load='false' autoRefresh='0.1' autoRefreshTimeLimit='20'
        url='"#Missing" "" "a.x3d" "b.x3d" "c.x3d" "d.x3d" "e.x3d" "f.x3d"
             "pending.x3d" "destination.x3d#Start" "#Local" "unused.x3d"'
        parameter='"target=_blank"'>
      <Shape><Box/></Shape>
    </Anchor>
    <Transform translation='5 0 0'><Anchor><Shape><Box/></Shape></Anchor></Transform>)");
  const auto loaders = x3d::codec::assetResolversFrom([&](const auto &url, auto kind) {
    CHECK(kind == sdk::AssetKind::Inline);
    CHECK(url == "/scene/child/child.x3d");
    return AssetResult::makeReady({child.begin(), child.end()});
  });
  for (const bool found : {true, false}) {
    CAPTURE(found);
    auto doc = sdk::parseDocument(document(R"(
      <Viewpoint DEF='Root'/>
      <Inline url='"child/child.x3d"'/>)"), sdk::Encoding::XML,
        "/scene", loaders.proto, loaders.inlineScene);
    sdk::SessionOptions options;
    options.interaction.anchors = true;
    options.anchorActivationHandler = [](const auto &) {
      FAIL("the per-candidate handler takes precedence");
    };
    std::vector<std::size_t> requests;
    bool completed = false;
    options.anchorCandidateHandler = [&](const auto &activation, const auto &request) {
      CHECK(activation.anchor->getDEF() == "Link");
      CHECK(request.source == activation.anchor);
      CHECK(request.baseUrl == "/scene/child");
      CHECK(request.kind == sdk::AssetKind::Anchor);
      CHECK(request.field == "url");
      CHECK(request.candidates == 12);
      CHECK(request.url == activation.url.at(request.candidate));
      CHECK(activation.parameter == x3d::core::MFString{"target=_blank"});
      requests.push_back(request.candidate);
      if (request.candidate == 8 && !completed) return sdk::AssetStatus::Pending;
      if (request.candidate == 9 && found) return sdk::AssetStatus::Ready;
      return sdk::AssetStatus::Failed;
    };
    auto session = sdk::RuntimeSession::create(std::move(doc), options);
    auto &ctx = session->context();
    const auto *root = session->scene().resolve("Root").get();
    session->tick(0);
    session->tick(1);
    CHECK(requests.empty());
    ctx.setPointerPresent(true);
    ctx.setPointer({{5, 0, 10}, {0, 0, -1}});
    ctx.setPointerButton(true);
    session->tick(2);
    ctx.setPointerButton(false);
    session->tick(3);
    CHECK(requests.empty());
    CHECK(ctx.boundViewpoint() == root);
    CHECK(session->anchorDiagnostics().empty());
    ctx.setPointer({{0, 0, 10}, {0, 0, -1}});
    ctx.setPointerButton(true);
    session->tick(4);
    CHECK(requests.empty());
    ctx.setPointerButton(false);
    session->tick(5);
    CHECK(requests == std::vector<std::size_t>{2, 3, 4, 5, 6, 7, 8});
    session->tick(6);
    CHECK(requests == std::vector<std::size_t>{2, 3, 4, 5, 6, 7, 8, 8});
    CHECK(ctx.boundViewpoint() == root);
    completed = true;
    session->tick(7);
    session->tick(19);
    CHECK(requests == std::vector<std::size_t>{2, 3, 4, 5, 6, 7, 8, 8, 8, 9});
    REQUIRE(session->anchorDiagnostics().size() == 1);
    CHECK(session->anchorDiagnostics().front().url == "#Missing");
    auto *bound = ctx.boundViewpoint();
    REQUIRE(bound);
    CHECK(bound->getDEF() == (found ? "Root" : "Local"));
  }
}

TEST_CASE("resolver base: Anchor rejects worlds outside the Inline's declared capabilities") {
  const std::string child = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Navigation' level='2'/></head><Scene>
    <Anchor DEF='Link' url='"missing-component.x3d" "higher-level.x3d" "compatible.x3d"'>
      <Shape><Box/></Shape>
    </Anchor></Scene></X3D>)";
  const auto loaders = x3d::codec::assetResolversFrom([&](const auto &url, auto kind) {
    CHECK(kind == sdk::AssetKind::Inline);
    CHECK(url == "/scene/child/child.x3d");
    return AssetResult::makeReady({child.begin(), child.end()});
  });
  auto doc = sdk::parseDocument(document(R"(<Inline url='"child/child.x3d"'/>)"),
      sdk::Encoding::XML, "/scene", loaders.proto, loaders.inlineScene);
  REQUIRE(doc.inlineWarnings.empty());
  sdk::SessionOptions options;
  options.interaction.anchors = true;
  std::vector<std::string> seen;
  const std::vector<std::string> declarations{
      "<component name='Scripting' level='1'/>",
      "<component name='Navigation' level='3'/>",
      "<component name='Navigation' level='2'/>"};
  options.anchorCandidateHandler = [&](const auto &activation, const auto &request) {
    seen.push_back(request.url);
    const auto &extra = declarations.at(request.candidate);
    auto model = sdk::parseDocument(
        "<X3D profile='Interchange' version='4.0'><head>" + extra + "</head><Scene/></X3D>");
    REQUIRE(activation.checkWorld);
    CHECK(activation.checkWorld(model.scene) == (request.candidate == 2));
    // A host cannot accept a candidate after the capability check rejected it.
    return sdk::AssetStatus::Ready;
  };
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  auto &ctx = session->context();
  session->tick(0);
  ctx.setPointerPresent(true);
  ctx.setPointer({{0, 0, 10}, {0, 0, -1}});
  ctx.setPointerButton(true);
  session->tick(1);
  ctx.setPointerButton(false);
  session->tick(2);
  CHECK(seen == std::vector<std::string>{"missing-component.x3d", "higher-level.x3d",
                                         "compatible.x3d"});
  REQUIRE(session->anchorDiagnostics().size() == 2);
  for (std::size_t i = 0; i < 2; ++i) {
    const auto &diagnostic = session->anchorDiagnostics()[i];
    CHECK(diagnostic.reason == ResourceDiagnostic::Reason::CapabilityMismatch);
    CHECK(diagnostic.sourceUrl == "/scene/child");
    CHECK(diagnostic.url == seen.at(i));
    CHECK(diagnostic.nodeDEF == "Link");
  }
}

TEST_CASE("resolver base: recursive refs, movie descriptors and legacy callbacks") {
  auto doc = sdk::parseDocument(document(R"(
    <Shape><Appearance><MultiTexture>
      <ImageTexture DEF='Still' url='"shared.png"'/>
      <ComposedCubeMapTexture><ImageTexture DEF='Face' containerField='frontTexture'
        url='"shared.png"'/></ComposedCubeMapTexture>
      <MovieTexture DEF='Movie' url='"movie.mpg"'/>
    </MultiTexture></Appearance><Box/></Shape>
    <Background DEF='Backdrop' frontUrl='"panorama.png"'/>)"), sdk::Encoding::XML);
  doc.scene.nodeBaseUrls[doc.scene.resolve("Still")] = "/still";
  doc.scene.nodeBaseUrls[doc.scene.resolve("Face")] = "/face";
  doc.scene.nodeBaseUrls.erase(doc.scene.resolve("Movie"));
  doc.scene.nodeBaseUrls[doc.scene.resolve("Backdrop")] = "/panorama";
  sdk::SessionOptions options;
  options.baseUrl = "/fallback";
  std::set<std::string> bases;
  options.textureResolverWithBase = [&](const auto &, const auto &base) {
    bases.insert(base);
    return pixel();
  };
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  // A snapshot publishes the bound background value too (ADR-0080).
  CHECK(bases == std::set<std::string>{"/still", "/face", "/panorama"});
  // appendSlot flattens the outer MultiTexture into per-channel material refs.
  // The cube stage still retains its nested face refs.
  const auto &stages = session->extractor().item(snapshot.added.front())
                           .material.textures;
  REQUIRE(stages.size() == 3);
  CHECK(stages[0].source == TextureRef::Source::Url);
  CHECK(stages[0].baseUrl == "/still");
  CHECK(stages[0].resolvedPixels.ready());
  REQUIRE(stages[1].source == TextureRef::Source::Cube);
  REQUIRE(stages[1].cubeFaces.size() == 6);
  CHECK(stages[1].cubeFaces[0].baseUrl == "/face");
  CHECK(stages[1].cubeFaces[0].resolvedPixels.ready());
  CHECK(stages[2].source == TextureRef::Source::Movie);
  CHECK(stages[2].baseUrl == "/fallback");
  CHECK(stages[2].url == x3d::core::MFString{"movie.mpg"});
  const auto backdrop = session->extractor().background();
  CHECK(backdrop.front.baseUrl == "/panorama");
  // Panorama faces go through the same resolver, with the Background's base.
  CHECK(backdrop.front.resolvedPixels.ready());
  CHECK(bases.count("/panorama") == 1);
  CHECK_FALSE(backdrop.back.resolvedPixels.ready()); // no backUrl authored

  int calls = 0;
  sdk::SessionOptions legacy;
  legacy.textureResolver = [&](const std::string &url) {
    ++calls;
    CHECK(url == "shared.png");
    return pixel();
  };
  auto old = sdk::RuntimeSession::create(sdk::parseDocument(document(
      "<Shape><Appearance><ImageTexture url='\"shared.png\"'/></Appearance><Box/></Shape>")), legacy);
  old->fullSnapshot();
  CHECK(calls == 1);
}

TEST_CASE("resolver base: LoadSensor memo separates node bases and uses fallback") {
  auto doc = sdk::parseDocument(document(R"(
    <LoadSensor><ImageTexture containerField='children' DEF='A' url='"shared.png"'/>
      <ImageTexture containerField='children' DEF='B' url='"shared.png"'/>
      <ImageTexture containerField='children' DEF='Empty' url='"shared.png"'/></LoadSensor>)"),
      sdk::Encoding::XML);
  doc.scene.nodeBaseUrls[doc.scene.resolve("A")] = "/a";
  doc.scene.nodeBaseUrls.erase(doc.scene.resolve("B"));
  doc.scene.nodeBaseUrls[doc.scene.resolve("Empty")] = "";
  sdk::SessionOptions options;
  options.baseUrl = "/fallback";
  std::set<std::string> bases;
  options.assetResolverWithBase = [&](const auto &url, auto kind, const auto &base) {
    CHECK(url == "shared.png");
    CHECK(kind == sdk::AssetKind::Texture);
    bases.insert(base);
    return sdk::AssetResult::makeReady({1});
  };
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  session->tick(0);
  CHECK(bases == std::set<std::string>{"", "/a", "/fallback"});
}

TEST_CASE("resolver base: a document read without a base uses the session's") {
  auto doc = sdk::parseDocument(document(R"(
    <ProtoDeclare name='Poster'><ProtoBody><Shape><Appearance><ImageTexture url='"proto.png"'/></Appearance>
      <Box/></Shape></ProtoBody></ProtoDeclare>
    <Transform translation='9 0 0'><ProtoInstance name='Poster'/>
      <Shape><Appearance><ImageTexture url='"root.png"'/></Appearance><Box/></Shape></Transform>
    <Anchor DEF='Link' url='"next.x3d"'><Shape><Box/></Shape></Anchor>
    <Inline DEF='Late' load='false' url='"late.x3d"'/>)"));
  std::map<std::string, std::string> bases;
  sdk::SessionOptions options;
  options.baseUrl = "/world";
  options.interaction.anchors = true;
  options.textureResolverWithBase = [&](const auto &url, const auto &base) {
    bases[url] = base;
    return pixel();
  };
  options.inlineResolver = [&](const x3d::core::MFString &urls, const std::string &base) {
    bases[urls.front()] = base;
    return std::make_shared<Scene>(sdk::parseDocument(document("")).scene);
  };
  options.anchorActivationHandler = [&](const sdk::AnchorActivation &activation) {
    bases[activation.url.front()] = activation.baseUrl;
  };
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  auto &ctx = session->context();
  REQUIRE(ctx.writeField(session->scene().resolve("Late").get(), "load", true) == FieldWriteResult::Ok);
  session->tick(0);
  session->fullSnapshot();
  const sdk::Ray ray{{0, 0, 10}, {0, 0, -1}};
  ctx.setPointerPresent(true);
  ctx.setPointer(ray);
  ctx.setPointerButton(true);
  session->tick(0.1);
  ctx.setPointerButton(false);
  session->tick(0.2);
  CHECK(bases == std::map<std::string, std::string>{{"proto.png", "/world"}, {"root.png", "/world"},
                                                    {"next.x3d", "/world"}, {"late.x3d", "/world"}});
}

TEST_CASE("resolver base: Pending retries and Ready memo is scoped by base") {
  std::vector<TextureRef> refs(3);
  for (auto &ref : refs) ref.url = {"same.png"};
  refs[0].baseUrl = refs[1].baseUrl = "/a";
  refs[2].baseUrl = "/b";
  std::unordered_map<std::string, TexturePixelResult> memo;
  int calls = 0;
  TextureResolverWithBase resolver = [&](const auto &, const auto &) {
    return ++calls == 1 ? TexturePixelResult::makePending() : pixel();
  };
  resolveTextureRefs(refs, {}, &memo, resolver);
  CHECK(refs[0].resolvedPixels.pending());
  CHECK(calls == 3); // /a Pending is retried; /b cannot reuse /a Ready.
  resolveTextureRefs(refs, {}, &memo, resolver);
  CHECK(calls == 3);
  CHECK(refs[0].resolvedPixels.ready());
  CHECK(refs[0].resolvedPixels.pixels == refs[1].resolvedPixels.pixels);
  CHECK(refs[0].resolvedPixels.pixels != refs[2].resolvedPixels.pixels);
}
} // namespace
