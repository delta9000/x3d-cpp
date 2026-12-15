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
//   * sRGB and LIN_REC709_DISPLAY colours blend in linear light (ADR-0117).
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
    CHECK(rgb(fb.colorAt(64, 64).xyz(), 224, 11, 20));
    CHECK(rgb(fb.colorAt(64 + 14, 64).xyz(), 42, 31, 46)); // inside the broadened footprint
    CHECK(rgb(fb.colorAt(64 + 20, 64).xyz(), 26, 31, 46));
    CHECK(draw(body, 4).resolved() == fb.resolved());
  }
  {
    const Framebuffer fb = draw(splat("0 0 0", "1 0.1 0.1", redDc));
    CHECK(rgb(fb.colorAt(64 + 10, 64).xyz(), 205, 17, 27));
    CHECK(rgb(fb.colorAt(64, 64 + 10).xyz(), 26, 31, 46));
    const Framebuffer turned =
        draw(splat("0 0 0", "1 0.1 0.1", redDc, "", "0 0 0.7071068 0.7071068"));
    CHECK(rgb(turned.colorAt(64, 64 + 10).xyz(), 205, 17, 27));
    CHECK(rgb(turned.colorAt(64 + 10, 64).xyz(), 26, 31, 46));
  }
  {
    // Two splats in one node and in two nodes, either order: green is nearer.
    const std::string both = "<GaussianSplats positions='0 0 1 0 0 0' scales='0.3 0.3 0.3 0.3 0.3 0.3'"
                             " orientations='0 0 0 1 0 0 0 1' opacities='1 1'"
                             " sphericalHarmonicsDegree0Coef0='" + greenDc + " " + redDc + "'/>";
    const auto green = splat("0 0 1", "0.3 0.3 0.3", greenDc);
    const auto red = splat("0 0 0", "0.3 0.3 0.3", redDc);
    CHECK(rgb(draw(both).colorAt(64, 64).xyz(), 120, 224, 6));
    CHECK(rgb(draw(green + red).colorAt(64, 64).xyz(), 120, 224, 6));
    CHECK(rgb(draw(red + green).colorAt(64, 64).xyz(), 120, 224, 6));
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
      CHECK(k == 2 ? rgb(c, 0, 0, 255) : rgb(c, 89, 29, 44));
    }
  }
  {
    const Framebuffer fb =
        draw(splat("0 0 0", "0.3 0.3 0.3", dc(0.5f, 0.5f, 0.5f), "colorSpace='LIN_REC709_DISPLAY'"));
    CHECK(rgb(fb.colorAt(64, 64).xyz(), 165, 165, 166));
  }
  {
    // Flat discs have unit volume gain. At (64.5, 64.5) the squared
    // distance from the optical axis is 0.5 pixels squared.
    const auto body = "<Background skyColor='0.2 0.4 0.6'/>" +
                      splat("0 0 2", "0.2 0.2 0", dc(1, 0.5f, 0)) +
                      splat("0 0 0", "0.3 0.3 0", dc(0, 0.5f, 1), "colorSpace='LIN_REC709_DISPLAY'");
    const auto alpha = [](double radius, double distance) {
      const double sigma = radius * 64 / (distance * std::tan(std::acos(-1.0) / 8));
      const double variance = sigma * sigma + 0.3;
      return sigma * sigma / variance * std::exp(-0.25 / variance);
    };
    const double a = alpha(0.2, 8), b = alpha(0.3, 10);
    const auto decode = [](double c) { return std::pow((c + 0.055) / 1.055, 2.4); };
    const double front[] = {1, decode(0.5), 0}, back[] = {0, 0.5, 1};
    for (int samples : {1, 4}) {
      const auto c = draw(body, samples).colorAt(64, 64);
      for (int k = 0; k < 3; ++k) {
        const double sky = decode(0.2 * (k + 1));
        const double linear = a * front[k] + (1 - a) * (b * back[k] + (1 - b) * sky);
        const double expected = 1.055 * std::pow(linear, 1 / 2.4) - 0.055;
        CHECK(std::abs(c[k] - expected) * 255 <= 1.02);
      }
    }
  }

  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("splat_render_test: OK\n");
  return failures ? 1 : 0;
}
