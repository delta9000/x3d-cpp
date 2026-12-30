#include "c_api_feed_test_detail.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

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

using namespace c_api_test;
using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_pick");

TEST_CASE("C pixel picks and pivot pans share the registered stereo views") {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  Session scene(R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint/><Shape DEF='Target'><Box/></Shape>
  </Scene></X3D>)", &options);
  auto *s = scene.session;
  // Reversed infinite Z. At depth ten the walls span [-7,3] and [-3,7].
  const float walls[] = {2,0,0,0, 0,2,0,0, -.3f,0,0,-1, 4,0,1,10,
                         2,0,0,0, 0,2,0,0,  .3f,0,0,-1, -4,0,1,10};
  auto views = viewsOf(walls, 2, X3D_CLIP_ZERO_TO_ONE, nullptr, 400, 300);
  views[1].width = 800;
  views[1].height = 600;
  REQUIRE(setViews(s, views) == X3D_OK);
  REQUIRE(x3d_session_tick(s, .01) == X3D_OK);
  size_t count = 0;
  x3d_pick_hit hit{};
  for (uint32_t i : {0u, 1u}) {
    const float x = i ? 240.f : 280.f, y = i ? 300.f : 150.f;
    REQUIRE(pickPixel(s, i, x, y, nullptr, 0, &count) == X3D_OK);
    CHECK(count == 1);
    REQUIRE(pickPixel(s, i, x, y, &hit, 1, &count) == X3D_OK);
    REQUIRE(count == 1);
    CHECK(hit.shape == named(s, "Target"));
    CHECK(hit.point[2] == doctest::Approx(1));
    REQUIRE(pickPixel(s, i, x, 0, &hit, 1, &count) == X3D_OK);
    CHECK(count == 0);
  }
  CHECK(pickPixel(s, 2, 0, 0, nullptr, 0, &count) == X3D_ERR_ARGUMENT);
  CHECK(pickPixel(s, 0, std::numeric_limits<float>::infinity(), 0, nullptr, 0, &count) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_nav_pan(s, .1f, .1f) == X3D_OK);
  REQUIRE(x3d_session_tick(s, .02) == X3D_OK);
  scene.snapshot();
  x3d_camera_data camera{};
  REQUIRE(x3d_session_camera(s, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[12] == doctest::Approx(1.4));
  CHECK(camera.view[13] == doctest::Approx(1));
}

TEST_CASE("C viewAll frames the box against both outer wall edges") {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  Session scene(R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint/><Shape><Box/></Shape>
  </Scene></X3D>)", &options);
  auto *s = scene.session;
  const float walls[] = {4,0,0,0, 0,1,0,0, -1,0,-1,-1, 10,0,8,10,
                         4,0,0,0, 0,1,0,0,  1,0,-1,-1, -10,0,8,10};
  REQUIRE(setViews(s, viewsOf(walls, 2)) == X3D_OK);
  REQUIRE(x3d_session_nav_view_all(s) == X3D_OK);
  REQUIRE(x3d_session_tick(s, .01) == X3D_OK);
  scene.snapshot();
  x3d_camera_data camera{};
  REQUIRE(x3d_session_camera(s, &camera, sizeof camera) == X3D_OK);
  // The outer slopes are +/-0.5 and the box's bounding radius is sqrt(3).
  CHECK(camera.view[14] == doctest::Approx(-std::sqrt(15.f)));
}

TEST_CASE("C pixel picks stop at a finite GL far plane without clipping explicit rays") {
  Session scene("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>");
  auto *s = scene.session;
  const float wall[] = {1,0,0,0, 0,1,0,0, 0,0,-1,0, 0,0,8,1};
  const x3d_view_eye eye{{0,0,10}, {0,1,0}};
  REQUIRE(setViews(s, viewsOf(wall, 1, X3D_CLIP_GL, &eye)) == X3D_OK);
  size_t count = 0;
  REQUIRE(pickPixel(s, 0, 400, 300, nullptr, 0, &count) == X3D_OK);
  CHECK(count == 0);
  const x3d_ray ray{{0,0,9}, {0,0,-1}};
  REQUIRE(pick(s, &ray, nullptr, 0, &count, 0) == X3D_OK);
  CHECK(count == 1);
}

TEST_CASE("C API indexed view round trip shares one live feed with picks") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Billboard><LOD range='5'>
      <Shape DEF='Near'><Box/></Shape>
      <Shape DEF='Far'><Sphere/></Shape>
    </LOD></Billboard>
  </Scene></X3D>)");
  const float matrices[] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1,
                            1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
  x3d_view_eye eyes[] = {{{0,0,4}, {0,1,0}}, {{6,0,0}, {0,1,0}}};
  auto *session = s.session;
  REQUIRE(setViews(session, viewsOf(matrices, 2, X3D_CLIP_GL, eyes)) == X3D_OK);
  eyes[0].position[2] = std::numeric_limits<float>::infinity();
  CHECK(setViews(session, viewsOf(matrices, 2, X3D_CLIP_GL, eyes)) == X3D_ERR_ARGUMENT);
  CHECK(setViews(session, std::vector<x3d_view>(17, viewsOf(matrices, 1)[0])) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  x3d_delta *delta = nullptr;
  const x3d_ray ray{{0,0,10}, {0,0,-1}};
  x3d_pick_hit hit{};
  size_t count = 0;
  for (uint32_t i = 0; i < 2; ++i) {
    REQUIRE((i ? x3d_session_delta(session, i, &delta)
               : x3d_session_snapshot(session, i, &delta)) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
    REQUIRE(changes.added.count == 1);
    CHECK(changes.removed.count == i);
    const auto id = changes.added.data[0];
    x3d_delta_free(delta);
    delta = nullptr;
    CHECK(x3d_session_snapshot(session, 2, &delta) == X3D_ERR_ARGUMENT);
    CHECK(delta == nullptr);
    float world[16];
    REQUIRE(x3d_session_item_transform(session, id, world) == X3D_OK);
    CHECK(world[i ? 8 : 10] == doctest::Approx(1));
    REQUIRE(pick(session, &ray, &hit, 1, &count, i) == X3D_OK);
    REQUIRE(count == 1);
    CHECK(hit.shape == named(session, i ? "Far" : "Near"));
    CHECK(hit.item_id == id);
  }
  REQUIRE(setViews(session, {}) == X3D_OK);
  CHECK(pick(session, &ray, &hit, 1, &count, 0) == X3D_ERR_ARGUMENT);
  CHECK(count == 0);
  CHECK(x3d_session_delta(session, 0, &delta) == X3D_ERR_ARGUMENT);
  s.snapshot();
  REQUIRE(pick(session, &ray, &hit, 1, &count) == X3D_OK);
  CHECK(hit.shape == named(session, "Far"));
}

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
  options.interaction = X3D_INTERACTION_ALL;
  Session s(xml, &options);
  REQUIRE(s.items.size() == 2);
  const x3d_ray ray{{0.5f, 0.25f, 10}, {0, 0, -2}};
  size_t count = 99;
  REQUIRE(pick(s.session, nullptr, nullptr, 0, &count) == X3D_OK);
  CHECK(count == 0);
  REQUIRE(pick(s.session, &ray, nullptr, 0, &count) == X3D_OK);
  CHECK(count == 2);
  x3d_pick_hit hits[2]{};
  hits[1].distance = -1;
  REQUIRE(pick(s.session, &ray, hits, 1, &count) == X3D_OK);
  CHECK(count == 2);
  CHECK(hits[1].distance == -1);
  CHECK(hits[0].item_id == s.items[1]);
  CHECK(hits[0].distance == 8);

  x3d_pointer pointer{};
    pointer.struct_size = sizeof pointer;
  pointer.present = 1;
  std::copy_n(ray.origin, 3, pointer.ray_origin);
  std::copy_n(ray.direction, 3, pointer.ray_direction);
  REQUIRE(x3d_session_set_pointer(s.session, &pointer) == X3D_OK);
  const x3d_ray miss{{8, 0, 10}, {0, 0, -1}};
  REQUIRE(pick(s.session, &miss, hits, 2, &count) == X3D_OK);
  CHECK(count == 0);
  REQUIRE(pick(s.session, nullptr, hits, 2, &count) == X3D_OK);
  REQUIRE(count == 2);
  x3d_pointer_target target{};
  REQUIRE(x3d_session_pointer_target(s.session, &target, sizeof target) == X3D_OK);
  CHECK(target.hit == 1);
  CHECK(target.point[2] == hits[0].point[2]);
  CHECK(hits[0].shape == hits[1].shape);
  CHECK(hits[0].item_id != hits[1].item_id);

  // Follow the exact same slots in an editor's copy of the document.
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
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
      REQUIRE(x3d_doc_child_at(doc, parent, step.field.data, step.index, &parent) == X3D_OK);
    }
    CHECK(parent == face);
  }
  x3d_doc_free(doc);
  CHECK(pick(s.session, &ray, nullptr, 1, &count) == X3D_ERR_ARGUMENT);
  CHECK(count == 0);
  CHECK(pick(s.session, &ray, hits, 1, nullptr) == X3D_ERR_ARGUMENT);
  x3d_ray invalid{};
  CHECK(pick(s.session, &invalid, hits, 1, &count) == X3D_ERR_ARGUMENT);
  invalid.direction[0] = std::numeric_limits<float>::infinity();
  CHECK(pick(s.session, &invalid, hits, 1, &count) == X3D_ERR_ARGUMENT);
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
    REQUIRE(pick(s.session, &ray, hits, capacity, &count) == X3D_OK);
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
  REQUIRE(pick(s.session, &ray, hits, 2, &count) == X3D_OK);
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
  REQUIRE(pick(s.session, &ray, &hit, 1, &count) == X3D_OK);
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
  REQUIRE(pick(s.session, &ray, &hit, 1, &count) == X3D_OK);
  REQUIRE(count == 1);
  CHECK(hit.shape == named(s.session, "Detail"));
  CHECK(hit.item_id == UINT32_MAX);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  REQUIRE(changes.added.count == 1);
  REQUIRE(pick(s.session, &ray, &hit, 1, &count) == X3D_OK);
  REQUIRE(count == 1);
  CHECK(hit.item_id == changes.added.data[0]);
  CHECK(hit.distance == 9);
  REQUIRE(hit.path_count == 2);
  CHECK(hit.path[1].node == named(s.session, "Detail"));
  CHECK(hit.path[1].index == 0);
  x3d_delta_free(delta);
}

TEST_CASE("C feed visibility: asymmetric stereo, capacity and arguments") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform translation='-2.3 0 -4'><Shape><Box size='.1 .1 .1'/></Shape></Transform>
    <Transform translation='-2.6 0 -4'><Shape><Box size='.1 .1 .1'/></Shape></Transform>
    <Transform translation='2.3 0 -4'><Shape><Box size='.1 .1 .1'/></Shape></Transform>
    <Transform translation='-2.5 0 -4'><Shape><Box size='.2 .2 .2'/></Shape></Transform>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 4);
  float matrices[32]{};
  const float ll[]{-1, -1, -2}, lr[]{1, -1, -2}, ul[]{-1, 1, -2};
  for (int i = 0; i < 2; ++i) {
    float eye[]{i ? -.5f : .5f, 0, 0}, p[16], v[16];
    REQUIRE(x3d_off_axis_projection(eye, ll, lr, ul, 1, 0, 0, 1, p, v) == X3D_OK);
    CHECK(p[8] == -eye[0]);
    for (int c = 0; c < 4; ++c)
      for (int r = 0; r < 4; ++r)
        for (int k = 0; k < 4; ++k)
          matrices[16 * i + 4 * c + r] += p[4 * k + r] * v[4 * c + k];
  }
  uint16_t mask[4]{};
  size_t n = 0;
  const auto views = viewsOf(matrices, 2, X3D_CLIP_ZERO_TO_ONE, nullptr, 100, 100);
  CHECK(visibleItems(nullptr, views, mask, 4, &n) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_visible_items(s.session, nullptr, 2, mask, 4, &n) == X3D_ERR_ARGUMENT);
  CHECK(visibleItems(s.session, views, mask, 4, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(visibleItems(s.session, views, nullptr, 4, &n) == X3D_ERR_ARGUMENT);
  CHECK(visibleItems(s.session, {}, mask, 4, &n) == X3D_ERR_ARGUMENT);
  CHECK(visibleItems(s.session, std::vector<x3d_view>(17, views[0]), mask, 4, &n) == X3D_ERR_ARGUMENT);
  auto invalid = views;
  invalid[1].clip_depth = x3d_clip_depth(2);
  CHECK(visibleItems(s.session, invalid, mask, 4, &n) == X3D_ERR_ARGUMENT);
  invalid = views;
  invalid[1].struct_size -= 4;
  CHECK(visibleItems(s.session, invalid, mask, 4, &n) == X3D_ERR_ARGUMENT);
  REQUIRE(visibleItems(s.session, views, mask, 3, &n) == X3D_OK);
  CHECK(n == 4);
  CHECK(mask[0] == 0);
  REQUIRE(visibleItems(s.session, views, mask, 4, &n) == X3D_OK);
  CHECK(mask[0] == 1);
  CHECK(mask[1] == 0);
  CHECK(mask[2] == 2);
  CHECK(mask[3] == 1);
}

TEST_CASE("C feed visibility: reverse infinite, finite, orthographic and forward light depth") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform translation='0 0 -100'><Shape><Box/></Shape></Transform>
    <Transform translation='0 0 -3'><Shape><Box/></Shape></Transform>
    <Transform translation='0 0 -.2'><Shape><Box size='.1 .1 .1'/></Shape></Transform>
  </Scene></X3D>)");
  x3d_camera_data c{};
  c.field_of_view = 1;
  c.near_plane = 1;
  c.far_plane = 10;
  float m[64]{};
  REQUIRE(x3d_reverse_projection(&c, sizeof c, 1, m) == X3D_OK);
  c.far_limited = 1;
  REQUIRE(x3d_reverse_projection(&c, sizeof c, 1, m + 16) == X3D_OK);
  c.ortho = 1;
  c.ortho_extent[0] = c.ortho_extent[1] = -1;
  c.ortho_extent[2] = c.ortho_extent[3] = 1;
  REQUIRE(x3d_reverse_projection(&c, sizeof c, 1, m + 32) == X3D_OK);
  const float eye[]{0, 0, 0}, ll[]{-1, -1, -2}, lr[]{1, -1, -2}, ul[]{-1, 1, -2};
  float view[16];
  REQUIRE(x3d_off_axis_projection(eye, ll, lr, ul, 1, 10, 1, 0, m + 48, view) == X3D_OK);
  uint16_t mask[3]{};
  size_t n;
  REQUIRE(visibleItems(s.session, viewsOf(m, 4, X3D_CLIP_ZERO_TO_ONE), mask, 3, &n) == X3D_OK);
  REQUIRE(n == 3);
  CHECK(mask[0] == 1);
  CHECK(mask[1] == 15);
  CHECK(mask[2] == 0);
}

TEST_CASE("C feed visibility: wide footprints and displacing shaders") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><PointProperties pointSizeScaleFactor='12' pointSizeMaxValue='12'/></Appearance>
      <PointSet><Coordinate point='1.05 0 .5'/></PointSet></Shape>
    <GaussianSplats positions='1.1 0 .5' orientations='0 0 0 1' scales='.1 .1 .1'
      opacities='1' sphericalHarmonicsDegree0Coef0='1 1 1'/>
    <Transform translation='50 0 0'><Shape><Appearance><ComposedShader language='GLSL'>
      <ShaderPart type='VERTEX'><![CDATA[void main(){ gl_Position = vec4(0.0); }]]></ShaderPart>
      <ShaderPart type='FRAGMENT'><![CDATA[void main(){ gl_FragColor = vec4(1.0); }]]></ShaderPart>
    </ComposedShader></Appearance><Box/></Shape></Transform>
  </Scene></X3D>)");
  float m[16]{};
  m[0] = m[5] = m[10] = m[15] = 1;
  uint16_t mask[3]{};
  size_t n;
  REQUIRE(visibleItems(s.session, viewsOf(m, 1, X3D_CLIP_ZERO_TO_ONE, nullptr, 100, 100), mask, 3, &n) == X3D_OK);
  REQUIRE(n == 3);
  for (auto bits : mask) CHECK(bits == 1);
}

TEST_CASE("C feed visibility: signed depth, 16 views and uncertain transforms") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform translation='0 0 -.5'><Shape><Box size='.1 .1 .1'/></Shape></Transform>
  </Scene></X3D>)");
  float m[16 * 16]{};
  for (int i = 0; i < 16; ++i)
    for (int j = 0; j < 4; ++j) m[16 * i + 5 * j] = 1;
  m[15 * 16] = std::numeric_limits<float>::quiet_NaN();
  uint16_t mask{};
  size_t n;
  REQUIRE(visibleItems(s.session, viewsOf(m, 16, X3D_CLIP_ZERO_TO_ONE), nullptr, 0, &n) == X3D_OK);
  REQUIRE(n == 1);
  REQUIRE(visibleItems(s.session, viewsOf(m, 16, X3D_CLIP_ZERO_TO_ONE), &mask, 1, &n) == X3D_OK);
  CHECK(mask == 0x8000);
  REQUIRE(visibleItems(s.session, viewsOf(m, 16, X3D_CLIP_GL), &mask, 1, &n) == X3D_OK);
  CHECK(mask == 0xffff);
}

TEST_CASE("C feed visibility: wide line, filtered splat and distant cloud") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><LineProperties linewidthScaleFactor='10'/></Appearance>
      <LineSet vertexCount='2'><Coordinate point='1.08 0 .5 1.08 .5 .5'/></LineSet></Shape>
    <GaussianSplats positions='1.02 0 .5' orientations='0 0 0 1' scales='.005 .005 .005'
      opacities='1' sphericalHarmonicsDegree0Coef0='1 1 1'/>
    <GaussianSplats positions='5 0 .5' orientations='0 0 0 1' scales='.1 .1 .1'
      opacities='1' sphericalHarmonicsDegree0Coef0='1 1 1'/>
    <GaussianSplats positions='1.1 0 .5 2.1 0 .5' orientations='0 0 0 1 0 0 0 1'
      scales='.01 .01 .01 .01 .01 .01' opacities='1 1'
      sphericalHarmonicsDegree0Coef0='1 1 1 1 1 1'/>
  </Scene></X3D>)");
  float m[16]{};
  m[0] = m[5] = m[10] = m[15] = 1;
  uint16_t mask[4]{};
  size_t n;
  REQUIRE(visibleItems(s.session, viewsOf(m, 1, X3D_CLIP_ZERO_TO_ONE, nullptr, 100, 100), mask, 4, &n) == X3D_OK);
  REQUIRE(n == 4);
  CHECK(mask[0] == 1);
  CHECK(mask[1] == 1);
  CHECK(mask[2] == 0);
  CHECK(mask[3] == 1);
}

TEST_CASE("C feed visibility: repeated queries follow shared mesh and splat deltas") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Shape DEF='Face'><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate DEF='Points' point='0 0 .5 .1 0 .5 0 .1 .5'/>
    </IndexedFaceSet></Shape>
    <Transform translation='-4 0 0'><Shape USE='Face'/></Transform>
    <GaussianSplats DEF='Cloud' positions='1.5 0 .5' orientations='0 0 0 1'
      scales='.01 .01 .01' opacities='1' sphericalHarmonicsDegree0Coef0='1 1 1'/>
  </Scene></X3D>)");
  auto query = [&](float offset, unsigned expected) {
    float clip[16]{};
    clip[0] = clip[5] = clip[10] = clip[15] = 1;
    clip[12] = offset;
    uint16_t mask[3]{};
    size_t n;
    REQUIRE(visibleItems(s.session, viewsOf(clip, 1, X3D_CLIP_ZERO_TO_ONE, nullptr, 100, 100), mask, 3, &n) == X3D_OK);
    REQUIRE(n == 3);
    CHECK((mask[0] | mask[1] << 1 | mask[2] << 2) == expected);
  };
  query(0, 1);
  query(4, 2);
  query(0, 1);

  const float points[]{4, 0, .5, 4.1f, 0, .5, 4, .1f, .5};
  const float scales[]{.3f, .3f, .3f};
  const x3d_value coordinates{X3D_MFVEC3F, 3, points}, spread{X3D_MFVEC3F, 1, scales};
  REQUIRE(x3d_session_set_field(s.session, named(s.session, "Points"), "point", &coordinates) == X3D_OK);
  REQUIRE(x3d_session_set_field(s.session, named(s.session, "Cloud"), "scales", &spread) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);
  query(0, 6);
  query(-4, 1);
  query(0, 6);
}

TEST_CASE("C feed visibility: tick refreshes particle bounds without a mesh delta") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <ParticleSystem geometryType='SPRITE' maxParticles='4' particleLifetime='10'
                    lifetimeVariation='0' particleSize='0.5 0.25'>
      <PointEmitter containerField='emitter' speed='1' variation='0' direction='0 1 0' mass='1'/>
    </ParticleSystem>
  </Scene></X3D>)");
  float clip[16]{};
  clip[0] = clip[5] = clip[10] = clip[15] = 1;
  clip[12] = 10;
  auto mask = [&] {
    uint16_t bits{};
    size_t count;
    REQUIRE(visibleItems(s.session, viewsOf(clip, 1, X3D_CLIP_ZERO_TO_ONE, nullptr, 100, 100), &bits, 1, &count) == X3D_OK);
    REQUIRE(count == 1);
    return bits;
  };
  CHECK(mask() == 1); // No particles yet, so the bounds are unknown.
  for (int i = 1; i <= 30; ++i) REQUIRE(x3d_session_tick(s.session, i * 0.1) == X3D_OK);
  CHECK(mask() == 0);
  clip[12] = 1.1f;
  clip[5] = .1f;
  CHECK(mask() == 1); // The sprite footprint reaches the side plane.
}

TEST_CASE("C feed visibility: a skin pose changes bounds without replacing its mesh") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene><HAnimHumanoid>
    <HAnimJoint DEF='Joint' containerField='skeleton' skinCoordIndex='0 1 2' skinCoordWeight='1 1 1'/>
    <HAnimJoint USE='Joint' containerField='joints'/>
    <Coordinate DEF='Skin' containerField='skinCoord' point='0 0 .5 .1 0 .5 0 .1 .5'/>
    <Shape containerField='skin'><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate USE='Skin'/></IndexedFaceSet></Shape>
  </HAnimHumanoid></Scene></X3D>)");
  float clip[16]{};
  clip[0] = clip[5] = clip[10] = clip[15] = 1;
  uint16_t bits{};
  size_t n;
  REQUIRE(visibleItems(s.session, viewsOf(clip, 1, X3D_CLIP_ZERO_TO_ONE), &bits, 1, &n) == X3D_OK);
  REQUIRE(n == 1);
  CHECK(bits == 1);
  const float shift[]{4, 0, 0};
  const x3d_value translation{X3D_SFVEC3F, 1, shift};
  REQUIRE(x3d_session_set_field(s.session, named(s.session, "Joint"), "translation", &translation) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);
  REQUIRE(visibleItems(s.session, viewsOf(clip, 1, X3D_CLIP_ZERO_TO_ONE), &bits, 1, &n) == X3D_OK);
  CHECK(bits == 0);
}

TEST_CASE("C feed: projection helpers refuse cameras and walls without a projection") {
  const float nan = std::nanf(""), inf = HUGE_VALF;
  float m[16], view[16];
  x3d_camera_data good{};
  good.field_of_view = 0.8f;
  good.near_plane = 0.1f;
  good.far_plane = 100;
  REQUIRE(x3d_reverse_projection(&good, sizeof good, 1, m) == X3D_OK);
  for (const float aspect : {0.f, -1.f, nan, inf}) {
    CAPTURE(aspect);
    CHECK(x3d_reverse_projection(&good, sizeof good, aspect, m) == X3D_ERR_ARGUMENT);
  }
  for (const float n : {0.f, -1.f, nan}) {
    CAPTURE(n);
    x3d_camera_data camera = good;
    camera.near_plane = n;
    CHECK(x3d_reverse_projection(&camera, sizeof camera, 1, m) == X3D_ERR_ARGUMENT);
  }
  for (const float f : {0.1f, 0.f, nan}) {
    CAPTURE(f);
    x3d_camera_data camera = good;
    camera.far_limited = 1;
    camera.far_plane = f;
    CHECK(x3d_reverse_projection(&camera, sizeof camera, 1, m) == X3D_ERR_ARGUMENT);
  }
  // A scene can author an unusable view: the matrix stays finite, with the default framing.
  float standard[16];
  good.field_of_view = 0.7854f;
  REQUIRE(x3d_reverse_projection(&good, sizeof good, 1, standard) == X3D_OK);
  for (const float fov : {nan, inf, 0.f, -1.f, 4.f}) {
    CAPTURE(fov);
    x3d_camera_data camera = good;
    camera.field_of_view = fov;
    REQUIRE(x3d_reverse_projection(&camera, sizeof camera, 1, m) == X3D_OK);
    CHECK(std::equal(m, m + 16, standard));
  }
  for (const float extent : {nan, inf, -1.f}) {
    CAPTURE(extent);
    x3d_camera_data camera = good;
    camera.ortho = 1;
    camera.ortho_extent[0] = camera.ortho_extent[1] = -1;
    camera.ortho_extent[2] = extent;
    camera.ortho_extent[3] = 1;
    REQUIRE(x3d_reverse_projection(&camera, sizeof camera, 1, m) == X3D_OK);
    CHECK(std::all_of(m, m + 16, [](float x) { return std::isfinite(x); }));
  }

  const float eye[] = {0, 0, 1}, ll[] = {-1, -1, 0}, lr[] = {1, -1, 0}, ul[] = {-1, 1, 0};
  const float behind[] = {0, 0, -1}, onWall[] = {0, 0, 0}, notFinite[] = {0, nan, 1};
  REQUIRE(x3d_off_axis_projection(eye, ll, lr, ul, 0.1f, 10, 1, 1, m, view) == X3D_OK);
  for (const float *bad : {behind, onWall, notFinite})
    CHECK(x3d_off_axis_projection(bad, ll, lr, ul, 0.1f, 10, 1, 1, m, view) == X3D_ERR_ARGUMENT);
  CHECK(x3d_off_axis_projection(eye, ll, ll, ul, 0.1f, 10, 1, 1, m, view) == X3D_ERR_ARGUMENT);
  CHECK(x3d_off_axis_projection(eye, ll, lr, ul, 0, 10, 1, 1, m, view) == X3D_ERR_ARGUMENT);
  CHECK(x3d_off_axis_projection(eye, ll, lr, ul, 10, 10, 1, 1, m, view) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C feed: an item names the nodes it comes from") {
  Session scene(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform DEF='Left' translation='-2 0 0'><Shape DEF='Ball'><Sphere/></Shape></Transform>
    <Transform DEF='Right' translation='2 0 0'><Shape USE='Ball'/></Transform>
  </Scene></X3D>)");
  auto *s = scene.session;
  scene.snapshot();
  size_t count = 0;
  REQUIRE(x3d_session_item_order(s, nullptr, 0, &count) == X3D_OK);
  REQUIRE(count == 2);
  uint32_t items[2];
  REQUIRE(x3d_session_item_order(s, items, 2, &count) == X3D_OK);
  const x3d_pick_step *path = nullptr;
  for (int i : {0, 1}) {
    REQUIRE(x3d_session_item_path(s, items[i], &path, &count) == X3D_OK);
    REQUIRE(count == 2);
    CHECK(path[0].node == named(s, i ? "Right" : "Left"));
    CHECK(path[0].field.size == 0);
    CHECK(path[0].index == size_t(i));
    CHECK(path[1].node == named(s, "Ball"));
    CHECK(std::string(path[1].field.data, path[1].field.size) == "children");
    CHECK(std::string(path[1].def.data, path[1].def.size) == "Ball");
  }
  CHECK(x3d_session_item_path(s, 999, &path, &count) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_item_path(s, items[0], nullptr, &count) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_remove(s, nullptr, nullptr, 0) == X3D_OK);
  CHECK(x3d_session_item_path(s, items[0], &path, &count) == X3D_ERR_DETACHED);
  REQUIRE(x3d_session_item_path(s, items[1], &path, &count) == X3D_OK);
  CHECK(path[0].index == 0);
}

TEST_SUITE_END();
