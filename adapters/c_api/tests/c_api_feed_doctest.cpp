// The C render feed beyond meshes: placement state, layers, LocalFog,
// projectors, EnvironmentLights, RenderedTextures, particles, volumes,
// splats and collision proxies.
#include "doctest/doctest.h"
#include "x3d/x3d_c.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Session {
  x3d_session *session = nullptr;
  std::vector<uint32_t> items;

  explicit Session(const std::string &xml, const x3d_session_options *options = nullptr) {
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_doc_load_memory(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, &doc) ==
            X3D_OK);
    REQUIRE(x3d_session_create_with_options(&doc, options, &session) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
    snapshot();
  }
  ~Session() { x3d_session_destroy(session); }

  void snapshot() {
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes) == X3D_OK);
    items.assign(changes.added.data, changes.added.data + changes.added.count);
    x3d_delta_free(delta);
  }

  x3d_item_info info(uint32_t id) const {
    x3d_item_info out{};
    REQUIRE(x3d_session_item_info(session, id, &out) == X3D_OK);
    return out;
  }

  static constexpr uint32_t kNone = UINT32_MAX;
  // The first item of `kind`, or kNone.
  uint32_t first(x3d_item_kind kind) const {
    for (uint32_t id : items)
      if (info(id).kind == kind) return id;
    return kNone;
  }
};

const x3d_node *named(x3d_session *session, const char *def) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
  return node;
}

std::string nodeType(x3d_session *session, const x3d_node *node) {
  x3d_string type{};
  REQUIRE(x3d_session_node_type(session, node, &type) == X3D_OK);
  return {type.data, type.size};
}

} // namespace

TEST_CASE("C pick: USE shares handles, preserves slots and returns the nearest prefix") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform DEF='Far' translation='0 0 -1'>
      <Shape DEF='Face'><TriangleSet DEF='Mesh'>
        <Coordinate point='4 0 0, 5 0 0, 4 1 0, 0 0 0, 1 0 0, 0 1 0'/>
      </TriangleSet></Shape>
    </Transform>
    <Transform DEF='Near' translation='0 0 2'><Group/><Shape USE='Face'/></Transform>
  </Scene></X3D>)";
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interactive = 1;
  Session s(xml, &options);
  REQUIRE(s.items.size() == 2);
  const x3d_ray ray{{0.5f, 0.25f, 10}, {0, 0, -2}};
  size_t count = 99;
  REQUIRE(x3d_session_pick(s.session, nullptr, nullptr, 0, &count) == X3D_OK);
  CHECK(count == 0);
  REQUIRE(x3d_session_pick(s.session, &ray, nullptr, 0, &count) == X3D_OK);
  CHECK(count == 2);
  x3d_pick_hit hits[2]{};
  hits[1].distance = -1;
  REQUIRE(x3d_session_pick(s.session, &ray, hits, 1, &count) == X3D_OK);
  CHECK(count == 2);
  CHECK(hits[1].distance == -1);
  CHECK(hits[0].item_id == s.items[1]);
  CHECK(hits[0].distance == 8);

  x3d_pointer pointer{};
  pointer.present = 1;
  std::copy_n(ray.origin, 3, pointer.ray_origin);
  std::copy_n(ray.direction, 3, pointer.ray_direction);
  REQUIRE(x3d_session_set_pointer(s.session, &pointer) == X3D_OK);
  const x3d_ray miss{{8, 0, 10}, {0, 0, -1}};
  REQUIRE(x3d_session_pick(s.session, &miss, hits, 2, &count) == X3D_OK);
  CHECK(count == 0);
  REQUIRE(x3d_session_pick(s.session, nullptr, hits, 2, &count) == X3D_OK);
  REQUIRE(count == 2);
  x3d_pointer_target target{};
  REQUIRE(x3d_session_pointer_target(s.session, &target) == X3D_OK);
  CHECK(target.hit == 1);
  CHECK(target.point[2] == hits[0].point[2]);
  CHECK(hits[0].shape == hits[1].shape);
  CHECK(hits[0].item_id != hits[1].item_id);

  // Follow the exact same slots in an editor's copy of the document.
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
  x3d_doc_node *face = nullptr;
  REQUIRE(x3d_doc_find_def(doc, "Face", &face) == X3D_OK);
  for (size_t i = 0; i < count; ++i) {
    const auto &hit = hits[i];
    CHECK(hit.item_id == s.items[1 - i]);
    CHECK(hit.distance == (i ? 11 : 8));
    CHECK(hit.point[0] == 0.5f);
    CHECK(hit.point[1] == 0.25f);
    CHECK(hit.point[2] == (i ? -1 : 2));
    CHECK(hit.normal[2] == 1);
    CHECK(hit.triangle_index == 1);
    CHECK(hit.barycentric[0] == 0.25f);
    CHECK(hit.barycentric[1] == 0.5f);
    CHECK(hit.barycentric[2] == 0.25f);
    CHECK(hit.shape == named(s.session, "Face"));
    CHECK(hit.geometry == named(s.session, "Mesh"));
    REQUIRE(hit.path_count == 2);
    CHECK(hit.path[0].node == named(s.session, i ? "Far" : "Near"));
    CHECK(hit.path[1].node == hit.shape);
    x3d_doc_node *parent = nullptr;
    for (size_t j = 0; j < hit.path_count; ++j) {
      const auto &step = hit.path[j];
      CHECK(step.node == named(s.session, step.def.data));
      CHECK(step.index == 1 - i);
      CHECK(step.enters_inline == 0);
      CHECK(step.proto_name.size == 0);
      REQUIRE(x3d_doc_child(doc, parent, step.field.data, step.index, &parent) == X3D_OK);
    }
    CHECK(parent == face);
  }
  x3d_doc_free(doc);
  CHECK(x3d_session_pick(s.session, &ray, nullptr, 1, &count) == X3D_ERR_ARGUMENT);
  CHECK(count == 0);
  CHECK(x3d_session_pick(s.session, &ray, hits, 1, nullptr) == X3D_ERR_ARGUMENT);
  x3d_ray invalid{};
  CHECK(x3d_session_pick(s.session, &invalid, hits, 1, &count) == X3D_ERR_ARGUMENT);
  invalid.direction[0] = std::numeric_limits<float>::infinity();
  CHECK(x3d_session_pick(s.session, &invalid, hits, 1, &count) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C pick: a nearer bound can contain a farther surface") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape DEF='Far'><TriangleSet><Coordinate
      point='4 0 8, 5 0 8, 4 1 8, -1 -1 0, 1 -1 0, 0 1 0'/></TriangleSet></Shape>
    <Transform translation='0 0 4'><Shape DEF='Near'><Box/></Shape></Transform>
  </Scene></X3D>)");
  const x3d_ray ray{{0, 0, 10}, {0, 0, -1}};
  x3d_pick_hit hits[2]{};
  size_t count = 0;
  for (size_t capacity : {1u, 2u}) {
    REQUIRE(x3d_session_pick(s.session, &ray, hits, capacity, &count) == X3D_OK);
    REQUIRE(count == 2);
    CHECK(hits[0].shape == named(s.session, "Near"));
    CHECK(hits[0].distance == 5);
    REQUIRE(hits[0].path_count == 2);
    CHECK(nodeType(s.session, hits[0].path[0].node) == "Transform");
    CHECK(hits[0].path[0].def.size == 0);
  }
  CHECK(hits[1].shape == named(s.session, "Far"));
  CHECK(hits[1].distance == 10);
}

TEST_CASE("C pick: PROTO-local DEFs resolve to distinct nodes at equal distances") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Panel'><ProtoBody><Group>
      <Shape DEF='Local'><Box/></Shape>
    </Group></ProtoBody></ProtoDeclare>
    <Group DEF='Local'/>
    <ProtoInstance name='Panel' DEF='A'/>
    <ProtoInstance name='Panel' DEF='B'/>
  </Scene></X3D>)");
  const x3d_ray ray{{0, 0, 5}, {0, 0, -1}};
  x3d_pick_hit hits[2]{};
  size_t count = 0;
  REQUIRE(x3d_session_pick(s.session, &ray, hits, 2, &count) == X3D_OK);
  REQUIRE(count == 2);
  REQUIRE(s.items.size() == 2);
  CHECK(hits[0].shape != hits[1].shape);
  for (size_t i = 0; i < count; ++i) {
    const auto &hit = hits[i];
    CHECK(hit.item_id == s.items[i]);
    CHECK(hit.distance == 4);
    CHECK(hit.triangle_index == UINT32_MAX);
    CHECK(hit.barycentric[0] == 0);
    REQUIRE(hit.path_count == 2);
    const auto &primary = hit.path[0];
    CHECK(primary.node == named(s.session, i ? "B" : "A"));
    CHECK(std::string(primary.proto_name.data, primary.proto_name.size) == "Panel");
    CHECK(hit.path[1].node == hit.shape);
    CHECK(std::string(hit.path[1].def.data, hit.path[1].def.size) == "Local");
    CHECK(hit.shape != named(s.session, "Local"));
    CHECK(nodeType(s.session, hit.shape) == "Shape");
    CHECK(nodeType(s.session, hit.geometry) == "Box");
  }
}

TEST_CASE("C pick: the active LOD and view-facing Billboard match the feed") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint position='10 0 0'/><Viewpoint position='0 0 3'/>
    <LOD DEF='Levels' range='5'>
      <Shape DEF='Detail'><Box/></Shape>
      <Billboard DEF='Sign'><Shape DEF='Face'><TriangleSet>
        <Coordinate point='-1 -1 0, 1 -1 0, 0 1 0'/>
      </TriangleSet></Shape></Billboard>
    </LOD>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  const x3d_ray ray{{10, 0, 0}, {-1, 0, 0}};
  x3d_pick_hit hit{};
  size_t count = 0;
  REQUIRE(x3d_session_pick(s.session, &ray, &hit, 1, &count) == X3D_OK);
  REQUIRE(count == 1);
  CHECK(hit.item_id == s.items[0]);
  CHECK(hit.normal[0] == doctest::Approx(1));
  CHECK(hit.distance == doctest::Approx(10));
  REQUIRE(hit.path_count == 3);
  CHECK(hit.path[0].node == named(s.session, "Levels"));
  CHECK(hit.path[1].node == named(s.session, "Sign"));
  CHECK(hit.path[1].index == 1);
  CHECK(hit.path[2].node == hit.shape);
  CHECK(hit.shape == named(s.session, "Face"));

  REQUIRE(x3d_session_bind_viewpoint(s.session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
  REQUIRE(x3d_session_pick(s.session, &ray, &hit, 1, &count) == X3D_OK);
  REQUIRE(count == 1);
  CHECK(hit.shape == named(s.session, "Detail"));
  CHECK(hit.item_id == UINT32_MAX);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes) == X3D_OK);
  REQUIRE(changes.added.count == 1);
  REQUIRE(x3d_session_pick(s.session, &ray, &hit, 1, &count) == X3D_OK);
  REQUIRE(count == 1);
  CHECK(hit.item_id == changes.added.data[0]);
  CHECK(hit.distance == 9);
  REQUIRE(hit.path_count == 2);
  CHECK(hit.path[1].node == named(s.session, "Detail"));
  CHECK(hit.path[1].index == 0);
  x3d_delta_free(delta);
}

TEST_CASE("C feed: layers, viewports, LocalFog, clip planes and castShadow") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <LayerSet order='0 1 2' activeLayer='2'>
      <Layer>
        <Group>
          <LocalFog color='1 0 0' visibilityRange='5' fogType='EXPONENTIAL'/>
          <ClipPlane plane='0 1 0 -0.5'/>
          <Shape castShadow='false'><Box/></Shape>
        </Group>
      </Layer>
      <Layer pickable='false'>
        <Viewport containerField='viewport' clipBoundary='0.5 1 0 1'/>
        <Background skyColor='0 0 1'/>
        <NavigationInfo headlight='false'/>
        <Viewpoint position='0 0 20'/>
        <Shape><Sphere/></Shape>
      </Layer>
    </LayerSet>
    <Shape><Cone/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 3);
  std::map<int, x3d_item_info> byLayer;
  for (uint32_t id : s.items) byLayer[s.info(id).layer] = s.info(id);
  REQUIRE(byLayer.size() == 3);

  const auto &fogged = byLayer[1];
  CHECK(fogged.kind == X3D_ITEM_MESH);
  CHECK(fogged.role == X3D_ITEM_VISUAL);
  CHECK(fogged.cast_shadow == 0);
  CHECK(fogged.local_fog == 0);
  REQUIRE(fogged.clip_plane_count == 1);
  CHECK(fogged.clip_planes[1] == doctest::Approx(1));
  CHECK(fogged.clip_planes[3] == doctest::Approx(-0.5));
  CHECK(byLayer[0].local_fog == -1);
  CHECK(byLayer[0].clip_plane_count == 0);
  CHECK(byLayer[0].cast_shadow == 1);
  CHECK(byLayer[2].viewport[0] == doctest::Approx(0.5));
  CHECK(byLayer[2].viewport[1] == doctest::Approx(1));

  size_t fogs = 0;
  REQUIRE(x3d_session_local_fog_count(s.session, &fogs) == X3D_OK);
  REQUIRE(fogs == 1);
  x3d_local_fog_data fog{};
  REQUIRE(x3d_session_local_fog(s.session, 0, &fog) == X3D_OK);
  CHECK(fog.color[0] == 1);
  CHECK(fog.fog_type == X3D_FOG_EXPONENTIAL);
  CHECK(fog.visibility_range == doctest::Approx(5));
  CHECK(x3d_session_local_fog(s.session, 1, &fog) == X3D_ERR_NOT_FOUND);

  size_t layers = 0;
  REQUIRE(x3d_session_layer_count(s.session, &layers) == X3D_OK);
  REQUIRE(layers == 3);
  x3d_layer_data top{};
  REQUIRE(x3d_session_layer(s.session, 2, &top) == X3D_OK);
  CHECK(top.ordinal == 2);
  CHECK(top.active == 1);
  CHECK(top.pickable == 0);
  CHECK(top.headlight == 0);
  CHECK(top.viewport[0] == doctest::Approx(0.5));
  CHECK(top.camera.view[14] == doctest::Approx(-20));
  x3d_layer_data base{};
  REQUIRE(x3d_session_layer(s.session, 0, &base) == X3D_OK);
  CHECK(base.ordinal == 0);
  CHECK(base.active == 0);
  CHECK(base.headlight == 1);
  CHECK(x3d_session_layer(s.session, 3, &base) == X3D_ERR_NOT_FOUND);

  x3d_environment *env = nullptr;
  REQUIRE(x3d_session_layer_environment(s.session, 2, &env) == X3D_OK);
  x3d_environment_data envData{};
  REQUIRE(x3d_environment_view(env, &envData) == X3D_OK);
  CHECK(envData.has_background == 1);
  REQUIRE(envData.sky_color_count == 1);
  CHECK(envData.sky_color[2] == 1);
  CHECK(envData.headlight == 0);
  x3d_environment_free(env);
  REQUIRE(x3d_session_layer_environment(s.session, 1, &env) == X3D_OK);
  REQUIRE(x3d_environment_view(env, &envData) == X3D_OK);
  CHECK(envData.has_background == 0);
  x3d_environment_free(env);
}

TEST_CASE("C feed: a LayoutLayer's rectangle clips its items (36.4.3)") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <LayerSet order='0 1'>
      <LayoutLayer>
        <Layout containerField='layout' size='0.5 0.25' sizeUnits='"FRACTION"'
                align='"LEFT" "TOP"'/>
        <Shape><Rectangle2D/></Shape>
      </LayoutLayer>
    </LayerSet>
    <Shape><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  for (uint32_t id : s.items) {
    float clip[4] = {};
    REQUIRE(x3d_session_item_clip(s.session, id, clip) == X3D_OK);
    if (s.info(id).layer == 1) {
      CHECK(clip[0] == doctest::Approx(0));
      CHECK(clip[1] == doctest::Approx(0.5));
      CHECK(clip[2] == doctest::Approx(0.75));
      CHECK(clip[3] == doctest::Approx(1));
    } else {
      CHECK(clip[0] == 0);
      CHECK(clip[1] == 1);
      CHECK(clip[2] == 0);
      CHECK(clip[3] == 1);
    }
  }
  CHECK(x3d_session_item_clip(s.session, s.items[0], nullptr) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C feed: the surface size scales ScreenGroup content (36.4.4)") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint position='0 0 10'/>
    <ScreenGroup><Shape><Box size='10 10 10'/></Shape></ScreenGroup>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  const auto scale = [&] {
    float m[16] = {};
    REQUIRE(x3d_session_item_transform(s.session, s.items[0], m) == X3D_OK);
    return m[0];
  };
  const float before = scale();
  REQUIRE(before > 0);
  REQUIRE(x3d_session_set_surface(s.session, 1600, 1200, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes) == X3D_OK);
  CHECK(std::count(changes.updated_transform.data,
                   changes.updated_transform.data + changes.updated_transform.count,
                   s.items[0]) == 1);
  x3d_delta_free(delta);
  // One unit is one pixel: twice the pixels across the same view halves the unit.
  CHECK(scale() == doctest::Approx(before / 2));

  CHECK(x3d_session_set_surface(s.session, 0, 600, 0) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_surface(s.session, 800, 65537, 0) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_surface(s.session, 800, 600, -1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_surface(s.session, 800, 600, std::numeric_limits<float>::infinity()) ==
        X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_surface(nullptr, 800, 600, 0) == X3D_ERR_ARGUMENT);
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
  REQUIRE(x3d_projectors_get(projectors, 0, &p) == X3D_OK);
  CHECK(p.type == X3D_PROJECTOR_PERSPECTIVE);
  CHECK(p.intensity == doctest::Approx(0.75));
  CHECK(p.global == 0);
  CHECK(p.location[2] == doctest::Approx(5));
  CHECK(p.direction[2] == doctest::Approx(-1));
  CHECK(p.field_of_view == doctest::Approx(0.5));
  CHECK(p.aspect_ratio == doctest::Approx(2)); // the 2 x 1 image
  CHECK(p.view[14] == doctest::Approx(-5));
  x3d_texture_data texture{};
  REQUIRE(x3d_projectors_texture(projectors, 0, &texture) == X3D_OK);
  CHECK(texture.source == X3D_TEXTURE_PIXELS);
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
  REQUIRE(x3d_environment_lights_get(lights, 0, &e) == X3D_OK);
  CHECK(e.intensity == doctest::Approx(0.5));
  CHECK(e.global == 1);
  CHECK(e.layer == 0);
  CHECK(e.target == 0);
  REQUIRE(e.diffuse_coefficients != nullptr);
  CHECK(e.diffuse_coefficients[26] == 26);
  CHECK(e.has_diffuse_texture == 0);
  CHECK(e.has_specular_texture == 0);
  CHECK(e.environment_to_world[0] == doctest::Approx(1));
  CHECK(x3d_environment_lights_texture(lights, 0, 0, &texture) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_environment_lights_texture(lights, 0, 2, &texture) == X3D_ERR_ARGUMENT);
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
  REQUIRE(x3d_session_layer(s.session, 1, &first) == X3D_OK);
  REQUIRE(x3d_session_layer(s.session, 0, &second) == X3D_OK);
  REQUIRE(first.ordinal == 1);
  REQUIRE(second.ordinal == 2);

  x3d_rendered_texture_data rendered{};
  REQUIRE(x3d_session_rendered_texture(s.session, 0, &rendered) == X3D_OK);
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
    REQUIRE(x3d_environment_lights_get(lights.get(), i, &light) == X3D_OK);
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
        <Viewpoint position='0 0 7'/>
        <Background skyColor='0 1 0'/>
        <Shape><Box/></Shape>
      </RenderedTexture>
    </Material></Appearance><Box/></Shape>
  </Scene></X3D>)");
  size_t count = 0;
  REQUIRE(x3d_session_rendered_texture_count(s.session, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_rendered_texture_data t{};
  REQUIRE(x3d_session_rendered_texture(s.session, 0, &t) == X3D_OK);
  CHECK(t.width == 64);
  CHECK(t.height == 32);
  CHECK(t.color_depth == 3);
  CHECK(t.depth_map == 0);
  CHECK(t.render == 1);
  CHECK(t.camera.view[14] == doctest::Approx(-7));
  REQUIRE(t.url_count == 1);
  CHECK(std::string(t.urls[0].data, t.urls[0].size) == "capture.png");
  CHECK(t.target != 0);

  // The texture's scene items name it as their render target, and the
  // sampling material texture names the same target.
  int inScene = 0;
  for (uint32_t id : s.items) {
    uint64_t target = 0;
    REQUIRE(x3d_session_item_render_target(s.session, id, &target) == X3D_OK);
    if (target == t.target) ++inScene;
  }
  CHECK(inScene == 1);

  x3d_environment *env = nullptr;
  REQUIRE(x3d_session_rendered_texture_environment(s.session, 0, &env) == X3D_OK);
  x3d_environment_data data{};
  REQUIRE(x3d_environment_view(env, &data) == X3D_OK);
  CHECK(data.has_background == 1);
  REQUIRE(data.sky_color_count == 1);
  CHECK(data.sky_color[1] == 1);
  x3d_environment_free(env);
  CHECK(x3d_session_rendered_texture(s.session, 1, &t) == X3D_ERR_NOT_FOUND);
}

TEST_CASE("C feed: live particles and their mesh") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <ParticleSystem geometryType='QUAD' maxParticles='4' particleLifetime='10'
                    lifetimeVariation='0' particleSize='0.5 0.25' colorKey='0 10'>
      <PointEmitter containerField='emitter' speed='1' direction='0 1 0' mass='1'/>
      <Color containerField='color' color='1 0 0  0 0 1'/>
    </ParticleSystem>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_PARTICLES);
  REQUIRE(id != Session::kNone);
  for (int i = 1; i <= 30; ++i) REQUIRE(x3d_session_tick(s.session, i * 0.1) == X3D_OK);

  x3d_particles *particles = nullptr;
  REQUIRE(x3d_session_item_particles(s.session, id, &particles) == X3D_OK);
  x3d_particle_data p{};
  REQUIRE(x3d_particles_view(particles, &p) == X3D_OK);
  CHECK(p.type == X3D_PARTICLE_QUAD);
  REQUIRE(p.count > 0);
  CHECK(p.count <= 4);
  REQUIRE(p.positions != nullptr);
  REQUIRE(p.velocities != nullptr);
  CHECK(p.sizes[0] == doctest::Approx(0.5));
  CHECK(p.sizes[1] == doctest::Approx(0.25));
  CHECK(p.ages[0] > 0);
  CHECK(p.lifetimes[0] == doctest::Approx(10));
  CHECK(p.colors != nullptr);
  CHECK(p.texcoords == nullptr);
  const size_t count = p.count;
  x3d_particles_free(particles);

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_particle_mesh(s.session, id, nullptr, nullptr, &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m) == X3D_OK);
  CHECK(m.topology == X3D_TRIANGLES);
  CHECK(m.vertex_count == count * 6);
  x3d_mesh_free(mesh);

  // Not a particle item.
  Session plain("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>");
  CHECK(x3d_session_item_particles(plain.session, plain.items[0], &particles) ==
        X3D_ERR_ARGUMENT);
  CHECK(plain.info(plain.items[0]).kind == X3D_ITEM_MESH);
}

TEST_CASE("C feed: volume data, nested styles and textures") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <SegmentedVolumeData dimensions='2 3 4' segmentEnabled='true false'>
      <PixelTexture3D containerField='voxels' image='1 2 2 2 0 255 0 255 0 255 0 255'/>
      <ComposedVolumeStyle containerField='renderStyle'>
        <BoundaryEnhancementVolumeStyle containerField='renderStyle' opacityFactor='3'/>
        <EdgeEnhancementVolumeStyle containerField='renderStyle' edgeColor='1 0 0 1'/>
      </ComposedVolumeStyle>
      <ShadedVolumeStyle containerField='renderStyle' lighting='true'>
        <Material diffuseColor='0 1 0'/>
      </ShadedVolumeStyle>
    </SegmentedVolumeData>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_VOLUME);
  REQUIRE(id != Session::kNone);
  x3d_volume *volume = nullptr;
  REQUIRE(x3d_session_item_volume(s.session, id, &volume) == X3D_OK);
  x3d_volume_data v{};
  REQUIRE(x3d_volume_view(volume, &v) == X3D_OK);
  CHECK(v.kind == X3D_VOLUME_SEGMENTED);
  CHECK(v.dimensions[1] == doctest::Approx(3));
  REQUIRE(v.voxels >= 0);
  CHECK(v.segment_identifiers == -1);
  REQUIRE(v.segment_enabled_count == 2);
  CHECK(v.segment_enabled[0] == 1);
  CHECK(v.segment_enabled[1] == 0);
  REQUIRE(v.style_count == 2);
  REQUIRE(v.total_style_count == 4);

  x3d_texture_data voxels{};
  REQUIRE(x3d_volume_texture(volume, static_cast<size_t>(v.voxels), &voxels) == X3D_OK);
  CHECK(voxels.source == X3D_TEXTURE_3D);
  CHECK(voxels.depth == 2);

  x3d_volume_style_data composed{}, shaded{}, child{};
  REQUIRE(x3d_volume_style(volume, 0, &composed) == X3D_OK);
  CHECK(composed.kind == X3D_VOLUME_STYLE_COMPOSED);
  REQUIRE(composed.child_count == 2);
  REQUIRE(x3d_volume_style(volume, composed.first_child, &child) == X3D_OK);
  CHECK(child.kind == X3D_VOLUME_STYLE_BOUNDARY_ENHANCEMENT);
  CHECK(child.opacity_factor == doctest::Approx(3));
  REQUIRE(x3d_volume_style(volume, composed.first_child + 1, &child) == X3D_OK);
  CHECK(child.kind == X3D_VOLUME_STYLE_EDGE_ENHANCEMENT);
  CHECK(child.edge_color[0] == 1);
  REQUIRE(x3d_volume_style(volume, 1, &shaded) == X3D_OK);
  CHECK(shaded.kind == X3D_VOLUME_STYLE_SHADED);
  CHECK(shaded.lighting == 1);
  CHECK(shaded.has_material == 1);
  CHECK(shaded.diffuse[1] == 1);
  CHECK(shaded.child_count == 0);
  CHECK(x3d_volume_style(volume, 4, &child) == X3D_ERR_NOT_FOUND);
  x3d_volume_free(volume);
}

TEST_CASE("C feed: texture views carry the source channel count (41.2.2.2.2)") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <VolumeData dimensions='1 1 1'>
      <PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>
      <ToneMappedVolumeStyle containerField='renderStyle'>
        <PixelTexture3D containerField='surfaceNormals' image='4 1 1 1 0x80FF80FF'/>
      </ToneMappedVolumeStyle>
    </VolumeData>
    <VolumeData dimensions='1 1 1'>
      <ComposedTexture3D containerField='voxels'>
        <PixelTexture image='1 1 1 0x40'/><PixelTexture image='2 2 3 0xFF0000 0xFF0000 0xFF0000 0xFF0000'/>
      </ComposedTexture3D>
    </VolumeData>
    <Shape><Appearance><PixelTexture image='1 1 2 0x80FF'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_VOLUME);
  REQUIRE(id != Session::kNone);
  x3d_volume *volume = nullptr;
  REQUIRE(x3d_session_item_volume(s.session, id, &volume) == X3D_OK);
  x3d_volume_data v{};
  REQUIRE(x3d_volume_view(volume, &v) == X3D_OK);
  x3d_volume_style_data style{};
  REQUIRE(x3d_volume_style(volume, 0, &style) == X3D_OK);
  REQUIRE(style.surface_normals >= 0);
  x3d_texture_data voxels{}, normals{};
  REQUIRE(x3d_volume_texture(volume, static_cast<size_t>(v.voxels), &voxels) == X3D_OK);
  REQUIRE(x3d_volume_texture(volume, static_cast<size_t>(style.surface_normals), &normals) == X3D_OK);
  CHECK(voxels.components == 1);
  CHECK(normals.components == 4);
  x3d_volume_free(volume);

  // A ComposedTexture3D voxel texture arrives composed: the first slice's size,
  // later slices sampled to it, the largest component count.
  uint32_t composedId = Session::kNone;
  for (uint32_t item : s.items)
    if (item != id && s.info(item).kind == X3D_ITEM_VOLUME) composedId = item;
  REQUIRE(composedId != Session::kNone);
  REQUIRE(x3d_session_item_volume(s.session, composedId, &volume) == X3D_OK);
  REQUIRE(x3d_volume_view(volume, &v) == X3D_OK);
  REQUIRE(x3d_volume_texture(volume, static_cast<size_t>(v.voxels), &voxels) == X3D_OK);
  CHECK(voxels.stage_count == 2);
  REQUIRE(voxels.rgba != nullptr);
  CHECK(voxels.width == 1);
  CHECK(voxels.height == 1);
  CHECK(voxels.depth == 2);
  CHECK(voxels.components == 3);
  CHECK(voxels.rgba[0] == 0x40);
  CHECK(voxels.rgba[4] == 0xFF);
  CHECK(voxels.rgba[5] == 0);
  x3d_volume_free(volume);

  const uint32_t shape = s.first(X3D_ITEM_MESH);
  REQUIRE(shape != Session::kNone);
  x3d_material *material = nullptr;
  REQUIRE(x3d_session_item_material(s.session, shape, &material) == X3D_OK);
  x3d_texture_data image{};
  REQUIRE(x3d_material_texture(material, 0, &image) == X3D_OK);
  CHECK(image.source == X3D_TEXTURE_PIXELS);
  CHECK(image.components == 2);
  x3d_material_free(material);
}

TEST_CASE("C feed: Gaussian splat attributes") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <GaussianSplats positions='1 2 0  0 0 0' orientations='0 0 0 1  0 0 0 1'
                    scales='1 2 3  1 1 1' opacities='0.5 1'
                    sphericalHarmonicsDegree0Coef0='0.25 0.5 0.75  1 1 1'/>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_SPLATS);
  REQUIRE(id != Session::kNone);
  x3d_splats *splats = nullptr;
  REQUIRE(x3d_session_item_splats(s.session, id, &splats) == X3D_OK);
  x3d_splat_data d{};
  REQUIRE(x3d_splats_view(splats, &d) == X3D_OK);
  REQUIRE(d.count == 2);
  CHECK(d.sh_degree == 0);
  CHECK(d.opacities[0] == doctest::Approx(0.5));
  CHECK(d.scales[2] == doctest::Approx(3));
  CHECK(d.rotations[3] == doctest::Approx(1));
  CHECK(d.sh[1] == doctest::Approx(0.5));
  CHECK(d.linear_color == 0);
  x3d_splats_free(splats);

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m) == X3D_OK);
  CHECK(m.vertex_count == 2); // the centres
  x3d_mesh_free(mesh);
}

TEST_CASE("C feed: alpha mode and the alpha of per-vertex colours") {
  // One triangle per x position, so each item is told apart by its transform.
  auto shape = [](int x, const char *appearance, const char *color) {
    return "<Transform translation='" + std::to_string(x) + " 0 0'><Shape><Appearance " +
           appearance + "><Material transparency='0.5'/></Appearance>"
           "<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>" +
           color + "</IndexedFaceSet></Shape></Transform>";
  };
  Session s("<X3D profile='Full' version='4.0'><Scene>" + shape(0, "", "") +
            shape(10, "alphaMode='AUTO'", "<Color color='1 0 0 0 1 0 0 0 1'/>") +
            shape(20, "alphaMode='OPAQUE'",
                  "<ColorRGBA color='1 0 0 0.25 0 1 0 0.25 0 0 1 0.25'/>") +
            shape(30, "alphaMode='MASK' alphaCutoff='0.25'", "") +
            shape(40, "alphaMode='BLEND'", "") + "</Scene></X3D>");
  const x3d_alpha_mode modes[] = {X3D_ALPHA_AUTO, X3D_ALPHA_AUTO, X3D_ALPHA_OPAQUE,
                                  X3D_ALPHA_MASK, X3D_ALPHA_BLEND};
  int seen = 0;
  for (uint32_t id : s.items) {
    float world[16];
    REQUIRE(x3d_session_item_transform(s.session, id, world) == X3D_OK);
    const int which = static_cast<int>(world[12] / 10.0f + 0.5f);
    REQUIRE(which < 5);
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_material_data d{};
    REQUIRE(x3d_material_view(material, &d) == X3D_OK);
    CHECK(d.alpha_mode == modes[which]);
    CHECK(d.transparency == doctest::Approx(0.5));
    if (which == 3) CHECK(d.alpha_cutoff == doctest::Approx(0.25));
    x3d_material_free(material);

    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    x3d_mesh_data m{};
    REQUIRE(x3d_mesh_view(mesh, &m) == X3D_OK);
    // A Color node's fourth float is a filler; a ColorRGBA node's is the alpha.
    CHECK((m.colors != nullptr) == (which == 1 || which == 2));
    CHECK(m.color_alpha == (which == 2 ? 1 : 0));
    if (which == 1) CHECK(m.colors[3] == 1);
    if (which == 2) CHECK(m.colors[3] == doctest::Approx(0.25));
    x3d_mesh_free(mesh);
    ++seen;
  }
  CHECK(seen == 5);
}

TEST_CASE("C feed: collision proxies are opt-in") {
  const char *xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <RigidBodyCollection>
      <RigidBody containerField='bodies'>
        <CollidableShape containerField='geometry'><Shape containerField='shape'><Box/></Shape>
        </CollidableShape>
      </RigidBody>
    </RigidBodyCollection>
    <Shape><Sphere/></Shape>
  </Scene></X3D>)";
  Session plain(xml);
  REQUIRE(plain.items.size() == 1);
  CHECK(plain.info(plain.items[0]).role == X3D_ITEM_VISUAL);

  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.emit_collision_proxies = 1;
  Session proxies(xml, &options);
  REQUIRE(proxies.items.size() == 2);
  int proxyCount = 0;
  for (uint32_t id : proxies.items)
    if (proxies.info(id).role == X3D_ITEM_COLLISION_PROXY) ++proxyCount;
  CHECK(proxyCount == 1);

  // A caller built before emit_collision_proxies existed passes a shorter struct.
  x3d_session_options older{};
  older.struct_size = static_cast<uint32_t>(offsetof(x3d_session_options, emit_collision_proxies));
  older.emit_collision_proxies = 1; // past struct_size: ignored
  Session legacy(xml, &older);
  CHECK(legacy.items.size() == 1);
}

TEST_CASE("C feed: bboxDisplay includes hidden boxes in the selected layer") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <LayerSet order='2'>
      <Layer><Shape bboxDisplay='true'><Box/></Shape></Layer>
      <Layer>
        <Transform DEF='Bounded' visible='false' bboxDisplay='true'
                   translation='5 0 0' rotation='0 0 1 1.57079632679'>
          <Shape><Box size='2 4 6'/></Shape>
        </Transform>
        <Group visible='false' bboxDisplay='true' bboxSize='8 10 12' bboxCenter='1 2 3'/>
      </Layer>
    </LayerSet>
    <Shape bboxDisplay='true'><Box/></Shape>
  </Scene></X3D>)");
  CHECK(s.items.empty());
  const x3d_node *bounded = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "Bounded", &bounded) == X3D_OK);
  size_t boxes = 0;
  REQUIRE(x3d_session_bbox_display_count(s.session, &boxes) == X3D_OK);
  REQUIRE(boxes == 2);

  x3d_bbox_display_data box{};
  REQUIRE(x3d_session_bbox_display(s.session, 0, &box) == X3D_OK);
  CHECK(box.node == bounded);
  CHECK(box.layer == 2);
  CHECK(box.authored == 0);
  CHECK(box.world[1] == doctest::Approx(1));
  CHECK(box.world[12] == doctest::Approx(5));
  CHECK(box.size[0] == doctest::Approx(2));
  CHECK(box.size[1] == doctest::Approx(4));

  REQUIRE(x3d_session_bbox_display(s.session, 1, &box) == X3D_OK);
  CHECK(box.layer == 2);
  CHECK(box.authored == 1);
  CHECK(box.center[1] == doctest::Approx(2));
  CHECK(box.size[2] == doctest::Approx(12));
}

TEST_CASE("C feed: bboxDisplay boxes and radio PDU visuals") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Transform DEF='T' translation='5 0 0' bboxDisplay='true'>
      <Shape><Box size='2 4 6'/></Shape>
      <ReceiverPdu DEF='R' whichGeometry='0' bboxSize='1 1 1'/>
      <SignalPdu whichGeometry='-1'/>
    </Transform>
    <Group><Shape><Sphere/></Shape></Group>
  </Scene></X3D>)");
  const x3d_node *t = nullptr, *r = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "T", &t) == X3D_OK);
  REQUIRE(x3d_session_find_def(s.session, "R", &r) == X3D_OK);

  size_t boxes = 0;
  REQUIRE(x3d_session_bbox_display_count(s.session, &boxes) == X3D_OK);
  REQUIRE(boxes == 1);
  x3d_bbox_display_data box{};
  REQUIRE(x3d_session_bbox_display(s.session, 0, &box) == X3D_OK);
  CHECK(box.node == t);
  CHECK(box.world[12] == doctest::Approx(5));
  CHECK(box.size[2] == doctest::Approx(6));
  CHECK(box.authored == 0);
  CHECK(box.target == 0);
  CHECK(x3d_session_bbox_display(s.session, 1, &box) == X3D_ERR_NOT_FOUND);

  size_t pdus = 0;
  REQUIRE(x3d_session_pdu_visual_count(s.session, &pdus) == X3D_OK);
  REQUIRE(pdus == 1); // whichGeometry -1 is not listed
  x3d_pdu_visual_data pdu{};
  REQUIRE(x3d_session_pdu_visual(s.session, 0, &pdu) == X3D_OK);
  CHECK(pdu.node == r);
  CHECK(pdu.which_geometry == 0);
  CHECK(pdu.world[12] == doctest::Approx(5));
  CHECK(pdu.bbox_size[0] == doctest::Approx(1));
}

TEST_CASE("C feed: texture sampling, generated coordinates and 3D texture transforms") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <Material/>
      <PixelTexture image='1 1 3 0xFFFFFF'>
        <TextureProperties containerField='textureProperties' boundaryModeS='MIRRORED_REPEAT'
                           boundaryModeT='CLAMP_TO_BOUNDARY' borderColor='1 0 0 1'
                           magnificationFilter='NEAREST_PIXEL'
                           minificationFilter='AVG_PIXEL_AVG_MIPMAP' generateMipMaps='true'
                           anisotropicDegree='4' borderWidth='1' texturePriority='0.5'
                           textureCompression='NICEST'/>
      </PixelTexture>
      <TextureTransform scale='2 2'/>
    </Appearance>
    <IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <TextureCoordinateGenerator containerField='texCoord' mode='COORD_EYE'/>
    </IndexedFaceSet></Shape>
    <Transform translation='3 0 0'><Shape><Appearance>
      <PixelTexture3D image='1 1 1 1 255'/>
      <TextureTransform3D translation='1 -2 3' center='2 1 -1'
                          rotation='1 0 0 1.57079632679' scale='2 3 0.5'/>
    </Appearance><Box/></Shape></Transform>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  int checked = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material, 0, &t) == X3D_OK);
    if (t.source == X3D_TEXTURE_PIXELS) {
      CHECK(t.boundary_mode[0] == X3D_BOUNDARY_MIRRORED_REPEAT);
      CHECK(t.boundary_mode[1] == X3D_BOUNDARY_CLAMP_TO_BOUNDARY);
      CHECK(t.border_color[0] == 1);
      CHECK(t.mag_filter == X3D_MAG_NEAREST_PIXEL);
      CHECK(t.min_filter == X3D_MIN_AVG_PIXEL_AVG_MIPMAP);
      CHECK(t.generate_mipmaps == 1);
      CHECK(t.anisotropic_degree == doctest::Approx(4));
      CHECK(t.border_width == 1);
      CHECK(t.texture_priority == doctest::Approx(0.5));
      CHECK(t.texture_compression == X3D_TEXTURE_COMPRESSION_NICEST);
      CHECK(t.has_tex_coord_gen == 1);
      CHECK(t.tex_coord_gen_mode == X3D_TEXGEN_COORD_EYE);
      CHECK(t.generated_transform[0] == doctest::Approx(2));
      CHECK(t.texture3d_matrix[3] == 0);
      ++checked;
    } else if (t.source == X3D_TEXTURE_3D) {
      CHECK(t.has_tex_coord_gen == 0);
      // PixelTexture3D repeatS/T/R default FALSE (§33.4.3).
      CHECK(t.boundary_mode[0] == X3D_BOUNDARY_CLAMP_TO_EDGE);
      CHECK(t.mag_filter == X3D_MAG_DEFAULT);
      CHECK(t.repeat_r == 0);
      // Translation, then rotation, then non-uniform scale. These rows map
      // (1, 4, 2, 1) to (6, -13, 2.5, 1).
      constexpr std::array<float, 16> matrix{
          2, 0, 0, 4,  0, 0, -3, -7,  0, 0.5f, 0, 0.5f,  0, 0, 0, 1};
      for (std::size_t i = 0; i < matrix.size(); ++i)
        CHECK(t.texture3d_matrix[i] == doctest::Approx(matrix[i]));
      ++checked;
    }
    x3d_material_free(material);
  }
  CHECK(checked == 2);
}

TEST_CASE("C feed: PointSet sprite flag and texture transform") {
  for (bool sprite : {false, true}) {
    CAPTURE(sprite);
    const char *properties = sprite ? "<PointProperties/>" : "";
    Session s(std::string{R"(<X3D profile='Full' version='4.0'><Scene>
      <Shape><Appearance>)"} + properties + R"(
        <PixelTexture image='1 1 3 0xFFFFFF'/>
        <TextureTransform translation='0.25 -0.5' scale='2 3'/>
      </Appearance><PointSet><Coordinate point='0 0 0'/></PointSet></Shape>
    </Scene></X3D>)");
    REQUIRE(s.items.size() == 1);
    x3d_material *raw = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items.front(), &raw) == X3D_OK);
    const std::unique_ptr<x3d_material, decltype(&x3d_material_free)>
        material{raw, x3d_material_free};
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material.get(), &m) == X3D_OK);
    CHECK(m.point_sprite == sprite);

    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material.get(), 0, &t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_PIXELS);
    CHECK(t.has_tex_coord_gen == 0);
    constexpr std::array<float, 9> transform{2, 0, 0.5f, 0, 3, -1.5f, 0, 0, 1};
    constexpr std::array<float, 9> identity{1, 0, 0, 0, 1, 0, 0, 0, 1};
    const auto &expected = sprite ? transform : identity;
    CHECK(std::equal(expected.begin(), expected.end(), t.generated_transform));
  }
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
    REQUIRE(x3d_lights_get(lights.get(), i, &light) == X3D_OK);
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

TEST_CASE("C feed: 3D textures expose every texel format and the resolved sampler axes") {
  struct TexelCase {
    const char *image;
    std::array<uint8_t, 8> rgba;
  };
  const TexelCase cases[] = {
      {"1 1 1 2 0x20 0x70", {0x20, 0x20, 0x20, 0xff, 0x70, 0x70, 0x70, 0xff}},
      {"2 1 1 2 0x2040 0x7090", {0x20, 0x20, 0x20, 0x40, 0x70, 0x70, 0x70, 0x90}},
      {"3 1 1 2 0x102030 0x405060", {0x10, 0x20, 0x30, 0xff, 0x40, 0x50, 0x60, 0xff}},
      {"4 1 1 2 0x10203040 0xff000080", {0x10, 0x20, 0x30, 0x40, 0xff, 0x00, 0x00, 0x80}},
  };
  for (const auto &test : cases) {
    CAPTURE(test.image);
    Session s(std::string{R"(<X3D profile='Full' version='4.0'><Scene>
      <Shape><Appearance><PixelTexture3D repeatS='true' image=')"} + test.image + R"('>
        <TextureProperties boundaryModeS='CLAMP_TO_EDGE' boundaryModeT='CLAMP_TO_EDGE'
          boundaryModeR='MIRRORED_REPEAT'/>
      </PixelTexture3D></Appearance><Box/></Shape>
      </Scene></X3D>)");
    REQUIRE(s.items.size() == 1);
    x3d_material *raw = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items.front(), &raw) == X3D_OK);
    const std::unique_ptr<x3d_material, decltype(&x3d_material_free)>
        material{raw, x3d_material_free};
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material.get(), 0, &t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_3D);
    REQUIRE(t.width == 1);
    REQUIRE(t.height == 1);
    REQUIRE(t.depth == 2);
    REQUIRE(t.rgba != nullptr);
    CHECK(std::equal(test.rgba.begin(), test.rgba.end(), t.rgba));
    CHECK(t.boundary_mode[0] == X3D_BOUNDARY_CLAMP_TO_EDGE);
    CHECK(t.boundary_mode[1] == X3D_BOUNDARY_CLAMP_TO_EDGE);
    CHECK(t.boundary_mode[2] == X3D_BOUNDARY_MIRRORED_REPEAT);
    CHECK(t.repeat_r == 1);
  }
}

TEST_CASE("C feed: generated cube maps, cube texture transforms and 3D coordinates") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform translation='2 0 0'><Shape><Appearance>
      <GeneratedCubeMapTexture DEF='G' size='16' update='ALWAYS'/>
      <TextureTransform3D rotation='0 1 0 1.5707963'/>
    </Appearance><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <TextureCoordinate3D point='0 1 0  0 1 0  0 1 0'/>
    </IndexedFaceSet></Shape></Transform>
    <Transform translation='-2 0 0'><Shape><Appearance>
      <GeneratedCubeMapTexture USE='G'/>
    </Appearance><Box/></Shape></Transform>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  x3d_generated_cube_maps *maps = nullptr;
  REQUIRE(x3d_session_generated_cube_maps(s.session, &maps) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_generated_cube_maps_count(maps, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_generated_cube_map_data cube{};
  REQUIRE(x3d_generated_cube_maps_get(maps, 0, &cube) == X3D_OK);
  CHECK(cube.size == 16);
  CHECK(cube.render == 1);
  CHECK(std::string(cube.update) == "ALWAYS");
  CHECK(cube.user_count == 2);
  uint32_t users[2] = {};
  size_t userCount = 0;
  REQUIRE(x3d_generated_cube_maps_users(maps, 0, users, 2, &userCount) == X3D_OK);
  REQUIRE(userCount == 2);
  CHECK(users[0] < users[1]);
  // Drawn from the first user's local origin.
  float world[16] = {};
  REQUIRE(x3d_session_item_transform(s.session, users[0], world) == X3D_OK);
  CHECK(cube.origin[0] == doctest::Approx(world[12]));
  x3d_generated_cube_map_data past{};
  CHECK(x3d_generated_cube_maps_get(maps, 1, &past) == X3D_ERR_NOT_FOUND);
  x3d_generated_cube_maps_free(maps);

  int checked = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material, 0, &t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_GENERATED_CUBE);
    CHECK(t.target == cube.target);
    x3d_material_free(material);
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    const float *coords = nullptr;
    if (x3d_session_item_transform(s.session, id, world) == X3D_OK && world[12] > 0) {
      // The cube's TextureTransform3D reaches texture3d_matrix: +Z -> +X.
      CHECK(t.texture3d_matrix[2] == doctest::Approx(1).epsilon(1e-4));
      REQUIRE(x3d_mesh_texcoords3(mesh, &coords) == X3D_OK);
      CHECK(coords[1] == 1);
      ++checked;
    } else {
      CHECK(x3d_mesh_texcoords3(mesh, &coords) == X3D_ERR_NOT_FOUND);
      ++checked;
    }
    x3d_mesh_free(mesh);
  }
  CHECK(checked == 2);
}

TEST_CASE("C feed: material mapping selects indexed 3D texture coordinates") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><UnlitMaterial emissiveTextureMapping='volume'>
      <PixelTexture3D image='3 1 1 2 0xff0000 0x00ff00'/>
    </UnlitMaterial></Appearance>
    <IndexedFaceSet coordIndex='0 1 2 -1' texCoordIndex='2 0 1 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate mapping='surface' point='0 0  1 0  0 1'/>
        <TextureCoordinate4D mapping='volume' point='0 0 0 2  2 0 1 2  0 2 2 2'/>
        <TextureCoordinate3D mapping='other' point='0 0 0.25  1 0 0.25  0 1 0.25'/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  x3d_material *material = nullptr;
  REQUIRE(x3d_session_item_material(s.session, s.items.front(), &material) == X3D_OK);
  x3d_texture_data t{};
  REQUIRE(x3d_material_texture(material, 0, &t) == X3D_OK);
  CHECK(t.source == X3D_TEXTURE_3D);
  CHECK(t.texcoord_set == 1);
  x3d_material_free(material);

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, s.items.front(), &mesh) == X3D_OK);
  const float *coords = nullptr;
  CHECK(x3d_mesh_texcoords3(mesh, &coords) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_mesh_texcoord_set3(mesh, 0, &coords) == X3D_ERR_NOT_FOUND);
  REQUIRE(x3d_mesh_texcoord_set3(mesh, t.texcoord_set, &coords) == X3D_OK);
  CHECK(coords[2] == 1.0f);
  CHECK(coords[5] == 0.0f);
  CHECK(coords[8] == 0.5f);
  REQUIRE(x3d_mesh_texcoord_set3(mesh, 2, &coords) == X3D_OK);
  CHECK(coords[2] == 0.25f);
  CHECK(x3d_mesh_texcoord_set3(mesh, 3, &coords) == X3D_ERR_NOT_FOUND);
  x3d_mesh_free(mesh);
}

TEST_CASE("C feed: volume defaults and selected 2D fallback coordinates") {
  const std::string pixel = "<PixelTexture image='1 1 3 0xffffff'/>";
  const std::string volume = "<PixelTexture3D image='3 1 1 2 0xff0000 0x00ff00'/>";
  const auto boxDefault = [](const std::string &appearance) {
    Session s(("<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>" +
        appearance + "</Appearance><Box/></Shape></Scene></X3D>").c_str());
    REQUIRE(s.items.size() == 1);
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items.front(), &material) == X3D_OK);
    uint8_t flag = 2;
    REQUIRE(x3d_material_volume_box_default(material, &flag) == X3D_OK);
    x3d_material_free(material);
    return flag;
  };
  CHECK(boxDefault(volume) == 1);
  CHECK(boxDefault("<MultiTexture>" + volume + pixel + "</MultiTexture>") == 1);
  CHECK(boxDefault("<MultiTexture>" + pixel + volume + "</MultiTexture>") == 0);
  CHECK(boxDefault("<UnlitMaterial>" + volume + "</UnlitMaterial>") == 0);

  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <PhysicalMaterial baseTextureMapping='later' emissiveTextureMapping='later'>
        <PixelTexture containerField='baseTexture' image='1 1 3 0xffffff'/>
        <PixelTexture3D containerField='emissiveTexture' image='3 1 1 2 0xff0000 0x00ff00'/>
      </PhysicalMaterial>
      <TextureTransform translation='0.5 0'/>
    </Appearance><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate mapping='first' point='0.25 0  0.25 0  0.25 0'/>
        <TextureCoordinate mapping='later' point='0.75 0  0.75 0  0.75 0'/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  x3d_material *material = nullptr;
  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_material(s.session, s.items.front(), &material) == X3D_OK);
  REQUIRE(x3d_session_item_mesh(s.session, s.items.front(), &mesh) == X3D_OK);
  x3d_material_data m{};
  REQUIRE(x3d_material_view(material, &m) == X3D_OK);
  REQUIRE(m.texture_count == 2);
  for (size_t i = 0; i < m.texture_count; ++i) {
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material, i, &t) == X3D_OK);
    const float *coords = nullptr;
    CHECK(x3d_mesh_texcoord_set3(mesh, t.texcoord_set, &coords) == X3D_ERR_NOT_FOUND);
    REQUIRE(x3d_mesh_texcoord_set(mesh, t.texcoord_set, &coords) == X3D_OK);
    CAPTURE(t.source);
    CHECK(coords[0] == (t.source == X3D_TEXTURE_3D ? 0.75f : 1.25f));
  }
  x3d_mesh_free(mesh);
  x3d_material_free(material);
}

TEST_CASE("C feed: MultiTexture stages in a material, multi_mode and texcoord_set") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <MultiTexture mode='"MODULATE" "ADD"'>
        <ImageTexture url='"a.png"'/><ImageTexture url='"b.png"'/>
      </MultiTexture></Appearance>
      <IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>
        <TextureCoordinate point='0 0 1 0 0 1'/></IndexedFaceSet></Shape>
    <Shape><Appearance><ImageTexture url='"plain.png"'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  std::map<std::string, std::pair<std::string, uint32_t>> seen; // url -> (multi_mode, texcoord_set)
  for (uint32_t id : s.items) {
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    x3d_mesh_data md{};
    REQUIRE(x3d_mesh_view(mesh, &md) == X3D_OK);
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material, &m) == X3D_OK);
    for (size_t k = 0; k < m.texture_count; ++k) {
      x3d_texture_data t{};
      REQUIRE(x3d_material_texture(material, k, &t) == X3D_OK);
      CHECK(t.source != X3D_TEXTURE_MULTI); // a material's MultiTexture arrives as its stages
      REQUIRE(t.url_count == 1);
      // Every texture names a set the mesh has.
      const float *set = nullptr;
      CHECK(x3d_mesh_texcoord_set(mesh, t.texcoord_set, &set) == X3D_OK);
      seen[std::string(t.urls[0].data, t.urls[0].size)] = {t.multi_mode, t.texcoord_set};
    }
    x3d_material_free(material);
    x3d_mesh_free(mesh);
  }
  REQUIRE(seen.size() == 3);
  CHECK(seen["a.png"] == std::pair<std::string, uint32_t>{"MODULATE", 0});
  // The second stage has no second coordinate set, so it samples the last one.
  CHECK(seen["b.png"] == std::pair<std::string, uint32_t>{"ADD", 0});
  CHECK(seen["plain.png"] == std::pair<std::string, uint32_t>{"", 0});
}

TEST_CASE("C feed: a delta cut short by the walk budget says so") {
  // 10^7 distinct paths to an empty Group (each USE sits in its own wrapper, so
  // no two siblings repeat): the walk stops at its visit budget.
  std::string xml = "<X3D version='4.0'><Scene><Shape><Box/></Shape><Group DEF='G0'/>";
  for (int k = 1; k <= 7; ++k) {
    xml += "<Group DEF='G" + std::to_string(k) + "'>";
    for (int j = 0; j < 10; ++j) xml += "<Group><Group USE='G" + std::to_string(k - 1) + "'/></Group>";
    xml += "</Group>";
  }
  xml += "</Scene></X3D>";
  const std::string small = "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  for (const std::string *scene : {static_cast<const std::string *>(&xml), &small}) {
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_doc_load_memory(scene->data(), scene->size(), X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK); // a partial view is still X3D_OK
    uint8_t truncated = 7;
    REQUIRE(x3d_delta_truncated(delta, &truncated) == X3D_OK);
    CHECK(truncated == (scene == &xml ? 1 : 0));
    x3d_delta_free(delta);
    x3d_session_destroy(session);
  }
  uint8_t out = 0;
  CHECK(x3d_delta_truncated(nullptr, &out) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C feed: LineProperties, PointProperties and FillProperties") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <LineProperties linetype='2' linewidthScaleFactor='3'/>
      <PointProperties pointSizeScaleFactor='4' pointSizeMinValue='2' pointSizeMaxValue='8'
                       attenuation='1 0.5 0'/>
      <FillProperties filled='false' hatched='true' hatchColor='0 1 0' hatchStyle='3'/>
    </Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  x3d_material *material = nullptr;
  REQUIRE(x3d_session_item_material(s.session, s.items[0], &material) == X3D_OK);
  x3d_material_data m{};
  REQUIRE(x3d_material_view(material, &m) == X3D_OK);
  CHECK(m.line_applied == 1);
  CHECK(m.line_type == 2);
  CHECK(m.linewidth_scale == doctest::Approx(3));
  CHECK(m.point_size_scale == doctest::Approx(4));
  CHECK(m.point_size_min == doctest::Approx(2));
  CHECK(m.point_size_max == doctest::Approx(8));
  CHECK(m.point_attenuation[1] == doctest::Approx(0.5));
  CHECK(m.filled == 0);
  CHECK(m.hatched == 1);
  CHECK(m.hatch_color[1] == 1);
  CHECK(m.hatch_style == 3);
  x3d_material_free(material);
}

TEST_CASE("C feed: AcousticProperties on the material") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <AcousticProperties absorption='0.25' diffuse='0.5' refraction='0.125' specular='0.75'
                          description='brick'/>
    </Appearance><Box/></Shape>
    <Shape><Appearance><Material/></Appearance><Sphere/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  int found = 0, absent = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_acoustic_data a{};
    const x3d_status status = x3d_material_acoustic(material, &a);
    if (status == X3D_OK) {
      ++found;
      CHECK(a.enabled == 1);
      CHECK(a.absorption == doctest::Approx(0.25));
      CHECK(a.diffuse == doctest::Approx(0.5));
      CHECK(a.refraction == doctest::Approx(0.125));
      CHECK(a.specular == doctest::Approx(0.75));
      CHECK(std::string(a.description) == "brick");
    } else {
      ++absent;
      CHECK(status == X3D_ERR_NOT_FOUND);
    }
    x3d_material_free(material);
  }
  CHECK(found == 1);
  CHECK(absent == 1);
  x3d_acoustic_data a{};
  CHECK(x3d_material_acoustic(nullptr, &a) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C feed: a MovieTexture autoRefresh changes refresh_generation") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><MovieTexture url='"clip.mp4"' autoRefresh='1'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  const auto generation = [&] {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items[0], &material) == X3D_OK);
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material, 0, &t) == X3D_OK);
    const uint64_t out = t.refresh_generation;
    x3d_material_free(material);
    return out;
  };
  CHECK(generation() == 0);
  REQUIRE(x3d_session_tick(s.session, 1.0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, &delta) == X3D_OK);
  x3d_delta_free(delta);
  CHECK(generation() == 1);
}

namespace {

const char *kShaderVert = "void main(){ gl_Position = vec4(0.0); }";
const char *kShaderFrag = "uniform vec3 uColor; void main(){ gl_FragColor = vec4(uColor, 1.0); }";

std::string shaderField(const x3d_string &s) { return std::string(s.data, s.size); }

x3d_resource_status fetchShader(void *, const char *url, x3d_resource_kind kind,
                                const uint8_t **data, size_t *size) {
  const std::string text(url);
  if (kind != X3D_RESOURCE_SHADER || text.size() < 9 ||
      text.compare(text.size() - 9, 9, "frag.glsl") != 0)
    return X3D_RESOURCE_FAILED;
  *data = reinterpret_cast<const uint8_t *>(kShaderFrag);
  *size = std::strlen(kShaderFrag);
  return X3D_RESOURCE_READY;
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
    REQUIRE(x3d_shader_view(shader, &d) == X3D_OK);
    CHECK(std::string(d.language) == "GLSL");
    REQUIRE(d.stage_count == 2);
    x3d_shader_stage_data st{};
    REQUIRE(x3d_shader_stage_get(shader, 0, &st) == X3D_OK);
    CHECK(st.stage == X3D_SHADER_VERTEX);
    CHECK(shaderField(st.source) == kShaderVert);
    CHECK(std::string(st.entry_point) == "main");
    REQUIRE(x3d_shader_stage_get(shader, 1, &st) == X3D_OK);
    CHECK(st.stage == X3D_SHADER_FRAGMENT);
    CHECK(shaderField(st.source) == kShaderFrag); // fetched through the resource handler
    CHECK(x3d_shader_stage_get(shader, 2, &st) == X3D_ERR_NOT_FOUND);

    std::map<std::string, x3d_shader_field_data> fields;
    std::map<std::string, size_t> index;
    for (size_t k = 0; k < d.field_count; ++k) {
      x3d_shader_field_data f{};
      REQUIRE(x3d_shader_field(shader, k, &f) == X3D_OK);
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
    REQUIRE(x3d_shader_field_texture(shader, index["uLayers"], 0, &t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_URL);
    REQUIRE(t.url_count == 1);
    CHECK(shaderField(t.urls[0]) == "a.png");
    REQUIRE(x3d_shader_field_texture(shader, index["uLayers"], 1, &t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_PIXELS);
    CHECK(t.width == 1);
    CHECK(x3d_shader_field_texture(shader, index["uLayers"], 2, &t) == X3D_ERR_NOT_FOUND);
    CHECK(x3d_shader_field_texture_stage(shader, index["uLayers"], 0, 0, &t) ==
          X3D_ERR_NOT_FOUND);
    CHECK(x3d_shader_field(shader, d.field_count, &fields["x"]) == X3D_ERR_NOT_FOUND);
    x3d_shader_free(shader);
  }
  CHECK(withShader == 1);
  x3d_shader_data d{};
  CHECK(x3d_shader_view(nullptr, &d) == X3D_ERR_ARGUMENT);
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
  if (x3d_shader_view(shader, &d) != X3D_OK) return 0;
  x3d_shader_field_data f{};
  // The shader carrying a uReject field fails to "compile".
  for (size_t k = 0; k < d.field_count; ++k)
    if (x3d_shader_field(shader, k, &f) == X3D_OK && std::string(f.name) == "uReject") {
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
  REQUIRE(x3d_shader_field(shader, 0, &f) == X3D_OK);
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
    if (stage->stage != X3D_SHADER_FRAGMENT) return 1;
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
    REQUIRE(x3d_shader_stage_get(shader, 1, &stage) == X3D_OK);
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

  Trace legacyTrace;
  options.struct_size = offsetof(x3d_session_options, shader_stage_compiler);
  options.shader_user = &legacyTrace;
  options.shader_stage_user = &legacyTrace;
  Session legacy(xml, &options);
  CHECK(legacyTrace.fragments.empty());
  CHECK(legacyTrace.links == 1);
}

TEST_CASE("C feed: vertex attributes and FogCoordinate depths on the mesh") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/></Appearance>
      <TriangleSet>
        <Coordinate point='0 0 0 1 0 0 0 1 0'/>
        <FloatVertexAttribute name='aWeight' numComponents='2' value='1 2 3 4 5 6'/>
        <Matrix3VertexAttribute name='aFrame'
          value='1 0 0 0 1 0 0 0 1  2 0 0 0 2 0 0 0 2  3 0 0 0 3 0 0 0 3'/>
        <FogCoordinate depth='0 0.5 1'/>
      </TriangleSet></Shape>
    <Shape><Appearance><Material/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  int attributed = 0;
  for (uint32_t id : s.items) {
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    x3d_mesh_data md{};
    REQUIRE(x3d_mesh_view(mesh, &md) == X3D_OK);
    x3d_vertex_attribute_data a{};
    if (md.vertex_attribute_count == 0) {
      CHECK(md.fog_depths == nullptr);
      CHECK(x3d_mesh_vertex_attribute(mesh, 0, &a) == X3D_ERR_NOT_FOUND);
      x3d_mesh_free(mesh);
      continue;
    }
    ++attributed;
    REQUIRE(md.vertex_count == 3);
    REQUIRE(md.vertex_attribute_count == 2);
    REQUIRE(x3d_mesh_vertex_attribute(mesh, 0, &a) == X3D_OK);
    CHECK(std::string(a.name) == "aWeight");
    REQUIRE(a.components == 2);
    CHECK(std::vector<float>(a.values, a.values + 6) == std::vector<float>{1, 2, 3, 4, 5, 6});
    REQUIRE(x3d_mesh_vertex_attribute(mesh, 1, &a) == X3D_OK);
    CHECK(std::string(a.name) == "aFrame");
    REQUIRE(a.components == 9);
    CHECK(a.values[9] == 2.0f);
    CHECK(a.values[26] == 3.0f);
    REQUIRE(md.fog_depths != nullptr);
    CHECK(md.fog_depths[0] == 0.0f);
    CHECK(md.fog_depths[1] == doctest::Approx(0.5));
    CHECK(md.fog_depths[2] == 1.0f);
    x3d_mesh_free(mesh);
  }
  CHECK(attributed == 1);
}

TEST_CASE("C feed: MultiTexture source, function, color and alpha per stage") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <MultiTexture mode='"MODULATE" "BLENDFACTORALPHA"' source='"" "FACTOR"'
                    function='"COMPLEMENT" ""' color='0.5 0.25 1' alpha='0.75'>
        <ImageTexture url='"a.png"'/><ImageTexture url='"b.png"'/>
      </MultiTexture></Appearance><Box/></Shape>
    <Shape><Appearance><ImageTexture url='"plain.png"'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  std::map<std::string, x3d_texture_data> seen;
  std::vector<x3d_material *> keep;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    keep.push_back(material);
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material, &m) == X3D_OK);
    for (size_t k = 0; k < m.texture_count; ++k) {
      x3d_texture_data t{};
      REQUIRE(x3d_material_texture(material, k, &t) == X3D_OK);
      seen[std::string(t.urls[0].data, t.urls[0].size)] = t;
    }
  }
  REQUIRE(seen.size() == 3);
  CHECK(std::string(seen["a.png"].multi_function) == "COMPLEMENT");
  CHECK(std::string(seen["a.png"].multi_source).empty());
  CHECK(std::string(seen["b.png"].multi_source) == "FACTOR");
  CHECK(std::string(seen["b.png"].multi_mode) == "BLENDFACTORALPHA");
  CHECK(seen["b.png"].multi_color[1] == doctest::Approx(0.25));
  CHECK(seen["b.png"].multi_alpha == doctest::Approx(0.75));
  CHECK(std::string(seen["plain.png"].multi_source).empty());
  CHECK(std::string(seen["plain.png"].multi_function).empty());
  CHECK(seen["plain.png"].multi_color[0] == 1.0f);
  CHECK(seen["plain.png"].multi_alpha == 1.0f);
  for (auto *material : keep) x3d_material_free(material);
}

TEST_CASE("C feed: back_material_constraint_met compares the back material's model") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/><PhysicalMaterial containerField='backMaterial'/>
      </Appearance><Box/></Shape>
    <Shape><Appearance><Material/></Appearance><Sphere/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  int met = 0, unmet = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material, &m) == X3D_OK);
    (m.back_material_constraint_met ? met : unmet) += 1;
    CHECK(m.back_material_constraint_met == (m.has_back_material ? 0 : 1));
    x3d_material_free(material);
  }
  CHECK(met == 1);
  CHECK(unmet == 1);
}

namespace {
struct GlyphHost {
  int calls = 0;
  bool pending = false;
  std::string family, style, language;
  const x3d_session *session = nullptr; // probed for re-entry once set
  x3d_status reentry = X3D_OK;
};

x3d_glyph_status hostGlyph(void *user, const x3d_glyph_request *request, x3d_glyph_metrics *out) {
  auto &host = *static_cast<GlyphHost *>(user);
  ++host.calls;
  host.family = request->family;
  host.style = request->style;
  host.language = request->language;
  if (host.session) {
    size_t count = 0;
    host.reentry = x3d_session_item_count(host.session, &count);
  }
  if (host.pending) return X3D_GLYPH_PENDING;
  // Glyph cell n of a 16-wide atlas row.
  const float n = static_cast<float>(request->codepoint % 16);
  out->advance_em = 0.5f;
  out->has_atlas_uv = 1;
  out->u0 = n / 16;
  out->u1 = (n + 1) / 16;
  out->v0 = 0;
  out->v1 = 1;
  out->atlas = 7;
  return X3D_GLYPH_READY;
}
} // namespace

TEST_CASE("C feed: a host glyph handler gives Text metrics and atlas texcoords") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/></Appearance>
      <Text string='"AB"'><FontStyle family='"SANS"' style='BOLD' language='en'/></Text></Shape>
  </Scene></X3D>)";
  GlyphHost host;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.glyph_handler = hostGlyph;
  options.glyph_user = &host;
  Session s(xml, &options);
  REQUIRE(s.items.size() == 1);
  CHECK(host.calls > 0);
  CHECK(host.family == "SANS");
  CHECK(host.style == "BOLD");
  CHECK(host.language == "en");

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, s.items[0], &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m) == X3D_OK);
  CHECK(m.glyph_mesh == 1);
  REQUIRE(m.vertex_count == 8); // two quads
  REQUIRE(m.texcoords != nullptr);
  float maxX = 0, maxU = 0;
  for (size_t i = 0; i < m.vertex_count; ++i) {
    maxX = std::max(maxX, m.positions[3 * i]);
    maxU = std::max(maxU, m.texcoords[2 * i]);
  }
  CHECK(maxX == doctest::Approx(1.0f)); // two 0.5 em advances at size 1
  CHECK(maxU == doctest::Approx(3.0f / 16)); // 'B' is U+0042, cell 2
  REQUIRE(m.texcoord_set_count == 1);
  const float *appearance = nullptr;
  REQUIRE(x3d_mesh_texcoord_set(mesh, 0, &appearance) == X3D_OK);
  REQUIRE(appearance != nullptr);
  for (size_t i = 0; i < m.vertex_count; ++i) {
    CHECK(appearance[2 * i] == doctest::Approx(m.positions[3 * i]));
    CHECK(appearance[2 * i + 1] == doctest::Approx(m.positions[3 * i + 1]));
  }
  uint64_t atlas = 0, revision = 9;
  REQUIRE(x3d_mesh_glyph_atlas(mesh, &atlas, &revision) == X3D_OK);
  CHECK(atlas == 7);
  CHECK(revision == 0);
  x3d_mesh_free(mesh);

  // New glyph data in atlas 7 refreshes the Text without a tick.
  REQUIRE(x3d_session_invalidate_glyphs(s.session, 7) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes) == X3D_OK);
  REQUIRE(changes.updated_geometry.count == 1);
  CHECK(changes.updated_geometry.data[0] == s.items[0]);
  x3d_delta_free(delta);
  REQUIRE(x3d_session_item_mesh(s.session, s.items[0], &mesh) == X3D_OK);
  REQUIRE(x3d_mesh_glyph_atlas(mesh, &atlas, &revision) == X3D_OK);
  CHECK(revision == 1);
  x3d_mesh_free(mesh);

  // Session calls from the handler are refused.
  host.session = s.session;
  REQUIRE(x3d_session_invalidate_glyphs(s.session, 7) == X3D_OK);
  REQUIRE(x3d_session_delta(s.session, &delta) == X3D_OK);
  x3d_delta_free(delta);
  CHECK(host.reentry == X3D_ERR_BUSY);
  host.session = nullptr;
}

TEST_CASE("C feed: pending glyphs have no quads, and no handler keeps the monospace stub") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Text string='"AB"'/></Shape></Scene></X3D>)";
  GlyphHost host;
  host.pending = true;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.glyph_handler = hostGlyph;
  options.glyph_user = &host;
  {
    Session s(xml, &options);
    CHECK(host.calls > 0);
    CHECK(s.items.empty());
  }
  Session plain(xml);
  REQUIRE(plain.items.size() == 1);
  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(plain.session, plain.items[0], &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m) == X3D_OK);
  CHECK(m.glyph_mesh == 1);
  uint64_t atlas = 0, revision = 0;
  CHECK(x3d_mesh_glyph_atlas(mesh, &atlas, &revision) == X3D_ERR_NOT_FOUND);
  x3d_mesh_free(mesh);
}
