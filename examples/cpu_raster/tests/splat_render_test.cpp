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

static Framebuffer draw(const std::string &body, int samples = 1, const std::string &viewFields = "") {
  auto s = rt::RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.1'><Scene><Viewpoint position='0 0 10' " + viewFields + "/>"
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
  {
    auto mesh = std::make_shared<rt::extract::MeshData>();
    mesh->positions = {{-1, 0, -10}, {1, 0, -10}};
    auto &s = mesh->splats.emplace();
    s.scales.assign(2, {1, 1, 1});
    s.opacities = {0.25f, 0.75f};
    s.rotations.assign(2, {0, 0, 0, 1});
    s.sh = {{1, 0, 0}, {0, 1, 0}};
    rt::extract::RenderItem item;
    item.mesh = mesh;
    splat_detail::SplatLod lod;
    const auto m = rt::Mat4::identity();
    lod.pixels = 1;
    lod.budget = 2;
    CHECK(lod.select({&item}, m, m, 128, 128)[0].mesh->splats->count() == 2);
    const double firstBuild = lod.buildMs;
    lod.pixels = 150;
    const auto cut = lod.select({&item}, m, m, 128, 128);
    const auto &parent = *cut[0].mesh->splats;
    CHECK(parent.count() == 1);
    CHECK(cut[0].mesh->positions[0].x == 0.5f);
    CHECK(parent.sh[0].y == 0.75f);
    CHECK(std::abs(parent.scales[0].x - std::sqrt(1.75f)) < 1e-6f);
    CHECK(parent.scales[0].y == 1 && parent.scales[0].z == 1);
    CHECK(parent.opacities[0] == 0.8f);
    lod.pixels = 1;
    const auto shared = lod.select({&item, &item}, m, m, 128, 128);
    CHECK(shared.size() == 2);
    CHECK(shared[0].mesh->splats->count() == 1);
    CHECK(shared[1].mesh->splats->count() == 1);
    CHECK(lod.cache.size() == 1);
    auto perspective = m;
    perspective.m[11] = -1;
    perspective.m[15] = 0;
    lod.pixels = 15;
    CHECK(lod.select({&item}, m, perspective, 128, 128)[0].mesh->splats->count() == 1);
    item.worldTransform.m[14] = 5;
    CHECK(lod.select({&item}, m, perspective, 128, 128)[0].mesh->splats->count() == 2);
    CHECK(lod.buildMs == firstBuild);
    item.mesh.reset();
    mesh.reset();
    CHECK(lod.select({}, m, m, 128, 128).empty());
    CHECK(lod.cache.empty());
  }
  {
    // 45 degrees about z. Swapping x/y and doubling the axes gives
    // covariances (5,4,0,5,0,4) and (20,-16,0,20,0,16), area ratio 1:4.
    rt::extract::MeshData mesh, cut;
    mesh.positions = {{0, 0, 0}, {4, 8, 12}};
    auto &s = mesh.splats.emplace();
    s.scales = {{3, 1, 2}, {2, 6, 4}};
    s.rotations.assign(2, {0, 0, 0.38268343f, 0.92387953f});
    s.opacities = {0.5f, 0.375f};
    s.sh.resize(2);
    cut.splats.emplace();
    splat_detail::Tree(mesh).append(cut, s, 1);
    const auto p = cut.positions.front();
    CHECK(p.x == 3 && p.y == 6 && p.z == 9);
    // Add 3/16 times the outer product of (4,8,12) to the 1:3 mixture.
    const double expected[] = {19.25, -5, 9, 28.25, 18, 40};
    const auto c = rt::extract::splatCovariance(*cut.splats, 0);
    for (int i = 0; i < 6; ++i)
      CHECK(std::abs(c[i] - expected[i]) < 1e-5);
  }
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
    // At distance 8.8, 0.1 / w rounds one step above 0.1 * (1 / w).
    // An exactly coplanar splat ties the face and never blends over it.
    const auto body = splat("0 0 1.2", "0.3 0.3 0.3", redDc) +
                      "<Transform translation='0 0 1.2'><Shape><Appearance>"
                      "<UnlitMaterial emissiveColor='0 0 1'/></Appearance>"
                      "<Rectangle2D/></Shape></Transform>";
    for (int samples : {1, 4}) {
      const auto fb = draw(body, samples, "nearDistance='0.1'");
      for (int k = 0; k < samples; ++k)
        CHECK(rgb(fb.sampleColor(64, 64, k).xyz(), 0, 0, 255));
    }
  }
  {
    const Framebuffer fb =
        draw(splat("0 0 0", "0.3 0.3 0.3", dc(0.5f, 0.5f, 0.5f), "colorSpace='LIN_REC709_DISPLAY'"));
    CHECK(rgb(fb.colorAt(64, 64).xyz(), 165, 165, 166));
  }

  {
    // At (64.5, 64.5) the squared offset is 0.5 px². For isotropic
    // spreads both projected variances and the two filter gains are scalar.
    const auto alpha = [](double distance) {
      const double zoom = 64 / (distance * std::tan(std::acos(-1.0) / 8));
      const double variance = 1.2 * 0.3 * 0.3 * zoom * zoom;
      return std::pow(1.2, -1.5) * variance / (variance + 0.3) *
             std::exp(-0.25 / (variance + 0.3));
    };
    const double far = alpha(10), near = alpha(9);
    const auto encode = [](double c) { return 1.055 * std::pow(c, 1 / 2.4) - 0.055; };
    const auto body = "<Background skyColor='0 0 1'/>" +
                      splat("0 0 1", "0.3 0.3 0.3", dc(0, 0.5f, 0), "colorSpace='LIN_REC709_DISPLAY'") +
                      splat("0 0 0", "0.3 0.3 0.3", dc(0.5f, 0, 0));
    const double red = std::pow((0.5 + 0.055) / 1.055, 2.4);
    for (int samples : {1, 4}) {
      const auto fb = draw(body, samples);
      for (int k = 0; k < samples; ++k) {
        const auto c = fb.sampleColor(64, 64, k);
        CHECK(std::abs(c.x - encode(red * far * (1 - near))) * 255 <= 1.02);
        CHECK(std::abs(c.y - encode(0.5 * near)) * 255 <= 1.02);
        CHECK(std::abs(c.z - encode((1 - far) * (1 - near))) * 255 <= 1.02);
      }
    }
  }

  {
    // An infinite centre, as a glTF buffer can hold, has no place in the LOD
    // tree's grid, and overflowing coordinates have no distance to sort by.
    namespace ex = x3d::runtime::extract;
    auto mesh = std::make_shared<ex::MeshData>();
    auto &splats = mesh->splats.emplace();
    const float inf = std::numeric_limits<float>::infinity();
    for (int i = 0; i < 40; ++i) {
      mesh->positions.push_back({i == 1 ? inf : i == 2 ? -inf : i % 2 ? 3e38f : 0.0f, 0, -3});
      splats.scales.push_back({0.1f, 0.1f, 0.1f});
      splats.rotations.push_back({0, 0, 0, 1});
      splats.opacities.push_back(1);
      splats.sh.push_back({0, 0, 0});
    }
    ex::RenderItem item;
    item.mesh = mesh;
    x3d::runtime::Mat4 proj{};
    proj.m = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0.001f, -1, 0, 0, 0.1f, 0};
    for (std::size_t budget : {0, 16}) {
      splat_detail::lod.budget = budget;
      Framebuffer fb(16, 16);
      drawSplats(fb, {&item}, x3d::runtime::Mat4::identity(), proj);
      const auto c = fb.colorAt(8, 8);
      CHECK(std::isfinite(c.x + c.y + c.z + c.w));
    }
    splat_detail::lod.budget = 0;
  }

  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("splat_render_test: OK\n");
  return failures ? 1 : 0;
}
