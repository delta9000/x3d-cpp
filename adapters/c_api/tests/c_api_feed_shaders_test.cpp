#include "c_api_feed_test_detail.hpp"

#include <cstring>
#include <map>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_shaders");

namespace {

const char *kShaderVert = "void main(){ gl_Position = vec4(0.0); }";
const char *kShaderFrag = "uniform vec3 uColor; void main(){ gl_FragColor = vec4(uColor, 1.0); }";

std::string shaderField(const x3d_string &s) { return std::string(s.data, s.size); }

x3d_resource_status fetchShader(void *, const char *url, x3d_resource_kind kind,
                                x3d_resource_reply *reply) {
  const std::string text(url);
  if (kind != X3D_RESOURCE_KIND_SHADER || text.size() < 9 ||
      text.compare(text.size() - 9, 9, "frag.glsl") != 0)
    return X3D_RESOURCE_STATUS_FAILED;
  return x3d_test_reply(reply, kShaderFrag, std::strlen(kShaderFrag));
}

} // namespace

TEST_CASE("C feed: shader programs with stages, uniforms and sampler textures") {
  const std::string xml = std::string(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/>
      <ComposedShader language='GLSL'>
        <field name='uColor' type='SFColor' accessType='inputOutput' value='1 0 0'/>
        <field name='uRot' type='SFRotation' accessType='initializeOnly' value='0 1 0 1.5'/>
        <field name='uTime' type='SFDouble' accessType='inputOutput' value='2.5'/>
        <field name='uOn' type='SFBool' accessType='inputOutput' value='true'/>
        <field name='uCount' type='SFInt32' accessType='inputOnly'/>
        <field name='uWeights' type='MFFloat' accessType='inputOutput' value='1 2 3'/>
        <field name='uOffsets' type='MFVec2d' accessType='inputOutput' value='1 2 3 4'/>
        <field name='uBasis' type='SFMatrix3f' accessType='inputOutput' value='1 2 3 4 5 6 7 8 9'/>
        <field name='uMask' type='SFImage' accessType='inputOutput' value='2 1 1 0x10 0x20'/>
        <field name='uNames' type='MFString' accessType='inputOutput' value='"a" "b"'/>
        <field name='uLayers' type='MFNode' accessType='initializeOnly'>
          <ImageTexture url='"a.png"'/><Material/><PixelTexture image='1 1 1 0x80'/>
        </field>
        <ShaderPart type='VERTEX'><![CDATA[)") + kShaderVert + R"(]]></ShaderPart>
        <ShaderPart type='FRAGMENT' url='"frag.glsl"'/>
      </ComposedShader></Appearance><Box/></Shape>
    <Shape><Appearance><Material/></Appearance><Sphere/></Shape>
  </Scene></X3D>)";
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetchShader;
  Session s(xml, &options);
  REQUIRE(s.items.size() == 2);
  int withShader = 0;
  for (uint32_t id : s.items) {
    x3d_shader *shader = nullptr;
    const x3d_status status = x3d_session_item_shader(s.session, id, &shader);
    if (status == X3D_ERR_NOT_FOUND) continue;
    REQUIRE(status == X3D_OK);
    ++withShader;
    x3d_shader_data d{};
    REQUIRE(x3d_shader_view(shader, &d, sizeof d) == X3D_OK);
    CHECK(std::string(d.language) == "GLSL");
    REQUIRE(d.stage_count == 2);
    x3d_shader_stage_data st{};
    REQUIRE(x3d_shader_stage_at(shader, 0, &st, sizeof st) == X3D_OK);
    CHECK(st.stage == X3D_SHADER_STAGE_VERTEX);
    CHECK(shaderField(st.source) == kShaderVert);
    CHECK(std::string(st.entry_point) == "main");
    REQUIRE(x3d_shader_stage_at(shader, 1, &st, sizeof st) == X3D_OK);
    CHECK(st.stage == X3D_SHADER_STAGE_FRAGMENT);
    CHECK(shaderField(st.source) == kShaderFrag); // fetched through the resource handler
    CHECK(x3d_shader_stage_at(shader, 2, &st, sizeof st) == X3D_ERR_NOT_FOUND);

    std::map<std::string, x3d_shader_field_data> fields;
    std::map<std::string, size_t> index;
    for (size_t k = 0; k < d.field_count; ++k) {
      x3d_shader_field_data f{};
      REQUIRE(x3d_shader_field_at(shader, k, &f, sizeof f) == X3D_OK);
      fields[f.name] = f;
      index[f.name] = k;
    }
    REQUIRE(fields.size() == 11);
    const auto floats = [&](const char *name) {
      const auto &v = fields[name].value;
      return static_cast<const float *>(v.data);
    };
    CHECK(fields["uColor"].type == X3D_SFCOLOR);
    CHECK(fields["uColor"].access == X3D_ACCESS_INPUT_OUTPUT);
    CHECK(fields["uColor"].value.type == X3D_SFCOLOR);
    CHECK(fields["uColor"].value.count == 1);
    CHECK(floats("uColor")[0] == 1.0f);
    CHECK(floats("uColor")[1] == 0.0f);
    // SFRotation is a vec4 (axis, angle); doubles become floats.
    CHECK(fields["uRot"].type == X3D_SFROTATION);
    CHECK(fields["uRot"].access == X3D_ACCESS_INITIALIZE_ONLY);
    CHECK(fields["uRot"].value.type == X3D_SFVEC4F);
    CHECK(floats("uRot")[1] == 1.0f);
    CHECK(floats("uRot")[3] == doctest::Approx(1.5));
    CHECK(fields["uTime"].type == X3D_SFDOUBLE);
    CHECK(fields["uTime"].value.type == X3D_SFFLOAT);
    CHECK(floats("uTime")[0] == doctest::Approx(2.5));
    CHECK(fields["uOn"].value.type == X3D_SFBOOL);
    CHECK(*static_cast<const uint8_t *>(fields["uOn"].value.data) == 1);
    // An inputOnly field has no value before its first event.
    CHECK(fields["uCount"].access == X3D_ACCESS_INPUT_ONLY);
    CHECK(fields["uCount"].type == X3D_SFINT32);
    CHECK(fields["uCount"].value.type == 0);
    CHECK(fields["uCount"].value.count == 0);
    CHECK(fields["uWeights"].value.type == X3D_MFFLOAT);
    REQUIRE(fields["uWeights"].value.count == 3);
    CHECK(floats("uWeights")[2] == 3.0f);
    CHECK(fields["uOffsets"].type == X3D_MFVEC2D);
    CHECK(fields["uOffsets"].value.type == X3D_MFVEC2F);
    REQUIRE(fields["uOffsets"].value.count == 2);
    CHECK(floats("uOffsets")[3] == 4.0f);
    CHECK(fields["uBasis"].value.type == X3D_SFMATRIX3F);
    for (int k = 0; k < 9; ++k) CHECK(floats("uBasis")[k] == float(k + 1)); // row by row
    // SFImage: width, height, components, then one int per pixel.
    CHECK(fields["uMask"].type == X3D_SFIMAGE);
    CHECK(fields["uMask"].value.type == X3D_MFINT32);
    REQUIRE(fields["uMask"].value.count == 5);
    const auto *ints = static_cast<const int32_t *>(fields["uMask"].value.data);
    CHECK(std::vector<int32_t>(ints, ints + 5) == std::vector<int32_t>{2, 1, 1, 0x10, 0x20});
    CHECK(fields["uNames"].type == X3D_MFSTRING);
    CHECK(fields["uNames"].value.type == 0);
    CHECK(fields["uNames"].value.count == 0);
    // A node field carries its textures, skipping other nodes.
    CHECK(fields["uLayers"].type == X3D_MFNODE);
    CHECK(fields["uLayers"].value.type == 0);
    REQUIRE(fields["uLayers"].texture_count == 2);
    x3d_texture_data t{};
    REQUIRE(x3d_shader_field_texture_at(shader, index["uLayers"], 0, &t, sizeof t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_SOURCE_URL);
    REQUIRE(t.url_count == 1);
    CHECK(shaderField(t.urls[0]) == "a.png");
    REQUIRE(x3d_shader_field_texture_at(shader, index["uLayers"], 1, &t, sizeof t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_SOURCE_PIXELS);
    CHECK(t.width == 1);
    CHECK(x3d_shader_field_texture_at(shader, index["uLayers"], 2, &t, sizeof t) == X3D_ERR_NOT_FOUND);
    CHECK(x3d_shader_field_texture_stage_at(shader, index["uLayers"], 0, 0, &t, sizeof t) ==
          X3D_ERR_NOT_FOUND);
    CHECK(x3d_shader_field_at(shader, d.field_count, &fields["x"], sizeof(x3d_shader_field_data)) == X3D_ERR_NOT_FOUND);
    x3d_shader_free(shader);
  }
  CHECK(withShader == 1);
  x3d_shader_data d{};
  CHECK(x3d_shader_view(nullptr, &d, sizeof d) == X3D_ERR_ARGUMENT);
  x3d_shader_free(nullptr);
}

namespace {
struct ValidatorLog {
  int calls = 0;
  const x3d_session *session = nullptr; // probed for re-entry once set
  x3d_status reentry = X3D_OK;
};

uint8_t rejectFirst(void *user, const x3d_shader *shader, const char **error) {
  auto &log = *static_cast<ValidatorLog *>(user);
  ++log.calls;
  if (log.session) {
    size_t count = 0;
    log.reentry = x3d_session_item_count(log.session, &count);
  }
  x3d_shader_data d{};
  if (x3d_shader_view(shader, &d, sizeof d) != X3D_OK) return 0;
  x3d_shader_field_data f{};
  // The shader carrying a uReject field fails to "compile".
  for (size_t k = 0; k < d.field_count; ++k)
    if (x3d_shader_field_at(shader, k, &f, sizeof f) == X3D_OK && std::string(f.name) == "uReject") {
      *error = "host compile failed";
      return 0;
    }
  return 1;
}
} // namespace

TEST_CASE("C feed: a host shader validator picks the next shader") {
  const std::string parts = std::string("<ShaderPart type='VERTEX'><![CDATA[") + kShaderVert +
                            "]]></ShaderPart><ShaderPart type='FRAGMENT'><![CDATA[" +
                            kShaderFrag + "]]></ShaderPart>";
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/>
      <ComposedShader DEF='Bad' language='GLSL'>
        <field name='uReject' type='SFFloat' accessType='inputOutput' value='1'/>)" + parts + R"(
      </ComposedShader>
      <ComposedShader DEF='Good' language='GLSL'>
        <field name='uKeep' type='SFFloat' accessType='inputOutput' value='2'/>)" + parts + R"(
      </ComposedShader></Appearance><Box/></Shape>
  </Scene></X3D>)";
  ValidatorLog log;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.shader_validator = rejectFirst;
  options.shader_user = &log;
  Session s(xml, &options);
  REQUIRE(s.items.size() == 1);
  CHECK(log.calls >= 2);
  // Snapshots preserve linked programs. An explicit activate still calls the
  // host validator, and any session call from inside it is refused.
  log.session = s.session;
  const int before = log.calls;
  s.snapshot();
  CHECK(log.calls == before);
  const x3d_node *good = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "Good", &good) == X3D_OK);
  const uint8_t activate = 1;
  const x3d_value request{X3D_SFBOOL, 1, &activate};
  REQUIRE(x3d_session_post_event(s.session, good, "activate", &request) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 0.1) == X3D_OK);
  REQUIRE(log.calls == before + 1);
  CHECK(log.reentry == X3D_ERR_BUSY);
  log.session = nullptr;
  x3d_shader *shader = nullptr;
  REQUIRE(x3d_session_item_shader(s.session, s.items[0], &shader) == X3D_OK);
  x3d_shader_field_data f{};
  REQUIRE(x3d_shader_field_at(shader, 0, &f, sizeof f) == X3D_OK);
  CHECK(std::string(f.name) == "uKeep");
  x3d_shader_free(shader);

  // Bad's isValid event reports the host's verdict.
  const x3d_node *bad = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "Bad", &bad) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(s.session, bad, "isValid", &value) == X3D_OK);
  x3d_value v{};
  REQUIRE(x3d_field_value_view(value, &v) == X3D_OK);
  CHECK(*static_cast<const uint8_t *>(v.data) == 0);
  x3d_field_value_free(value);
}

TEST_CASE("C feed: GLSL stage compilation precedes explicit relinking") {
  struct Trace {
    std::vector<std::string> fragments;
    size_t links = 0;
    const x3d_session *session = nullptr;
    x3d_status reentry = X3D_OK;
  } trace;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.shader_stage_user = &trace;
  options.shader_user = &trace;
  options.shader_stage_compiler = [](void *user, const x3d_shader_stage_data *stage,
                                       const char **error) -> uint8_t {
    auto &log = *static_cast<Trace *>(user);
    if (log.session) {
      size_t count = 0;
      log.reentry = x3d_session_item_count(log.session, &count);
    }
    if (stage->stage != X3D_SHADER_STAGE_FRAGMENT) return 1;
    log.fragments.emplace_back(stage->source.data, stage->source.size);
    if (log.fragments.back() != "broken") return 1;
    *error = "fragment compilation failed";
    return 0;
  };
  options.shader_validator = [](void *user, const x3d_shader *, const char **) -> uint8_t {
    ++static_cast<Trace *>(user)->links;
    return 1;
  };
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><ComposedShader DEF='Program' language='GLSL'>
      <ShaderPart type='VERTEX' url='"data:,vertex"'/>
      <ShaderPart DEF='Fragment' type='FRAGMENT' url='"data:,original"'/>
    </ComposedShader></Appearance><Box/></Shape>
    <LoadSensor DEF='Load'><ShaderPart USE='Fragment' containerField='children'/></LoadSensor>
  </Scene></X3D>)";
  Session s(xml, &options);
  trace.session = s.session;
  REQUIRE(trace.fragments == std::vector<std::string>{"original"});
  REQUIRE(trace.links == 1);
  REQUIRE(x3d_session_tick(s.session, 0.05) == X3D_OK);
  const x3d_node *fragment = nullptr, *program = nullptr, *load = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "Fragment", &fragment) == X3D_OK);
  REQUIRE(x3d_session_find_def(s.session, "Program", &program) == X3D_OK);
  REQUIRE(x3d_session_find_def(s.session, "Load", &load) == X3D_OK);
  const auto edit = [&](std::string_view url, double time) {
    const x3d_string source{url.data(), url.size()};
    const x3d_value field{X3D_MFSTRING, 1, &source};
    REQUIRE(x3d_session_set_field(s.session, fragment, "url", &field) == X3D_OK);
    REQUIRE(x3d_session_tick(s.session, time) == X3D_OK);
  };
  const auto flag = [&](const char *name) {
    x3d_field_value *field = nullptr;
    REQUIRE(x3d_session_get_field(s.session, load, name, &field) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(field, &view) == X3D_OK);
    const bool value = *static_cast<const uint8_t *>(view.data) != 0;
    x3d_field_value_free(field);
    return value;
  };
  const auto source = [&] {
    s.snapshot();
    REQUIRE(s.items.size() == 1);
    x3d_shader *shader = nullptr;
    REQUIRE(x3d_session_item_shader(s.session, s.items.front(), &shader) == X3D_OK);
    x3d_shader_stage_data stage{};
    REQUIRE(x3d_shader_stage_at(shader, 1, &stage, sizeof stage) == X3D_OK);
    const std::string result(stage.source.data, stage.source.size);
    x3d_shader_free(shader);
    return result;
  };

  edit("data:,broken", 0.1);
  CHECK(trace.fragments.back() == "broken");
  CHECK(trace.links == 1);
  CHECK(trace.reentry == X3D_ERR_BUSY);
  CHECK_FALSE(flag("isActive"));
  CHECK(flag("isLoaded"));
  CHECK(source() == "original");

  edit("data:,replacement", 0.2);
  CHECK(trace.fragments.back() == "replacement");
  CHECK(trace.links == 1);
  CHECK(flag("isActive"));
  CHECK(source() == "original");

  const uint8_t activate = 1;
  const x3d_value request{X3D_SFBOOL, 1, &activate};
  REQUIRE(x3d_session_post_event(s.session, program, "activate", &request) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 0.3) == X3D_OK);
  CHECK(trace.links == 2);
  CHECK_FALSE(flag("isActive"));
  CHECK(source() == "replacement");

  // A host built before shader_stage_compiler existed declares a shorter struct.
  Trace olderTrace;
  options.struct_size = offsetof(x3d_session_options, shader_stage_compiler);
  options.shader_user = &olderTrace;
  options.shader_stage_user = &olderTrace;
  Session older(xml, &options);
  CHECK(olderTrace.fragments.empty());
  CHECK(olderTrace.links == 1);
}

TEST_CASE("C feed: string, vector, colour and matrix shader fields") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene><Shape><Appearance><ComposedShader language='GLSL'>
    <field name='name' type='SFString' accessType='inputOutput' value='two words'/>
    <field name='place' type='SFVec3f' accessType='inputOutput' value='1 2 3'/>
    <field name='places' type='MFVec3f' accessType='inputOutput' value='1 2 3 4 5 6'/>
    <field name='tint' type='SFColorRGBA' accessType='inputOutput' value='0.25 0.5 0.75 1'/>
    <field name='basis' type='SFMatrix4d' accessType='inputOutput'
           value='1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16'/>
    <field name='flags' type='MFBool' accessType='inputOutput' value='true false'/>
    <field name='none' type='MFFloat' accessType='inputOutput'/>
    <ShaderPart type='VERTEX'>void main(){}</ShaderPart><ShaderPart type='FRAGMENT'>void main(){}</ShaderPart>
  </ComposedShader></Appearance><Box/></Shape></Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  x3d_shader *shader = nullptr;
  REQUIRE(x3d_session_item_shader(s.session, s.items[0], &shader) == X3D_OK);
  const auto field = [&](size_t at) {
    x3d_shader_field_data f{};
    REQUIRE(x3d_shader_field_at(shader, at, &f, sizeof f) == X3D_OK);
    return f.value;
  };
  CHECK(field(0).type == X3D_SFSTRING);
  REQUIRE(field(0).count == 1);
  CHECK(shaderField(*static_cast<const x3d_string *>(field(0).data)) == "two words");
  const auto floats = [&](size_t at, x3d_field_type type, size_t count, size_t width) {
    const x3d_value v = field(at);
    CHECK(v.type == type);
    REQUIRE(v.count == count);
    const auto *p = static_cast<const float *>(v.data);
    return std::vector<float>(p, p + count * width);
  };
  CHECK(floats(1, X3D_SFVEC3F, 1, 3) == std::vector<float>{1, 2, 3});
  CHECK(floats(2, X3D_MFVEC3F, 2, 3) == std::vector<float>{1, 2, 3, 4, 5, 6});
  CHECK(floats(3, X3D_SFCOLORRGBA, 1, 4) == std::vector<float>{0.25f, 0.5f, 0.75f, 1});
  const auto basis = floats(4, X3D_SFMATRIX4F, 1, 16);
  for (size_t k = 0; k < 16; ++k) CHECK(basis[k] == float(k + 1)); // row by row
  CHECK(field(5).type == X3D_MFBOOL);
  REQUIRE(field(5).count == 2);
  CHECK(static_cast<const uint8_t *>(field(5).data)[0] == 1);
  CHECK(static_cast<const uint8_t *>(field(5).data)[1] == 0);
  CHECK(field(6).type == X3D_MFFLOAT);
  CHECK(field(6).count == 0);
  x3d_shader_field_data past{};
  CHECK(x3d_shader_field_at(shader, 7, &past, sizeof past) == X3D_ERR_NOT_FOUND);
  x3d_shader_free(shader);
}

TEST_CASE("C feed: a translated program with its uniform buffer") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <DirectionalLight color='0 1 0'/>
    <Shape><Appearance><Material diffuseColor='1 0.5 0'/>
      <ComposedShader language='GLSL'>
        <field name='gain' type='SFFloat' accessType='inputOutput' value='0.25'/>
        <field name='image' type='SFNode' accessType='inputOutput'><PixelTexture image='1 1 1 0x80'/></field>
        <field name='around' type='SFNode' accessType='inputOutput'><ComposedCubeMapTexture>
          <PixelTexture containerField='frontTexture' image='1 1 1 0x10'/>
          <PixelTexture containerField='bottomTexture' image='1 1 1 0x60'/></ComposedCubeMapTexture></field>
        <ShaderPart type='VERTEX'><![CDATA[
          attribute vec3 position; attribute float mine; uniform mat4 modelViewProjectionMatrix; varying float v;
          void main() { v = mine; gl_Position = modelViewProjectionMatrix * vec4(position, 1.0); }]]></ShaderPart>
        <ShaderPart type='FRAGMENT'><![CDATA[
          uniform vec3 diffuseColor, lightColor[2]; uniform float gain; uniform int numLights;
          uniform sampler2D image, other; uniform samplerCube around; varying float v;
          void main() { gl_FragColor = vec4(diffuseColor * gain * v, 1.0) + texture2D(image, vec2(v))
            + texture2D(other, vec2(v)) + textureCube(around, vec3(v)) + vec4(lightColor[numLights - 1], 0.0); }]]></ShaderPart>
      </ComposedShader></Appearance><Box/></Shape>
  </Scene></X3D>)";
  Session s(xml);
  REQUIRE(s.items.size() == 1);
  x3d_shader *shader = nullptr;
  REQUIRE(x3d_session_item_shader(s.session, s.items[0], &shader) == X3D_OK);
  x3d_shader_translation *text = nullptr;
  REQUIRE(x3d_shader_translate(shader, &text) == X3D_OK);
  x3d_shader_free(shader); // the translation stands alone
  x3d_shader_translation_data d{};
  REQUIRE(x3d_shader_translation_view(text, &d, sizeof d) == X3D_OK);
  CHECK(shaderField(d.vertex).starts_with("#version 450"));
  CHECK(shaderField(d.fragment).starts_with("#version 450"));
  CHECK(d.point_vertex.size == 0);
  CHECK(shaderField(d.glyph_vertex).starts_with("#version 450"));
  CHECK(shaderField(d.glyph_fragment).starts_with("#version 450"));
  CHECK(d.glyph_location == 2); // after the two attributes
  // host (32), modelViewProjectionMatrix, diffuseColor, lightColor[2], gain, numLights
  REQUIRE(d.uniform_bytes == 160);
  REQUIRE(d.attribute_count == 2);
  x3d_shader_attribute_data a{};
  REQUIRE(x3d_shader_translation_attribute_at(text, 0, &a, sizeof a) == X3D_OK);
  CHECK(std::string(a.name) == "position");
  CHECK(a.stream == X3D_SHADER_STREAM_POSITION);
  CHECK(a.scalar == X3D_SHADER_SCALAR_FLOAT);
  CHECK(a.rows == 3);
  REQUIRE(x3d_shader_translation_attribute_at(text, 1, &a, sizeof a) == X3D_OK);
  CHECK(a.stream == X3D_SHADER_STREAM_NONE);
  CHECK(a.location == 1);
  CHECK(x3d_shader_translation_attribute_at(text, 2, &a, sizeof a) == X3D_ERR_NOT_FOUND);
  REQUIRE(d.sampler_count == 3);
  x3d_shader_sampler_data sampler{};
  REQUIRE(x3d_shader_translation_sampler_at(text, 0, &sampler, sizeof sampler) == X3D_OK);
  CHECK(std::string(sampler.name) == "image");
  CHECK(sampler.kind == X3D_SHADER_SAMPLER_2D);
  CHECK(sampler.from_field == 1);
  REQUIRE(sampler.has_texture == 1);
  x3d_texture_data t{};
  REQUIRE(x3d_shader_translation_texture(text, 0, &t, sizeof t) == X3D_OK);
  CHECK(t.source == X3D_TEXTURE_SOURCE_PIXELS);
  REQUIRE(x3d_shader_translation_sampler_at(text, 1, &sampler, sizeof sampler) == X3D_OK);
  CHECK(sampler.has_texture == 0);
  CHECK(x3d_shader_translation_texture(text, 1, &t, sizeof t) == X3D_ERR_NOT_FOUND);
  REQUIRE(x3d_shader_translation_sampler_at(text, 2, &sampler, sizeof sampler) == X3D_OK);
  CHECK(sampler.kind == X3D_SHADER_SAMPLER_CUBE);
  REQUIRE(x3d_shader_translation_texture(text, 2, &t, sizeof t) == X3D_OK);
  REQUIRE(t.stage_count == 6);
  REQUIRE(x3d_shader_translation_texture_stage(text, 2, 5, &t, sizeof t) == X3D_OK);
  CHECK(t.rgba[0] == 0x60);
  CHECK(x3d_shader_translation_texture_stage(text, 2, 6, &t, sizeof t) == X3D_ERR_NOT_FOUND);

  x3d_shader_frame frame{};
  frame.struct_size = sizeof frame;
  for (int i = 0; i < 16; i += 5) frame.view[i] = frame.projection[i] = frame.model[i] = 1;
  std::vector<float> values(d.uniform_bytes / 4);
  REQUIRE(x3d_session_shader_uniforms(s.session, s.items[0], text, &frame, values.data(), d.uniform_bytes) == X3D_OK);
  CHECK(values[0] == -0.5f); // the default depth is x3d_reverse_projection's
  CHECK(values[1] == 0.5f);
  CHECK(values[24] == 1.0f);
  CHECK(values[25] == 0.5f);
  CHECK(values[29] == 1.0f);
  CHECK(values[36] == 0.25f);
  int32_t lights = 0;
  std::memcpy(&lights, &values[37], sizeof lights);
  CHECK(lights == 1);
  CHECK(x3d_session_shader_uniforms(s.session, s.items[0], text, &frame, values.data(), d.uniform_bytes - 1) ==
        X3D_ERR_ARGUMENT);
  x3d_shader_translation_free(text);
  x3d_shader_translation_free(nullptr);

  const std::string broken = "uniform B { float a; }; void main() {}";
  const x3d_shader_stage_data stage{X3D_SHADER_STAGE_FRAGMENT, {broken.data(), broken.size()}, "main"};
  CHECK(x3d_shader_stage_translate(&stage, &text) == X3D_ERR_UNSUPPORTED);
  CHECK(std::string(x3d_last_error()).find("uniform blocks") != std::string::npos);
  CHECK(text == nullptr);
  const x3d_shader_stage_data good{X3D_SHADER_STAGE_FRAGMENT, {kShaderFrag, std::strlen(kShaderFrag)}, "main"};
  REQUIRE(x3d_shader_stage_translate(&good, &text) == X3D_OK);
  REQUIRE(x3d_shader_translation_view(text, &d, sizeof d) == X3D_OK);
  CHECK(d.vertex.size == 0);
  CHECK(d.fragment.size > 0);
  x3d_shader_translation_free(text);
}

TEST_CASE("C feed: a pending verdict is asked for again, and revalidation drops a refused program") {
  struct Host {
    uint8_t verdict = X3D_SHADER_CHECK_VALID;
    int calls = 0;
  } host;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.shader_user = &host;
  options.shader_validator = [](void *user, const x3d_shader *, const char **) -> uint8_t {
    ++static_cast<Host *>(user)->calls;
    return static_cast<Host *>(user)->verdict;
  };
  const std::string xml = std::string(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/><ComposedShader DEF='S' language='GLSL'><ShaderPart type='VERTEX'><![CDATA[)") +
      kShaderVert + "]]></ShaderPart><ShaderPart type='FRAGMENT'><![CDATA[" + kShaderFrag +
      "]]></ShaderPart></ComposedShader></Appearance><Box/></Shape></Scene></X3D>";
  Session s(xml, &options);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "S", &node) == X3D_OK);
  double now = 0;
  const auto tick = [&] { REQUIRE(x3d_session_tick(s.session, now += 0.1) == X3D_OK); };
  const auto flag = [&](const char *name) {
    x3d_field_value *field = nullptr;
    REQUIRE(x3d_session_get_field(s.session, node, name, &field) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(field, &view) == X3D_OK);
    const bool value = *static_cast<const uint8_t *>(view.data) != 0;
    x3d_field_value_free(field);
    return value;
  };
  const auto drawn = [&] {
    x3d_shader *shader = nullptr;
    const auto status = x3d_session_item_shader(s.session, s.items.at(0), &shader);
    x3d_shader_free(shader);
    return status == X3D_OK;
  };
  // Selected and valid from the first tick.
  tick();
  s.snapshot();
  CHECK(flag("isValid"));
  CHECK(drawn());
  const int calls = host.calls;
  tick();
  CHECK(host.calls == calls);

  // While the new compiler has no verdict the program stays as it was.
  host.verdict = X3D_SHADER_CHECK_PENDING;
  REQUIRE(x3d_session_revalidate_shaders(s.session) == X3D_OK);
  tick();
  tick();
  CHECK(host.calls >= calls + 2);
  s.snapshot();
  CHECK(flag("isValid"));
  CHECK(flag("isSelected"));
  CHECK(drawn());

  host.verdict = X3D_SHADER_CHECK_INVALID;
  tick();
  s.snapshot();
  CHECK_FALSE(flag("isValid"));
  CHECK_FALSE(flag("isSelected"));
  CHECK_FALSE(drawn());

  // Pending from the start reports nothing until the verdict.
  Host slow{X3D_SHADER_CHECK_PENDING, 0};
  options.shader_user = &slow;
  Session late(xml, &options);
  REQUIRE(x3d_session_find_def(late.session, "S", &node) == X3D_OK);
  REQUIRE(x3d_session_tick(late.session, 0.1) == X3D_OK);
  late.snapshot();
  x3d_shader *shader = nullptr;
  CHECK(x3d_session_item_shader(late.session, late.items.at(0), &shader) == X3D_ERR_NOT_FOUND);
  CHECK(std::string(x3d_last_error()) == "render item has no shader program");
  slow.verdict = X3D_SHADER_CHECK_VALID;
  REQUIRE(x3d_session_tick(late.session, 0.2) == X3D_OK);
  late.snapshot();
  CHECK(x3d_session_item_shader(late.session, late.items.at(0), &shader) == X3D_OK);
  x3d_shader_free(shader);
}

TEST_SUITE_END();
