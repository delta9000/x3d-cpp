#include "c_api_feed_test_detail.hpp"

#include <array>
#include <map>
#include <memory>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_lighting");

TEST_CASE("C feed: projected light revisions") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Group DEF='Near'><TextureProjector DEF='P' global='false'>
      <PixelTexture DEF='Image' containerField='texture' image='1 1 3 0xFF0000'/>
    </TextureProjector></Group>
    <EnvironmentLight DEF='E'/>
    <PointLight DEF='L'/>
    <Transform DEF='T'><Shape><Box/></Shape></Transform>
  </Scene></X3D>)");
  const auto read = [&] {
    x3d_projected_light_revisions r{};
    REQUIRE(x3d_session_projected_light_revisions(s.session, &r, sizeof r) == X3D_OK);
    return std::array{r.projectors, r.projector_bindings, r.environment_lights,
                      r.environment_light_bindings};
  };
  const auto set = [&](const char *def, const char *field, x3d_field_type type, const void *data,
                       size_t count = 1) {
    const x3d_node *node = nullptr;
    REQUIRE(x3d_session_find_def(s.session, def, &node) == X3D_OK);
    const x3d_value value{type, count, data};
    REQUIRE(x3d_session_set_field(s.session, node, field, &value) == X3D_OK);
  };
  auto last = read();
  for (const auto revision : last) CHECK(revision != 0);
  // Which of the four counters the edits since the last call moved.
  double time = 0;
  const auto moved = [&] {
    REQUIRE(x3d_session_tick(s.session, ++time) == X3D_OK);
    const auto now = read();
    std::string out;
    for (std::size_t i = 0; i < now.size(); ++i) out += now[i] == last[i] ? '-' : '+';
    last = now;
    return out;
  };
  CHECK(moved() == "----");
  const float at[]{1, 2, 3}, half = 0.5f;
  const uint8_t yes = 1, no = 0;
  set("T", "translation", X3D_SFVEC3F, at);
  set("L", "location", X3D_SFVEC3F, at);
  CHECK(moved() == "----");
  set("P", "location", X3D_SFVEC3F, at);
  CHECK(moved() == "+---");
  set("P", "global", X3D_SFBOOL, &yes);
  CHECK(moved() == "++--");
  const uint8_t green[]{0, 255, 0};
  const x3d_image image{1, 1, 3, green};
  set("Image", "image", X3D_SFIMAGE, &image);
  CHECK(moved() == "++--");
  set("P", "on", X3D_SFBOOL, &no);
  CHECK(moved() == "++--");
  set("E", "intensity", X3D_SFFLOAT, &half);
  CHECK(moved() == "--+-");
  const std::array<float, 27> coefficients{1};
  set("E", "diffuseCoefficients", X3D_MFFLOAT, coefficients.data(), coefficients.size());
  CHECK(moved() == "--++");
  set("E", "color", X3D_SFCOLOR, at);
  set("P", "on", X3D_SFBOOL, &yes);
  CHECK(moved() == "+++-");
}

TEST_CASE("C feed: scoped texture projectors and EnvironmentLights") {
  std::string coefficients;
  for (int i = 0; i < 27; ++i) coefficients += std::to_string(i) + " ";
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Group>
      <TextureProjector global='false' location='0 0 5' direction='0 0 -1' fieldOfView='0.5'
                        intensity='0.75'>
        <PixelTexture containerField='texture' image='2 1 3 0xFF0000 0x00FF00'/>
      </TextureProjector>
      <Shape><Box/></Shape>
    </Group>
    <Transform translation='10 0 0'><Shape><Sphere/></Shape></Transform>
    <EnvironmentLight intensity='0.5' diffuseCoefficients=')" + coefficients + R"('/>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);

  x3d_projectors *projectors = nullptr;
  REQUIRE(x3d_session_projectors(s.session, &projectors) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_projectors_count(projectors, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_projector_data p{};
  REQUIRE(x3d_projectors_at(projectors, 0, &p, sizeof p) == X3D_OK);
  CHECK(p.type == X3D_PROJECTOR_PERSPECTIVE);
  CHECK(p.intensity == doctest::Approx(0.75));
  CHECK(p.global == 0);
  CHECK(p.location[2] == doctest::Approx(5));
  CHECK(p.direction[2] == doctest::Approx(-1));
  CHECK(p.field_of_view == doctest::Approx(0.5));
  CHECK(p.aspect_ratio == doctest::Approx(2)); // the 2 x 1 image
  CHECK(p.view[14] == doctest::Approx(-5));
  x3d_texture_data texture{};
  REQUIRE(x3d_projectors_texture(projectors, 0, &texture, sizeof texture) == X3D_OK);
  CHECK(texture.source == X3D_TEXTURE_SOURCE_PIXELS);
  CHECK(texture.width == 2);
  // Only the Box in the projector's Group is lit.
  int lit = 0;
  for (uint32_t id : s.items) {
    uint32_t index = 99;
    size_t n = 0;
    REQUIRE(x3d_projectors_for_item(projectors, s.session, id, &index, 1, &n) == X3D_OK);
    if (n == 1) {
      CHECK(index == 0);
      ++lit;
    }
  }
  CHECK(lit == 1);
  x3d_projectors_free(projectors);

  x3d_environment_lights *lights = nullptr;
  REQUIRE(x3d_session_environment_lights(s.session, &lights) == X3D_OK);
  REQUIRE(x3d_environment_lights_count(lights, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_environment_light_data e{};
  REQUIRE(x3d_environment_lights_at(lights, 0, &e, sizeof e) == X3D_OK);
  CHECK(e.intensity == doctest::Approx(0.5));
  CHECK(e.global == 1);
  CHECK(e.layer == 0);
  CHECK(e.target == 0);
  REQUIRE(e.diffuse_coefficients != nullptr);
  CHECK(e.diffuse_coefficients[26] == 26);
  CHECK(e.has_diffuse_texture == 0);
  CHECK(e.has_specular_texture == 0);
  CHECK(e.environment_to_world[0] == doctest::Approx(1));
  CHECK(x3d_environment_lights_texture(lights, 0, X3D_ENVIRONMENT_DIFFUSE, &texture, sizeof texture) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_environment_lights_texture(lights, 0, x3d_environment_texture(0), &texture, sizeof texture) == X3D_ERR_ARGUMENT);
  CHECK(x3d_environment_lights_texture_stage_at(lights, 0, X3D_ENVIRONMENT_DIFFUSE, 0, &texture, sizeof texture) == X3D_ERR_NOT_FOUND);
  for (uint32_t id : s.items) {
    size_t n = 0;
    REQUIRE(x3d_environment_lights_for_item(lights, s.session, id, nullptr, 0, &n) == X3D_OK);
    CHECK(n == 1);
  }

  // A list answers only for the session that made it.
  Session other("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>");
  size_t n = 0;
  CHECK(x3d_environment_lights_for_item(lights, other.session, other.items[0], nullptr, 0, &n) ==
        X3D_ERR_ARGUMENT);
  x3d_environment_lights_free(lights);
}

TEST_CASE("C feed: EnvironmentLight cube faces belong to the light snapshot") {
  x3d_environment_lights *raw = nullptr;
  {
    Session s(R"(<X3D profile='Full' version='4.1'><Scene>
      <EnvironmentLight>
        <ComposedCubeMapTexture containerField='diffuseTexture'>
          <PixelTexture containerField='frontTexture' image='1 1 1 10'/>
          <PixelTexture containerField='backTexture' image='1 1 1 20'/>
          <PixelTexture containerField='leftTexture' image='1 1 1 30'/>
          <PixelTexture containerField='rightTexture' image='1 1 1 40'/>
          <PixelTexture containerField='topTexture' image='1 1 1 50'/>
          <PixelTexture containerField='bottomTexture' image='1 1 1 60'/>
        </ComposedCubeMapTexture>
        <ComposedCubeMapTexture containerField='specularTexture'>
          <ImageTexture containerField='leftTexture' url='"left.png" "fallback.png"'/>
        </ComposedCubeMapTexture>
      </EnvironmentLight>
      <Shape><Box/></Shape>
    </Scene></X3D>)");
    REQUIRE(x3d_session_environment_lights(s.session, &raw) == X3D_OK);
  }
  const std::unique_ptr<x3d_environment_lights, decltype(&x3d_environment_lights_free)> lights(
      raw, x3d_environment_lights_free);
  x3d_texture_data cube{}, face{};
  REQUIRE(x3d_environment_lights_texture(lights.get(), 0, X3D_ENVIRONMENT_DIFFUSE, &cube, sizeof cube) == X3D_OK);
  CHECK(cube.source == X3D_TEXTURE_SOURCE_CUBE);
  REQUIRE(cube.stage_count == 6);
  for (size_t stage = 0; stage < cube.stage_count; ++stage) {
    REQUIRE(x3d_environment_lights_texture_stage_at(lights.get(), 0, X3D_ENVIRONMENT_DIFFUSE, stage, &face, sizeof face) == X3D_OK);
    CHECK(face.source == X3D_TEXTURE_SOURCE_PIXELS);
    CHECK(face.width == 1);
    CHECK(face.height == 1);
    REQUIRE(face.rgba != nullptr);
    CHECK(face.rgba[0] == 10 * (stage + 1));
    CHECK(face.rgba[3] == 255);
  }
  REQUIRE(x3d_environment_lights_texture_stage_at(lights.get(), 0, X3D_ENVIRONMENT_SPECULAR, 2, &face, sizeof face) == X3D_OK);
  CHECK(face.source == X3D_TEXTURE_SOURCE_URL);
  REQUIRE(face.url_count == 2);
  CHECK(std::string(face.urls[0].data, face.urls[0].size) == "left.png");
  CHECK(std::string(face.urls[1].data, face.urls[1].size) == "fallback.png");
  REQUIRE(x3d_environment_lights_texture_stage_at(lights.get(), 0, X3D_ENVIRONMENT_SPECULAR, 3, &face, sizeof face) == X3D_OK);
  CHECK(face.url_count == 0);
  CHECK(face.rgba == nullptr);
  CHECK(x3d_environment_lights_texture_stage_at(lights.get(), 0, X3D_ENVIRONMENT_DIFFUSE, 6, &face, sizeof face) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_environment_lights_texture_stage_at(lights.get(), 1, X3D_ENVIRONMENT_DIFFUSE, 0, &face, sizeof face) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_environment_lights_texture_stage_at(lights.get(), 0, x3d_environment_texture(3), 0, &face,
                                                sizeof face) == X3D_ERR_ARGUMENT);
  CHECK(x3d_environment_lights_texture_stage_at(nullptr, 0, x3d_environment_texture(0), 0, &face,
                                                sizeof face) == X3D_ERR_ARGUMENT);
  CHECK(x3d_environment_lights_texture_stage_at(lights.get(), 0, X3D_ENVIRONMENT_DIFFUSE, 0, nullptr, sizeof(x3d_texture_data)) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C feed: EnvironmentLight layers and render targets") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <LayerSet order='2 1'>
      <Layer>
        <Group><EnvironmentLight intensity='0.25'/></Group>
        <Shape><Box/></Shape>
      </Layer>
      <Layer>
        <EnvironmentLight intensity='0.5'/>
        <Shape><Appearance><Material>
          <RenderedTexture containerField='emissiveTexture'>
            <EnvironmentLight intensity='0.75'/>
            <Shape><Sphere/></Shape>
          </RenderedTexture>
        </Material></Appearance><Box/></Shape>
      </Layer>
    </LayerSet>
  </Scene></X3D>)");

  x3d_layer_data first{}, second{};
  REQUIRE(x3d_session_layer_at(s.session, 1, &first, sizeof first) == X3D_OK);
  REQUIRE(x3d_session_layer_at(s.session, 0, &second, sizeof second) == X3D_OK);
  REQUIRE(first.ordinal == 1);
  REQUIRE(second.ordinal == 2);

  x3d_rendered_texture_data rendered{};
  REQUIRE(x3d_session_rendered_texture_at(s.session, 0, &rendered, sizeof rendered) == X3D_OK);
  REQUIRE(rendered.target != 0);

  x3d_environment_lights *raw = nullptr;
  REQUIRE(x3d_session_environment_lights(s.session, &raw) == X3D_OK);
  const std::unique_ptr<x3d_environment_lights, decltype(&x3d_environment_lights_free)> lights(
      raw, x3d_environment_lights_free);
  size_t count = 0;
  REQUIRE(x3d_environment_lights_count(lights.get(), &count) == X3D_OK);
  REQUIRE(count == 3);
  std::map<float, x3d_environment_light_data> byIntensity;
  for (size_t i = 0; i < count; ++i) {
    x3d_environment_light_data light{};
    REQUIRE(x3d_environment_lights_at(lights.get(), i, &light, sizeof light) == X3D_OK);
    byIntensity.emplace(light.intensity, light);
  }
  REQUIRE(byIntensity.count(0.25f) == 1);
  REQUIRE(byIntensity.count(0.5f) == 1);
  REQUIRE(byIntensity.count(0.75f) == 1);
  CHECK(byIntensity.at(0.25f).layer == first.ordinal);
  CHECK(byIntensity.at(0.25f).target == 0);
  CHECK(byIntensity.at(0.5f).layer == second.ordinal);
  CHECK(byIntensity.at(0.5f).target == 0);
  CHECK(byIntensity.at(0.75f).layer == 0);
  CHECK(byIntensity.at(0.75f).target == rendered.target);
}

TEST_CASE("C feed: RenderedTexture targets, cameras and environments") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><Material>
      <RenderedTexture DEF='Capture' containerField='emissiveTexture' width='64' height='32'
                       colorDepth='3' url='"capture.png"'>
        <Viewpoint position='0 0 7'/><NavigationInfo visibilityLimit='25'/>
        <Background skyColor='0 1 0'/>
        <Shape><Box/></Shape>
      </RenderedTexture>
    </Material></Appearance><Box/></Shape>
  </Scene></X3D>)");
  size_t count = 0;
  REQUIRE(x3d_session_rendered_texture_count(s.session, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_rendered_texture_data t{};
  REQUIRE(x3d_session_rendered_texture_at(s.session, 0, &t, sizeof t) == X3D_OK);
  CHECK(t.width == 64);
  CHECK(t.height == 32);
  CHECK(t.color_depth == 3);
  CHECK(t.depth_map == 0);
  CHECK(t.render == 1);
  x3d_camera_data camera{};
  REQUIRE(x3d_session_rendered_texture_camera(s.session, 0, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-7));
  CHECK(camera.far_limited == 1);
  CHECK(camera.far_plane == 25);
  CHECK(x3d_session_rendered_texture_camera(s.session, 1, &camera, sizeof camera) == X3D_ERR_NOT_FOUND);
  REQUIRE(t.url_count == 1);
  CHECK(std::string(t.urls[0].data, t.urls[0].size) == "capture.png");
  CHECK(t.target != 0);

  // The texture's scene items name it as their render target, and the
  // sampling material texture names the same target.
  int inScene = 0;
  for (uint32_t id : s.items) {
    if (s.info(id).render_target == t.target) ++inScene;
  }
  CHECK(inScene == 1);

  x3d_environment *env = nullptr;
  REQUIRE(x3d_session_rendered_texture_environment(s.session, 0, &env) == X3D_OK);
  x3d_environment_data data{};
  REQUIRE(x3d_environment_view(env, &data, sizeof data) == X3D_OK);
  CHECK(data.has_background == 1);
  REQUIRE(data.sky_color_count == 1);
  CHECK(data.sky_color[1] == 1);
  x3d_environment_free(env);
  CHECK(x3d_session_rendered_texture_at(s.session, 1, &t, sizeof t) == X3D_ERR_NOT_FOUND);
}

TEST_CASE("C feed: lights report their world-to-falloff transform") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <DirectionalLight direction='0 0 -1'/>
    <Transform translation='1 0 0' scale='2 1 1'><PointLight location='0 0 0'/></Transform>
    <Shape><Box/></Shape>
  </Scene></X3D>)");
  x3d_lights *raw = nullptr;
  REQUIRE(x3d_session_lights(s.session, &raw) == X3D_OK);
  const std::unique_ptr<x3d_lights, decltype(&x3d_lights_free)> lights{raw, x3d_lights_free};
  size_t count = 0;
  REQUIRE(x3d_lights_count(lights.get(), &count) == X3D_OK);
  REQUIRE(count == 2);
  // Column-major: out[row] = sum over col of m[col * 4 + row] * p[col].
  const auto apply = [](const float *m, std::array<float, 3> p) {
    std::array<float, 3> out{};
    for (int row = 0; row < 3; ++row)
      out[row] = m[row] * p[0] + m[4 + row] * p[1] + m[8 + row] * p[2] + m[12 + row];
    return out;
  };
  int checked = 0;
  for (size_t i = 0; i < count; ++i) {
    x3d_light_data light{};
    REQUIRE(x3d_lights_at(lights.get(), i, &light, sizeof light) == X3D_OK);
    if (light.type == X3D_LIGHT_DIRECTIONAL) {
      for (int k = 0; k < 16; ++k) CHECK(light.world_to_falloff[k] == (k % 5 == 0 ? 1.0f : 0.0f));
      ++checked;
    } else if (light.type == X3D_LIGHT_POINT) {
      // Offsets from the light: inverse of scale(2,1,1) without the
      // translation, times the largest axis scale 2.
      const auto x = apply(light.world_to_falloff, {2, 0, 0});
      const auto y = apply(light.world_to_falloff, {0, 1, 0});
      CHECK(x[0] == doctest::Approx(2)); CHECK(x[1] == doctest::Approx(0)); CHECK(x[2] == doctest::Approx(0));
      CHECK(y[0] == doctest::Approx(0)); CHECK(y[1] == doctest::Approx(2)); CHECK(y[2] == doctest::Approx(0));
      CHECK(light.world_to_falloff[12] == 0); CHECK(light.world_to_falloff[13] == 0);
      CHECK(light.world_to_falloff[14] == 0);
      ++checked;
    }
  }
  CHECK(checked == 2);
}

TEST_CASE("C feed: a projector's MultiTexture and RenderedTexture keep their kind") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <TextureProjector DEF='M' location='0 0 5' direction='0 0 -1' global='true'>
      <MultiTexture><PixelTexture image='1 1 1 0x40'/><PixelTexture image='1 1 1 0x80'/></MultiTexture>
    </TextureProjector>
    <TextureProjector DEF='R' location='0 5 0' direction='0 -1 0' global='true'>
      <RenderedTexture width='32' height='16'/>
    </TextureProjector>
    <Shape><Appearance><Material/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  x3d_projectors *projectors = nullptr;
  REQUIRE(x3d_session_projectors(s.session, &projectors) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_projectors_count(projectors, &count) == X3D_OK);
  REQUIRE(count == 2);
  bool multi = false, rendered = false;
  for (size_t i = 0; i < count; ++i) {
    x3d_texture_data texture{};
    REQUIRE(x3d_projectors_texture(projectors, i, &texture, sizeof texture) == X3D_OK);
    if (texture.source == X3D_TEXTURE_SOURCE_MULTI) {
      multi = true;
      CHECK(texture.stage_count == 2);
    } else if (texture.source == X3D_TEXTURE_SOURCE_RENDERED) {
      rendered = true;
      CHECK(texture.width == 32);
      CHECK(texture.height == 16);
      CHECK(texture.target != 0);
    }
  }
  CHECK(multi);
  CHECK(rendered);
  x3d_projectors_free(projectors);
}

TEST_SUITE_END();
