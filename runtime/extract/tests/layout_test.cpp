// layout_test.cpp — §36 Layout component frames in the render feed and in
// picking: LayoutLayer (default OrthoViewpoint), Layout align / offset / size /
// scaleMode in FRACTION and PIXEL units, WORLD inheritance, nested layouts,
// LayoutGroup.viewport, ScreenGroup and ScreenFontStyle, surface and camera
// changes through delta(), and pointing-sensor hit points under a layout.
#include "EnvironmentLight.hpp"
#include "LocalFogSystem.hpp"
#include "RuntimeSession.hpp"
#include "RenderPlacement.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/Layout.hpp"
#include "x3d/nodes/LayoutGroup.hpp"
#include "x3d/nodes/LayoutLayer.hpp"
#include "x3d/nodes/LinePickSensor.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include "x3d/nodes/X3DViewportNode.hpp"

#include "doctest/doctest.h"

#include <algorithm>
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
  // itemOf() takes a fresh snapshot, so keep copies, not item pointers.
  REQUIRE(itemOf(*s, "Full"));
  const RenderItem full = *itemOf(*s, "Full");
  REQUIRE(itemOf(*s, "Half"));
  const RenderItem half = *itemOf(*s, "Half");
  CHECK(full.worldTransform.m[0] == doctest::Approx(kMpp));
  // The left half is 400 x 600 px: the ortho view is 2 x 3 metres there.
  CHECK(half.viewport == ViewportFractions{0, 0.5f, 0, 1});
  CHECK(half.worldTransform.m[0] == doctest::Approx(2.0f));
  CHECK(half.worldTransform.m[5] == doctest::Approx(3.0f));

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

TEST_CASE("Layout: public defaults, inherited metadata and live NULL group references") {
  namespace nodes = x3d::nodes;
  const nodes::Layout defaults;
  CHECK_FALSE(defaults.getMetadata());
  CHECK(defaults.getAlign() == std::vector{LayoutAlignChoices::CENTER, LayoutAlignChoices::CENTER});
  CHECK(defaults.getOffset() == MFFloat{0, 0});
  CHECK(defaults.getOffsetUnits() == std::vector{LayoutUnitsChoices::WORLD, LayoutUnitsChoices::WORLD});
  CHECK(defaults.getSize() == MFFloat{1, 1});
  CHECK(defaults.getSizeUnits() == std::vector{LayoutUnitsChoices::WORLD, LayoutUnitsChoices::WORLD});
  CHECK(defaults.getScaleMode() == std::vector{LayoutScaleModeChoices::NONE, LayoutScaleModeChoices::NONE});

  auto s = session(hud("<Layout size='0.5'/>",
                       "<LayoutGroup DEF='Panel'><Layout DEF='ChildLayout' scaleMode='\"PIXEL\"'>"
                       "<MetadataString DEF='Description' name='purpose'/></Layout>"
                       "<Viewport DEF='Region' containerField='viewport' clipBoundary='0 0.5 0 1'/>" +
                           box("PanelShape") + "</LayoutGroup><LayoutGroup>" +
                           box("Inherited") + "</LayoutGroup>"));
  auto &ctx = s->context();
  ctx.setSurface({800, 600});
  const auto layout = std::dynamic_pointer_cast<nodes::X3DLayoutNode>(s->scene().resolve("ChildLayout"));
  REQUIRE(layout);
  CHECK(dynamic_cast<const nodes::X3DChildNode *>(layout.get()));
  REQUIRE(layout->getMetadata());
  CHECK(layout->getMetadata() == s->scene().resolve("Description"));

  auto panel = std::dynamic_pointer_cast<nodes::LayoutGroup>(s->scene().resolve("Panel"));
  REQUIRE(panel);
  CHECK(panel->getLayout() == layout);
  CHECK(std::dynamic_pointer_cast<nodes::X3DViewportNode>(panel->getViewport()));
  CHECK(nodes::LayoutGroup::acceptableLayoutNodeTypes() == std::vector<std::string>{"X3DLayoutNode"});
  CHECK(nodes::LayoutGroup::acceptableViewportNodeTypes() == std::vector<std::string>{"X3DViewportNode"});

  const auto *initial = itemOf(*s, "PanelShape");
  REQUIRE(initial);
  CHECK(initial->viewport.right < 1.0f);
  const auto initialViewport = initial->viewport;
  const float initialScale = initial->worldTransform.m[0];
  auto &ex = s->extractor();
  const auto published = [&](const RenderDelta &delta, std::string_view def) -> const RenderItem * {
    for (const auto id : delta.added) {
      const auto &item = ex.item(id);
      if (item.path.back()->getDEF() == def) return &item;
    }
    return nullptr;
  };

  REQUIRE(ctx.writeField(panel.get(), "layout", SFNode{}) == FieldWriteResult::Ok);
  ctx.tick(1);
  const auto layoutDelta = ex.delta();
  CHECK_FALSE(layoutDelta.removed.empty());
  const auto *withoutLayout = published(layoutDelta, "PanelShape");
  REQUIRE(withoutLayout);
  CHECK(withoutLayout->viewport == initialViewport);
  CHECK(withoutLayout->worldTransform.m[0] > initialScale);
  CHECK_FALSE(panel->getLayout());

  REQUIRE(ctx.writeField(panel.get(), "viewport", SFNode{}) == FieldWriteResult::Ok);
  ctx.tick(2);
  const auto viewportDelta = ex.delta();
  CHECK_FALSE(viewportDelta.removed.empty());
  const auto *cleared = published(viewportDelta, "PanelShape");
  const auto *inherited = published(viewportDelta, "Inherited");
  REQUIRE(cleared);
  REQUIRE(inherited);
  CHECK_FALSE(panel->getViewport());
  CHECK(cleared->viewport == inherited->viewport);
  CHECK(cleared->worldTransform.m == inherited->worldTransform.m);
}

TEST_CASE("LayoutLayer: child edits retain the viewport and picking filter") {
  namespace nodes = x3d::nodes;
  const auto sensor = [](std::string_view name, std::string_view type) {
    return "<LinePickSensor DEF='" + std::string(name) + "' objectType='\"" + std::string(type) +
           "\"'><IndexedLineSet containerField='pickingGeometry' coordIndex='0 1 -1'>"
           "<Coordinate point='-5 0 0 5 0 0'/></IndexedLineSet>"
           "<Transform USE='Target' containerField='pickTarget'/></LinePickSensor>";
  };
  auto s = session("<LayerSet order='1'><LayoutLayer DEF='HUD' objectType='\"TERRAIN\"'>"
                   "<Viewport containerField='viewport' clipBoundary='0 0.5 0 1'/>"
                   "<Transform DEF='Target'>" + box("TargetShape") + "</Transform>" +
                   sensor("Terrain", "TERRAIN") + sensor("Water", "WATER") +
                   "</LayoutLayer></LayerSet>");
  auto &ctx = s->context();
  auto &ex = s->extractor();
  ctx.setSurface({800, 600});
  const auto layer = std::dynamic_pointer_cast<nodes::LayoutLayer>(s->scene().resolve("HUD"));
  const auto target = s->scene().resolve("Target");
  const auto terrain = std::dynamic_pointer_cast<nodes::LinePickSensor>(s->scene().resolve("Terrain"));
  const auto water = std::dynamic_pointer_cast<nodes::LinePickSensor>(s->scene().resolve("Water"));
  REQUIRE(layer);
  REQUIRE(target);
  REQUIRE(terrain);
  REQUIRE(water);

  ctx.tick(1);
  const auto *initial = itemOf(*s, "TargetShape");
  REQUIRE(initial);
  CHECK(initial->viewport == ViewportFractions{0, 0.5f, 0, 1});
  CHECK(terrain->getIsActive());
  CHECK_FALSE(water->getIsActive());

  REQUIRE(ctx.writeField(layer.get(), "removeChildren", MFNode{target}) == FieldWriteResult::Ok);
  ctx.tick(2);
  const auto removal = ex.delta();
  CHECK(removal.removed.size() == 1);
  CHECK(removal.added.empty());
  // §38.3.2 still evaluates direct pickTarget references. The target has no
  // enclosing LayoutLayer at this point, so both sensors can intersect it.
  CHECK(terrain->getIsActive());
  CHECK(water->getIsActive());

  REQUIRE(ctx.writeField(layer.get(), "addChildren", MFNode{target, target}) == FieldWriteResult::Ok);
  ctx.tick(3);
  const auto addition = ex.delta();
  REQUIRE(addition.added.size() == 1);
  CHECK(ex.item(addition.added.front()).viewport == ViewportFractions{0, 0.5f, 0, 1});
  CHECK(terrain->getIsActive());
  CHECK_FALSE(water->getIsActive());
}

TEST_CASE("Layout regions stay at their viewport coordinates during viewpoint and viewer changes") {
  auto s = session(
      "<LayerSet activeLayer='1' order='1'><LayoutLayer DEF='HUD'>"
      "<Viewport containerField='viewport' clipBoundary='0.25 0.75 0.25 0.75'/>"
      "<Layout align='\"RIGHT\" \"TOP\"' sizeUnits='\"FRACTION\"' size='0.5'/>"
      "<OrthoViewpoint DEF='Initial'/>"
      "<OrthoViewpoint DEF='Shifted' position='4 -3 12' orientation='0 0 1 0.6' "
      "fieldOfView='1 2 5 8' nearDistance='2' farDistance='8'/>"
      "<Viewpoint DEF='Perspective' position='0 0 -5' orientation='0 1 0 1' fieldOfView='0.48'/>"
      "<LayoutGroup><Layout align='\"LEFT\" \"BOTTOM\"' sizeUnits='\"PIXEL\"' size='40 20' "
      "scaleMode='\"FRACTION\"'/>" +
      box("Panel") + "</LayoutGroup></LayoutLayer></LayerSet>");
  auto &ctx = s->context();
  auto &ex = s->extractor();
  const auto layer = s->scene().resolve("HUD");
  REQUIRE(layer);
  const auto check = [&](int width, int height, const RenderDelta &delta) {
    const auto layers = ex.layers();
    REQUIRE(layers.size() == 1);
    const auto &cam = layers.front().camera;
    const auto region = viewportRegion(layers.front().viewport, width, height);
    const float x = region.x + 0.5f * region.width + 20;
    const float y = region.y + 0.5f * region.height + 10;
    const RenderItem *panel = nullptr;
    for (const auto *ids : {&delta.added, &delta.updatedTransform}) {
      for (const auto id : *ids) {
        const auto &item = ex.item(id);
        if (item.path.back()->getDEF() == "Panel") panel = &item;
      }
    }
    REQUIRE(panel);
    const auto ray = cameraRay(cam, region, x, y);
    const auto eyePoint = cam.viewMatrix.transformPoint(panel->worldTransform.transformPoint({0, 0, 0}));
    const auto origin = cam.viewMatrix.transformPoint(ray.origin);
    const auto direction = cam.viewMatrix.transformDirection(ray.direction);
    const float depth = (eyePoint.z - origin.z) / direction.z;
    CHECK(eyePoint.z < -cam.nearPlane);
    CHECK(eyePoint.z > -cam.farPlane);
    CHECK(eyePoint.x == doctest::Approx(origin.x + depth * direction.x).epsilon(0.0001));
    CHECK(eyePoint.y == doctest::Approx(origin.y + depth * direction.y).epsilon(0.0001));
    CHECK(ctx.pick(ray, layer.get()).hit);
    CHECK_FALSE(ctx.pick(cameraRay(cam, region, x + 25, y), layer.get()).hit);
  };

  ctx.setSurface({800, 600});
  ctx.tick(1);
  CHECK(ctx.boundViewpoint(layer.get()) == s->scene().resolve("Initial").get());
  check(800, 600, ex.fullSnapshot());

  const auto shifted = s->scene().resolve("Shifted");
  REQUIRE(shifted);
  REQUIRE(ctx.writeField(shifted.get(), "set_bind", true) == FieldWriteResult::Ok);
  ctx.tick(2);
  CHECK(ctx.boundViewpoint(layer.get()) == shifted.get());
  check(800, 600, ex.delta());

  const auto perspective = s->scene().resolve("Perspective");
  REQUIRE(perspective);
  REQUIRE(ctx.writeField(perspective.get(), "set_bind", true) == FieldWriteResult::Ok);
  ctx.setSurface({600, 1000});
  ctx.tick(3);
  CHECK(ctx.boundViewpoint(layer.get()) == perspective.get());
  check(600, 1000, ex.delta());

  REQUIRE(ctx.setViewerWorldPose(Mat4::translation({-5, 4, 0}) *
                                 Mat4::rotation(SFRotation{0, 1, 0, -0.7f})));
  ctx.tick(4);
  check(600, 1000, ex.delta());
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

TEST_CASE("indexed asymmetric walls size ScreenGroup and Layout independently") {
  auto s = session("<ScreenGroup>" + box("Px") + "</ScreenGroup>"
                   "<LayoutGroup><Layout scaleMode='&quot;PIXEL&quot; &quot;PIXEL&quot;'/>" +
                   box("Panel") + "</LayoutGroup>");
  auto &ex = s->extractor();
  Mat4 p{{2,0,0,0, 0,4,0,0, 0.5f,-0.25f,0,-1, 0,0,1,0}};
  const std::array clips{p * Mat4::translation({0,0,-6}), p * Mat4::translation({0,0,-8})};
  std::array sizes{ViewPixels{600,300}, ViewPixels{400,400}};
  REQUIRE(s->setViewVolumes(clips, {}, ClipDepth::ZeroToOne, sizes));
  for (unsigned i : {0u, 1u}) {
    auto d = ex.fullSnapshot(i);
    REQUIRE(d.added.size() == 2);
    for (auto id : d.added) {
      const auto &item = ex.item(id);
      const auto &m = item.worldTransform.m;
      const bool panel = item.path.back()->getDEF() == "Panel";
      const float depth = panel ? 10.f : (i ? 8.f : 6.f);
      CHECK(m[0] == doctest::Approx(depth / sizes[i].width));
      CHECK(m[5] == doctest::Approx(depth / (2 * sizes[i].height)));
      if (panel) CHECK(m[12] == doctest::Approx(2.5));
    }
  }
  sizes[1].width = 800;
  REQUIRE(s->setViewVolumes(clips, {}, ClipDepth::ZeroToOne, sizes));
  CHECK_FALSE(ex.delta(1).added.empty());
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
  REQUIRE(itemOf(*s, "Label"));
  const Mat4 label = itemOf(*s, "Label")->worldTransform;
  REQUIRE(itemOf(*s, "World"));
  const Mat4 world = itemOf(*s, "World")->worldTransform;
  // The glyphs are laid out in points; one point is pixelsPerPoint pixels.
  CHECK(label.m[0] == doctest::Approx(mpp10 * 2.0f));
  CHECK(world.m[0] == doctest::Approx(1.0f));
}

TEST_CASE("ScreenFontStyle scales row and column baselines with surface density") {
  auto s = session(hud("",
      R"(<Shape DEF='Rows'><Text string='"H" "H" "H"'><ScreenFontStyle DEF='RowFont'
           pointSize='12' spacing='1.5'/></Text></Shape>
         <Shape DEF='Columns'><Text string='"H" "H" "H"'><ScreenFontStyle
           pointSize='8' spacing='2' horizontal='false' leftToRight='false'/></Text></Shape>)"));
  auto &ctx = s->context();
  auto &ex = s->extractor();
  const auto pitch = [&](const RenderItem &item, bool horizontal, float expected) {
    REQUIRE(item.mesh);
    REQUIRE(item.mesh->positions.size() == 12);
    for (std::size_t i : {4u, 8u}) {
      const auto &p = item.mesh->positions;
      const auto &a = p[i - 4], &b = p[i];
      const auto step = item.worldTransform.transformDirection({b.x - a.x, b.y - a.y, b.z - a.z});
      CHECK((horizontal ? step.y : step.x) == doctest::Approx(expected * kMpp));
      CHECK((horizontal ? step.x : step.y) == doctest::Approx(0));
    }
  };
  ctx.setSurface({800, 600, 1.0f});
  ctx.tick(1);
  const auto baseline = ex.fullSnapshot();
  REQUIRE(baseline.added.size() == 2);
  for (const auto id : baseline.added) {
    const auto &item = ex.item(id);
    const bool horizontal = item.path.back()->getDEF() == "Rows";
    pitch(item, horizontal, horizontal ? -18.0f : -16.0f);
  }
  for (const float ppp : {4.0f / 3.0f, 2.0f}) {
    ctx.setSurface({800, 600, ppp});
    ctx.tick(1 + ppp);
    const auto delta = ex.delta();
    REQUIRE(delta.updatedTransform.size() == 2);
    for (const auto id : delta.updatedTransform) {
      const auto &item = ex.item(id);
      const bool horizontal = item.path.back()->getDEF() == "Rows";
      pitch(item, horizontal, (horizontal ? -18.0f : -16.0f) * ppp);
    }
  }

  const auto font = s->scene().resolve("RowFont");
  REQUIRE(font);
  REQUIRE(ctx.writeField(font.get(), "topToBottom", false) == FieldWriteResult::Ok);
  ctx.tick(4);
  const auto *reversed = itemOf(*s, "Rows");
  REQUIRE(reversed);
  pitch(*reversed, true, 36);

  REQUIRE(ctx.writeField(font.get(), "spacing", SFFloat{0}) == FieldWriteResult::Ok);
  ctx.tick(5);
  const auto *rows = itemOf(*s, "Rows");
  REQUIRE(rows);
  pitch(*rows, true, 0);
}

TEST_CASE("ScreenFontStyle sends font fallback, style and language to the glyph backend") {
  auto doc = x3d::codec::parseDocument(
      R"(<X3D profile='Full' version='4.0'><Scene>
      <Shape DEF='Label'><Text string='"HH"'><ScreenFontStyle family='"Absent" "Selected"'
        style='BOLDITALIC' language='zh-Hant' pointSize='10' justify='"" "BEGIN"'/>
      </Text></Shape></Scene></X3D>)");
  std::vector<FontKey> requests;
  SessionOptions options;
  options.meshOptions.fontMetrics = [&](const FontKey &key) {
    requests.push_back(key);
    if (key.family != "Selected") return GlyphResult{};
    GlyphMetrics metrics;
    metrics.advanceEm = 0.6f;
    metrics.hasAtlasUv = true;
    metrics.atlas = 42;
    metrics.u1 = metrics.v1 = 0.5f;
    return GlyphResult::makeReady(metrics);
  };
  auto s = RuntimeSession::create(std::move(doc), std::move(options));
  const auto *item = itemOf(*s, "Label");
  REQUIRE(item);
  REQUIRE(item->mesh);
  REQUIRE(item->mesh->positions.size() == 8);
  CHECK(item->mesh->positions.front().x == doctest::Approx(0));
  CHECK(item->mesh->positions[2].y == doctest::Approx(0));
  REQUIRE(item->mesh->atlas);
  CHECK(*item->mesh->atlas == 42);
  REQUIRE_FALSE(requests.empty());
  CHECK(std::ranges::any_of(requests, [](const FontKey &key) { return key.family == "Absent"; }));
  CHECK(std::ranges::any_of(requests, [](const FontKey &key) {
    return key.family == "Selected" && key.codepoint == U'H';
  }));
  CHECK(std::ranges::all_of(requests, [](const FontKey &key) {
    return key.style == "BOLDITALIC" && key.language == "zh-Hant";
  }));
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

TEST_CASE("lights, projectors and fogs share the layout frame of the content beside them") {
  for (const std::string open : {"<LayoutGroup><Layout containerField='layout' align='\"LEFT\" \"BOTTOM\"' offset='.25 0' size='.5 .5'/>",
                                 "<Transform translation='3 0 0'><ScreenGroup>"}) {
    CAPTURE(open);
    const bool screen = open.starts_with("<Transform");
    auto s = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.1'><Scene><LayerSet activeLayer='1' order='1'><LayoutLayer><Layout containerField='layout'/>" +
        open + "<PointLight location='1 0 0'/><EnvironmentLight/><TextureProjector location='1 0 0'/>"
        "<LocalFog visibilityRange='1'/><Shape><Box/></Shape>" + (screen ? "</ScreenGroup></Transform>" : "</LayoutGroup>") +
        "</LayoutLayer></LayerSet></Scene></X3D>"));
    s->tick(0);
    const auto &extractor = s->extractor();
    const auto check = [&] {
      REQUIRE(extractor.placementOrder().size() == 1);
      const Mat4 world = extractor.item(extractor.placementOrder()[0]).worldTransform;
      const SFVec3f at = world.transformPoint({1, 0, 0}), origin = world.transformPoint({0, 0, 0});
      REQUIRE(extractor.snapshotLights().size() == 1);
      CHECK(extractor.snapshotLights()[0].worldLocation == at);
      CHECK(s->extractor().environmentLights().at(0).worldOrigin == origin);
      CHECK(s->extractor().projectors().at(0).worldLocation == at);
      REQUIRE(extractor.snapshotLocalFogs().size() == 1);
      CHECK(extractor.snapshotLocalFogs()[0].visibilityRange ==
            doctest::Approx(LocalFogSystem::worldScale(world)));
      return at;
    };
    s->fullSnapshot();
    const SFVec3f before = check();
    // A new surface size moves the content, and its lights with it.
    s->context().setSurface({400, 200});
    s->tick(1);
    CHECK(s->delta().lightsChanged);
    CHECK_FALSE(check() == before);
  }
}
