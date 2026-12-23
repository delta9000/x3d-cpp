#include "doctest/doctest.h"
#include "c_api_test_calls.hpp"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <thread>

TEST_SUITE_BEGIN("c_api_work_limits");

namespace {
// PROTO Pk instantiates P(k-1) ten times: P7 expands to 10^7 instances.
std::string protoBomb() {
  std::string xml = "<X3D><Scene><ProtoDeclare name='P0'><ProtoBody><Group/></ProtoBody></ProtoDeclare>";
  for (int k = 1; k <= 7; ++k) {
    xml += "<ProtoDeclare name='P" + std::to_string(k) + "'><ProtoBody><Group>";
    for (int i = 0; i < 10; ++i) xml += "<ProtoInstance name='P" + std::to_string(k - 1) + "'/>";
    xml += "</Group></ProtoBody></ProtoDeclare>";
  }
  return xml + "<ProtoInstance name='P7'/></Scene></X3D>";
}
} // namespace

TEST_CASE("C API load options: cancel, timeout and work limits") {
  static const auto payload = protoBomb();
  std::string_view bomb = payload;
  x3d_doc *doc = nullptr;
  x3d_load_options options{};
  options.struct_size = sizeof options;

  SUBCASE("a requested cancel stops the load") {
    x3d_cancel *cancel = nullptr;
    REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
    x3d_cancel_request(cancel);
    options.cancel = cancel;
    CHECK(x3d_test_load_with(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_CANCELLED);
    CHECK(doc == nullptr);
    x3d_cancel_reset(cancel);
    const char small[] = "<X3D><Scene><Group/></Scene></X3D>";
    CHECK(x3d_test_load_with(small, sizeof small - 1, &options, &doc) == X3D_OK);
    x3d_doc_free(doc);
    x3d_cancel_free(cancel);
  }
  SUBCASE("a cancel requested from another thread stops a running load") {
    x3d_cancel *cancel = nullptr;
    REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
    options.cancel = cancel;
    // Fetch the same payload as an Inline. The callback runs during the
    // load, so the other thread can cancel without guessing when it started.
    bomb = R"(<X3D><Scene><Inline url='"payload.x3d"'/></Scene></X3D>)";
    options.resource_user = cancel;
    options.resource_handler = [](void *user, const char *, x3d_resource_kind,
                                  x3d_resource_reply *reply) -> x3d_resource_status {
      std::thread watchdog(x3d_cancel_request, static_cast<x3d_cancel *>(user));
      watchdog.join();
      return x3d_test_reply(reply, payload.data(), payload.size());
    };
    const auto start = std::chrono::steady_clock::now();
    CHECK(x3d_test_load_with(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_CANCELLED);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(30));
    x3d_cancel_free(cancel);
  }
  SUBCASE("a timeout stops the load") {
    options.timeout_seconds = 0.05;
    const auto start = std::chrono::steady_clock::now();
    CHECK(x3d_test_load_with(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_CANCELLED);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(30));
    CHECK(std::string(x3d_last_error()).find("deadline") != std::string::npos);
  }
  SUBCASE("a work limit stops the load") {
    options.max_proto_instances = 1000;
    CHECK(x3d_test_load_with(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_LIMIT);
    CHECK(std::string(x3d_last_error()).find("maxProtoInstances") != std::string::npos);
  }
  SUBCASE("file loads take the same options") {
    const auto path = std::filesystem::temp_directory_path() / "x3d_c_load_options.x3d";
    { std::FILE *f = std::fopen(path.string().c_str(), "wb"); REQUIRE(f);
      std::fwrite(bomb.data(), 1, bomb.size(), f); std::fclose(f); }
    options.max_nodes = 500;
    CHECK(x3d_doc_load_file(path.string().c_str(), &options, &doc) == X3D_ERR_LIMIT);
    CHECK(std::string(x3d_last_error()).find("maxNodes") != std::string::npos);
    std::filesystem::remove(path);
  }
  SUBCASE("an unset struct_size is rejected; a short one keeps defaults") {
    options.struct_size = 0;
    CHECK(x3d_test_load_with(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_ARGUMENT);
    options.struct_size = offsetof(x3d_load_options, max_proto_instances);
    options.max_proto_instances = 1; // past struct_size: not read
    const char small[] = "<X3D><Scene><ProtoDeclare name='Q'><ProtoBody><Group/></ProtoBody>"
                         "</ProtoDeclare><ProtoInstance name='Q'/><ProtoInstance name='Q'/></Scene></X3D>";
    CHECK(x3d_test_load_with(small, sizeof small - 1, &options, &doc) == X3D_OK);
    x3d_doc_free(doc);
  }
}

TEST_CASE("C API session cancel stops ticks and extraction without retiring the session") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'><Shape><Box/></Shape></Transform></Scene></X3D>";
  x3d_cancel *cancel = nullptr;
  REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.cancel = cancel;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  REQUIRE(changes.added.count == 1);
  const uint32_t box = changes.added.data[0];
  x3d_delta_free(delta);

  const x3d_node *root = nullptr;
  REQUIRE(x3d_session_find_def(session, "Root", &root) == X3D_OK);
  x3d_value value{};
  value.type = X3D_SFVEC3F;
  const float moved[3] = {1, 2, 3};
  value.data = moved;
  value.count = 1;
  REQUIRE(x3d_session_post_event(session, root, "translation", &value) == X3D_OK);

  x3d_cancel_request(cancel);
  CHECK(x3d_session_tick(session, 0) == X3D_ERR_CANCELLED);
  CHECK(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_ERR_CANCELLED);
  CHECK(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_ERR_CANCELLED);
  CHECK(std::string(x3d_last_error()).find("snapshot") != std::string::npos);
  // The cancelled snapshot left no live item to read.
  size_t live = 1;
  CHECK(x3d_session_item_count(session, &live) == X3D_OK);
  CHECK(live == 0);
  float world[16];
  CHECK(x3d_session_item_transform(session, box, world) == X3D_ERR_NOT_FOUND);

  x3d_cancel_reset(cancel);
  // The cancelled tick kept the queued event.
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_field_value *read = nullptr;
  REQUIRE(x3d_session_get_field(session, root, "translation", &read) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(read, &view) == X3D_OK);
  CHECK(static_cast<const float *>(view.data)[2] == 3.0f);
  x3d_field_value_free(read);
  CHECK(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_ERR_CANCELLED); // still needs a snapshot
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);
  REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  x3d_cancel_free(cancel);
}

TEST_CASE("C API session cancel from another thread never retires the session") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_cancel *cancel = nullptr;
  REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.cancel = cancel;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  const x3d_node *root = nullptr;
  REQUIRE(x3d_session_find_def(session, "Root", &root) == X3D_OK);
  std::atomic<bool> stop{false};
  std::thread toggler([&] {
    while (!stop.load()) {
      x3d_cancel_request(cancel);
      x3d_cancel_reset(cancel);
    }
  });
  const float moved[3] = {1, 2, 3};
  const x3d_value value{X3D_SFVEC3F, 1, moved};
  int other = 0;
  for (int i = 0; i < 2000 && !other; ++i) {
    REQUIRE(x3d_session_set_field(session, root, "translation", &value) == X3D_OK);
    const x3d_status status = x3d_session_tick(session, 0.01 * i);
    if (status != X3D_OK && status != X3D_ERR_CANCELLED) other = status;
  }
  stop = true;
  toggler.join();
  CHECK(other == 0);
  x3d_cancel_reset(cancel);
  CHECK(x3d_session_tick(session, 100) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  x3d_cancel_free(cancel);
}

TEST_CASE("C API viewpoint calls survive a scene deeper than the nesting limit") {
  if (!x3d_test_build().script_engine) return;
  // A Script nests 12000 Groups; the walk stops at the nesting limit.
  const char text[] =
      "#X3D V4.0 utf8\nPROFILE Immersive\nViewpoint {}\nDEF Root Group {}\n"
      "Script { directOutput TRUE inputOutput SFNode root USE Root url \"ecmascript:"
      " function initialize() { var top = Browser.currentScene.createNode('Group'), p = top;"
      " for (var i = 0; i < 12000; ++i) { var g = Browser.currentScene.createNode('Group');"
      " p.children = new MFNode(g); p = g; } root.children = new MFNode(top); }\" }\n";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(text, sizeof text - 1, X3D_ENCODING_CLASSIC, nullptr, nullptr, nullptr, &doc) ==
          X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = 1;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  size_t count = 0;
  CHECK(x3d_session_viewpoint_count(session, &count) == X3D_OK);
  CHECK(count == 1);
  x3d_navigation_data nav{};
  CHECK(x3d_session_navigation(session, &nav, sizeof nav) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_SUITE_END();
