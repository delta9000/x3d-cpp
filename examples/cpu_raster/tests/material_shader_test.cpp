// material_shader_test.cpp — the three MaterialModel ports produce sensible,
// model-distinct fragment colors for a head-on lit fragment.
#include "RenderItem.hpp"
#include "cpuraster/MaterialShader.hpp"
#include "cpuraster/Rasterizer.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

using namespace x3d::cpuraster;
namespace ex = x3d::runtime::extract;
namespace g = x3d::cpuraster::glsl;

static int failures = 0;
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

// A fragment facing the camera at the origin-ish, front-facing, no texcoords.
static FragmentInput frontFrag() {
  FragmentInput f;
  f.posEye = {0, 0, -5};
  f.normalEye = {0, 0, 1};
  f.color = {1, 1, 1, 1};
  f.frontFacing = true;
  f.texcoord = {0.5f, 0.5f};
  return f;
}

// A 1x1 inline (PixelTexture) ref for the given slot, grey level `v` on all RGB.
static ex::TextureRef inlineRef(ex::TextureRef::Slot slot, std::uint8_t v) {
  ex::TextureRef r;
  r.slot = slot;
  r.source = ex::TextureRef::Source::Inline;
  r.inlinePixels.width = 1;
  r.inlinePixels.height = 1;
  r.inlinePixels.numComponents = 4;
  r.inlinePixels.data = {v, v, v, 255};
  return r;
}

static std::vector<EyeLight> oneLight() {
  EyeLight L;
  L.dirEye = {0, 0, -1}; // travels into the screen; -dir points at the camera.
  L.color = {1, 1, 1};
  return {L};
}

int main() {
  FragmentInput f = frontFrag();
  auto lights = oneLight();

  // Phong: red diffuse -> red-dominant lit color
  {
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Phong;
    m.phong.diffuse = {0.8f, 0.0f, 0.0f};
    m.phong.ambientIntensity = 0.2f;
    FragmentShader fs = makePhongShader(m, lights, /*hasColors=*/false);
    g::vec4 o; bool kept = fs(f, o);
    CHECK(kept);
    CHECK(o.x > 0.3f && o.x > o.y + 0.2f && o.x > o.z + 0.2f); // red dominant.
    CHECK(o.w > 0.99f); // opaque.
  }

  // Physical: blue base, dielectric -> blue-dominant lit color
  {
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Physical;
    m.physical.baseColor = {0.0f, 0.0f, 0.8f};
    m.physical.metallic = 0.0f;
    m.physical.roughness = 0.5f;
    FragmentShader fs = makePbrShader(m, lights, false);
    g::vec4 o; bool kept = fs(f, o);
    CHECK(kept);
    CHECK(o.z > 0.1f && o.z > o.x && o.z > o.y); // blue dominant.
  }

  // Unlit: emissive green, lighting-independent
  {
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Unlit;
    m.emissive = {0.0f, 1.0f, 0.0f};
    FragmentShader fs = makeUnlitShader(m, false);
    g::vec4 o; bool kept = fs(f, o);
    CHECK(kept);
    CHECK(o.y > 0.9f && o.x < 0.1f && o.z < 0.1f); // pure green, unshaded.
  }

  // Per-vertex color override (Phong hasColors)
  {
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Phong;
    m.phong.diffuse = {0.0f, 0.0f, 0.0f}; // black material...
    FragmentInput fc = frontFrag();
    fc.color = {1.0f, 0.0f, 0.0f, 1.0f}; // ...overridden red by vertex color.
    FragmentShader fs = makePhongShader(m, lights, /*hasColors=*/true);
    g::vec4 o; fs(fc, o);
    CHECK(o.x > o.y && o.x > o.z); // red wins despite black material.
  }

  // Mask discard: transparent base under MASK below cutoff -> discard
  {
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Phong;
    m.phong.diffuse = {1, 1, 1};
    m.alphaMode = ex::AlphaMode::Mask;
    m.alphaCutoff = 0.5f;
    m.transparency = 0.9f; // alpha = 0.1 < cutoff.
    FragmentShader fs = makePhongShader(m, lights, false);
    g::vec4 o; bool kept = fs(f, o);
    CHECK(!kept); // discarded.
  }

  // AO source: occlusionTexture only, never derived from the MR texture
  {
    // MR texture present with a BLACK R channel + a WHITE occlusion texture.
    // Old code read AO from tx.mr.x (=0) and ignored the bound occlusion slot;
    // correct code reads the occlusion slot (=1) -> full reflected light.
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Physical;
    m.physical.baseColor = {1, 1, 1};
    m.physical.metallic = 0.0f;
    m.physical.roughness = 0.5f;
    m.physical.occlusionStrength = 1.0f;
    m.textures.push_back(inlineRef(ex::TextureRef::Slot::MetallicRoughness, 0));
    m.textures.push_back(inlineRef(ex::TextureRef::Slot::Occlusion, 255));
    FragmentShader fs = makePbrShader(m, lights, /*hasColors=*/false);
    g::vec4 o; fs(f, o);
    CHECK(o.x > 0.1f); // the light contribution survives: AO came from occlusion (1), not MR (0).
  }
  {
    // MR texture present (black R), no occlusion bound: AO must be 1 (the MR
    // texture's R is not an occlusion source), not the MR R value.
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Physical;
    m.physical.baseColor = {1, 1, 1};
    m.physical.metallic = 0.0f;
    m.physical.roughness = 0.5f;
    m.physical.occlusionStrength = 1.0f;
    m.textures.push_back(inlineRef(ex::TextureRef::Slot::MetallicRoughness, 0));
    FragmentShader fs = makePbrShader(m, lights, /*hasColors=*/false);
    g::vec4 o; fs(f, o);
    CHECK(o.x > 0.1f); // no AO darkening from the MR texture.
  }
  {
    // Control: a bound occlusion texture with a BLACK R channel DOES darken.
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Physical;
    m.physical.baseColor = {1, 1, 1};
    m.physical.metallic = 0.0f;
    m.physical.roughness = 0.5f;
    m.physical.occlusionStrength = 1.0f;
    m.textures.push_back(inlineRef(ex::TextureRef::Slot::Occlusion, 0));
    FragmentShader fs = makePbrShader(m, lights, /*hasColors=*/false);
    g::vec4 o; fs(f, o);
    CHECK(o.x < 0.02f); // AO=0 removes all reflected light.
  }

  // §12.4.6: for a half-metallic surface seen head-on with roughness 1, the
  // diffuse term is 0.8 * 0.5 * 0.96 / pi and specular is 0.42 / (4 * pi).
  {
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Physical;
    m.physical.baseColor = {0.8f, 0.8f, 0.8f};
    m.physical.metallic = 0.5f;
    m.physical.roughness = 1.0f;
    g::vec4 o;
    makePbrShader(m, lights, false)(f, o);
    const float expected = g::linearToSRGB(g::vec3(0.489f / 3.14159265f)).x;
    CHECK(std::fabs(o.x - expected) < 1e-5f);

    // §17.2.2.6: Occlusion removes reflected light and preserves emission.
    // With or without a light, the pixel now emits exactly the authored 0.25.
    m.textures.push_back(inlineRef(ex::TextureRef::Slot::Occlusion, 0));
    m.emissive = {0.25f, 0.25f, 0.25f};
    makePbrShader(m, lights, false)(f, o);
    const float emissive = g::linearToSRGB(g::vec3(0.25f)).x;
    CHECK(std::fabs(o.x - emissive) < 1e-5f);
    makePbrShader(m, {}, false)(f, o);
    CHECK(std::fabs(o.x - emissive) < 1e-5f);

    m.textures.clear();
    m.emissive = {0.0f, 0.0f, 0.0f};
    makePbrShader(m, {}, false)(f, o);
    CHECK(o.x == 0.0f && o.y == 0.0f && o.z == 0.0f);
  }

  // Unlit MASK (12.4.2): a fragment below alphaCutoff is discarded, one at or
  // above it is kept.
  {
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Unlit;
    m.emissive = {1, 1, 1};
    m.alphaMode = ex::AlphaMode::Mask;
    m.alphaCutoff = 0.5f;
    m.transparency = 0.9f;
    g::vec4 o;
    CHECK(!makeUnlitShader(m, false)(f, o));
    m.transparency = 0.25f;
    CHECK(makeUnlitShader(m, false)(f, o));
  }

  // Per-vertex colour alpha (17.2.2.3): a Color node keeps the material's
  // 1 - transparency, a ColorRGBA node replaces it, for every material model.
  {
    ex::MaterialDesc m;
    m.transparency = 0.75f;
    m.phong.diffuse = {1, 1, 1};
    m.physical.baseColor = {1, 1, 1};
    FragmentInput fc = frontFrag();
    fc.color = {1.0f, 0.0f, 0.0f, 0.5f};
    for (ex::MaterialModel model : {ex::MaterialModel::Phong, ex::MaterialModel::Physical,
                                    ex::MaterialModel::Unlit}) {
      m.model = model;
      g::vec4 o;
      makeModelShader(m, lights, VertexColors(true, false), false)(fc, o);
      CHECK(o.w > 0.249f && o.w < 0.251f); // Color: the material's alpha.
      makeModelShader(m, lights, VertexColors(true, true), false)(fc, o);
      CHECK(o.w > 0.499f && o.w < 0.501f); // ColorRGBA: its own.
      makeModelShader(m, lights, VertexColors(), false)(fc, o);
      CHECK(o.w > 0.249f && o.w < 0.251f); // no colours.
    }
  }

  // Phong occlusion (17.2.2.3): occlusionTexture scales the summed light
  // contributions towards its red channel by occlusionStrength, and leaves
  // the emissive term alone.
  {
    ex::MaterialDesc m;
    m.model = ex::MaterialModel::Phong;
    m.phong.diffuse = {1, 1, 1};
    m.phong.specular = {0, 0, 0};
    m.phong.ambientIntensity = 0.0f;
    m.emissive = {0.25f, 0.0f, 0.0f};
    g::vec4 plain;
    makePhongShader(m, lights, false)(f, plain);
    CHECK(plain.y > 0.99f); // head-on white light on white diffuse.

    m.textures.push_back(inlineRef(ex::TextureRef::Slot::Occlusion, 0));
    m.phong.occlusionStrength = 1.0f;
    g::vec4 full;
    makePhongShader(m, lights, false)(f, full);
    CHECK(full.y < 0.01f);                     // light removed...
    CHECK(full.x > 0.249f && full.x < 0.251f); // ...emissive kept.

    m.phong.occlusionStrength = 0.5f;
    g::vec4 half;
    makePhongShader(m, lights, false)(f, half);
    CHECK(half.y > 0.49f && half.y < 0.51f);

    m.phong.occlusionStrength = 0.0f;
    g::vec4 none;
    makePhongShader(m, lights, false)(f, none);
    CHECK(none.y > 0.99f);
  }

  // A +V normal texture points along the texture's V tangent. A
  // V-mirrored mapping reverses that tangent but leaves U and N intact.
  {
    ex::MaterialDesc material;
    material.phong.diffuse = {0.8f, 0.8f, 0.8f};
    material.physical.baseColor = {0.8f, 0.8f, 0.8f};
    material.physical.roughness = 1.0f;
    auto normal = inlineRef(ex::TextureRef::Slot::Normal, 128);
    normal.inlinePixels.data = {128, 255, 160, 255};
    material.textures.push_back(normal);
    EyeLight light;
    light.dirEye = g::normalize(g::vec3{0, -1, -0.5f});
    FragmentInput sample = frontFrag();
    sample.dPosEyeDx = {1, 0, 0};
    sample.dPosEyeDy = {0, 1, 0};
    sample.dTexDx = {1, 0};
    for (const auto model : {ex::MaterialModel::Phong, ex::MaterialModel::Physical}) {
      material.model = model;
      const auto shader = model == ex::MaterialModel::Phong
          ? makePhongShader(material, {light}, false)
          : makePbrShader(material, {light}, false);
      g::vec4 regular, mirrored;
      sample.dTexDy = {0, 1};
      CHECK(shader(sample, regular));
      sample.dTexDy = {0, -1};
      CHECK(shader(sample, mirrored));
      CHECK(regular.x > mirrored.x + 0.1f);
    }
  }

  if (failures) { std::fprintf(stderr, "material_shader_test: %d failure(s)\n", failures); return 1; }
  std::printf("material_shader_test: OK\n");
  return 0;
}
