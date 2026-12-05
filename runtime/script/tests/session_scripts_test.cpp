// SessionOptions::scripts: a session runs its Scripts, those an Inline brings
// in later, and Script urls its asset resolver answers Pending at first.
#include "AssetDocumentResolvers.hpp"
#include "EcmaScriptBackend.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace x3d;
using namespace x3d::runtime;

namespace {

std::string scene(const std::string &body) {
  return "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
}

const std::string kMover =
    "<Transform DEF='T'/>"
    "<Script DEF='S' url='\"ecmascript:"
    " function initialize() { out = new SFVec3f(1, 2, 3); }\"'>"
    "<field name='out' type='SFVec3f' accessType='outputOnly'/></Script>"
    "<ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>";

core::SFVec3f translation(RuntimeSession &session, const std::string &def) {
  auto *t =
      dynamic_cast<nodes::Transform *>(session.scene().resolve(def).get());
  REQUIRE(t);
  return t->getTranslation();
}

ScriptOptions ecmascript() {
  ScriptOptions options;
  options.engines.push_back(std::make_shared<EcmaScriptBackend>());
  options.sceneFactory = codec::makeStringSceneFactory();
  return options;
}

// Serves documents and Script sources by URL; absent URLs answer Pending.
struct Host {
  std::map<std::string, std::string> files;
  std::vector<std::pair<std::string, std::string>> scriptAsks; // url, base
  extract::AssetResolverWithBase withBase() {
    return [this](const std::string &url, extract::AssetKind kind,
                  const std::string &base) {
      if (kind == extract::AssetKind::Script)
        scriptAsks.emplace_back(url, base);
      return resolver()(base + "/" + url, kind);
    };
  }
  extract::AssetResolver resolver() {
    return [this](const std::string &url, extract::AssetKind) {
      const auto it = files.find(url);
      if (it == files.end())
        return extract::AssetResult::makePending();
      return extract::AssetResult::makeReady(
          {it->second.begin(), it->second.end()});
    };
  }
};

} // namespace

TEST_CASE("session scripts: no engine leaves Scripts inert") {
  auto session = RuntimeSession::create(codec::parseDocument(scene(kMover)));
  CHECK(session->scripts() == nullptr);
  session->tick(0);
  CHECK(translation(*session, "T").x == 0);
}

TEST_CASE(
    "session scripts: an engine runs the scene's Scripts and their ROUTEs") {
  SessionOptions options;
  options.scripts = ecmascript();
  auto session =
      RuntimeSession::create(codec::parseDocument(scene(kMover)), options);
  REQUIRE(session->scripts() != nullptr);
  session->tick(0);
  const auto t = translation(*session, "T");
  CHECK(t.x == 1);
  CHECK(t.y == 2);
  CHECK(t.z == 3);
}

TEST_CASE(
    "session scripts: createX3DFromString uses the supplied scene factory") {
  const std::string body =
      "<Transform DEF='T'/>"
      "<Script DEF='S'>"
      "<field name='out' type='SFVec3f' "
      "accessType='outputOnly'/><![CDATA[ecmascript:"
      " function initialize() { var n = "
      "Browser.createX3DFromString('<Shape/><Group/>');"
      " out = new SFVec3f(n.length, 0, 0); }]]></Script>"
      "<ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>";
  SessionOptions options;
  options.scripts = ecmascript();
  auto session =
      RuntimeSession::create(codec::parseDocument(scene(body)), options);
  session->tick(0);
  CHECK(translation(*session, "T").x == 2);
}

TEST_CASE("session scripts: a Script url fetched Pending runs once its bytes "
          "arrive") {
  Host host;
  const std::string body =
      "<Transform DEF='T'/>"
      "<Script DEF='S' url='\"mover.js\"'>"
      "<field name='out' type='SFVec3f' accessType='outputOnly'/></Script>"
      "<ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>";
  SessionOptions options;
  options.scripts = ecmascript();
  options.assetResolverWithBase = host.withBase();
  options.baseUrl = "https://example.test";
  auto session =
      RuntimeSession::create(codec::parseDocument(scene(body)), options);
  session->tick(0);
  CHECK(translation(*session, "T").x == 0);
  REQUIRE(!host.scriptAsks.empty());
  CHECK(host.scriptAsks.front() == std::pair<std::string, std::string>{
                                       "mover.js", "https://example.test"});
  host.files["https://example.test/mover.js"] =
      "function initialize() { out = new SFVec3f(4, 5, 6); }";
  session->tick(0.1);
  CHECK(translation(*session, "T").x == 4);
}

TEST_CASE("session scripts: a Script inside a late Inline runs and fetches "
          "from its own directory") {
  Host host;
  const auto loaders = codec::assetResolversFrom(host.resolver());
  auto loaded = codec::loadDocument(
      scene("<Inline DEF='I' url='\"sub/child.x3d\"'/>"), codec::Encoding::XML,
      "https://example.test", loaders.proto, loaders.inlineScene);
  REQUIRE(loaded.ok());
  SessionOptions options;
  options.scripts = ecmascript();
  options.assetResolverWithBase = host.withBase();
  options.inlineResolver = loaders.inlineScene;
  options.baseUrl = "https://example.test";
  auto session = RuntimeSession::create(std::move(loaded.document), options);
  session->tick(0);
  host.files["https://example.test/sub/child.x3d"] = scene(
      "<Transform DEF='T'/><Script DEF='S' url='\"mover.js\"'>"
      "<field name='out' type='SFVec3f' accessType='outputOnly'/></Script>"
      "<ROUTE fromNode='S' fromField='out' toNode='T' toField='translation'/>");
  host.files["https://example.test/sub/mover.js"] =
      "function initialize() { out = new SFVec3f(1, 2, 3); }";
  session->tick(0.1);
  session->tick(0.2);
  bool moved = false;
  detail::forEachNode(session->scene(), [&](nodes::X3DNode *n) {
    if (auto *t = dynamic_cast<nodes::Transform *>(n))
      moved |= t->getTranslation().x == 1 && t->getTranslation().y == 2;
  });
  CHECK(moved);
  CHECK(std::find(host.scriptAsks.begin(), host.scriptAsks.end(),
                  std::pair<std::string, std::string>{
                      "mover.js", "https://example.test/sub"}) !=
        host.scriptAsks.end());
}
