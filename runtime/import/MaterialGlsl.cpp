#include "MaterialGlsl.hpp"
#include "usd_preview_surface_embed.hpp" // generated from shaders/usd_preview_surface.frag

#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <map>
#include <regex>
#include <sstream>

namespace x3d::runtime::importer {
namespace {

// Formats a float as a GLSL literal that always carries a decimal point
// (GLSL requires this to distinguish a float literal from an int literal).
// GLSL has no NaN or infinity literal: NaN bakes as 0.0 and +-inf as +-FLT_MAX.
std::string glslFloat(float v) {
  if (std::isnan(v)) v = 0.0f;
  else if (std::isinf(v)) v = v > 0 ? std::numeric_limits<float>::max() : std::numeric_limits<float>::lowest();
  std::ostringstream oss;
  oss.imbue(std::locale::classic());
  oss << std::setprecision(9) << v;
  std::string s = oss.str();
  if (s.find('.') == std::string::npos && s.find('e') == std::string::npos) s += ".0";
  return s;
}

std::string glslVec3(const Vec3& v) {
  return "vec3(" + glslFloat(v.x) + ", " + glslFloat(v.y) + ", " + glslFloat(v.z) + ")";
}

std::string glslVec4(const Vec4& v) {
  return "vec4(" + glslFloat(v.x) + ", " + glslFloat(v.y) + ", " + glslFloat(v.z) + ", " + glslFloat(v.w) + ")";
}

// AlphaMode {Opaque, Mask, Blend} matches the canonical shader's uAlphaMode convention (usd_preview_surface.frag):
// 0=Opaque, 1=Mask, 2=Blend (RenderItem.hpp static_asserts pin the wire
// contract; shaders discard on uAlphaMode == 1). Map explicitly so the
// intent survives any enum-order change.
int glslAlphaMode(AlphaMode mode) {
  switch (mode) {
    case AlphaMode::Opaque: return 0;
    case AlphaMode::Mask: return 1;
    case AlphaMode::Blend: return 2;
  }
  return 0;
}

// One `uniform` -> `const` substitution.
struct BakedConst {
  std::string type;   // GLSL type as declared in the canonical shader
  std::string value;  // literal expression
};

// Builds the name -> const-value table for one material. Only the
// UsdPreviewSurface material-scalar uniforms are baked; sampler2D texture
// slots, uHasColors, and the light uniforms are left as `uniform`
// (host-bound at runtime) — see glsl_emit.hpp.
std::map<std::string, BakedConst> bakedConstsFor(const ImportMaterial& mat) {
  Vec4 baseColor;
  float metallic;
  float roughness;
  if (mat.pbr) {
    baseColor = mat.pbr->baseColor;
    metallic = mat.pbr->metallic;
    roughness = mat.pbr->roughness;
  } else {
    baseColor = Vec4{mat.diffuse.x, mat.diffuse.y, mat.diffuse.z, mat.opacity};
    metallic = 0.0f;
    roughness = 0.5f;
  }
  const float alphaCutoff = mat.opacityThreshold > 0.0f ? mat.opacityThreshold : mat.alphaCutoff;

  std::map<std::string, BakedConst> out;
  out["uBaseColor"] = {"vec4", glslVec4(baseColor)};
  out["uMetallic"] = {"float", glslFloat(metallic)};
  out["uRoughness"] = {"float", glslFloat(roughness)};
  out["uEmissive"] = {"vec3", glslVec3(mat.emissive)};
  out["uNormalScale"] = {"float", glslFloat(mat.normalScale)};
  out["uOcclusionStrength"] = {"float", glslFloat(mat.occlusionStrength)};
  out["uAlphaMode"] = {"int", std::to_string(glslAlphaMode(mat.alpha))};
  out["uAlphaCutoff"] = {"float", glslFloat(alphaCutoff)};
  out["uUseSpecularWorkflow"] = {"int", mat.useSpecularWorkflow ? "1" : "0"};
  out["uSpecularColor"] = {"vec3", glslVec3(mat.specular)};
  out["uIor"] = {"float", glslFloat(mat.ior)};
  out["uClearcoat"] = {"float", glslFloat(mat.clearcoat)};
  out["uClearcoatRoughness"] = {"float", glslFloat(mat.clearcoatRoughness)};
  out["uSpecularWeight"] = {"float", glslFloat(mat.specularWeight)};
  out["uSpecularTint"] = {"vec3", glslVec3(mat.specularTint)};
  out["uOpacityMode"] = {"int", std::to_string(static_cast<int>(mat.opacityMode))};
  out["uOpacityThreshold"] = {"float", glslFloat(mat.opacityThreshold)};
  out["uHasBaseColorTex"] = {"int", mat.textures.baseColor ? "1" : "0"};
  out["uHasNormalTex"] = {"int", mat.textures.normal ? "1" : "0"};
  out["uHasEmissiveTex"] = {"int", mat.textures.emissive ? "1" : "0"};
  out["uHasMetallicRoughnessTex"] = {"int", mat.textures.metallicRoughness ? "1" : "0"};
  out["uHasOcclusionTex"] = {"int", mat.textures.occlusion ? "1" : "0"};
  return out;
}

// Matches a single-line `uniform TYPE NAME;` (or `NAME[N];`) declaration,
// capturing indent/type/name/array-suffix/trailing text (e.g. a `//` comment)
// so non-baked declarations (sampler2D slots, light arrays, uHasColors) are
// left untouched and baked ones can be rewritten in place, comment included.
const std::regex kUniformLine(R"(^(\s*)uniform\s+(\w+)\s+(\w+)(\[[0-9]+\])?\s*;(.*)$)");

} // namespace

std::string materialGlsl(const ImportMaterial& mat) {
  const auto baked = bakedConstsFor(mat);

  std::istringstream in(kUsdPreviewSurfaceFragSource);
  std::ostringstream out;
  std::string line;
  bool first = true;
  while (std::getline(in, line)) {
    if (!first) out << '\n';
    first = false;

    std::smatch m;
    if (std::regex_match(line, m, kUniformLine)) {
      const std::string indent = m[1].str();
      const std::string name = m[3].str();
      const std::string arraySuffix = m[4].str();
      const std::string trailing = m[5].str();
      auto it = baked.find(name);
      // Only rewrite scalar (non-array) declarations that are in the bake
      // table; array uniforms (uLightDirEye[8], uLightColor[8]) and
      // sampler2D/uHasColors are never in the table, so they pass through
      // to the fallback append below, unchanged.
      if (it != baked.end() && arraySuffix.empty()) {
        out << indent << "const " << it->second.type << " " << name << " = "
            << it->second.value << ";" << trailing;
        continue;
      }
    }
    out << line;
  }
  return out.str();
}

} // namespace x3d::runtime::importer
