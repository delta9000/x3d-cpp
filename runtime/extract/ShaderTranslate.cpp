#include "ShaderTranslate.hpp"

#include "GlslPreprocessor.hpp"
#include "codecs/FromChars.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>
#include <set>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace x3d::runtime::extract {

namespace {

using glsl::evaluateInteger;
using glsl::GlslError;
using glsl::Token;
using glsl::Tokens;
using TokenKind = Token::Kind;
using Range = std::span<const Token>;
using Stage = ShaderStageDesc::Stage;

// A GLSL compiler descends into expressions, blocks and types by recursion,
// so the text handed to one stays within these.
constexpr int kMaxDepth = 128;
constexpr std::size_t kMaxStatementTokens = 4096;
constexpr std::size_t kMaxStructs = 256;
constexpr std::size_t kMaxUniforms = 4096;
constexpr std::int64_t kMaxElements = std::int64_t{1} << 20;

// ---- types ----

struct Type {
  ShaderScalar scalar = ShaderScalar::Float;
  std::uint32_t columns = 1, rows = 1;
  bool operator==(const Type &) const = default;
};

std::optional<Type> builtinType(std::string_view name) {
  if (name == "float") return Type{};
  if (name == "int") return Type{ShaderScalar::Int, 1, 1};
  if (name == "uint") return Type{ShaderScalar::Uint, 1, 1};
  if (name == "bool") return Type{ShaderScalar::Bool, 1, 1};
  const auto size = [](char c) { return c >= '2' && c <= '4' ? static_cast<std::uint32_t>(c - '0') : 0u; };
  const auto vector = [&](std::string_view prefix, ShaderScalar scalar) -> std::optional<Type> {
    if (name.size() != prefix.size() + 1 || !name.starts_with(prefix) || !size(name.back()))
      return std::nullopt;
    return Type{scalar, 1, size(name.back())};
  };
  if (const auto t = vector("vec", ShaderScalar::Float)) return t;
  if (const auto t = vector("ivec", ShaderScalar::Int)) return t;
  if (const auto t = vector("uvec", ShaderScalar::Uint)) return t;
  if (const auto t = vector("bvec", ShaderScalar::Bool)) return t;
  if (name.starts_with("mat") && (name.size() == 4 || (name.size() == 6 && name[4] == 'x'))) {
    const auto columns = size(name[3]), rows = size(name.back());
    if (columns && rows) return Type{ShaderScalar::Float, columns, rows};
  }
  return std::nullopt;
}

std::string typeName(const Type &t) {
  if (t.columns > 1) {
    const auto c = std::to_string(t.columns);
    return t.columns == t.rows ? "mat" + c : "mat" + c + "x" + std::to_string(t.rows);
  }
  static constexpr const char *scalars[] = {"float", "int", "uint", "bool"};
  static constexpr const char *vectors[] = {"vec", "ivec", "uvec", "bvec"};
  const auto i = static_cast<std::size_t>(t.scalar);
  return t.rows == 1 ? scalars[i] : vectors[i] + std::to_string(t.rows);
}

std::optional<TranslatedTexture::Dimension> samplerType(std::string_view name) {
  using D = TranslatedTexture::Dimension;
  if (name == "sampler2D") return D::Tex2D;
  if (name == "sampler3D") return D::Tex3D;
  if (name == "samplerCube") return D::Cube;
  return std::nullopt;
}

bool opaqueType(std::string_view name) {
  return name.find("sampler") != std::string_view::npos ||
         name.find("image") != std::string_view::npos || name == "atomic_uint";
}

// ---- names ----

// Words GLSL 4.50 reserves that older sources use as names.
bool reservedWord(std::string_view name) {
  static constexpr std::array<std::string_view, 28> kWords{
      "buffer",   "shared",    "coherent", "volatile",  "restrict",  "readonly", "writeonly",
      "sample",   "patch",     "precise",  "subroutine", "resource", "sampler",  "texture",
      "texture1D", "texture2D", "texture3D", "textureCube", "image1D", "image2D", "image3D",
      "double",   "smooth",    "flat",     "layout",    "centroid",  "noperspective", "uint"};
  return std::ranges::find(kWords, name) != kWords.end();
}

// Built-in inputs, outputs and state of OpenGL 2. Each becomes an ordinary
// declaration under the name legacyName gives.
struct Legacy {
  enum class Role : std::uint8_t { Attribute, Uniform, Output, Input, Private };
  std::string_view name;
  std::string_view type;
  Role role;
  std::optional<Stage> stage;
  std::string_view link = {}; // the varying's name across the stages
  bool array = false;
};
constexpr Legacy kLegacy[] = {
    {"gl_Vertex", "vec4", Legacy::Role::Attribute, Stage::Vertex},
    {"gl_Normal", "vec3", Legacy::Role::Attribute, Stage::Vertex},
    {"gl_Color", "vec4", Legacy::Role::Attribute, Stage::Vertex},
    {"gl_FogCoord", "float", Legacy::Role::Attribute, Stage::Vertex},
    {"gl_MultiTexCoord0", "vec4", Legacy::Role::Attribute, Stage::Vertex},
    {"gl_MultiTexCoord1", "vec4", Legacy::Role::Attribute, Stage::Vertex},
    {"gl_MultiTexCoord2", "vec4", Legacy::Role::Attribute, Stage::Vertex},
    {"gl_MultiTexCoord3", "vec4", Legacy::Role::Attribute, Stage::Vertex},
    {"gl_ModelViewMatrix", "mat4", Legacy::Role::Uniform, std::nullopt},
    {"gl_ProjectionMatrix", "mat4", Legacy::Role::Uniform, std::nullopt},
    {"gl_ModelViewProjectionMatrix", "mat4", Legacy::Role::Uniform, std::nullopt},
    {"gl_NormalMatrix", "mat3", Legacy::Role::Uniform, std::nullopt},
    {"gl_TextureMatrix", "mat4", Legacy::Role::Uniform, std::nullopt, {}, true},
    {"gl_FrontColor", "vec4", Legacy::Role::Output, Stage::Vertex, "gl_Color"},
    {"gl_BackColor", "vec4", Legacy::Role::Private, Stage::Vertex},
    {"gl_ClipVertex", "vec4", Legacy::Role::Private, Stage::Vertex},
    {"gl_Color", "vec4", Legacy::Role::Input, Stage::Fragment, "gl_Color"},
    {"gl_TexCoord", "vec4", Legacy::Role::Output, Stage::Vertex, "gl_TexCoord", true},
    {"gl_TexCoord", "vec4", Legacy::Role::Input, Stage::Fragment, "gl_TexCoord", true},
    {"gl_FogFragCoord", "float", Legacy::Role::Output, Stage::Vertex, "gl_FogFragCoord"},
    {"gl_FogFragCoord", "float", Legacy::Role::Input, Stage::Fragment, "gl_FogFragCoord"},
};
bool legacyName(std::string_view name) {
  return std::ranges::any_of(kLegacy, [&](const Legacy &l) { return l.name == name; });
}

// The identifier a source name is written as.
std::string emitted(const std::string &name) {
  if (legacyName(name)) return "x3dl_" + name.substr(3);
  if (reservedWord(name)) return "x3dk_" + name;
  return name;
}

struct StreamName {
  std::string_view name;
  TranslatedAttribute::Stream stream;
  std::uint32_t set = 0;
};
using Stream = TranslatedAttribute::Stream;
constexpr StreamName kStreamNames[] = {
    {"x3d_Vertex", Stream::Position},        {"x3d_Normal", Stream::Normal},
    {"x3d_Color", Stream::Color},            {"x3d_FogDepth", Stream::FogDepth},
    {"x3d_TexCoord", Stream::TexCoord},      {"x3d_TexCoord0", Stream::TexCoord},
    {"x3d_TexCoord1", Stream::TexCoord, 1},  {"x3d_TexCoord2", Stream::TexCoord, 2},
    {"x3d_TexCoord3", Stream::TexCoord, 3},  {"castle_Vertex", Stream::Position},
    {"castle_Normal", Stream::Normal},       {"castle_ColorPerVertex", Stream::Color},
    {"castle_MultiTexCoord0", Stream::TexCoord}, {"castle_MultiTexCoord1", Stream::TexCoord, 1},
    {"castle_MultiTexCoord2", Stream::TexCoord, 2}, {"castle_MultiTexCoord3", Stream::TexCoord, 3},
    {"position", Stream::Position},          {"normal", Stream::Normal},
    {"color", Stream::Color},                {"texcoord", Stream::TexCoord},
    {"gl_Vertex", Stream::Position},         {"gl_Normal", Stream::Normal},
    {"gl_Color", Stream::Color},             {"gl_FogCoord", Stream::FogDepth},
    {"gl_MultiTexCoord0", Stream::TexCoord}, {"gl_MultiTexCoord1", Stream::TexCoord, 1},
    {"gl_MultiTexCoord2", Stream::TexCoord, 2}, {"gl_MultiTexCoord3", Stream::TexCoord, 3},
};
// The locations of the OpenGL reference host, for `layout(location = n) in`.
constexpr std::array<StreamName, 8> kStreamLocations{{{{}, Stream::Position},
                                                       {{}, Stream::Normal},
                                                       {{}, Stream::Color},
                                                       {{}, Stream::TexCoord},
                                                       {{}, Stream::None},
                                                       {{}, Stream::TexCoord, 1},
                                                       {{}, Stream::TexCoord, 2},
                                                       {{}, Stream::TexCoord, 3}}};
constexpr int kFogDepthLocation = 12;

// ---- X_ITE's shader environment ----

// Predefined before every source. The values are X_ITE's.
constexpr std::string_view kPrelude = R"(
#define GL_ES 1
#define __VERSION__ 100
#define GL_FRAGMENT_PRECISION_HIGH 1
#define GL_OES_standard_derivatives 1
#define GL_EXT_shader_texture_lod 1
#define GL_EXT_frag_depth 1
#define X_ITE 1
#define x3d_None 0
#define x3d_GeometryPoints 0
#define x3d_GeometryLines 1
#define x3d_Geometry2D 2
#define x3d_Geometry3D 3
#define x3d_MaxClipPlanes 6
#define x3d_NoneClipPlane vec4(88.0, 51.0, 68.0, 33.0)
#define x3d_NoneFog 0
#define x3d_LinearFog 1
#define x3d_ExponentialFog 2
#define x3d_MaxLights 8
#define x3d_NoneLight 0
#define x3d_DirectionalLight 1
#define x3d_PointLight 2
#define x3d_SpotLight 3
#define x3d_MaxTextures 4
#define x3d_NoneTexture 0
#define x3d_TextureType2D 2
#define x3d_TextureType3D 3
#define x3d_TextureTypeCube 4
)";
// Struct types it declares for the author, each added when a source uses the
// name without declaring it.
constexpr std::pair<std::string_view, std::string_view> kStructs[] = {
    {"x3d_FogParameters",
     "struct x3d_FogParameters { int type; vec3 color; float visibilityStart; float visibilityRange; "
     "mat3 matrix; };"},
    {"x3d_LightSourceParameters",
     "struct x3d_LightSourceParameters { int type; vec3 color; float intensity; float ambientIntensity; "
     "vec3 attenuation; vec3 location; vec3 direction; float radius; float beamWidth; float cutOffAngle; "
     "mat3 matrix; };"},
    {"x3d_PointPropertiesParameters",
     "struct x3d_PointPropertiesParameters { float pointSizeScaleFactor; float pointSizeMinValue; "
     "float pointSizeMaxValue; vec3 attenuation; };"},
    {"x3d_FillPropertiesParameters",
     "struct x3d_FillPropertiesParameters { bool filled; bool hatched; vec3 hatchColor; float scale; };"},
    {"x3d_UnlitMaterialParameters",
     "struct x3d_UnlitMaterialParameters { vec3 emissiveColor; float normalScale; float transparency; };"},
    {"x3d_MaterialParameters",
     "struct x3d_MaterialParameters { float ambientIntensity; vec3 diffuseColor; vec3 specularColor; "
     "vec3 emissiveColor; float shininess; float occlusionStrength; float normalScale; "
     "float transparency; };"},
    {"x3d_PhysicalMaterialParameters",
     "struct x3d_PhysicalMaterialParameters { vec3 baseColor; float metallic; float roughness; "
     "vec3 emissiveColor; float occlusionStrength; float normalScale; float transparency; };"},
};

// ---- built-in functions ----

// Functions naga or WGSL lacks, or that need OpenGL's window origin. Calls are
// renamed to these, and each used name's text is added.
struct Helper {
  std::string_view name; // the GLSL function
  std::string_view text; // defines x3dh_<name>
};
constexpr Helper kHelpers[] = {
    {"dFdy", R"(
float x3dh_dFdy(float v) { return -dFdy(v); }
vec2 x3dh_dFdy(vec2 v) { return -dFdy(v); }
vec3 x3dh_dFdy(vec3 v) { return -dFdy(v); }
vec4 x3dh_dFdy(vec4 v) { return -dFdy(v); }
)"},
    {"modf", R"(
float x3dh_modf(float x, out float i) { i = trunc(x); return x - i; }
vec2 x3dh_modf(vec2 x, out vec2 i) { i = trunc(x); return x - i; }
vec3 x3dh_modf(vec3 x, out vec3 i) { i = trunc(x); return x - i; }
vec4 x3dh_modf(vec4 x, out vec4 i) { i = trunc(x); return x - i; }
)"},
    {"outerProduct", R"(
mat2 x3dh_outerProduct(vec2 c, vec2 r) { return mat2(c * r.x, c * r.y); }
mat3 x3dh_outerProduct(vec3 c, vec3 r) { return mat3(c * r.x, c * r.y, c * r.z); }
mat4 x3dh_outerProduct(vec4 c, vec4 r) { return mat4(c * r.x, c * r.y, c * r.z, c * r.w); }
)"},
    {"matrixCompMult", R"(
mat2 x3dh_matrixCompMult(mat2 a, mat2 b) { return mat2(a[0] * b[0], a[1] * b[1]); }
mat3 x3dh_matrixCompMult(mat3 a, mat3 b) { return mat3(a[0] * b[0], a[1] * b[1], a[2] * b[2]); }
mat4 x3dh_matrixCompMult(mat4 a, mat4 b) {
  return mat4(a[0] * b[0], a[1] * b[1], a[2] * b[2], a[3] * b[3]);
}
)"},
    {"isnan", R"(
bool x3dh_isnan(float v) { return (floatBitsToUint(v) & 0x7fffffffu) > 0x7f800000u; }
bvec2 x3dh_isnan(vec2 v) { return bvec2(x3dh_isnan(v.x), x3dh_isnan(v.y)); }
bvec3 x3dh_isnan(vec3 v) { return bvec3(x3dh_isnan(v.x), x3dh_isnan(v.y), x3dh_isnan(v.z)); }
bvec4 x3dh_isnan(vec4 v) { return bvec4(x3dh_isnan(v.x), x3dh_isnan(v.y), x3dh_isnan(v.z), x3dh_isnan(v.w)); }
)"},
    {"isinf", R"(
bool x3dh_isinf(float v) { return (floatBitsToUint(v) & 0x7fffffffu) == 0x7f800000u; }
bvec2 x3dh_isinf(vec2 v) { return bvec2(x3dh_isinf(v.x), x3dh_isinf(v.y)); }
bvec3 x3dh_isinf(vec3 v) { return bvec3(x3dh_isinf(v.x), x3dh_isinf(v.y), x3dh_isinf(v.z)); }
bvec4 x3dh_isinf(vec4 v) { return bvec4(x3dh_isinf(v.x), x3dh_isinf(v.y), x3dh_isinf(v.z), x3dh_isinf(v.w)); }
)"},
};

/// The GLSL 4.50 name of a texture lookup function; empty for other names.
std::string_view textureFunction(std::string_view name) {
  static constexpr std::pair<std::string_view, std::string_view> kNames[] = {
      {"texture", "texture"},           {"texture2D", "texture"},
      {"texture3D", "texture"},         {"textureCube", "texture"},
      {"texture2DProj", "textureProj"}, {"texture3DProj", "textureProj"},
      {"textureProj", "textureProj"},   {"texture2DLod", "textureLod"},
      {"texture3DLod", "textureLod"},   {"textureCubeLod", "textureLod"},
      {"textureLod", "textureLod"},     {"texture2DLodEXT", "textureLod"},
      {"textureCubeLodEXT", "textureLod"}, {"texture2DGradEXT", "textureGrad"},
      {"textureCubeGradEXT", "textureGrad"}, {"textureGrad", "textureGrad"},
      {"texture2DProjLod", "textureProjLod"}, {"texture2DProjLodEXT", "textureProjLod"},
      {"textureProjLod", "textureProjLod"}, {"textureSize", "textureSize"},
      {"texelFetch", "texelFetch"},     {"textureOffset", "textureOffset"},
      {"textureLodOffset", "textureLodOffset"}, {"texelFetchOffset", "texelFetchOffset"},
  };
  for (const auto &[from, to] : kNames)
    if (from == name) return to;
  return {};
}

// ---- declarations ----

struct Variable {
  std::string type;
  std::string name;  // as the source spells it
  std::uint32_t count = 0; // array elements; 0 when not an array
  Tokens initializer;
  std::string link;  // varyings: the name the stages share
  std::string interpolation;
  int location = -1;
};

struct Struct {
  std::string name;
  std::vector<Variable> members;
};

struct Function {
  Tokens signature; // return type, name, parameter list
  std::string name;
  std::vector<Variable> parameters;
  Tokens body; // with its braces; empty for a prototype
};

struct Item { // in source order
  std::optional<Function> function;
  std::optional<Variable> global;
  bool constant = false;
};

struct Unit {
  Stage stage = Stage::Vertex;
  std::vector<Struct> structs;
  std::vector<Variable> uniforms, samplers, inputs, outputs;
  std::vector<Item> items;
  std::unordered_set<std::string> functions;
  std::unordered_map<std::string, std::int64_t> constants;
  std::unordered_set<std::string> words; // every identifier in the source
  std::uint32_t texCoords = 0;           // elements of gl_TexCoord

  const Struct *findStruct(std::string_view name) const {
    const auto it = std::ranges::find(structs, name, &Struct::name);
    return it == structs.end() ? nullptr : &*it;
  }
  bool isType(const std::string &name) const { return builtinType(name) || findStruct(name); }
};

[[noreturn]] void fail(const std::string &message) { throw GlslError(message); }

// Bounds on the shape of the text a recursive compiler reads.
void checkShape(const Tokens &tokens) {
  std::string open; // the brackets around this token
  std::size_t statement = 0;
  // Statements around this one, those without braces too ("for (;;) if (a) ...").
  // `outer` has the count at each open brace.
  int nested = 0, parentheses = 0;
  std::vector<int> outer{0};
  const auto control = [](const Token &t) {
    return t.is("if") || t.is("for") || t.is("while") || t.is("do") || t.is("switch");
  };
  // An else belongs to a statement that is still open.
  const auto endStatement = [&](std::size_t i) {
    if (i + 1 == tokens.size() || !tokens[i + 1].is("else")) nested = outer.back();
  };
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const Token &t = tokens[i];
    if (t.kind == TokenKind::Punctuator) {
      if (t.is("(") || t.is("[") || t.is("{")) {
        open += t.text;
        if (t.is("{")) outer.push_back(nested);
        else ++parentheses;
      } else if (t.is(")") || t.is("]") || t.is("}")) {
        const char opener = t.is(")") ? '(' : t.is("]") ? '[' : '{';
        if (!open.ends_with(opener)) fail("unbalanced " + t.text);
        open.pop_back();
        if (!t.is("}")) --parentheses;
        else if (outer.size() > 1) {
          outer.pop_back();
          endStatement(i);
        }
      }
      if (t.is(";") && parentheses == 0) endStatement(i);
      if (t.is(";") || t.is("{") || t.is("}") || t.is(",")) statement = 0;
      else ++statement;
    } else {
      if (control(t)) ++nested;
      ++statement;
    }
    if (static_cast<int>(open.size()) + nested > kMaxDepth) fail("the shader nests too deeply");
    if (statement > kMaxStatementTokens) fail("a shader expression is too long");
  }
  if (!open.empty()) fail("unbalanced brackets");
}

class Parser {
public:
  Parser(Unit &unit, const Tokens &tokens) : u_(unit), t_(tokens) {}

  void run() {
    while (at_ < t_.size()) declaration();
  }

private:
  bool is(std::string_view s, std::size_t ahead = 0) const {
    return at_ + ahead < t_.size() && t_[at_ + ahead].is(s);
  }
  bool accept(std::string_view s) {
    if (!is(s)) return false;
    ++at_;
    return true;
  }
  void expect(std::string_view s) {
    if (!accept(s))
      fail("expected " + std::string(s) + (at_ < t_.size() ? " before " + t_[at_].text : ""));
  }
  std::string identifier() {
    if (at_ >= t_.size() || !t_[at_].identifier())
      fail("expected a name" + (at_ < t_.size() ? " before " + t_[at_].text : ""));
    const std::string &name = t_[at_].text;
    if (name.starts_with("x3dh_") || name.starts_with("x3di_") || name.starts_with("x3dk_") ||
        name.starts_with("x3dl_") || name.starts_with("x3dq_") || name.starts_with("x3du_") ||
        name.starts_with("x3dv_"))
      fail("reserved name " + name);
    ++at_;
    return name;
  }
  std::size_t closing(std::size_t open) const {
    int depth = 0;
    for (std::size_t i = open; i < t_.size(); ++i) {
      if (t_[i].kind != TokenKind::Punctuator) continue;
      if (t_[i].is("(") || t_[i].is("[") || t_[i].is("{")) ++depth;
      else if (t_[i].is(")") || t_[i].is("]") || t_[i].is("}")) {
        if (--depth == 0) return i;
      }
    }
    fail("unbalanced brackets");
  }
  Range slice(std::size_t from, std::size_t to) const {
    return Range(t_).subspan(from, to - from);
  }
  std::optional<std::int64_t> constant(Range tokens) const {
    return evaluateInteger(tokens, [&](const std::string &name) -> std::optional<std::int64_t> {
      const auto it = u_.constants.find(name);
      return it == u_.constants.end() ? std::nullopt : std::optional(it->second);
    });
  }

  struct Qualifiers {
    std::string storage, interpolation;
    bool constant = false, invariant = false;
    int location = -1;
  };

  Qualifiers qualifiers() {
    Qualifiers q;
    for (; at_ < t_.size() && t_[at_].identifier(); ++at_) {
      const std::string &w = t_[at_].text;
      if (w == "layout" && is("(", 1)) {
        const auto close = closing(at_ + 1);
        for (std::size_t i = at_ + 2; i + 2 < close + 1; ++i)
          if (t_[i].is("location") && t_[i + 1].is("=")) {
            std::size_t end = i + 2;
            while (end < close && !t_[end].is(",")) ++end;
            const auto value = constant(slice(i + 2, end));
            if (!value || *value < 0 || *value > 255) fail("malformed layout location");
            q.location = static_cast<int>(*value);
          }
        at_ = close;
      } else if (w == "uniform" || w == "attribute" || w == "varying" || w == "in" || w == "out") {
        q.storage = w;
      } else if (w == "const") {
        q.constant = true;
      } else if (w == "flat" || w == "noperspective" || w == "centroid") {
        q.interpolation += w + " ";
      } else if (w == "invariant" || w == "precise") {
        q.invariant = true;
      } else if (w == "buffer" || w == "shared" || w == "patch" || w == "subroutine") {
        // An older source may use these as names, never first in a declaration.
        fail("unsupported qualifier " + w);
      } else if (w != "smooth" && w != "highp" && w != "mediump" && w != "lowp" && w != "sample") {
        break;
      }
    }
    return q;
  }

  // `[expression]`, or `[]` sized by the initializer that follows.
  std::uint32_t arraySize() {
    if (!is("[")) return 0;
    const auto close = closing(at_);
    std::int64_t count = 0;
    if (close == at_ + 1) {
      std::size_t open = close + 1;
      while (open < t_.size() && !t_[open].is(";") && !t_[open].is("(")) ++open;
      if (open >= t_.size() || !t_[open].is("(")) fail("an array has no size");
      const auto end = closing(open);
      int depth = 0;
      count = end > open + 1;
      for (std::size_t i = open; i < end; ++i) {
        if (t_[i].is("(") || t_[i].is("[")) ++depth;
        else if (t_[i].is(")") || t_[i].is("]")) --depth;
        else if (t_[i].is(",") && depth == 1) ++count;
      }
    } else {
      const auto value = constant(slice(at_ + 1, close));
      if (!value) fail("an array size is not a constant");
      count = *value;
    }
    if (count < 1 || count > kMaxElements) fail("an array has an unsupported size");
    at_ = close + 1;
    if (is("[")) fail("arrays of arrays are not supported");
    return static_cast<std::uint32_t>(count);
  }

  // The declarators after a type, up to the semicolon.
  std::vector<Variable> declarators(const std::string &type, std::uint32_t typeCount) {
    std::vector<Variable> out;
    do {
      Variable v;
      v.type = type;
      v.name = identifier();
      v.count = arraySize();
      if (typeCount && v.count) fail("arrays of arrays are not supported");
      if (typeCount) v.count = typeCount;
      if (accept("=")) {
        const auto from = at_;
        int depth = 0;
        for (; at_ < t_.size(); ++at_) {
          if (t_[at_].is("(") || t_[at_].is("[") || t_[at_].is("{")) ++depth;
          else if (t_[at_].is(")") || t_[at_].is("]") || t_[at_].is("}")) --depth;
          else if (depth == 0 && (t_[at_].is(",") || t_[at_].is(";"))) break;
        }
        v.initializer.assign(t_.begin() + static_cast<std::ptrdiff_t>(from),
                             t_.begin() + static_cast<std::ptrdiff_t>(at_));
        if (v.initializer.empty()) fail("expected a value for " + v.name);
      }
      out.push_back(std::move(v));
      if (out.size() > kMaxUniforms) fail("the shader declares too much");
    } while (accept(","));
    expect(";");
    return out;
  }

  std::vector<Variable> members() {
    expect("{");
    std::vector<Variable> out;
    while (!accept("}")) {
      const Qualifiers q = qualifiers();
      std::string type = identifier();
      if (type == "struct") fail("nested struct declarations are not supported");
      const auto count = arraySize();
      for (Variable &v : declarators(type, count)) {
        v.interpolation = q.interpolation;
        out.push_back(std::move(v));
      }
      if (out.size() > kMaxUniforms) fail("the shader declares too much");
    }
    if (out.empty()) fail("a struct without members");
    return out;
  }

  void addStruct(Struct s) {
    if (u_.structs.size() >= kMaxStructs) fail("the shader declares too many structs");
    if (const Struct *same = u_.findStruct(s.name)) {
      const bool equal = std::ranges::equal(same->members, s.members, sameDeclaration);
      if (!equal) fail("struct " + s.name + " is declared twice");
      return;
    }
    for (const Variable &m : s.members) {
      if (opaqueType(m.type)) fail("samplers in structs are not supported");
      if (!u_.isType(m.type)) fail("unknown type " + m.type);
    }
    u_.structs.push_back(std::move(s));
  }

  static bool sameDeclaration(const Variable &a, const Variable &b) {
    return a.name == b.name && a.type == b.type && a.count == b.count;
  }
  // Adds a variable unless another part has declared it.
  static void addTo(std::vector<Variable> &list, Variable v) {
    const auto same = std::ranges::find(list, v.name, &Variable::name);
    if (same == list.end()) list.push_back(std::move(v));
    else if (!sameDeclaration(*same, v)) fail(v.name + " is declared twice");
    if (list.size() > kMaxUniforms) fail("the shader declares too much");
  }

  void declaration() {
    if (accept(";")) return;
    if (is("precision")) {
      while (at_ < t_.size() && !accept(";")) ++at_;
      return;
    }
    Qualifiers q = qualifiers();
    if (accept(";")) return; // layout(...) in;
    if (q.invariant && q.storage.empty() && (is(";", 1) || is(",", 1))) {
      while (at_ < t_.size() && !accept(";")) ++at_; // invariant gl_Position;
      return;
    }
    std::string type;
    if (accept("struct")) {
      type = is("{") ? "x3dstruct_" + std::to_string(u_.structs.size()) : identifier();
      addStruct({type, members()});
      if (accept(";")) return;
    } else {
      type = identifier();
    }
    if (is("{")) {
      block(type, q);
      return;
    }
    const std::uint32_t typeCount = arraySize();
    if (at_ + 1 < t_.size() && t_[at_].identifier() && is("(", 1)) {
      if (typeCount) fail("functions that return arrays are not supported");
      function(type);
      return;
    }
    std::vector<Variable> variables = declarators(type, typeCount);
    if (!q.storage.empty()) {
      for (Variable &v : variables) store(std::move(v), q);
      return;
    }
    if (opaqueType(type)) fail("a sampler must be a uniform");
    if (!u_.isType(type)) fail("unknown type " + type);
    for (Variable &v : variables) {
      if (q.constant) {
        if (v.initializer.empty()) fail("constant " + v.name + " has no value");
        if (type == "int" || type == "uint")
          if (const auto value = constant(v.initializer); value && !v.count)
            u_.constants.emplace(v.name, *value);
      }
      const auto same = globals_.find(v.name);
      if (same == globals_.end()) {
        globals_.emplace(v.name, u_.items.size());
      } else {
        Variable &first = *u_.items[same->second].global;
        if (!sameDeclaration(first, v)) fail(v.name + " is declared twice");
        if (first.initializer.empty()) first.initializer = std::move(v.initializer);
        continue;
      }
      u_.items.push_back({std::nullopt, std::move(v), q.constant});
    }
  }

  void store(Variable v, const Qualifiers &q) {
    if (v.link.empty()) v.link = v.name;
    v.interpolation = q.interpolation + v.interpolation;
    v.location = q.location;
    if (q.storage == "uniform") {
      if (samplerType(v.type)) {
        if (v.count > kMaxShaderTextures) fail("the shader uses too many textures");
        addTo(u_.samplers, std::move(v));
        return;
      }
      if (opaqueType(v.type)) fail(v.type + " is not supported");
      if (!u_.isType(v.type)) fail("unknown type " + v.type);
      addTo(u_.uniforms, std::move(v));
      return;
    }
    if (!u_.isType(v.type)) fail("unknown type " + v.type);
    if (!v.initializer.empty()) fail(v.name + " cannot have a value");
    const bool input = q.storage == "attribute" || q.storage == "in" ||
                       (q.storage == "varying" && u_.stage == Stage::Fragment);
    addTo(input ? u_.inputs : u_.outputs, std::move(v));
  }

  // `out Name { ... } instance;`: its members link by the block's name.
  void block(const std::string &name, const Qualifiers &q) {
    if (q.storage != "in" && q.storage != "out") fail("uniform blocks are not supported");
    auto fields = members();
    if (name == "gl_PerVertex") {
      while (at_ < t_.size() && !accept(";")) ++at_;
      return;
    }
    if (at_ < t_.size() && t_[at_].identifier()) {
      Variable v;
      v.type = "x3dblock_" + name;
      v.name = identifier();
      v.count = arraySize();
      v.link = name;
      addStruct({v.type, std::move(fields)});
      store(std::move(v), q);
    } else {
      for (Variable &m : fields) {
        m.link = name + "." + m.name;
        store(std::move(m), q);
      }
    }
    expect(";");
  }

  void function(const std::string &type) {
    if (type != "void" && !u_.isType(type)) fail("unknown type " + type);
    Function f;
    f.name = identifier();
    f.signature = {{TokenKind::Identifier, type}, {TokenKind::Identifier, f.name}};
    const auto close = closing(at_);
    ++at_;
    if (is("void") && at_ + 1 == close) ++at_;
    while (at_ < close) {
      Variable p;
      std::string direction = "in";
      for (; at_ < close && t_[at_].identifier(); ++at_) {
        const std::string &w = t_[at_].text;
        if (w == "in" || w == "out" || w == "inout") direction = w;
        else if (w != "const" && w != "highp" && w != "mediump" && w != "lowp" && w != "precise") break;
      }
      p.type = identifier();
      if (!u_.isType(p.type) && !samplerType(p.type)) fail("unsupported parameter type " + p.type);
      const auto typeCount = arraySize();
      if (at_ < close && t_[at_].identifier()) p.name = identifier();
      p.count = arraySize();
      if (typeCount) p.count = typeCount;
      if (samplerType(p.type) && p.count) fail("a sampler array cannot be a parameter");
      p.interpolation = direction;
      f.parameters.push_back(std::move(p));
      if (f.parameters.size() > 256) fail("a function has too many parameters");
      if (at_ < close) expect(",");
    }
    expect(")");
    u_.functions.insert(f.name);
    if (!accept(";")) {
      if (!is("{")) fail("expected the body of " + f.name);
      const auto end = closing(at_);
      f.body.assign(t_.begin() + static_cast<std::ptrdiff_t>(at_),
                    t_.begin() + static_cast<std::ptrdiff_t>(end + 1));
      at_ = end + 1;
    }
    u_.items.push_back({std::move(f), std::nullopt, false});
  }

  Unit &u_;
  const Tokens &t_;
  std::size_t at_ = 0;
  std::unordered_map<std::string, std::size_t> globals_; // items of plain globals
};

// ---- reading a stage ----

// The largest constant index of `name[...]`, plus one.
std::uint32_t elementsUsed(const Tokens &tokens, std::string_view name, std::uint32_t most) {
  std::uint32_t count = 0;
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    if (!tokens[i].is(name)) continue;
    std::uint32_t used = most;
    if (i + 3 < tokens.size() && tokens[i + 1].is("[") && tokens[i + 3].is("]"))
      if (const auto v = evaluateInteger(Range(tokens).subspan(i + 2, 1),
                                         [](const std::string &) { return std::optional<std::int64_t>{}; });
          v && *v >= 0 && *v < most)
        used = static_cast<std::uint32_t>(*v) + 1;
    count = std::max(count, used);
  }
  return count;
}

struct Read {
  Unit unit;
  Tokens tokens;
};

// The parts of one stage. OpenGL links them as separate sources that share
// their global names; here they become one.
Read readStage(const ShaderProgramDesc &program, Stage stage) {
  Read r;
  r.unit.stage = stage;
  for (const ShaderStageDesc &part : program.stages) {
    if (part.stage != stage) continue;
    const Tokens t = glsl::preprocess(part.source, kPrelude).tokens;
    checkShape(t);
    if (r.tokens.size() + t.size() > glsl::kMaxTokens) fail("the shader is too long");
    r.tokens.insert(r.tokens.end(), t.begin(), t.end());
  }
  std::unordered_set<std::string> declared;
  for (std::size_t i = 0; i < r.tokens.size(); ++i) {
    if (!r.tokens[i].identifier()) continue;
    r.unit.words.insert(r.tokens[i].text);
    if (i > 0 && r.tokens[i - 1].is("struct")) declared.insert(r.tokens[i].text);
  }
  r.unit.texCoords = elementsUsed(r.tokens, "gl_TexCoord", 4);
  Tokens types;
  for (const auto &[name, text] : kStructs)
    if (r.unit.words.contains(std::string(name)) && !declared.contains(std::string(name))) {
      const Tokens t = glsl::tokenize(text);
      types.insert(types.end(), t.begin(), t.end());
    }
  r.tokens.insert(r.tokens.begin(), types.begin(), types.end());
  return r;
}

void addLegacy(Unit &u, const Tokens &tokens, std::uint32_t texCoords) {
  const bool ftransform = u.words.contains("ftransform");
  for (const Legacy &l : kLegacy) {
    if (l.stage && *l.stage != u.stage) continue;
    const bool implied = ftransform && u.stage == Stage::Vertex &&
                         (l.name == "gl_Vertex" || l.name == "gl_ModelViewProjectionMatrix");
    if (!implied && !u.words.contains(std::string(l.name))) continue;
    Variable v;
    v.type = l.type;
    v.name = l.name;
    v.link = l.link.empty() ? l.name : l.link;
    if (l.array) v.count = l.name == "gl_TexCoord" ? texCoords : elementsUsed(tokens, l.name, 4);
    switch (l.role) {
      case Legacy::Role::Uniform: u.uniforms.push_back(std::move(v)); break;
      case Legacy::Role::Attribute:
      case Legacy::Role::Input: u.inputs.push_back(std::move(v)); break;
      case Legacy::Role::Output: u.outputs.push_back(std::move(v)); break;
      case Legacy::Role::Private: u.items.push_back({std::nullopt, std::move(v), false}); break;
    }
  }
}

// ---- function bodies ----

class Rewriter {
public:
  explicit Rewriter(const Unit &unit) : u_(unit) {
    for (const Variable &s : u_.samplers) samplers_.emplace(s.name, &s);
  }

  std::set<std::string_view> helpers;           // used names of kHelpers
  std::set<std::pair<std::string, std::string>> picks; // (sampler array, lookup function)

  /// `in` with every reference in the form of the output text.
  Tokens rewrite(Range in, const Function *function = nullptr) {
    scopes_.assign(1, {});
    parameters_.clear();
    if (function)
      for (const Variable &p : function->parameters) {
        if (samplerType(p.type)) parameters_.insert(p.name);
        scopes_.back().insert(p.name);
      }
    constants_ = u_.constants;
    Tokens out;
    body(in, out, 0);
    return function ? switches(out, 0) : out;
  }

private:
  enum class Call : std::uint8_t { Other, Texture, User };
  struct Frame {
    Call call = Call::Other;
    int commas = 0;
    bool lod = false; // a lookup without derivatives: add the level
  };

  void put(Tokens &out, TokenKind kind, std::string text) {
    if (out.size() >= glsl::kMaxTokens) fail("the shader is too long");
    out.push_back({kind, std::move(text)});
  }
  void put(Tokens &out, std::string_view text) {
    for (Token &t : glsl::tokenize(text)) put(out, t.kind, std::move(t.text));
  }

  bool shadowed(const std::string &name) const {
    for (const auto &scope : scopes_)
      if (scope.contains(name)) return true;
    return false;
  }

  static std::size_t closing(Range in, std::size_t open) {
    int depth = 0;
    for (std::size_t i = open; i < in.size(); ++i) {
      if (in[i].is("(") || in[i].is("[") || in[i].is("{")) ++depth;
      else if ((in[i].is(")") || in[i].is("]") || in[i].is("}")) && --depth == 0) return i;
    }
    fail("unbalanced brackets");
  }

  std::optional<std::int64_t> constant(Range tokens) const {
    return evaluateInteger(tokens, [&](const std::string &name) -> std::optional<std::int64_t> {
      const auto it = constants_.find(name);
      return it == constants_.end() ? std::nullopt : std::optional(it->second);
    });
  }

  void sampler(Tokens &out, const std::string &type, const std::string &name, Call call) {
    if (call == Call::Texture) put(out, type + "(" + name + "_t, " + name + "_s)");
    else if (call == Call::User) put(out, name + "_t, " + name + "_s");
    else fail("sampler " + name + " is used outside a texture lookup");
  }

  void body(Range in, Tokens &out, int depth) {
    if (depth > kMaxDepth) fail("the shader nests too deeply");
    std::vector<Frame> frames;
    bool declaring = false;
    std::size_t declaringAt = 0;
    for (std::size_t i = 0; i < in.size(); ++i) {
      const Token &t = in[i];
      const auto next = [&](std::string_view s, std::size_t ahead = 1) {
        return i + ahead < in.size() && in[i + ahead].is(s);
      };
      if (t.kind == TokenKind::Number) {
        put(out, t.kind, t.text);
        continue;
      }
      if (t.kind == TokenKind::Punctuator) {
        if (t.is("{")) scopes_.emplace_back();
        else if (t.is("}") && scopes_.size() > 1) scopes_.pop_back();
        else if (t.is(";")) declaring = false;
        else if (t.is("(") || t.is("[")) frames.emplace_back();
        else if (t.is("]") && !frames.empty()) frames.pop_back();
        else if (t.is(")") && !frames.empty()) {
          if (frames.back().lod && frames.back().commas == 1) put(out, ", 0.0");
          frames.pop_back();
        } else if (t.is(",")) {
          if (!frames.empty()) ++frames.back().commas;
          if (declaring && frames.size() == declaringAt && i + 1 < in.size() &&
              in[i + 1].identifier())
            scopes_.back().insert(in[i + 1].text);
          // A bias has no meaning without derivatives.
          if (!frames.empty() && frames.back().lod && frames.back().commas == 2) {
            const auto end = argumentEnd(in, i);
            put(out, ", 0.0");
            i = end - 1;
            continue;
          }
        }
        put(out, t.kind, t.text);
        continue;
      }
      if (i > 0 && in[i - 1].is(".")) { // a member or swizzle
        put(out, t.kind, t.is("length") ? t.text : emitted(t.text));
        continue;
      }
      if (t.is("highp") || t.is("mediump") || t.is("lowp") || t.is("precise")) continue;
      if (t.is("const")) {
        localConstant(in, i, out);
        continue;
      }
      if (u_.isType(t.text)) {
        put(out, t.kind, emittedType(t.text));
        // `float[3] a`, `float[](...)`, `float a[] = ...`
        std::size_t name = i + 1;
        if (next("[")) {
          const auto close = closing(in, i + 1);
          name = close + 1;
          if (close == i + 2) {
            unsizedArray(in, close + 1, out);
            i = close;
          }
        }
        if (name < in.size() && in[name].identifier()) {
          declaring = true;
          declaringAt = frames.size();
          scopes_.back().insert(in[name].text);
          if (name + 2 < in.size() && in[name + 1].is("[") && in[name + 2].is("]")) {
            for (std::size_t k = i + 1; k < name; ++k) put(out, in[k].kind, in[k].text);
            put(out, TokenKind::Identifier, emitted(in[name].text));
            unsizedArray(in, name + 3, out);
            i = name + 2;
          }
        }
        continue;
      }
      if (reference(in, i, out, frames, depth)) continue;
      put(out, t.kind, emitted(t.text));
    }
  }

  // The end of the argument after the comma at `comma`.
  static std::size_t argumentEnd(Range in, std::size_t comma) {
    int depth = 0;
    std::size_t i = comma + 1;
    for (; i < in.size(); ++i) {
      if (in[i].is("(") || in[i].is("[")) ++depth;
      else if (in[i].is(")") || in[i].is("]")) {
        if (depth-- == 0) break;
      } else if (in[i].is(",") && depth == 0) break;
    }
    return i;
  }

  // `[n]` for an array sized by the constructor after `from`.
  void unsizedArray(Range in, std::size_t from, Tokens &out) {
    std::size_t open = from;
    while (open < in.size() && !in[open].is("(") && !in[open].is(";")) ++open;
    if (open >= in.size() || !in[open].is("(")) fail("an array has no size");
    int count = 1;
    for (std::size_t at = open;; ++count) {
      at = argumentEnd(in, at);
      if (at >= in.size() || !in[at].is(",")) break;
    }
    put(out, "[" + std::to_string(count) + "]");
  }

  // A constant whose value GLSL 4.50 may not take as one becomes a variable.
  // An integer stays constant: array sizes and case labels use it.
  void localConstant(Range in, std::size_t i, Tokens &out) {
    if (i + 3 >= in.size() || (!in[i + 1].is("int") && !in[i + 1].is("uint")) || !in[i + 3].is("="))
      return;
    std::size_t end = i + 4;
    while (end < in.size() && !in[end].is(";") && !in[end].is(",")) ++end;
    if (end >= in.size() || !in[end].is(";")) return;
    const auto value = constant(in.subspan(i + 4, end - i - 4));
    if (!value) return;
    constants_[in[i + 2].text] = *value;
    put(out, "const");
  }

  std::string emittedType(const std::string &name) const {
    return builtinType(name) ? name : emitted(name);
  }

  // Samplers, built-in variables and functions. False for any other name.
  bool reference(Range in, std::size_t &i, Tokens &out, std::vector<Frame> &frames, int depth) {
    const std::string &name = in[i].text;
    const bool called = i + 1 < in.size() && in[i + 1].is("(");
    const Call call = frames.empty() ? Call::Other : frames.back().call;
    if (parameters_.contains(name) && !called) {
      const auto &p = *std::ranges::find(current_->parameters, name, &Variable::name);
      sampler(out, p.type, name, call);
      return true;
    }
    if (const auto s = samplers_.find(name); s != samplers_.end() && !called && !shadowed(name)) {
      if (!s->second->count) {
        sampler(out, s->second->type, name, call);
        return true;
      }
      if (i + 1 >= in.size() || !in[i + 1].is("[")) fail("sampler array " + name + " needs an index");
      const auto close = closing(in, i + 1);
      const auto element = constant(in.subspan(i + 2, close - i - 2));
      if (!element || *element < 0 || *element >= s->second->count)
        fail("sampler array " + name + " is indexed outside a texture lookup or its bounds");
      sampler(out, s->second->type, name + "_" + std::to_string(*element), call);
      i = close;
      return true;
    }
    if (called) {
      if (u_.functions.contains(name)) {
        put(out, TokenKind::Identifier, functionName(name));
        put(out, "(");
        frames.push_back({Call::User});
        ++i;
        return true;
      }
      if (name == "ftransform" && i + 2 < in.size() && in[i + 2].is(")")) {
        put(out, "(x3dl_ModelViewProjectionMatrix * x3dl_Vertex)");
        i += 2;
        return true;
      }
      if (const auto lookup = textureFunction(name); !lookup.empty()) {
        textureLookup(in, i, out, frames, depth, lookup);
        return true;
      }
      for (const Helper &h : kHelpers)
        if (h.name == name) {
          helpers.insert(h.name);
          put(out, TokenKind::Identifier, "x3dh_" + name);
          return true;
        }
      return false;
    }
    if (name == "gl_FragColor" || name == "gl_FragData") {
      put(out, name == "gl_FragColor" ? "x3dv_fragData[0]" : "x3dv_fragData");
      return true;
    }
    static constexpr std::pair<std::string_view, std::string_view> kVariables[] = {
        {"gl_FragCoord", "x3dv_fragCoord"},   {"gl_FragDepth", "x3dv_fragDepth"},
        {"gl_FragDepthEXT", "x3dv_fragDepth"}, {"gl_PointSize", "x3dv_pointSize"},
        {"gl_PointCoord", "x3dv_pointCoord"}, {"gl_VertexID", "x3dv_vertexID"},
        {"gl_InstanceID", "0"},               {"gl_ClipDistance", "x3dv_clipDistance"},
        {"gl_MaxDrawBuffers", "1"},           {"gl_MaxTextureImageUnits", "16"}};
    for (const auto &[from, to] : kVariables)
      if (from == name) {
        put(out, to);
        return true;
      }
    if (name.starts_with("gl_") && !legacyName(name) && name != "gl_Position" &&
        name != "gl_FrontFacing")
      fail(name + " is not supported");
    return false;
  }

  void textureLookup(Range in, std::size_t &i, Tokens &out, std::vector<Frame> &frames, int depth,
                     std::string_view lookup) {
    // The vertex stage has no derivatives: OpenGL reads the base level there.
    std::string function(lookup);
    const bool lod = u_.stage == Stage::Vertex && (lookup == "texture" || lookup == "textureProj");
    if (lod) function += "Lod";
    // An array element chosen at run time: call a function that branches.
    if (i + 3 < in.size() && in[i + 3].is("[")) {
      const auto s = samplers_.find(in[i + 2].text);
      if (s != samplers_.end() && s->second->count && !shadowed(s->first)) {
        const auto close = closing(in, i + 3);
        const Range index = in.subspan(i + 4, close - i - 4);
        if (!constant(index)) {
          if (function != "texture" && function != "textureLod")
            fail("sampler array " + s->first + " needs a constant index in " + function);
          picks.emplace(s->first, function);
          put(out, "x3dh_" + function + "_" + s->first + "(int(");
          body(index, out, depth + 1);
          put(out, ")");
          frames.push_back({Call::Texture, 0, lod});
          i = close;
          return;
        }
      }
    }
    put(out, function + "(");
    frames.push_back({Call::Texture, 0, lod});
    ++i;
  }

  // WGSL and naga have no fall through: give a section that runs into the
  // next one a copy of what follows.
  Tokens switches(Range in, int depth) {
    if (depth > kMaxDepth) fail("the shader nests too deeply");
    Tokens out;
    for (std::size_t i = 0; i < in.size(); ++i) {
      if (!in[i].is("switch") || i + 1 >= in.size() || !in[i + 1].is("(")) {
        put(out, in[i].kind, in[i].text);
        continue;
      }
      const auto open = closing(in, i + 1) + 1;
      if (open >= in.size() || !in[open].is("{")) fail("malformed switch");
      const auto close = closing(in, open);
      for (; i <= open; ++i) put(out, in[i].kind, in[i].text);
      struct Section {
        Tokens labels, statements;
        bool ends = false;
      };
      std::vector<Section> sections;
      for (std::size_t k = open + 1; k < close;) {
        if (in[k].is("case") || in[k].is("default")) {
          if (sections.empty() || !sections.back().statements.empty()) sections.emplace_back();
          for (; k < close && !in[k].is(":"); ++k) sections.back().labels.push_back(in[k]);
          sections.back().labels.push_back({TokenKind::Punctuator, ":"});
          ++k;
          continue;
        }
        if (sections.empty()) fail("malformed switch");
        // One statement at a time, so that only its own jumps count.
        const std::size_t from = k;
        int level = 0;
        for (; k < close; ++k) {
          if (in[k].is("(") || in[k].is("[") || in[k].is("{")) ++level;
          else if (in[k].is(")") || in[k].is("]") || in[k].is("}")) --level;
          if (level == 0 && (in[k].is(";") || in[k].is("}"))) break;
        }
        ++k;
        const Range statement = in.subspan(from, std::min(k, close) - from);
        Section &s = sections.back();
        if (s.ends) continue;
        s.ends = jumps(statement);
        // naga takes nothing but a plain break as the end of a section.
        if (s.ends && !statement.front().is("break"))
          for (Token &t : glsl::tokenize("if (true)")) s.statements.push_back(std::move(t));
        s.statements.insert(s.statements.end(), statement.begin(), statement.end());
      }
      for (std::size_t n = 0; n < sections.size(); ++n) {
        for (Token &t : sections[n].labels) put(out, t.kind, std::move(t.text));
        for (std::size_t k = n; k < sections.size(); ++k) {
          for (Token &t : switches(sections[k].statements, depth + 1)) put(out, t.kind, std::move(t.text));
          if (sections[k].ends) break;
        }
        if (out.size() < 2 || !out[out.size() - 2].is("break") || !out.back().is(";"))
          put(out, "break;");
      }
      put(out, "}");
      i = close;
    }
    return out;
  }

  // Whether a statement at the top of a section leaves it.
  static bool jumps(Range s) {
    while (s.size() > 2 && s.front().is("{") && s.back().is("}")) {
      // The last statement of the block decides.
      s = s.subspan(1, s.size() - 2);
      std::size_t last = 0;
      int level = 0;
      for (std::size_t i = 0; i + 1 < s.size(); ++i) {
        if (s[i].is("(") || s[i].is("[") || s[i].is("{")) ++level;
        else if (s[i].is(")") || s[i].is("]") || s[i].is("}")) --level;
        if (level == 0 && (s[i].is(";") || s[i].is("}"))) last = i + 1;
      }
      s = s.subspan(last);
    }
    return !s.empty() && (s.front().is("break") || s.front().is("return") ||
                          s.front().is("discard") || s.front().is("continue"));
  }

public:
  static std::string functionName(const std::string &name) {
    return name == "main" ? "x3du_main" : "x3du_" + name;
  }
  void enter(const Function *f) { current_ = f; }

private:
  const Unit &u_;
  const Function *current_ = nullptr;
  std::unordered_map<std::string, const Variable *> samplers_;
  std::unordered_set<std::string> parameters_; // of sampler type
  std::vector<std::unordered_set<std::string>> scopes_;
  std::unordered_map<std::string, std::int64_t> constants_;
};

// ---- layout ----

struct Layout {
  std::uint64_t align = 0, size = 0;
};

std::uint64_t roundUp(std::uint64_t value, std::uint64_t align) {
  return (value + align - 1) / align * align;
}
std::uint32_t vectorAlign(std::uint32_t rows) { return rows == 1 ? 4 : rows == 2 ? 8 : 16; }

// std430 of one value, without its array size.
Layout layoutOf(const Unit &u, const std::string &type) {
  if (const auto t = builtinType(type)) {
    const std::uint32_t align = vectorAlign(t->rows);
    return {align, t->columns > 1 ? t->columns * std::uint64_t{align} : t->rows * std::uint64_t{4}};
  }
  Layout out{4, 0};
  for (const Variable &m : u.findStruct(type)->members) {
    const Layout l = layoutOf(u, m.type);
    out.align = std::max(out.align, l.align);
    out.size = roundUp(out.size, l.align) +
               (m.count ? m.count * roundUp(l.size, l.align) : l.size);
    if (out.size > kMaxShaderUniformBytes) fail("the shader's uniforms are too large");
  }
  out.size = roundUp(out.size, out.align);
  return out;
}

// The scalars, vectors and matrices in a variable, with the GLSL expression
// that names each one after the variable.
struct Leaf {
  std::string path; // the source's names
  std::string expression;
  Type type;
  std::uint32_t count = 0; // elements of a leaf array
  std::uint64_t offset = 0;
  std::string interpolation; // of the block member it is in
};

void leaves(const Unit &u, const std::string &type, std::uint32_t count, const Leaf &at,
            std::vector<Leaf> &out) {
  if (out.size() >= kMaxUniforms) fail("the shader declares too much");
  if (const auto t = builtinType(type)) {
    out.push_back({at.path, at.expression, *t, count, at.offset, at.interpolation});
    return;
  }
  const Struct &s = *u.findStruct(type);
  const Layout whole = layoutOf(u, type);
  for (std::uint32_t i = 0; i < std::max(count, 1u); ++i) {
    const std::string element = count ? "[" + std::to_string(i) + "]" : "";
    std::uint64_t offset = at.offset + i * whole.size;
    for (const Variable &m : s.members) {
      const Layout l = layoutOf(u, m.type);
      offset = roundUp(offset, l.align);
      leaves(u, m.type, m.count,
             {at.path + element + "." + m.name, at.expression + element + "." + emitted(m.name), Type{}, 0,
              offset, at.interpolation + m.interpolation},
             out);
      offset += m.count ? m.count * roundUp(l.size, l.align) : l.size;
    }
  }
}

std::vector<Leaf> leavesOf(const Unit &u, const Variable &v) {
  std::vector<Leaf> out;
  Leaf at;
  at.interpolation = v.interpolation;
  leaves(u, v.type, v.count, at, out);
  return out;
}

// naga takes no matrix of two rows in a struct or a buffer.
bool twoRows(const Type &t) { return t.columns > 1 && t.rows == 2; }

// Whether the buffer holds a type in another form: bool as uint, a matrix of
// two rows as its columns.
bool converted(const Unit &u, const std::string &type) {
  if (const auto t = builtinType(type)) return t->scalar == ShaderScalar::Bool || twoRows(*t);
  const auto &members = u.findStruct(type)->members;
  return std::ranges::any_of(members, [&](const Variable &m) { return converted(u, m.type); });
}

// ---- output ----

std::string arraySuffix(std::uint32_t count) {
  return count ? "[" + std::to_string(count) + "]" : "";
}

// A member of the buffer.
std::string storedMember(const std::string &type, std::string_view prefix, const std::string &name,
                         std::uint32_t count) {
  std::string stored = std::string(prefix) + type;
  if (auto t = builtinType(type)) {
    if (t->scalar == ShaderScalar::Bool) t->scalar = ShaderScalar::Uint;
    if (twoRows(*t)) {
      count = std::max(count, 1u) * t->columns;
      t->columns = 1;
    }
    stored = typeName(*t);
  }
  return "  " + stored + " " + name + arraySuffix(count) + ";\n";
}

// The structs `type` needs, in declaration order, as the buffer holds them.
void storedStructs(const Unit &u, const std::string &type, std::string_view prefix,
                   std::set<std::string> &done, std::string &out) {
  if (builtinType(type) || !done.insert(std::string(prefix) + type).second) return;
  const Struct &s = *u.findStruct(type);
  for (const Variable &m : s.members) storedStructs(u, m.type, prefix, done, out);
  out += "struct " + std::string(prefix) + type + " {\n";
  for (const Variable &m : s.members)
    out += storedMember(m.type, prefix, emitted(m.name), m.count);
  out += "};\n";
}

struct Block { // the uniforms of both stages
  struct Entry {
    const Unit *unit;
    const Variable *variable;
    std::vector<Leaf> leaves;
  };
  std::vector<Entry> entries;
  std::uint64_t size = 32; // vec4 x3dv_host[2]
};

// Components of `1.0`, `-2`, `true`, `vec3(1, 0.5, 2)`; nothing for others.
std::vector<float> literalComponents(Range tokens, const Type &type) {
  std::vector<float> out;
  if (tokens.size() > 3 && tokens[0].identifier() && tokens[1].is("(") && tokens.back().is(")"))
    tokens = tokens.subspan(2, tokens.size() - 3);
  float sign = 1;
  for (const Token &t : tokens) {
    if (t.is(",")) continue;
    if (t.is("-")) {
      sign = -sign;
      continue;
    }
    if (t.is("+")) continue;
    float value = 0;
    if (t.is("true") || t.is("false")) {
      value = t.is("true") ? 1.0f : 0.0f;
    } else if (t.kind == TokenKind::Number) {
      const auto [end, error] = codec::fromChars(t.text.data(), t.text.data() + t.text.size(), value);
      if (error != std::errc{}) return {};
    } else {
      return {};
    }
    out.push_back(sign * value);
    sign = 1;
  }
  const std::size_t size = std::size_t{type.columns} * type.rows;
  if (out.size() == 1 && type.columns > 1) { // mat4(1.0) is a diagonal
    std::vector<float> m(size, 0.0f);
    for (std::uint32_t c = 0; c < type.columns && c < type.rows; ++c) m[c * type.rows + c] = out[0];
    return m;
  }
  if (out.size() == 1) out.resize(size, out[0]);
  return out.size() == size ? out : std::vector<float>{};
}

Block buildBlock(const Unit *vertex, const Unit *fragment, const ShaderProgramDesc &program,
                 ShaderTranslation &result) {
  Block block;
  for (const Unit *u : {vertex, fragment}) {
    if (!u) continue;
    for (const Variable &v : u->uniforms) {
      std::vector<Leaf> list = leavesOf(*u, v);
      const auto same = std::ranges::find_if(
          block.entries, [&](const Block::Entry &e) { return e.variable->name == v.name; });
      if (same != block.entries.end()) {
        const bool equal = same->variable->count == v.count &&
                           std::ranges::equal(same->leaves, list, [](const Leaf &a, const Leaf &b) {
                             return a.path == b.path && a.type == b.type && a.count == b.count;
                           });
        if (!equal) fail("uniform " + v.name + " is declared differently by the two stages");
        continue;
      }
      block.entries.push_back({u, &v, std::move(list)});
      if (block.entries.size() > kMaxUniforms) fail("the shader declares too much");
    }
  }
  for (Block::Entry &e : block.entries) {
    const Variable &v = *e.variable;
    const Layout l = layoutOf(*e.unit, v.type);
    const std::uint64_t start = roundUp(block.size, l.align);
    block.size = start + (v.count ? v.count * roundUp(l.size, l.align) : l.size);
    if (block.size > kMaxShaderUniformBytes) fail("the shader's uniforms are too large");
    for (const Leaf &leaf : e.leaves) {
      if (result.uniforms.size() >= kMaxUniforms) fail("the shader declares too much");
      TranslatedUniform out;
      out.name = v.name + leaf.path;
      out.scalar = leaf.type.scalar;
      out.columns = leaf.type.columns;
      out.rows = leaf.type.rows;
      out.count = leaf.count;
      out.offset = static_cast<std::uint32_t>(start + leaf.offset);
      out.columnStride = vectorAlign(out.rows);
      const auto size = out.columns > 1 ? out.columns * out.columnStride : out.rows * 4;
      out.arrayStride = static_cast<std::uint32_t>(roundUp(size, vectorAlign(out.rows)));
      if (std::ranges::any_of(program.fields, [&](const auto &f) { return f.name == out.name; }))
        out.field = out.name;
      const vocab::NamedUniform named = vocab::findUniform(out.name);
      out.source = named.source;
      out.index = named.index;
      if (!v.initializer.empty() && leaf.path.empty())
        out.initial = literalComponents(v.initializer, leaf.type);
      result.uniforms.push_back(std::move(out));
    }
  }
  block.size = roundUp(block.size, 16);
  result.uniformBytes = static_cast<std::uint32_t>(block.size);
  return block;
}

void addTextures(const Unit &u, const ShaderProgramDesc &program, ShaderTranslation &result) {
  for (const Variable &s : u.samplers) {
    const auto dimension = *samplerType(s.type);
    for (std::uint32_t i = 0; i < std::max(s.count, 1u); ++i) {
      const std::string name = s.name + (s.count ? "[" + std::to_string(i) + "]" : "");
      const auto same = std::ranges::find(result.textures, name, &TranslatedTexture::name);
      if (same != result.textures.end()) {
        if (same->dimension != dimension)
          fail("sampler " + s.name + " is declared differently by the two stages");
        continue;
      }
      if (result.textures.size() >= kMaxShaderTextures) fail("the shader uses too many textures");
      TranslatedTexture t;
      t.name = name;
      t.dimension = dimension;
      t.element = i;
      if (std::ranges::any_of(program.fields, [&](const auto &f) { return f.name == s.name; }))
        t.field = s.name;
      t.source = vocab::findUniform(name).source;
      result.textures.push_back(std::move(t));
    }
  }
}

struct Varying {
  const Variable *output, *input;
  std::vector<Leaf> out, in;
};

// The varyings both stages declare. One that the vertex stage does not write
// reads zero.
std::vector<Varying> matchVaryings(const Unit &vertex, const Unit &fragment) {
  std::vector<Varying> matched;
  for (const Variable &in : fragment.inputs) {
    const auto out = std::ranges::find(vertex.outputs, in.link, &Variable::link);
    if (out == vertex.outputs.end()) continue;
    Varying v{&*out, &in, leavesOf(vertex, *out), leavesOf(fragment, in)};
    const bool equal = out->count == in.count &&
                       std::ranges::equal(v.out, v.in, [](const Leaf &a, const Leaf &b) {
                         return a.path == b.path && a.type == b.type && a.count == b.count;
                       });
    if (!equal) fail("varying " + in.link + " is declared differently by the two stages");
    matched.push_back(std::move(v));
  }
  return matched;
}

class StageWriter {
public:
  StageWriter(const Unit &unit, const Block &block, ShaderTranslation &result)
      : u_(unit), block_(block), r_(result), rewriter_(unit) {}

  void interface(const std::vector<Varying> &varyings) {
    std::uint32_t location = 0;
    const bool out = u_.stage == Stage::Vertex;
    for (const Varying &v : varyings) {
      const Variable &variable = out ? *v.output : *v.input;
      for (std::size_t i = 0; i < v.out.size(); ++i) {
        const Leaf &leaf = out ? v.out[i] : v.in[i];
        const std::string &in = v.in[i].interpolation;
        if (leaf.type.scalar == ShaderScalar::Bool) fail("varying " + variable.name + " is a bool");
        const bool flat = leaf.type.scalar != ShaderScalar::Float ||
                          in.find("flat") != std::string::npos ||
                          v.out[i].interpolation.find("flat") != std::string::npos;
        const std::string qualifier =
            flat ? "flat " : in.find("noperspective") != std::string::npos ? "noperspective " : "";
        columns(leaf, emitted(variable.name), [&](const std::string &type, const std::string &value) {
          io(qualifier + (out ? "out " : "in "), type, value, location++, out);
        });
      }
    }
    if (location > kMaxShaderVaryings) fail("the shader has too many varyings");
    varyings_ = location;
  }

  /// What a stage draws: a mesh, point squares, or glyph quads.
  enum class Form { Mesh, Points, Glyphs };

  std::string text(Form form = Form::Mesh) {
    points_ = form == Form::Points;
    glyphs_ = form == Form::Glyphs;
    std::string functions = items();
    std::string head = "#version 450\n";
    for (const Struct &s : u_.structs) {
      head += "struct " + emitted(s.name) + " {\n";
      for (const Variable &m : s.members)
        head += "  " + typeText(m.type) + " " + emitted(m.name) + arraySuffix(m.count) + ";\n";
      head += "};\n";
    }
    head += uniforms();
    head += textures();
    head += builtins();
    for (const auto *list : {&u_.inputs, &u_.outputs})
      for (const Variable &v : *list)
        head += typeText(v.type) + " " + emitted(v.name) + arraySuffix(v.count) + ";\n";
    head += declarations_;
    for (const Helper &h : kHelpers)
      if (rewriter_.helpers.contains(h.name)) head += h.text;
    for (const auto &[name, function] : rewriter_.picks) head += pick(name, function);
    return head + functions + "void main() {\n" + uniformCopies_ + builtinPrologue_ + prologue_ +
           initializers_ + "x3du_main();\n" + epilogue_ + builtinEpilogue_ + "}\n";
  }

  /// The location of the varying that carries a glyph quad's atlas coordinates.
  std::uint32_t glyphVarying() const { return varyings_ + (pointCoord ? 1 : 0); }

  void attributes() {
    std::uint32_t location = 0;
    for (const Variable &v : u_.inputs) {
      const auto type = builtinType(v.type);
      if (!type || v.count || type->scalar == ShaderScalar::Bool)
        fail("attribute " + v.name + " has an unsupported type");
      // One placement is drawn at a time, from expanded particle geometry.
      if (v.name == "x3d_InstanceMatrix" || v.name == "x3d_ParticleMatrix" ||
          v.name == "x3d_InstanceNormalMatrix" || v.name == "x3d_ParticleNormalMatrix") {
        prologue_ += v.name + " = " + v.type + "(1.0);\n";
        continue;
      }
      TranslatedAttribute a;
      a.name = v.name;
      a.scalar = type->scalar;
      a.columns = type->columns;
      a.rows = type->rows;
      a.location = location;
      const auto named = std::ranges::find(kStreamNames, std::string_view(v.name), &StreamName::name);
      if (named != std::end(kStreamNames)) {
        a.stream = named->stream;
        a.set = named->set;
      } else if (v.location >= 0 && static_cast<std::size_t>(v.location) < kStreamLocations.size()) {
        a.stream = kStreamLocations[static_cast<std::size_t>(v.location)].stream;
        a.set = kStreamLocations[static_cast<std::size_t>(v.location)].set;
      } else if (v.location == kFogDepthLocation) {
        a.stream = Stream::FogDepth;
      }
      if (a.scalar != ShaderScalar::Float || a.columns > 1) a.stream = Stream::None;
      r_.attributes.push_back(a);
      columns({{}, {}, *type, 0, 0, {}}, emitted(v.name),
              [&](const std::string &t, const std::string &value) { io("in ", t, value, location++, false); });
      if (location > kMaxShaderAttributes) fail("the shader has too many vertex attributes");
    }
    r_.glyphLocation = location;
  }

private:
  std::string typeText(const std::string &type) const {
    return builtinType(type) ? type : emitted(type);
  }

  // Each vector of a leaf: its type and the expression that names it.
  template <class F> void columns(const Leaf &leaf, const std::string &variable, F &&visit) {
    for (std::uint32_t e = 0; e < std::max(leaf.count, 1u); ++e) {
      const std::string element =
          variable + leaf.expression + (leaf.count ? "[" + std::to_string(e) + "]" : "");
      if (leaf.type.columns == 1) {
        visit(typeName(leaf.type), element);
        continue;
      }
      for (std::uint32_t c = 0; c < leaf.type.columns; ++c)
        visit(typeName({leaf.type.scalar, 1, leaf.type.rows}), element + "[" + std::to_string(c) + "]");
      if (leaf.count > kMaxShaderVaryings) fail("the shader has too many varyings");
    }
  }

  void io(const std::string &qualifier, const std::string &type, const std::string &value,
          std::uint32_t location, bool out) {
    if (location >= 4 * kMaxShaderVaryings) fail("the shader's interface is too large");
    const std::string name = (out ? "x3di_out" : "x3di_in") + std::to_string(location);
    declarations_ += "layout(location = " + std::to_string(location) + ") " + qualifier + type + " " +
                     name + ";\n";
    if (out) epilogue_ += name + " = " + value + ";\n";
    else prologue_ += value + " = " + name + ";\n";
  }

  std::string uniforms() {
    std::set<std::string> done;
    std::string structs, members;
    uniformCopies_.clear();
    std::string copies;
    for (std::size_t i = 0; i < block_.entries.size(); ++i) {
      const Block::Entry &e = block_.entries[i];
      const Variable &v = *e.variable;
      const bool own = std::ranges::any_of(
          u_.uniforms, [&](const Variable &mine) { return mine.name == v.name; });
      // A stage reads a uniform by its name. One the stage does not declare,
      // and one held in another form, sits in the buffer under another name.
      const bool direct = own && !converted(*e.unit, v.type);
      const std::string name = direct ? emitted(v.name) : "x3dv_uniform" + std::to_string(i);
      if (!direct) storedStructs(*e.unit, v.type, "x3dq_", done, structs);
      members += direct ? "  " + typeText(v.type) + " " + name + arraySuffix(v.count) + ";\n"
                        : storedMember(v.type, "x3dq_", name, v.count);
      if (!own || direct) continue;
      copies += typeText(v.type) + " " + emitted(v.name) + arraySuffix(v.count) + ";\n";
      for (const Leaf &leaf : e.leaves)
        for (std::uint32_t k = 0; k < std::max(leaf.count, 1u); ++k) {
          const std::string at = leaf.expression + (leaf.count ? "[" + std::to_string(k) + "]" : "");
          const std::string from = name + at;
          if (twoRows(leaf.type)) {
            for (std::uint32_t c = 0; c < leaf.type.columns; ++c)
              uniformCopies_ += emitted(v.name) + at + "[" + std::to_string(c) + "] = " + name +
                                leaf.expression + "[" + std::to_string(k * leaf.type.columns + c) +
                                "];\n";
            continue;
          }
          const std::string value =
              leaf.type.scalar != ShaderScalar::Bool ? from
              : leaf.type.rows == 1 ? from + " != 0u"
                                    : "notEqual(" + from + ", " +
                                          typeName({ShaderScalar::Uint, 1, leaf.type.rows}) + "(0u))";
          uniformCopies_ += emitted(v.name) + at + " = " + value + ";\n";
          if (uniformCopies_.size() > glsl::kMaxSourceBytes) fail("the shader's uniforms are too large");
        }
    }
    return structs + "layout(std430, set = 0, binding = 0) readonly buffer x3dv_Uniforms {\n" +
           "  vec4 x3dv_host[2];\n" + members + "};\n" + copies;
  }

  std::string textures() {
    std::string out;
    for (const Variable &s : u_.samplers)
      for (std::uint32_t i = 0; i < std::max(s.count, 1u); ++i) {
        const std::string label = s.name + (s.count ? "[" + std::to_string(i) + "]" : "");
        const std::string name = s.name + (s.count ? "_" + std::to_string(i) : "");
        const auto k = std::ranges::find(r_.textures, label, &TranslatedTexture::name) - r_.textures.begin();
        out += "layout(set = 1, binding = " + std::to_string(2 * k) + ") uniform texture" +
               s.type.substr(7) + " " + name + "_t;\n";
        out += "layout(set = 1, binding = " + std::to_string(2 * k + 1) + ") uniform sampler " + name +
               "_s;\n";
      }
    return out;
  }

  // A texture of an array chosen by a value.
  std::string pick(const std::string &name, const std::string &function) const {
    const Variable &s = *std::ranges::find(u_.samplers, name, &Variable::name);
    const std::string point = s.type == "sampler2D" ? "vec2" : "vec3";
    std::string out;
    for (const bool level : {false, true}) {
      if (function == "textureLod" && !level) continue;
      if (u_.stage == Stage::Vertex && function == "texture") continue;
      out += "vec4 x3dh_" + function + "_" + name + "(int i, " + point + " p" +
             (level ? ", float l" : "") + ") {\n";
      for (std::uint32_t i = 0; i < s.count; ++i) {
        const std::string element = name + "_" + std::to_string(i);
        out += (i + 1 < s.count ? "if (i == " + std::to_string(i) + ") " : std::string{}) + "return " +
               function + "(" + s.type + "(" + element + "_t, " + element + "_s), p" +
               (level ? ", l" : "") + ");\n";
      }
      out += "}\n";
    }
    return out;
  }

  std::string builtins() {
    std::string out;
    builtinPrologue_.clear();
    builtinEpilogue_.clear();
    const auto used = [&](const char *name) { return u_.words.contains(name); };
    if (u_.stage == Stage::Vertex) {
      if (used("gl_VertexID")) {
        out += "int x3dv_vertexID;\n";
        builtinPrologue_ += std::string("x3dv_vertexID = int(") +
                            (points_ ? "gl_InstanceIndex" : "gl_VertexIndex") + ");\n";
      }
      if (used("gl_ClipDistance")) out += "float x3dv_clipDistance[8];\n";
      if (used("gl_PointSize") || points_) {
        out += "float x3dv_pointSize;\n";
        builtinPrologue_ += "x3dv_pointSize = 1.0;\n";
      }
      builtinEpilogue_ += "gl_Position.z = x3dv_host[0].x * gl_Position.z + x3dv_host[0].y * gl_Position.w;\n";
      if (points_)
        builtinEpilogue_ +=
            "vec2 x3dv_corner = vec2(float(int(gl_VertexIndex) & 1), float(int(gl_VertexIndex) / 2));\n"
            "gl_Position.xy += (2.0 * x3dv_corner - 1.0) * clamp(x3dv_pointSize, 1.0, 1024.0) / "
            "x3dv_host[1].xy * gl_Position.w;\n";
      if (pointCoord) {
        out += "layout(location = " + std::to_string(varyings_) + ") out vec2 x3di_pointCoord;\n";
        builtinEpilogue_ += points_ ? "x3di_pointCoord = vec2(x3dv_corner.x, 1.0 - x3dv_corner.y);\n"
                                    : "x3di_pointCoord = vec2(0.5);\n";
      }
      if (glyphs_) {
        out += "layout(location = " + std::to_string(r_.glyphLocation) + ") in vec2 x3di_glyph;\n" +
               "layout(location = " + std::to_string(glyphVarying()) + ") out vec2 x3di_glyphUv;\n";
        builtinEpilogue_ += "x3di_glyphUv = x3di_glyph;\n";
      }
      return out;
    }
    const bool depth = used("gl_FragDepth") || used("gl_FragDepthEXT");
    if (used("gl_FragCoord") || depth) {
      out += "vec4 x3dv_fragCoord;\n";
      builtinPrologue_ +=
          "x3dv_fragCoord = vec4(gl_FragCoord.x, x3dv_host[0].z - gl_FragCoord.y, "
          "0.5 * (gl_FragCoord.z - x3dv_host[0].y) / x3dv_host[0].x + 0.5, gl_FragCoord.w);\n";
    }
    if (depth) {
      out += "float x3dv_fragDepth;\n";
      builtinPrologue_ += "x3dv_fragDepth = x3dv_fragCoord.z;\n";
      builtinEpilogue_ += "gl_FragDepth = clamp(x3dv_host[0].x * (2.0 * x3dv_fragDepth - 1.0) + "
                          "x3dv_host[0].y, 0.0, 1.0);\n";
    }
    if (pointCoord) {
      out += "layout(location = " + std::to_string(varyings_) + ") in vec2 x3di_pointCoord;\n"
             "vec2 x3dv_pointCoord;\n";
      builtinPrologue_ += "x3dv_pointCoord = x3di_pointCoord;\n";
    }
    if (glyphs_) {
      out += "layout(set = 2, binding = 0) uniform texture2D x3dv_glyphs_t;\n"
             "layout(set = 2, binding = 1) uniform sampler x3dv_glyphs_s;\n"
             "layout(location = " + std::to_string(glyphVarying()) + ") in vec2 x3di_glyphUv;\n";
      builtinPrologue_ += "vec4 x3di_ink = textureLod(sampler2D(x3dv_glyphs_t, x3dv_glyphs_s), x3di_glyphUv, 0.0);\n"
                          "if (min(x3di_ink.r, x3di_ink.a) < 0.5) discard;\n";
    }
    out += "layout(location = 0) out vec4 x3di_color;\n";
    std::string color = "vec4(0.0)";
    if (used("gl_FragColor") || used("gl_FragData")) {
      out += "vec4 x3dv_fragData[8];\n";
      color = "x3dv_fragData[0]";
    } else if (!u_.outputs.empty()) {
      const auto zero = std::ranges::find(u_.outputs, 0, &Variable::location);
      const Variable &v = zero == u_.outputs.end() ? u_.outputs.front() : *zero;
      const auto type = builtinType(v.type);
      if (!type || type->columns > 1 || type->scalar != ShaderScalar::Float)
        fail("fragment output " + v.name + " has an unsupported type");
      static constexpr const char *kFill[] = {", 0.0, 0.0, 1.0)", ", 0.0, 1.0)", ", 1.0)", ")"};
      color = "vec4(" + emitted(v.name) + (v.count ? "[0]" : "") + kFill[type->rows - 1];
    }
    builtinEpilogue_ += "x3di_color = clamp(" + color + ", 0.0, 1.0);\n";
    return out;
  }

  std::string items() {
    std::string out;
    initializers_.clear();
    prototypes_.clear();
    std::unordered_set<std::string> variables; // constants that became variables
    for (const Item &item : u_.items) {
      if (item.function) {
        out += function(*item.function);
        continue;
      }
      const Variable &v = *item.global;
      const std::string declaration = typeText(v.type) + " " + emitted(v.name) + arraySuffix(v.count);
      if (v.initializer.empty()) {
        out += declaration + ";\n";
        continue;
      }
      const std::string value = glsl::spell(rewriter_.rewrite(v.initializer));
      // A value that calls a function, or reads one that does, is set when
      // the stage starts: not every compiler folds it.
      bool folds = item.constant;
      for (std::size_t i = 0; i < v.initializer.size() && folds; ++i) {
        const Token &t = v.initializer[i];
        if (!t.identifier()) continue;
        const bool called = i + 1 < v.initializer.size() && v.initializer[i + 1].is("(");
        folds = !variables.contains(t.text) && (!called || u_.isType(t.text));
      }
      if (folds) {
        out += "const " + declaration + " = " + value + ";\n";
      } else {
        variables.insert(v.name);
        out += declaration + ";\n";
        initializers_ += emitted(v.name) + " = " + value + ";\n";
      }
    }
    return out;
  }

  std::string function(const Function &f) {
    std::string out = typeText(f.signature[0].text) + " " + Rewriter::functionName(f.name) + "(";
    for (std::size_t i = 0; i < f.parameters.size(); ++i) {
      const Variable &p = f.parameters[i];
      const std::string name = p.name.empty() ? "x3dv_unused" + std::to_string(i) : p.name;
      if (i) out += ", ";
      if (samplerType(p.type))
        out += "texture" + p.type.substr(7) + " " + name + "_t, sampler " + name + "_s";
      else
        out += (p.interpolation == "in" ? "" : p.interpolation + " ") + typeText(p.type) + " " +
               emitted(name) + arraySuffix(p.count);
    }
    out += ")";
    // One declaration of each overload, and none after its definition.
    std::string overload = f.name;
    for (const Variable &p : f.parameters) overload += " " + p.type + arraySuffix(p.count);
    const bool first = prototypes_.insert(overload).second;
    if (f.body.empty()) return first ? out + ";\n" : std::string{};
    rewriter_.enter(&f);
    out += " " + glsl::spell(rewriter_.rewrite(f.body, &f));
    // Every path through a switch may return, which the rewritten text hides.
    if (f.signature[0].text != "void" && std::ranges::any_of(f.body, [](const Token &t) { return t.is("switch"); })) {
      out.resize(out.rfind('}'));
      const std::string type = typeText(f.signature[0].text);
      out += type + " x3dv_none;\nreturn x3dv_none;\n}\n";
    }
    rewriter_.enter(nullptr);
    if (out.size() > 4 * glsl::kMaxSourceBytes) fail("the shader is too long");
    return out;
  }

public:
  bool pointCoord = false;

private:
  const Unit &u_;
  const Block &block_;
  ShaderTranslation &r_;
  Rewriter rewriter_;
  bool points_ = false, glyphs_ = false;
  std::uint32_t varyings_ = 0;
  std::set<std::string> prototypes_;
  std::string declarations_, prologue_, epilogue_;
  std::string uniformCopies_, initializers_, builtinPrologue_, builtinEpilogue_;
};

void translate(const ShaderProgramDesc &program, ShaderTranslation &result) {
  std::optional<Read> vertex, fragment;
  for (const ShaderStageDesc &s : program.stages) {
    if (s.stage != Stage::Vertex && s.stage != Stage::Fragment)
      fail("only VERTEX and FRAGMENT parts are supported");
    auto &slot = s.stage == Stage::Vertex ? vertex : fragment;
    if (!slot) slot = readStage(program, s.stage);
  }
  if (!vertex && !fragment) fail("no VERTEX or FRAGMENT part");
  const std::uint32_t texCoords = std::max(vertex ? vertex->unit.texCoords : 0,
                                           fragment ? fragment->unit.texCoords : 0);
  for (auto *read : {&vertex, &fragment}) {
    if (!*read) continue;
    Unit &u = (*read)->unit;
    // One of several parts of its stage, compiled on its own, needs no main.
    if (!(vertex && fragment) && !u.words.contains("main")) {
      const Tokens empty = glsl::tokenize("void main() {}");
      (*read)->tokens.insert((*read)->tokens.end(), empty.begin(), empty.end());
    }
    addLegacy(u, (*read)->tokens, texCoords);
    Parser(u, (*read)->tokens).run();
    if (!u.functions.contains("main")) fail("a part has no main function");
    addTextures(u, program, result);
  }
  const Unit *v = vertex ? &vertex->unit : nullptr;
  const Unit *f = fragment ? &fragment->unit : nullptr;
  const Block block = buildBlock(v, f, program, result);
  const std::vector<Varying> varyings = v && f ? matchVaryings(*v, *f) : std::vector<Varying>{};
  const bool pointCoord = f && f->words.contains("gl_PointCoord");
  result.pointSprites = pointCoord || (v && v->words.contains("gl_PointSize"));
  bool glyphs = false;
  if (v) {
    StageWriter w(*v, block, result);
    w.pointCoord = pointCoord;
    w.interface(varyings);
    w.attributes();
    result.vertex = w.text();
    if (result.pointSprites) result.pointVertex = w.text(StageWriter::Form::Points);
    glyphs = f && result.glyphLocation < kMaxShaderAttributes && w.glyphVarying() < kMaxShaderVaryings &&
             result.textures.size() < kMaxShaderTextures;
    if (glyphs) result.glyphVertex = w.text(StageWriter::Form::Glyphs);
  }
  if (f) {
    StageWriter w(*f, block, result);
    w.pointCoord = pointCoord;
    w.interface(varyings);
    result.fragment = w.text();
    if (glyphs) result.glyphFragment = w.text(StageWriter::Form::Glyphs);
  }
}

} // namespace

ShaderTranslation translateShader(const ShaderProgramDesc &program) {
  ShaderTranslation result;
  try {
    translate(program, result);
  } catch (const GlslError &e) {
    result = {};
    result.error = e.what();
  }
  return result;
}

} // namespace x3d::runtime::extract
