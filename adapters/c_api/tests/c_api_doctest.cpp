#include "c_api_test.h"

#include "doctest/doctest.h"
#include "x3d/x3d_c.h"

#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <thread>

TEST_CASE("C API loads, validates and converts documents") {
  CHECK(x3d_c_test_document() == 0);
}
TEST_CASE("C API reads and queues each SF and MF value representation") {
  CHECK(x3d_c_test_values() == 0);
}
TEST_CASE("C API reentrant listeners, routed input and render deltas") {
  CHECK(x3d_c_test_runtime() == 0);
}
TEST_CASE("C API rejects foreign and detached node bindings") {
  CHECK(x3d_c_test_retirement() == 0);
}
TEST_CASE("C API render feed carries attributes, materials, textures, lights and environment") {
  CHECK(x3d_c_test_render_feed() == 0);
}

TEST_CASE("C API enforces session thread affinity and isolates last-error strings") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "Missing", &node) == X3D_ERR_NOT_FOUND);
  const std::string mainError = x3d_last_error();
  x3d_status wrongThreadTick = X3D_OK;
  x3d_status wrongThreadDestroy = X3D_OK;
  std::string initialError, workerError;
  std::thread worker([&] {
    initialError = x3d_last_error();
    wrongThreadTick = x3d_session_tick(session, 0);
    wrongThreadDestroy = x3d_session_destroy(session);
    workerError = x3d_last_error();
  });
  worker.join();
  CHECK(initialError.empty());
  CHECK(wrongThreadTick == X3D_ERR_THREAD);
  CHECK(wrongThreadDestroy == X3D_ERR_THREAD);
  CHECK_FALSE(workerError.empty());
  CHECK(workerError != mainError);
  CHECK(mainError == x3d_last_error());
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API contains native exceptions and retires a partially advanced session") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "Root", &node) == X3D_OK);
  x3d_listener_id id = 0;
  x3d_field_listener listener = [](void *, const x3d_node *, const char *, const x3d_value *) {
    throw std::runtime_error("test callback failure");
  };
  REQUIRE(x3d_session_add_field_listener(session, node, "translation", listener, nullptr, &id) ==
          X3D_OK);
  const float translation[] = {1, 2, 3};
  const x3d_value value{X3D_SFVEC3F, 1, translation};
  REQUIRE(x3d_session_set_field(session, node, "translation", &value) == X3D_OK);
  CHECK(x3d_session_tick(session, 0) == X3D_ERR_INTERNAL);
  CHECK(std::strcmp(x3d_last_error(), "test callback failure") == 0);
  CHECK(x3d_session_tick(session, 1) == X3D_ERR_SESSION_FAILED);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("Deferred C Inline loads retain the document directory and the enclosing tree") {
  namespace fs = std::filesystem;
  struct RestoreDirectory {
    fs::path original = fs::current_path();
    ~RestoreDirectory() { fs::current_path(original); }
  } restore;
  fs::current_path(fs::path(X3D_C_TEST_FIXTURES).parent_path());
  x3d_doc *doc = nullptr;
  SUBCASE("relative file name") {
    REQUIRE(x3d_doc_load_file("fixtures/parent.x3d", &doc) == X3D_OK);
  }
  SUBCASE("relative base for memory and a sibling of a nested document") {
    const char xml[] = R"(<X3D><Scene><Inline DEF="I" url='"sub/deferred.x3d"'/>
      <IMPORT inlineDEF="I" importedDEF="Control" AS="In"/></Scene></X3D>)";
    REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_XML, "fixtures", &doc) == X3D_OK);
  }
  fs::current_path(restore.original);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "In", &node) == X3D_OK);
  uint8_t load = 0;
  x3d_value value{X3D_SFBOOL, 1, &load};
  REQUIRE(x3d_session_set_field(session, node, "load", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  load = 1;
  REQUIRE(x3d_session_set_field(session, node, "load", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
  x3d_render_changes frame{};
  REQUIRE(x3d_delta_view(delta, &frame) == X3D_OK);
  CHECK(frame.added.count == 1);
  x3d_delta_free(delta);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("The C file loader detects gzipped ClassicVRML") {
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_file(X3D_C_TEST_GZIP, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  CHECK(x3d_session_find_def(session, "ViewUpClose", &node) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("An unset author field has no stored value and its session remains usable") {
  const char xml[] = R"(<X3D><Scene><Script DEF="S">
    <field name="signal" type="SFString" accessType="outputOnly"/>
    <field name="count" type="SFInt32" accessType="inputOutput" value="17"/>
    </Script></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "S", &node) == X3D_OK);
  x3d_field_value *field = nullptr;
  CHECK(x3d_session_get_field(session, node, "signal", &field) == X3D_ERR_NOT_READABLE);
  CHECK(field == nullptr);
  REQUIRE(x3d_session_get_field(session, node, "count", &field) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(field, &view) == X3D_OK);
  REQUIRE(view.type == X3D_SFINT32);
  CHECK(*static_cast<const int32_t *>(view.data) == 17);
  x3d_field_value_free(field);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("The C render feed preserves mesh arrays and separates geometry, pose and scene updates") {
  const char xml[] = R"(<X3D><Scene>
    <Background DEF="Sky"/><DirectionalLight DEF="Sun"/>
    <Shape><IndexedFaceSet ccw="false" solid="true" coordIndex="0 1 2 -1">
      <Coordinate DEF="Tri" point="2 0 0  0 3 0  0 0 4"/>
      <Normal vector="-1 0 0  0 -1 0  0 0 -1"/>
    </IndexedFaceSet></Shape>
    <Shape><LineSet vertexCount="2"><Coordinate point="0 0 0  1 0 0"/></LineSet></Shape>
    <Shape><PointSet><Coordinate point="1 2 3"/></PointSet></Shape>
    <HAnimHumanoid>
      <HAnimJoint DEF="Joint" containerField="skeleton" skinCoordIndex="0" skinCoordWeight="1"/>
      <HAnimJoint USE="Joint" containerField="joints"/>
      <Coordinate DEF="Skin" containerField="skinCoord" point="0 0 0  1 0 0  0 1 0"/>
      <Shape containerField="skin"><IndexedFaceSet coordIndex="0 1 2 -1">
        <Coordinate USE="Skin"/></IndexedFaceSet></Shape>
    </HAnimHumanoid></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  auto set = [&](const char *def, const char *name, x3d_value value) {
    const x3d_node *node = nullptr;
    REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
    REQUIRE(x3d_session_set_field(session, node, name, &value) == X3D_OK);
  };
  x3d_delta *snapshot = nullptr;
  REQUIRE(x3d_session_delta(session, &snapshot) == X3D_OK);
  x3d_render_changes frame{};
  REQUIRE(x3d_delta_view(snapshot, &frame) == X3D_OK);
  REQUIRE(frame.added.count == 4);
  const auto *ids = frame.added.data;
  CHECK(frame.camera_changed == 1);
  CHECK(frame.background_changed == 1);
  CHECK(frame.fog_changed == 1);
  CHECK(frame.lights_changed == 1);
  x3d_mesh *original = nullptr;
  REQUIRE(x3d_session_item_mesh(session, ids[0], &original) == X3D_OK);
  x3d_mesh_data before{};
  REQUIRE(x3d_mesh_view(original, &before) == X3D_OK);
  REQUIRE(before.vertex_count == 3);
  REQUIRE(before.index_count == 3);
  CHECK(before.topology == X3D_TRIANGLES);
  CHECK(before.ccw == 0);
  CHECK(before.solid == 1);
  REQUIRE(before.normals != nullptr);
  CHECK(before.positions[0] == 2);
  CHECK(before.normals[0] == -1);
  CHECK(before.normals[4] == -1);
  CHECK(before.indices[2] == 2);
  for (unsigned i = 1; i <= 2; ++i) {
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(session, ids[i], &mesh) == X3D_OK);
    x3d_mesh_data data{};
    REQUIRE(x3d_mesh_view(mesh, &data) == X3D_OK);
    CHECK(data.topology == (i == 1 ? X3D_LINES : X3D_POINTS));
    CHECK(data.normals == nullptr);
    x3d_mesh_free(mesh);
  }
  const float coords[] = {7,0,0, 0,3,0, 0,0,4};
  const float rotation[] = {0,0,1,1};
  set("Tri", "point", {X3D_MFVEC3F, 3, coords});
  set("Joint", "rotation", {X3D_SFROTATION, 1, rotation});
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(session, &delta) == X3D_OK);
  REQUIRE(x3d_delta_view(delta, &frame) == X3D_OK);
  REQUIRE(frame.updated_geometry.count == 1);
  CHECK(frame.updated_geometry.data[0] == ids[0]);
  REQUIRE(frame.updated_skin_pose.count == 1);
  CHECK(frame.updated_skin_pose.data[0] == ids[3]);
  CHECK(frame.background_changed == 0);
  CHECK(frame.lights_changed == 0);
  x3d_delta_free(delta);
  x3d_mesh *updated = nullptr;
  REQUIRE(x3d_session_item_mesh(session, ids[0], &updated) == X3D_OK);
  x3d_mesh_data after{};
  REQUIRE(x3d_mesh_view(updated, &after) == X3D_OK);
  CHECK(after.positions[0] == 7);
  x3d_mesh_free(updated);

  const float sky[] = {1,0,0};
  set("Sky", "skyColor", {X3D_MFCOLOR, 1, sky});
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  REQUIRE(x3d_session_delta(session, &delta) == X3D_OK);
  REQUIRE(x3d_delta_view(delta, &frame) == X3D_OK);
  CHECK(frame.background_changed == 1);
  CHECK(frame.lights_changed == 0);
  x3d_delta_free(delta);
  const float intensity = 0.25f;
  set("Sun", "intensity", {X3D_SFFLOAT, 1, &intensity});
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  REQUIRE(x3d_session_delta(session, &delta) == X3D_OK);
  REQUIRE(x3d_delta_view(delta, &frame) == X3D_OK);
  CHECK(frame.background_changed == 0);
  CHECK(frame.lights_changed == 1);
  x3d_delta_free(delta);
  x3d_delta_free(snapshot);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  CHECK(before.positions[0] == 2);
  CHECK(before.normals[0] == -1);
  CHECK(before.normals[4] == -1);
  CHECK(before.indices[2] == 2);
  x3d_mesh_free(original);
}

TEST_CASE("An active TimeSensor can reject queued C host input without notifying listeners") {
  const char xml[] = "<X3D><Scene><TimeSensor DEF='T' loop='true'/></Scene></X3D>trailing";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - sizeof "trailing", X3D_ENCODING_AUTO,
                              nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *timer = nullptr;
  REQUIRE(x3d_session_find_def(session, "T", &timer) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  const double future = 5;
  const x3d_value value{X3D_SFTIME, 1, &future};
  int calls = 0;
  x3d_listener_id listener;
  REQUIRE(x3d_session_add_field_listener(session, timer, "startTime",
      [](void *user, const x3d_node *, const char *, const x3d_value *) {
        ++*static_cast<int *>(user);
      }, &calls, &listener) == X3D_OK);
  REQUIRE(x3d_session_set_field(session, timer, "startTime", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  CHECK(calls == 0);
  x3d_field_value *read = nullptr;
  REQUIRE(x3d_session_get_field(session, timer, "startTime", &read) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(read, &view) == X3D_OK);
  REQUIRE(view.type == X3D_SFTIME);
  CHECK(*static_cast<const double *>(view.data) == 0);
  x3d_field_value_free(read);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}
