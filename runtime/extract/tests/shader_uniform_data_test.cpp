// The uniform buffer of a translated author program (ShaderUniformData.hpp).
#include "ShaderUniformData.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <cstring>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using Stage = ShaderStageDesc::Stage;

namespace {

struct Draw {
  RenderItem item;
  ShaderFrame frame;
  std::vector<LightDesc> lights;
  std::vector<std::size_t> lit;
  ShaderTranslation translation;
  std::vector<std::byte> bytes;

  void field(const std::string &name, X3DFieldValue value) {
    if (!item.shaderProgram) item.shaderProgram.emplace();
    ShaderFieldBinding f;
    f.name = name;
    f.type = value.type;
    f.value = std::move(value);
    item.shaderProgram->fields.push_back(std::move(f));
  }
  void draw(const std::string &uniforms) {
    if (!item.shaderProgram) item.shaderProgram.emplace();
    item.shaderProgram->stages = {{Stage::Vertex, "void main() { gl_Position = vec4(0.0); }"},
                                  {Stage::Fragment, uniforms + "void main() { gl_FragColor = vec4(1.0); }"}};
    translation = translateShader(*item.shaderProgram);
    REQUIRE_MESSAGE(translation.error.empty(), translation.error);
    bytes.assign(translation.uniformBytes, std::byte{0xAA});
    fillShaderUniforms(translation, {item, item.worldTransform, lights, lit}, frame, bytes);
  }
  template <class T> std::vector<T> read(const std::string &name, std::size_t count, std::size_t element = 0) const {
    const auto u = std::ranges::find(translation.uniforms, name, &TranslatedUniform::name);
    REQUIRE_MESSAGE(u != translation.uniforms.end(), name);
    std::vector<T> out(count);
    std::memcpy(out.data(), bytes.data() + u->offset + element * u->arrayStride, count * sizeof(T));
    return out;
  }
};
using Floats = std::vector<float>;
using x3d::core::X3DFieldType;

} // namespace

TEST_CASE("shader uniforms: field values, conversions and initializers") {
  Draw d;
  d.field("tint", {X3DFieldType::SFColor, SFColor{0.25f, 0.5f, 0.75f}});
  d.field("count", {X3DFieldType::SFInt32, -3});
  d.field("on", {X3DFieldType::SFBool, true});
  d.field("wrong", {X3DFieldType::SFVec2f, SFVec2f{1, 2}});
  d.field("basis", {X3DFieldType::SFMatrix3f, SFMatrix3f{{{1, 2, 3}, {4, 5, 6}, {7, 8, 9}}}});
  ShaderFieldBinding weights;
  weights.name = "weights";
  weights.type = X3DFieldType::MFFloat;
  for (const float w : {1.0f, 2.0f, 3.0f, 4.0f}) weights.elements.push_back({X3DFieldType::SFFloat, w});
  d.item.shaderProgram->fields.push_back(weights);
  d.draw("uniform vec3 tint; uniform int count; uniform bool on; uniform vec3 wrong = vec3(7.0);"
         "uniform mat3 basis; uniform float weights[3]; uniform vec2 unset; uniform vec2 half2 = vec2(0.5, -1.5);");
  CHECK(d.read<float>("tint", 3) == Floats{0.25f, 0.5f, 0.75f});
  CHECK(d.read<std::int32_t>("count", 1) == std::vector<std::int32_t>{-3});
  CHECK(d.read<std::uint32_t>("on", 1) == std::vector<std::uint32_t>{1});
  CHECK(d.read<float>("wrong", 3) == Floats{7, 7, 7}); // another type: the uniform keeps its value
  // A row of the value is a GLSL column, 16 bytes apart.
  const auto basis = d.read<float>("basis", 11);
  CHECK(Floats(basis.begin(), basis.begin() + 3) == Floats{1, 2, 3});
  CHECK(Floats(basis.begin() + 4, basis.begin() + 7) == Floats{4, 5, 6});
  CHECK(d.read<float>("weights", 3) == Floats{1, 2, 3});
  CHECK(d.read<float>("unset", 2) == Floats{0, 0});
  CHECK(d.read<float>("half2", 2) == Floats{0.5f, -1.5f});
}

TEST_CASE("shader uniforms: a field wins over the name it shares") {
  Draw d;
  d.item.material.phong.diffuse = {1, 0, 0};
  d.field("time", {X3DFieldType::SFFloat, 5.0f});
  d.frame.time = 2;
  d.draw("uniform float time; uniform vec3 diffuseColor;");
  CHECK(d.read<float>("time", 1) == Floats{5});
  CHECK(d.read<float>("diffuseColor", 3) == Floats{1, 0, 0});
}

TEST_CASE("shader uniforms: the projection has OpenGL's depth") {
  Draw d;
  // Reverse-Z with an infinite far plane: clip z = near, w = -z.
  const float near = 0.5f;
  d.frame.projection.m = {2, 0, 0, 0, 0, 3, 0, 0, 0, 0, 0, -1, 0, 0, near, 0};
  d.frame.depth = {-0.5f, 0.5f};
  d.draw("uniform mat4 projectionMatrix;");
  CHECK(d.read<float>("projectionMatrix", 16) ==
        Floats{2, 0, 0, 0, 0, 3, 0, 0, 0, 0, -1, -1, 0, 0, -2 * near, 0});
}

TEST_CASE("shader uniforms: lights reaching the item, then the headlight, in eye space") {
  Draw d;
  d.lights.resize(3);
  d.lights[2].type = LightDesc::Type::Point;
  d.lights[2].color = {1, 0.5f, 0};
  d.lights[2].intensity = 0.5f;
  d.lights[2].worldLocation = {1, 2, 3};
  d.lit = {2};
  d.frame.view = Mat4::translation({0, 0, -10});
  d.frame.headlight = true;
  d.draw("uniform int numLights; uniform int lightType[4]; uniform vec3 lightColor[4], lightLocation[4],"
         " lightDirection[4]; uniform x3d_LightSourceParameters x3d_LightSource[2];");
  CHECK(d.read<std::int32_t>("numLights", 1).front() == 2);
  CHECK(d.read<std::int32_t>("lightType", 2) == std::vector<std::int32_t>{1, 0});
  CHECK(d.read<float>("lightColor", 3) == Floats{0.5f, 0.25f, 0});
  CHECK(d.read<float>("lightLocation", 3) == Floats{1, 2, -7});
  CHECK(d.read<float>("lightDirection", 3, 1) == Floats{0, 0, -1});
  CHECK(d.read<float>("lightColor", 3, 2) == Floats{0, 0, 0});
  // X_ITE counts light types from 1 and keeps the intensity apart.
  CHECK(d.read<std::int32_t>("x3d_LightSource[0].type", 1).front() == 2);
  CHECK(d.read<float>("x3d_LightSource[0].color", 3) == Floats{1, 0.5f, 0});
  CHECK(d.read<float>("x3d_LightSource[0].intensity", 1) == Floats{0.5f});
  CHECK(d.read<std::int32_t>("x3d_LightSource[1].type", 1).front() == 1);
}

TEST_CASE("shader uniforms: normal matrix, fog and clip planes") {
  Draw d;
  d.item.worldTransform = Mat4::scale({2, 4, 8});
  d.frame.fog.visibilityRange = 30;
  d.frame.fog.fogType = FogDesc::Type::Exponential;
  ClipPlaneDesc plane;
  plane.planeWorld = {0, 1, 0, 2};
  d.item.clipPlanes.push(plane);
  d.draw("uniform mat3 normalMatrix; uniform int fogType; uniform x3d_FogParameters x3d_Fog;"
         "uniform int numClipPlanes; uniform vec4 clipPlane[2];");
  const auto normal = d.read<float>("normalMatrix", 11);
  CHECK(normal[0] == 0.5f);
  CHECK(normal[5] == 0.25f);
  CHECK(normal[10] == 0.125f);
  CHECK(d.read<std::int32_t>("fogType", 1).front() == 1);
  CHECK(d.read<std::int32_t>("x3d_Fog.type", 1).front() == 2);
  CHECK(d.read<float>("x3d_Fog.visibilityRange", 1) == Floats{30});
  CHECK(d.read<std::int32_t>("numClipPlanes", 1).front() == 1);
  CHECK(d.read<float>("clipPlane", 4) == Floats{0, 1, 0, 2});
}

TEST_CASE("shader uniforms: samplers find field, material and stage textures of their kind") {
  Draw d;
  TextureRef diffuse;
  diffuse.slot = TextureRef::Slot::Diffuse;
  diffuse.appearanceTexture = true;
  d.item.material.textures.push_back(diffuse);
  ShaderFieldBinding images;
  images.name = "images";
  images.type = X3DFieldType::MFNode;
  images.textures.resize(2);
  images.textures[1].source = TextureRef::Source::Cube;
  d.item.shaderProgram.emplace();
  d.item.shaderProgram->fields.push_back(images);
  d.draw("uniform sampler2D images[3]; uniform sampler2D diffuseTex, normalTex; uniform int hasDiffuseTex;"
         "uniform sampler2D x3d_Texture2D[2];");
  const auto texture = [&](std::size_t i) {
    return shaderTexture(d.translation.textures[i], *d.item.shaderProgram, &d.item.material);
  };
  REQUIRE(d.translation.textures.size() == 7);
  CHECK(texture(0) == &d.item.shaderProgram->fields[0].textures[0]);
  CHECK(texture(1) == nullptr); // a cube map for a sampler2D
  CHECK(texture(2) == nullptr);
  CHECK(texture(3) == &d.item.material.textures[0]);
  CHECK(texture(4) == nullptr);
  CHECK(texture(5) == &d.item.material.textures[0]);
  CHECK(texture(6) == nullptr);
  CHECK(d.read<std::int32_t>("hasDiffuseTex", 1).front() == 1);
}
