// ADR-0113. Exercise map conventions separately from the §17 pixel model.
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "cpuraster/SceneRender.hpp"

#include <cmath>
#include <cstdio>
#include <string>

using namespace x3d::cpuraster;
namespace g = x3d::cpuraster::glsl;
namespace rt = x3d::runtime;

static int failures = 0;
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

static void depthAndLookup() {
  // Depth rises from 1/4 to 3/4 across four pixels. At the first
  // texel centre the stored depth is 1/4 + 1/16 + slope bias 1/8.
  Framebuffer fb(4, 4, 1, Framebuffer::Attachments::DepthOnly);
  CHECK(fb.depth(0, 0) == 1);
  const auto identity = g::mat4::identity();
  Rasterizer(fb).drawTriangles({{{-1, -1, 0.25f}}, {{1, -1, 0.75f}}, {{-1, 1, 0.25f}}},
                               {0, 1, 2}, identity, identity, identity, g::mat3::identity(),
                               true, false, BlendMode::ShadowDepth, {});
  CHECK(fb.depth(0, 0) == 7.0f / 16);
  CHECK(fb.depth(1, 0) == 9.0f / 16);

  // At the crossing of four texels the receiver's texel is the bottom-right
  // one, and the 3 x 3 block around it counts in ninths.
  shadow::Map map;
  constexpr int n = shadow::side;
  map.faces.push_back({identity, std::vector<float>(n * n, 1)});
  auto &depth = map.faces[0].depth;
  depth[(n / 2 - 1) * n + n / 2] = 0.5f;
  CHECK(map.occlusion({0, 0, 0.5f + 0x1p-20f}) == 0);
  CHECK(map.occlusion({0, 0, 0.5f + 0x1p-19f}) == 1.0f / 9);
  CHECK(map.occlusion({-0.5f / n, 0, 0.75f}) == 1.0f / 9);
  CHECK(map.occlusion({-2.5f / n, 0, 0.75f}) == 0);
  CHECK(map.occlusion({3.0f / n, 0, 0.75f}) == 1.0f / 9);
  CHECK(map.occlusion({5.0f / n, 0, 0.75f}) == 0);
  CHECK(map.occlusion({0, 0, 1.01f}) == 0);
  // The receiver moves one texel (2 / n here) along its normal first.
  CHECK(map.occlusion({-4.0f / n, 0, 0.75f}, {1, 0, 0}) == 1.0f / 9);
  CHECK(map.occlusion({-4.0f / n, 0, 0.75f}, {0.1f, 0, 0}) == 0); // Not a unit normal.
  std::fill(depth.begin(), depth.end(), 0.5f);
  CHECK(map.occlusion({0, 0, 0.75f}) == 1);
  CHECK(map.occlusion({1, -1, 0.75f}) == 1); // Clamp to edge.
  CHECK(map.occlusion({1.01f, -1, 0.75f}) == 0);
  // A receiver just behind its own stored depth escapes when its normal
  // faces the light.
  CHECK(map.occlusion({0, 0, 0.5f + 0x1p-19f}) == 1);
  CHECK(map.occlusion({0, 0, 0.5f + 0x1p-19f}, {0, 0, -1}) == 0);
}

static void cubeFaces() {
  // A narrow asymmetric eye sees x in [-2, 6] at depth 8. An off-screen
  // caster may still shadow the visible part of this broad receiver.
  const rt::Mat4 wall{{2,0,0,0, 0,2,0,0, 0.5f,0,0,-1, 0,0,1,0}};
  const rt::Aabb floor{{-100,-100,-8},{100,100,-8},false};
  const auto visible = shadow::receivers(floor, wall);
  CHECK(!visible.empty && visible.min.x == -2 && visible.max.x == 6);
  CHECK(visible.min.y == -4 && visible.max.y == 4);

  rt::extract::LightDesc light;
  light.type = rt::extract::LightDesc::Type::Point;
  light.radius = 8;
  shadow::Map cube;
  for (const auto &[view, proj] : shadow::frusta(light, {}))
    cube.faces.push_back({g::mat4(proj * view), std::vector<float>(shadow::side * shadow::side, 1)});
  CHECK(cube.faces.size() == 6);
  if (cube.faces.size() != 6) return;
  const g::vec3 axes[] = {{0, 0, -1}, {0, 0, 1}, {1, 0, 0}, {-1, 0, 0}, {0, 1, 0}, {0, -1, 0}};
  for (int i = 0; i < 6; ++i) {
    auto &d = cube.faces[i].depth;
    std::fill(d.begin(), d.end(), 0.5f);
    const auto full = [&](g::vec3 p) { return cube.occlusion(p) == 1; };
    for (int j = 0; j < 6; ++j) CHECK(full(axes[j]) == (i == j));
    CHECK(full({1, -1, 1}) == (i == 1)); // Z wins a corner tie.
    CHECK(full({1, -1, 0}) == (i == 2)); // X wins a tie with Y.
    CHECK(cube.occlusion(axes[i] * 9) == 0);
    CHECK(cube.occlusion(axes[i] * 0.001f) == 0);
    std::fill(d.begin(), d.end(), 1);
  }
}

static Framebuffer render(const std::string &body, int samples = 1) {
  auto session = rt::RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>"
      "<OrthoViewpoint position='0 0 10' fieldOfView='-4.125 -4.125 4.125 4.125'/>"
      "<NavigationInfo headlight='false'/><Background skyColor='0 0 0'/>" +
      body + "</Scene></X3D>"));
  session->fullSnapshot();
  RenderOptions opt;
  opt.width = opt.height = 33;
  opt.samples = samples;
  return renderScene(session->context(), session->extractor(), opt);
}

static std::string plane(const std::string &material) {
  return "<Shape castShadow='false'><Appearance>" + material +
         "</Appearance><Rectangle2D size='8 8'/></Shape>";
}

int main() {
  depthAndLookup();
  cubeFaces();
  const std::string sun = "<DirectionalLight direction='-3 0 -4' shadows='true' global='true'/>";
  const std::string box = "<Transform translation='1.5 0 2'><Shape>"
                          "<Box size='0.5 0.5 0.5'/></Shape></Transform>";
  const auto white = plane("<Material diffuseColor='1 1 1'/>");
  for (int samples : {1, 4}) {
    // The caster is entirely to the right of the camera. Only the light
    // sees it, and sees the back of the solid face.
    const auto offscreen = render(
        "<DirectionalLight direction='-6 0 -4' shadows='true' global='true'/>" + white +
        "<Transform translation='6 0 4'><Shape><TriangleSet solid='true'>"
        "<Coordinate point='-1 -1 0, 0 1 0, 1 -1 0'/></TriangleSet></Shape></Transform>", samples);
    CHECK(offscreen.colorAt(16, 16).x == 0);
    CHECK(offscreen.colorAt(8, 16).x > 0.5f);

    // This edge crosses the centre pixel at x = -1/16. The leftmost
    // MSAA sample is outside the shadow but shares the centre's colour.
    const auto edge = render(sun + white + "<Transform translation='0.375 0 0'>" +
                             box + "</Transform>", samples);
    for (int k = 0; k < samples; ++k) {
      CHECK(edge.sampleColor(16, 16, k).x == 0);
      CHECK(edge.sampleColor(15, 16, k).x == 0.8f);
    }
    // A point light and a wide spot use the cube. A narrower spot under
    // nonuniform scale uses its local cone and the same world-space ray.
    for (const std::string light : {
             "<PointLight location='3 0 4' shadows='true' shadowIntensity='0.5'/>",
             "<SpotLight location='3 0 4' direction='-3 0 -4' beamWidth='1' cutOffAngle='1.5' "
             "shadows='true' shadowIntensity='0.5'/>",
             "<Transform scale='3 1 1'><SpotLight location='1 0 4' direction='-1 0 -4' "
             "cutOffAngle='0.4' shadows='true' shadowIntensity='0.5'/></Transform>"}) {
      const auto half = render(light + white + box, samples);
      CHECK(half.colorAt(16, 16).x == 0.4f);
      CHECK(half.colorAt(28, 16).x == 1.0f);
    }
  }

  const auto physical = plane("<PhysicalMaterial baseColor='1 1 1' metallic='0' roughness='1'/>");
  const auto pbr = render(sun + physical + box);
  CHECK(pbr.colorAt(16, 16).x == 0);
  CHECK(pbr.colorAt(12, 16).x > 0.4f);
  const auto transparent = plane("<Material diffuseColor='1 1 1' transparency='0.5'/>");
  const auto blended = render(sun + transparent + box);
  CHECK(blended.colorAt(16, 16).x == 0);
  CHECK(blended.colorAt(12, 16).x == 0.4f);

  // The shadow multiplier includes the light's ambient and specular terms.
  const auto glossy = plane("<Material diffuseColor='0.5 0 0' ambientIntensity='0.5' "
                            "specularColor='0 0.5 0' shininess='0'/>");
  const auto terms = render("<DirectionalLight direction='-3 0 -4' ambientIntensity='0.8' "
                            "shadows='true' shadowIntensity='0.5'/>" + glossy + box);
  CHECK(terms.colorAt(16, 16).x == 77 / 255.0f); // (0.4 diffuse + 0.2 ambient) / 2
  CHECK(terms.colorAt(16, 16).y == 64 / 255.0f); // 0.5 specular / 2

  // A single two-sided depth draw must respect texture alpha at the cutoff.
  const auto mask = [&](const std::string &texel) {
    return render(sun + white + "<Transform translation='1.5 0 2'><Shape>"
                  "<Appearance alphaMode='MASK' alphaCutoff='0.5'><Material/>"
                  "<PixelTexture image='1 1 4 " + texel + "'/></Appearance>"
                  "<Rectangle2D size='1 1'/></Shape></Transform>");
  };
  CHECK(mask("0xffffff7f").colorAt(16, 16).x == 0.8f);
  CHECK(mask("0xffffff80").colorAt(16, 16).x == 0);

  // A clipped caster or a caster in another layer cannot occlude this plane.
  const auto clipped = render(sun + white + "<Group><ClipPlane plane='1 0 0 -2'/>" + box + "</Group>");
  CHECK(clipped.colorAt(16, 16).x == 0.8f);
  const auto layered = render(sun + white + "<LayerSet order='1 0'><Layer>" + box + "</Layer></LayerSet>");
  CHECK(layered.colorAt(16, 16).x == 0.8f);
  return failures ? 1 : 0;
}
