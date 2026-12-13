// rasterizer_test.cpp — triangle coverage, perspective-correct varyings via the
// 2x2-quad path, z-buffer occlusion, and back-face culling.
#include "cpuraster/Framebuffer.hpp"
#include "cpuraster/MaterialShader.hpp"
#include "cpuraster/Rasterizer.hpp"
#include "cpuraster/glsl.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace x3d::cpuraster;
namespace g = x3d::cpuraster::glsl;

static int failures = 0;
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

static bool near(float a, float b, float e = 0.02f) { return std::fabs(a - b) < e; }

// A full-screen quad in NDC (identity MVP), CCW winding, at depth z.
static std::vector<Vertex> quad(float z) {
  return {
      {{-1, -1, z}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
      {{ 1, -1, z}, {0, 0, 1}, {1, 1, 1, 1}, {1, 0}},
      {{ 1,  1, z}, {0, 0, 1}, {1, 1, 1, 1}, {1, 1}},
      {{-1,  1, z}, {0, 0, 1}, {1, 1, 1, 1}, {0, 1}},
  };
}
static std::vector<std::uint32_t> quadIdx() { return {0, 1, 2, 0, 2, 3}; }

int main() {
  const g::mat4 I = g::mat4::identity();
  const g::mat3 I3 = g::mat3::identity();

  // Coverage: a red quad fills the framebuffer
  {
    Framebuffer fb(16, 16);
    fb.clear({0, 0, 0});
    Rasterizer r(fb);
    auto red = [](const FragmentInput &, g::vec4 &o) { o = {1, 0, 0, 1}; return true; };
    r.drawTriangles(quad(0.5f), quadIdx(), I, I, I, I3, /*ccw=*/true,
                    /*solid=*/true, BlendMode::Opaque, red);
    g::vec4 ctr = fb.colorAt(8, 8);
    CHECK(near(ctr.x, 1.0f) && near(ctr.y, 0.0f) && near(ctr.z, 0.0f));
    // A corner is covered too (full-screen).
    g::vec4 corner = fb.colorAt(1, 1);
    CHECK(near(corner.x, 1.0f));
  }

  // Depth occlusion: a nearer blue quad wins; the farther red is hidden
  {
    Framebuffer fb(16, 16);
    fb.clear({0, 0, 0});
    Rasterizer r(fb);
    auto red = [](const FragmentInput &, g::vec4 &o) { o = {1, 0, 0, 1}; return true; };
    auto blue = [](const FragmentInput &, g::vec4 &o) { o = {0, 0, 1, 1}; return true; };
    r.drawTriangles(quad(0.5f), quadIdx(), I, I, I, I3, true, true,
                    BlendMode::Opaque, red); // farther (z=0.5)
    r.drawTriangles(quad(0.75f), quadIdx(), I, I, I, I3, true, true,
                    BlendMode::Opaque, blue); // nearer (z=0.75)
    g::vec4 ctr = fb.colorAt(8, 8);
    CHECK(near(ctr.z, 1.0f) && near(ctr.x, 0.0f)); // blue, red occluded.
    // Draw red again farther — must not overwrite the nearer blue.
    r.drawTriangles(quad(0.25f), quadIdx(), I, I, I, I3, true, true,
                    BlendMode::Opaque, red);
    CHECK(near(fb.colorAt(8, 8).z, 1.0f));
  }

  // The first opaque writer wins ties, including between triangles,
  // whole-pixel stamps and transparent fragments. Depth zero ties the clear.
  for (int samples : {1, 4}) {
    Framebuffer fb(13, 11, samples);
    Rasterizer r(fb);
    auto red = [](const FragmentInput &, g::vec4 &o) { o = {1, 0, 0, 1}; return true; };
    auto blue = [](const FragmentInput &, g::vec4 &o) { o = {0, 0, 1, 1}; return true; };
    for (float z : {-0.25f, 0.0f, 1.25f})
      r.drawTriangles(quad(z), quadIdx(), I, I, I, I3, true, true, BlendMode::Opaque, blue);
    CHECK(fb.colorAt(3, 4).z == 0);
    constexpr float z = 0.1f / 10000;
    r.drawTriangles(quad(z), quadIdx(), I, I, I, I3, true, true, BlendMode::Opaque, red);
    for (auto mode : {BlendMode::Opaque, BlendMode::Blend})
      r.drawTriangles(quad(z), {0, 1, 3, 1, 2, 3}, I, I, I, I3, true, true, mode, blue);
    fb.fragment(3, 4, z, {0, 0, 1, 1}, false);
    for (int k = 0; k < samples; ++k) {
      CHECK(fb.sampleDepth(3, 4, k) == z);
      CHECK(fb.sampleColor(3, 4, k).x == 1);
    }
    // Straddle both z planes. From left to right, z goes from 1.5 to -0.5.
    auto strip = quad(1.5f);
    strip[1].pos.z = strip[2].pos.z = -0.5f;
    fb.clear({0, 0, 0});
    r.drawTriangles(strip, quadIdx(), I, I, I, I3, true, true, BlendMode::Opaque, red);
    for (int k = 0; k < samples; ++k) {
      CHECK(fb.sampleDepth(1, 4, k) == 0);
      CHECK(fb.sampleDepth(11, 4, k) == 0);
      CHECK(near(fb.sampleDepth(6, 4, k), 1.5f - 2 * (6 + fb.sampleX(k)) / 13, 1e-6f));
    }

    // Infinite perspective with near = 0.5. The apex lies behind the eye.
    // Its two edges meet the near plane at y = 0, halfway up the viewport.
    g::mat4 perspective;
    perspective.m[0] = perspective.m[5] = 1;
    perspective.m[11] = -1;
    perspective.m[14] = 0.5f;
    auto triangle = quad(-1);
    triangle[2].pos = {0, 2, 0.5f};
    fb.clear({0, 0, 0});
    r.drawTriangles(triangle, {0, 1, 2}, I, I, perspective, I3, true, true, BlendMode::Opaque, red);
    for (int k = 0; k < samples; ++k) {
      CHECK(near(fb.sampleDepth(6, 3, k), 0.5f + (3 + fb.sampleY(k)) / 11, 1e-6f));
      CHECK(fb.sampleDepth(6, 7, k) == 0);
    }
  }

  // Only the upper triangle crosses the near plane. Clipping its diagonal
  // to the viewport before snapping would leave a crack at (11, 11).
  {
    Framebuffer fb(13, 13, 4);
    Rasterizer r(fb);
    auto vertices = quad(0.5f);
    vertices[0].pos = {-3, -3, 0.5f};
    vertices[1].pos = {3, -3, 0.5f};
    vertices[2].pos = {3.125f, 3, 0.5f};
    vertices[3].pos = {-3, 3, 1.25f};
    auto red = [](const FragmentInput &, g::vec4 &o) { o = {1, 0, 0, 0.5f}; return true; };
    r.drawTriangles(vertices, quadIdx(), I, I, I, I3, true, true, BlendMode::Blend, red);
    for (int y = 0; y < 13; ++y)
      for (int x = 0; x < 13; ++x)
        for (int k = 0; k < 4; ++k) CHECK(near(fb.sampleColor(x, y, k).x, 0.5f));
  }

  // Back-face cull: a CW (back-facing) solid quad draws nothing
  {
    Framebuffer fb(16, 16);
    fb.clear({0, 0, 0});
    Rasterizer r(fb);
    auto white = [](const FragmentInput &, g::vec4 &o) { o = {1, 1, 1, 1}; return true; };
    // Reverse winding -> back-facing for ccw=true + solid=true => culled.
    std::vector<std::uint32_t> cw = {0, 2, 1, 0, 3, 2};
    r.drawTriangles(quad(0.5f), cw, I, I, I, I3, /*ccw=*/true, /*solid=*/true,
                    BlendMode::Opaque, white);
    CHECK(near(fb.colorAt(8, 8).x, 0.0f)); // nothing drawn.
    // solid=false (double-sided) draws it regardless of winding.
    r.drawTriangles(quad(0.5f), cw, I, I, I, I3, true, /*solid=*/false,
                    BlendMode::Opaque, white);
    CHECK(near(fb.colorAt(8, 8).x, 1.0f));
  }

  // Reflection swaps the visible face of a closed surface. A Z mirror leaves
  // screen winding unchanged, so ccw alone would draw the far face instead.
  {
    Framebuffer fb(16, 16);
    fb.clear({0, 0, 0});
    Rasterizer r(fb);
    const g::mat4 mirror(x3d::runtime::Mat4::scale({1, 1, -1}));
    auto red = [](const FragmentInput &, g::vec4 &o) { o = {1, 0, 0, 1}; return true; };
    auto green = [](const FragmentInput &, g::vec4 &o) { o = {0, 1, 0, 1}; return true; };
    auto projection = I;
    projection.m[10] = projection.m[14] = 0.5f;
    r.drawTriangles(quad(-0.5f), {0, 2, 1, 0, 3, 2}, mirror, I, projection, I3,
                    true, true, BlendMode::Opaque, green);
    r.drawTriangles(quad(0.5f), quadIdx(), mirror, I, projection, I3,
                    true, true, BlendMode::Opaque, red);
    CHECK(near(fb.colorAt(8, 8).y, 1.0f));
  }

  // The third vertex lies behind the eye. Dividing it by w before clipping
  // reverses the apparent winding. Both triangles of the clipped fan face us.
  for (int samples : {1, 4}) {
    Framebuffer fb(32, 32, samples);
    Rasterizer r(fb);
    g::mat4 proj;
    proj.m[0] = proj.m[5] = proj.m[14] = 1;
    proj.m[11] = -1;
    const std::vector<Vertex> tri = {{{-1, -1, -2}}, {{1, -1, -2}}, {{0, 2, 1}}};
    auto facing = [](const FragmentInput &f, g::vec4 &o) {
      o = f.frontFacing ? g::vec4{1, 0, 0, 1} : g::vec4{0, 1, 0, 1};
      return true;
    };
    fb.clear({0, 0, 0});
    r.drawTriangles(tri, {0, 1, 2}, I, I, proj, I3, true, true, BlendMode::Opaque, facing);
    CHECK(near(fb.colorAt(10, 12).x, 1));
    CHECK(near(fb.colorAt(21, 12).x, 1));
    fb.clear({0, 0, 0});
    r.drawTriangles(tri, {0, 1, 2}, I, I, proj, I3, false, true, BlendMode::Opaque, facing);
    CHECK(fb.depth(10, 12) == 0);
    r.drawTriangles(tri, {0, 1, 2}, I, I, proj, I3, false, false, BlendMode::Opaque, facing);
    CHECK(near(fb.colorAt(10, 12).y, 1));
  }

  // Perspective-correct varying: interpolate texcoord across the quad
  {
    Framebuffer fb(32, 32);
    fb.clear({0, 0, 0});
    Rasterizer r(fb);
    // Output the interpolated U as red, V as green — center should read ~0.5.
    auto uv = [](const FragmentInput &f, g::vec4 &o) {
      o = {f.texcoord.x, f.texcoord.y, 0, 1};
      return true;
    };
    r.drawTriangles(quad(0.5f), quadIdx(), I, I, I, I3, true, true,
                    BlendMode::Opaque, uv);
    g::vec4 ctr = fb.colorAt(16, 16);
    CHECK(near(ctr.x, 0.5f, 0.05f) && near(ctr.y, 0.5f, 0.05f));
  }

  // FillProperties masks polygons before the shader and before depth writes.
  {
    auto blue = [](const FragmentInput &f, g::vec4 &o) {
      o = f.hatch ? g::vec4{1, 0, 0, 1} : g::vec4{0, 0, 1, 1};
      return true;
    };
    for (const float opacity : {1.0f, 0.5f}) {
      auto baseFill = [opacity](const FragmentInput &, g::vec4 &out) {
        out = {0, 0, 1, opacity};
        return true;
      };
      for (const bool filled : {false, true}) for (const bool hatched : {false, true}) {
        Framebuffer fb(32, 32); fb.clear({0, 0, 0});
        Rasterizer r(fb);
        x3d::runtime::extract::FillPropertiesDesc fill;
        fill.filled = filled;
        fill.hatched = hatched;
        fill.hatchColor = {1, 0, 0};
        const bool opaque = opacity == 1.0f;
        r.drawTriangles(quad(0.5f), quadIdx(), I, I, I, I3, true, true,
                        opaque ? BlendMode::Opaque : BlendMode::Blend,
                        withFillProperties(baseFill, fill, {}), fill);
        // (4,8) lies on a horizontal hatch; (4,9) lies between lines.
        CHECK(near(fb.colorAt(4, 8).x, hatched ? opacity : 0.0f));
        CHECK(near(fb.colorAt(4, 8).z, !hatched && filled ? opacity : 0.0f));
        CHECK(near(fb.colorAt(4, 9).z, filled ? opacity : 0.0f));
        CHECK(fb.depth(4, 9) == (opaque && filled ? 0.5f : 0.0f));
        CHECK(fb.depth(4, 8) == (opaque && (filled || hatched) ? 0.5f : 0.0f));
      }
    }
    for (int style : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 99}) {
      Framebuffer fb(32, 32); fb.clear({0, 0, 0});
      Rasterizer r(fb);
      x3d::runtime::extract::FillPropertiesDesc fill;
      fill.filled = false; fill.hatched = true; fill.hatchStyle = style;
      r.drawTriangles(quad(0.5f), quadIdx(), I, I, I, I3, true, true,
                      BlendMode::Opaque, blue, fill);
      auto line = [](int n) { return n % 8 == 0; };
      for (int y = 2; y < 14; ++y) for (int x = 2; x < 14; ++x) {
        const bool h = line(y), v = line(x), p = line(x-y), n = line(x+y);
        const bool expect = style == 2 ? v : style == 3 ? p :
                            style == 4 ? n : style == 5 ? h || v :
                            style == 6 ? p || n : h;
        CHECK((fb.colorAt(x, y).x > 0.9f) == expect);
        CHECK(fb.depth(x, y) == (expect ? 0.5f : 0.0f));
      }
    }
  }

  // Hatch RGB is fogged after overlay while the material controls alpha.
  {
    Framebuffer fb(16, 16); fb.clear({0, 0, 0});
    Rasterizer r(fb);
    x3d::runtime::extract::FillPropertiesDesc fill;
    fill.filled = false; fill.hatched = true;
    fill.hatchColor = {1, 0, 0};
    FogParams fog; fog.color = {0, 0, 1}; fog.visibilityRange = 10;
    auto halfAlpha = [](const FragmentInput &, g::vec4 &out) {
      out = {0, 1, 0, 0.5f}; return true;
    };
    auto shader = withFillProperties(halfAlpha, fill, {});
    r.drawTriangles(quad(0.5f), quadIdx(), I, I, I, I3, true, true,
                    BlendMode::Blend, shader, fill);
    CHECK(near(fb.colorAt(4, 8).x, 0.5f));
    CHECK(near(fb.colorAt(4, 8).y, 0.0f));
    CHECK(fb.depth(4, 8) == 0);
    CHECK(near(fb.colorAt(4, 9).x, 0.0f));
    shader = withFillProperties(halfAlpha, fill, fog);
    FragmentInput fragment; fragment.hatch = true; fragment.posEye = {0, 0, -5};
    g::vec4 out;
    CHECK(shader(fragment, out));
    CHECK(near(out.x, 0.5f) && near(out.z, 0.5f));
    CHECK(near(out.w, 0.5f));
  }

  // Top-left rule: the full-screen quad's diagonal runs through pixel centres, and a blended
  // quad still covers each of them once.
  {
    Framebuffer fb(16, 16);
    fb.clear({0, 0, 0});
    Rasterizer r(fb);
    auto halfRed = [](const FragmentInput &, g::vec4 &o) { o = {1, 0, 0, 0.5f}; return true; };
    r.drawTriangles(quad(0.5f), quadIdx(), I, I, I, I3, true, true, BlendMode::Blend, halfRed);
    for (int k = 0; k < 16; ++k) CHECK(near(fb.colorAt(k, k).x, 0.5f));
  }

  // 4x MSAA: a quad whose right edge is at x = 8.5 px covers samples 0 and 2 of pixel 8
  // (x 8.375 and 8.125), so it resolves to half red; at 1 sample the edge passes through the
  // pixel centre and the top-left rule leaves a right edge's pixel uncovered.
  for (const int samples : {1, 4}) {
    Framebuffer fb(16, 16, samples);
    fb.clear({0, 0, 0});
    Rasterizer r(fb);
    auto red = [](const FragmentInput &, g::vec4 &o) { o = {1, 0, 0, 1}; return true; };
    const float right = 8.5f / 16.0f * 2.0f - 1.0f;
    const std::vector<Vertex> half = {{{-1, -1, 0.5f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 0}},
                                      {{right, -1, 0.5f}, {0, 0, 1}, {1, 1, 1, 1}, {1, 0}},
                                      {{right, 1, 0.5f}, {0, 0, 1}, {1, 1, 1, 1}, {1, 1}},
                                      {{-1, 1, 0.5f}, {0, 0, 1}, {1, 1, 1, 1}, {0, 1}}};
    r.drawTriangles(half, quadIdx(), I, I, I, I3, true, true, BlendMode::Opaque, red);
    CHECK(near(fb.colorAt(7, 4).x, 1.0f));
    CHECK(near(fb.colorAt(9, 4).x, 0.0f));
    if (samples == 4) {
      const auto px = fb.resolved();
      CHECK(px[(4 * 16 + 8) * 4] == 128);       // 2 of 4 samples, rounded mean of 255 and 0
      CHECK(near(fb.sampleColor(8, 4, 0).x, 1.0f) && near(fb.sampleColor(8, 4, 1).x, 0.0f));
    } else {
      CHECK(near(fb.colorAt(8, 4).x, 0.0f));
    }
  }

  if (failures) { std::fprintf(stderr, "rasterizer_test: %d failure(s)\n", failures); return 1; }
  std::printf("rasterizer_test: OK\n");
  return 0;
}
