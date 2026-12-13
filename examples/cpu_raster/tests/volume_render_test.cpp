// volume_render_test.cpp — X3D §41 volumes drawn by the CPU reference host,
// one ray per pixel through the SDK's evaluator (VolumeTrace.hpp).
//
// The camera is at z = 10 looking down -Z (fieldOfView pi/4, 128 x 128), so
// one unit at the origin spans about 15.5 pixels. Cases:
//   * an opaque volume (transfer function to magenta) covers its box only;
//   * an opaque Box in front hides the volume; one inside it stops the rays;
//   * a half-transparent volume blends over the background;
//   * a MAX projection shows the brightest voxel along each ray.
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "cpuraster/SceneRender.hpp"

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

static Framebuffer draw(const std::string &body, int visibilityLimit = 0) {
  auto s = rt::RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Viewpoint position='0 0 10'/>"
      "<NavigationInfo headlight='false' visibilityLimit='" + std::to_string(visibilityLimit) + "'/>" +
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

// A 2 x 2 x 2 unit volume of 4^3 voxels of luminance `l` with `style`.
static std::string volume(int l, const std::string &style) {
  std::string image = "1 4 4 4";
  for (int i = 0; i < 64; ++i) image += " " + std::to_string(l);
  return "<VolumeData dimensions='2 2 2'><PixelTexture3D containerField='voxels' image='" + image +
         "'/>" + style + "</VolumeData>";
}

static const std::string kMagenta =
    "<OpacityMapVolumeStyle><PixelTexture containerField='transferFunction' "
    "image='2 1 4 0x00000000 0xFF00FFFF'/></OpacityMapVolumeStyle>";

int main() {
  const g::vec3 clear{0.10f, 0.12f, 0.18f}, magenta{1, 0, 1}, blue{0, 0, 1};
  {
    const Framebuffer fb = draw(volume(255, kMagenta));
    CHECK(near(fb.colorAt(64, 64).xyz(), magenta));
    CHECK(near(fb.colorAt(64 + 12, 64 - 12).xyz(), magenta));
    CHECK(near(fb.colorAt(64 + 25, 64).xyz(), clear)); // outside the box
  }
  {
    // A clear depth sample unprojects to the far plane for a limited
    // camera. The volume starts at distance 9.
    CHECK(near(draw(volume(255, kMagenta), 8).colorAt(64, 64).xyz(), clear));
    CHECK(near(draw(volume(255, kMagenta), 12).colorAt(64, 64).xyz(), magenta));
  }
  {
    // An opaque Box in front of the volume hides it.
    const Framebuffer fb = draw(volume(255, kMagenta) +
                                "<Transform translation='0 0 3'><Shape><Appearance>"
                                "<UnlitMaterial emissiveColor='0 0 1'/></Appearance>"
                                "<Box size='0.5 0.5 0.5'/></Shape></Transform>");
    CHECK(near(fb.colorAt(64, 64).xyz(), blue));
    CHECK(near(fb.colorAt(64 + 12, 64).xyz(), magenta));
  }
  {
    // Nearly transparent voxels (alpha ramp at 8/255 per voxel) in front of
    // an opaque Box inside the volume: the rays stop at the Box, which shows
    // through the thin layer in front of it.
    const Framebuffer fb = draw(volume(8, "") +
                                "<Shape><Appearance><UnlitMaterial emissiveColor='0 0 1'/></Appearance>"
                                "<Box size='0.5 0.5 0.5'/></Shape>");
    const g::vec3 c = fb.colorAt(64, 64).xyz();
    CHECK(c.z > 0.85f);
    // Beside the Box the full depth blends over the background.
    const g::vec3 side = fb.colorAt(64 + 12, 64).xyz();
    CHECK(side.z < 0.3f);
    CHECK(side.x > clear.x - 0.01f);
  }
  {
    // MAX projection of a volume whose middle voxels are bright.
    std::string image = "1 4 4 4";
    for (int z = 0; z < 4; ++z)
      for (int i = 0; i < 16; ++i) image += z == 1 ? " 230" : " 40";
    const Framebuffer fb = draw("<VolumeData dimensions='2 2 2'><PixelTexture3D containerField='voxels' "
                                "image='" + image + "'/><ProjectionVolumeStyle/></VolumeData>");
    const float v = 230.0f / 255.0f;
    CHECK(near(fb.colorAt(64, 64).xyz(), g::vec3{v, v, v}, 0.03f));
  }

  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("volume_render_test: OK\n");
  return failures ? 1 : 0;
}
