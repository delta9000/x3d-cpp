// environment_light_test.cpp — X3D 4.1 EnvironmentLight shaded by the CPU
// reference host.
//
// A radius-2 Sphere faces a camera on +Z with the headlight off, so the
// EnvironmentLight is the only light.
//   * Phong, uniform diffuseCoefficients (irradiance / pi = 0.25 0.5 1): the
//     sphere shows that colour (sRGB-encoded, the Phong display space).
//   * A diffuse cube lit only on its top face: the sphere's top is bright and
//     its bottom dark.
//   * global FALSE lights only the shapes in the light's group.
//   * A specular cube of six colours on a mirror-like Phong sphere: the centre
//     reflects +Z (back face, green); the rotation field turns the lookup
//     (90 degrees about +Y: world +Z is the environment's -X, left, blue).
//   * Physical: a white rough sphere under a uniform environment is lit.
//   * A GeneratedCubeMapTexture specularTexture is drawn from the light's
//     origin: a red quad behind the camera shows in the sphere's centre.
//   * A GeneratedCubeMapTexture diffuseTexture is projected to irradiance: the
//     side facing the red quad is red.
#include "RuntimeSession.hpp"
#include "StbTextureResolver.hpp"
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

static std::string uniform(float r, float gr, float b) {
  std::string s;
  for (int k = 0; k < 9; ++k) {
    const float f = k == 0 ? 3.14159265f / 0.282095f : 0.0f;
    char buf[96];
    std::snprintf(buf, sizeof buf, "%g %g %g ", r * f, gr * f, b * f);
    s += buf;
  }
  return s;
}

static const char *kCube =
    "<PixelTexture containerField='frontTexture' image='1 1 3 0xFF0000'/>"
    "<PixelTexture containerField='backTexture' image='1 1 3 0x00FF00'/>"
    "<PixelTexture containerField='leftTexture' image='1 1 3 0x0000FF'/>"
    "<PixelTexture containerField='rightTexture' image='1 1 3 0xFFFF00'/>"
    "<PixelTexture containerField='topTexture' image='1 1 3 0xFF00FF'/>"
    "<PixelTexture containerField='bottomTexture' image='1 1 3 0x00FFFF'/>";

static Framebuffer render(const std::string &body) {
  const std::string scene = "<X3D profile='Full' version='4.1'><Scene>"
                            "<Viewpoint position='0 0 10'/><NavigationInfo headlight='false'/>" +
                            body + "</Scene></X3D>";
  rt::SessionOptions options;
  options.textureResolver = x3d::runtime::io::stb::makeStbTextureResolver();
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(scene), options);
  session->fullSnapshot();
  RenderOptions opt;
  opt.width = opt.height = 128;
  opt.clearColor = g::vec3{0, 0, 0};
  return renderScene(session->context(), session->extractor(), opt);
}

static std::string sphere(const std::string &material, const std::string &translation = "0 0 0") {
  return "<Transform translation='" + translation + "'><Shape><Appearance>" + material +
         "</Appearance><Sphere radius='2'/></Shape></Transform>";
}

static bool near(const g::vec3 &a, const g::vec3 &b, float eps = 0.04f) {
  return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

int main() {
  const int c = 64;
  const std::string white = "<Material diffuseColor='1 1 1'/>";
  {
    auto fb = render("<EnvironmentLight diffuseCoefficients='" + uniform(0.25f, 0.5f, 1.0f) +
                     "'/>" + sphere(white));
    const g::vec3 p = fb.colorAt(c, c).xyz();
    // linearToSRGB(0.25, 0.5, 1) = (0.537, 0.735, 1).
    CHECK(near(p, g::vec3{0.537f, 0.735f, 1.0f}));
    if (!near(p, g::vec3{0.537f, 0.735f, 1.0f}))
      std::fprintf(stderr, "  uniform: %.3f %.3f %.3f\n", p.x, p.y, p.z);
    CHECK(near(fb.colorAt(c + 20, c + 20).xyz(), p)); // uniform: same everywhere
    CHECK(near(fb.colorAt(2, 2).xyz(), g::vec3{0, 0, 0})); // background
  }
  {
    auto fb = render("<EnvironmentLight><ComposedCubeMapTexture containerField='diffuseTexture'>"
                     "<PixelTexture containerField='frontTexture' image='2 2 1 0 0 0 0'/>"
                     "<PixelTexture containerField='backTexture' image='2 2 1 0 0 0 0'/>"
                     "<PixelTexture containerField='leftTexture' image='2 2 1 0 0 0 0'/>"
                     "<PixelTexture containerField='rightTexture' image='2 2 1 0 0 0 0'/>"
                     "<PixelTexture containerField='topTexture' image='2 2 1 0xFF 0xFF 0xFF 0xFF'/>"
                     "<PixelTexture containerField='bottomTexture' image='2 2 1 0 0 0 0'/>"
                     "</ComposedCubeMapTexture></EnvironmentLight>" +
                     sphere(white));
    const float top = fb.colorAt(c, c + 25).x, bottom = fb.colorAt(c, c - 25).x;
    CHECK(top > 0.5f);
    CHECK(bottom < 0.2f);
    if (!(top > 0.5f && bottom < 0.2f)) std::fprintf(stderr, "  top %.3f bottom %.3f\n", top, bottom);
  }
  {
    auto fb = render("<Group><EnvironmentLight global='false' diffuseCoefficients='" +
                     uniform(1, 1, 1) + "'/>" + sphere(white, "-2.5 0 0") + "</Group>" +
                     sphere(white, "2.5 0 0"));
    CHECK(fb.colorAt(c - 26, c).x > 0.9f); // inside the group
    CHECK(fb.colorAt(c + 26, c).x < 0.05f); // outside: unlit
  }
  const std::string mirror = "<Material diffuseColor='0 0 0' specularColor='1 1 1'/>";
  {
    auto fb = render(std::string("<EnvironmentLight><ComposedCubeMapTexture containerField='specularTexture'>") +
                     kCube + "</ComposedCubeMapTexture></EnvironmentLight>" + sphere(mirror));
    CHECK(near(fb.colorAt(c, c).xyz(), g::vec3{0, 1, 0}, 0.1f));
    auto turned = render(std::string("<EnvironmentLight rotation='0 1 0 1.5707963'>"
                                     "<ComposedCubeMapTexture containerField='specularTexture'>") +
                         kCube + "</ComposedCubeMapTexture></EnvironmentLight>" + sphere(mirror));
    CHECK(near(turned.colorAt(c, c).xyz(), g::vec3{0, 0, 1}, 0.1f));
  }
  {
    auto fb = render("<EnvironmentLight diffuseCoefficients='" + uniform(1, 1, 1) + "'/>" +
                     sphere("<PhysicalMaterial baseColor='1 1 1' metallic='0' roughness='1'/>"));
    auto dark = render(sphere("<PhysicalMaterial baseColor='1 1 1' metallic='0' roughness='1'/>"));
    CHECK(fb.colorAt(c, c).x > 0.9f);
    CHECK(dark.colorAt(c, c).x < 0.3f);
  }
  {
    auto fb = render("<EnvironmentLight><GeneratedCubeMapTexture containerField='specularTexture' "
                     "update='ALWAYS' size='16'/></EnvironmentLight>" + sphere(mirror) +
                     "<Transform translation='0 0 15'><Shape><Appearance>"
                     "<Material diffuseColor='0 0 0' emissiveColor='1 0 0'/></Appearance>"
                     "<IndexedFaceSet solid='false' coordIndex='0 1 2 3 -1'>"
                     "<Coordinate point='-20 -20 0, 20 -20 0, 20 20 0, -20 20 0'/>"
                     "</IndexedFaceSet></Shape></Transform>");
    CHECK(near(fb.colorAt(c, c).xyz(), g::vec3{1, 0, 0}, 0.1f));
  }
  {
    auto fb = render("<EnvironmentLight><GeneratedCubeMapTexture containerField='diffuseTexture' "
                     "update='ALWAYS' size='16'/></EnvironmentLight>" + sphere(white) +
                     "<Transform translation='0 0 15'><Shape><Appearance>"
                     "<Material diffuseColor='0 0 0' emissiveColor='1 0 0'/></Appearance>"
                     "<IndexedFaceSet solid='false' coordIndex='0 1 2 3 -1'>"
                     "<Coordinate point='-20 -20 0, 20 -20 0, 20 20 0, -20 20 0'/>"
                     "</IndexedFaceSet></Shape></Transform>");
    const g::vec3 p = fb.colorAt(c, c).xyz();
    CHECK(p.x > 0.4f && p.y < 0.1f && p.z < 0.1f);
    if (!(p.x > 0.4f && p.y < 0.1f && p.z < 0.1f))
      std::fprintf(stderr, "  generated diffuse: %.3f %.3f %.3f\n", p.x, p.y, p.z);
  }
  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("environment_light_test: OK\n");
  return failures ? 1 : 0;
}
