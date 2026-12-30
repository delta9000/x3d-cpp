// The pick keeps the frames of §36 layouts between picks. Each pick has to find
// what a new PickSystem, which has kept nothing, finds.
#include "BoundsSystem.hpp"
#include "DirtyTracker.hpp"
#include "DrawnRegion.hpp"
#include "GeometryFields.hpp"
#include "PickSystem.hpp"
#include "RuntimeSession.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"
#include <any>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

using namespace x3d;
using namespace x3d::core;
using namespace x3d::runtime;
using x3d::nodes::X3DNode;

namespace {

std::unique_ptr<sdk::RuntimeSession> loadLayout(const std::string &body) {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument("<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>"));
  session->tick(0);
  return session;
}

std::string layoutOf(const std::string &def, const std::string &offset, const std::string &scale = "PIXEL") {
  return "<Layout DEF='" + def + "' containerField='layout' align='\"LEFT\" \"BOTTOM\"' offsetUnits='\"PIXEL\"' offset='" +
         offset + "' sizeUnits='\"PIXEL\"' size='40 40' scaleMode='\"" + scale + "\"'/>";
}

struct Shown {
  extract::PathKey path;
  const X3DNode *layer;
};

struct Nearest {
  const X3DNode *node = nullptr;
  float distance = 0;
};

// The nearest Shape of a layer (or of all), each in the frame it has now.
Nearest nearestShape(const sdk::RuntimeSession &session, const Ray &ray, const X3DNode *only, bool restrict) {
  const auto &ctx = session.context();
  Nearest best;
  extract::PathKey path;
  const PickSystem none;
  const std::function<void(const X3DNode *, const X3DNode *)> walk = [&](const X3DNode *n, const X3DNode *layer) {
    path.push_back(n);
    const auto type = n->nodeTypeName();
    if (type == "Layer" || type == "LayoutLayer") layer = n;
    if (type == "Shape" && (!restrict || layer == only)) {
      const layout::FrameSource frames{[&](const X3DNode *l) { return ctx.cameraOf(l); }, ctx.surface()};
      const X3DNode *eye = restrict ? only : ctx.activeLayer();
      const Mat4 world = none.liveWorld(path, ctx.cameraWorldPosition(eye), ctx.cameraWorldUp(eye), &frames);
      // The ray in the region the Shape is drawn in; pick_cut_test.cpp covers those.
      const auto drawn = DrawnRegion::of(path, ctx.surface().width, ctx.surface().height);
      std::optional<Ray> own = ray;
      float per = 1;
      if (drawn.cut())
        if (const auto sight = PointerSight::of({ctx.cameraOf(layer), ctx.surface().width, ctx.surface().height}, drawn.layer, ray)) {
          own = sight->shows(drawn) ? sight->through(drawn) : std::nullopt;
          if (own) per = sight->perDistance(*own);
        }
      if (const auto inverse = world.tryInverse(); inverse && own) {
        const Ray local{inverse->transformPoint(own->origin), inverse->transformDirection(own->direction)};
        if (const auto hit = PickSystem::intersectGeometryHit(geombounds::sfGeometry(*n).get(), ctx.geoProjection(), local)) {
          const float d = vec3::length(vec3::sub(world.transformPoint(local.pointAt(hit->t)), own->origin)) * per;
          if (!best.node || d < best.distance) best = {n, d};
        }
      }
    }
    for (const char *field : {"children", "layers"})
      for (const auto &child : geombounds::getField<MFNode>(*n, field, {}))
        if (child) walk(child.get(), layer);
    path.pop_back();
  };
  for (const auto &root : session.scene().rootNodes) walk(root.get(), nullptr);
  return best;
}

} // namespace

TEST_CASE("kept layout frames follow every write that can move them") {
  const std::string button = "<Shape><Rectangle2D size='36 36'/></Shape>";
  auto session = loadLayout(
      "<Viewpoint DEF='V' position='0 0 10'/>"
      "<LayerSet DEF='LS' activeLayer='0' order='0 1 2'>"
      "<LayoutLayer DEF='Hud'>" + layoutOf("HudL", "0 0", "NONE") +
      "<Viewport DEF='HudP' containerField='viewport'/>"
      "<LayoutGroup>" + layoutOf("H1", "30 30") + button + "</LayoutGroup>"
      "<LayoutGroup>" + layoutOf("H2", "300 200") + "<Transform DEF='HT'>" + button + "</Transform></LayoutGroup>"
      "</LayoutLayer>"
      "<Layer DEF='Other'><Viewpoint DEF='OV' position='0 0 8'/><Transform DEF='OT'><ScreenGroup>" + button +
      "</ScreenGroup></Transform></Layer></LayerSet>"
      "<LayoutGroup DEF='G'><Viewport DEF='GP' containerField='viewport'/>" + layoutOf("GL", "100 100", "NONE") +
      "<LayoutGroup>" + layoutOf("G1", "0 0") + button + "</LayoutGroup>"
      "<LayoutGroup>" + layoutOf("G2", "60 0") + "<Billboard DEF='B'><Transform rotation='0 1 0 .5'>" + button +
      "</Transform></Billboard></LayoutGroup></LayoutGroup>"
      "<Transform DEF='T1' translation='-2 1 0'><ScreenGroup>" + button + "<Transform DEF='T2' translation='50 0 0'>" + button +
      "</Transform></ScreenGroup></Transform>"
      "<Transform DEF='T3' translation='2 -1 1'><Billboard axisOfRotation='0 0 0'><ScreenGroup>" + button +
      "</ScreenGroup></Billboard></Transform>"
      "<Transform DEF='T4' translation='1 2 0'><Shape><Text string='\"Label\"'><FontStyle DEF='FS' containerField='metadata'/>"
      "<ScreenFontStyle DEF='SF' containerField='fontStyle' pointSize='30'/></Text></Shape></Transform>"
      "<Transform DEF='T5' translation='0 0 -20'><Shape><Box DEF='Box' size='6 6 1'/></Shape></Transform>");
  auto &ctx = session->context();
  const auto node = [&](const std::string &def) { return session->scene().resolve(def).get(); };
  std::mt19937 random(3);
  std::uniform_real_distribution<float> unit(-1, 1);
  const auto spread = [&](float size) { return size * unit(random); };
  const auto write = [&](const std::string &def, const char *field, std::any value) {
    CAPTURE(def);
    REQUIRE(ctx.writeField(node(def), field, value) == FieldWriteResult::Ok);
  };
  const auto one = [&](std::vector<std::string> of) { return of[random() % of.size()]; };
  int hits = 0, misses = 0;
  double now = 0;
  for (int step = 0; step < 400; ++step) {
    const int kind = static_cast<int>(random() % 11);
    CAPTURE(step);
    CAPTURE(kind);
    switch (kind) {
    case 0: write(one({"H1", "H2", "G1", "G2", "GL", "HudL"}), "offset", MFFloat{100 + spread(100), 100 + spread(100)}); break;
    case 1: write(one({"T1", "T3", "T4", "OT"}), "translation", SFVec3f{spread(3), spread(3), spread(2)}); break;
    case 2: write(one({"T2", "HT"}), "translation", SFVec3f{spread(60), spread(60), 0}); break;
    case 3: write(one({"V", "OV"}), "position", SFVec3f{spread(3), spread(3), 10 + spread(3)}); break;
    case 4: write("V", "fieldOfView", 1 + spread(.4f)); break;
    case 5: write(one({"HudP", "GP"}), "clipBoundary", MFFloat{0, .75f + spread(.25f), 0, .75f + spread(.25f)}); break;
    case 6: write("B", "axisOfRotation", random() % 2 ? SFVec3f{0, 1, 0} : SFVec3f{0, 0, 0}); break;
    case 7: write("V", "orientation", SFRotation{spread(1), 1, 0, spread(.4f)}); break;
    case 8: {
      layout::Surface surface;
      surface.width = 800 + static_cast<int>(spread(300));
      ctx.setSurface(surface);
      break;
    }
    case 9: write("Box", "size", SFVec3f{6 + spread(5), 6, 1}); break;
    default: write(one({"H1", "G1", "G2"}), "sizeUnits", std::vector<std::string>{random() % 2 ? "PIXEL" : "FRACTION"}); break;
    }
    // Layout frames follow a write at once, bounds at the next tick.
    if (step % 3 || kind == 9) session->tick(now += .1);
    for (int k = 0; k < 12; ++k) {
      const bool restrict = k % 3 != 0;
      const X3DNode *layer = k % 3 == 1 ? nullptr : node(k % 2 ? "Hud" : "Other");
      const Mat4 pose = ctx.cameraOf(restrict ? layer : nullptr).viewMatrix.inverse();
      const bool flat = ctx.cameraOf(restrict ? layer : nullptr).ortho;
      const Ray ray = flat ? Ray{pose.transformPoint({spread(1.3f), spread(1), 0}), pose.transformDirection({0, 0, -1})}
                           : Ray{pose.transformPoint({0, 0, 0}),
                                 pose.transformDirection(vec3::normalize({spread(.5f), spread(.4f), -1}))};
      const auto want = nearestShape(*session, ray, restrict ? layer : nullptr, restrict);
      const auto got = restrict ? ctx.pick(ray, layer) : ctx.pick(ray);
      CAPTURE(k);
      REQUIRE(got.hit == (want.node != nullptr));
      ++(got.hit ? hits : misses);
      if (got.hit) CHECK(got.distance == doctest::Approx(want.distance).epsilon(1e-4));
    }
  }
  CHECK(hits > 250);
  CHECK(misses > 400);
}

TEST_CASE("a pick works out a layout frame only after something moves it") {
  std::string body = "<Viewpoint position='0 0 10'/>";
  for (int i = 0; i < 200; ++i)
    body += "<Transform DEF='T" + std::to_string(i) + "' translation='" + std::to_string(i % 20 - 10) + " " +
            std::to_string(i / 20 - 5) + " 0'><ScreenGroup><Shape><Rectangle2D size='9 9'/></Shape></ScreenGroup></Transform>";
  auto session = loadLayout(body);
  TransformSystem transforms;
  transforms.buildIndex(session->scene());
  BoundsSystem bounds;
  bounds.buildBounds(session->scene(), transforms);
  PickSystem picks;
  picks.build(session->scene());
  extract::CameraDesc camera;
  camera.viewMatrix = Mat4::translation({0, 0, -10});
  const layout::FrameSource frames{[&](const X3DNode *) { return camera; }, {}};
  const auto pick = [&] {
    return picks.pickClosest(Ray{{0, 0, 10}, {0, 0, -1}}, bounds, {0, 0, 10}, {0, 1, 0}, kMaxGraphWalkVisits, &transforms,
                             {}, &frames).hit;
  };
  CHECK(pick());
  CHECK(picks.lastLiveFrames() == 200);
  CHECK(pick());
  CHECK(picks.lastLiveFrames() == 0);
  CHECK(picks.lastCandidateTests() == 1);
  auto *moved = dynamic_cast<nodes::Transform *>(session->scene().resolve("T7").get());
  moved->setTranslation({0, 0, 1});
  DirtyTracker dirty;
  dirty.markDirty(moved, DirtyLocalTransform);
  transforms.propagate(dirty);
  CHECK(pick());
  CHECK(picks.lastLiveFrames() == 1);
  camera.viewMatrix = Mat4::translation({0, 0, -11});
  CHECK(pick());
  CHECK(picks.lastLiveFrames() == 200);
}

TEST_CASE("a layout frame follows a transform before the tick, and in a layer that a pick left out") {
  const std::string shape = "<ScreenGroup><Shape><Rectangle2D size='40 40'/></Shape></ScreenGroup></Transform>";
  auto session = loadLayout("<LayerSet order='0 1'><Layer DEF='Other'><Viewpoint position='0 0 10'/><Transform DEF='OT'>" +
                            shape + "</Layer></LayerSet><Viewpoint position='0 0 10'/><Transform DEF='T'>" + shape);
  auto &ctx = session->context();
  const X3DNode *other = session->scene().resolve("Other").get();
  const auto move = [&](const char *def, float x) {
    REQUIRE(ctx.writeField(session->scene().resolve(def).get(), "translation", std::any(SFVec3f{x, 0, 0})) ==
            FieldWriteResult::Ok);
  };
  const auto hitAt = [&](float x, const X3DNode *layer) {
    return ctx.pick(Ray{{x, 0, 10}, {0, 0, -1}}, layer).hit;
  };
  CHECK(hitAt(0, nullptr));
  CHECK(hitAt(0, other));
  move("T", 3);
  CHECK(hitAt(3, nullptr));
  CHECK_FALSE(hitAt(0, nullptr));
  move("T", 0); // undone before any propagation
  CHECK(hitAt(0, nullptr));
  CHECK_FALSE(hitAt(3, nullptr));
  move("OT", 3);
  // These read the change, until nothing reports it any more, and leave out the layer it is in.
  for (int i = 1; i < 4; ++i) {
    session->tick(i);
    CHECK(hitAt(0, nullptr));
  }
  CHECK(hitAt(3, other));
  CHECK_FALSE(hitAt(0, other));
}

// A node that starts or stops being a layout changes how its content is placed.
TEST_CASE("a layout, viewport or screen font style can be set and taken away") {
  auto session = loadLayout("<Viewpoint position='0 0 10'/><LayoutGroup DEF='G'><Shape><Rectangle2D/></Shape></LayoutGroup>"
                            "<LayoutGroup>" + layoutOf("L", "0 0") + "</LayoutGroup>"
                            "<Transform translation='0 -3 0'><Shape><Text DEF='T' string='\"MM\"'><FontStyle/></Text></Shape></Transform>"
                            "<Shape><Text string='\"far\"'><ScreenFontStyle DEF='S' pointSize='90'/></Text></Shape>");
  auto &ctx = session->context();
  const auto node = [&](const char *def) { return session->scene().resolve(def); };
  const auto same = [&] {
    session->tick(session->context().now() + .1);
    for (int y = -20; y <= 20; ++y)
      for (int x = -20; x <= 20; ++x) {
        const Ray ray{{0, 0, 10}, vec3::normalize({x * .025f, y * .02f, -1})};
        const auto want = nearestShape(*session, ray, nullptr, false);
        const auto got = ctx.pick(ray);
        REQUIRE(got.hit == (want.node != nullptr));
      }
  };
  same();
  const auto write = [&](const char *def, const char *field, std::any value) {
    REQUIRE(ctx.writeField(node(def).get(), field, value) == FieldWriteResult::Ok);
    same();
  };
  write("G", "layout", node("L"));
  write("G", "layout", std::shared_ptr<X3DNode>{});
  write("T", "fontStyle", node("S"));
  write("T", "fontStyle", std::shared_ptr<X3DNode>{});
}
