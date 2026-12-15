// splat_render_test.cpp — X3D 4.1 GaussianSplats drawn by the CPU reference
// host with the Mip-Splatting filters (ADR-0116).
//
// The camera is at z = 10 looking down -Z (fieldOfView pi/4, 128 x 128), so
// one unit at the origin spans about 15.5 pixels. Each case checks a pixel
// against the expected colour:
//   * an opaque red splat covers the centre and fades out beyond 3 sigma;
//   * a splat stretched along x (scale 1, 0.1, 0.1) reaches far along x but
//     not along y, and turning it 90 degrees about z swaps that;
//   * the nearer of two overlapping splats wins, whatever their order;
//   * an opaque Box in front hides a splat (depth test);
//   * LIN_REC709_DISPLAY colours are encoded to sRGB.
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "cpuraster/SceneRender.hpp"

#include <cmath>
#include <cstdio>
#include <memory>
#include <string>

using namespace x3d::cpuraster;
namespace rt = x3d::runtime;
namespace g = x3d::cpuraster::glsl;

static int failures = 0;
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

// Degree-0 coefficients for colour c: (c - 0.5) / 0.2820948.
static std::string dc(float r, float gr, float b) {
  auto k = [](float c) { return std::to_string((c - 0.5f) / 0.2820948f); };
  return k(r) + " " + k(gr) + " " + k(b);
}

static std::string splat(const std::string &position, const std::string &scale,
                         const std::string &color, const std::string &extra = "",
                         const std::string &orientation = "0 0 0 1") {
  return "<GaussianSplats positions='" + position + "' scales='" + scale +
         "' orientations='" + orientation + "' opacities='1' sphericalHarmonicsDegree0Coef0='" +
         color + "' " + extra + "/>";
}

static Framebuffer draw(const std::string &body, int samples = 1) {
  auto s = rt::RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene><Viewpoint position='0 0 10'/>"
      "<NavigationInfo headlight='false'/>" +
      body + "</Scene></X3D>"));
  s->fullSnapshot();
  RenderOptions opt;
  opt.width = opt.height = 128;
  opt.samples = samples;
  return renderScene(s->context(), s->extractor(), opt);
}

static bool rgb(const g::vec3 &c, int r, int green, int b) {
  if (c.x == r / 255.0f && c.y == green / 255.0f && c.z == b / 255.0f) return true;
  std::fprintf(stderr, "  got %.0f %.0f %.0f\n", c.x * 255, c.y * 255, c.z * 255);
  return false;
}

int main() {
  const std::string redDc = dc(1, 0, 0), greenDc = dc(0, 1, 0);

  {
    const auto body = splat("0 0 0", "0.3 0.3 0.3", redDc);
    const Framebuffer fb = draw(body);
    CHECK(rgb(fb.colorAt(64, 64).xyz(), 197, 8, 12));
    CHECK(rgb(fb.colorAt(64 + 14, 64).xyz(), 29, 31, 45)); // inside the broadened footprint
    CHECK(rgb(fb.colorAt(64 + 20, 64).xyz(), 26, 31, 46));
    CHECK(draw(body, 4).resolved() == fb.resolved());
  }
  {
    const Framebuffer fb = draw(splat("0 0 0", "1 0.1 0.1", redDc));
    CHECK(rgb(fb.colorAt(64 + 10, 64).xyz(), 164, 12, 18));
    CHECK(rgb(fb.colorAt(64, 64 + 10).xyz(), 26, 31, 46));
    const Framebuffer turned =
        draw(splat("0 0 0", "1 0.1 0.1", redDc, "", "0 0 0.7071068 0.7071068"));
    CHECK(rgb(turned.colorAt(64, 64 + 10).xyz(), 164, 12, 18));
    CHECK(rgb(turned.colorAt(64 + 10, 64).xyz(), 26, 31, 46));
  }
  {
    // Two splats in one node and in two nodes, either order: green is nearer.
    const std::string both = "<GaussianSplats positions='0 0 1 0 0 0' scales='0.3 0.3 0.3 0.3 0.3 0.3'"
                             " orientations='0 0 0 1 0 0 0 1' opacities='1 1'"
                             " sphericalHarmonicsDegree0Coef0='" + greenDc + " " + redDc + "'/>";
    const auto green = splat("0 0 1", "0.3 0.3 0.3", greenDc);
    const auto red = splat("0 0 0", "0.3 0.3 0.3", redDc);
    CHECK(rgb(draw(both).colorAt(64, 64).xyz(), 49, 193, 3));
    CHECK(rgb(draw(green + red).colorAt(64, 64).xyz(), 49, 193, 3));
    CHECK(rgb(draw(red + green).colorAt(64, 64).xyz(), 49, 193, 3));
  }
  {
    const auto body = splat("0 0 0", "0.3 0.3 0.3", redDc) +
                      "<Transform translation='0 0 2'><Shape><Appearance>"
                      "<UnlitMaterial emissiveColor='0 0 1'/></Appearance>"
                      "<Box size='1 1 1'/></Shape></Transform>";
    CHECK(rgb(draw(body).colorAt(64, 64).xyz(), 0, 0, 255));
    const auto msaa = draw(body, 4);
    // Only sample 2 is behind the box. The others share one centre evaluation.
    for (int k = 0; k < 4; ++k) {
      const auto c = msaa.sampleColor(74, 64, k).xyz();
      CHECK(k == 2 ? rgb(c, 0, 0, 255) : rgb(c, 47, 28, 42));
    }
  }
  {
    const Framebuffer fb =
        draw(splat("0 0 0", "0.3 0.3 0.3", dc(0.5f, 0.5f, 0.5f), "colorSpace='LIN_REC709_DISPLAY'"));
    CHECK(rgb(fb.colorAt(64, 64).xyz(), 147, 148, 152));
  }

  {
    // Two flat kernels with a 1:3 mass ratio. Their diagonal separation
    // creates a nonzero xy covariance even with identity rotations.
    auto mesh = std::make_shared<rt::extract::MeshData>();
    mesh->positions = {{-1, -1, 0}, {1, 1, 0}};
    auto &data = mesh->splats.emplace();
    data.scales.assign(2, {1, 1, 0});
    data.rotations.assign(2, {0, 0, 0, 1});
    data.opacities = {0.25f, 0.75f};
    data.shDegree = 1;
    data.sh.resize(8);
    data.sh[3] = {1, 0, 0};
    data.sh[7] = {0, 1, 0};
    const splat_detail::Hierarchy tree(mesh);
    CHECK(tree.parents.size() == 1);
    const auto &p = tree.parents.front();
    CHECK(p.centre.x == 0.5f && p.centre.y == 0.5f);
    CHECK((p.kernel.covariance == splat_detail::Covariance{1.75f, 0.75f, 0, 1.75f, 0, 0}));
    CHECK(std::abs(p.kernel.opacity - 1 / std::sqrt(2.5)) < 1e-6);
    CHECK((tree.colours.sh[3] == x3d::core::SFVec3f{0.25f, 0.75f, 0}));
    const auto id = rt::Mat4::identity();
    // One pixel per world unit. Major-axis diameter 2 sqrt(2.5).
    CHECK(splat_detail::cut(tree, id, id, 2, 2, 3.1, 2).size() == 2);
    CHECK(splat_detail::cut(tree, id, id, 2, 2, 3.2, 2).size() == 1);
    CHECK(splat_detail::cut(tree, id, id, 4, 4, 3.2, 2).size() == 2);
    CHECK(splat_detail::cut(tree, id, id, 4, 4, 0, 1).size() == 1);
  }
  {
    const std::string pair = "<GaussianSplats DEF='Pair' positions='-0.01 0 0 0.01 0 0'"
      " scales='0.02 0.02 0.02 0.02 0.02 0.02' orientations='0 0 0 1 0 0 0 1'"
      " opacities='0.9 0.9' sphericalHarmonicsDegree0Coef0='" + redDc + " " + greenDc + "'/>";
    const auto full = draw(pair).resolved();
    {
      SplatLod lod(1);
      const auto merged = draw(pair).resolved();
      CHECK(lod.selected == 1);
      CHECK(merged != full);
      lod.beginFrame();
      CHECK(draw(pair, 4).resolved() == merged);
      CHECK(lod.selected == 1);
      lod.beginFrame();
      draw("<Transform translation='0 0 8'>" + pair + "</Transform>");
      CHECK(lod.selected == 2);
      lod.beginFrame();
      CHECK(draw(pair).resolved() == merged);
    }
    CHECK(draw(pair).resolved() == full);
    const auto twice = pair + "<Transform translation='1 0 0'><GaussianSplats USE='Pair'/></Transform>";
    SplatLod budget(0, 3);
    draw(twice);
    CHECK(budget.selected == 3);
    SplatLod one(0, 1);
    draw(twice);
    CHECK(one.selected == 1);
  }

  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("splat_render_test: OK\n");
  return failures ? 1 : 0;
}
