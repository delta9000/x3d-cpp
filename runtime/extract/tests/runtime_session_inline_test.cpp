#include "RuntimeSession.hpp"
#include "TransformSystem.hpp"
#include "doctest/doctest.h"
#include "X3DParse.hpp"
#include "AssetDocumentResolvers.hpp"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/InlineGeometry.hpp"
#include "x3d/nodes/LoadSensor.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <any>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

TEST_SUITE_BEGIN("runtime_session_inline");

TEST_CASE("RuntimeSession mounts independent Inline trees with live bindings and child routes") {
  struct Observer : System {
    void attach(X3DNode *node, X3DExecutionContext &) override {
      if (node->getDEF() == "Leaf") ++leaves;
    }
    int leaves = 0;
  };
  for (bool deferred : {false, true}) {
    CAPTURE(deferred);
    bool ready = !deferred;
    const InlineResolver resolve = [&](const auto &urls, const auto &) {
      if (!ready) throw InlinePendingError(urls.at(0));
      auto child = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
        <Viewpoint DEF="Eye"/>
        <Transform DEF="Frame" translation="2 0 0"><Shape><Box DEF="Leaf"/></Shape></Transform>
        <TimeSensor DEF="Clock" loop="true" cycleInterval="4"/>
        <PositionInterpolator DEF="Move" key="0 1" keyValue="2 0 0 6 0 0"/>
        <ROUTE fromNode="Clock" fromField="fraction_changed" toNode="Move" toField="set_fraction"/>
        <ROUTE fromNode="Move" fromField="value_changed" toNode="Frame" toField="set_translation"/>
        </Scene></X3D>)");
      return std::make_shared<Scene>(std::move(child.scene));
    };
    auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform translation="10 0 0"><Inline DEF="One" url='"child"'/></Transform>
      <Inline DEF="Two" url='"child"'/><Viewpoint DEF="Home"/>
      </Scene></X3D>)", x3d::codec::Encoding::XML, "", {}, resolve);
    auto observer = std::make_shared<Observer>();
    SessionOptions options;
    options.inlineResolver = resolve;
    options.systems.push_back(observer);
    auto session = RuntimeSession::create(std::move(doc), std::move(options));
    auto &scene = session->scene();
    auto &ctx = session->context();
    auto one = scene.resolve("One");
    auto two = scene.resolve("Two");
    auto home = scene.resolve("Home");
    REQUIRE(one);
    REQUIRE(two);
    REQUIRE(home);
    CHECK(ctx.boundViewpoint() == home.get());
    CHECK(session->fullSnapshot().added.size() == (deferred ? 0 : 2));
    ready = true;
    session->tick(0);
    CHECK(session->delta().added.size() == (deferred ? 2 : 0));
    REQUIRE(scene.expandedInlineScenes.size() == 2);
    auto first = scene.expandedInlineScenes.at(one);
    auto second = scene.expandedInlineScenes.at(two);
    REQUIRE(first != second);
    auto frame = first->resolve("Frame");
    auto eye = first->resolve("Eye");
    REQUIRE(frame);
    REQUIRE(eye);
    CHECK_FALSE(scene.resolve("Frame"));
    CHECK(first->normalizedUnitFields.contains(frame, "translation"));
    CHECK_FALSE(scene.normalizedUnitFields.contains(frame, "translation"));
    CHECK(ctx.layerIndex().contains(frame.get()));
    CHECK(ctx.worldBounds(frame.get()).min.x == doctest::Approx(11));
    CHECK(ctx.graph().routeCount() == 4);
    CHECK(observer->leaves == 2);
    CHECK(ctx.boundViewpoint() == home.get());
    ctx.postEvent(eye.get(), "set_bind", SFBool(true));
    session->tick(1);
    CHECK(ctx.boundViewpoint() == eye.get());
    CHECK(ctx.worldBounds(frame.get()).min.x == doctest::Approx(12));
    ctx.postEvent(one.get(), "load", SFBool(false));
    session->tick(2);
    REQUIRE(scene.expandedInlineScenes.size() == 1);
    CHECK(ctx.graph().routeCount() == 2);
    CHECK(ctx.boundViewpoint() == home.get());
    CHECK_FALSE(ctx.sceneNodes().contains(frame.get()));
    ctx.postEvent(one.get(), "load", SFBool(true));
    session->tick(3);
    REQUIRE(scene.expandedInlineScenes.size() == 2);
    CHECK(scene.expandedInlineScenes.at(two) == second);
    CHECK(scene.expandedInlineScenes.at(one)->resolve("Frame") != frame);
    CHECK(ctx.graph().routeCount() == 4);
    CHECK(ctx.boundViewpoint() == home.get());
    CHECK(observer->leaves == 3);
  }
}

TEST_CASE("Late Inline edits preserve the host index and propagate through the mounting edge") {
  std::string world = R"(<X3D profile="Full" version="4.0"><Scene><Viewpoint DEF="Home"/>)";
  for (int i = 0; i < 64; ++i) world += "<Transform><Shape><Box/></Shape></Transform>";
  world += R"(<Transform DEF="Host" translation="10 0 0">
      <Group><Inline DEF="Site" url='"absent" "first"'/></Group>
    </Transform></Scene></X3D>)";
  bool ready = false;
  std::vector<std::string> requests;
  SessionOptions options;
  options.inlineResolver = [&](const auto &urls, const auto &) -> std::shared_ptr<Scene> {
    requests.push_back(urls.at(0));
    if (urls.front() == "absent") return nullptr;
    if (!ready) throw InlinePendingError(urls.front());
    const auto x = urls.front() == "first" ? "2" : "5";
    // Three roots take the bounds edge list beyond its inline storage.
    auto child = x3d::codec::parseDocument(
        std::string("<X3D profile='Full' version='4.0'><Scene><Viewpoint DEF='Eye'/><Group/>") +
        "<Transform DEF='Frame' translation='" + x + " 0 0'><Shape><Box DEF='Leaf'/></Shape>"
        "</Transform></Scene></X3D>");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(world), options);
  auto &scene = session->scene();
  auto &ctx = session->context();
  const auto host = scene.resolve("Host");
  const auto site = scene.resolve("Site");
  REQUIRE(host);
  REQUIRE(site);
  session->tick(0);
  REQUIRE(scene.pendingInlines.contains(site.get()));
  CHECK(ctx.localBounds(host.get()).empty);
  auto edit = [&](double t) {
    const auto before = TransformSystem::localMatrixCallCount();
    session->tick(t);
    // Even a single full transform pass would visit all 64 unrelated roots.
    CHECK(TransformSystem::localMatrixCallCount() - before < 64);
  };
  ready = true;
  edit(1);
  CHECK(requests == std::vector<std::string>{"absent", "first", "first"});
  REQUIRE(scene.expandedInlineScenes.contains(site));
  auto first = scene.expandedInlineScenes.at(site);
  auto frame = first->resolve("Frame");
  auto leaf = first->resolve("Leaf");
  auto eye = first->resolve("Eye");
  REQUIRE(frame);
  REQUIRE(leaf);
  REQUIRE(eye);
  CHECK(ctx.sceneNodeRef(leaf.get()) == leaf);
  CHECK(ctx.layerIndex().contains(leaf.get()));
  CHECK(ctx.localBounds(host.get()).max.x == 3);
  CHECK(ctx.worldBounds(leaf.get()).min.x == 11);
  ctx.postEvent(eye.get(), "set_bind", SFBool(true));
  ctx.postEvent(frame.get(), "translation", SFVec3f{4, 0, 0});
  session->tick(2);
  CHECK(ctx.boundViewpoint() == eye.get());
  CHECK(ctx.localBounds(host.get()).max.x == 5);
  ctx.postEvent(host.get(), "translation", SFVec3f{20, 0, 0});
  session->tick(3);
  CHECK(ctx.worldTransform(leaf.get()).transformPoint({}).x == 24);

  ctx.postEvent(site.get(), "url", MFString{"second"});
  edit(4);
  CHECK(requests.back() == "second");
  CHECK(ctx.boundViewpoint() == scene.resolve("Home").get());
  CHECK_FALSE(ctx.sceneNodeRef(leaf.get()));
  CHECK_FALSE(ctx.sceneNodes().contains(eye.get()));
  CHECK_FALSE(ctx.layerIndex().contains(leaf.get()));
  CHECK(ctx.localBounds(frame.get()).empty);
  CHECK(ctx.worldBounds(host.get()).max.x == 26);
  auto second = scene.expandedInlineScenes.at(site)->resolve("Frame");
  REQUIRE(second);
  CHECK(ctx.worldTransform(second.get()).transformPoint({}).x == 25);
  ctx.postEvent(site.get(), "load", SFBool(false));
  edit(5);
  CHECK(ctx.localBounds(host.get()).empty);
  CHECK_FALSE(ctx.sceneNodeRef(second.get()));
  ctx.postEvent(site.get(), "load", SFBool(true));
  edit(6);
  CHECK(ctx.worldBounds(host.get()).max.x == 26);

  // A subsequent structural diff materializes compact edges, including the
  // reloaded forest but no stale edges from either retired copy.
  auto current = scene.expandedInlineScenes.at(site)->resolve("Frame");
  REQUIRE(current);
  ctx.postEvent(current.get(), "children", MFNode{});
  session->tick(7);
  CHECK(ctx.localBounds(host.get()).empty);
  CHECK_FALSE(ctx.sceneNodeRef(leaf.get()));
}

TEST_CASE("Inline capture falls back for shared placements and simultaneous selection changes") {
  SessionOptions options;
  options.inlineResolver = [](const auto &, const auto &) {
    auto child = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform DEF="Left" translation="-3 0 0"><Shape DEF="Both"><Box/></Shape></Transform>
      <Transform DEF="Right" translation="4 0 0"><Shape USE="Both"/></Transform>
      </Scene></X3D>)");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  for (bool selected : {false, true}) {
    CAPTURE(selected);
    std::string body = R"(<Inline DEF="Site" url='"child"'/>)";
    if (selected) body = "<Switch DEF='Choice' whichChoice='-1'>" + body + "</Switch>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>"), options);
    auto &ctx = session->context();
    const auto site = session->scene().resolve("Site");
    REQUIRE(site);
    CHECK(session->fullSnapshot().added.empty());
    if (selected)
      ctx.postEvent(session->scene().resolve("Choice").get(), "whichChoice", SFInt32(0));
    session->tick(0);
    CHECK(session->delta().added.size() == 2);
    CHECK(ctx.localBounds(site.get()).min.x == -4);
    CHECK(ctx.localBounds(site.get()).max.x == 5);
    ctx.postEvent(site.get(), "load", SFBool(false));
    session->tick(1);
    CHECK(ctx.localBounds(site.get()).empty);
    CHECK(session->delta().removed.size() == 2);
  }
}

TEST_CASE("An Inline inherits a containing frame edited by its resolver") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform DEF="Host"><Inline DEF="Site" url='"child"'/></Transform>
    </Scene></X3D>)");
  auto host = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.resolve("Host"));
  REQUIRE(host);
  SessionOptions options;
  options.inlineResolver = [&](const auto &, const auto &) {
    host->setTranslation({7, 0, 0});
    auto child = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Transform DEF="Child" translation="2 0 0"/>
      </Scene></X3D>)");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto session = RuntimeSession::create(std::move(doc), options);
  session->tick(0);
  auto &scene = session->scene();
  const auto frame = scene.expandedInlineScenes.at(scene.resolve("Site"))->resolve("Child");
  REQUIRE(frame);
  CHECK(session->context().worldTransform(frame.get()).transformPoint({}).x == 9);
}

TEST_CASE("RuntimeSession: SessionOptions.assetResolver drives LoadSensor (§9)") {
  // A LoadSensor watching one ImageTexture. The session's default standard
  // runtime attaches the LoadSensorSystem; SessionOptions.assetResolver is the
  // byte oracle it resolves through. A Ready resolver → the success burst.
  const char *xml = R"X3D(<?xml version="1.0" encoding="UTF-8"?>
<X3D profile="Interchange" version="4.0">
  <Scene>
    <LoadSensor DEF="LS">
      <ImageTexture containerField="children" url='"a.png"'/>
    </LoadSensor>
  </Scene>
</X3D>)X3D";

  SessionOptions opts;
  opts.assetResolver = [](const std::string &, AssetKind) {
    return AssetResult::makeReady({});
  };
  auto s = RuntimeSession::create(
      x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML), std::move(opts));
  s->tick(3.0);

  x3d::nodes::LoadSensor *ls = nullptr;
  for (auto &r : s->scene().rootNodes)
    if (auto *p = dynamic_cast<x3d::nodes::LoadSensor *>(r.get()))
      ls = p;
  REQUIRE((ls != nullptr));
  CHECK(ls->getIsLoaded());
  CHECK(ls->getLoadTime() == 3.0);
}

TEST_CASE("RuntimeSession: a LoadSensor follows the load of its Inline, not the arrival of bytes (9.4.3)") {
  struct Case { const char *name; const char *urls; bool loaded; };
  for (const Case &c : {Case{"malformed", R"("broken.x3d")", false},
                        Case{"not X3D", R"("page.x3d")", false},
                        Case{"missing", R"("missing.x3d")", false},
                        Case{"none usable", R"("page.x3d" "broken.x3d" "missing.x3d")", false},
                        Case{"backup", R"("page.x3d" "broken.x3d" "good.x3d")", true}}) {
    for (const bool runtimeLoad : {false, true}) {
      CAPTURE(c.name);
      CAPTURE(runtimeLoad);
      const AssetResolver assets = [](const std::string &url, AssetKind) {
        if (url.ends_with("missing.x3d")) return AssetResult::makeFailed();
        const std::string body = url.ends_with("broken.x3d") ? "<X3D><Scene><Group></Scene></X3D>"
            : url.ends_with("page.x3d") ? "<html><body>Not Found</body></html>"
            : "<X3D profile='Full' version='4.0'><Scene><Group/></Scene></X3D>";
        return AssetResult::makeReady({body.begin(), body.end()});
      };
      const auto resolvers = x3d::codec::assetResolversFrom(assets);
      auto doc = x3d::codec::parseDocument(
          std::string("<X3D profile='Full' version='4.0'><Scene><Inline DEF='I' load='") +
              (runtimeLoad ? "false" : "true") + "' url='" + c.urls +
              "'/><LoadSensor DEF='L'><Inline USE='I' containerField='children'/></LoadSensor></Scene></X3D>",
          x3d::codec::Encoding::XML, "memory://world", resolvers.proto, resolvers.inlineScene);
      SessionOptions options;
      options.assetResolver = assets;
      options.inlineResolver = resolvers.inlineScene;
      options.baseUrl = "memory://world";
      auto session = RuntimeSession::create(std::move(doc), std::move(options));
      auto &ctx = session->context();
      const auto sensor = session->scene().resolve("L");
      REQUIRE(sensor);
      std::string events;
      ctx.addNodeFieldWriteListener(sensor.get(), [&](const auto &event) {
        if (event.field == "isLoaded") events += std::any_cast<bool>(event.value) ? "loaded " : "failed ";
        if (event.field == "loadTime") events += "time ";
      });
      session->tick(0);
      if (runtimeLoad) {
        CHECK(events.empty());
        CHECK(ctx.writeField(session->scene().resolve("I").get(), "load", true) == FieldWriteResult::Ok);
      }
      for (int tick = 1; tick < 5; ++tick) session->tick(tick);
      CHECK(events == (c.loaded ? "loaded time " : "failed "));
    }
  }
}

TEST_CASE("Session: deferred asset Inline cycles retain source ancestry") {
  for (bool mutual : {false, true}) {
    unsigned loads = 0;
    const auto resolvers = x3d::codec::assetResolversFrom(
        [&](const std::string &url, AssetKind) {
          ++loads;
          // Avoid making a broken implementation expensive in this test.
          if (loads > 8) return AssetResult::makeFailed();
          const auto target = mutual && url == "memory://cave/a.x3d"
              ? "b.x3d" : "sub/../a.x3d";
          const std::string body =
              "<X3D profile='Full' version='4.0'><Scene>"
              "<Shape><Box/></Shape><Inline DEF='Again' load='false' url='&quot;" +
              std::string(target) + "&quot;'/></Scene></X3D>";
          return AssetResult::makeReady({body.begin(), body.end()});
        });
    auto doc = x3d::codec::parseDocument(R"(
      <X3D profile='Full' version='4.0'><Scene>
        <Inline DEF='Start' load='false' url='"a.x3d"'/>
        <Inline DEF='Sibling' load='false' url='"a.x3d"'/>
      </Scene></X3D>)", x3d::codec::Encoding::XML, "memory://cave",
      resolvers.proto, resolvers.inlineScene);
    SessionOptions options;
    options.inlineResolver = resolvers.inlineScene;
    options.baseUrl = "memory://cave";
    auto session = RuntimeSession::create(std::move(doc), options);
    for (int tick = 0; tick < 6; ++tick) {
      // Enable every newly arrived deferred Inline, including in child scenes.
      x3d::runtime::detail::forEachNode(session->scene(), [&](X3DNode *node) {
        if (node->nodeTypeName() == "Inline")
          CHECK(session->context().writeField(node, "load", true) == FieldWriteResult::Ok);
      });
      session->tick(tick);
    }
    CHECK(loads == (mutual ? 4 : 2)); // independent siblings both load normally
    CHECK(session->fullSnapshot().added.size() == (mutual ? 4 : 2));
    REQUIRE(session->context().writeField(session->scene().resolve("Start").get(), "load", false) == FieldWriteResult::Ok);
    session->tick(7);
    REQUIRE(session->context().writeField(session->scene().resolve("Start").get(), "load", true) == FieldWriteResult::Ok);
    session->tick(8);
    CHECK(loads == (mutual ? 5 : 3)); // unloading doesn't permanently blacklist a URL
  }
}

namespace {
// A host fetch: Pending until the test "delivers" a url's bytes.
struct PendingFetches {
  std::map<std::string, std::string> delivered;
  std::map<std::string, unsigned> asked;
  AssetResolver resolver() {
    return [this](const std::string &url, AssetKind) {
      ++asked[url];
      const auto it = delivered.find(url);
      if (it == delivered.end()) return AssetResult::makePending();
      return AssetResult::makeReady({it->second.begin(), it->second.end()});
    };
  }
};
} // namespace

TEST_CASE("Session: GeoLOD loads the tenth URL of every tile from its document base") {
  const std::string base = "memory://terrain";
  const std::string directory = base + "/country";
  const std::string tileScene =
      "<X3D version='4.0' profile='Interchange'><head>"
      "<component name='Navigation' level='2'/></head><Scene>";
  std::vector<std::string> requests;
  std::vector<std::string> expected;
  std::string lod = "<GeoLOD DEF='Terrain' geoSystem='&quot;GC&quot;' range='10'";
  const std::pair<const char *, const char *> fields[] = {
      {"rootUrl", "root"}, {"child1Url", "bottom-left"}, {"child2Url", "bottom-right"},
      {"child3Url", "top-left"}, {"child4Url", "top-right"}};
  for (const auto &[field, name] : fields) {
    lod += " " + std::string(field) + "='";
    for (int index = 1; index <= 10; ++index) {
      const std::string relative = std::string(name) + "-" + std::to_string(index) + ".x3d";
      lod += "&quot;" + relative + "&quot; ";
      expected.push_back(directory + "/" + relative);
    }
    lod += "'";
  }
  lod += "/>";
  bool rootPending = true;
  bool childPending = true;
  const auto resolvers = x3d::codec::assetResolversFrom(
      [&](const std::string &url, AssetKind kind) {
        CHECK(kind == AssetKind::Inline);
        if (url == directory + "/terrain.x3d") {
          const auto document = "<X3D version='4.0' profile='Interchange'><head>"
              "<component name='Geospatial' level='1'/><component name='Navigation' level='2'/>"
              "</head><Scene>" + lod + "</Scene></X3D>";
          return AssetResult::makeReady({document.begin(), document.end()});
        }
        requests.push_back(url);
        if (!url.starts_with(directory + "/")) return AssetResult::makeFailed();
        if ((rootPending && url.ends_with("root-9.x3d")) ||
            (childPending && url.ends_with("top-right-9.x3d")))
          return AssetResult::makePending();
        if (url.ends_with("-1.x3d") || url.ends_with("-2.x3d")) {
          const std::string extra = url.ends_with("-1.x3d")
              ? "<component name='Scripting' level='1'/>"
              : "<component name='Navigation' level='3'/>";
          const auto document = "<X3D version='4.0' profile='Interchange'><head>" +
              extra + "</head><Scene><Shape><Sphere/></Shape></Scene></X3D>";
          return AssetResult::makeReady({document.begin(), document.end()});
        }
        if (url.ends_with("-10.x3d")) {
          const auto nameStart = directory.size() + 1;
          const auto name = url.substr(nameStart, url.rfind("-10.x3d") - nameStart);
          const auto document = tileScene + "<Shape DEF='" + name +
              "'><Box/></Shape></Scene></X3D>";
          return AssetResult::makeReady({document.begin(), document.end()});
        }
        if (url.ends_with("-8.x3d")) return AssetResult::makeReady({'<'});
        return AssetResult::makeFailed();
      });
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <Viewpoint DEF="Eye" position="0 0 30"/><Inline url='"country/terrain.x3d"'/>
    </Scene></X3D>)", x3d::codec::Encoding::XML, base, resolvers.proto, resolvers.inlineScene);
  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  const auto terrain = doc.scene.expandedInlineScenes.begin()->second->resolve("Terrain");
  REQUIRE(terrain);
  SessionOptions options;
  options.inlineResolver = resolvers.inlineScene;
  options.baseUrl = base;
  auto session = RuntimeSession::create(std::move(doc), options);
  struct TileEvent {
    std::string field;
    double time;
    std::size_t value;
    bool operator==(const TileEvent &) const = default;
  };
  std::vector<TileEvent> events;
  const auto listener = session->context().addNodeFieldWriteListener(
      terrain.get(), [&](const X3DExecutionContext::FieldEvent &event) {
        if (event.field == "children")
          events.push_back({"children", event.time, std::any_cast<const MFNode &>(event.value).size()});
        if (event.field == "level_changed")
          events.push_back({"level_changed", event.time,
                            static_cast<std::size_t>(std::any_cast<SFInt32>(event.value))});
      });
  const auto visibleTiles = [&] {
    std::vector<std::string> names;
    const auto *lodNode = dynamic_cast<const x3d::nodes::GeoLOD *>(terrain.get());
    REQUIRE(lodNode);
    for (const auto &group : lodNode->getChildren()) {
      const auto *tile = dynamic_cast<const x3d::nodes::Group *>(group.get());
      REQUIRE(tile);
      REQUIRE(tile->getChildren().size() == 1);
      names.push_back(tile->getChildren().front()->getDEF());
    }
    return names;
  };
  session->tick(0);
  CHECK(session->fullSnapshot().added.empty());
  std::string initialRequests;
  for (const auto &request : requests) initialRequests += request + " ";
  CAPTURE(initialRequests);
  CHECK(requests == std::vector<std::string>(expected.begin(), expected.begin() + 9));
  const auto &warnings = session->document().inlineWarnings;
  REQUIRE(warnings.size() == 2);
  for (const auto &warning : warnings) {
    CHECK(warning.resource.reason == ResourceDiagnostic::Reason::CapabilityMismatch);
    CHECK(warning.resource.nodeType == "GeoLOD");
    CHECK(warning.resource.nodeDEF == "Terrain");
    CHECK(warning.resource.sourceUrl == directory);
    CHECK(warning.resource.field == "rootUrl");
  }

  rootPending = false;
  requests.clear();
  events.clear();
  session->tick(1);
  CHECK(requests == std::vector<std::string>{expected[8], expected[9]});
  CHECK(session->fullSnapshot().added.size() == 1);
  CHECK(events == std::vector<TileEvent>{{"children", 1, 1}, {"level_changed", 1, 0}});
  REQUIRE(session->context().writeField(session->scene().resolve("Eye").get(), "position",
                                       SFVec3f{0, 0, 0}) == FieldWriteResult::Ok);
  requests.clear();
  events.clear();
  session->tick(2);
  CHECK(requests == std::vector<std::string>(expected.begin() + 10, expected.end() - 1));
  CHECK(session->fullSnapshot().added.size() == 1);
  REQUIRE(warnings.size() == 10);
  for (std::size_t i = 0; i < std::size(fields); ++i) {
    CHECK(warnings[i * 2].resource.field == fields[i].first);
    CHECK(warnings[i * 2].resource.url == std::string(fields[i].second) + "-1.x3d");
    CHECK(warnings[i * 2 + 1].resource.field == fields[i].first);
    CHECK(warnings[i * 2 + 1].resource.url == std::string(fields[i].second) + "-2.x3d");
  }
  requests.clear();
  session->tick(3);
  CHECK(requests == std::vector<std::string>{expected[48]});
  CHECK(warnings.size() == 10);
  CHECK(events.empty());
  childPending = false;
  requests.clear();
  session->tick(4);
  CHECK(requests == std::vector<std::string>{expected[48], expected[49]});
  CHECK(session->fullSnapshot().added.size() == 4);
  CHECK(events == std::vector<TileEvent>{{"children", 4, 4}, {"level_changed", 4, 1}});
  const std::vector<std::string> nearTiles{"bottom-left", "bottom-right", "top-left", "top-right"};
  CHECK(visibleTiles() == nearTiles);
  REQUIRE(session->context().writeField(session->scene().resolve("Eye").get(), "position",
                                       SFVec3f{0, 0, 30}) == FieldWriteResult::Ok);
  events.clear();
  requests.clear();
  session->tick(5);
  CHECK(events == std::vector<TileEvent>{{"children", 5, 1}, {"level_changed", 5, 0}});
  CHECK(requests.empty());
  CHECK(session->fullSnapshot().added.size() == 1);
  REQUIRE(session->context().writeField(terrain.get(), "visible", false) == FieldWriteResult::Ok);
  REQUIRE(session->context().writeField(session->scene().resolve("Eye").get(), "position",
                                       SFVec3f{0, 0, 0}) == FieldWriteResult::Ok);
  events.clear();
  session->tick(6);
  CHECK(requests == std::vector<std::string>(expected.begin() + 10, expected.end()));
  CHECK(events == std::vector<TileEvent>{{"children", 6, 4}, {"level_changed", 6, 1}});
  CHECK(visibleTiles() == nearTiles);
  CHECK(session->fullSnapshot().added.empty());
  session->context().removeListener(listener);
}

TEST_CASE("Session: nested deferred Inline uses its containing profile through fallback") {
  PendingFetches host;
  const std::string base = "memory://w/";
  host.delivered[base + "parent.x3d"] = R"(<X3D profile="Interchange" version="4.0">
    <head><component name="Networking" level="3"/></head><Scene><Inline DEF="Deferred" load="false" url='"high.x3d" "allowed.x3d" "surplus.x3d"'/></Scene>
    </X3D>)";
  host.delivered[base + "high.x3d"] =
      R"(<X3D profile="Interactive" version="4.0"><Scene><Shape><Sphere/></Shape></Scene></X3D>)";
  const auto resolvers = x3d::codec::assetResolversFrom(host.resolver());
  auto doc = x3d::codec::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <Inline DEF="Parent" url='"parent.x3d"'/></Scene></X3D>)",
      x3d::codec::Encoding::XML, "memory://w", resolvers.proto, resolvers.inlineScene);
  CHECK(host.asked[base + "high.x3d"] == 0);
  SessionOptions options;
  options.inlineResolver = resolvers.inlineScene;
  options.baseUrl = "memory://w";
  auto session = RuntimeSession::create(std::move(doc), options);
  REQUIRE(session->scene().expandedInlineScenes.size() == 1);
  const auto &parent = *session->scene().expandedInlineScenes.begin()->second;
  const auto deferred = parent.resolve("Deferred");
  REQUIRE(deferred);
  REQUIRE(session->context().writeField(deferred.get(), "load", true) == FieldWriteResult::Ok);
  session->tick(0);
  REQUIRE(session->scene().pendingInlines.size() == 1);
  CHECK(session->fullSnapshot().added.empty());
  const auto &warnings = session->document().inlineWarnings;
  REQUIRE_FALSE(warnings.empty());
  CHECK(std::ranges::all_of(warnings, [](const auto &warning) {
    return warning.resource.reason == ResourceDiagnostic::Reason::CapabilityMismatch &&
           warning.resource.url == "high.x3d" && warning.inlineDEF == "Deferred";
  }));
  const auto warningCount = warnings.size();
  session->tick(1);
  CHECK(warnings.size() == warningCount);
  CHECK(host.asked[base + "high.x3d"] == 1);
  CHECK(host.asked[base + "allowed.x3d"] >= 2);
  CHECK(host.asked[base + "surplus.x3d"] == 0);
  host.delivered[base + "allowed.x3d"] =
      R"(<X3D profile="Interchange" version="4.0"><Scene><Shape><Box/></Shape></Scene></X3D>)";
  session->tick(2);
  CHECK(session->scene().pendingInlines.empty());
  CHECK(session->fullSnapshot().added.size() == 1);
  CHECK(warnings.size() == warningCount);
  CHECK(host.asked[base + "surplus.x3d"] == 0);
}

TEST_CASE("Session: a pending Inline loads on the tick its bytes arrive") {
  PendingFetches host;
  const auto resolvers = x3d::codec::assetResolversFrom(host.resolver());
  auto doc = x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Inline DEF='A' url='"a.x3d"'/>
      <Shape><InlineGeometry url='"g.x3d"'/></Shape>
    </Scene></X3D>)", x3d::codec::Encoding::XML, "memory://w",
    resolvers.proto, resolvers.inlineScene);
  // Pending is not a failure: no warning, and the nodes are listed as pending.
  CHECK(doc.inlineWarnings.empty());
  CHECK(doc.scene.pendingInlines.size() == 2);
  SessionOptions options;
  options.inlineResolver = resolvers.inlineScene;
  options.baseUrl = "memory://w";
  auto session = RuntimeSession::create(std::move(doc), options);
  session->tick(0);
  session->tick(0.1);
  CHECK(session->fullSnapshot().added.empty());
  CHECK(host.asked["memory://w/a.x3d"] <= 3); // the parse, then once per tick

  host.delivered["memory://w/a.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape>"
      "<Inline DEF='B' url='\"b.x3d\"'/></Scene></X3D>";
  session->tick(0.2);
  CHECK(session->fullSnapshot().added.size() == 1); // the Box; b.x3d is pending
  CHECK(session->scene().pendingInlines.size() == 2); // B and the InlineGeometry

  host.delivered["memory://w/b.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Sphere/></Shape></Scene></X3D>";
  host.delivered["memory://w/g.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Cone/></Shape></Scene></X3D>";
  session->tick(0.3);
  CHECK(session->fullSnapshot().added.size() == 3);
  CHECK(session->scene().pendingInlines.empty());
  CHECK(session->document().inlineWarnings.empty());
  const auto askedA = host.asked["memory://w/a.x3d"];
  session->tick(0.4);
  CHECK(host.asked["memory://w/a.x3d"] == askedA); // loaded: no more requests
}

TEST_CASE("Session: a late Inline under a Transform that a humanoid does not place") {
  // HAnimHumanoid lists its segments for reference: a Transform there has no frame.
  for (const std::string slot : {"segments", "children"}) {
    CAPTURE(slot);
    bool ready = false;
    SessionOptions options;
    options.inlineResolver = [&](const auto &urls, const auto &) {
      if (!ready) throw InlinePendingError(urls.at(0));
      return std::make_shared<Scene>(std::move(x3d::codec::parseDocument(
          "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>").scene));
    };
    auto session = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><HAnimHumanoid><Transform containerField='" + slot +
        "' translation='1 0 0'><Inline url='\"a\"'/></Transform></HAnimHumanoid></Scene></X3D>", x3d::codec::Encoding::XML), options);
    session->tick(0);
    CHECK(session->fullSnapshot().added.empty());
    ready = true;
    REQUIRE_NOTHROW(session->tick(1));
    CHECK(session->fullSnapshot().added.empty());
    CHECK(session->scene().pendingInlines.empty());
  }
}

TEST_CASE("Session: a pending Inline that fails reports once and is not asked again") {
  unsigned asked = 0;
  bool fail = false;
  SessionOptions options;
  const auto resolvers = x3d::codec::assetResolversFrom(
      [&](const std::string &, AssetKind) {
        ++asked;
        return fail ? AssetResult::makeFailed() : AssetResult::makePending();
      });
  options.inlineResolver = resolvers.inlineScene;
  options.baseUrl = "memory://w";
  auto session = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Inline url='\"a.x3d\"'/></Scene></X3D>",
      x3d::codec::Encoding::XML, "memory://w", resolvers.proto, resolvers.inlineScene),
      options);
  session->tick(0);
  fail = true;
  session->tick(1);
  CHECK(session->document().inlineWarnings.size() == 1);
  CHECK(session->scene().pendingInlines.empty());
  const unsigned before = asked;
  session->tick(2);
  session->tick(3);
  CHECK(asked == before);
}

TEST_CASE("Session: LoadSensor stays active while nested Inline content is pending") {
  PendingFetches host;
  host.delivered["memory://w/a.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Inline url='\"b.x3d\"'/></Scene></X3D>";
  const auto resolvers = x3d::codec::assetResolversFrom(host.resolver());
  SessionOptions options;
  options.inlineResolver = resolvers.inlineScene;
  options.assetResolver = host.resolver();
  options.baseUrl = "memory://w";
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LoadSensor DEF='Sensor'><Inline url='"a.x3d"'/></LoadSensor>
    </Scene></X3D>)", x3d::codec::Encoding::XML, "memory://w",
    resolvers.proto, resolvers.inlineScene), options);
  auto *sensor = dynamic_cast<x3d::nodes::LoadSensor *>(session->scene().resolve("Sensor").get());
  REQUIRE(sensor);
  session->tick(0);
  session->tick(0.1);
  CHECK(sensor->getIsActive());
  CHECK_FALSE(sensor->getIsLoaded());
  host.delivered["memory://w/b.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  session->tick(0.2);
  session->tick(0.3);
  CHECK(sensor->getIsLoaded());
  CHECK_FALSE(sensor->getIsActive());
}

namespace {

/// A session whose Group G takes Inlines of `child`; "leaf" is a plain Box.
struct InlineChurn {
  int loads = 0;
  bool ready = true;
  std::unique_ptr<RuntimeSession> session;
  double t = 0;
  explicit InlineChurn(const std::string &child) {
    SessionOptions options;
    options.inlineResolver = [this, child](const auto &urls, const auto &) {
      if (!ready) throw InlinePendingError(urls.at(0));
      ++loads;
      auto doc = x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" +
          (urls.at(0) == "leaf" ? "<Shape><Box/></Shape>" : child) + "</Scene></X3D>");
      return std::make_shared<Scene>(std::move(doc.scene));
    };
    session = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><Group DEF='G'/><Group DEF='H'/></Scene></X3D>"), std::move(options));
    session->fullSnapshot();
    tick();
  }
  void tick(int count = 1) {
    while (count-- > 0) {
      session->tick(t += 0.1);
      (void)session->delta();
    }
  }
  static SFNode make() {
    auto inl = std::make_shared<x3d::nodes::Inline>();
    inl->setUrl({"child"});
    return inl;
  }
  void put(const char *group, const MFNode &children) {
    REQUIRE(session->context().writeField(session->scene().resolve(group).get(), "children", std::any(children)) ==
            FieldWriteResult::Ok);
  }
};

const std::string kMovingChild =
    "<Transform DEF='X'><Shape><Box/></Shape></Transform><TimeSensor DEF='T' loop='true' cycleInterval='4'/>"
    "<PositionInterpolator DEF='I' key='0 1' keyValue='0 0 0 8 0 0'/>"
    "<ROUTE fromNode='T' fromField='fraction_changed' toNode='I' toField='set_fraction'/>"
    "<ROUTE fromNode='I' fromField='value_changed' toNode='X' toField='translation'/>";

} // namespace

TEST_CASE("an Inline that leaves the scene is freed with its content") {
  const std::string proto =
      "<ProtoDeclare name='P'><ProtoBody><Group/><TimeSensor DEF='T' loop='true'/>"
      "<PositionInterpolator DEF='I' key='0 1' keyValue='0 0 0 1 1 1'/>"
      "<ROUTE fromNode='T' fromField='fraction_changed' toNode='I' toField='set_fraction'/>"
      "</ProtoBody></ProtoDeclare><ProtoInstance name='P'/>";
  for (const std::string &child : {std::string("<Transform><Shape><Box/></Shape></Transform>"), kMovingChild, proto,
                                   std::string("<Transform><Inline url='leaf'/></Transform>")}) {
    CAPTURE(child);
    InlineChurn w(child);
    const auto &scene = w.session->scene();
    const auto nodes = w.session->context().sceneNodes().size();
    const auto sizes = [&] {
      return std::vector<std::size_t>{scene.expandedInlineScenes.size(), scene.nodeBaseUrls.size(),
                                      scene.deferredInlineResolvers.size(), scene.resolvedInlineRoutes.size(),
                                      scene.resolvedProtoRoutes.size(), scene.protoPeerNodes.size(),
                                      scene.expandedSources.size()};
    };
    std::vector<std::weak_ptr<X3DNode>> gone;
    std::vector<std::size_t> once;
    for (int i = 0; i < 4; ++i) {
      {
        MFNode kids{InlineChurn::make(), InlineChurn::make()};
        w.put("G", kids);
        for (const auto &kid : kids) gone.push_back(kid);
      }
      w.tick(2);
      REQUIRE(scene.expandedInlineScenes.size() >= 2);
      for (const auto &root : scene.expandedInlineScenes.at(gone.back().lock())->rootNodes) gone.push_back(root);
      w.put("G", {});
      w.tick(4);
      if (i == 0) once = sizes();
    }
    CHECK(std::ranges::all_of(gone, [](const auto &node) { return node.expired(); }));
    CHECK(sizes() == once);
    CHECK(scene.expandedInlineScenes.empty());
    CHECK(scene.protoPeerNodes.empty());
    CHECK(w.session->context().sceneNodes().size() == nodes);
    CHECK(w.session->fullSnapshot().added.empty());
  }
}

TEST_CASE("an Inline that can still return keeps its content") {
  InlineChurn w(kMovingChild);
  const auto inl = InlineChurn::make();
  w.put("G", {inl});
  w.tick(2);
  REQUIRE(w.loads == 1);
  const auto child = w.session->scene().expandedInlineScenes.at(inl);
  const auto &moving = dynamic_cast<const x3d::nodes::Transform &>(*child->resolve("X"));
  // Held outside the scene, then put back.
  w.put("G", {});
  w.tick(5);
  CHECK(w.session->fullSnapshot().added.empty());
  w.put("H", {inl});
  w.tick();
  const float before = moving.getTranslation().x;
  w.tick(3);
  CHECK(moving.getTranslation().x != before);
  // Moved between two parents in one tick.
  w.put("H", {});
  w.put("G", {inl});
  w.tick(3);
  CHECK(w.session->fullSnapshot().added.size() == 1);
  // Placed twice, removed once.
  w.put("H", {inl});
  w.put("G", {});
  w.tick(3);
  CHECK(w.session->fullSnapshot().added.size() == 1);
  CHECK(w.loads == 1);
  CHECK(w.session->scene().expandedInlineScenes.at(inl) == child);
}

TEST_CASE("content of a removed Inline that the scene still uses stays") {
  InlineChurn w(kMovingChild);
  {
    const auto inl = InlineChurn::make();
    w.put("G", {inl});
    w.tick(2);
    w.put("H", {w.session->scene().expandedInlineScenes.at(inl)->resolve("X")});
  }
  w.put("G", {});
  w.tick(5);
  CHECK(w.session->fullSnapshot().added.size() == 1);
  CHECK(w.session->scene().expandedInlineScenes.size() == 1);
  w.put("H", {});
  w.tick(4);
  CHECK(w.session->fullSnapshot().added.empty());
  CHECK(w.session->scene().expandedInlineScenes.empty());
}

namespace {

/// A Shape whose geometry is an InlineGeometry of `url`.
SFNode inlineGeometryShape(const std::string &url = "child") {
  auto geometry = std::make_shared<x3d::nodes::InlineGeometry>();
  geometry->setUrl({url});
  auto shape = std::make_shared<x3d::nodes::Shape>();
  shape->setGeometry(geometry);
  return shape;
}

} // namespace

TEST_CASE("an InlineGeometry that leaves the scene is freed with its geometry") {
  // The document names its geometry once, by USE, from a Script and from a ROUTE.
  for (const std::string child :
       {"<Shape><Box/></Shape>",
        "<Shape><Box DEF='B'/></Shape><Transform><Shape><Box USE='B'/></Shape></Transform>",
        "<Shape><IndexedFaceSet DEF='B' coordIndex='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>"
        "<Script DEF='S' directOutput='true'><field name='n' type='SFNode' accessType='inputOutput'><IndexedFaceSet USE='B'/></field>"
        "<field name='out' type='MFInt32' accessType='outputOnly'/></Script>"
        "<ROUTE fromNode='S' fromField='out' toNode='B' toField='set_coordIndex'/>"}) {
    CAPTURE(child);
    InlineChurn w(child);
    const auto &scene = w.session->scene();
    const auto nodes = w.session->context().sceneNodes().size();
    const auto baseUrls = scene.nodeBaseUrls.size();
    std::vector<std::weak_ptr<X3DNode>> gone;
    const auto place = [&](const char *group) {
      const auto shape = inlineGeometryShape();
      gone.push_back(shape);
      gone.push_back(std::dynamic_pointer_cast<x3d::nodes::Shape>(shape)->getGeometry());
      w.put(group, {shape});
    };
    for (int i = 0; i < 80; ++i) {
      place("G");
      place("H");
      w.tick(2);
      REQUIRE(scene.expandedInlines.size() == 2);
      for (const auto &[geometry, original] : scene.expandedInlines) {
        gone.push_back(w.session->context().sceneNodeRef(geometry));
        for (const auto &root : scene.expandedInlineScenes.at(original)->rootNodes) gone.push_back(root);
      }
      w.put("G", {});
      w.put("H", {});
      w.tick(4);
    }
    // The values of a dead Script's fields go when the author-field store is next swept.
    CHECK(std::all_of(gone.begin(), gone.begin() + 100, [](const auto &node) { return node.expired(); }));
    CHECK(scene.expandedInlines.empty());
    CHECK(scene.expandedInlineScenes.empty());
    CHECK(scene.nodeBaseUrls.size() < baseUrls + 100);
    CHECK(scene.resolvedInlineRoutes.empty());
    CHECK(w.session->context().sceneNodes().size() == nodes);
    CHECK(w.session->fullSnapshot().added.empty());
  }
}

TEST_CASE("an InlineGeometry that can still return keeps its geometry") {
  InlineChurn w("<Shape><Box/></Shape>");
  auto shape = std::dynamic_pointer_cast<x3d::nodes::Shape>(inlineGeometryShape());
  const auto original = std::dynamic_pointer_cast<x3d::nodes::InlineGeometry>(shape->getGeometry());
  w.put("G", {shape});
  w.tick(2);
  auto geometry = shape->getGeometry();
  REQUIRE(geometry != original);
  // The Shape is held outside the scene, then put back.
  w.put("G", {});
  w.tick(5);
  w.put("H", {shape});
  w.tick(2);
  CHECK(shape->getGeometry() == geometry);
  CHECK(w.session->fullSnapshot().added.size() == 1);
  // Only the geometry is held, then given to another Shape.
  w.put("H", {});
  shape->setGeometry(nullptr);
  w.tick(5);
  auto other = std::make_shared<x3d::nodes::Shape>();
  other->setGeometry(geometry);
  w.put("G", {other});
  w.tick(2);
  CHECK(w.loads == 1);
  CHECK(w.session->fullSnapshot().added.size() == 1);
  CHECK(w.session->scene().expandedInlines.at(geometry.get()) == original);
}

TEST_CASE("a url change on an InlineGeometry whose Shape is gone is safe") {
  InlineChurn w("<Shape><Box/></Shape>");
  std::weak_ptr<X3DNode> gone;
  {
    auto shape = std::dynamic_pointer_cast<x3d::nodes::Shape>(inlineGeometryShape());
    const auto original = std::dynamic_pointer_cast<x3d::nodes::InlineGeometry>(shape->getGeometry());
    gone = original;
    w.put("G", {shape});
    w.tick(2);
    shape.reset();
    w.put("G", {});
    w.tick(3);
    original->setUrl({"other"});
    w.tick(3);
    CHECK(w.session->scene().expandedInlines.empty());
  }
  w.tick(3);
  CHECK(gone.expired());
  CHECK(w.session->fullSnapshot().added.empty());
}

TEST_CASE("an Inline removed while its load is pending leaves nothing behind") {
  InlineChurn w(kMovingChild);
  w.ready = false;
  std::weak_ptr<X3DNode> gone;
  {
    const auto inl = InlineChurn::make();
    gone = inl;
    w.put("G", {inl});
  }
  w.tick(2);
  CHECK(w.session->scene().pendingInlines.size() == 1);
  w.put("G", {});
  w.tick(2);
  w.ready = true;
  w.tick(2);
  CHECK(gone.expired());
  CHECK(w.loads == 0);
  CHECK(w.session->scene().pendingInlines.empty());
}

TEST_SUITE_END();
