#include "doctest/doctest.h"
#include "c_api_test_calls.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace c_api_test;

TEST_SUITE_BEGIN("c_api_interaction");

TEST_CASE("C API sets and clears VisibilitySensor view volumes") {
  const char xml[] = "<X3D><Scene><VisibilitySensor DEF='Sensor' size='0.2 0.2 0.2' "
                     "center='6 0 0'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *sensor = nullptr;
  REQUIRE(x3d_session_find_def(session, "Sensor", &sensor) == X3D_OK);
  const auto active = [&] {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, sensor, "isActive", &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFBOOL);
    const bool result = *static_cast<const uint8_t *>(view.data) != 0;
    x3d_field_value_free(value);
    return result;
  };

  // Two orthographic volumes, centered at x=0 and x=6 respectively.
  float matrices[] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1,
                      1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, -6, 0, 0, 1};
  CHECK(setViews(nullptr, {}) == X3D_ERR_ARGUMENT);
  REQUIRE(setViews(session, viewsOf(matrices, 2)) == X3D_OK);
  auto views = viewsOf(matrices, 2, X3D_CLIP_ZERO_TO_ONE, nullptr, 800, 600);
  REQUIRE(setViews(session, views) == X3D_OK);
  const auto refused = [&](auto &&change) {
    auto bad = views;
    change(bad);
    CHECK(setViews(session, bad) == X3D_ERR_ARGUMENT);
  };
  refused([](auto &v) { v[1].clip_depth = x3d_clip_depth(9); });
  refused([](auto &v) { v[0].struct_size = 0; });
  refused([](auto &v) { v[1].struct_size -= 4; });
  refused([](auto &v) { v[1].width = 0; });
  refused([](auto &v) { v[1].has_eye = 1; }); // a zero up vector
  refused([](auto &v) { v.resize(17, v[0]); });
  CHECK(x3d_session_set_views(session, nullptr, 1) == X3D_ERR_ARGUMENT);
  views[1].world_to_clip[12] = 0; // The call copied the input.
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(active());

  REQUIRE(setViews(session, {}) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  CHECK_FALSE(active());
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

namespace {
struct AnchorLog {
  int calls = 0;
  std::string url, description, base;
};
x3d_pointer pointerAt(float x, float y, float ox, float oy, float oz, bool down,
                      x3d_modifiers modifiers = 0) {
  x3d_pointer p{};
    p.struct_size = sizeof p;
  p.screen_x = x;
  p.screen_y = y;
  p.ray_origin[0] = ox;
  p.ray_origin[1] = oy;
  p.ray_origin[2] = oz;
  p.ray_direction[2] = -1;
  p.present = 1;
  p.button = down ? 1 : 0;
  p.modifiers = modifiers;
  return p;
}
} // namespace

TEST_CASE("C API reports the initial and offered NavigationInfo modes") {
  const auto bit = [](x3d_nav_mode mode) { return 1u << mode; };
  const uint32_t all = bit(X3D_NAV_MODE_NONE) | bit(X3D_NAV_MODE_EXAMINE) | bit(X3D_NAV_MODE_FLY) |
                       bit(X3D_NAV_MODE_WALK) | bit(X3D_NAV_MODE_LOOKAT) | bit(X3D_NAV_MODE_EXPLORE);
  struct Case {
    const char *types;
    x3d_nav_mode initial;
    uint32_t offered;
  };
  for (const Case test : {
           Case{R"('"unknown" "WALK" "FLY" "WALK"')", X3D_NAV_MODE_WALK, bit(X3D_NAV_MODE_WALK) | bit(X3D_NAV_MODE_FLY)},
           Case{R"('"NONE" "EXAMINE"')", X3D_NAV_MODE_NONE, bit(X3D_NAV_MODE_NONE) | bit(X3D_NAV_MODE_EXAMINE)},
           Case{R"('"LOOKAT" "EXPLORE"')", X3D_NAV_MODE_LOOKAT, bit(X3D_NAV_MODE_LOOKAT) | bit(X3D_NAV_MODE_EXPLORE)},
           Case{R"('"FLY" "ANY"')", X3D_NAV_MODE_FLY, all},
           Case{R"('"ANY" "WALK"')", X3D_NAV_MODE_EXAMINE, all},
           Case{R"('"any" "WALK"')", X3D_NAV_MODE_WALK, bit(X3D_NAV_MODE_WALK)},
           Case{R"('"any" "unrecognized"')", X3D_NAV_MODE_EXAMINE, all},
           Case{"''", X3D_NAV_MODE_EXAMINE, all},
           Case{nullptr, X3D_NAV_MODE_EXAMINE, all},
       }) {
    CAPTURE(std::string(test.types ? test.types : "no NavigationInfo"));
    std::string xml = "<X3D version='4.0' profile='Full'><Scene><Viewpoint/>";
    if (test.types) xml += "<NavigationInfo type=" + std::string(test.types) + "/>";
    xml += "</Scene></X3D>";
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.interaction = X3D_INTERACTION_ALL;
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
    x3d_navigation_data state{};
    REQUIRE(x3d_session_navigation(session, &state, sizeof state) == X3D_OK);
    CHECK(state.mode == test.initial);
    CHECK(state.offered_modes == test.offered);
    // A host can build the menu from offered_modes. The explicit override
    // remains available to an inspector even outside the authored choices.
    REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_MODE_EXPLORE) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
    REQUIRE(x3d_session_navigation(session, &state, sizeof state) == X3D_OK);
    CHECK(state.mode == X3D_NAV_MODE_EXPLORE);
    CHECK(state.offered_modes == test.offered);
    REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_MODE_SCENE) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
    REQUIRE(x3d_session_navigation(session, &state, sizeof state) == X3D_OK);
    CHECK(state.mode == test.initial);
    CHECK(x3d_session_destroy(session) == X3D_OK);
  }
}

TEST_CASE("C API EXPLORE cursor feedback follows the Shift navigation override") {
  const char xml[] = R"(<X3D version='4.0' profile='Full'><Scene>
    <Viewpoint/><NavigationInfo type='"EXAMINE" "EXPLORE"'/>
    <Group><TouchSensor/><Shape><Box/></Shape></Group>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  auto pointer = pointerAt(0.5f, 0.5f, 0, 0, 10, false);
  pointer.modifiers = X3D_MODIFIER_SHIFT;
  REQUIRE(x3d_session_set_pointer(session, &pointer) == X3D_OK);
  x3d_pointer_target target{};
  REQUIRE(x3d_session_pointer_target(session, &target, sizeof target) == X3D_OK);
  CHECK(target.sensor == 1);
  REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_MODE_EXPLORE) == X3D_OK);
  REQUIRE(x3d_session_pointer_target(session, &target, sizeof target) == X3D_OK);
  CHECK(target.hit == 1);
  CHECK(target.sensor == 0);
  CHECK(target.anchor == 0);
  pointer.modifiers = 0;
  REQUIRE(x3d_session_set_pointer(session, &pointer) == X3D_OK);
  REQUIRE(x3d_session_pointer_target(session, &target, sizeof target) == X3D_OK);
  CHECK(target.sensor == 1);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API interaction: pointer, navigation, viewpoints and Anchors") {
  const char xml[] =
      "<X3D><Scene>"
      "<NavigationInfo type='\"EXAMINE\" \"FLY\"' speed='2'/>"
      "<Viewpoint DEF='Front' description='Front' position='0 0 10' nearDistance='0.5'/>"
      "<Viewpoint description='Side' position='10 0 0' orientation='0 1 0 1.5708'/>"
      "<Transform DEF='Target'><TouchSensor DEF='Touch'/>"
      "<Shape><Box size='2 2 2'/></Shape></Transform>"
      "<Transform translation='0 5 0'><Anchor url='\"next.x3d\"' description='Next'>"
      "<Shape><Box size='2 2 2'/></Shape></Anchor></Transform>"
      "</Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);

  // Without interactive input the interaction calls are unsupported.
  x3d_doc *plainDoc = nullptr;
  x3d_session *plain = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &plainDoc) == X3D_OK);
  REQUIRE(x3d_session_create(&plainDoc, nullptr, &plain) == X3D_OK);
  const x3d_pointer idle = pointerAt(0.5f, 0.5f, 0, 0, 10, false);
  CHECK(x3d_session_set_pointer(plain, &idle) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_nav_zoom(plain, 1) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_nav_look(plain, 1, 0) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_nav_view_object(plain) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_nav_level(plain) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_set_nav_speed(plain, 2) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_set_nav_collision(plain, 0) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_set_nav_orbit_scene(plain, 1) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_destroy(plain) == X3D_OK);

  AnchorLog log;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  options.anchor_user = &log;
  options.anchor_handler = [](void *user, const x3d_anchor_activation *a, size_t candidate) {
    CHECK(candidate == 0);
    auto &l = *static_cast<AnchorLog *>(user);
    ++l.calls;
    REQUIRE(a->url_count == 1);
    l.url.assign(a->urls[0].data, a->urls[0].size);
    l.description = a->description;
    return x3d_resource_status{X3D_RESOURCE_STATUS_READY};
  };
  x3d_session_options unset = options;
  unset.struct_size = 0;
  x3d_doc *spare = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &spare) == X3D_OK);
  CHECK(x3d_session_create(&spare, &unset, &session) == X3D_ERR_ARGUMENT);
  REQUIRE(spare != nullptr); // a refused argument leaves the document usable
  x3d_doc_free(spare);
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  // Viewpoint list in document order, with handles for DEF and anonymous nodes.
  size_t count = 0;
  REQUIRE(x3d_session_viewpoint_count(session, &count) == X3D_OK);
  REQUIRE(count == 2);
  x3d_viewpoint_data vp{};
  REQUIRE(x3d_session_viewpoint_at(session, 0, &vp, sizeof vp) == X3D_OK);
  CHECK(std::string(vp.description) == "Front");
  CHECK(std::string(vp.type.data, vp.type.size) == "Viewpoint");
  CHECK(std::string(vp.def.data, vp.def.size) == "Front");
  CHECK(vp.bound == 1);
  REQUIRE(x3d_session_viewpoint_at(session, 1, &vp, sizeof vp) == X3D_OK);
  CHECK(std::string(vp.description) == "Side");
  CHECK(vp.def.size == 0);
  CHECK(vp.pose[12] == doctest::Approx(10));
  CHECK(vp.pose[8] == doctest::Approx(1)); // it looks along -X
  CHECK(vp.bound == 0);
  const x3d_node *side = vp.node;
  CHECK(x3d_session_viewpoint_at(session, 2, &vp, sizeof vp) == X3D_ERR_NOT_FOUND);

  x3d_navigation_data nav{};
  REQUIRE(x3d_session_navigation(session, &nav, sizeof nav) == X3D_OK);
  CHECK(nav.mode == X3D_NAV_MODE_EXAMINE);
  CHECK(nav.offered_modes == ((1u << X3D_NAV_MODE_EXAMINE) | (1u << X3D_NAV_MODE_FLY)));
  CHECK(nav.speed == doctest::Approx(2));
  CHECK(nav.avatar_size[1] == doctest::Approx(1.6));
  CHECK(nav.near_distance == doctest::Approx(0.5));
  CHECK(nav.far_distance == doctest::Approx(-1));
  CHECK(nav.bound_viewpoint == 0);

  // Zoom halves the distance to the default centre of rotation.
  REQUIRE(x3d_session_nav_zoom(session, 0.69314718f) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  x3d_camera_data camera{};
  REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-5).epsilon(1e-3));
  // The view offset reads back and restores the zoomed view after a reset.
  float offset[16]{};
  REQUIRE(x3d_session_view_offset(session, offset) == X3D_OK);
  CHECK(offset[14] == doctest::Approx(-5).epsilon(1e-3));
  REQUIRE(x3d_session_nav_reset(session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.15) == X3D_OK);
  REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-10).epsilon(1e-3));
  REQUIRE(x3d_session_set_view_offset(session, offset) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.18) == X3D_OK);
  REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-5).epsilon(1e-3));
  float bad[16]{};
  bad[3] = std::numeric_limits<float>::quiet_NaN();
  CHECK(x3d_session_set_view_offset(session, bad) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_view_offset(session, nullptr) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_nav_reset(session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK);
  REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-10).epsilon(1e-3));

  // A forced FLY mode with an analog move travels at speed.
  REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_MODE_FLY) == X3D_OK);
  REQUIRE(x3d_session_nav_move(session, 1, 0, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.3) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.8) == X3D_OK);
  REQUIRE(x3d_session_nav_move(session, 0, 0, 0) == X3D_OK);
  REQUIRE(x3d_session_navigation(session, &nav, sizeof nav) == X3D_OK);
  CHECK(nav.mode == X3D_NAV_MODE_FLY);
  REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-8.8).epsilon(1e-3)); // 0.6 s at speed 2
  CHECK(x3d_session_set_nav_mode(session, x3d_nav_mode(99)) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_MODE_SCENE) == X3D_OK);
  REQUIRE(x3d_session_nav_reset(session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.9) == X3D_OK);

  // Pointer target: the TouchSensor box, then the Anchor box.
  x3d_pointer p = pointerAt(0.5f, 0.5f, 0, 0, 10, false);
  REQUIRE(x3d_session_set_pointer(session, &p) == X3D_OK);
  x3d_pointer_target target{};
  REQUIRE(x3d_session_pointer_target(session, &target, sizeof target) == X3D_OK);
  CHECK(target.hit == 1);
  CHECK(target.point[2] == doctest::Approx(1));
  CHECK(target.sensor == 1);
  CHECK(target.anchor == 0);
  p = pointerAt(0.5f, 0.7f, 0, 5, 10, false);
  REQUIRE(x3d_session_set_pointer(session, &p) == X3D_OK);
  REQUIRE(x3d_session_pointer_target(session, &target, sizeof target) == X3D_OK);
  CHECK(target.anchor == 1);
  CHECK(std::string(target.description) == "Next");

  // Clicking the Anchor reaches the host handler with the url.
  REQUIRE(x3d_session_tick(session, 1.0) == X3D_OK);
  p.button = 1;
  REQUIRE(x3d_session_set_pointer(session, &p) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1.1) == X3D_OK);
  p.button = 0;
  REQUIRE(x3d_session_set_pointer(session, &p) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1.2) == X3D_OK);
  CHECK(log.calls == 1);
  CHECK(log.url == "next.x3d");
  CHECK(log.description == "Next");

  // Binding the anonymous viewpoint by index, and reading it through its handle.
  REQUIRE(x3d_session_bind_viewpoint(session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1.3) == X3D_OK);
  REQUIRE(x3d_session_navigation(session, &nav, sizeof nav) == X3D_OK);
  CHECK(nav.bound_viewpoint == 1);
  x3d_field_value *bound = nullptr;
  REQUIRE(x3d_session_get_field(session, side, "isBound", &bound) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(bound, &view) == X3D_OK);
  CHECK(*static_cast<const uint8_t *>(view.data) == 1);
  x3d_field_value_free(bound);

  // Navigation keys and key-sensor input validate their arguments.
  CHECK(x3d_session_set_nav_key(session, X3D_NAV_KEY_FORWARD, 1) == X3D_OK);
  CHECK(x3d_session_set_nav_key(session, x3d_nav_key(9), 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_key_character(session, "a", 1) == X3D_OK);
  CHECK(x3d_session_key_character(session, "", 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_action_key(session, 13, 1) == X3D_OK);
  CHECK(x3d_session_modifier_key(session, 4, 1) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_nav_view_all(session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1.4) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("c_api: a held zoom closes on the scene's centre when asked to") {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  const char xml[] = R"(<X3D profile='Full' version='4.1'><Scene><Viewpoint position='100 0 10'/>
    <Transform translation='100 0 0'><Shape><Box/></Shape></Transform></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_set_nav_orbit_scene(session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  REQUIRE(x3d_session_nav_zoom(session, std::log(2.0f)) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  x3d_camera_data camera{};
  REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[12] == doctest::Approx(-100));
  CHECK(camera.view[14] == doctest::Approx(-5));
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API viewpoint list carries ViewpointGroup nesting and proximity") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint description='Start' position='0 0 10'/>
    <ViewpointGroup DEF='Tour' description='Tour' retainUserOffsets='true'>
      <ViewpointGroup description='Hidden' displayed='false'>
        <Viewpoint description='Secret'/>
      </ViewpointGroup>
    </ViewpointGroup>
    <ViewpointGroup description='Room' center='100 0 0' size='4 4 4'>
      <Viewpoint description='Inside'/>
    </ViewpointGroup>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  size_t depth = 9;
  REQUIRE(x3d_session_viewpoint_group_count(session, 0, &depth) == X3D_OK);
  CHECK(depth == 0);
  REQUIRE(x3d_session_viewpoint_group_count(session, 1, &depth) == X3D_OK);
  REQUIRE(depth == 2);
  x3d_viewpoint_group_data group{};
  REQUIRE(x3d_session_viewpoint_group_at(session, 1, 0, &group, sizeof group) == X3D_OK);
  CHECK(std::string(group.description) == "Tour");
  CHECK(group.displayed == 1);
  CHECK(group.in_range == 1);
  CHECK(group.retain_user_offsets == 1);
  const x3d_node *tour = nullptr;
  REQUIRE(x3d_session_find_def(session, "Tour", &tour) == X3D_OK);
  CHECK(group.node == tour);
  REQUIRE(x3d_session_viewpoint_group_at(session, 1, 1, &group, sizeof group) == X3D_OK);
  CHECK(std::string(group.description) == "Hidden");
  CHECK(group.displayed == 0);
  CHECK(x3d_session_viewpoint_group_at(session, 1, 2, &group, sizeof group) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_viewpoint_group_count(session, 3, &depth) == X3D_ERR_NOT_FOUND);

  // The viewer at 0 0 10 is outside the room's box: its viewpoint is not usable.
  REQUIRE(x3d_session_viewpoint_group_at(session, 2, 0, &group, sizeof group) == X3D_OK);
  CHECK(std::string(group.description) == "Room");
  CHECK(group.in_range == 0);
  CHECK(x3d_session_bind_viewpoint(session, 2) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_bind_viewpoint(session, 1) == X3D_OK);
  x3d_session_destroy(session);
}

TEST_CASE("C API viewpoint list accepts an in-range instance of a ViewpointGroup") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint position='98 0 10'/>
    <Transform>
      <ViewpointGroup DEF='Room' center='0 0 10' size='4 4 4'>
        <Viewpoint description='Inside'/>
      </ViewpointGroup>
    </Transform>
    <Transform translation='100 0 0'><ViewpointGroup USE='Room'/></Transform>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_session_viewpoint_count(session, &count) == X3D_OK);
  CHECK(count == 2);
  x3d_viewpoint_group_data group{};
  REQUIRE(x3d_session_viewpoint_group_at(session, 1, 0, &group, sizeof group) == X3D_OK);
  CHECK(group.in_range == 1);
  CHECK(x3d_session_bind_viewpoint(session, 1) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API viewpoint list selection replaces a binding and reselection honors retained offsets") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <NavigationInfo type='"FLY"' transitionType='"TELEPORT"'/>
    <Viewpoint DEF='A' position='0 0 10'/>
    <ViewpointGroup retainUserOffsets='true'>
      <Viewpoint DEF='B' position='0 0 20'/>
    </ViewpointGroup>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  const x3d_node *a = nullptr, *b = nullptr;
  REQUIRE(x3d_session_find_def(session, "A", &a) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "B", &b) == X3D_OK);
  auto checkEye = [&](float z) {
    x3d_camera_data camera{};
    REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
    CHECK(camera.view[14] == doctest::Approx(-z));
  };
  REQUIRE(x3d_session_nav_move(session, 1, 0, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  REQUIRE(x3d_session_nav_move(session, 0, 0, 0) == X3D_OK);
  checkEye(9);
  const uint8_t yes = 1, no = 0;
  const x3d_value bind{X3D_SFBOOL, 1, &yes}, unbind{X3D_SFBOOL, 1, &no};
  REQUIRE(x3d_session_post_event(session, a, "set_bind", &bind) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  checkEye(9);
  REQUIRE(x3d_session_bind_viewpoint(session, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 3) == X3D_OK);
  checkEye(10);

  REQUIRE(x3d_session_bind_viewpoint(session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 4) == X3D_OK);
  REQUIRE(x3d_session_nav_move(session, 1, 0, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 5) == X3D_OK);
  REQUIRE(x3d_session_nav_move(session, 0, 0, 0) == X3D_OK);
  checkEye(19);
  REQUIRE(x3d_session_bind_viewpoint(session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 6) == X3D_OK);
  checkEye(19);
  REQUIRE(x3d_session_post_event(session, b, "set_bind", &unbind) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 7) == X3D_OK);
  x3d_navigation_data state{};
  REQUIRE(x3d_session_navigation(session, &state, sizeof state) == X3D_OK);
  CHECK(state.bound_viewpoint == -1);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API lists secondary PROTO Viewpoints where their instance appears") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Cameras'><ProtoBody>
      <Viewpoint description='primary'/>
      <Viewpoint description='peer'/>
    </ProtoBody></ProtoDeclare>
    <Viewpoint description='start'/>
    <ProtoInstance name='Cameras'/>
    <Viewpoint description='end'/>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_session_viewpoint_count(session, &count) == X3D_OK);
  REQUIRE(count == 4);
  size_t index = 0;
  for (const char *expected : {"start", "primary", "peer", "end"}) {
    x3d_viewpoint_data view{};
    REQUIRE(x3d_session_viewpoint_at(session, index++, &view, sizeof view) == X3D_OK);
    CHECK(std::string(view.description) == expected);
  }
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API key and pointer input rejects malformed values and ends StringSensor text") {
  const char xml[] = "<X3D profile='Immersive' version='4.0'><Scene>"
                     "<StringSensor DEF='S' deletionAllowed='true'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);

  x3d_pointer pointer{};
    pointer.struct_size = sizeof pointer;
  pointer.present = 1;
  pointer.ray_direction[2] = -1;
  CHECK(x3d_session_set_pointer(session, &pointer) == X3D_OK);
  pointer.screen_x = std::numeric_limits<float>::quiet_NaN();
  CHECK(x3d_session_set_pointer(session, &pointer) == X3D_ERR_ARGUMENT);
  pointer.screen_x = 0;
  pointer.ray_origin[1] = std::numeric_limits<float>::infinity();
  CHECK(x3d_session_set_pointer(session, &pointer) == X3D_ERR_ARGUMENT);

  CHECK(x3d_session_key_character(session, "ab", 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_key_character(session, "\xC3", 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_key_character(session, "\xC0\x80", 1) == X3D_ERR_ARGUMENT); // overlong
  CHECK(x3d_session_key_character(session, "\xED\xA0\x80", 1) == X3D_ERR_ARGUMENT); // surrogate
  CHECK(x3d_session_action_key(session, 0, 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_action_key(session, 21, 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_string_key(session, x3d_string_key(3)) == X3D_ERR_ARGUMENT);

  REQUIRE(x3d_session_key_character(session, "\xC3\xA9", 1) == X3D_OK);
  REQUIRE(x3d_session_key_character(session, "x", 1) == X3D_OK);
  REQUIRE(x3d_session_string_key(session, X3D_STRING_KEY_DELETE) == X3D_OK);
  REQUIRE(x3d_session_string_key(session, X3D_STRING_KEY_TERMINATE) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  const x3d_node *sensor = nullptr;
  REQUIRE(x3d_session_find_def(session, "S", &sensor) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, sensor, "finalText", &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  const auto *text = static_cast<const x3d_string *>(view.data);
  CHECK(std::string(text->data, text->size) == "\xC3\xA9");
  x3d_field_value_free(value);
  CHECK(x3d_session_destroy(session) == X3D_OK);

  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  CHECK(x3d_session_string_key(session, X3D_STRING_KEY_TERMINATE) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API exposes inherited keyboard fields and delivers input to one owner") {
  const char xml[] = "<X3D profile='Immersive' version='4.0'><Scene>"
                     "<StringSensor DEF='S'/><KeySensor DEF='K'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  const x3d_node *keys = nullptr, *words = nullptr;
  REQUIRE(x3d_session_find_def(session, "K", &keys) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "S", &words) == X3D_OK);
  const auto booleanField = [&](const x3d_node *node, const char *field) {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, node, field, &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFBOOL);
    const bool result = *static_cast<const uint8_t *>(view.data) != 0;
    x3d_field_value_free(value);
    return result;
  };
  for (const auto *node : {keys, words}) {
    x3d_field_desc desc{};
    REQUIRE(x3d_session_find_field(session, node, "description", &desc, sizeof desc) == X3D_OK);
    CHECK(desc.type == X3D_SFSTRING);
    CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
    REQUIRE(x3d_session_find_field(session, node, "metadata", &desc, sizeof desc) == X3D_OK);
    CHECK(desc.type == X3D_SFNODE);
    CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
    REQUIRE(x3d_session_find_field(session, node, "enabled", &desc, sizeof desc) == X3D_OK);
    CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
    REQUIRE(x3d_session_find_field(session, node, "isActive", &desc, sizeof desc) == X3D_OK);
    CHECK(desc.access == X3D_ACCESS_OUTPUT_ONLY);
    CHECK(booleanField(node, "enabled"));
    CHECK_FALSE(booleanField(node, "isActive"));
  }
  REQUIRE(x3d_session_key_character(session, "a", 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(booleanField(words, "isActive"));
  CHECK_FALSE(booleanField(keys, "enabled"));
  CHECK_FALSE(booleanField(keys, "isActive"));
  const uint8_t enable = 1;
  const x3d_value value{X3D_SFBOOL, 1, &enable};
  REQUIRE(x3d_session_set_field(session, keys, "enabled", &value) == X3D_OK);
  REQUIRE(x3d_session_key_character(session, "b", 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(booleanField(keys, "isActive"));
  CHECK_FALSE(booleanField(words, "enabled"));
  CHECK_FALSE(booleanField(words, "isActive"));
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API reports an Anchor's missing #Viewpoint as a resource diagnostic") {
  const char xml[] = "<X3D><Scene><Viewpoint position='0 0 10'/>"
                     "<Anchor DEF='Link' url='\"#Missing\" \"next.x3d\"'>"
                     "<Shape><Box size='2 2 2'/></Shape></Anchor></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  AnchorLog log;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  options.anchor_user = &log;
  options.anchor_handler = [](void *user, const x3d_anchor_activation *, size_t) {
    ++static_cast<AnchorLog *>(user)->calls;
    return x3d_resource_status{X3D_RESOURCE_STATUS_READY};
  };
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  const auto diagnostics = [&] {
    x3d_resource_diagnostics *list = nullptr;
    REQUIRE(x3d_session_anchor_diagnostics(session, &list) == X3D_OK);
    size_t count = 0;
    REQUIRE(x3d_resource_diagnostics_count(list, &count) == X3D_OK);
    std::string url;
    if (count) {
      x3d_resource_diagnostic d{};
      REQUIRE(x3d_resource_diagnostics_at(list, 0, &d, sizeof d) == X3D_OK);
      CHECK(d.reason == X3D_RESOURCE_REASON_UNRESOLVED);
      url.assign(d.url.data, d.url.size);
    }
    x3d_resource_diagnostics_free(list);
    return std::make_pair(count, url);
  };
  CHECK(diagnostics().first == 0);

  x3d_pointer p = pointerAt(0.5f, 0.5f, 0, 0, 10, true);
  REQUIRE(x3d_session_set_pointer(session, &p) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  p.button = 0;
  REQUIRE(x3d_session_set_pointer(session, &p) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK);
  CHECK(log.calls == 1);
  const auto [count, url] = diagnostics();
  CHECK(count == 1);
  CHECK(url == "#Missing");
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

namespace {
// A session on an inline XML world, with navigation input and Scripts.
x3d_session *interactiveSession(std::string_view xml) {
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  options.scripts = x3d_test_build().script_engine ? 1 : 0;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_MODE_NONE) == X3D_OK);
  return session;
}

const x3d_node *defNode(x3d_session *session, const char *name) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, name, &node) == X3D_OK);
  return node;
}

bool boolField(x3d_session *session, const x3d_node *node, const char *field) {
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, node, field, &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  REQUIRE(view.type == X3D_SFBOOL);
  const bool result = *static_cast<const uint8_t *>(view.data) != 0;
  x3d_field_value_free(value);
  return result;
}

std::array<float, 3> vec3Field(x3d_session *session, const x3d_node *node, const char *field) {
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, node, field, &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  REQUIRE(view.type == X3D_SFVEC3F);
  const auto *xyz = static_cast<const float *>(view.data);
  const std::array<float, 3> result{xyz[0], xyz[1], xyz[2]};
  x3d_field_value_free(value);
  return result;
}

void moveTo(x3d_session *session, const x3d_node *node, float z) {
  const float position[] = {0, 0, z};
  const x3d_value value{X3D_SFVEC3F, 1, position};
  REQUIRE(x3d_session_set_field(session, node, "translation", &value) == X3D_OK);
}
} // namespace

// Output collection after each Script callback reads outputOnly and
// inputOutput globals only. An initializeOnly field is seeded once; reading it
// again would convert it (an array of any size) and run any getter the script
// put on it after every callback.
TEST_CASE("C API Script outputs leave initializeOnly globals unread") {
  if (!x3d_test_build().script_engine) return;
  x3d_session *session = interactiveSession(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Transform DEF='Result'/>
      <Script DEF='Counter'>
        <field name='samples' type='MFFloat' accessType='initializeOnly' value='1 2'/>
        <field name='out' type='SFVec3f' accessType='outputOnly'/>
        <![CDATA[ecmascript:
          var reads = 0;
          function initialize() {
            var stored = samples;
            Object.defineProperty(this, 'samples', {get: function() { ++reads; return stored; }});
          }
          function prepareEvents() {
            var data = samples;  // the only read: once per tick
            data[0] += 1;        // in place
            out = new SFVec3f(data[0], reads, data[1]);
          }
        ]]>
      </Script>
      <ROUTE fromNode='Counter' fromField='out' toNode='Result' toField='set_translation'/>
    </Scene></X3D>)");
  const x3d_node *result = defNode(session, "Result");
  for (int tick = 0; tick <= 4; ++tick) {
    CAPTURE(tick);
    REQUIRE(x3d_session_tick(session, tick) == X3D_OK);
    // The ROUTE delivers every tick's output; reads counts the script's own.
    const auto xyz = vec3Field(session, result, "translation");
    CHECK(xyz[0] == static_cast<float>(tick + 2));
    CHECK(xyz[1] == static_cast<float>(tick + 1));
    CHECK(xyz[2] == 2.0f);
  }
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

// §23.4.2: a Collision group moved onto a stationary viewer starts a
// collision (isActive TRUE), and moved away ends it (isActive FALSE).
TEST_CASE("C API Collision reports a group moved onto and away from a still viewer") {
  x3d_session *session = interactiveSession(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Viewpoint position='0 0 5'/>
      <Transform DEF='Mover'><Collision DEF='Contact'><Shape><Box/></Shape></Collision></Transform>
    </Scene></X3D>)");
  const x3d_node *mover = defNode(session, "Mover");
  const x3d_node *contact = defNode(session, "Contact");
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK_FALSE(boolField(session, contact, "isActive"));
  moveTo(session, mover, 3.9f);  // the box's front face 0.1 from the eye
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  CHECK(boolField(session, contact, "isActive"));
  moveTo(session, mover, 0.0f);
  REQUIRE(x3d_session_tick(session, 3) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 4) == X3D_OK);
  CHECK_FALSE(boolField(session, contact, "isActive"));
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

// A scene without Collision nodes skips the resting-contact query; one that
// gains a Collision group at run time, as a dynamically added child, reports
// contacts from the next tick on.
TEST_CASE("C API Collision added at run time reports contacts") {
  if (!x3d_test_build().script_engine) return;
  x3d_session *session = interactiveSession(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Viewpoint position='0 0 5'/>
      <Group DEF='Holder'/>
      <TouchSensor DEF='Seen' enabled='false'/>
      <Script DEF='Builder' directOutput='true'>
        <field name='holder' type='SFNode' accessType='initializeOnly'><Group USE='Holder'/></field>
        <field name='seen' type='SFNode' accessType='initializeOnly'><TouchSensor USE='Seen'/></field>
        <![CDATA[ecmascript:
          var ticks = 0, made = null;
          function prepareEvents() {
            ++ticks;
            if (ticks == 3) {
              made = Browser.createX3DFromString(
                "<Transform translation='0 0 3.9'><Collision><Shape><Box/></Shape></Collision></Transform>");
              Browser.addRoute(made[0].children[0], 'isActive', seen, 'set_enabled');
              holder.addChildren = made;
            } else if (ticks == 6) {
              made[0].translation = new SFVec3f(0, 0, 0);
            }
          }
        ]]>
      </Script>
    </Scene></X3D>)");
  const x3d_node *seen = defNode(session, "Seen");
  for (int tick = 0; tick < 8; ++tick) {
    CAPTURE(tick);
    REQUIRE(x3d_session_tick(session, tick) == X3D_OK);
    if (tick < 2) CHECK_FALSE(boolField(session, seen, "enabled"));
    if (tick == 4) CHECK(boolField(session, seen, "enabled"));
  }
  CHECK_FALSE(boolField(session, seen, "enabled"));
  x3d_buffer log{};
  REQUIRE(x3d_session_script_log(session, &log) == X3D_OK);
  CHECK_MESSAGE(log.size == 0, textOf(log));
  x3d_buffer_free(&log);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API navigation and input calls refuse values that are not finite or in range") {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  const std::string xml = "<X3D profile='Full' version='4.0'><Scene><Viewpoint/><Shape><Box/></Shape></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session *s = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &s) == X3D_OK);
  REQUIRE(x3d_session_tick(s, 0) == X3D_OK);

  double now = 0;
  for (const x3d_nav_mode mode : {X3D_NAV_MODE_NONE, X3D_NAV_MODE_EXAMINE, X3D_NAV_MODE_FLY, X3D_NAV_MODE_WALK, X3D_NAV_MODE_LOOKAT,
                                  X3D_NAV_MODE_EXPLORE}) {
    CAPTURE(mode);
    REQUIRE(x3d_session_set_nav_mode(s, mode) == X3D_OK);
    REQUIRE(x3d_session_tick(s, now += 0.01) == X3D_OK); // the mode used by the last tick
    x3d_navigation_data nav{};
    REQUIRE(x3d_session_navigation(s, &nav, sizeof nav) == X3D_OK);
    CHECK(nav.mode == mode);
  }
  CHECK(x3d_session_set_nav_mode(s, x3d_nav_mode(99)) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_nav_mode(s, X3D_NAV_MODE_SCENE) == X3D_OK);

  for (const float bad : {std::nanf(""), HUGE_VALF, -HUGE_VALF}) {
    CAPTURE(bad);
    CHECK(x3d_session_nav_zoom(s, bad) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_pan(s, bad, 0) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_pan(s, 0, bad) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_move(s, bad, 0, 0) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_move(s, 0, bad, 0) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_move(s, 0, 0, bad) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_look(s, bad, 0) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_look(s, 0, bad) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_look_delta(s, bad, 0) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_nav_look_delta(s, 0, bad) == X3D_ERR_ARGUMENT);
    x3d_pointer good{};
    good.struct_size = sizeof good;
    good.present = 1;
    good.ray_direction[2] = -1;
    REQUIRE(x3d_session_set_pointer(s, &good) == X3D_OK);
    for (float x3d_pointer::*member : {&x3d_pointer::screen_x, &x3d_pointer::screen_y}) {
      x3d_pointer pointer = good;
      pointer.*member = bad;
      CHECK(x3d_session_set_pointer(s, &pointer) == X3D_ERR_ARGUMENT);
    }
    for (int axis = 0; axis < 3; ++axis) {
      x3d_pointer origin = good, direction = good;
      origin.ray_origin[axis] = direction.ray_direction[axis] = bad;
      CHECK(x3d_session_set_pointer(s, &origin) == X3D_ERR_ARGUMENT);
      CHECK(x3d_session_set_pointer(s, &direction) == X3D_ERR_ARGUMENT);
      x3d_pick_query query{};
      query.struct_size = sizeof query;
      query.source = X3D_PICK_RAY;
      query.ray.direction[2] = -1;
      query.ray.origin[axis] = bad;
      size_t count = 0;
      CHECK(x3d_session_pick(s, X3D_VIEW_NONE, &query, nullptr, 0, 0, &count) == X3D_ERR_ARGUMENT);
    }
    float matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    matrix[13] = bad;
    CHECK(x3d_session_set_view_offset(s, matrix) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_set_viewer_pose(s, matrix) == X3D_ERR_ARGUMENT);
  }
  x3d_pick_query query{};
  query.struct_size = sizeof query;
  size_t count = 0;
  query.source = X3D_PICK_RAY;
  CHECK(x3d_session_pick(s, X3D_VIEW_NONE, &query, nullptr, 0, 0, &count) == X3D_ERR_ARGUMENT); // no direction
  query.source = X3D_PICK_PIXEL;
  CHECK(x3d_session_pick(s, X3D_VIEW_NONE, &query, nullptr, 0, 0, &count) == X3D_ERR_ARGUMENT); // no view
  query.source = x3d_pick_source(99);
  CHECK(x3d_session_pick(s, X3D_VIEW_NONE, &query, nullptr, 0, 0, &count) == X3D_ERR_ARGUMENT);

  CHECK(x3d_session_modifier_key(s, 0, 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_modifier_key(s, 4, 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_nav_key(s, x3d_nav_key(99), 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_string_key(s, x3d_string_key(99)) == X3D_ERR_ARGUMENT);
  // One UTF-8 scalar value of each length, then what is not one.
  for (const char *text : {"a", "\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x98\x80", "\xF4\x8F\xBF\xBF"}) {
    CAPTURE(text);
    CHECK(x3d_session_key_character(s, text, 1) == X3D_OK);
  }
  for (const char *text : {"", "ab", "\x80", "\xC0\x80", "\xE0\x80\x80", "\xED\xA0\x80", "\xF0\x80\x80\x80",
                           "\xF4\x90\x80\x80", "\xF5\x80\x80\x80", "\xE2\x82", "\xC3\xA9x"}) {
    CAPTURE(text);
    CHECK(x3d_session_key_character(s, text, 1) == X3D_ERR_ARGUMENT);
  }
  CHECK(x3d_session_tick(s, 1) == X3D_OK);
  CHECK(x3d_session_destroy(s) == X3D_OK);
}

TEST_SUITE_END();
