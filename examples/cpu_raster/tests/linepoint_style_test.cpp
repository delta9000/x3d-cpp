// linepoint_style_test.cpp — §12.4.4 LineProperties /
// §12.4.7 PointProperties reach the seam (MaterialDesc::line / ::point) and
// the line/point raster honours them. Before the fix every IndexedLineSet drew
// 1px and every PointSet a single pixel regardless of the authored properties.
#include "MaterialSystem.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "cpuraster/SceneRender.hpp"
#include "cpuraster/Framebuffer.hpp"
#include "cpuraster/Rasterizer.hpp"
#include "cpuraster/glsl.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include <cmath>
#include <cstdio>
#include <memory>
#include <vector>

using namespace x3d::cpuraster;
namespace g = x3d::cpuraster::glsl;
namespace ex = x3d::runtime::extract;
using namespace x3d::core;
using namespace x3d::nodes;

static int failures = 0;
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

static void setF(const std::shared_ptr<X3DNode> &n, const char *nm, std::any v) {
  for (auto &f : n->fields())
    if (f.x3dName == nm && f.set) {
      f.set(*n, v);
      return;
    }
}

// Count pixels that differ from a black clear.
static int covered(Framebuffer &fb) {
  int n = 0;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      g::vec4 c = fb.colorAt(x, y);
      if (c.x + c.y + c.z > 0.05f) ++n;
    }
  return n;
}

static std::vector<Vertex> hline() {
  return {
      {{-0.5f, -0.5f, 0.0f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
      {{ 0.5f, -0.5f, 0.0f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
  };
}

int main() {
  const g::mat4 I = g::mat4::identity();
  auto projection = I; // eye z in [-1, 1] maps to reverse depth [0, 1]
  projection.m[10] = projection.m[14] = 0.5f;

  // Line width: a wider line covers more pixels
  {
    Framebuffer fb1(32, 32);
    fb1.clear({0, 0, 0});
    Rasterizer r1(fb1);
    r1.drawLines(hline(), {0, 1}, I, I, projection, {1, 0, 0, 1}, false, /*lineWidth=*/1.0f);
    const int thin = covered(fb1);

    Framebuffer fb5(32, 32);
    fb5.clear({0, 0, 0});
    Rasterizer r5(fb5);
    r5.drawLines(hline(), {0, 1}, I, I, projection, {1, 0, 0, 1}, false, /*lineWidth=*/5.0f);
    const int thick = covered(fb5);

    std::fprintf(stderr, "line px: w=1 -> %d, w=5 -> %d\n", thin, thick);
    CHECK(thin > 0);
    CHECK(thick > thin * 3); // ~5x, allow slack.
  }

  // §12.4.4 Table 12.3: linetypes 2-5 break the line into runs; 1 and an
  // unsupported value draw it solid. A wider line scales the runs.
  {
    auto runs = [&](int linetype, float width) {
      Framebuffer fb(64, 8);
      fb.clear({0, 0, 0});
      Rasterizer r(fb);
      const std::vector<Vertex> line = {
          {{-1.0f, 0.0f, 0.0f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
          {{ 1.0f, 0.0f, 0.0f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
      };
      r.drawLines(line, {0, 1}, I, I, projection, {1, 1, 1, 1}, false, width, {}, linetype);
      int lit = 0, onRuns = 0;
      bool prev = false;
      for (int x = 0; x < fb.width(); ++x) {
        const bool on = fb.colorAt(x, 4).x > 0.5f;
        lit += on;
        onRuns += on && !prev;
        prev = on;
      }
      return std::make_pair(lit, onRuns);
    };
    const auto solid = runs(1, 1), unsupported = runs(9, 1);
    const auto dashed = runs(2, 1), dotted = runs(3, 1), dashDot = runs(4, 1),
               dashDotDot = runs(5, 1);
    std::fprintf(stderr, "linetype on/runs: 1 %d/%d 2 %d/%d 3 %d/%d 4 %d/%d 5 %d/%d\n",
                 solid.first, solid.second, dashed.first, dashed.second, dotted.first,
                 dotted.second, dashDot.first, dashDot.second, dashDotDot.first,
                 dashDotDot.second);
    CHECK(solid.second == 1);
    CHECK(unsupported == solid);
    CHECK(dashed.second >= 4 && dashed.first < solid.first);
    CHECK(dotted.second > dashed.second && dotted.first < dashed.first);
    CHECK(dashDot.second > dashed.second);
    CHECK(dashDotDot.second > dashDot.second);
    // Wider runs: at width 2 the dashes are twice as long, so fewer of them.
    CHECK(runs(2, 2).second < dashed.second);
    // A polyline continues the pattern: two half segments draw as the whole.
    Framebuffer whole(64, 8), halves(64, 8);
    whole.clear({0, 0, 0});
    halves.clear({0, 0, 0});
    const std::vector<Vertex> three = {
        {{-1.0f, 0.0f, 0.0f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
        {{ 0.0f, 0.0f, 0.0f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
        {{ 1.0f, 0.0f, 0.0f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
    };
    Rasterizer rw(whole), rh(halves);
    rw.drawLines(three, {0, 2}, I, I, projection, {1, 1, 1, 1}, false, 1, {}, 2);
    rh.drawLines(three, {0, 1, 1, 2}, I, I, projection, {1, 1, 1, 1}, false, 1, {}, 2);
    int differ = 0;
    for (int x = 0; x < 64; ++x)
      differ += (whole.colorAt(x, 4).x > 0.5f) != (halves.colorAt(x, 4).x > 0.5f);
    CHECK(differ <= 2);
  }

  // Point size + attenuation: a larger point covers more pixels
  {
    std::vector<Vertex> pt = {{{0, 0, 0}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}}};
    Framebuffer fb1(32, 32);
    fb1.clear({0, 0, 0});
    Rasterizer r1(fb1);
    r1.drawPoints(pt, {0}, I, I, projection, {0, 1, 0, 1}, false, /*scale=*/1.0f,
                  /*atten=*/{1, 0, 0}, /*min=*/1.0f, /*max=*/1.0f);
    const int one = covered(fb1);

    Framebuffer fb7(32, 32);
    fb7.clear({0, 0, 0});
    Rasterizer r7(fb7);
    // scale 7 with min/max wide enough to pass: 7x7 = 49 px.
    r7.drawPoints(pt, {0}, I, I, projection, {0, 1, 0, 1}, false, /*scale=*/7.0f,
                  /*atten=*/{1, 0, 0}, /*min=*/1.0f, /*max=*/64.0f);
    const int big = covered(fb7);

    // Clamp: scale 7 but max=3 -> 3x3 = 9 px.
    Framebuffer fbc(32, 32);
    fbc.clear({0, 0, 0});
    Rasterizer rc(fbc);
    rc.drawPoints(pt, {0}, I, I, projection, {0, 1, 0, 1}, false, /*scale=*/7.0f,
                  /*atten=*/{1, 0, 0}, /*min=*/1.0f, /*max=*/3.0f);
    const int clamped = covered(fbc);

    std::fprintf(stderr, "point px: s=1 -> %d, s=7 -> %d, s=7 clamp3 -> %d\n",
                 one, big, clamped);
    CHECK(one == 1);
    CHECK(big == 49);
    CHECK(clamped == 9);
  }

  // §12.4.7: multiply the nominal size by the reciprocal attenuation,
  // then apply both limits. The framebuffer's minimum renderable size is 1px.
  {
    const auto footprint = [&](float z, g::vec3 attenuation, float lo, float hi) {
      Framebuffer image(32, 32);
      image.clear({0, 0, 0});
      Rasterizer raster(image);
      auto point = hline();
      point.front().pos = {0, 0, z};
      raster.drawPoints(point, {0}, I, I, projection, {1, 0, 0, 1}, false, 8, attenuation, lo, hi);
      return covered(image);
    };
    CHECK(footprint(-0.25f, {0, 4, 0}, 1, 12) == 64);
    CHECK(footprint(-0.75f, {0, 4, 0}, 1, 12) == 9);
    CHECK(footprint(-0.75f, {0, 4, 0}, 4, 12) == 16);
    CHECK(footprint(-0.25f, {0, 0, 2}, 1, 12) == 144);
    CHECK(footprint(-0.25f, {0, 0, 0}, 1, 6) == 36);
    CHECK(footprint(-0.25f, {1, 0, 0}, 0, 0) == 0);
  }

  // Extraction: LineProperties / PointProperties surface on MaterialDesc
  {
    auto lp = createX3DNode("LineProperties");
    setF(lp, "linewidthScaleFactor", std::any(4.0f));
    setF(lp, "applied", std::any(true));
    auto pp = createX3DNode("PointProperties");
    setF(pp, "pointSizeScaleFactor", std::any(2.5f));
    setF(pp, "pointSizeMinValue", std::any(1.0f));
    setF(pp, "pointSizeMaxValue", std::any(9.0f));
    setF(pp, "attenuation", std::any(SFVec3f{1.0f, 0.1f, 0.0f}));
    auto app = createX3DNode("Appearance");
    setF(app, "lineProperties", std::any(std::shared_ptr<X3DNode>(lp)));
    setF(app, "pointProperties", std::any(std::shared_ptr<X3DNode>(pp)));

    ex::MaterialDesc m = ex::materialOf(app.get());
    CHECK(m.line.applied == true);
    CHECK(std::fabs(m.line.linewidthScaleFactor - 4.0f) < 1e-4f);
    CHECK(std::fabs(m.point.pointSizeScaleFactor - 2.5f) < 1e-4f);
    CHECK(std::fabs(m.point.pointSizeMinValue - 1.0f) < 1e-4f);
    CHECK(std::fabs(m.point.pointSizeMaxValue - 9.0f) < 1e-4f);
    CHECK(std::fabs(m.point.attenuation.y - 0.1f) < 1e-4f);
  }

  // Extraction defaults: no LineProperties/PointProperties => identity
  {
    auto app = createX3DNode("Appearance");
    ex::MaterialDesc m = ex::materialOf(app.get());
    CHECK(m.line.linewidthScaleFactor == 0.0f);
    CHECK(m.point.pointSizeScaleFactor == 1.0f);
    CHECK(m.point.pointSizeMinValue == 1.0f && m.point.pointSizeMaxValue == 1.0f);
  }

  // Authored line/point normals reach the fragment shader rather than the
  // constant-color path (§11.2.2.5).
  {
    FragmentShader lit = [](const FragmentInput &f, g::vec4 &out) {
      out = f.normalEye.z > 0.5f ? g::vec4{0, 1, 0, 1}
                                 : g::vec4{1, 0, 0, 1};
      return true;
    };
    Framebuffer lineFb(32, 32);
    lineFb.clear({0, 0, 0});
    Rasterizer lineRaster(lineFb);
    lineRaster.drawLines(hline(), {0, 1}, I, I, projection, {1, 0, 0, 1}, false,
                         1.0f, lit);
    CHECK(lineFb.colorAt(16, 8).y > 0.9f);

    Framebuffer pointFb(32, 32);
    pointFb.clear({0, 0, 0});
    Rasterizer pointRaster(pointFb);
    const std::vector<Vertex> point = {{{0, 0, 0}, {0, 0, 1},
                                        {1, 1, 1, 1}, {0, 0}}};
    pointRaster.drawPoints(point, {0}, I, I, projection, {1, 0, 0, 1}, false,
                           1.0f, {1, 0, 0}, 1.0f, 1.0f, lit);
    CHECK(pointFb.colorAt(16, 16).y > 0.9f);
  }

  // The Appearance texture covers each footprint, including alpha cutout.
  // A competing emissive texture does not replace the author's sprite texture.
  {
    auto session = x3d::runtime::RuntimeSession::create(x3d::codec::parseDocument(R"(
      <X3D profile="Full" version="4.0"><Scene>
        <Background skyColor="0 0 0"/><Viewpoint position="0 0 10"/>
        <Shape><Appearance alphaMode="MASK">
          <UnlitMaterial><PixelTexture containerField="emissiveTexture" image="1 1 3 0x0000ff"/></UnlitMaterial>
          <PixelTexture DEF="Sprite" image="2 1 4 0xff0000ff 0x00ff0000" repeatS="false" repeatT="false">
            <TextureProperties magnificationFilter="NEAREST_PIXEL" minificationFilter="NEAREST_PIXEL"/>
          </PixelTexture>
          <TextureTransform DEF="Mirror"/>
          <PointProperties attenuation="0 1 0" pointSizeScaleFactor="80" pointSizeMaxValue="20"/>
        </Appearance><PointSet><Coordinate point="-0.8 0 5 1.6 0 0"/></PointSet></Shape>
      </Scene></X3D>
    )"));
    const auto snapshot = session->fullSnapshot();
    CHECK(snapshot.added.size() == 1);
    if (snapshot.added.empty()) return 1;
    const auto &material = session->extractor().item(snapshot.added.front()).material;
    CHECK(material.point.sprite);
    CHECK(material.textures.size() == 1);
    if (material.textures.empty()) return 1;
    CHECK(material.textures.front().sourceNode.lock() == session->scene().resolve("Sprite"));
    RenderOptions options;
    options.width = options.height = 96;
    const auto render = [&] { return renderScene(session->context(), session->extractor(), options); };
    const auto testColors = [](const Framebuffer &image, int nearX, int farX) {
      int nearRed = 0, farRed = 0;
      for (int y = 0; y < image.height(); ++y)
        for (int x = 0; x < image.width(); ++x) {
          const auto pixel = image.colorAt(x, y);
          CHECK(pixel.y == 0 && pixel.z == 0);
          if (pixel.x > 0.9f) ++(x < 48 ? nearRed : farRed);
        }
      CHECK(nearRed >= 3 * farRed);
      CHECK(farRed > 8);
      CHECK(image.colorAt(nearX, 48).x > 0.9f);
      CHECK(image.colorAt(farX, 48).x > 0.9f);
    };
    testColors(render(), 25, 65);
    const auto mirror = session->scene().resolve("Mirror");
    session->context().postEvent(mirror.get(), "translation", SFVec2f{1, 0});
    session->context().postEvent(mirror.get(), "scale", SFVec2f{-1, 1});
    session->tick(1);
    CHECK(!session->delta().updatedMaterial.empty());
    testColors(render(), 32, 69);
  }

  if (failures) {
    std::fprintf(stderr, "linepoint_style_test: %d failure(s)\n", failures);
    return 1;
  }
  std::printf("linepoint_style_test: OK\n");
  return 0;
}
