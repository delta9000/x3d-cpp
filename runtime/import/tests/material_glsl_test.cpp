// material_glsl_test.cpp — materialGlsl() bakes the material into the
// canonical UsdPreviewSurface shader.
#include "MaterialGlsl.hpp"

#include "doctest/doctest.h"

#include <limits>
#include <string>

namespace imp = x3d::runtime::importer;

TEST_CASE("materialGlsl: scalar uniforms become constants") {
  imp::ImportMaterial m;
  m.pbr = imp::PbrParams{{0.25f, 0.5f, 0.75f, 1.0f}, 0.1f, 0.4f};
  m.ior = 1.25f;
  m.clearcoat = 0.5f;
  m.useSpecularWorkflow = true;
  m.specularWeight = 0.5f;
  m.specularTint = {1, 0.25f, 0};
  const std::string glsl = imp::materialGlsl(m);
  CHECK(glsl.find("#version") != std::string::npos);
  CHECK(glsl.find("const float uIor = 1.25") != std::string::npos);
  CHECK(glsl.find("const float uClearcoat = 0.5") != std::string::npos);
  CHECK(glsl.find("const float uSpecularWeight = 0.5") != std::string::npos);
  CHECK(glsl.find("const vec3 uSpecularTint = vec3(1.0, 0.25, 0.0)") != std::string::npos);
  CHECK(glsl.find("uniform float uIor") == std::string::npos);
  // Samplers stay uniforms for the host to bind.
  CHECK(glsl.find("uniform sampler2D") != std::string::npos);
}

TEST_CASE("materialGlsl: non-finite parameters bake as finite literals") {
  imp::ImportMaterial m;
  m.pbr = imp::PbrParams{{0.25f, 0.5f, 0.75f, 1.0f}, 0.1f, 0.4f};
  m.ior = std::numeric_limits<float>::quiet_NaN();
  m.clearcoat = std::numeric_limits<float>::infinity();
  const std::string glsl = imp::materialGlsl(m);
  CHECK(glsl.find("const float uIor = 0.0;") != std::string::npos);
  CHECK(glsl.find("const float uClearcoat = 3.40282347e+38;") != std::string::npos);
  CHECK(glsl.find("nan") == std::string::npos);
  CHECK(glsl.find("inf") == std::string::npos);
}
