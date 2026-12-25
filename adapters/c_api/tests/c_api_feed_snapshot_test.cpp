#include "c_api_test_calls.hpp"

#include "doctest/doctest.h"

#include <filesystem>
#include <string>

using namespace c_api_test;

TEST_SUITE_BEGIN("c_api_feed_snapshot");

TEST_CASE("C API render feed carries attributes, materials, textures, lights and environment") {
  CHECK(x3d_c_test_render_feed() == 0);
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
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  auto set = [&](const char *def, const char *name, x3d_value value) {
    const x3d_node *node = nullptr;
    REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
    REQUIRE(x3d_session_set_field(session, node, name, &value) == X3D_OK);
  };
  x3d_delta *snapshot = nullptr;
  REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &snapshot) == X3D_OK);
  x3d_render_changes frame{};
  REQUIRE(x3d_delta_view(snapshot, &frame, sizeof frame) == X3D_OK);
  REQUIRE(frame.added.count == 4);
  const auto *ids = frame.added.data;
  CHECK(frame.camera_changed == 1);
  CHECK(frame.background_changed == 1);
  CHECK(frame.fog_changed == 1);
  CHECK(frame.lights_changed == 1);
  x3d_mesh *original = nullptr;
  REQUIRE(x3d_session_item_mesh(session, ids[0], &original) == X3D_OK);
  x3d_mesh_data before{};
  REQUIRE(x3d_mesh_view(original, &before, sizeof before) == X3D_OK);
  REQUIRE(before.vertex_count == 3);
  REQUIRE(before.index_count == 3);
  CHECK(before.topology == X3D_TOPOLOGY_TRIANGLES);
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
    REQUIRE(x3d_mesh_view(mesh, &data, sizeof data) == X3D_OK);
    CHECK(data.topology == (i == 1 ? X3D_TOPOLOGY_LINES : X3D_TOPOLOGY_POINTS));
    CHECK(data.normals == nullptr);
    x3d_mesh_free(mesh);
  }
  const float coords[] = {7,0,0, 0,3,0, 0,0,4};
  const float rotation[] = {0,0,1,1};
  set("Tri", "point", {X3D_MFVEC3F, 3, coords});
  set("Joint", "rotation", {X3D_SFROTATION, 1, rotation});
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  REQUIRE(x3d_delta_view(delta, &frame, sizeof frame) == X3D_OK);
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
  REQUIRE(x3d_mesh_view(updated, &after, sizeof after) == X3D_OK);
  CHECK(after.positions[0] == 7);
  x3d_mesh_free(updated);

  const float sky[] = {1,0,0};
  set("Sky", "skyColor", {X3D_MFCOLOR, 1, sky});
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  REQUIRE(x3d_delta_view(delta, &frame, sizeof frame) == X3D_OK);
  CHECK(frame.background_changed == 1);
  CHECK(frame.lights_changed == 0);
  x3d_delta_free(delta);
  const float intensity = 0.25f;
  set("Sun", "intensity", {X3D_SFFLOAT, 1, &intensity});
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  REQUIRE(x3d_delta_view(delta, &frame, sizeof frame) == X3D_OK);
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

TEST_CASE("C API mesh keys are shared by USE placements") {
  const char xml[] =
      "<X3D><Scene><Transform><Shape DEF='S'><Box/></Shape></Transform>"
      "<Transform translation='3 0 0'><Shape USE='S'/></Transform>"
      "<Transform translation='6 0 0'><Shape><Sphere/></Shape></Transform></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  REQUIRE(changes.added.count == 3);
  x3d_item_info info[3]{};
  for (size_t i = 0; i < 3; ++i)
    REQUIRE(x3d_session_item_info(session, changes.added.data[i], &info[i], sizeof info[i]) == X3D_OK);
  int shared = 0;
  for (size_t i = 0; i < 3; ++i)
    for (size_t j = i + 1; j < 3; ++j)
      if (info[i].mesh_source == info[j].mesh_source && info[i].mesh_version == info[j].mesh_version)
        ++shared;
  CHECK(shared == 1);
  CHECK(x3d_session_item_info(session, 9999, &info[0], sizeof info[0]) == X3D_ERR_NOT_FOUND);
  x3d_delta_free(delta);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API bounds, fits a camera and writes the extraction as glTF") {
  const char xml[] = "<X3D version='4.0' profile='Interchange'><Scene>"
                     "<DirectionalLight/>"
                     "<Transform translation='4 0 0'><Shape><Box size='2 2 2'/></Shape></Transform>"
                     "<Transform translation='-4 0 0'><Shape><Appearance>"
                     "<ImageTexture url='\"tex.png\"'/></Appearance><Sphere/></Shape></Transform>"
                     "</Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, "/models", nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_bounds bounds{};
  REQUIRE(x3d_session_bounds(session, &bounds) == X3D_OK);
  CHECK(bounds.empty == 1); // nothing extracted yet
  x3d_buffer glb{};
  REQUIRE(x3d_session_write_glb(session, nullptr, &glb) == X3D_OK);
  CHECK(glb.size > 12); // a valid file with no nodes
  x3d_buffer_free(&glb);

  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);
  REQUIRE(x3d_session_bounds(session, &bounds) == X3D_OK);
  CHECK(bounds.empty == 0);
  CHECK(bounds.min[0] == doctest::Approx(-5));
  CHECK(bounds.max[0] == doctest::Approx(5));
  CHECK(bounds.max[1] == doctest::Approx(1));

  // A camera on +Z framing the box, its clip planes around it.
  x3d_camera_data camera{};
  REQUIRE(x3d_fit_camera(&bounds, 0.785398f, nullptr, 1, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[12] == doctest::Approx(0).epsilon(1e-4));
  CHECK(camera.view[14] < -5);       // the eye is in front of the box
  CHECK(camera.near_plane > 0);
  CHECK(camera.far_plane > -camera.view[14] + 5);
  const float side[3] = {1, 0, 0};
  REQUIRE(x3d_fit_camera(&bounds, 0.785398f, side, 2, &camera, sizeof camera) == X3D_OK);
  CHECK(camera.view[14] < -10);      // twice as far, along +X
  camera.near_plane = 50;
  camera.far_plane = 60;
  REQUIRE(x3d_fit_clip_planes(&camera, sizeof camera, &bounds) == X3D_OK);
  CHECK(camera.near_plane < 1);
  CHECK(camera.far_plane > 100);
  x3d_bounds bad = bounds;
  bad.min[0] = 9;
  CHECK(x3d_fit_camera(&bad, 0.785398f, nullptr, 1, &camera, sizeof camera) == X3D_ERR_ARGUMENT);
  x3d_bounds none{};
  none.empty = 1;
  REQUIRE(x3d_fit_camera(&none, 0.785398f, nullptr, 1, &camera, sizeof camera) == X3D_OK);

  // GLB: header magic, version 2, and the host is asked for the texture.
  struct Images {
    std::string asked;
    x3d_session *session;
  } images{{}, session};
  x3d_glb_options options{};
  options.struct_size = sizeof options;
  options.image_user = &images;
  options.image_handler = [](void *user, const char *url, x3d_resource_kind kind,
                             x3d_resource_reply *) -> x3d_resource_status {
    CHECK(kind == X3D_RESOURCE_KIND_TEXTURE);
    auto &images = *static_cast<Images *>(user);
    images.asked = url;
    // The writer walks the extraction, so the session is busy.
    x3d_delta *delta = nullptr;
    CHECK(x3d_session_tick(images.session, 1) == X3D_ERR_BUSY);
    CHECK(x3d_session_delta(images.session, X3D_VIEW_NONE, &delta) == X3D_ERR_BUSY);
    CHECK(x3d_session_destroy(images.session) == X3D_ERR_BUSY);
    return X3D_RESOURCE_STATUS_FAILED;
  };
  options.generator = "c-test";
  REQUIRE(x3d_session_write_glb(session, &options, &glb) == X3D_OK);
  REQUIRE(glb.size > 20);
  CHECK(textOf(glb).substr(0, 4) == "glTF");
  CHECK(glb.data[4] == 2);
  CHECK(textOf(glb).find("\"generator\":\"c-test\"") != std::string::npos);
  CHECK(textOf(glb).find("tex.png") != std::string::npos);
  // x3d_doc_load_memory makes the base directory absolute: D:\models on Windows.
  CHECK(images.asked == std::filesystem::absolute("/models").string() + "/tex.png");
  x3d_buffer_free(&glb);
  options.max_bytes = 64;
  CHECK(x3d_session_write_glb(session, &options, &glb) == X3D_ERR_LIMIT);
  options.max_bytes = 0;
  x3d_cancel *cancel = nullptr;
  REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
  x3d_cancel_request(cancel);
  options.cancel = cancel;
  CHECK(x3d_session_write_glb(session, &options, &glb) == X3D_ERR_CANCELLED);
  x3d_cancel_free(cancel);
  options.struct_size = 0;
  CHECK(x3d_session_write_glb(session, &options, &glb) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_SUITE_END();
