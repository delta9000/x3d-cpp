// texture_projector_test.cpp — §42 texture projectors lit by
// the CPU reference host (ADR-0061).
//
// A white plane at z = 0 faces a camera on +Z with the headlight off and no
// other light. A projector 5 in front of it casts a 2 x 2 PixelTexture (red,
// green bottom; blue, yellow top), so each quadrant of the projected square
// takes that texel's colour, and outside the volume the plane stays black.
//   * TextureProjector (perspective, fieldOfView 0.6) and
//     TextureProjectorParallel (fieldOfView -1 -1 1 1), in Phong and PBR.
//   * A scoped projector (global FALSE) in another group does not light it.
//   * nearDistance beyond the plane leaves it dark.
//   * shadows TRUE: a box between the projector and the plane casts a shadow
//     (§42.3.1 shadows and shadowIntensity, as for a light): the plane beside
//     the box, where the camera still sees it, loses the projected light by
//     shadowIntensity.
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

static const char *kTexture =
    "<PixelTexture containerField='texture' "
    "image='2 2 3 0xFF0000 0x00FF00 0x0000FF 0xFFFF00'>"
    "<TextureProperties magnificationFilter='NEAREST_PIXEL' minificationFilter='NEAREST_PIXEL'/>"
    "</PixelTexture>";

static Framebuffer render(const std::string &projector, const std::string &material,
                          const std::string &extra = "") {
  const std::string scene =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Viewpoint position='0 0 10'/><NavigationInfo headlight='false'/>"
      "<Background skyColor='0 0 0'/>" +
      projector + extra +
      "<Shape><Appearance>" + material +
      "</Appearance><IndexedFaceSet coordIndex='0 1 2 3 -1'><Coordinate "
      "point='-10 -10 0 10 -10 0 10 10 0 -10 10 0'/></IndexedFaceSet></Shape>"
      "</Scene></X3D>";
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(scene));
  session->fullSnapshot();
  RenderOptions opt;
  opt.width = opt.height = 128;
  return renderScene(session->context(), session->extractor(), opt);
}

// The dominant hue of a pixel: R, G, B, Y, or '.' for a dark pixel
// ('?' otherwise). The nearest filter isolates the projector's UV mapping.
static char hue(const Framebuffer &fb, int x, int y) {
  const g::vec3 c = fb.colorAt(x, y).xyz();
  const float peak = std::max({c.x, c.y, c.z});
  if (peak < 0.05f) return '.';
  const g::vec3 n = c * (1.0f / peak);
  struct { char name; g::vec3 rgb; } hues[] = {
      {'R', {1, 0, 0}}, {'G', {0, 1, 0}}, {'B', {0, 0, 1}}, {'Y', {1, 1, 0}}};
  for (const auto &h : hues) {
    const g::vec3 d = n - h.rgb;
    if (g::dot(d, d) < 0.05f) return h.name;
  }
  std::fprintf(stderr, "  pixel (%d,%d) = %.2f %.2f %.2f\n", x, y, c.x, c.y, c.z);
  return '?';
}

// The pixel offset of a point `units` from the axis on the plane z = 0.
static int px(float units) {
  return static_cast<int>(std::lround(units / (10 * std::tan(3.14159265f / 8)) * 64));
}

int main() {
  const char *materials[] = {
      "<Material diffuseColor='1 1 1'/>",
      "<PhysicalMaterial baseColor='1 1 1' metallic='0' roughness='1'/>"};
  const std::string perspective =
      std::string("<TextureProjector location='0 0 5' direction='0 0 -1' upVector='0 1 0' "
                  "fieldOfView='0.6'>") + kTexture + "</TextureProjector>";
  const std::string parallel =
      std::string("<TextureProjectorParallel location='0 0 5' direction='0 0 -1'>") +
      kTexture + "</TextureProjectorParallel>";
  const int c = 64;
  const float half = 5 * std::tan(0.3f); // perspective half-extent on the plane
  for (const char *material : materials) {
    {
      auto fb = render(perspective, material);
      const int q = px(half / 2), out = px(half * 1.5f);
      CHECK(hue(fb, c - q, c - q) == 'R');
      CHECK(hue(fb, c + q, c - q) == 'G');
      CHECK(hue(fb, c - q, c + q) == 'B');
      CHECK(hue(fb, c + q, c + q) == 'Y');
      CHECK(hue(fb, c + out, c) == '.');
      CHECK(hue(fb, c, c + out) == '.');
    }
    {
      auto fb = render(parallel, material);
      const int q = px(0.5f), out = px(1.5f);
      CHECK(hue(fb, c - q, c - q) == 'R');
      CHECK(hue(fb, c + q, c + q) == 'Y');
      CHECK(hue(fb, c - out, c) == '.');
    }
  }
  {  // Scoped to another group.
    auto fb = render("<Group>" + perspective.substr(0, 17) + " global='false'" +
                         perspective.substr(17) + "</Group>",
                     materials[0]);
    CHECK(hue(fb, c, c) == '.');
  }
  {  // nearDistance beyond the plane.
    auto fb = render(perspective.substr(0, 17) + " nearDistance='6'" + perspective.substr(17),
                     materials[0]);
    CHECK(hue(fb, c + px(half / 2), c + px(half / 2)) == '.');
  }

  {  // Shadows, with a red 1 x 1 texture: a 0.7-wide box at z = 2.5 shadows
     // the plane out to 0.7 from the axis (twice its size, seen from z = 5);
     // the camera's view of the plane is hidden only out to 0.47, so
     // (-0.6, -0.6) shows the shadow and (1, 1) stays lit.
    const std::string red = "<PixelTexture containerField='texture' image='1 1 3 0xFF0000'/>";
    const auto projector = [&](const std::string &attributes) {
      return "<TextureProjector location='0 0 5' direction='0 0 -1' fieldOfView='0.6' " +
             attributes + ">" + red + "</TextureProjector>";
    };
    const std::string box =
        "<Transform translation='0 0 2.5'><Shape><Appearance><Material/></Appearance>"
        "<Box size='0.7 0.7 0.1'/></Shape></Transform>";
    const int x = c - px(0.6f), y = c - px(0.6f), lit = c + px(1.0f);
    for (const char *material : materials) {
      const auto plain = render(projector(""), material, box);
      CHECK(hue(plain, x, y) == 'R');
      const auto full = render(projector("shadows='true'"), material, box);
      CHECK(hue(full, x, y) == '.');
      CHECK(hue(full, lit, lit) == 'R');
      const auto half = render(projector("shadows='true' shadowIntensity='0.5'"), material, box);
      CHECK(hue(half, x, y) == 'R');
      CHECK(half.colorAt(x, y).x < plain.colorAt(x, y).x - 0.1f);
      CHECK(half.colorAt(x, y).x > full.colorAt(x, y).x + 0.1f);
    }
    // Parallel: the shadow is the box's own size. A 0.3-wide box at
    // (-0.6, -0.6, 2.5) is seen over (-0.8, -0.8) on the plane, so the plane
    // at (-0.6, -0.6) shows its shadow.
    const std::string parallelShadow =
        "<TextureProjectorParallel location='0 0 5' direction='0 0 -1' shadows='true'>" + red +
        "</TextureProjectorParallel>";
    const std::string offset =
        "<Transform translation='-0.6 -0.6 2.5'><Shape><Appearance><Material/></Appearance>"
        "<Box size='0.3 0.3 0.1'/></Shape></Transform>";
    const auto parallelLit = render(parallelShadow, materials[0], "");
    CHECK(hue(parallelLit, x, y) == 'R');
    CHECK(hue(render(parallelShadow, materials[0], offset), x, y) == '.');
  }

  if (failures) {
    std::fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  std::printf("texture projectors: perspective and parallel quadrants in Phong and "
              "PBR, scope, near range and shadows OK\n");
  return 0;
}
