// What a GeoLOD's URL tiles bring into a running scene, and what goes with them.
#include "AssetDocumentResolvers.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "X3DSystem.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/nodes/Transform.hpp"

#include <algorithm>
#include <any>
#include <map>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {

std::string document(const std::string &scene, const std::string &head = "") {
  return "<X3D profile='Full' version='4.0'><head>" + head + "</head><Scene>" + scene + "</Scene></X3D>";
}

// A scene with a viewer at z = 30 and the files that its GeoLODs name.
struct Terrain {
  std::map<std::string, std::string> files;
  int loads = 0;
  std::unique_ptr<RuntimeSession> session;
  double now = 0;

  Terrain(std::map<std::string, std::string> tiles, const std::string &scene) : files(std::move(tiles)) {
    SessionOptions options;
    options.inlineResolver = x3d::codec::assetResolversFrom([this](const std::string &url, AssetKind) {
      const auto file = files.find(url.substr(url.rfind('/') + 1));
      if (file == files.end()) return AssetResult::makeFailed();
      ++loads;
      return AssetResult::makeReady({file->second.begin(), file->second.end()});
    }).inlineScene;
    session = RuntimeSession::create(
        x3d::codec::parseDocument(document("<Viewpoint DEF='Eye' position='0 0 30'/>" + scene)), std::move(options));
    tick();
  }
  void tick(double step = 1) { session->tick(now += step); }
  void view(float z) {
    REQUIRE(session->context().writeField(node("Eye").get(), "position", SFVec3f{0, 0, z}) == FieldWriteResult::Ok);
    tick();
    tick();
  }
  std::shared_ptr<X3DNode> node(const char *def) const { return session->scene().resolve(def); }
  const x3d::nodes::GeoLOD &lod(const char *def = "Lod") const {
    return dynamic_cast<const x3d::nodes::GeoLOD &>(*node(def));
  }
  // The first node with this DEF that is in the scene now.
  const X3DNode *live(const std::string &def) const {
    for (const auto *n : session->context().sceneNodes())
      if (n->getDEF() == def) return n;
    return nullptr;
  }
  std::vector<float> xs() const {
    std::vector<float> out;
    for (auto id : session->fullSnapshot().added)
      out.push_back(session->extractor().item(id).worldTransform.m[12]);
    std::sort(out.begin(), out.end());
    return out;
  }
};

const std::string kClock =
    "<TimeSensor DEF='Clock' loop='true' cycleInterval='10'/>"
    "<PositionInterpolator DEF='Move' key='0 1' keyValue='0 0 0 10 0 0'/>"
    "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Move' toField='set_fraction'/>"
    "<ROUTE fromNode='Move' fromField='value_changed' toNode='Slide' toField='set_translation'/>";
const std::string kSlide = "<Transform DEF='Slide'><Shape><Box/></Shape></Transform>";

float slideX(const X3DNode &node) {
  return dynamic_cast<const x3d::nodes::Transform &>(node).getTranslation().x;
}

} // namespace

TEST_SUITE_BEGIN("geo_lod_tiles");

TEST_CASE("a GeoLOD tile is placed by the UNIT statements of its own file") {
  Terrain world({{"tile.x3d", document("<Transform translation='300 0 0'><Shape><Box/></Shape></Transform>",
                                       "<unit category='length' name='cm' conversionFactor='0.01'/>")}},
                "<GeoLOD DEF='Lod' geoSystem='\"GC\"' rootUrl='\"tile.x3d\"'/>");
  CHECK(world.xs() == std::vector<float>{3});
}

TEST_CASE("a GeoLOD tile that names itself stops with a warning") {
  Terrain world({{"loop.x3d", document("<Shape><Box/></Shape><GeoLOD geoSystem='\"GC\"' rootUrl='\"loop.x3d\"'/>")}},
                "<GeoLOD DEF='Lod' geoSystem='\"GC\"' rootUrl='\"loop.x3d\"'/>");
  for (int i = 0; i < 8; ++i) world.tick();
  CHECK(world.loads == 1);
  CHECK(world.xs().size() == 1);
  const auto &warnings = world.session->document().inlineWarnings;
  REQUIRE(warnings.size() == 1);
  CHECK(warnings[0].resource.reason == ResourceDiagnostic::Reason::Cycle);
  CHECK(warnings[0].resource.nodeType == "GeoLOD");
}

TEST_CASE("a nested Inline of a GeoLOD tile cannot load the tile again") {
  Terrain world({{"loop.x3d", document("<Shape><Box/></Shape><Inline DEF='Again' load='false' url='\"loop.x3d\"'/>")}},
                "<GeoLOD DEF='Lod' geoSystem='\"GC\"' rootUrl='\"loop.x3d\"'/>");
  auto *again = const_cast<X3DNode *>(world.live("Again"));
  REQUIRE(again);
  world.session->context().postEvent(again, "load", true);
  for (int i = 0; i < 4; ++i) world.tick();
  CHECK(world.loads == 1);
  CHECK(world.xs().size() == 1);
}

TEST_CASE("a GeoLOD without a root shows nothing out of range") {
  Terrain world({{"tile.x3d", document("<Shape><Box/></Shape>")}},
                "<GeoLOD DEF='Lod' geoSystem='\"GC\"' range='10' child1Url='\"tile.x3d\"'/>");
  CHECK(world.xs().empty());
  world.view(2);
  CHECK(world.xs().size() == 1);
  world.view(30);
  CHECK(world.xs().empty());
  CHECK(world.lod().getChildren().empty());
  CHECK(world.lod().getLevel_changed() == 0);
}

TEST_CASE("the hidden nodes of a PROTO in a GeoLOD tile run while the tile is displayed") {
  const auto tile = document("<ProtoDeclare name='P'><ProtoBody>" + kSlide + kClock +
                             "</ProtoBody></ProtoDeclare><Transform DEF='Holder'><ProtoInstance name='P'/></Transform>");
  Terrain world({{"root.x3d", tile}, {"near.x3d", document("<Shape><Sphere/></Shape>")}},
                "<Group DEF='G'><GeoLOD DEF='Lod' geoSystem='\"GC\"' range='10' rootUrl='\"root.x3d\"' "
                "child1Url='\"near.x3d\"'/></Group>");
  auto &ctx = world.session->context();
  const auto &peers = world.session->scene().protoPeerNodes;
  const auto running = [&] {
    const auto before = world.xs();
    world.tick();
    return world.xs() != before;
  };
  CHECK(running());
  CHECK(peers.size() == 2);
  world.view(2);
  CHECK(peers.empty()); // the root tile waits outside the scene
  world.view(30);
  CHECK(peers.size() == 2);
  CHECK(running());

  // The GeoLOD leaves with all of it, and loads its tiles again on return.
  const auto lod = world.node("Lod");
  const auto edit = [&](const char *field) {
    REQUIRE(ctx.postEvent(world.node("G").get(), field, MFNode{lod}) == FieldWriteResult::Ok);
    world.tick();
    world.tick();
  };
  edit("removeChildren");
  CHECK(world.xs().empty());
  CHECK(peers.empty());
  CHECK(world.session->scene().resolvedInlineRoutes.empty());
  CHECK(ctx.sceneNodes().size() == 2);
  edit("addChildren");
  CHECK(peers.size() == 2);
  CHECK(running());
}

TEST_CASE("rootNode content that the scene uses elsewhere lives on behind the tiles") {
  Terrain world({{"near.x3d", document("<Shape><Sphere/></Shape>")}},
                "<Transform translation='0 5 0'><Transform DEF='Slide'><Shape><Box/></Shape></Transform></Transform>" + kClock +
                "<GeoLOD DEF='Lod' geoSystem='\"GC\"' range='10' child1Url='\"near.x3d\"'>"
                "<Group containerField='rootNode'><Transform USE='Slide'/></Group></GeoLOD>");
  world.view(2);
  REQUIRE(world.lod().getLevel_changed() == 1);
  const auto before = slideX(*world.node("Slide"));
  world.tick();
  CHECK(slideX(*world.node("Slide")) != before);
}

TEST_CASE("each node of a GeoLOD is attached once and detached once") {
  struct Count : System {
    void attach(X3DNode *node, X3DExecutionContext &) override { ++live[node]; }
    void detach(X3DNode *node, X3DExecutionContext &) override { --live[node]; }
    std::map<const X3DNode *, int> live;
  };
  Terrain world({{"near.x3d", document("<Shape><InlineGeometry url='\"far.x3d\"'/></Shape>")}},
                "<GeoLOD DEF='Lod' geoSystem='\"GC\"' range='10' child1Url='\"near.x3d\"'>"
                "<Group containerField='rootNode'><Shape><Box/></Shape></Group></GeoLOD>");
  auto &ctx = world.session->context();
  const auto count = std::make_shared<Count>();
  ctx.addSystem(count);
  for (const auto *node : ctx.sceneNodes()) count->live[node] = 1;
  const auto steady = ctx.sceneNodes().size();
  for (int round = 0; round < 3; ++round) {
    world.files.erase("far.x3d");
    world.view(2);
    world.view(30);
    CHECK(ctx.sceneNodes().size() == steady);
    std::size_t attached = 0;
    for (const auto &[node, n] : count->live) {
      CHECK((n == 0 || n == 1));
      attached += n;
    }
    CHECK(attached == steady);
  }
}

TEST_SUITE_END();
