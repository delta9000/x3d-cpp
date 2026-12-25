// The rewrite of author GLSL for hosts without OpenGL (ShaderTranslate.hpp).
#include "GlslPreprocessor.hpp"
#include "ShaderTranslate.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <chrono>
#include <string>

using namespace x3d::runtime::extract;
using Stage = ShaderStageDesc::Stage;
using Stream = TranslatedAttribute::Stream;

namespace {

const std::string kVertex =
    "attribute vec3 position; void main() { gl_Position = vec4(position, 1.0); }";
const std::string kFragment = "void main() { gl_FragColor = vec4(1.0); }";

ShaderTranslation translate(const std::string &vertex, const std::string &fragment,
                            const std::vector<std::string> &fields = {}) {
  ShaderProgramDesc program;
  program.stages = {{Stage::Vertex, vertex}, {Stage::Fragment, fragment}};
  for (const auto &name : fields) {
    ShaderFieldBinding field;
    field.name = name;
    program.fields.push_back(field);
  }
  return translateShader(program);
}
ShaderTranslation fragment(const std::string &source, const std::vector<std::string> &fields = {}) {
  return translate(kVertex, source, fields);
}

bool includesText(const std::string &text, const std::string &part) { return text.find(part) != std::string::npos; }

const TranslatedUniform &uniform(const ShaderTranslation &t, const std::string &name) {
  const auto it = std::ranges::find(t.uniforms, name, &TranslatedUniform::name);
  REQUIRE_MESSAGE(it != t.uniforms.end(), name);
  return *it;
}

} // namespace

TEST_CASE("shader translation: loose uniforms share one std430 buffer") {
  const auto t = translate(
      "uniform mat4 modelViewMatrix; uniform float a; attribute vec3 position;"
      "void main() { gl_Position = modelViewMatrix * vec4(position, a); }",
      "precision mediump float; uniform vec3 v; uniform float b; uniform float list[3];"
      "uniform mat3 m; uniform bool on; uniform float a = 0.5;"
      "void main() { gl_FragColor = vec4(m * v * b * list[1] * a, on ? 1.0 : 0.0); }",
      {"b"});
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  CHECK(uniform(t, "modelViewMatrix").offset == 32);
  CHECK(uniform(t, "modelViewMatrix").source == vocab::UniformSource::ModelViewMatrix);
  CHECK(uniform(t, "a").offset == 96);
  CHECK(uniform(t, "v").offset == 112);
  CHECK(uniform(t, "b").offset == 124); // packs behind the vec3
  CHECK(uniform(t, "b").field == "b");
  CHECK(uniform(t, "list").offset == 128);
  CHECK(uniform(t, "list").count == 3);
  CHECK(uniform(t, "list").arrayStride == 4);
  CHECK(uniform(t, "m").offset == 144);
  CHECK(uniform(t, "m").columnStride == 16);
  CHECK(uniform(t, "on").offset == 192);
  CHECK(uniform(t, "on").scalar == ShaderScalar::Bool);
  CHECK(t.uniformBytes == 208);
  CHECK(includesText(t.fragment, "#version 450\n"));
  CHECK(includesText(t.fragment, "readonly buffer"));
  CHECK_FALSE(includesText(t.fragment, "mediump"));
}

TEST_CASE("shader translation: struct uniforms report each member") {
  const auto t = fragment(
      "struct L { vec3 color; float power; bool on; }; uniform L lamps[2]; uniform float after;"
      "void main() { gl_FragColor = vec4(lamps[1].color * lamps[1].power * after, 1.0); }");
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  CHECK(uniform(t, "lamps[0].color").offset == 32);
  CHECK(uniform(t, "lamps[0].power").offset == 44);
  CHECK(uniform(t, "lamps[1].color").offset == 64);
  CHECK(uniform(t, "lamps[1].on").offset == 80);
  CHECK(uniform(t, "after").offset == 96);
}

TEST_CASE("shader translation: X_ITE, Castle and OpenGL 2 names resolve") {
  const auto t = translate(
      "#version 300 es\nin vec4 x3d_Vertex; in vec3 x3d_Normal; in vec4 x3d_TexCoord1;"
      "uniform mat4 x3d_ProjectionMatrix, x3d_ModelViewMatrix; out vec3 n;"
      "void main() { n = x3d_Normal + x3d_TexCoord1.xyz;"
      " gl_Position = x3d_ProjectionMatrix * x3d_ModelViewMatrix * x3d_Vertex; }",
      "#version 300 es\nprecision highp float; in vec3 n; out vec4 color;"
      "uniform x3d_LightSourceParameters x3d_LightSource[x3d_MaxLights];"
      "uniform x3d_MaterialParameters x3d_Material; uniform vec4 x3d_ClipPlane[x3d_MaxClipPlanes];"
      "void main() { color = vec4(x3d_LightSource[2].color * x3d_Material.diffuseColor + n"
      " + x3d_ClipPlane[0].xyz, 1.0); }");
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  CHECK(uniform(t, "x3d_LightSource[2].color").source == vocab::UniformSource::LightPlainColor);
  CHECK(uniform(t, "x3d_LightSource[2].color").index == 2);
  CHECK(uniform(t, "x3d_Material.diffuseColor").source == vocab::UniformSource::DiffuseColor);
  CHECK(uniform(t, "x3d_ClipPlane").count == 6);
  REQUIRE(t.attributes.size() == 3);
  CHECK(t.attributes[0].stream == Stream::Position);
  CHECK(t.attributes[2].stream == Stream::TexCoord);
  CHECK(t.attributes[2].set == 1);

  const auto legacy = translate(
      "void main() { gl_TexCoord[0] = gl_MultiTexCoord0; gl_FrontColor = gl_Color; gl_Position = ftransform(); }",
      "uniform sampler2D t; void main() { gl_FragColor = gl_Color * texture2D(t, gl_TexCoord[0].st); }");
  REQUIRE_MESSAGE(legacy.error.empty(), legacy.error);
  CHECK(uniform(legacy, "gl_ModelViewProjectionMatrix").source ==
        vocab::UniformSource::ModelViewProjectionMatrix);
  CHECK(includesText(legacy.fragment, "in vec4"));

  const auto castle = translate(
      "uniform mat4 castle_ModelViewMatrix, castle_ProjectionMatrix; attribute vec4 castle_Vertex;"
      "void main() { gl_Position = castle_ProjectionMatrix * (castle_ModelViewMatrix * castle_Vertex); }",
      kFragment);
  REQUIRE_MESSAGE(castle.error.empty(), castle.error);
  CHECK(castle.attributes.at(0).stream == Stream::Position);
}

TEST_CASE("shader translation: an attribute location stands for the reference host's stream") {
  const auto t = translate("#version 330 core\nlayout(location = 3) in vec2 uv; layout(location=0) in vec3 p;"
                           "in float mine; void main() { gl_Position = vec4(p, mine) + uv.xyxy; }",
                           kFragment);
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  REQUIRE(t.attributes.size() == 3);
  CHECK(t.attributes[0].stream == Stream::TexCoord);
  CHECK(t.attributes[0].location == 0);
  CHECK(t.attributes[1].stream == Stream::Position);
  CHECK(t.attributes[2].stream == Stream::None);
}

TEST_CASE("shader translation: varyings match by name, one location per vector") {
  const auto t = translate(
      "varying mat3 m; varying vec2 unused; varying float w[2]; attribute vec3 position;"
      "void main() { m = mat3(1.0); w[0] = w[1] = 1.0; unused = vec2(0.0); gl_Position = vec4(position, 1.0); }",
      "varying float w[2]; varying mat3 m; varying vec3 missing;"
      "void main() { gl_FragColor = vec4(m[0] * w[1] + missing, 1.0); }");
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  CHECK(includesText(t.vertex, "layout(location = 4) out vec3"));
  CHECK_FALSE(includesText(t.vertex, "layout(location = 5)"));
  CHECK(includesText(t.fragment, "layout(location = 4) in vec3"));

  CHECK(includesText(translate("varying vec3 a; void main() { a = vec3(0.0); gl_Position = vec4(0.0); }",
                      "varying vec2 a; void main() { gl_FragColor = a.xyxy; }")
                .error,
            "declared differently"));
}

TEST_CASE("shader translation: parts of one type link together") {
  ShaderProgramDesc program;
  program.stages = {{Stage::Vertex, kVertex},
                    {Stage::Fragment, "uniform float k; vec4 tint(float); void main() { gl_FragColor = tint(k); }"},
                    {Stage::Fragment, "uniform float k; vec4 tint(float a) { return vec4(a * k); }"}};
  const auto t = translateShader(program);
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  CHECK(t.uniforms.size() == 1);
}

TEST_CASE("shader translation: samplers become texture and sampler pairs") {
  const auto t = fragment(
      "uniform sampler2D a; uniform samplerCube sky; uniform sampler2D set[2]; uniform int which;"
      "vec4 read(sampler2D s, vec2 p) { return texture2D(s, p); }"
      "void main() { gl_FragColor = read(a, vec2(0.0)) + textureCube(sky, vec3(1.0))"
      " + texture2D(set[1], vec2(0.0)) + texture2D(set[which], vec2(0.0)); }",
      {"set", "sky"});
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  REQUIRE(t.textures.size() == 4);
  CHECK(t.textures[1].dimension == TranslatedTexture::Dimension::Cube);
  CHECK(t.textures[1].field == "sky");
  CHECK(t.textures[3].name == "set[1]");
  CHECK(t.textures[3].element == 1);
  CHECK(includesText(t.fragment, "layout(set = 1, binding = 7) uniform sampler set_1_s;"));
}

TEST_CASE("shader translation: a section that falls through repeats what follows") {
  const auto t = fragment(
      "uniform int k; void main() { float c = 0.0; switch (k) { case 0: c += 1.0; case 1: c += 2.0; break;"
      " default: c = 9.0; } gl_FragColor = vec4(c); }");
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  const auto first = t.fragment.find("c += 2.0");
  REQUIRE(first != std::string::npos);
  CHECK(t.fragment.find("c += 2.0", first + 1) != std::string::npos);
}

TEST_CASE("shader translation: points with a size draw as squares") {
  CHECK_FALSE(translate(kVertex, kFragment).pointSprites);
  const auto t = translate("attribute vec3 position; void main() { gl_PointSize = 8.0; gl_Position = vec4(position, 1.0); }",
                           "void main() { gl_FragColor = vec4(gl_PointCoord, 0.0, 1.0); }");
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  CHECK(t.pointSprites);
  CHECK(includesText(t.pointVertex, "gl_VertexIndex"));
}

TEST_CASE("shader translation: glyph quads take their coverage from the atlas") {
  const auto t = translate("attribute vec3 position; varying vec2 at; void main() { at = position.xy; gl_Position = vec4(position, 1.0); }",
                           "varying vec2 at; void main() { gl_FragColor = vec4(at, 0.0, 1.0); }");
  REQUIRE_MESSAGE(t.error.empty(), t.error);
  CHECK(t.glyphLocation == 1);
  CHECK(includesText(t.glyphVertex, "layout(location = 1) in vec2 x3di_glyph;"));
  CHECK(includesText(t.glyphFragment, "layout(location = 1) in vec2 x3di_glyphUv;"));
  CHECK(includesText(t.glyphFragment, "layout(set = 2, binding = 0)"));
  CHECK_FALSE(includesText(t.fragment, "set = 2"));

  // Sixteen textures leave no room for the atlas.
  std::string samplers, sum = "vec4(1.0)";
  for (int i = 0; i < 16; ++i) {
    samplers += "uniform sampler2D t" + std::to_string(i) + ";";
    sum += " * texture2D(t" + std::to_string(i) + ", vec2(0.0))";
  }
  const auto full = fragment(samplers + "void main() { gl_FragColor = " + sum + "; }");
  REQUIRE_MESSAGE(full.error.empty(), full.error);
  CHECK(full.glyphFragment.empty());
}

TEST_CASE("shader translation: one part compiles on its own") {
  ShaderProgramDesc helper;
  helper.stages = {{Stage::Fragment, "vec4 tint(float a) { return vec4(a); }"}};
  CHECK(translateShader(helper).error.empty());
  CHECK_FALSE(fragment("vec4 tint(float a) { return vec4(a); }").error.empty());
}

TEST_CASE("shader translation: programs without a rewritten form are refused") {
  const auto error = [](const std::string &source) { return fragment(source).error; };
  CHECK(includesText(error("uniform B { float a; }; void main() { gl_FragColor = vec4(a); }"), "uniform blocks"));
  CHECK_FALSE(error("uniform sampler2DShadow s; void main() { gl_FragColor = vec4(1.0); }").empty());
  CHECK_FALSE(error("uniform float").empty());
  CHECK_FALSE(error("void main() { gl_FragColor = vec4(1.0);").empty());
  CHECK_FALSE(error("void main() { ) }").empty());
  CHECK(includesText(error("float f() { switch ) void main() { gl_FragColor = vec4(1.0); }"), "unbalanced )"));
  CHECK_FALSE(error("float f() { return 1.0; }").empty()); // no main
  CHECK_FALSE(error("").empty());
  CHECK_FALSE(translate("uniform float a; void main() { gl_Position = vec4(a); }",
                        "uniform vec2 a; void main() { gl_FragColor = a.xyxy; }")
                  .error.empty());
  ShaderProgramDesc program;
  program.stages = {{Stage::Vertex, kVertex}, {Stage::Geometry, "void main() {}"}, {Stage::Fragment, kFragment}};
  CHECK(includesText(translateShader(program).error, "VERTEX and FRAGMENT"));
  CHECK_FALSE(translateShader({}).error.empty());
}

TEST_CASE("shader translation: hostile source is bounded") {
  const auto started = std::chrono::steady_clock::now();
  const auto refused = [](const std::string &source) {
    const auto t = fragment(source);
    CHECK_FALSE(t.error.empty());
    CHECK(t.fragment.empty());
    CHECK(t.uniforms.empty());
  };
  const auto body = [](const std::string &statements) { return "void main() { " + statements + " }"; };
  const auto repeat = [](const std::string &text, int times) {
    std::string out;
    for (int i = 0; i < times; ++i) out += text;
    return out;
  };

  std::string bomb = "#define A0 x x x x x x x x\n";
  for (int i = 1; i < 12; ++i) {
    const std::string last = "A" + std::to_string(i - 1);
    bomb += "#define A" + std::to_string(i) + " " + repeat(last + " ", 8) + "\n";
  }
  refused(bomb + body("A11;"));
  refused("#define F(x) F(F(x)) x\n" + std::string("#define G(x) H(x) H(x)\n#define H(x) G(x) G(x)\n") +
          "uniform float");
  refused(body("float a = " + repeat("(", 5000) + "1.0" + repeat(")", 5000) + ";"));
  refused(body(repeat("{", 5000) + repeat("}", 5000)));
  refused(body("float a = 1.0" + repeat(" + 1.0", 10000) + ";"));
  refused(body("if (true) {}" + repeat(" else if (true) {}", 2000)));
  refused(body(repeat("for (;;) ", 1000) + "break;"));
  refused(body(repeat("for (;;) if (true) {", 60) + repeat("}", 60)));
  refused(body("if (true) {}" + repeat(" else for (;;) if (true) {}", 100)));
  CHECK(fragment(body(repeat("for (;;) { if (true) discard; else break; }", 500))).error.empty());
  refused("uniform float a[2000000000]; " + body(""));
  refused("uniform float a[-1]; " + body(""));
  refused("uniform mat4 a[1000000]; " + body(""));
  refused("struct S { vec4 v[1000000]; }; uniform S s; " + body(""));
  std::string nested = "struct S0 { vec4 a, b, c, d; };";
  for (int i = 1; i < 30; ++i)
    nested += "struct S" + std::to_string(i) + " { S" + std::to_string(i - 1) + " a[8]; };";
  refused(nested + "uniform S29 s; " + body(""));
  refused(std::string(glsl::kMaxSourceBytes + 1, ' '));
  // Nested sections that all fall through multiply.
  std::string wide = "k = 1;";
  for (int i = 0; i < 12; ++i) {
    std::string next = "switch (k) {";
    for (int c = 0; c < 8; ++c) next += " case " + std::to_string(c) + ":" + (c == 7 ? wide : std::string(" k = 1;"));
    wide = next + " }";
  }
  refused(body("int k = 0; " + wide));
  std::string samplers;
  for (int i = 0; i < 17; ++i) samplers += "uniform sampler2D t" + std::to_string(i) + ";";
  refused(samplers + body(""));
  refused(std::string("\0\xff\x80", 3));
  CHECK(std::chrono::steady_clock::now() - started < std::chrono::seconds(20));
}
