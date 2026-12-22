// Which node fields place what they hold, as every scene walk sees them. Each
// row puts one box, light, LocalFog and ProximitySensor behind a field and
// asserts where the feed, light collection, picking, collision, sensors and
// the transform index find them. A walk that reads a field differently from
// the others fails here.
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace scene_edge {
namespace {

using Places = std::vector<int>;

std::string document(const std::string &body) {
  return "<X3D version='4.0' profile='Full'><Scene>" + body + "</Scene></X3D>";
}

std::string at(int x, const std::string &body) {
  return "<Transform translation='" + std::to_string(x) + " 0 0'>" + body + "</Transform>";
}

const std::string kShape = "<Shape><Box/></Shape>";
const std::string kContent = "<DirectionalLight global='true' intensity='0.5'/><LocalFog visibilityRange='10'/>"
                             "<ProximitySensor size='2 2 2'/>" + kShape;
const std::string kInline = "<Inline DEF='N' url='\"content.x3d\"'/>";

std::unique_ptr<RuntimeSession> load(const std::string &body) {
  SessionOptions options;
  options.inlineResolver = [](const auto &, const auto &) {
    auto child = x3d::codec::parseDocument(document(kContent));
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(document(body)), std::move(options));
  for (int i = 0; i < 3; ++i) session->tick(i);
  return session;
}

std::string text(const Places &places) {
  std::string out;
  for (int x : places) out += std::to_string(x) + " ";
  return out;
}

struct Seen {
  Places items, picks, collisions, sensors;
  std::size_t lights = 0, fogged = 0;
};

// Every row places content at multiples of 5 on the x axis.
Seen look(RuntimeSession &session) {
  Seen seen;
  auto &ctx = session.context();
  for (const RenderItemId id : session.fullSnapshot().added) {
    seen.items.push_back(static_cast<int>(session.extractor().item(id).worldTransform.m[12]));
    seen.fogged += session.extractor().item(id).localFog >= 0;
  }
  std::sort(seen.items.begin(), seen.items.end());
  for (const auto &light : session.extractor().lights()) seen.lights += light.intensity == 0.5f;
  double now = 3;
  for (int x = -10; x <= 10; x += 5) {
    const Ray ray{{static_cast<float>(x), 0, 50}, {0, 0, -1}};
    seen.picks.insert(seen.picks.end(), session.pickAll(ray).hits.size(), x);
    if (ctx.collide(ray, 100).hit) seen.collisions.push_back(x);
    ctx.setViewerWorldPose(Mat4::translation({static_cast<float>(x), 0, 0}));
    session.tick(now++);
    for (const auto *node : ctx.sceneNodes())
      if (node->nodeTypeName() == "ProximitySensor")
        for (const auto &field : node->fields())
          if (field.x3dName == "isActive" && std::any_cast<bool>(field.get(*node)))
            seen.sensors.push_back(x);
  }
  return seen;
}

void expect(const std::string &body, const Places &places) {
  CAPTURE(body);
  const auto session = load(body);
  const Seen seen = look(*session);
  CHECK(text(seen.items) == text(places));
  CHECK(seen.lights == places.size());
  CHECK(seen.fogged == places.size());
  CHECK(text(seen.picks) == text(places));
  CHECK(text(seen.collisions) == text(places));
  CHECK(text(seen.sensors) == text(places));
  // A node with several placements has the frame of the first in the document.
  if (const auto named = session->scene().resolve("N"); named && places.size() == 1)
    CHECK(static_cast<int>(session->context().worldTransform(named.get()).m[12]) == places.front());
}

} // namespace

TEST_SUITE_BEGIN("scene_edges");

TEST_CASE("scene edges: grouping children and Inline content are placed") {
  expect(at(5, kContent), {5});
  expect(at(5, kInline), {5});
  expect(at(5, "<Group DEF='N'>" + kContent + "</Group>") + at(-5, "<Group USE='N'/>"), {-5, 5});
}

TEST_CASE("scene edges: an authored GeoLOD root is placed") {
  expect(at(5, "<GeoLOD geoSystem='GC' range='1'><Group containerField='rootNode'>" + kContent + "</Group></GeoLOD>"), {5});
}

TEST_CASE("scene edges: a loaded GeoLOD root tile is placed" * doctest::should_fail()) {
  expect(at(5, "<GeoLOD geoSystem='GC' range='1' rootUrl='\"tile.x3d\"'/>"), {5});
}

TEST_CASE("scene edges: loaded GeoLOD child tiles replace the authored root" * doctest::should_fail()) {
  expect("<GeoLOD geoSystem='GC' range='1000000' child1Url='\"tile.x3d\"'><Transform translation='10 0 0' containerField='rootNode'>" +
         kContent + "</Transform></GeoLOD>", {0});
}

TEST_CASE("scene edges: a pick target is placed where the scene puts it" * doctest::should_fail()) {
  const std::string named = "<Group DEF='N'>" + kContent + "</Group>";
  const std::string sensor = "<PointPickSensor><Group USE='N' containerField='pickTarget'/></PointPickSensor>";
  expect(at(5, named) + at(-5, sensor), {5});
  expect(at(-5, "<PointPickSensor><Group DEF='N' containerField='pickTarget'>" + kContent +
                "</Group></PointPickSensor>") + at(5, "<Group USE='N'/>"), {5});
}

TEST_CASE("scene edges: a TransformSensor target is placed where the scene puts it" * doctest::should_fail()) {
  expect(at(5, "<Group DEF='N'>" + kContent + "</Group>") +
         at(-5, "<TransformSensor><Group USE='N' containerField='targetObject'/></TransformSensor>"), {5});
}

TEST_CASE("scene edges: an Inline watched by a LoadSensor is placed where the scene puts it" * doctest::should_fail()) {
  expect(at(5, kInline) + at(-5, "<LoadSensor><Inline USE='N' containerField='children'/></LoadSensor>"), {5});
  expect(at(-5, "<LoadSensor><Inline DEF='N' url='\"content.x3d\"' containerField='children'/></LoadSensor>") +
         at(5, "<Inline USE='N'/>"), {5});
}

TEST_CASE("scene edges: HAnimHumanoid lists name parts of the skeleton" * doctest::should_fail()) {
  expect("<HAnimHumanoid name='h' loa='1'><HAnimJoint name='humanoid_root' containerField='skeleton'>"
         "<Transform translation='5 0 0'><HAnimJoint DEF='N' name='sacroiliac'><HAnimSegment DEF='S' name='sacrum'>" +
         kContent + "</HAnimSegment></HAnimJoint></Transform></HAnimJoint>"
         "<HAnimJoint USE='N' containerField='joints'/><HAnimSegment USE='S' containerField='segments'/>"
         "</HAnimHumanoid>", {5});
}

TEST_SUITE_END();

} // namespace scene_edge
