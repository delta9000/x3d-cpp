// particle_render_test.cpp — §40 particle systems drawn by the CPU reference
// host from SceneExtractor::particleMesh.
//
// The camera is at z = 10 looking down -Z (fieldOfView pi/4, 128 x 128), so
// one unit at the origin spans about 15.5 pixels. Particles are emitted at the
// origin at rest with a 1 x 1 size. Each case checks a pixel:
//   * QUAD particles cover the centre in the material colour;
//   * seen edge-on from +X, QUAD particles vanish but SPRITE particles still
//     face the camera;
//   * without a Material the colour ramp colours the particles; a Material
//     overrides it (§40.4.5);
//   * a disabled system draws nothing.
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "cpuraster/SceneRender.hpp"

#include <any>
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

static std::string particles(const std::string &type, const std::string &inner,
                             const std::string &extra = "") {
  return "<ParticleSystem geometryType='" + type + "' maxParticles='50' particleLifetime='5' "
         "particleSize='1 1' " + extra + ">"
         "<PointEmitter containerField='emitter' speed='0'/>" + inner + "</ParticleSystem>";
}

static const std::string kRed =
    "<Appearance><UnlitMaterial emissiveColor='1 0 0'/></Appearance>";

static Framebuffer draw(const std::string &body, const std::string &viewpoint = "position='0 0 10'") {
  auto s = rt::RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Viewpoint " + viewpoint + "/>"
      "<NavigationInfo headlight='false'/>" + body + "</Scene></X3D>"));
  s->fullSnapshot();
  for (double t = 0.0; t <= 0.5; t += 1.0 / 60.0) s->tick(t);
  s->delta();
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

// Compare every pixel after each write with an independently extracted scene.
static void liveControls() {
  const auto make = [] {
    auto s = rt::RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><Viewpoint position='0 0 10'/>" +
        particles("QUAD", kRed, "DEF='P' lifetimeVariation='0'") + "</Scene></X3D>"));
    s->fullSnapshot();
    return s;
  };
  auto retained = make();
  auto full = make();
  RenderOptions opt;
  opt.width = opt.height = 128;
  double time = 0;
  const auto step = [&](const char *field, std::any value) {
    for (auto *s : {retained.get(), full.get()}) {
      CHECK(s->context().writeField(s->scene().resolve("P").get(), field, value) == rt::FieldWriteResult::Ok);
      s->tick(time);
    }
    time += 1;
    retained->delta();
    full->fullSnapshot();
    const auto frame = renderScene(retained->context(), retained->extractor(), opt);
    CHECK(frame.pixels() == renderScene(full->context(), full->extractor(), opt).pixels());
    return frame;
  };
  step("particleLifetime", 0.5f);
  step("maxParticles", 10);
  CHECK(near(step("particleSize", x3d::core::SFVec2f{2, 2}).colorAt(75, 64).xyz(), {1, 0, 0}));
  CHECK(near(step("particleSize", x3d::core::SFVec2f{0.5f, 0.5f}).colorAt(75, 64).xyz(), {0, 0, 0}));
  step("maxParticles", 20);
  step("lifetimeVariation", 0.25f);
  CHECK(near(step("createParticles", false).colorAt(64, 64).xyz(), {0, 0, 0}));
  CHECK(near(step("createParticles", true).colorAt(64, 64).xyz(), {1, 0, 0}));
  CHECK(near(step("enabled", false).colorAt(64, 64).xyz(), {0, 0, 0}));
  step("enabled", true);
  CHECK(near(step("particleLifetime", 1.0f).colorAt(64, 64).xyz(), {1, 0, 0}));
}

int main() {
  liveControls();
  const g::vec3 clear{0, 0, 0}, red{1, 0, 0}, green{0, 1, 0};
  const std::string side = "position='10 0 0' orientation='0 1 0 1.5707963'";

  {
    const Framebuffer fb = draw(particles("QUAD", kRed));
    CHECK(near(fb.colorAt(64, 64).xyz(), red));
    CHECK(near(fb.colorAt(64 + 20, 64).xyz(), clear)); // beyond the half-unit quad
  }
  {
    CHECK(near(draw(particles("QUAD", kRed), side).colorAt(64, 64).xyz(), clear));
    CHECK(near(draw(particles("SPRITE", kRed), side).colorAt(64, 64).xyz(), red));
  }
  {
    const std::string ramp = "<Color containerField='color' color='0 1 0 0 1 0'/>";
    CHECK(near(draw(particles("QUAD", ramp, "colorKey='0 10'")).colorAt(64, 64).xyz(), green));
    CHECK(near(draw(particles("QUAD", kRed + ramp, "colorKey='0 10'")).colorAt(64, 64).xyz(), red));
  }
  {
    CHECK(near(draw(particles("QUAD", kRed, "enabled='false'")).colorAt(64, 64).xyz(), clear));
  }

  {
    // One stationary quad is alive after half a second. Its live ramp
    // carries alpha even though the retained geometry template is empty.
    const auto ramp = [](const std::string &alpha, const std::string &appearance = "") {
      return std::string("<ParticleSystem geometryType='QUAD' maxParticles='10' particleLifetime='4' "
                         "lifetimeVariation='0' particleSize='1 1' colorKey='0 1'>"
                         "<PointEmitter containerField='emitter' speed='0'/>") + appearance +
             "<ColorRGBA containerField='color' color='0 1 0 " + alpha + " 0 1 0 " + alpha +
             "'/></ParticleSystem>";
    };
    CHECK(near(draw(ramp("0")).colorAt(64, 64).xyz(), clear));
    CHECK(near(draw(ramp(".5")).colorAt(64, 64).xyz(), {0, .5f, 0}));
    CHECK(near(draw(ramp("1")).colorAt(64, 64).xyz(), green));
    CHECK(near(draw(ramp("0", kRed)).colorAt(64, 64).xyz(), red)); // Material overrides the ramp.

    // The quad lies on the light ray to the centre, outside the camera ray.
    const auto shadow = [&](const std::string &alpha) {
      return draw("<DirectionalLight direction='-3 0 -4' shadows='true' global='true'/>"
                  "<Shape castShadow='false'><Appearance><Material diffuseColor='1 1 1'/>"
                  "</Appearance><Rectangle2D size='8 8'/></Shape>"
                  "<Transform translation='1.5 0 2'>" + ramp(alpha) + "</Transform>").colorAt(64, 64).x;
    };
    CHECK(shadow("0") > .75f);
    CHECK(shadow("1") < .05f);
  }
  if (failures) std::fprintf(stderr, "%d failure(s)\n", failures);
  else std::printf("particle_render_test: OK\n");
  return failures ? 1 : 0;
}
