// What Scripts and the host share through the Browser object, viewpoint steps,
// analog look, the Script time limit and the refresh number of resource requests.
#include "c_api_feed_test_detail.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <iterator>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_browser_state");

namespace {

std::string scene(const std::string &body) {
  return "<X3D version='4.1' profile='Full'><Scene>" + body + "</Scene></X3D>";
}

x3d_session_options sessionOptions() {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  return options;
}

std::string description(x3d_session *s) {
  const char *text = nullptr;
  REQUIRE(x3d_session_description(s, &text) == X3D_OK);
  return text;
}

std::string option(x3d_session *s, const char *name) {
  const char *text = nullptr;
  REQUIRE(x3d_session_browser_option(s, name, &text) == X3D_OK);
  return text;
}

int64_t bound(x3d_session *s) {
  x3d_navigation_data nav{};
  REQUIRE(x3d_session_navigation(s, &nav, sizeof nav) == X3D_OK);
  return nav.bound_viewpoint;
}

} // namespace

TEST_CASE("the description, options and rendering properties go both ways") {
  if (!x3d_test_build().script_engine) return;
  x3d_rendering_properties drawn{};
  drawn.struct_size = sizeof drawn;
  drawn.max_texture_width = 1024;
  drawn.max_texture_height = 512;
  drawn.antialiased = 1;
  const x3d_browser_option offered[] = {{"TextureQuality", "HIGH"}, {"Shadows", "FALSE"}};
  auto options = sessionOptions();
  options.scripts = 1;
  options.rendering_properties = &drawn;
  const std::string xml = scene(R"(<Script><field name='go' type='SFTime' accessType='inputOnly'/><![CDATA[ecmascript:
    function initialize() {
      var B = Browser, p = B.renderingProperties;
      B.description = p.MaxTextureSize + p.AntiAliased + B.setBrowserOption('TextureQuality', 'Low') +
                      B.setBrowserOption('Shading', 'Flat');
    }]]></Script>)");
  options.browser_options = offered;
  options.browser_option_count = 2;
  {
    // Shadows is no option of the standard.
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session *none = nullptr;
    CHECK(x3d_session_create(&doc, &options, &none) == X3D_ERR_ARGUMENT);
    x3d_doc_free(doc);
  }
  options.browser_option_count = 1;
  Session s(xml, &options);
  CHECK(description(s.session) == "1024x512truetruefalse");
  CHECK(option(s.session, "TextureQuality") == "Low");
  const char *text = nullptr;
  CHECK(x3d_session_browser_option(s.session, "Shading", &text) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_browser_option(s.session, nullptr, &text) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_browser_option(s.session, "Shading", "Sparkling") == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_browser_option(s.session, "Shading", nullptr) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_set_browser_option(s.session, "Shading", "flat") == X3D_OK);
  CHECK(option(s.session, "Shading") == "Flat");
  CHECK(option(s.session, "EnableInlineViewpoints") == "TRUE");
  CHECK(option(s.session, "PrimitiveQuality") == "Medium");

  REQUIRE(x3d_session_set_description(s.session, "mine") == X3D_OK);
  CHECK(description(s.session) == "mine");
  CHECK(x3d_session_set_description(s.session, std::string((64u << 10) + 1, 'x').c_str()) == X3D_ERR_LIMIT);
  CHECK(description(s.session) == "mine");
  CHECK(x3d_session_set_rendering_properties(s.session, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_rendering_properties(s.session, &drawn) == X3D_OK);
}

TEST_CASE("viewpoint steps wrap around and add up within a tick") {
  auto options = sessionOptions();
  options.interaction = X3D_INTERACTION_ALL;
  Session s(scene("<Viewpoint/><Viewpoint/><Viewpoint/>"), &options);
  auto step = [&, time = 0.0](std::vector<x3d_viewpoint_step> steps, int32_t layer = -1) mutable {
    for (const auto one : steps) REQUIRE(x3d_session_change_viewpoint(s.session, one, layer) == X3D_OK);
    REQUIRE(x3d_session_tick(s.session, time += 0.1) == X3D_OK);
    return bound(s.session);
  };
  CHECK(step({}) == 0);
  CHECK(step({X3D_VIEWPOINT_LAST}) == 2);
  CHECK(step({X3D_VIEWPOINT_NEXT}) == 0);
  CHECK(step({X3D_VIEWPOINT_NEXT, X3D_VIEWPOINT_NEXT}, 0) == 2);
  CHECK(step({X3D_VIEWPOINT_FIRST}) == 0);
  CHECK(step({X3D_VIEWPOINT_PREVIOUS}) == 2);
  CHECK(x3d_session_change_viewpoint(s.session, x3d_viewpoint_step(0), -1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_change_viewpoint(s.session, x3d_viewpoint_step(5), -1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_change_viewpoint(s.session, X3D_VIEWPOINT_NEXT, 1) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_change_viewpoint(s.session, X3D_VIEWPOINT_NEXT, -2) == X3D_ERR_NOT_FOUND);
}

TEST_CASE("a held look turns the view") {
  auto options = sessionOptions();
  options.interaction = X3D_INTERACTION_ALL;
  Session s(scene("<NavigationInfo type='\"FLY\"'/><Viewpoint/>"), &options);
  REQUIRE(x3d_session_tick(s.session, 0.1) == X3D_OK);
  REQUIRE(x3d_session_nav_look(s.session, 1, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 0.35) == X3D_OK);
  x3d_camera_data camera{};
  REQUIRE(x3d_session_camera(s.session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[2] == doctest::Approx(-std::sin(0.5)).epsilon(1e-3)); // 2 radians per second
}

TEST_CASE("the user moves on in a scene held at one time") {
  auto options = sessionOptions();
  options.interaction = X3D_INTERACTION_ALL;
  Session s(scene("<NavigationInfo type='\"FLY\"' speed='2'/><Viewpoint position='0 0 9'/>"), &options);
  x3d_camera_data camera{};
  REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
  REQUIRE(x3d_session_set_nav_key(s.session, X3D_NAV_KEY_FORWARD, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
  REQUIRE(x3d_session_camera(s.session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-9));
  REQUIRE(x3d_session_advance_viewer(s.session, 0.5) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
  REQUIRE(x3d_session_camera(s.session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-8));
  CHECK(x3d_session_advance_viewer(s.session, 0) == X3D_OK);
  for (const double bad : {-1.0, std::nan(""), HUGE_VAL})
    CHECK(x3d_session_advance_viewer(s.session, bad) == X3D_ERR_ARGUMENT);
}

TEST_CASE("levelling turns the camera to the horizon") {
  auto options = sessionOptions();
  options.interaction = X3D_INTERACTION_ALL;
  Session s(scene("<Viewpoint orientation='1 0 1 -0.8'/>"), &options);
  REQUIRE(x3d_session_tick(s.session, 0.1) == X3D_OK);
  REQUIRE(x3d_session_nav_level(s.session) == X3D_OK);
  REQUIRE(x3d_session_tick(s.session, 0.2) == X3D_OK);
  x3d_camera_data camera{};
  REQUIRE(x3d_session_camera(s.session, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[5] == doctest::Approx(1)); // the world's up is the picture's
}

TEST_CASE("the user's speed, collision and object to view reach the camera") {
  auto options = sessionOptions();
  options.interaction = X3D_INTERACTION_ALL;
  Session s(scene("<NavigationInfo type='\"FLY\"' speed='2' transitionType='\"TELEPORT\"'/>"
                  "<Viewpoint position='0 0 0'/>"
                  "<Transform translation='0 0 -5'><Shape><Box/></Shape></Transform>"), &options);
  x3d_camera_data camera{};
  const auto tick = [&](double time) {
    REQUIRE(x3d_session_tick(s.session, time) == X3D_OK);
    REQUIRE(x3d_session_camera(s.session, &camera, sizeof camera) == X3D_OK);
  };
  tick(0.1);
  // Through the box, at five times the scene's speed.
  REQUIRE(x3d_session_set_nav_collision(s.session, 0) == X3D_OK);
  REQUIRE(x3d_session_set_nav_speed(s.session, 5) == X3D_OK);
  REQUIRE(x3d_session_nav_move(s.session, 1, 0, 0) == X3D_OK);
  tick(1.1);
  CHECK(camera.view[14] == doctest::Approx(10));
  for (const float bad : {0.0f, -1.0f, HUGE_VALF, std::nanf("")})
    CHECK(x3d_session_set_nav_speed(s.session, bad) == X3D_ERR_ARGUMENT);

  // Back to the box, its bounding sphere across the view.
  x3d_pointer pointer{};
  pointer.struct_size = sizeof pointer;
  pointer.present = 1;
  pointer.ray_origin[2] = -10;
  pointer.ray_direction[2] = 1;
  REQUIRE(x3d_session_nav_move(s.session, 0, 0, 0) == X3D_OK);
  REQUIRE(x3d_session_set_pointer(s.session, &pointer) == X3D_OK);
  REQUIRE(x3d_session_nav_view_object(s.session) == X3D_OK);
  tick(1.2);
  CHECK(camera.view[10] == doctest::Approx(-1));
  CHECK(camera.view[14] == doctest::Approx(-5 - std::sqrt(3.0) / std::tan(0.3926991)).epsilon(1e-3));
}

TEST_CASE("script_tick_budget_ms spreads busy Scripts over ticks") {
  if (!x3d_test_build().script_engine) return;
  std::string body = "<TimeSensor DEF='T' loop='true'/>";
  constexpr int kScripts = 8;
  for (int i = 0; i < kScripts; ++i) {
    const std::string def = "S" + std::to_string(i);
    body += "<Script DEF='" + def + "'><field name='go' type='SFTime' accessType='inputOnly'/><![CDATA[ecmascript:"
            "function go(v, t) { for (;;) {} }]]></Script>"
            "<ROUTE fromNode='T' fromField='time' toNode='" + def + "' toField='go'/>";
  }
  auto options = sessionOptions();
  options.scripts = 1;
  options.script_call_budget_ms = 40; // each go() ends there
  const auto slowest = [&](uint32_t budget) {
    options.script_tick_budget_ms = budget;
    Session s(scene(body), &options);
    std::chrono::steady_clock::duration least = std::chrono::hours(1);
    for (int i = 1; i <= 4; ++i) {
      const auto start = std::chrono::steady_clock::now();
      REQUIRE(x3d_session_tick(s.session, 0.1 * i) == X3D_OK);
      least = std::min(least, std::chrono::steady_clock::now() - start);
    }
    return least;
  };
  CHECK(slowest(0) >= std::chrono::milliseconds(40 * kScripts));
  CHECK(slowest(20) < std::chrono::milliseconds(40 * kScripts)); // about one Script's 40 ms
}

namespace {
struct Requests {
  std::vector<uint64_t> refreshes;
  bool pending = false;
};
x3d_resource_status refreshOf(void *user, const char *, x3d_resource_kind, x3d_resource_reply *reply) {
  auto &requests = *static_cast<Requests *>(user);
  uint64_t refresh = 99;
  if (x3d_resource_reply_refresh(reply, &refresh) != X3D_OK) return X3D_RESOURCE_STATUS_FAILED;
  if (x3d_resource_reply_refresh(reply, nullptr) != X3D_ERR_ARGUMENT) return X3D_RESOURCE_STATUS_FAILED;
  requests.refreshes.push_back(refresh);
  if (requests.pending) return X3D_RESOURCE_STATUS_PENDING;
  const std::string text = scene("<Group/>");
  return x3d_resource_reply_data(reply, reinterpret_cast<const uint8_t *>(text.data()), text.size()) == X3D_OK
             ? X3D_RESOURCE_STATUS_READY
             : X3D_RESOURCE_STATUS_FAILED;
}
x3d_resource_status decodeRefresh(void *user, const char *, const char *, x3d_texture_pixels *out) {
  static_cast<Requests *>(user)->refreshes.push_back(out->refresh);
  static const uint8_t white[4] = {255, 255, 255, 255};
  out->rgba = white;
  out->width = out->height = 1;
  return X3D_RESOURCE_STATUS_READY;
}
} // namespace

TEST_CASE("a request made by an autoRefresh carries its number") {
  Requests inlines, images;
  auto options = sessionOptions();
  options.resource_handler = refreshOf;
  options.resource_user = &inlines;
  options.texture_decoder = decodeRefresh;
  options.texture_decoder_user = &images;
  Session s(scene("<Inline url='\"cam.x3d\"' autoRefresh='1'/>"
                  "<Shape><Appearance><ImageTexture url='\"cam.png\"' autoRefresh='1'/></Appearance><Box/></Shape>"),
            &options);
  const auto at = [&](double time) {
    REQUIRE(x3d_session_tick(s.session, time) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
    x3d_delta_free(delta);
    return std::pair{std::exchange(inlines.refreshes, {}), std::exchange(images.refreshes, {})};
  };
  auto [first, image] = at(0.1);
  for (const auto r : first) CHECK(r == 0);
  for (const auto r : image) CHECK(r == 0);
  inlines.pending = true;
  std::tie(first, image) = at(1.2);
  REQUIRE_FALSE(first.empty());
  REQUIRE_FALSE(image.empty());
  const uint64_t refresh = first.front();
  CHECK(refresh > 0);
  CHECK(image.front() > 0);
  std::tie(first, image) = at(1.4); // asked again while it is pending
  for (const auto r : first) CHECK(r == refresh);
  inlines.pending = false;
  at(1.5);
  std::tie(first, image) = at(2.6);
  REQUIRE_FALSE(first.empty());
  CHECK(first.front() > refresh);
}

TEST_CASE("start_time is the time Scripts initialize at and the earliest tick") {
  auto options = sessionOptions();
  options.start_time = std::nan("");
  x3d_session *none = nullptr;
  x3d_doc *doc = nullptr;
  const auto load = [](const std::string &text, x3d_doc **out) {
    return x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(text.data()), text.size(), nullptr, out);
  };
  REQUIRE(load(scene(""), &doc) == X3D_OK);
  CHECK(x3d_session_create(&doc, &options, &none) == X3D_ERR_ARGUMENT);
  x3d_doc_free(doc);

  if (!x3d_test_build().script_engine) return;
  const std::string clocks =
      scene("<TimeSensor DEF='Once'/>"
            "<Script DEF='S'><field name='ran' type='SFBool' accessType='inputOnly'/><![CDATA[ecmascript:"
            "function initialize() { Browser.setDescription(String(new Date().getUTCFullYear())); }"
            "function ran() { Browser.setDescription('ran'); }]]></Script>"
            "<ROUTE fromNode='Once' fromField='isActive' toNode='S' toField='ran'/>");
  options.start_time = 1.7e9;
  options.scripts = 1;
  REQUIRE(load(clocks, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  CHECK(x3d_session_tick(session, 1.0) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_tick(session, 1.7e9) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1.7e9 + 0.5) == X3D_OK);
  CHECK(description(session) == "2023"); // the one-shot clock ended in 1970
  x3d_session_destroy(session);
}

TEST_SUITE_END();
