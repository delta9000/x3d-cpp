#include "c_api_feed_test_detail.hpp"

#include <algorithm>
#include <limits>
#include <map>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_layers");

TEST_CASE("C feed: each camera distinguishes a visibility limit from the same fallback distance") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <NavigationInfo visibilityLimit='0'/><Viewpoint/>
    <LayerSet order='0 1 2' activeLayer='2'>
      <Layer><NavigationInfo visibilityLimit='10000'/><Viewpoint/></Layer>
      <Layer><NavigationInfo visibilityLimit='500'/><Viewpoint farDistance='80'/></Layer>
    </LayerSet>
  </Scene></X3D>)");
  x3d_camera_data camera{};
  REQUIRE(x3d_session_camera(s.session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.far_limited == 1);
  CHECK(camera.far_plane == 80);
  x3d_camera_data base{}, inactive{}, active{};
  REQUIRE(x3d_session_layer_camera(s.session, 0, &base, sizeof base) == X3D_OK);
  REQUIRE(x3d_session_layer_camera(s.session, 1, &inactive, sizeof inactive) == X3D_OK);
  REQUIRE(x3d_session_layer_camera(s.session, 2, &active, sizeof active) == X3D_OK);
  CHECK(base.far_limited == 0);
  CHECK(inactive.far_limited == 1);
  CHECK(inactive.far_plane == 10000);
  CHECK(active.far_limited == camera.far_limited);
  CHECK(active.far_plane == camera.far_plane);
  CHECK(x3d_session_layer_camera(s.session, 3, &base, sizeof base) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_layer_camera(nullptr, 0, &base, sizeof base) == X3D_ERR_ARGUMENT);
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
  CHECK(fogged.kind == X3D_ITEM_KIND_MESH);
  CHECK(fogged.role == X3D_ITEM_ROLE_VISUAL);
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
  REQUIRE(x3d_session_local_fog_at(s.session, 0, &fog, sizeof fog) == X3D_OK);
  CHECK(fog.color[0] == 1);
  CHECK(fog.fog_type == X3D_FOG_EXPONENTIAL);
  CHECK(fog.visibility_range == doctest::Approx(5));
  CHECK(x3d_session_local_fog_at(s.session, 1, &fog, sizeof fog) == X3D_ERR_NOT_FOUND);

  size_t layers = 0;
  REQUIRE(x3d_session_layer_count(s.session, &layers) == X3D_OK);
  REQUIRE(layers == 3);
  x3d_layer_data top{};
  REQUIRE(x3d_session_layer_at(s.session, 2, &top, sizeof top) == X3D_OK);
  CHECK(top.ordinal == 2);
  CHECK(top.active == 1);
  CHECK(top.pickable == 0);
  CHECK(top.headlight == 0);
  CHECK(top.viewport[0] == doctest::Approx(0.5));
  x3d_camera_data camera{};
  REQUIRE(x3d_session_layer_camera(s.session, 2, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-20));
  x3d_layer_data base{};
  REQUIRE(x3d_session_layer_at(s.session, 0, &base, sizeof base) == X3D_OK);
  CHECK(base.ordinal == 0);
  CHECK(base.active == 0);
  CHECK(base.headlight == 1);
  CHECK(x3d_session_layer_at(s.session, 3, &base, sizeof base) == X3D_ERR_NOT_FOUND);

  x3d_environment *env = nullptr;
  REQUIRE(x3d_session_layer_environment(s.session, 2, &env) == X3D_OK);
  x3d_environment_data envData{};
  REQUIRE(x3d_environment_view(env, &envData, sizeof envData) == X3D_OK);
  CHECK(envData.has_background == 1);
  REQUIRE(envData.sky_color_count == 1);
  CHECK(envData.sky_color[2] == 1);
  CHECK(envData.headlight == 0);
  x3d_environment_free(env);
  REQUIRE(x3d_session_layer_environment(s.session, 1, &env) == X3D_OK);
  REQUIRE(x3d_environment_view(env, &envData, sizeof envData) == X3D_OK);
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
    const x3d_item_info info = s.info(id);
    const auto &clip = info.clip;
    if (info.layer == 1) {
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
  REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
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

TEST_SUITE_END();
