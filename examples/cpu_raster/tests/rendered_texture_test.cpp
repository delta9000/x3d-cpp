// rendered_texture_test.cpp — §18.4.7 RenderedTexture drawn by the CPU
// reference host.
//
// A main-scene unlit Box (2 x 2, at x = -2) carries a RenderedTexture whose
// scene is a red unlit Box seen from its own Viewpoint against a blue
// Background. The main camera is on +Z, so:
//   * the textured face shows red at its centre and blue at its corners;
//   * the red Box of the texture's scene is not drawn in the main view, whose
//     centre stays the clear colour;
//   * nothing is drawn before the first tick (white), the single frame is
//     kept by a persistent RenderedTextureCache and lost without one;
//   * depthMap draws grey depth instead of colour.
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

static std::string scene(const char *extra = "") {
  return std::string(
             "<X3D profile='Full' version='4.1'><Scene>"
             "<Viewpoint position='0 0 10'/><NavigationInfo headlight='false'/>"
             "<Transform translation='-2 0 0'><Shape><Appearance>"
             "<UnlitMaterial/><RenderedTexture width='32' height='32' ") +
         extra +
         ">"
         "<Viewpoint position='0 0 5'/><Background skyColor='0 0 1'/>"
         "<Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance>"
         "<Box size='2 2 2'/></Shape>"
         "</RenderedTexture></Appearance><Box size='2 2 2'/></Shape></Transform>"
         "</Scene></X3D>";
}

static Framebuffer draw(rt::RuntimeSession &s, RenderedTextureCache *cache) {
  RenderOptions opt;
  opt.width = opt.height = 128;
  opt.renderedTextures = cache;
  return renderScene(s.context(), s.extractor(), opt);
}

static bool near(const g::vec3 &c, const g::vec3 &want) {
  const g::vec3 d = c - want;
  if (g::dot(d, d) < 0.02f) return true;
  std::fprintf(stderr, "  got %.2f %.2f %.2f\n", c.x, c.y, c.z);
  return false;
}

int main() {
  // The textured face: front at z = 1, 9 from the camera, fieldOfView pi/4.
  const float halfPx = 1.0f / 9.0f / std::tan(3.14159265f / 8) * 64.0f;
  const int cx = static_cast<int>(std::lround(64 + (-2.0f / 9.0f) / std::tan(3.14159265f / 8) * 64));
  const int corner = static_cast<int>(halfPx * 0.85f);
  const g::vec3 red{1, 0, 0}, blue{0, 0, 1}, white{1, 1, 1};

  auto s = rt::RuntimeSession::create(x3d::codec::parseDocument(scene()));
  s->fullSnapshot();
  RenderedTextureCache cache;
  // Before the first tick nothing has been drawn: the texture samples white.
  CHECK(near(draw(*s, &cache).colorAt(cx, 64).xyz(), white));

  s->tick(0);
  s->delta();
  {
    const Framebuffer fb = draw(*s, &cache);
    CHECK(near(fb.colorAt(cx, 64).xyz(), red));
    CHECK(near(fb.colorAt(cx + corner, 64 + corner).xyz(), blue));
    CHECK(near(fb.colorAt(cx - corner, 64 - corner).xyz(), blue));
    // The texture's red Box is not part of the main scene.
    CHECK(near(fb.colorAt(64, 64).xyz(), g::vec3{0.10f, 0.12f, 0.18f}));
  }

  // singleFrame: the next tick draws nothing; the cache keeps the image.
  s->tick(0.1);
  s->delta();
  CHECK(near(draw(*s, &cache).colorAt(cx, 64).xyz(), red));
  CHECK(near(draw(*s, nullptr).colorAt(cx, 64).xyz(), white));

  // depthMap: grey depth, nearer than the background (which is far, white).
  {
    auto d = rt::RuntimeSession::create(x3d::codec::parseDocument(scene("depthMap='true'")));
    d->fullSnapshot();
    d->tick(0);
    d->delta();
    const Framebuffer fb = draw(*d, nullptr);
    const g::vec3 mid = fb.colorAt(cx, 64).xyz();
    const g::vec3 edge = fb.colorAt(cx + corner, 64 + corner).xyz();
    CHECK(std::fabs(mid.x - mid.y) < 0.01f && std::fabs(mid.x - mid.z) < 0.01f);
    CHECK(mid.x < 0.5f);
    CHECK(near(edge, white));
  }

  // The front face is at eye distance 4. An unlimited capture uses twice
  // the back distance (6) for white. A limited one keeps its authored far.
  for (const bool ortho : {false, true}) {
    const std::string original = "<Viewpoint position='0 0 5'/>";
    for (const int far : {-1, 3, 10}) {
      auto input = scene("depthMap='true'");
      input.replace(input.find(original), original.size(),
                    std::string(ortho ? "<OrthoViewpoint" : "<Viewpoint") +
                        " position='0 0 5' nearDistance='2' farDistance='" +
                        std::to_string(far) + "'/>");
      auto d = rt::RuntimeSession::create(x3d::codec::parseDocument(input));
      d->fullSnapshot();
      d->tick(0);
      d->delta();
      RenderedTextureCache depth;
      draw(*d, &depth);
      CHECK(depth.images.size() == 1);
      if (depth.images.empty()) continue;
      const auto &rgba = depth.images.begin()->second->rgba;
      // Linear (4 - 2) / (white - 2), or empty if clipped.
      CHECK(rgba[4 * (16 * 32 + 16)] == (far == 3 ? 255 : far == 10 ? 64 : 51));
    }
  }

  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("rendered_texture_test: OK\n");
  return failures ? 1 : 0;
}
