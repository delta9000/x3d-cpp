// Each limit and engine setting of x3d_load_options, x3d_session_options
// changes what the session does, and 0 keeps the SDK default.
#include "c_api_feed_test_detail.hpp"

#include <cmath>
#include <limits>
#include <string>
#include <utility>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_settings");

namespace {

constexpr char kShape[] = "<Shape><Sphere/></Shape><Shape><Cylinder/></Shape>";

x3d_session_options sessionOptions() {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  return options;
}

std::string scene(const std::string &body, const std::string &head = "") {
  return "<X3D version='4.1' profile='Full'>" + head + "<Scene>" + body + "</Scene></X3D>";
}

// `instances` copies of a PROTO whose body holds 100 points (1200 bytes).
std::string library(int instances) {
  std::string points;
  for (int i = 0; i < 100; ++i) points += "0 0 0 ";
  std::string body = "<ProtoDeclare name='Cloud'><ProtoBody><Shape><PointSet><Coordinate point='" +
                     points + "'/></PointSet></Shape></ProtoBody></ProtoDeclare>";
  for (int i = 0; i < instances; ++i) body += "<ProtoInstance name='Cloud'/>";
  return scene(body);
}

size_t vertices(const Session &s, uint32_t item) {
  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, item, &mesh) == X3D_OK);
  x3d_mesh_data data{};
  REQUIRE(x3d_mesh_view(mesh, &data, sizeof data) == X3D_OK);
  const size_t count = data.vertex_count;
  x3d_mesh_free(mesh);
  return count;
}

float number(x3d_session *session, const char *def, const char *field, int component) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, node, field, &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  const float out = static_cast<const float *>(view.data)[component];
  x3d_field_value_free(value);
  return out;
}

std::string scriptLog(x3d_session *session) {
  x3d_buffer log{};
  REQUIRE(x3d_session_script_log(session, &log) == X3D_OK);
  std::string text(reinterpret_cast<const char *>(log.data), log.size);
  x3d_buffer_free(&log);
  return text;
}

} // namespace

TEST_CASE("max_cloned_field_bytes bounds the field data PROTO instances copy") {
  const std::string xml = library(10); // copies 12,000 bytes
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.max_cloned_field_bytes = 6000;
  x3d_doc *doc = nullptr;
  CHECK(x3d_test_load_with(xml.data(), xml.size(), &options, &doc) == X3D_ERR_LIMIT);
  CHECK(std::string(x3d_last_error()).find("maxClonedFieldBytes") != std::string::npos);
  options.max_cloned_field_bytes = 1u << 20;
  REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &options, &doc) == X3D_OK);
  x3d_doc_free(doc);
  // A host built before the member keeps the default.
  options.max_cloned_field_bytes = 6000;
  options.struct_size = offsetof(x3d_load_options, max_cloned_field_bytes);
  REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &options, &doc) == X3D_OK);
  x3d_doc_free(doc);
}

TEST_CASE("A session applies its document's load limits to what it loads later") {
  const std::string child = library(10);
  struct Host {
    const std::string &bytes;
    bool ready = false;
  } host{child};
  x3d_load_options load{};
  load.struct_size = sizeof load;
  load.resource_user = &host;
  load.resource_handler = [](void *user, const char *, x3d_resource_kind,
                             x3d_resource_reply *reply) -> x3d_resource_status {
    const auto &h = *static_cast<Host *>(user);
    if (!h.ready) return X3D_RESOURCE_STATUS_PENDING;
    return x3d_test_reply(reply, h.bytes.data(), h.bytes.size());
  };
  bool fits = false;
  SUBCASE("past the limit") {}
  SUBCASE("within the limit") { fits = true; }
  load.max_cloned_field_bytes = fits ? 1u << 20 : 6000;

  SUBCASE("an Inline") {
    const std::string xml = scene("<Inline url='\"child.x3d\"'/>");
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &load, &doc) == X3D_OK);
    auto options = sessionOptions();
    options.resource_handler = load.resource_handler;
    options.resource_user = &host;
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    host.ready = true;
    REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
    CHECK(changes.added.count == (fits ? 10u : 0u));
    x3d_delta_free(delta);
    CHECK(x3d_session_destroy(session) == X3D_OK);
  }
  SUBCASE("deferred EXTERNPROTO instances") {
    std::string body = "<ExternProtoDeclare name='Cloud' url='\"child.x3d#Cloud\"'/>";
    for (int i = 0; i < 10; ++i) body += "<ProtoInstance name='Cloud'/>";
    const std::string xml = scene(body);
    load.defer_extern_protos = 1;
    // The library itself copies nothing here.
    const std::string declaration = library(0);
    Host protoHost{declaration};
    load.resource_user = &protoHost;
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &load, &doc) == X3D_OK);
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
    protoHost.ready = true;
    REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
    CHECK(changes.added.count == (fits ? 10u : 5u));
    x3d_delta_free(delta);
    CHECK(x3d_session_destroy(session) == X3D_OK);
  }
  SUBCASE("the text of x3d_session_create_nodes") {
    const std::string xml = scene("");
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &load, &doc) == X3D_OK);
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
    const x3d_node *made[16];
    size_t count = 0;
    CHECK(x3d_session_create_nodes(session, child.c_str(), made, 16, &count) ==
          (fits ? X3D_OK : X3D_ERR_LIMIT));
    CHECK(count == (fits ? 10u : 0u));
    CHECK(x3d_session_destroy(session) == X3D_OK);
  }
}

TEST_CASE("A gzipped file loads with extensions") {
  if (!(x3d_test_build().features & X3D_FEATURE_EXTENSIONS)) return;
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.extensions = 1;
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_file(X3D_C_TEST_GZIP, &options, &doc) == X3D_OK);
  x3d_doc_free(doc);
  options.max_input_bytes = 64;
  CHECK(x3d_doc_load_file(X3D_C_TEST_GZIP, &options, &doc) == X3D_ERR_LIMIT);
  options.max_input_bytes = 0;
  CHECK(x3d_doc_load_file("no-such-file.x3d", &options, &doc) == X3D_ERR_IO);
}

TEST_CASE("Tessellation and extraction limits reach the extractor") {
  const std::string xml = scene(kShape);
  const Session plain(xml);
  auto options = sessionOptions();
  SUBCASE("counts") {
    options.sphere_rings = 32;
    options.radial_slices = 48;
    const Session fine(xml, &options);
    CHECK(vertices(fine, fine.items[0]) > vertices(plain, plain.items[0]));
    CHECK(vertices(fine, fine.items[1]) > vertices(plain, plain.items[1]));
    options.sphere_rings = 0;
    options.sphere_segments = 32;
    const Session wide(xml, &options);
    CHECK(vertices(wide, wide.items[0]) > vertices(plain, plain.items[0]));
  }
  SUBCASE("a count past 4096 is refused and keeps the document") {
    options.radial_slices = 4097;
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) ==
            X3D_OK);
    x3d_session *session = nullptr;
    CHECK(x3d_session_create(&doc, &options, &session) == X3D_ERR_ARGUMENT);
    CHECK(doc != nullptr);
    x3d_doc_free(doc);
  }
  SUBCASE("max_mesh_vertices leaves a larger geometry out") {
    const std::string mixed = scene(std::string(kShape) + "<Shape><Text string='\"ABCDEFGH\"'/></Shape>"
                                    "<Shape><Box/></Shape>");
    CHECK(Session(mixed).items.size() == 4);
    options.max_mesh_vertices = 30; // Text has 32, Box 36
    const Session capped(mixed, &options);
    CHECK(capped.items.empty());
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(capped.session, X3D_VIEW_NONE, &delta) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
    CHECK(changes.truncated == 1);
    x3d_delta_free(delta);
  }
  SUBCASE("max_scene_vertices leaves out what no longer fits") {
    const std::string boxes = scene("<Shape><Box size='1 1 1'/></Shape><Shape><Box size='2 1 1'/></Shape>");
    CHECK(Session(boxes).items.size() == 2);
    options.max_scene_vertices = 40; // a Box has 36
    CHECK(Session(boxes, &options).items.size() == 1);
  }
  SUBCASE("max_walk_visits truncates the snapshot") {
    options.max_walk_visits = 1;
    const Session cut(xml, &options);
    CHECK(cut.items.size() < plain.items.size());
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(cut.session, X3D_VIEW_NONE, &delta) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
    CHECK(changes.truncated == 1);
    x3d_delta_free(delta);
  }
}

TEST_CASE("Script limits and the browser name reach the linked engine") {
  if (!x3d_test_build().script_engine) return;
  auto options = sessionOptions();
  options.scripts = 1;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  const auto run = [&](const std::string &program) {
    const std::string xml = scene("<Script><![CDATA[ecmascript: function initialize() {" + program +
                                  "}]]></Script>");
    const Session s(xml, &options);
    return scriptLog(s.session);
  };
  SUBCASE("browser name and version") {
    const char print[] = "Browser.print(Browser.getName() + '/' + Browser.getVersion());";
    CHECK(run(print).find("x3d-cpp/4.1") != std::string::npos);
    options.browser_name = "Host";
    options.browser_version = "9.9";
    CHECK(run(print).find("Host/9.9") != std::string::npos);
  }
  SUBCASE("call budget") {
    // Script time does not advance during a call, so the work is a count.
    const char spin[] = "var n = 0; for (var i = 0; i < 1000000; ++i) n += i; Browser.print('finished');";
    options.script_call_budget_ms = 1;
    CHECK(run(spin).find("finished") == std::string::npos);
    options.script_call_budget_ms = UINT32_MAX;
    CHECK(run(spin).find("finished") != std::string::npos);
  }
  SUBCASE("memory") {
    const char fill[] = "var a = []; for (var i = 0; i < 300000; ++i) a.push('x' + i);"
                        " Browser.print('finished');";
    CHECK(run(fill).find("finished") != std::string::npos);
    options.script_memory_bytes = 2u << 20;
    CHECK(run(fill).find("finished") == std::string::npos);
    options.script_memory_bytes = 0;
    options.script_total_memory_bytes = 2u << 20;
    CHECK(run(fill).find("finished") == std::string::npos);
    options.script_memory_bytes = options.script_total_memory_bytes = UINT64_MAX;
    CHECK(run(fill).find("finished") != std::string::npos);
  }
}

TEST_CASE("Physics clock and capacity reach the engine") {
  if (!x3d_test_build().physics_backend) return;
  std::string bodies;
  for (int i = 0; i < 3; ++i)
    bodies += "<RigidBody DEF='B" + std::to_string(i) + "' containerField='bodies' position='" +
              std::to_string(3 * i) + " 100 0'><CollidableShape containerField='geometry'>"
              "<Shape containerField='shape'><Sphere/></Shape></CollidableShape></RigidBody>";
  const std::string xml = scene("<RigidBodyCollection>" + bodies + "</RigidBodyCollection>");
  auto options = sessionOptions();
  // How far B0 falls in one tick of a second.
  const auto fall = [&] {
    const Session s(xml, &options);
    REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
    return 100 - number(s.session, "B0", "position", 1);
  };
  SUBCASE("clock") {
    const float plain = fall(); // a tick integrates 0.25 s
    CHECK(plain == doctest::Approx(0.5f * 9.8f * 0.25f * 0.25f).epsilon(0.1));
    options.physics_max_frame = 1;
    CHECK(fall() == doctest::Approx(plain).epsilon(0.3)); // still 16 steps
    options.physics_max_substeps = 100;
    CHECK(fall() == doctest::Approx(0.5f * 9.8f).epsilon(0.1));
    options.physics_fixed_step = 0.5; // two steps of semi-implicit Euler
    CHECK(fall() == doctest::Approx(0.75f * 9.8f).epsilon(0.1));
  }
  SUBCASE("capacity") {
    options.physics_max_bodies = 1;
    options.physics_worker_threads = 2;
    const Session s(xml, &options);
    REQUIRE(x3d_session_tick(s.session, 1) == X3D_OK);
    size_t simulated = 0;
    for (const char *def : {"B0", "B1", "B2"}) {
      const x3d_node *body = nullptr;
      REQUIRE(x3d_session_find_def(s.session, def, &body) == X3D_OK);
      x3d_body_state state{};
      simulated += x3d_session_body_state(s.session, body, &state, sizeof state) == X3D_OK;
    }
    CHECK(simulated == 1);
  }
  SUBCASE("refused values keep the document") {
    SUBCASE("step") { options.physics_fixed_step = -1; }
    SUBCASE("long step") { options.physics_fixed_step = 1.5; }
    SUBCASE("frame") { options.physics_max_frame = std::numeric_limits<double>::quiet_NaN(); }
    SUBCASE("bodies") { options.physics_max_bodies = 400001; }
    SUBCASE("threads") { options.physics_worker_threads = 257; }
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) ==
            X3D_OK);
    x3d_session *session = nullptr;
    CHECK(x3d_session_create(&doc, &options, &session) == X3D_ERR_ARGUMENT);
    CHECK(doc != nullptr);
    x3d_doc_free(doc);
  }
}

TEST_CASE("max_voices keeps the highest-ranked sounds") {
  const auto level = [](uint32_t voices, const std::string &sounds) {
    auto options = sessionOptions();
    options.enable_audio = 1;
    options.max_voices = voices;
    const Session s(scene("<Viewpoint position='0 0 0'/>" + sounds), &options);
    REQUIRE(x3d_session_tick(s.session, 0.2) == X3D_OK);
    std::vector<float> block(1024);
    REQUIRE(x3d_session_render_audio(s.session, block.data(), 1024, 1, 8000) == X3D_OK);
    double energy = 0;
    for (float v : block) energy += double(v) * v;
    return std::sqrt(energy / 1024);
  };
  const std::string one = "<Sound priority='1'><OscillatorSource containerField='children' "
                          "frequency='440' startTime='0.1'/></Sound>";
  const std::string two = one + "<Sound priority='0'><OscillatorSource containerField='children' "
                                "frequency='440' startTime='0.1'/></Sound>";
  CHECK(level(0, two) == doctest::Approx(2 * level(0, one)).epsilon(0.01));
  CHECK(level(1, two) == doctest::Approx(level(0, one)).epsilon(0.01));
}

TEST_CASE("x3d_session_invalidate_text asks for glyphs that failed") {
  struct Host {
    bool installed = false;
  } host;
  auto options = sessionOptions();
  options.glyph_user = &host;
  options.glyph_handler = [](void *user, const x3d_glyph_request *,
                             x3d_glyph_metrics *) -> x3d_glyph_status {
    return static_cast<Host *>(user)->installed ? X3D_GLYPH_READY : X3D_GLYPH_FAILED;
  };
  const Session s(scene("<Shape><Text string='\"AB\"'/></Shape>"), &options);
  CHECK(s.items.empty()); // Text without a glyph is not drawn
  host.installed = true;
  REQUIRE(x3d_session_invalidate_text(s.session) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  REQUIRE(changes.added.count == 1);
  CHECK(vertices(s, changes.added.data[0]) == 8);
  x3d_delta_free(delta);
}

TEST_CASE("x3d_session_invalidate_text follows fonts that leave and return") {
  bool installed = true;
  auto options = sessionOptions();
  options.glyph_user = &installed;
  options.glyph_handler = [](void *user, const x3d_glyph_request *,
                             x3d_glyph_metrics *) -> x3d_glyph_status {
    return *static_cast<bool *>(user) ? X3D_GLYPH_READY : X3D_GLYPH_FAILED;
  };
  const Session s(scene("<Shape><Text string='\"AB\"'/></Shape><Switch DEF='W' whichChoice='0'>"
                        "<Shape><Text string='\"CDE\"'/></Shape></Switch>"),
                  &options);
  REQUIRE(s.items.size() == 2);
  double now = 0;
  const auto choose = [&](int32_t choice) {
    const x3d_node *node = nullptr;
    REQUIRE(x3d_session_find_def(s.session, "W", &node) == X3D_OK);
    const x3d_value value{X3D_SFINT32, 1, &choice};
    REQUIRE(x3d_session_set_field(s.session, node, "whichChoice", &value) == X3D_OK);
  };
  // The added and removed counts of the next delta, after a tick or without one.
  using Counts = std::pair<size_t, size_t>;
  const auto next = [&](bool tick) {
    if (tick) REQUIRE(x3d_session_tick(s.session, ++now) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
    const Counts counts{changes.added.count, changes.removed.count};
    x3d_delta_free(delta);
    return counts;
  };
  const auto fonts = [&](bool on) {
    installed = on;
    REQUIRE(x3d_session_invalidate_text(s.session) == X3D_OK);
  };
  for (const bool tick : {false, true}) {
    fonts(false);
    CHECK(next(tick) == Counts{0, 2});
    fonts(true);
    CHECK(next(tick) == Counts{2, 0});
  }
  // A Text that the Switch dropped while it had no glyph stays out.
  fonts(false);
  CHECK(next(true) == Counts{0, 2});
  choose(-1);
  CHECK(next(true) == Counts{0, 0});
  fonts(true);
  CHECK(next(true) == Counts{1, 0});
  choose(0);
  CHECK(next(true) == Counts{1, 0});
}

TEST_CASE("x3d_world_document keeps the extensions of its session") {
  const auto build = x3d_test_build();
  if (!build.script_engine || !(build.features & X3D_FEATURE_EXTENSIONS)) return;
  const std::string xml = scene(
      "<Group DEF='A'/><Script directOutput='true'><![CDATA[ecmascript: function initialize() {"
      " Browser.replaceWorld(new MFNode(Browser.currentScene.getNamedNode('A'))); }]]></Script>");
  bool handler = false;
  SUBCASE("local files") {}
  SUBCASE("resource handler") { handler = true; }
  x3d_load_options load{};
  load.struct_size = sizeof load;
  load.extensions = 1;
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &load, &doc) == X3D_OK);
  x3d_doc *world = nullptr;
  auto options = sessionOptions();
  options.scripts = 1;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  options.browser_user = &world;
  options.browser_handler = [](void *user, const x3d_browser_request *request) {
    CHECK(x3d_world_document(request->world, static_cast<x3d_doc **>(user)) == X3D_OK);
  };
  if (handler)
    options.resource_handler = [](void *, const char *, x3d_resource_kind,
                                  x3d_resource_reply *) -> x3d_resource_status {
      return X3D_RESOURCE_STATUS_FAILED;
    };
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  REQUIRE(world != nullptr);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  REQUIRE(x3d_session_create(&world, nullptr, &session) == X3D_OK);
  x3d_diagnostics *room = nullptr;
  CHECK(x3d_session_room_diagnostics(session, &room) == X3D_OK);
  x3d_diagnostics_free(room);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("x3d_session_set_layer_rays gives each layer its own ray") {
  // The same cursor position: layer 1 looks at the origin, layer 2 along x = 50.
  const std::string xml = scene(
      "<LayerSet activeLayer='1' order='1 2'>"
      "<Layer><Viewpoint position='0 0 10'/></Layer>"
      "<Layer><Viewpoint position='50 0 10'/><Transform translation='50 0 0'>"
      "<TouchSensor/><Shape><Box/></Shape></Transform></Layer></LayerSet>");
  auto options = sessionOptions();
  options.interaction = X3D_INTERACTION_SENSORS;
  const Session s(xml, &options);
  x3d_pointer pointer{};
  pointer.struct_size = sizeof pointer;
  pointer.present = 1;
  pointer.ray_origin[2] = 10;
  pointer.ray_direction[2] = -1;
  REQUIRE(x3d_session_set_pointer(s.session, &pointer) == X3D_OK);
  x3d_layer_ray rays[2]{};
  for (int i = 0; i < 2; ++i) {
    rays[i].struct_size = sizeof rays[i];
    rays[i].layer = i + 1;
    rays[i].ray_origin[0] = 50.0f * i;
    rays[i].ray_origin[2] = 10;
    rays[i].ray_direction[2] = -1;
    rays[i].pick_distance = std::numeric_limits<float>::infinity();
  }
  const auto hit = [&] {
    x3d_pointer_target target{};
    REQUIRE(x3d_session_pointer_target(s.session, &target, sizeof target) == X3D_OK);
    return target.sensor == 1;
  };
  const auto set = [&] { return x3d_session_set_layer_rays(s.session, rays, 2); };
  CHECK_FALSE(hit());
  REQUIRE(set() == X3D_OK);
  CHECK(hit());
  REQUIRE(x3d_session_set_pointer(s.session, &pointer) == X3D_OK);
  CHECK(hit());
  rays[1].pick_distance = 5; // the box is 9 away
  REQUIRE(set() == X3D_OK);
  CHECK_FALSE(hit());
  rays[1].pick_distance = std::numeric_limits<float>::infinity();
  REQUIRE(set() == X3D_OK);

  rays[1].layer = 7;
  CHECK(set() == X3D_ERR_ARGUMENT);
  rays[1].layer = 2;
  rays[1].ray_origin[0] = std::numeric_limits<float>::quiet_NaN();
  CHECK(set() == X3D_ERR_ARGUMENT);
  rays[1].ray_origin[0] = 50;
  rays[1].pick_distance = std::numeric_limits<float>::quiet_NaN();
  CHECK(set() == X3D_ERR_ARGUMENT);
  rays[1].pick_distance = -1;
  CHECK(set() == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_layer_rays(s.session, nullptr, 1) == X3D_ERR_ARGUMENT);
  CHECK(hit()); // a refused call keeps the last rays
  REQUIRE(x3d_session_set_layer_rays(s.session, nullptr, 0) == X3D_OK);
  CHECK_FALSE(hit());

  const Session passive(xml);
  CHECK(x3d_session_set_layer_rays(passive.session, rays, 2) == X3D_ERR_UNSUPPORTED);
}

TEST_SUITE_END();
