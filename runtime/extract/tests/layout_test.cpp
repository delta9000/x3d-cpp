// layout_test.cpp — §36 Layout component frames in the render feed and in
// picking: LayoutLayer (default OrthoViewpoint), Layout align / offset / size /
// scaleMode in FRACTION and PIXEL units, WORLD inheritance, nested layouts,
// LayoutGroup.viewport, ScreenGroup and ScreenFontStyle, surface and camera
// changes through delta(), and pointing-sensor hit points under a layout.
#include "RuntimeSession.hpp"
#include "SceneExtractor.hpp"
#include "X3DParse.hpp"

#include "doctest/doctest.h"

#include <cmath>
#include <string>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;

namespace {

std::unique_ptr<RuntimeSession> session(const std::string &scene) {
  auto s = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + scene + "</Scene></X3D>"));
  return s;
}

const RenderItem *itemOf(RuntimeSession &s, const std::string &def) {
  auto &ex = s.extractor();
  for (RenderItemId id : ex.fullSnapshot().added) {
    const RenderItem &it = ex.item(id);
    if (it.path.back()->getDEF() == def) return &it;
  }
  return nullptr;
}

// One HUD layer over nothing: a LayoutLayer (default OrthoViewpoint at 0 0 10,
// fieldOfView -1 -1 1 1) drawn alone.
std::string hud(const std::string &layout, const std::string &children) {
  return "<LayerSet order='1'><LayoutLayer>" + layout + children +
         "</LayoutLayer></LayerSet>";
}
std::string box(const std::string &def) {
  return "<Shape DEF='" + def + "'><Box size='1 1 1'/></Shape>";
}

// 800 x 600: the ortho view widens to 2.6667 x 2 metres, 2/600 metres a pixel.
constexpr float kMpp = 2.0f / 600.0f;
constexpr float kWidth = 800.0f * kMpp;

} // namespace

TEST_CASE("LayoutLayer: default orthographic camera and a PIXEL layout in the top-left corner") {
  auto s = session(hud("<Layout align='\"LEFT\" \"TOP\"' sizeUnits='\"PIXEL\"' size='100 50' "
                       "scaleMode='\"PIXEL\"'/>",
                       box("B")));
  s->context().setSurface({800, 600});
  const auto layers = s->extractor().layers();
  REQUIRE(layers.size() == 1);
  CHECK(layers[0].camera.ortho);
  CHECK(layers[0].camera.viewMatrix.transformPoint(SFVec3f{0, 0, 10}).z == doctest::Approx(0));

  const RenderItem *b = itemOf(*s, "B");
  REQUIRE(b);
  const auto &m = b->worldTransform.m;
  // One unit is one pixel; the 100 x 50 px rectangle's centre sits in the corner.
  CHECK(m[0] == doctest::Approx(kMpp));
  CHECK(m[5] == doctest::Approx(kMpp));
  CHECK(m[10] == doctest::Approx(1.0f));
  CHECK(m[12] == doctest::Approx(-(kWidth - 100 * kMpp) / 2));
  CHECK(m[13] == doctest::Approx((2.0f - 50 * kMpp) / 2));
}

TEST_CASE("Layout: FRACTION units, offsets, nested layouts and WORLD inheritance") {
  SUBCASE("the outermost NONE scaleMode is FRACTION: one unit spans the rectangle") {
    auto s = session(hud("<Layout sizeUnits='\"FRACTION\"' size='0.5 0.25'/>", box("B")));
    s->context().setSurface({800, 600});
    const auto &m = itemOf(*s, "B")->worldTransform.m;
    CHECK(m[0] == doctest::Approx(0.5f * kWidth));
    CHECK(m[5] == doctest::Approx(0.25f * 2.0f));
    CHECK(m[12] == doctest::Approx(0));
    CHECK(m[13] == doctest::Approx(0));
  }

  SUBCASE("a FRACTION offset moves the rectangle by a fraction of the parent") {
    auto s = session(hud("<Layout sizeUnits='\"FRACTION\"' size='0.5' offsetUnits='\"FRACTION\"' "
                         "offset='0.25 -0.25' align='\"LEFT\" \"BOTTOM\"'/>",
                         box("B")));
    s->context().setSurface({800, 600});
    const auto &m = itemOf(*s, "B")->worldTransform.m;
    // LEFT: -(W - W/2)/2 = -W/4, plus 0.25 W. BOTTOM: -(2 - 1)/2 = -0.5, minus 0.5.
    CHECK(m[12] == doctest::Approx(0));
    CHECK(m[13] == doctest::Approx(-1.0f));
  }

  SUBCASE("a nested LayoutGroup lays out inside its parent rectangle and inherits WORLD units") {
    auto s = session(hud(
        "<Layout align='\"RIGHT\" \"TOP\"' sizeUnits='\"PIXEL\"' size='200 100' "
        "scaleMode='\"PIXEL\"'/>",
        "<LayoutGroup><Layout align='\"LEFT\" \"BOTTOM\"' size='50 20' scaleMode='\"NONE\"'/>" +
            box("Inner") + "</LayoutGroup>"));
    s->context().setSurface({800, 600});
    const auto &m = itemOf(*s, "Inner")->worldTransform.m;
    // Outer centre: x = (W - 200 px)/2, y = (2 - 100 px)/2.
    const float ox = (kWidth - 200 * kMpp) / 2, oy = (2.0f - 100 * kMpp) / 2;
    // Inner size WORLD -> the parent's PIXEL: 50 x 20 px, at the parent's
    // lower-left corner. scaleMode NONE keeps the parent's pixel scale.
    CHECK(m[12] == doctest::Approx(ox - (200 - 50) * kMpp / 2));
    CHECK(m[13] == doctest::Approx(oy - (100 - 20) * kMpp / 2));
    CHECK(m[0] == doctest::Approx(kMpp));
    CHECK(m[5] == doctest::Approx(kMpp));
  }

  SUBCASE("STRETCH keeps the aspect ratio") {
    auto s = session(hud("<Layout sizeUnits='\"FRACTION\"' size='0.5 0.5' "
                         "scaleMode='\"FRACTION\" \"STRETCH\"'/>",
                         box("B")));
    s->context().setSurface({800, 600});
    const auto &m = itemOf(*s, "B")->worldTransform.m;
    CHECK(m[0] == doctest::Approx(0.5f * kWidth));
    CHECK(m[5] == doctest::Approx(0.5f * kWidth));
  }
}

TEST_CASE("Layout: the surface size and LayoutGroup.viewport set the pixel scale") {
  auto s = session(hud("<Layout scaleMode='\"PIXEL\"'/>",
                       box("Full") +
                           "<LayoutGroup><Viewport containerField='viewport' "
                           "clipBoundary='0 0.5 0 1'/><Layout sizeUnits='\"FRACTION\"'/>" +
                           box("Half") + "</LayoutGroup>"));
  auto &ctx = s->context();
  auto &ex = s->extractor();
  ctx.setSurface({800, 600});
  const RenderItem *full = itemOf(*s, "Full");
  const RenderItem *half = itemOf(*s, "Half");
  REQUIRE(full);
  REQUIRE(half);
  CHECK(full->worldTransform.m[0] == doctest::Approx(kMpp));
  // The left half is 400 x 600 px: the ortho view is 2 x 3 metres there.
  CHECK(half->viewport == ViewportFractions{0, 0.5f, 0, 1});
  CHECK(half->worldTransform.m[0] == doctest::Approx(2.0f));
  CHECK(half->worldTransform.m[5] == doctest::Approx(3.0f));

  // A smaller surface: the PIXEL scale doubles and delta() publishes it.
  ctx.setSurface({400, 300});
  ctx.tick(1);
  const auto d = ex.delta();
  bool updated = false;
  for (RenderItemId id : d.updatedTransform)
    if (ex.item(id).path.back()->getDEF() == "Full") {
      updated = true;
      CHECK(ex.item(id).worldTransform.m[0] == doctest::Approx(2.0f / 300.0f));
    }
  CHECK(updated);
}

TEST_CASE("LayoutLayer: its rectangle clips its content, nested viewports included (36.4.3)") {
  auto s = session(
      "<LayerSet order='0 1'><LayoutLayer>"
      "<Layout DEF='L' align='\"RIGHT\" \"BOTTOM\"' sizeUnits='\"PIXEL\"' size='200 150' "
      "offsetUnits='\"FRACTION\"' offset='0 0.25'/>" +
      box("Inside") +
      "<LayoutGroup><Viewport containerField='viewport' clipBoundary='0 0.5 0 1'/>" +
      box("Nested") + "</LayoutGroup></LayoutLayer></LayerSet>" + box("Outside"));
  auto &ctx = s->context();
  auto &ex = s->extractor();
  ctx.setSurface({800, 600});
  // 200 x 150 px against the right edge, lifted a quarter of the height.
  const ViewportFractions rect{0.75f, 1.0f, 0.25f, 0.5f};
  // itemOf() takes a fresh snapshot, so keep copies, not item pointers.
  const RenderItem *found = itemOf(*s, "Inside");
  REQUIRE(found);
  const ViewportFractions inside = found->clip;
  CHECK(found->viewport.full());
  CHECK(inside.left == doctest::Approx(rect.left));
  CHECK(inside.right == doctest::Approx(rect.right));
  CHECK(inside.bottom == doctest::Approx(rect.bottom));
  CHECK(inside.top == doctest::Approx(rect.top));
  // A viewport inside the layer remaps the projection, but the layer still clips.
  found = itemOf(*s, "Nested");
  REQUIRE(found);
  const ViewportFractions nestedViewport = found->viewport;
  CHECK(nestedViewport == ViewportFractions{0, 0.5f, 0, 1});
  CHECK(found->clip.left == doctest::Approx(rect.left));
  found = itemOf(*s, "Outside");
  REQUIRE(found);
  CHECK(found->clip.full());

  const auto px = clipRegion(inside, 800, 600);
  CHECK(px == ViewportRegion{600, 150, 200, 150, 200.0f / 150.0f});
  CHECK(intersect(px, viewportRegion(nestedViewport, 800, 600)).empty());

  SUBCASE("a smaller surface moves a PIXEL rectangle and replaces the baseline") {
    ctx.setSurface({400, 300});
    ctx.tick(1);
    const auto d = ex.delta();
    CHECK(d.removed.size() == 3);
    bool found = false;
    for (RenderItemId id : d.added)
      if (ex.item(id).path.back()->getDEF() == "Inside") {
        found = true;
        CHECK(ex.item(id).clip.left == doctest::Approx(0.5f));
        CHECK(ex.item(id).clip.top == doctest::Approx(0.75f));
      }
    CHECK(found);
  }
  SUBCASE("a Layout edit replaces the baseline with the new rectangle") {
    ctx.postEvent(s->scene().resolve("L").get(), "size", std::any(MFFloat{100, 150}));
    ctx.tick(1);
    const auto d = ex.delta();
    CHECK(d.removed.size() == 3);
    bool found = false;
    for (RenderItemId id : d.added)
      if (ex.item(id).path.back()->getDEF() == "Inside") {
        found = true;
        CHECK(ex.item(id).clip.left == doctest::Approx(0.875f));
      }
    CHECK(found);
  }
  SUBCASE("a delta with nothing changed keeps the baseline") {
    ctx.tick(1);
    CHECK(ex.delta().removed.empty());
  }
}

TEST_CASE("ScreenGroup keeps one unit per pixel while the camera moves") {
  auto s = session(
      "<Viewpoint DEF='VP' position='0 0 10' fieldOfView='0.7854'/>"
      "<ScreenGroup>" + box("Px") + "</ScreenGroup>");
  auto &ctx = s->context();
  auto &ex = s->extractor();
  ctx.setSurface({800, 600});
  const float mpp10 = 2.0f * 10.0f * std::tan(0.7854f / 2) / 600.0f;
  const RenderItem *px = itemOf(*s, "Px");
  REQUIRE(px);
  CHECK(px->worldTransform.m[0] == doctest::Approx(mpp10));
  CHECK(px->worldTransform.m[5] == doctest::Approx(mpp10));
  CHECK(px->worldTransform.m[12] == doctest::Approx(0));

  // Twice as far away: twice the metres a pixel, so the same size on screen.
  auto vp = s->scene().resolve("VP");
  ctx.postEvent(vp.get(), "position", std::any(SFVec3f{0, 0, 20}));
  ctx.tick(1);
  const auto d = ex.delta();
  REQUIRE(!d.updatedTransform.empty());
  CHECK(ex.item(d.updatedTransform.front()).worldTransform.m[0] ==
        doctest::Approx(2 * mpp10));
}

TEST_CASE("Off-axis Billboard ScreenGroup retains screen axes, pixel size and picking") {
  auto s = session(
      "<Viewpoint DEF='V' position='0 0 10' orientation='0 0 1 0.35' fieldOfView='1.5707963'/>"
      "<Transform translation='4 0 0'><Billboard DEF='Aim' axisOfRotation='0 0 0'><ScreenGroup>"
      "<Shape DEF='Label'><Box size='20 12 0.01'/></Shape></ScreenGroup></Billboard></Transform>");
  auto &ctx = s->context();
  ctx.setSurface({800, 600});
  const auto verify = [&](float depth) {
    const auto *label = itemOf(*s, "Label");
    REQUIRE(label);
    const auto camera = s->extractor().camera();
    const auto eyeFrame = camera.viewMatrix * label->worldTransform;
    const float mpp = 2.0f * depth / 600.0f;
    const auto x = eyeFrame.transformDirection({1, 0, 0});
    const auto y = eyeFrame.transformDirection({0, 1, 0});
    CHECK(x.x == doctest::Approx(mpp));
    CHECK(std::abs(x.y) < 1.0e-5f);
    CHECK(std::abs(x.z) < 1.0e-5f);
    CHECK(std::abs(y.x) < 1.0e-5f);
    CHECK(y.y == doctest::Approx(mpp));
    CHECK(std::abs(y.z) < 1.0e-5f);
    const auto origin = label->worldTransform.transformPoint({0, 0, 0});
    CHECK(origin == SFVec3f{4, 0, 0});
    const auto eye = ctx.cameraWorldPosition();
    const auto eyeToWorld = camera.viewMatrix.inverse();
    const auto rayAtPixelOffset = [&](float xPixels) {
      const auto point = eyeToWorld.transformPoint(
          vec3::add(eyeFrame.transformPoint({0, 0, 0}), {xPixels * mpp, 0, 0}));
      return Ray{eye, vec3::normalize(vec3::sub(point, eye))};
    };
    const auto hit = ctx.pick(rayAtPixelOffset(9.5f));
    REQUIRE(hit.hit);
    CHECK(hit.node->getDEF() == "Label");
    CHECK_FALSE(ctx.pick(rayAtPixelOffset(10.5f)).hit);
  };
  verify(10.0f);
  auto vp = s->scene().resolve("V");
  REQUIRE(vp);
  ctx.postEvent(vp.get(), "position", SFVec3f{0, 0, 20});
  ctx.tick(1);
  CHECK(!s->extractor().delta().updatedTransform.empty());
  verify(20.0f);

  const auto aim = s->scene().resolve("Aim");
  REQUIRE(aim);
  ctx.postEvent(aim.get(), "axisOfRotation", SFVec3f{0, 1, 0});
  ctx.tick(2);
  CHECK(!s->extractor().delta().updatedTransform.empty());
  const auto *label = itemOf(*s, "Label");
  REQUIRE(label);
  const auto rotated = s->extractor().camera().viewMatrix * label->worldTransform;
  CHECK(std::abs(rotated.transformDirection({1, 0, 0}).z) > 1.0e-3f);
}

TEST_CASE("ScreenGroup derives child bounds and keeps picking in its live pixel frame") {
  auto s = session(
      "<Viewpoint DEF='V' position='0 0 10' fieldOfView='1.5707963'/>"
      "<ScreenGroup DEF='Screen' bboxSize='24 16 4'><Shape DEF='Panel'>"
      "<Box size='20 12 0.01'/></Shape></ScreenGroup>");
  auto &ctx = s->context();
  const auto screen = s->scene().resolve("Screen");
  const auto viewer = s->scene().resolve("V");
  REQUIRE(screen);
  REQUIRE(viewer);
  CHECK(ctx.localBounds(screen.get()).size() == SFVec3f{24, 16, 4});
  ctx.setSurface({800, 600});
  ctx.postEvent(screen.get(), "bboxSize", SFVec3f{-1, -1, -1});
  ctx.tick(1);
  const auto local = ctx.localBounds(screen.get()).size();
  CHECK(local.x == doctest::Approx(20));
  CHECK(local.y == doctest::Approx(12));
  CHECK(local.z == doctest::Approx(0.01));

  const auto checkBounds = [&](float depth, float height) {
    const auto bounds = ctx.visibleSceneBounds();
    REQUIRE_FALSE(bounds.empty);
    CHECK(bounds.size().x == doctest::Approx(20 * 2 * depth / height));
    CHECK(bounds.size().y == doctest::Approx(12 * 2 * depth / height));
  };
  const auto edgeRay = [&] {
    const auto eye = ctx.cameraWorldPosition();
    return Ray{eye, vec3::normalize(vec3::sub({0.25f, 0, 0}, eye))};
  };
  checkBounds(10, 600);
  CHECK(ctx.pick(edgeRay()).hit);
  ctx.setSurface({1600, 1200});
  ctx.tick(2);
  checkBounds(10, 1200);
  CHECK_FALSE(ctx.pick(edgeRay()).hit);
  ctx.postEvent(viewer.get(), "position", SFVec3f{0, 0, 20});
  ctx.tick(3);
  checkBounds(20, 1200);
  CHECK(ctx.pick(edgeRay()).hit);
}

TEST_CASE("ScreenFontStyle text is sized in points on screen") {
  auto s = session(
      "<Viewpoint position='0 0 10'/>"
      "<Shape DEF='Label'><Text string='\"Hi\"'><ScreenFontStyle pointSize='12'/></Text></Shape>"
      "<Shape DEF='World'><Text string='\"Hi\"'><FontStyle size='12'/></Text></Shape>");
  s->context().setSurface({800, 600, 2.0f});
  const float mpp10 = 2.0f * 10.0f * std::tan(0.7854f / 2) / 600.0f;
  const RenderItem *label = itemOf(*s, "Label");
  const RenderItem *world = itemOf(*s, "World");
  REQUIRE(label);
  REQUIRE(world);
  // The glyphs are laid out in points; one point is pixelsPerPoint pixels.
  CHECK(label->worldTransform.m[0] == doctest::Approx(mpp10 * 2.0f));
  CHECK(world->worldTransform.m[0] == doctest::Approx(1.0f));
}

TEST_CASE("Picking a HUD button laid out in pixels, and its TouchSensor frame") {
  auto s = session(hud(
      "<Layout align='\"RIGHT\" \"BOTTOM\"' offsetUnits='\"PIXEL\"' offset='-20 20' "
      "sizeUnits='\"PIXEL\"' size='60 40' scaleMode='\"PIXEL\"'/>",
      "<TouchSensor DEF='TS'/><Shape DEF='Button'><Box size='60 40 1'/></Shape>"));
  auto &ctx = s->context();
  auto &ex = s->extractor();
  ctx.setSurface({800, 600});
  ctx.tick(1);
  const auto layers = ex.layers();
  REQUIRE(layers.size() == 1);
  const ViewportRegion region = viewportRegion(layers[0].viewport, 800, 600);
  // The button's centre: 30 + 20 px in from the right, 20 + 20 px up from the bottom.
  const Ray onButton = cameraRay(layers[0].camera, region, 800 - 50, 40);
  const Ray offButton = cameraRay(layers[0].camera, region, 800 - 100, 40);
  const PickResult hit = ctx.pick(onButton);
  REQUIRE(hit.hit);
  CHECK(hit.node->getDEF() == "Button");
  CHECK(!ctx.pick(offButton).hit);

  // The TouchSensor's frame is the layout frame: the hit point comes back in
  // button pixels, measured from the button's centre.
  const Mat4 frame = ctx.worldOf(s->scene().resolve("TS").get(), hit.path);
  const SFVec3f local = frame.inverse().transformPoint(hit.point);
  CHECK(local.x == doctest::Approx(0).epsilon(0.01));
  CHECK(local.y == doctest::Approx(0).epsilon(0.01));
  CHECK(local.z == doctest::Approx(0.5f));
  CHECK(frame.m[0] == doctest::Approx(itemOf(*s, "Button")->worldTransform.m[0]));
}

TEST_CASE("A ProximitySensor sized in HUD pixels sits in the layout frame") {
  // 100 px box at the left edge: 0.33 m wide around x = -1.17, so the camera at
  // x = 0 is outside it. In the authored frame it would be a 100 m box around 0.
  auto s = session(hud("<Layout align='\"LEFT\"' sizeUnits='\"PIXEL\"' size='100' "
                       "scaleMode='\"PIXEL\"'/>",
                       "<ProximitySensor DEF='PS' size='100 100 100'/>" + box("B")));
  auto &ctx = s->context();
  ctx.setSurface({800, 600});
  ctx.tick(1);
  ctx.tick(2);
  auto ps = s->scene().resolve("PS");
  REQUIRE(ps);
  CHECK(!layering::read<bool>(*ps, "isActive", true));
  // Control: the same sensor without a layout surrounds the camera.
  auto plain = session(hud("", "<ProximitySensor DEF='PS' size='100 100 100'/>" + box("B")));
  plain->context().setSurface({800, 600});
  plain->context().tick(1);
  plain->context().tick(2);
  CHECK(layering::read<bool>(*plain->scene().resolve("PS"), "isActive", false));
  // The frame the sensor uses is the item's layout frame.
  const Mat4 frame = ctx.frameOf(ps.get());
  CHECK(frame.m[0] == doctest::Approx(kMpp));
  CHECK(frame.m[12] == doctest::Approx(-(kWidth - 100 * kMpp) / 2));
}
