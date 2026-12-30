// Content that a ClipPlane cuts away (§11.4.1), that a LayoutLayer cuts off (§36.4.3)
// or that a Viewport node draws elsewhere (§35.4.3): a pointer meets what is drawn
// under it, as SceneExtractor describes it for a renderer.
#include "BoundsSystem.hpp"
#include "Intersect.hpp"
#include "PickSystem.hpp"
#include "RuntimeSession.hpp"
#include "SessionView.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/ClipPlane.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/Viewport.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"
#include <any>
#include <cmath>
#include <functional>
#include <limits>
#include <memory>
#include <random>
#include <string>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::runtime;
using x3d::nodes::X3DNode;

namespace {

constexpr int kWide = 400, kHigh = 300;

std::unique_ptr<sdk::RuntimeSession> loadCut(const std::string &body) {
  sdk::SessionOptions options;
  options.interaction.pointingSensors = true;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>"), std::move(options));
  layout::Surface surface;
  surface.width = kWide;
  surface.height = kHigh;
  session->context().setSurface(surface);
  session->tick(0);
  return session;
}

struct Drawn {
  const X3DNode *shape = nullptr;
  double depth = std::numeric_limits<double>::infinity();
};

// What is in front at a pixel, by every triangle of every render item.
Drawn drawnAt(const extract::SceneExtractor &feed, float px, float py) {
  Drawn best;
  const auto layers = feed.layers();
  for (auto layer = layers.rbegin(); layer != layers.rend() && !best.shape; ++layer)
    for (const auto id : feed.placementOrder()) {
      const auto &item = feed.item(id);
      if (item.layer != layer->ordinal || item.renderedTexture) continue;
      const auto inside = [&](const extract::ViewportRegion &r) {
        return !r.empty() && px >= r.x && px < r.x + r.width && py > r.y && py <= r.y + r.height;
      };
      const auto region = extract::viewportRegion(item.viewport, kWide, kHigh);
      if (!inside(region) || (!item.clip.full() && !inside(extract::clipRegion(item.clip, kWide, kHigh)))) continue;
      const Ray ray = extract::cameraRay(layer->camera, region, px, py);
      const auto &mesh = *item.mesh;
      for (std::size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
        const auto at = [&](std::size_t k) { return item.worldTransform.transformPoint(mesh.positions[mesh.indices[t + k]]); };
        const auto hit = rayTriangle(ray, at(0), at(1), at(2));
        if (!hit) continue;
        const SFVec3f p = ray.pointAt(*hit);
        const double depth = -layer->camera.viewMatrix.transformPoint(p).z;
        if (depth < layer->camera.nearPlane) continue;
        bool cut = false;
        for (const auto &plane : item.clipPlanes)
          cut |= plane.planeWorld.x * p.x + plane.planeWorld.y * p.y + plane.planeWorld.z * p.z + plane.planeWorld.w < 0;
        if (!cut && depth < best.depth) best = {item.path.back(), depth};
      }
    }
  return best;
}

PointerAim aimAt(sdk::RuntimeSession &session, float px, float py) {
  return aimAtPoint(session, sessionView(session), px / kWide, 1 - py / kHigh, kWide, kHigh);
}

std::string boxAt(const std::string &def, const std::string &at, const std::string &size = "2 2 2") {
  return "<Transform translation='" + at + "'><Shape DEF='" + def + "'><Box size='" + size + "'/></Shape></Transform>";
}

const std::string kEye = "<Viewpoint position='0 0 10'/>";

const std::string &nameOf(const PointerAim &aim) {
  static const std::string none = "nothing";
  return aim.pick.hit ? aim.pick.node->getDEF() : none;
}

} // namespace

TEST_CASE("a pointer goes through what a ClipPlane cuts away") {
  // Everything above y = 0 of what follows is gone.
  auto session = loadCut(kEye + "<Group>" + boxAt("Before", "-3 0 0") + "<ClipPlane DEF='Cut' plane='0 -1 0 0'/>" +
                         boxAt("Front", "0 0 0") + "</Group>" + boxAt("Back", "0 0 -5", "4 4 1"));
  auto &ctx = session->context();
  const auto cut = session->scene().resolve("Cut");
  CHECK(nameOf(aimAt(*session, 200, 140)) == "Front");
  CHECK(nameOf(aimAt(*session, 200, 160)) == "Back");
  CHECK(nameOf(aimAt(*session, 92, 160)) == "Before");
  ctx.postEvent(cut.get(), "enabled", std::any(false));
  session->tick(1);
  CHECK(nameOf(aimAt(*session, 200, 160)) == "Front");
  ctx.postEvent(cut.get(), "enabled", std::any(true));
  ctx.postEvent(cut.get(), "plane", std::any(SFVec4f{0, 1, 0, 0}));
  session->tick(2);
  CHECK(nameOf(aimAt(*session, 200, 140)) == "Back");
  CHECK(nameOf(aimAt(*session, 200, 160)) == "Front");
}

TEST_CASE("a cut opens a closed shape to its inside") {
  auto session = loadCut(kEye + "<ClipPlane plane='0 0 -1 0'/>" + boxAt("Box", "0 0 0", "4 4 4"));
  const auto aim = aimAt(*session, 200, 150);
  REQUIRE(aim.pick.hit);
  CHECK(aim.pick.point.z == doctest::Approx(-2)); // the back wall, not the front one
  CHECK(aim.pick.distance == doctest::Approx(12 - session->context().cameraOf(nullptr).nearPlane));
}

TEST_CASE("a cut through lines and a volume") {
  auto session = loadCut(kEye + "<ClipPlane plane='-1 0 0 0'/><Shape DEF='Line'><IndexedLineSet coordIndex='0 1 -1'>"
                                "<Coordinate point='-3 0 0 3 0 0'/></IndexedLineSet></Shape>");
  CHECK(nameOf(aimAt(*session, 160, 150)) == "Line");
  CHECK(nameOf(aimAt(*session, 240, 150)) == "nothing");
  auto volume = loadCut(kEye + "<ClipPlane plane='0 0 -1 0'/><VolumeData DEF='Volume' dimensions='4 4 4'><PixelTexture3D "
                               "containerField='voxels' image='1 1 2 2 0 0 0 0 255 255 255 255'/></VolumeData>");
  const auto aim = aimAt(*volume, 200, 150);
  REQUIRE(aim.pick.hit);
  CHECK(aim.pick.point.z == doctest::Approx(0).epsilon(0.001));
  CHECK(aim.pick.normal.z == doctest::Approx(1));
}

TEST_CASE("the content of a Viewport node is met where it is drawn") {
  // The right half: the box stands in the middle of it.
  auto session = loadCut(kEye + "<Viewport DEF='V' clipBoundary='0.5 1 0 1'>" + boxAt("Box", "0 0 0") + "</Viewport>" +
                         boxAt("Wide", "0 0 -5", "40 1 1"));
  CHECK(nameOf(aimAt(*session, 300, 150)) == "Box");
  CHECK(nameOf(aimAt(*session, 200, 150)) == "Wide");
  const auto aim = aimAt(*session, 300, 150);
  CHECK(std::abs(aim.pick.point.x) < 0.02f);
  CHECK(aim.pick.point.z == doctest::Approx(1));
  const auto node = session->scene().resolve("Box");
  const auto found = aimAtNode(*session, sessionView(*session), node.get(), kWide, kHigh);
  CHECK(found.problem == PointerAim::Problem::None);
  CHECK(found.bearing.x == doctest::Approx(0.75).epsilon(0.01));
  session->context().postEvent(session->scene().resolve("V").get(), "clipBoundary", std::any(MFFloat{0, 0.5f, 0, 1}));
  session->tick(1);
  CHECK(nameOf(aimAt(*session, 300, 150)) == "Wide");
  CHECK(nameOf(aimAt(*session, 100, 150)) == "Box");
}

TEST_CASE("a ray that is no line of sight meets the content where it stands") {
  auto session = loadCut(kEye + "<Viewport clipBoundary='0.5 1 0 1'>" + boxAt("Box", "0 0 0") + "</Viewport>");
  const auto hit = session->context().pick(Ray{{5, 0, 0}, {-1, 0, 0}});
  REQUIRE(hit.hit);
  CHECK(hit.distance == doctest::Approx(4));
}

TEST_CASE("a drag follows the pointer in the Viewport node it began in") {
  auto session = loadCut(kEye + "<Viewport clipBoundary='0.5 1 0 1'><Group><PlaneSensor DEF='Drag'/>" +
                         boxAt("Box", "0 0 0", "2 2 0.001") + "</Group></Viewport><Transform DEF='Moved'/>"
                         "<ROUTE fromNode='Drag' fromField='translation_changed' toNode='Moved' toField='set_translation'/>");
  const auto put = [&](float px, bool down, double now) {
    setPointer(session->context(), pointerAt(*session, sessionView(*session), px / kWide, 0.5f, kWide, kHigh));
    session->context().setPointerButton(down);
    session->tick(now);
  };
  const auto value = [&] {
    return dynamic_cast<nodes::Transform &>(*session->scene().resolve("Moved")).getTranslation();
  };
  put(300, false, 1);
  put(300, true, 2);
  put(320, true, 3);
  // 20 of the 200 pixels across the shorter side, which spans 2 * 10 * tan(fov / 2).
  CHECK(value().x == doctest::Approx(2 * 10 * std::tan(0.7854 / 2) * 20 / 200).epsilon(0.01));
}

TEST_CASE("a camera that moves in the tick leaves the pointer where it was in the picture") {
  const std::string content = "<Viewport containerField='children' clipBoundary='0.5 1 0 1'><Group><PlaneSensor DEF='Drag'/>" +
                              boxAt("Box", "0 0 0", "3 3 0.001") + "</Group></Viewport>";
  const std::string rest = "<TimeSensor DEF='Clock' cycleInterval='10' enabled='false' loop='true'/>"
                           "<PositionInterpolator DEF='Path' key='0 1' keyValue='0 0 10 1 0 10'/><Transform DEF='Moved'/>"
                           "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Path' toField='set_fraction'/>"
                           "<ROUTE fromNode='Path' fromField='value_changed' toNode='Eye' toField='position'/>"
                           "<ROUTE fromNode='Drag' fromField='translation_changed' toNode='Moved' toField='set_translation'/>";
  const std::string eye = "<Viewpoint DEF='Eye' position='0 0 10'/>";
  for (const bool layered : {false, true}) {
    CAPTURE(layered);
    auto session = loadCut(layered ? "<LayerSet activeLayer='1' order='1'><Layer DEF='L'>" + eye + content + "</Layer></LayerSet>" + rest
                                   : eye + content + rest);
    auto &ctx = session->context();
    const X3DNode *layer = layered ? session->scene().resolve("L").get() : nullptr;
    double now = 1;
    // As a host does it that knows only rays.
    const auto put = [&](float px, bool down) {
      const auto ray = extract::pointerRay(ctx.cameraOf(layer), {0, 0, kWide, kHigh}, px, 150);
      REQUIRE(ray);
      if (layered) ctx.setPointerLayerRays({{layer, ray->ray}});
      ctx.setPointer(ray->ray);
      ctx.setPointerPresent(true);
      ctx.setPointerButton(down);
      session->tick(now += 0.016);
      CHECK(ctx.pickPointer().hit);
      CHECK(session->pickAll().total == 1);
      return dynamic_cast<nodes::Transform &>(*session->scene().resolve("Moved")).getTranslation().x;
    };
    put(300, false);
    put(300, true);
    put(301, true);
    ctx.postEvent(session->scene().resolve("Clock").get(), "enabled", std::any(true));
    float last = put(302, true);
    for (int i = 3; i < 8; ++i) {
      const float at = put(300.0f + static_cast<float>(i), true);
      CHECK(at - last == doctest::Approx(0.0414 + 0.0016).epsilon(0.1)); // a pixel, and the camera's way
      last = at;
    }
  }
}

TEST_CASE("a pointer in the second of two views from one eye") {
  auto session = loadCut(kEye + "<Viewport clipBoundary='0 0.5 0 1'><Group><PlaneSensor DEF='Drag'/>" + boxAt("Ahead", "0 0 0") +
                         "</Group>" + boxAt("Side", "10 0 1.6") + "</Viewport><Transform DEF='Moved'/>"
                         "<ROUTE fromNode='Drag' fromField='translation_changed' toNode='Moved' toField='set_translation'/>");
  auto &ctx = session->context();
  // Two walls of a room, and a zoomed view of the first.
  const Mat4 ahead = Mat4::translation({0, 0, -10}), side = Mat4::rotation(SFRotation{0, 1, 0, 0.87f}) * ahead;
  std::vector<Mat4> views;
  for (const auto &[matrix, angle] : {std::pair{ahead, 0.8f}, {side, 0.8f}, {ahead, 0.4f}}) {
    extract::CameraDesc camera;
    camera.fieldOfView = angle;
    camera.nearPlane = 0.1f;
    camera.farPlane = 100;
    views.push_back(extract::projection(camera, 1) * matrix);
  }
  const std::vector<ViewPixels> sizes(3, {400, 400});
  REQUIRE(session->setViewVolumes(views, {}, ClipDepth::ZeroToOne, sizes));
  session->tick(1);
  const auto point = [&](std::size_t view, float px) {
    ctx.setPointer(extract::cameraRay(ctx.cameraOf(nullptr, view), {0, 0, 400, 400}, px, 200));
    ctx.setPointerPresent(true);
    const auto met = ctx.pickPointer();
    const auto named = session->pickAll(std::nullopt, 1, view);
    const auto pixel = session->pickPixel(view, px, 200, 1);
    CHECK(named.hits.empty() == pixel.hits.empty());
    if (!named.hits.empty() && !pixel.hits.empty()) CHECK(named.hits[0].node == pixel.hits[0].node);
    return std::pair{met.hit ? met.node->getDEF() : "nothing", named.hits.empty() ? "nothing" : named.hits[0].node->getDEF()};
  };
  using Names = std::pair<std::string, std::string>;
  CHECK(point(0, 100) == Names{"Ahead", "Ahead"}); // the middle of the left half
  CHECK(point(0, 200) == Names{"nothing", "nothing"});
  CHECK(point(1, 100) == Names{"Side", "Side"});
  CHECK(point(1, 300) == Names{"nothing", "nothing"});
  CHECK(point(2, 100).second == "Ahead");
  CHECK(point(2, 300).second == "nothing");

  // A drag from the first wall onto the second goes on as on the first.
  double now = 2;
  const auto drag = [&](float px, bool down) { // in pixels of the first wall
    const auto camera = ctx.cameraOf(nullptr, 0);
    const auto ray = extract::cameraRay(camera, {0, 0, 400, 400}, px, 200);
    ctx.setPointer(ray);
    ctx.setPointerPresent(true);
    ctx.setPointerButton(down);
    session->tick(now += 0.016);
    return dynamic_cast<nodes::Transform &>(*session->scene().resolve("Moved")).getTranslation().x;
  };
  drag(100, false);
  drag(100, true);
  const float step = drag(200, true);
  CHECK(step > 1);
  CHECK(drag(400, true) == doctest::Approx(3 * step).epsilon(0.001));
  CHECK(drag(600, true) == doctest::Approx(5 * step).epsilon(0.001));
  drag(600, false);

  // A view that turns before the pick leaves the pointer where it was in the picture.
  CHECK(point(0, 100) == Names{"Ahead", "Ahead"});
  for (auto &view : views) view = view * Mat4::translation({0, 0, 10}) * Mat4::rotation(SFRotation{0, 1, 0, 0.3f}) * ahead;
  REQUIRE(session->setViewVolumes(views, {}, ClipDepth::ZeroToOne, sizes));
  CHECK(ctx.pickPointer().hit);
  CHECK(session->pickAll(std::nullopt, 1, 0).total == 1);
}

TEST_CASE("cuts that come, go and move with the scene") {
  auto session = loadCut(kEye + "<LayerSet activeLayer='1' order='1'><Layer DEF='L'>" + kEye +
                         "<Transform DEF='Moved'><Group DEF='G'>" + boxAt("Box", "0 0 0") + "</Group></Transform></Layer></LayerSet>");
  auto &ctx = session->context();
  const auto node = [&](const char *def) { return session->scene().resolve(def); };
  const auto write = [&](const char *def, const char *field, std::any value) {
    REQUIRE(ctx.writeField(node(def).get(), field, std::move(value)) == FieldWriteResult::Ok);
  };
  const auto children = dynamic_cast<nodes::Group &>(*node("G")).getChildren();
  CHECK(nameOf(aimAt(*session, 200, 160)) == "Box");
  auto cut = std::make_shared<nodes::ClipPlane>();
  cut->setPlane({0, -1, 0, 0}); // leaves y <= 0
  write("G", "children", MFNode{cut, children.front()});
  session->tick(1);
  CHECK(nameOf(aimAt(*session, 200, 160)) == "nothing");
  CHECK(nameOf(aimAt(*session, 200, 140)) == "Box");
  write("Moved", "translation", SFVec3f{0, 0.7f, 0}); // the plane moves along
  session->tick(2);
  CHECK(nameOf(aimAt(*session, 200, 160)) == "Box");
  CHECK(nameOf(aimAt(*session, 200, 182)) == "nothing");
  write("G", "children", MFNode{children.front(), cut});
  session->tick(3);
  CHECK(nameOf(aimAt(*session, 200, 182)) == "Box");
  auto left = std::make_shared<nodes::Viewport>();
  left->setClipBoundary({0, 0.5f, 0, 1});
  write("L", "viewport", SFNode(left));
  session->tick(4);
  CHECK(nameOf(aimAt(*session, 200, 160)) == "nothing");
  CHECK(nameOf(aimAt(*session, 100, 160)) == "Box");
}

TEST_CASE("each USE of a shape has the cuts of its place") {
  auto session = loadCut(kEye + "<Group><ClipPlane plane='0 -1 0 0'/><Transform translation='-3 0 0'><Shape DEF='Box'><Box/></Shape>"
                                "</Transform></Group><Transform translation='3 0 0'><Shape USE='Box'/></Transform>");
  CHECK(nameOf(aimAt(*session, 92, 160)) == "nothing");
  CHECK(nameOf(aimAt(*session, 92, 140)) == "Box");
  CHECK(nameOf(aimAt(*session, 308, 160)) == "Box");
}

TEST_CASE("a scene with many ClipPlanes and regions is still searched by its boxes") {
  std::string body = kEye;
  for (int i = 0; i < 3000; ++i)
    body += "<Group><ClipPlane plane='0 1 0 " + std::to_string(i) + "'/><Viewport clipBoundary='0 1 0 1'>" +
            boxAt("B" + std::to_string(i), std::to_string(3 * (i % 50) - 75) + " " + std::to_string(3 * (i / 50) - 90) + " -200") +
            "</Viewport></Group>";
  auto session = loadCut(body);
  auto &ctx = session->context();
  TransformSystem transforms;
  transforms.buildIndex(session->scene());
  BoundsSystem bounds;
  bounds.buildBounds(session->scene(), transforms);
  PickSystem picks;
  picks.build(session->scene());
  const layout::FrameSource frames{[&](const X3DNode *layer) { return ctx.cameraOf(layer); }, ctx.surface()};
  const auto hit = picks.pickClosest(Ray{{0, 0, 10}, {0, 0, -1}}, bounds, {0, 0, 10}, {0, 1, 0},
                                     kMaxGraphWalkVisits, &transforms, {}, &frames);
  REQUIRE(hit.hit);
  CHECK(hit.node->getDEF() == "B1525"); // its plane leaves y >= -1525
  CHECK(picks.lastCandidateTests() == 1);
}

TEST_CASE("regions and planes without content cost a pick nothing") {
  // 2^14 places of each, and one box.
  std::string nested = "<Group DEF='N0'/>";
  for (int i = 1; i <= 14; ++i) {
    const std::string below = "N" + std::to_string(i - 1);
    nested = "<Viewport DEF='N" + std::to_string(i) + "'><Group>" + nested + "<ClipPlane/></Group><Group><Viewport USE='" + below + "'/></Group></Viewport>";
  }
  auto session = loadCut(kEye + nested + "<Viewport clipBoundary='0.5 1 0 1'>" + boxAt("Box", "0 0 0") + "</Viewport>");
  TransformSystem transforms;
  transforms.buildIndex(session->scene());
  BoundsSystem bounds;
  bounds.buildBounds(session->scene(), transforms);
  PickSystem picks;
  picks.build(session->scene());
  CHECK(picks.pickClosest(Ray{{0, 0, 10}, {0, 0, -1}}, bounds).hit);
  CHECK(picks.lastIndexVisits() > 10000);
  CHECK(picks.indexedRegions() == 2);
  CHECK(picks.indexedClipPlanes() == 0);
}

TEST_CASE("a pointer meets what is drawn under it, in random cut scenes") {
  std::mt19937 random(20261230);
  const auto real = [&](double low, double high) { return std::uniform_real_distribution<double>(low, high)(random); };
  const auto pick = [&](int n) { return std::uniform_int_distribution<int>(0, n - 1)(random); };
  const auto num = [&](double low, double high) { return std::to_string(real(low, high)) + " "; };
  int serial = 0;
  const std::function<std::string(int)> group = [&](int depth) {
    std::string out;
    const int count = 2 + pick(4);
    for (int i = 0; i < count; ++i) {
      const int kind = pick(depth > 0 ? 9 : 4);
      if (kind < 3) {
        const std::string def = "S" + std::to_string(++serial);
        out += "<Transform translation='" + num(-4, 4) + num(-3, 3) + num(-6, 4) + "' rotation='" + num(-1, 1) + num(-1, 1) +
               "0.5 " + num(0, 6) + "' scale='" + num(0.3, 2) + num(0.3, 2) + num(0.3, 2) + "'><Shape DEF='" + def +
               "'><Appearance><Material/></Appearance><Box size='2 2 2' solid='false'/></Shape></Transform>";
      } else if (kind == 3) {
        out += "<ClipPlane enabled='" + std::string(pick(5) ? "true" : "false") + "' plane='" + num(-1, 1) + num(-1, 1) +
               num(-1, 1) + num(-1, 2) + "'/>";
      } else if (kind == 4 || kind == 5) {
        const double l = real(0, 0.6), b = real(0, 0.6);
        out += "<Viewport clipBoundary='" + std::to_string(l) + " " + num(l + 0.2, 1) + std::to_string(b) + " " + num(b + 0.2, 1) +
               "'>" + group(depth - 1) + "</Viewport>";
      } else if (kind == 6) {
        out += "<Billboard axisOfRotation='" + std::string(pick(2) ? "0 1 0" : "0 0 0") + "'>" + group(depth - 1) + "</Billboard>";
      } else if (kind == 7) {
        out += "<Switch whichChoice='0'><Group>" + group(depth - 1) + "</Group></Switch>";
      } else {
        out += "<Transform translation='" + num(-1, 1) + num(-1, 1) + num(-1, 1) + "' rotation='0 1 0 " + num(-1, 1) + "'>" +
               group(depth - 1) + "</Transform>";
      }
    }
    return out;
  };
  int hits = 0, differ = 0, tested = 0;
  for (int scene = 0; scene < 60; ++scene) {
    std::string body;
    const std::string eye = pick(3) ? "<Viewpoint position='0 0 12' orientation='0 1 0 " + num(-0.2, 0.2) + "'/>"
                                    : "<OrthoViewpoint position='0 0 12' fieldOfView='-6 -5 6 5'/>";
    if (pick(2)) {
      body = eye + group(3);
    } else {
      const std::string half = "<Viewport containerField='viewport' clipBoundary='" + num(0, 0.4) + num(0.6, 1) + num(0, 0.4) +
                               num(0.6, 1) + "'/>";
      body = "<LayerSet activeLayer='1' order='1 2'><Layer>" + eye + group(2) + "</Layer><Layer>" + half + eye + group(2) +
             "</Layer></LayerSet>";
    }
    auto session = loadCut(body);
    session->extractor().fullSnapshot();
    for (int i = 0; i < 60; ++i) {
      const float px = static_cast<float>(pick(kWide)) + 0.5f, py = static_cast<float>(pick(kHigh)) + 0.5f;
      const auto expected = drawnAt(session->extractor(), px, py);
      const auto aim = aimAt(*session, px, py);
      ++tested;
      hits += expected.shape != nullptr;
      const X3DNode *met = aim.pick.hit ? aim.pick.node : nullptr;
      if (met == expected.shape) continue;
      // An edge can go either way: the neighbours show it.
      bool edge = false;
      for (const auto &[dx, dy] : {std::pair{0.02f, 0.0f}, {-0.02f, 0.0f}, {0.0f, 0.02f}, {0.0f, -0.02f}})
        edge |= drawnAt(session->extractor(), px + dx, py + dy).shape == met;
      if (edge) continue;
      ++differ;
      INFO("scene ", scene, " pixel ", px, " ", py, " drawn ", expected.shape ? expected.shape->getDEF() : "nothing", " met ",
           met ? met->getDEF() : "nothing", "\n", body);
      CHECK(differ == 0);
    }
  }
  CHECK(tested == 3600);
  CHECK(hits > 800);
}
