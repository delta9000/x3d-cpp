// layer_bindings_test.cpp — §35.2.3 per-layer binding stacks, cameras and
// environment, LayerSet.activeLayer navigation, per-layer lights, viewers and
// picking. The HUD fixture is the x3d-public October 2026 test file
// (tests/fixtures/layering/hud-layers.x3d): a navigable 3D layer under a HUD
// layer, each with its own Viewpoint and NavigationInfo.
#include "Layering.hpp"
#include "PickSystem.hpp"
#include "RuntimeSessionDecl.hpp"
#include "RenderPlacement.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

namespace {

std::string readFixture(const std::string &name) {
  std::ifstream in(std::string(X3D_LAYERING_FIXTURE_DIR) + "/" + name);
  REQUIRE(in.good());
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

std::unique_ptr<RuntimeSession> hud() {
  return RuntimeSession::create(x3d::codec::parseDocument(readFixture("hud-layers.x3d")));
}

std::unique_ptr<RuntimeSession> session(const std::string &scene) {
  return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + scene + "</Scene></X3D>"));
}

const X3DNode *def(RuntimeSession &s, const std::string &name) {
  auto n = s.scene().resolve(name);
  REQUIRE(n);
  return n.get();
}

SFVec3f eyeOf(const Mat4 &view) { return view.inverse().transformPoint(SFVec3f{0, 0, 0}); }

bool isBound(const X3DNode *n) {
  for (const auto &f : n->fields())
    if (f.x3dName == "isBound") return std::any_cast<SFBool>(f.get(*n));
  return false;
}

// Live item DEFs (Shape DEF, else the DEF of the nearest DEF'd ancestor).
std::vector<std::pair<std::string, int>> liveItems(RuntimeSession &s) {
  std::vector<std::pair<std::string, int>> out;
  auto &ex = s.extractor();
  for (RenderItemId id : ex.fullSnapshot().added) {
    const RenderItem &it = ex.item(id);
    std::string name;
    for (auto n = it.path.rbegin(); n != it.path.rend() && name.empty(); ++n) name = (*n)->getDEF();
    out.emplace_back(name, it.layer);
  }
  return out;
}

} // namespace

TEST_CASE("HUD fixture: each layer binds its own Viewpoint and NavigationInfo") {
  auto s = hud();
  auto &ctx = s->context();
  const X3DNode *layer1 = def(*s, "Layer0"); // ordinal 1 (the file's DEF names start at 0)
  const X3DNode *layer2 = def(*s, "Layer1"); // ordinal 2
  const X3DNode *mainVp = def(*s, "VP_XITE");
  const X3DNode *hudVp = def(*s, "VP_Layer1");
  const X3DNode *rootVp = def(*s, "Viewpoint");

  // activeLayer='1' selects the first layer for navigation.
  CHECK(ctx.activeLayer() == layer1);
  CHECK(ctx.layerOf(mainVp) == layer1);
  CHECK(ctx.layerOf(hudVp) == layer2);
  CHECK(ctx.layerOf(rootVp) == nullptr);

  // Three layers, three independent Viewpoint stacks, each top bound.
  CHECK(ctx.boundViewpoint() == mainVp);
  CHECK(ctx.boundViewpoint(layer1) == mainVp);
  CHECK(ctx.boundViewpoint(layer2) == hudVp);
  CHECK(ctx.boundViewpoint(nullptr) == rootVp);
  CHECK(isBound(mainVp));
  CHECK(isBound(hudVp));
  CHECK(isBound(rootVp));

  // NavigationInfo per layer: EXAMINE in the 3D layer, NONE in the HUD.
  auto types = [](const X3DNode *nav) {
    for (const auto &f : nav->fields())
      if (f.x3dName == "type") return std::any_cast<MFString>(f.get(*nav));
    return MFString{};
  };
  REQUIRE(ctx.boundNavigationInfo() != nullptr);
  CHECK(types(ctx.boundNavigationInfo()).front() == "EXAMINE");
  REQUIRE(ctx.boundNavigationInfo(layer2) != nullptr);
  CHECK(types(ctx.boundNavigationInfo(layer2)).front() == "NONE");
  CHECK(ctx.boundNavigationInfo(layer1) == ctx.boundNavigationInfo());
  CHECK(ctx.boundNavigationInfo(nullptr) != ctx.boundNavigationInfo());
}

TEST_CASE("HUD fixture: the render feed has two layers with their own cameras") {
  auto s = hud();
  auto &ex = s->extractor();
  const X3DNode *layer1 = def(*s, "Layer0");
  const X3DNode *layer2 = def(*s, "Layer1");

  // order='1 2': layer 0 (the fallback content outside the LayerSet) is not drawn.
  const auto items = liveItems(*s);
  for (const auto &[name, layer] : items) {
    CHECK(name != "BoxGeom2");
    CHECK(name != "TextFollower");
    CHECK(layer != 0);
  }
  bool box = false;
  for (const auto &[name, layer] : items)
    if (name == "BoxGeom") box = layer == 1;
  CHECK(box);

  const auto layers = ex.layers();
  REQUIRE(layers.size() == 2);
  CHECK(layers[0].node == layer1);
  CHECK(layers[0].ordinal == 1);
  CHECK(layers[0].active);
  CHECK(layers[1].node == layer2);
  CHECK(layers[1].ordinal == 2);
  CHECK(!layers[1].active);
  // Both viewpoints sit at 0 0 8.
  CHECK(eyeOf(layers[0].camera.viewMatrix).z == doctest::Approx(8));
  CHECK(eyeOf(layers[1].camera.viewMatrix).z == doctest::Approx(8));
  // The 3D layer binds its Background; the HUD binds none and stays see-through.
  REQUIRE(layers[0].background.skyColor.size() == 1);
  CHECK(layers[0].background.skyColor[0].b == doctest::Approx(0.15f));
  CHECK(layers[1].background.skyColor.empty());
  CHECK(layers[0].headlight);
  CHECK(layers[1].headlight);
  CHECK(layers[1].navigationInfo == s->context().boundNavigationInfo(layer2));
}

TEST_CASE("HUD fixture: navigation moves the active layer's camera, not the HUD's") {
  auto s = hud();
  auto &ctx = s->context();
  auto &ex = s->extractor();
  const X3DNode *layer2 = def(*s, "Layer1");

  // The host viewer pose (a head-mounted display or the host's own navigation)
  // steers the navigation layer only.
  ctx.setViewerWorldPose(Mat4::translation(SFVec3f{5, 0, 20}));
  s->tick(1);
  const auto layers = ex.layers();
  REQUIRE(layers.size() == 2);
  CHECK(eyeOf(layers[0].camera.viewMatrix).x == doctest::Approx(5));
  CHECK(eyeOf(layers[0].camera.viewMatrix).z == doctest::Approx(20));
  CHECK(eyeOf(layers[1].camera.viewMatrix).x == doctest::Approx(0));
  CHECK(eyeOf(layers[1].camera.viewMatrix).z == doctest::Approx(8));
  CHECK(eyeOf(ex.camera().viewMatrix).z == doctest::Approx(20));
  CHECK(eyeOf(ex.camera(layer2).viewMatrix).z == doctest::Approx(8));

  // activeLayer='2' hands navigation (and the host pose) to the HUD layer.
  ctx.postEvent(const_cast<X3DNode *>(def(*s, "Layer0")), "visible", std::any(SFBool{true}));
  auto set = s->scene().rootNodes.front();
  REQUIRE(set->nodeTypeName() == "LayerSet");
  ctx.postEvent(set.get(), "activeLayer", std::any(SFInt32{2}));
  s->tick(2);
  CHECK(ctx.activeLayer() == layer2);
  CHECK(ctx.boundViewpoint() == def(*s, "VP_Layer1"));
  const auto after = ex.layers();
  REQUIRE(after.size() == 2);
  CHECK(!after[0].active);
  CHECK(after[1].active);
  CHECK(eyeOf(after[0].camera.viewMatrix).z == doctest::Approx(8));
  CHECK(eyeOf(after[1].camera.viewMatrix).z == doctest::Approx(20));
}

TEST_CASE("set_bind binds within the node's own layer") {
  auto s = session(
      "<LayerSet order='1 2' activeLayer='1'>"
      "<Layer DEF='A'><Viewpoint DEF='A1' position='0 0 1'/><Viewpoint DEF='A2' position='0 0 2'/></Layer>"
      "<Layer DEF='B'><Viewpoint DEF='B1' position='0 0 3'/><Viewpoint DEF='B2' position='0 0 4'/>"
      "<Background DEF='BG' skyColor='1 0 0'/><Fog DEF='F' visibilityRange='50'/></Layer>"
      "</LayerSet>");
  auto &ctx = s->context();
  const X3DNode *a = def(*s, "A"), *b = def(*s, "B");
  CHECK(ctx.boundViewpoint(a) == def(*s, "A1"));
  CHECK(ctx.boundViewpoint(b) == def(*s, "B1"));
  ctx.postEvent(const_cast<X3DNode *>(def(*s, "B2")), "set_bind", std::any(SFBool{true}));
  s->tick(1);
  CHECK(ctx.boundViewpoint(b) == def(*s, "B2"));
  CHECK(ctx.boundViewpoint(a) == def(*s, "A1")); // untouched
  CHECK(ctx.boundViewpoint() == def(*s, "A1"));  // navigation layer unchanged
  CHECK(isBound(def(*s, "A1")));
  CHECK(!isBound(def(*s, "B1")));
  CHECK(isBound(def(*s, "B2")));
  // Unbinding B2 restores B1 in layer B only.
  ctx.postEvent(const_cast<X3DNode *>(def(*s, "B2")), "set_bind", std::any(SFBool{false}));
  s->tick(2);
  CHECK(ctx.boundViewpoint(b) == def(*s, "B1"));
  CHECK(ctx.boundViewpoint(a) == def(*s, "A1"));

  // Background and Fog belong to layer B; layer A has none.
  CHECK(ctx.boundBackground(b) == def(*s, "BG"));
  CHECK(ctx.boundBackground(a) == nullptr);
  CHECK(ctx.boundFog(b) == def(*s, "F"));
  CHECK(ctx.boundFog() == nullptr);
  const auto layers = s->extractor().layers();
  REQUIRE(layers.size() == 2);
  CHECK(layers[0].background.skyColor.empty());
  CHECK(layers[0].fog.visibilityRange == 0.0f);
  REQUIRE(layers[1].background.skyColor.size() == 1);
  CHECK(layers[1].background.skyColor[0].r == doctest::Approx(1));
  CHECK(layers[1].fog.visibilityRange == doctest::Approx(50));
  CHECK(eyeOf(layers[1].camera.viewMatrix).z == doctest::Approx(3));
}

TEST_CASE("Background and Fog emit independent binding transitions per layer") {
  auto s = session(
      "<Background DEF='RootBackground'/><Fog DEF='RootFog'/>"
      "<LayerSet order='0 1 2' activeLayer='1'>"
      "<Layer DEF='A'><Background DEF='BackA'/><Fog DEF='FogA'/></Layer>"
      "<Layer DEF='B'><Background DEF='BackB'/><TextureBackground DEF='AltBackB'/>"
      "<Fog DEF='FogB'/><Fog DEF='AltFogB'/></Layer></LayerSet>");
  auto &ctx = s->context();
  const auto *a = def(*s, "A");
  const auto *b = def(*s, "B");
  struct Change {
    const X3DNode *node;
    bool bound;
    double time;
  };
  std::vector<Change> changes;
  for (const auto *name : {"RootBackground", "RootFog", "BackA", "FogA",
                           "BackB", "AltBackB", "FogB", "AltFogB"}) {
    ctx.observe(def(*s, name), "isBound", [&](const auto &event) {
      changes.push_back({event.node, std::any_cast<SFBool>(event.value), event.time});
    });
  }
  const auto postBind = [&](const char *name, bool bind) {
    const auto node = s->scene().resolve(name);
    REQUIRE(node);
    ctx.postEvent(node.get(), "set_bind", SFBool{bind});
  };
  const auto checkChange = [&](std::size_t index, const char *name, bool bound, double time) {
    CHECK(changes.at(index).node == def(*s, name));
    CHECK(changes.at(index).bound == bound);
    CHECK(changes.at(index).time == time);
  };
  const auto checkOtherLayers = [&] {
    CHECK(ctx.boundBackground(nullptr) == def(*s, "RootBackground"));
    CHECK(ctx.boundFog(nullptr) == def(*s, "RootFog"));
    CHECK(ctx.boundBackground() == def(*s, "BackA"));
    CHECK(ctx.boundBackground(a) == def(*s, "BackA"));
    CHECK(ctx.boundFog() == def(*s, "FogA"));
    CHECK(ctx.boundFog(a) == def(*s, "FogA"));
  };

  s->tick(0);
  checkOtherLayers();
  CHECK(ctx.boundBackground(b) == def(*s, "BackB"));
  CHECK(ctx.boundFog(b) == def(*s, "FogB"));
  changes.clear();

  postBind("AltBackB", true);
  postBind("AltFogB", true);
  s->tick(1.25);
  checkOtherLayers();
  CHECK(ctx.boundBackground(b) == def(*s, "AltBackB"));
  CHECK(ctx.boundFog(b) == def(*s, "AltFogB"));
  REQUIRE(changes.size() == 4);
  checkChange(0, "BackB", false, 1.25);
  checkChange(1, "AltBackB", true, 1.25);
  checkChange(2, "FogB", false, 1.25);
  checkChange(3, "AltFogB", true, 1.25);
  changes.clear();

  postBind("AltBackB", false);
  postBind("AltFogB", false);
  s->tick(2.5);
  checkOtherLayers();
  CHECK(ctx.boundBackground(b) == def(*s, "BackB"));
  CHECK(ctx.boundFog(b) == def(*s, "FogB"));
  REQUIRE(changes.size() == 4);
  checkChange(0, "AltBackB", false, 2.5);
  checkChange(1, "BackB", true, 2.5);
  checkChange(2, "AltFogB", false, 2.5);
  checkChange(3, "FogB", true, 2.5);
}

TEST_CASE("A light illuminates only its own layer") {
  auto s = session(
      "<LayerSet order='0 1 2'>"
      "<Layer><DirectionalLight DEF='L1' global='true'/><Shape DEF='S1'><Box/></Shape></Layer>"
      "<Layer><PointLight DEF='L2'/><Shape DEF='S2'><Box/></Shape></Layer>"
      "</LayerSet>"
      "<DirectionalLight DEF='L0' global='true'/><Shape DEF='S0'><Box/></Shape>");
  auto &ex = s->extractor();
  const auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 3);
  for (RenderItemId id : snap.added) {
    const auto &item = ex.item(id);
    std::vector<std::string> lights;
    lights.reserve(item.lights.size());
    for (std::size_t i : item.lights) lights.push_back(ex.snapshotLights()[i].node->getDEF());
    REQUIRE(lights.size() == 1);
    const std::string shape = item.path.back()->getDEF();
    CHECK(lights[0] == "L" + shape.substr(1));
  }
}

TEST_CASE("Billboards and LODs face their own layer's viewer") {
  auto s = session(
      "<LayerSet order='1 2' activeLayer='1'>"
      "<Layer><Viewpoint position='0 0 10'/><Shape><Box/></Shape></Layer>"
      "<Layer DEF='HUD'><Viewpoint position='0 0 10'/>"
      "<Billboard axisOfRotation='0 0 0'><Shape DEF='Label'><Box size='1 1 0.01'/></Shape></Billboard>"
      "<LOD range='5'><Shape DEF='Near'><Box/></Shape><Shape DEF='Far'><Sphere/></Shape></LOD>"
      "</Layer></LayerSet>");
  auto &ctx = s->context();
  auto &ex = s->extractor();
  // Fly the navigation layer far off to the side: the HUD layer's viewer stays.
  ctx.setViewerWorldPose(Mat4::translation(SFVec3f{100, 0, 0}));
  s->tick(1);
  const auto snap = ex.fullSnapshot();
  bool sawLabel = false, sawFar = false;
  for (RenderItemId id : snap.added) {
    const auto &item = ex.item(id);
    const std::string name = item.path.back()->getDEF();
    if (name == "Label") {
      sawLabel = true;
      // Facing the HUD viewer at 0 0 10: no rotation.
      CHECK(item.worldTransform.m[0] == doctest::Approx(1));
      CHECK(item.worldTransform.m[10] == doctest::Approx(1));
    }
    CHECK(name != "Near"); // the HUD viewer is 10 away, beyond range 5
    if (name == "Far") sawFar = true;
  }
  CHECK(sawLabel);
  CHECK(sawFar);
}

TEST_CASE("Shared zero-axis Billboards follow viewer roll in each placement") {
  auto s = session(
      "<Viewpoint position='0 0 10'/>"
      "<Transform DEF='Left' translation='-3 0 0' rotation='0 0 1 0.3' scale='2 2 2'>"
      "<Billboard DEF='Shared' axisOfRotation='0 0 0'><Shape><Box/></Shape></Billboard>"
      "</Transform><Transform DEF='Right' translation='3 0 0'>"
      "<Billboard USE='Shared'/></Transform>");
  auto &ctx = s->context();
  auto &ex = s->extractor();
  REQUIRE(ex.fullSnapshot().added.size() == 2);
  const auto eye = ctx.cameraWorldPosition();
  ctx.setHeadPose({0, 0, 0}, {0, 0, 1, 1.57079632679f});
  s->tick(1);
  const auto delta = ex.delta();
  CHECK(delta.added.empty());
  CHECK(delta.removed.empty());
  CHECK(delta.updatedGeometry.empty());
  REQUIRE(delta.updatedTransform.size() == 2);

  const auto up = ctx.cameraWorldUp(nullptr);
  bool sawLeft = false, sawRight = false;
  for (const auto id : delta.updatedTransform) {
    const auto &item = ex.item(id);
    const auto &world = item.worldTransform;
    const auto origin = world.transformPoint({0, 0, 0});
    const auto towardEye = vec3::normalize(vec3::sub(eye, origin));
    const auto projectedUp = vec3::normalize(vec3::sub(up, vec3::scale(towardEye, vec3::dot(up, towardEye))));
    CHECK(vec3::dot(vec3::normalize(world.transformDirection({0, 0, 1})), towardEye) ==
          doctest::Approx(1.0f));
    CHECK(vec3::dot(vec3::normalize(world.transformDirection({0, 1, 0})), projectedUp) ==
          doctest::Approx(1.0f));
    if (origin.x < 0) sawLeft = true;
    if (origin.x > 0) sawRight = true;
    const auto hit = ctx.pick(Ray{eye, vec3::normalize(vec3::sub(origin, eye))});
    REQUIRE(hit.hit);
    CHECK(hit.path == item.path);
  }
  CHECK(sawLeft);
  CHECK(sawRight);
  s->tick(2);
  CHECK(ex.delta().updatedTransform.empty());
}

TEST_CASE("ProximitySensor tracks the viewer of its own layer") {
  auto s = session(
      "<LayerSet order='1 2' activeLayer='1'>"
      "<Layer><Viewpoint position='0 0 10'/></Layer>"
      "<Layer><Viewpoint position='0 0 1'/>"
      "<ProximitySensor DEF='P' size='4 4 4'/></Layer></LayerSet>");
  auto &ctx = s->context();
  s->tick(1);
  auto active = [&] {
    const X3DNode *p = def(*s, "P");
    for (const auto &f : p->fields())
      if (f.x3dName == "isActive") return std::any_cast<SFBool>(f.get(*p));
    return false;
  };
  // The HUD viewer (0 0 1) is inside the box even though the navigation
  // viewer (0 0 10) is not.
  CHECK(active());
  ctx.setViewerWorldPose(Mat4::translation(SFVec3f{0, 0, 50}));
  s->tick(2);
  CHECK(active());
}

TEST_CASE("Picking: the topmost layer under the pointer wins, with per-layer rays") {
  auto s = hud();
  auto &ctx = s->context();
  auto &ex = s->extractor();
  const X3DNode *layer1 = def(*s, "Layer0");
  const X3DNode *layer2 = def(*s, "Layer1");
  s->tick(1);
  const auto layers = ex.layers();
  REQUIRE(layers.size() == 2);
  const ViewportRegion region = viewportRegion(layers[0].viewport, 800, 600);
  // The screen centre: both layers' cameras look straight down -Z from 0 0 8.
  const Ray ray1 = cameraRay(layers[0].camera, region, 400, 300);
  const Ray ray2 = cameraRay(layers[1].camera, region, 400, 300);
  CHECK(ray1.origin.z == doctest::Approx(8));
  CHECK(ray1.direction.z == doctest::Approx(-1));

  // One ray, no layer list: every drawn, pickable layer takes part, and the
  // undrawn layer-0 fallback Box (BoxGeom2) is never hit.
  const PickResult any = ctx.pick(ray1);
  REQUIRE(any.hit);
  CHECK(any.layer != nullptr);

  // Restricted picks.
  const PickResult inBox = ctx.pick(ray1, layer1);
  REQUIRE(inBox.hit);
  CHECK(inBox.layer == layer1);
  CHECK(inBox.point.z == doctest::Approx(0.75f));
  CHECK(!ctx.pick(ray1, nullptr).hit); // layer 0 is not drawn

  // Per-layer rays: a ray that hits only the box in layer 1 still resolves to
  // layer 1 when the HUD ray misses.
  ctx.setPointerLayerRays({{layer1, ray1}, {layer2, Ray{{0, 50, 8}, {0, 0, -1}}}});
  PickResult top = ctx.pickPointer();
  REQUIRE(top.hit);
  CHECK(top.layer == layer1);

  // A HUD hit wins over the layer below it.
  auto hudLayer = s->scene().resolve("Layer1");
  // Put a pickable plate in the HUD at the centre, in front of its text (z 0.8).
  auto doc = x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Transform translation='0 0 2'>"
      "<Shape DEF='Plate'><Box size='2 2 0.1'/></Shape></Transform></Scene></X3D>");
  auto plateXform = doc.scene.rootNodes.front();
  auto plate = layering::read<layering::NodeList>(*plateXform, "children", {}).front();
  ctx.postEvent(hudLayer.get(), "addChildren", std::any(MFNode{plateXform}));
  s->tick(2);
  ctx.setPointerLayerRays({{layer1, ray1}, {layer2, ray2}});
  top = ctx.pickPointer();
  REQUIRE(top.hit);
  CHECK(top.layer == layer2);
  CHECK(top.node == plate.get());
  CHECK(top.point.z == doctest::Approx(2.05f));

  // A non-pickable HUD lets the pick through to the layer below (§35.3.1).
  ctx.postEvent(hudLayer.get(), "pickable", std::any(SFBool{false}));
  s->tick(3);
  top = ctx.pickPointer();
  REQUIRE(top.hit);
  CHECK(top.layer == layer1);
}

TEST_CASE("cameraRay: perspective and orthographic rays through a region") {
  CameraDesc cam;
  cam.viewMatrix = Mat4::translation(SFVec3f{0, 0, 10}).inverse();
  cam.fieldOfView = 2.0f * std::atan(1.0f); // 90 degrees: tan(half) = 1
  const ViewportRegion region{100, 0, 200, 100, 2.0f};
  // Right edge of a 2:1 region: x = aspect * tan(half) = 2.
  const Ray edge = cameraRay(cam, region, 300, 50);
  CHECK(edge.origin.z == doctest::Approx(10));
  CHECK(edge.direction.x / -edge.direction.z == doctest::Approx(2));
  CHECK(edge.direction.y == doctest::Approx(0));
  // Top edge: the shorter side spans the field of view.
  const Ray top = cameraRay(cam, region, 200, 100);
  CHECK(top.direction.y / -top.direction.z == doctest::Approx(1));

  cam.ortho = true;
  cam.orthoFieldOfView = {-1, -1, 1, 1};
  const Ray ortho = cameraRay(cam, region, 300, 100);
  CHECK(ortho.direction.z == doctest::Approx(-1));
  CHECK(ortho.origin.x == doctest::Approx(2)); // widened to the 2:1 region
  CHECK(ortho.origin.y == doctest::Approx(1));
}

TEST_CASE("Session binding: buried removal is silent and skips that entry on pop") {
  auto s = session(R"(
    <Background DEF='First'/><Background DEF='Middle'/><Background DEF='Last'/>
    <BooleanFilter DEF='FirstEvents'/><BooleanFilter DEF='MiddleEvents'/><BooleanFilter DEF='LastEvents'/>
    <ROUTE fromNode='First' fromField='isBound' toNode='FirstEvents' toField='set_boolean'/>
    <ROUTE fromNode='Middle' fromField='isBound' toNode='MiddleEvents' toField='set_boolean'/>
    <ROUTE fromNode='Last' fromField='isBound' toNode='LastEvents' toField='set_boolean'/>
  )");
  auto &ctx = s->context();
  const auto first = s->scene().resolve("First");
  const auto middle = s->scene().resolve("Middle");
  const auto last = s->scene().resolve("Last");
  const auto firstEvents = s->scene().resolve("FirstEvents");
  const auto middleEvents = s->scene().resolve("MiddleEvents");
  const auto lastEvents = s->scene().resolve("LastEvents");
  std::vector<std::pair<const X3DNode *, bool>> routed;
  ctx.addDeliveryTap([&](const auto &addr, const std::any &value, bool) {
    if (addr.field == "set_boolean")
      routed.emplace_back(addr.node, std::any_cast<SFBool>(value));
  });
  s->tick(0);
  ctx.postEvent(middle.get(), "set_bind", SFBool{true});
  s->tick(1);
  ctx.postEvent(last.get(), "set_bind", SFBool{true});
  s->tick(2);
  REQUIRE(ctx.boundBackground() == last.get());
  CHECK(std::ranges::count(routed, std::pair<const X3DNode *, bool>{middleEvents.get(), false}) == 1);

  routed.clear();
  ctx.postEvent(middle.get(), "set_bind", SFBool{false});
  s->tick(3);
  CHECK(routed.empty());
  CHECK(ctx.boundBackground() == last.get());

  ctx.postEvent(last.get(), "set_bind", SFBool{false});
  s->tick(4);
  CHECK(ctx.boundBackground() == first.get());
  CHECK(routed.size() == 2);
  CHECK(std::ranges::count(routed, std::pair<const X3DNode *, bool>{firstEvents.get(), true}) == 1);
  CHECK(std::ranges::count(routed, std::pair<const X3DNode *, bool>{lastEvents.get(), false}) == 1);
}

TEST_CASE("Session binding: graph removal routes unbind and restores the surviving entry") {
  auto s = session(R"(
    <Viewpoint DEF='First'/>
    <Group DEF='Removed'><Viewpoint DEF='Middle'/><Viewpoint DEF='Last'/></Group>
    <BooleanFilter DEF='Observer'/>
    <ROUTE fromNode='First' fromField='isBound' toNode='Observer' toField='set_boolean'/>
    <ROUTE fromNode='Middle' fromField='isBound' toNode='Observer' toField='set_boolean'/>
    <ROUTE fromNode='Last' fromField='isBound' toNode='Observer' toField='set_boolean'/>
  )");
  auto &ctx = s->context();
  const auto first = s->scene().resolve("First");
  auto middle = s->scene().resolve("Middle");
  auto last = s->scene().resolve("Last");
  const auto observer = s->scene().resolve("Observer");
  s->tick(0);
  ctx.postEvent(middle.get(), "set_bind", SFBool{true});
  s->tick(1);
  ctx.postEvent(last.get(), "set_bind", SFBool{true});
  s->tick(2);
  REQUIRE(ctx.boundViewpoint() == last.get());
  std::vector<bool> routed;
  std::vector<double> deliveryTimes;
  ctx.addNodeFieldWriteListener(observer.get(), [&](const auto &event) {
    if (event.field == "set_boolean") {
      routed.push_back(std::any_cast<SFBool>(event.value));
      deliveryTimes.push_back(event.time);
    }
  });

  auto root = s->scene().resolve("Removed");
  REQUIRE(ctx.removeRootNode(s->scene(), root.get()));
  s->tick(3);
  CHECK(ctx.boundViewpoint() == first.get());
  CHECK(isBound(first.get()));
  CHECK_FALSE(isBound(last.get()));
  CHECK_FALSE(isBound(middle.get()));
  CHECK(routed.size() == 2);
  CHECK(std::ranges::count(routed, false) == 1);
  CHECK(std::ranges::count(routed, true) == 1);
  CHECK(deliveryTimes == std::vector<double>{2, 2});

  const std::weak_ptr<X3DNode> removedTop = last;
  s->scene().defs.erase("Removed");
  s->scene().defs.erase("Last");
  s->scene().defs.erase("Middle");
  root.reset();
  last.reset();
  middle.reset();
  CHECK(removedTop.expired());
  s->tick(4);
  CHECK(ctx.graph().routeCount() == 1);
  CHECK(routed.size() == 2);
}
