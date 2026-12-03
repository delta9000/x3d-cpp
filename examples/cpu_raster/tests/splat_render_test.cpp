// splat_render_test.cpp — X3D 4.1 GaussianSplats drawn by the CPU reference
// host with the KHR_gaussian_splatting ellipse kernel.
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

static Framebuffer draw(const std::string &body) {
  auto s = rt::RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene><Viewpoint position='0 0 10'/>"
      "<NavigationInfo headlight='false'/>" +
      body + "</Scene></X3D>"));
  s->fullSnapshot();
  RenderOptions opt;
  opt.width = opt.height = 128;
  return renderScene(s->context(), s->extractor(), opt);
}

static bool near(const g::vec3 &c, const g::vec3 &want, float tolerance = 0.02f) {
  const g::vec3 d = c - want;
  if (g::dot(d, d) < tolerance) return true;
  std::fprintf(stderr, "  got %.2f %.2f %.2f\n", c.x, c.y, c.z);
  return false;
}

int main() {
  const g::vec3 clear{0.10f, 0.12f, 0.18f}, red{1, 0, 0}, green{0, 1, 0};
  const std::string redDc = dc(1, 0, 0), greenDc = dc(0, 1, 0);

  {
    const Framebuffer fb = draw(splat("0 0 0", "0.3 0.3 0.3", redDc));
    CHECK(near(fb.colorAt(64, 64).xyz(), red));
    CHECK(near(fb.colorAt(64 + 20, 64).xyz(), clear)); // 0.3 units ~ 4.6 px sigma
  }
  {
    const Framebuffer fb = draw(splat("0 0 0", "1 0.1 0.1", redDc));
    CHECK(fb.colorAt(64 + 10, 64).x > 0.6f);
    CHECK(near(fb.colorAt(64, 64 + 10).xyz(), clear));
    const Framebuffer turned =
        draw(splat("0 0 0", "1 0.1 0.1", redDc, "", "0 0 0.7071068 0.7071068"));
    CHECK(turned.colorAt(64, 64 + 10).x > 0.6f);
    CHECK(near(turned.colorAt(64 + 10, 64).xyz(), clear));
  }
  {
    // Two splats in one node and in two nodes, either order: green is nearer.
    const std::string both = "<GaussianSplats positions='0 0 1 0 0 0' scales='0.3 0.3 0.3 0.3 0.3 0.3'"
                             " orientations='0 0 0 1 0 0 0 1' opacities='1 1'"
                             " sphericalHarmonicsDegree0Coef0='" + greenDc + " " + redDc + "'/>";
    CHECK(near(draw(both).colorAt(64, 64).xyz(), green));
    CHECK(near(draw(splat("0 0 1", "0.3 0.3 0.3", greenDc) + splat("0 0 0", "0.3 0.3 0.3", redDc))
                   .colorAt(64, 64).xyz(), green));
    CHECK(near(draw(splat("0 0 0", "0.3 0.3 0.3", redDc) + splat("0 0 1", "0.3 0.3 0.3", greenDc))
                   .colorAt(64, 64).xyz(), green));
  }
  {
    const Framebuffer fb = draw(splat("0 0 0", "0.3 0.3 0.3", redDc) +
                                "<Transform translation='0 0 2'><Shape><Appearance>"
                                "<UnlitMaterial emissiveColor='0 0 1'/></Appearance>"
                                "<Box size='1 1 1'/></Shape></Transform>");
    CHECK(near(fb.colorAt(64, 64).xyz(), g::vec3{0, 0, 1}));
  }
  {
    const Framebuffer fb =
        draw(splat("0 0 0", "0.3 0.3 0.3", dc(0.5f, 0.5f, 0.5f), "colorSpace='LIN_REC709_DISPLAY'"));
    CHECK(near(fb.colorAt(64, 64).xyz(), g::vec3{0.735f, 0.735f, 0.735f}));
  }

  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("splat_render_test: OK\n");
  return failures ? 1 : 0;
}
