// light_ambient_test.cpp — two spec-fidelity guarantees in the CPU reference
// shading core:
//
//   (a) §23.4.4 NavigationInfo.headlight: headlight TRUE (default) turns on a
//       camera-space headlight regardless of the scene's own lights; FALSE turns
//       it off. buildEyeLights() is the consumer's headlight seam.
//
//   (b) §17.2.2.4 per-light ambientIntensity: a light's ambientIntensity scales
//       the ambient term (ambientIntensity_i · materialAmbientIntensity ·
//       diffuseColor), so a light with ambientIntensity 0 contributes none.
//
//   (c) §17.2.2.5 specular term as written: no N·L factor, and shininess 0 is
//       the power 0.
//
#include "RenderItem.hpp"
#include "cpuraster/MaterialShader.hpp"
#include "cpuraster/SceneRender.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace x3d::cpuraster;
namespace ex = x3d::runtime::extract;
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

// A front-facing fragment whose normal is +Z (toward the camera).
static FragmentInput frontFrag() {
  FragmentInput f;
  f.posEye = {0, 0, -5};
  f.normalEye = {0, 0, 1};
  f.color = {1, 1, 1, 1};
  f.frontFacing = true;
  return f;
}

// Phong luminance of a fragment under `lights` whose only possible contribution
// is the ambient term (the light travels +Z, so N·L = 0; specular is 0).
static float ambientLuma(const std::vector<EyeLight> &lights,
                         float materialAmbient) {
  ex::MaterialDesc m;
  m.model = ex::MaterialModel::Phong;
  m.phong.diffuse = {0.8f, 0.8f, 0.8f};
  m.phong.specular = {0.0f, 0.0f, 0.0f};
  m.phong.ambientIntensity = materialAmbient;
  FragmentShader fs = makePhongShader(m, lights, /*hasColors=*/false);
  g::vec4 o;
  fs(frontFrag(), o);
  return o.x + o.y + o.z;
}

static ex::LightDesc directional(float ambientIntensity) {
  ex::LightDesc L;
  L.type = ex::LightDesc::Type::Directional;
  L.worldDirection = {0, 0, 1}; // travels +Z: L = {0,0,-1}, N·L = 0.
  L.color = {1, 1, 1};
  L.intensity = 1.0f;
  L.ambientIntensity = ambientIntensity;
  return L;
}

int main() {
  const rt::Mat4 view = rt::Mat4::identity(); // eye == world.
  const auto lights = [&](float ai) {
    return render_detail::buildEyeLights({directional(ai)}, view,
                                         /*headlightOn=*/false);
  };

  // (b) per-light ambientIntensity
  {
    // ambientIntensity 0 => the light contributes no ambient (only the light's
    // diffuse/specular, which are N·L=0 here) => black.
    CHECK(ambientLuma(lights(0.0f), 0.2f) < 0.01f);
    // ambientIntensity 1 => a visible ambient term.
    CHECK(ambientLuma(lights(1.0f), 0.2f) > 0.1f);
    // Ambient scales with the light's ambientIntensity (monotonic).
    CHECK(ambientLuma(lights(1.0f), 0.2f) > ambientLuma(lights(0.5f), 0.2f));
    // Material ambientIntensity still multiplies the per-light term.
    CHECK(ambientLuma(lights(1.0f), 0.0f) < 0.01f);
  }

  // Direct intensity must not suppress ambient emission (§17.2.1.1).
  auto ambientOnly = directional(1);
  ambientOnly.intensity = 0;
  CHECK(ambientLuma(render_detail::buildEyeLights({ambientOnly}, view, false),
                    0.2f) > 0.1f);

  // (a) headlight independence
  {
    // No scene lights, headlight on (default) => the headlight alone.
    CHECK(render_detail::buildEyeLights({}, view, true).size() == 1);
    // No scene lights, headlight off => nothing.
    CHECK(render_detail::buildEyeLights({}, view, false).empty());
    // One scene light + headlight on => the headlight is ADDED on top.
    CHECK(render_detail::buildEyeLights({directional(0.0f)}, view, true).size() ==
          2);
    // One scene light + headlight off => only the scene light.
    CHECK(render_detail::buildEyeLights({directional(0.0f)}, view, false)
              .size() == 1);

    // Annex B.6: eight authored lights remain available with the headlight.
    std::vector<ex::LightDesc> many;
    for (int i = 0; i < 8; ++i) many.push_back(directional(0.0f));
    auto capped = render_detail::buildEyeLights(many, view, true);
    CHECK(capped.size() == 9);
    // §23.4.4 pins the headlight ambientIntensity to 0.0; it is appended last.
    CHECK(capped.back().ambientIntensity == 0.0f);
  }

  // ADR-0027: ambient linear in diffuse; colour space per material model --
  auto near = [](float a, float b) { return std::fabs(a - b) < 2e-3f; };
  // One ambient-only light (travels +Z, so N·L = 0) of ambientIntensity 1.
  EyeLight amb;
  amb.dirEye = {0, 0, 1};
  amb.ambientIntensity = 1.0f;
  {
    // §17: ambient = light.ambientIntensity × materialAmbient × diffuse. With
    // diffuse 0.5 and materialAmbient 0.4 that is 0.2 — not 0.1 (squared) and
    // not sRGB-encoded (Phong is display space).
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Phong;
    m.phong.diffuse = {0.5f, 0.5f, 0.5f};
    m.phong.specular = {0.0f, 0.0f, 0.0f};
    m.phong.ambientIntensity = 0.4f;
    g::vec4 o;
    makePhongShader(m, {amb}, false)(frontFrag(), o);
    CHECK(near(o.x, 0.2f) && near(o.y, 0.2f) && near(o.z, 0.2f));
  }
  {
    // The same authored colour renders the same through Phong (fully ambient-lit
    // with ambientIntensity 1) and UnlitMaterial: both are display space.
    ex::MaterialDesc ph;
    ph.model = ex::MaterialModel::Phong;
    ph.phong.diffuse = {0.8f, 0.3f, 0.1f};
    ph.phong.specular = {0.0f, 0.0f, 0.0f};
    ph.phong.ambientIntensity = 1.0f;
    ex::MaterialDesc un;                        // UnlitMaterial's colour is emissive.
    un.model = ex::MaterialModel::Unlit;
    un.emissive = ph.phong.diffuse;
    g::vec4 a, b;
    makePhongShader(ph, {amb}, false)(frontFrag(), a);
    makeUnlitShader(un, false)(frontFrag(), b);
    CHECK(near(a.x, b.x) && near(a.y, b.y) && near(a.z, b.z));
  }
  {
    // PhysicalMaterial keeps the linear workflow: a linear emissive 0.5 leaves
    // the evaluator sRGB-encoded (~0.735).
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Physical;
    m.physical.baseColor = {0.0f, 0.0f, 0.0f};
    m.emissive = {0.5f, 0.5f, 0.5f};
    g::vec4 o;
    makePbrShader(m, {}, false)(frontFrag(), o);
    CHECK(near(o.x, 0.7354f));
  }

  {
    // §17.2.2.5 specular_i = intensity x specularParameter x (N . H)^(shininess x 128)
    // has no N . L factor. A light behind the surface, L = (0, 0.8, -0.6), with
    // the viewer along the normal gives H = (0, 0.8, 0.4) / |.|, N . H = 0.4472.
    EyeLight low;
    low.dirEye = {0, -0.8f, 0.6f};
    FragmentInput onAxis = frontFrag();
    onAxis.posEye = {0, 0, -5};
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Phong;
    m.phong.diffuse = {0.0f, 0.0f, 0.0f};
    m.phong.specular = {1.0f, 1.0f, 1.0f};
    m.phong.shininess = 1.0f / 128.0f; // the power 1
    g::vec4 o;
    makePhongShader(m, {low}, false)(onAxis, o);
    CHECK(near(o.x, 0.4472f) && near(o.y, 0.4472f) && near(o.z, 0.4472f));
    // shininess 0 is the power 0: the whole specular colour wherever N . H > 0.
    m.phong.shininess = 0.0f;
    makePhongShader(m, {low}, false)(onAxis, o);
    CHECK(near(o.x, 1.0f) && near(o.y, 1.0f) && near(o.z, 1.0f));
  }

  if (failures) {
    std::fprintf(stderr, "light_ambient_test: %d failure(s)\n", failures);
    return 1;
  }
  std::printf("light_ambient_test: OK\n");
  return 0;
}
