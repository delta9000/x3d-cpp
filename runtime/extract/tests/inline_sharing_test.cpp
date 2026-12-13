// inline_sharing_test.cpp — §9.4.2 Inline and §9.4.3 LoadSensor when one Inline
// stands in several places (USE), and loads that are not loads:
//   * a USEd Inline loads once and every place shows that content;
//   * a reload reaches every LoadSensor watching it;
//   * an Inline in a LoadSensor's children is drawn only where the scene puts it;
//   * a url set while load is FALSE, and unloading, begin no load, so a
//     LoadSensor sends nothing.
#include "RuntimeSessionDecl.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/LoadSensor.hpp"
#include "x3d/nodes/Transform.hpp"

#include "doctest/doctest.h"

#include <memory>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

namespace {

struct Rig {
  std::shared_ptr<int> loads = std::make_shared<int>(0);
  std::unique_ptr<RuntimeSession> session;

  explicit Rig(const std::string &body) {
    SessionOptions opts;
    // "ok" and "other" load an empty scene; any other url fails.
    opts.inlineResolver = [loads = loads](const std::vector<std::string> &urls,
                                          const std::string &) -> std::shared_ptr<Scene> {
      if (urls.empty() || (urls.front() != "ok" && urls.front() != "other")) return nullptr;
      ++*loads;
      auto doc = x3d::codec::parseDocument(
          "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>",
          x3d::codec::Encoding::XML);
      return std::make_shared<Scene>(std::move(doc.scene));
    };
    opts.assetResolver = [](const std::string &, AssetKind) { return AssetResult{}; };
    session = RuntimeSession::create(
        x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body +
                                      "</Scene></X3D>",
                                  x3d::codec::Encoding::XML),
        std::move(opts));
  }
  X3DNode *node(const std::string &def) {
    auto n = session->document().scene.resolve(def);
    REQUIRE(n);
    return n.get();
  }
  x3d::nodes::LoadSensor &sensor(const std::string &def) {
    return dynamic_cast<x3d::nodes::LoadSensor &>(*node(def));
  }
  std::shared_ptr<X3DNode> onlyChild(const std::string &def) {
    const auto &kids = dynamic_cast<x3d::nodes::Transform &>(*node(def)).getChildren();
    REQUIRE(kids.size() == 1);
    return kids.front();
  }
  void tick(double t) { session->tick(t); }
};

} // namespace

TEST_CASE("A USEd Inline loads once, and its reload reaches every LoadSensor on it") {
  Rig rig("<Transform DEF='A'><Inline DEF='I' url='\"ok\"'/></Transform>"
          "<Transform DEF='B'><Inline USE='I'/></Transform>"
          "<LoadSensor DEF='S1'><Inline USE='I'/></LoadSensor>"
          "<LoadSensor DEF='S2'><Inline USE='I'/></LoadSensor>");
  for (int k = 0; k < 4; ++k) rig.tick(k * 0.25);
  CHECK(*rig.loads == 1);
  CHECK(rig.onlyChild("A") == rig.onlyChild("B"));
  for (const char *s : {"S1", "S2"}) {
    CAPTURE(s);
    CHECK(rig.sensor(s).getIsLoaded());
  }
  const double first = rig.sensor("S1").getLoadTime();

  rig.session->context().postEvent(rig.node("I"), "url", std::any(MFString{"other"}));
  for (int k = 4; k < 8; ++k) rig.tick(k * 0.25);
  CHECK(*rig.loads == 2);
  CHECK(rig.onlyChild("A") == rig.onlyChild("B"));
  for (const char *s : {"S1", "S2"}) {
    CAPTURE(s);
    CHECK(rig.sensor(s).getIsLoaded());
    CHECK(rig.sensor(s).getLoadTime() > first);
  }
}

TEST_CASE("An Inline a LoadSensor watches is drawn once, where the scene places it") {
  Rig rig("<Transform DEF='A'><Inline DEF='I' url='\"ok\"'/></Transform>"
          "<LoadSensor DEF='S'><Inline USE='I'/></LoadSensor>");
  rig.tick(0.0);
  rig.session->fullSnapshot();
  CHECK(rig.session->extractor().itemCount() == 1);
  rig.session->context().postEvent(rig.node("I"), "url", std::any(MFString{"other"}));
  rig.tick(0.25);
  rig.session->fullSnapshot();
  CHECK(rig.session->extractor().itemCount() == 1);
}

TEST_CASE("A url set while load is FALSE, and an unload, start no LoadSensor report") {
  Rig rig("<Inline DEF='Bad' url='\"missing\"'/>"
          "<Inline DEF='Idle' url='\"ok\"' load='false'/>"
          "<Inline DEF='Live' url='\"ok\"'/>"
          "<LoadSensor DEF='S'><Inline USE='Bad'/><Inline USE='Idle'/></LoadSensor>"
          "<LoadSensor DEF='T'><Inline USE='Bad'/><Inline USE='Live'/></LoadSensor>");
  for (int k = 0; k < 4; ++k) rig.tick(k * 0.25);
  REQUIRE_FALSE(rig.sensor("S").getIsLoaded());
  REQUIRE_FALSE(rig.sensor("T").getIsLoaded());
  int reports = 0;
  for (const char *def : {"S", "T"})
    rig.session->context().observe(rig.node(def), "isActive",
                                   [&](const X3DExecutionContext::FieldEvent &) { ++reports; });
  rig.session->context().postEvent(rig.node("Idle"), "url", std::any(MFString{"other"}));
  for (int k = 4; k < 8; ++k) rig.tick(k * 0.25);
  rig.session->context().postEvent(rig.node("Live"), "load", std::any(false));
  for (int k = 8; k < 12; ++k) rig.tick(k * 0.25);
  CHECK(reports == 0);
  CHECK(*rig.loads == 1);
}
