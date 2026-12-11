#include "c_api_test.h"

#include "doctest/doctest.h"
#include "x3d/x3d_c.h"

#include <array>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>
#include <chrono>
#include <cstddef>
#include <cstdio>
#include <thread>
#include <atomic>
#include <limits>
#include <numbers>

TEST_CASE("C API loads, validates and converts documents") {
  CHECK(x3d_c_test_document() == 0);
}
TEST_CASE("C API selects explicit and implicit 3D Tiles and reads picked feature properties") {
  CHECK(x3d_c_test_tiles() == 0);
}
TEST_CASE("C API reads and queues each SF and MF value representation") {
  CHECK(x3d_c_test_values() == 0);
}
TEST_CASE("C API reentrant listeners, routed input and render deltas") {
  CHECK(x3d_c_test_runtime() == 0);
}

namespace {

void checkRigidBodyMotion(const x3d_session_options *options, bool enabled) {
  const char xml[] = R"(<X3D version='4.0' profile='Full'><Scene>
    <Transform DEF='BallPose' translation='0 3 0'><Shape><Sphere radius='0.5'/></Shape></Transform>
    <RigidBodyCollection>
      <RigidBody containerField='bodies' fixed='true' position='0 -0.5 0'>
        <CollidableShape containerField='geometry'>
          <Shape containerField='shape'><Box size='20 1 20'/></Shape>
        </CollidableShape>
      </RigidBody>
      <RigidBody DEF='Ball' containerField='bodies' position='0 3 0'>
        <CollidableShape containerField='geometry'>
          <Shape containerField='shape'><Sphere radius='0.5'/></Shape>
        </CollidableShape>
      </RigidBody>
    </RigidBodyCollection>
    <ROUTE fromNode='Ball' fromField='position' toNode='BallPose' toField='translation'/>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  if (options)
    REQUIRE(x3d_session_create_with_options(&doc, options, &session) == X3D_OK);
  else
    REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "BallPose", &node) == X3D_OK);
  const auto height = [&] {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, node, "translation", &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFVEC3F);
    const float y = static_cast<const float *>(view.data)[1];
    x3d_field_value_free(value);
    return y;
  };

  CHECK(height() == 3.0f);
  for (int frame = 0; frame <= 20; ++frame)
    REQUIRE(x3d_session_tick(session, frame / 60.0) == X3D_OK);
  if (enabled) {
    CHECK(height() < 2.8f);
    CHECK(height() > 1.0f);
  } else {
    CHECK(height() == 3.0f);
  }
  for (int frame = 21; frame <= 180; ++frame)
    REQUIRE(x3d_session_tick(session, frame / 60.0) == X3D_OK);
  // The floor's top is at y=0, so the center of the resting sphere is at y=0.5.
  const float expected = enabled ? 0.5f : 3.0f;
  CHECK(height() == doctest::Approx(expected).epsilon(0.02));
  for (int frame = 181; frame <= 240; ++frame)
    REQUIRE(x3d_session_tick(session, frame / 60.0) == X3D_OK);
  CHECK(height() == doctest::Approx(expected).epsilon(0.02));
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

} // namespace

TEST_CASE("C API: rigid-body physics runs by default when available") {
#if defined(X3D_HAVE_PHYSICS)
  REQUIRE(x3d_physics_backend() != nullptr);
  CHECK(std::string(x3d_physics_backend()) == "jolt");
  constexpr bool enabled = true;
#else
  CHECK(x3d_physics_backend() == nullptr);
  constexpr bool enabled = false;
#endif
  x3d_session_options options{};
  SUBCASE("no options") {
    checkRigidBodyMotion(nullptr, enabled);
  }
  SUBCASE("zero-initialized options") {
    options.struct_size = sizeof options;
    checkRigidBodyMotion(&options, enabled);
  }
  SUBCASE("older options end before disable_physics") {
    options.struct_size = offsetof(x3d_session_options, disable_physics);
    options.disable_physics = 1;
    checkRigidBodyMotion(&options, enabled);
  }
}

TEST_CASE("C API: rigid-body physics can be disabled per session") {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.disable_physics = 1;
  checkRigidBodyMotion(&options, false);
}

TEST_CASE("C API pulls stereo audio at the current scene time") {
  const char xml[] = R"(<X3D version='4.1' profile='Full'><Scene>
    <Viewpoint position='0 0 0'/>
    <Sound location='0 0 0'>
      <OscillatorSource containerField='children' frequency='440' startTime='0.1'/>
    </Sound>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.enable_audio = 1;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK);

  constexpr uint32_t frames = 1024;
  constexpr float rate = 8000.0f;
  std::array<float, 2 * frames> block{};
  REQUIRE(x3d_session_render_audio(session, block.data(), frames, 2, rate) == X3D_OK);
  double energy = 0;
  double stereoError = 0;
  for (uint32_t i = 0; i < frames; ++i) {
    const double left = block[2 * i], right = block[2 * i + 1];
    energy += left * left;
    stereoError += (left - right) * (left - right);
  }
  REQUIRE(energy / frames > 0.01);
  CHECK(stereoError < 1e-6);

  // Find the peak across the nonnegative DFT bins of the left channel.
  uint32_t peakBin = 0;
  double peakPower = 0;
  for (uint32_t bin = 0; bin <= frames / 2; ++bin) {
    double real = 0, imaginary = 0;
    for (uint32_t i = 0; i < frames; ++i) {
      const double phase = 2 * std::numbers::pi * bin * i / frames;
      real += block[2 * i] * std::cos(phase);
      imaginary += block[2 * i] * std::sin(phase);
    }
    const double power = real * real + imaginary * imaginary;
    if (power > peakPower) {
      peakPower = power;
      peakBin = bin;
    }
  }
  CHECK(std::abs(peakBin * rate / frames - 440.0f) <= rate / frames);

  // The next block starts at sample 1024 even though the scene did not tick.
  std::array<float, 2> next{};
  REQUIRE(x3d_session_render_audio(session, next.data(), 1, 2, rate) == X3D_OK);
  const double step = 2 * std::numbers::pi * 440 / rate;
  const double expected = 2 * std::cos(step) * block[2 * frames - 2] - block[2 * frames - 4];
  CHECK(next[0] == doctest::Approx(expected));
  CHECK(next[1] == doctest::Approx(expected));
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API audio opt-in and pull argument checks") {
  const char xml[] = "<X3D version='4.0' profile='Full'><Scene/></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  x3d_session *session = nullptr;
  std::array<float, 2> out{1.0f, 1.0f};
  SUBCASE("default options") {
    REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 2, 48000) == X3D_ERR_UNSUPPORTED);
  }
  SUBCASE("zero-initialized options") {
    REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 2, 48000) == X3D_ERR_UNSUPPORTED);
  }
  SUBCASE("older options end before the audio flag") {
    options.struct_size = offsetof(x3d_session_options, enable_audio);
    options.enable_audio = 1;
    REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 2, 48000) == X3D_ERR_UNSUPPORTED);
  }
  SUBCASE("enabled without a destination") {
    options.enable_audio = 1;
    REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
    CHECK(x3d_session_render_audio(nullptr, out.data(), 1, 2, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, nullptr, 1, 2, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, out.data(), 0, 2, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, out.data(), 16385, 2, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 0, 48000) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_render_audio(session, out.data(), 1, 33, 48000) == X3D_ERR_ARGUMENT);
    for (float rate : {0.0f, -1.0f, 384001.0f, std::numeric_limits<float>::infinity(),
                       std::numeric_limits<float>::quiet_NaN()})
      CHECK(x3d_session_render_audio(session, out.data(), 1, 2, rate) == X3D_ERR_ARGUMENT);
    CHECK(out[0] == 1.0f);
    CHECK(out[1] == 1.0f);
    REQUIRE(x3d_session_render_audio(session, out.data(), 1, 2, 48000) == X3D_OK);
    CHECK(out[0] == 0.0f);
    CHECK(out[1] == 0.0f);
  }
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API rejects foreign and detached node bindings") {
  CHECK(x3d_c_test_retirement() == 0);
}
TEST_CASE("C API excludes StaticGroup descendants from live DEF lookup") {
  const char xml[] = "<X3D version='4.0' profile='Full'><Scene>"
                     "<StaticGroup DEF='Fixed'><Transform DEF='Hidden'/></StaticGroup>"
                     "<Transform DEF='Live'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  CHECK(x3d_session_find_def(session, "Hidden", &node) == X3D_ERR_NOT_FOUND);
  CHECK(node == nullptr);
  CHECK(x3d_session_find_def(session, "Fixed", &node) == X3D_OK);
  CHECK(x3d_session_find_def(session, "Live", &node) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}
TEST_CASE("C API render feed carries attributes, materials, textures, lights and environment") {
  CHECK(x3d_c_test_render_feed() == 0);
}

TEST_CASE("C API sets and clears VisibilitySensor view volumes") {
  const char xml[] = "<X3D><Scene><VisibilitySensor DEF='Sensor' size='0.2 0.2 0.2' "
                     "center='6 0 0'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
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
  CHECK(x3d_session_set_view_volumes(nullptr, nullptr, 0) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_set_view_volumes(session, matrices, 2) == X3D_OK);
  matrices[28] = 0; // The call copies the input.
  CHECK(x3d_session_set_view_volumes(session, nullptr, 1) == X3D_ERR_ARGUMENT);
  const float tooMany[17 * 16] = {};
  CHECK(x3d_session_set_view_volumes(session, tooMany, 17) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(active());

  REQUIRE(x3d_session_set_view_volumes(session, nullptr, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  CHECK_FALSE(active());
  CHECK(x3d_session_destroy(session) == X3D_OK);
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

namespace {
struct AnchorLog {
  int calls = 0;
  std::string url, description, base;
};
x3d_pointer pointerAt(float x, float y, float ox, float oy, float oz, bool down,
                      x3d_modifiers modifiers = 0) {
  x3d_pointer p{};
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
  const uint32_t all = bit(X3D_NAV_NONE) | bit(X3D_NAV_EXAMINE) | bit(X3D_NAV_FLY) |
                       bit(X3D_NAV_WALK) | bit(X3D_NAV_LOOKAT) | bit(X3D_NAV_EXPLORE);
  struct Case {
    const char *types;
    x3d_nav_mode initial;
    uint32_t offered;
  };
  for (const Case test : {
           Case{R"('"unknown" "WALK" "FLY" "WALK"')", X3D_NAV_WALK, bit(X3D_NAV_WALK) | bit(X3D_NAV_FLY)},
           Case{R"('"NONE" "EXAMINE"')", X3D_NAV_NONE, bit(X3D_NAV_NONE) | bit(X3D_NAV_EXAMINE)},
           Case{R"('"LOOKAT" "EXPLORE"')", X3D_NAV_LOOKAT, bit(X3D_NAV_LOOKAT) | bit(X3D_NAV_EXPLORE)},
           Case{R"('"FLY" "ANY"')", X3D_NAV_FLY, all},
           Case{R"('"ANY" "WALK"')", X3D_NAV_EXAMINE, all},
           Case{R"('"any" "WALK"')", X3D_NAV_WALK, bit(X3D_NAV_WALK)},
           Case{R"('"any" "unrecognized"')", X3D_NAV_EXAMINE, all},
           Case{"''", X3D_NAV_EXAMINE, all},
           Case{nullptr, X3D_NAV_EXAMINE, all},
       }) {
    CAPTURE(std::string(test.types ? test.types : "no NavigationInfo"));
    std::string xml = "<X3D version='4.0' profile='Full'><Scene><Viewpoint/>";
    if (test.types) xml += "<NavigationInfo type=" + std::string(test.types) + "/>";
    xml += "</Scene></X3D>";
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_doc_load_memory(xml.data(), xml.size(), X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.interactive = 1;
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
    x3d_navigation_data state{};
    REQUIRE(x3d_session_navigation(session, &state) == X3D_OK);
    CHECK(state.mode == test.initial);
    CHECK(state.offered_modes == test.offered);
    // A host can build the menu from offered_modes. The explicit override
    // remains available to an inspector even outside the authored choices.
    REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_EXPLORE) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
    REQUIRE(x3d_session_navigation(session, &state) == X3D_OK);
    CHECK(state.mode == X3D_NAV_EXPLORE);
    CHECK(state.offered_modes == test.offered);
    REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_SCENE) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
    REQUIRE(x3d_session_navigation(session, &state) == X3D_OK);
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
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interactive = 1;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  auto pointer = pointerAt(0.5f, 0.5f, 0, 0, 10, false);
  pointer.modifiers = X3D_MODIFIER_SHIFT;
  REQUIRE(x3d_session_set_pointer(session, &pointer) == X3D_OK);
  x3d_pointer_target target{};
  REQUIRE(x3d_session_pointer_target(session, &target) == X3D_OK);
  CHECK(target.sensor == 1);
  REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_EXPLORE) == X3D_OK);
  REQUIRE(x3d_session_pointer_target(session, &target) == X3D_OK);
  CHECK(target.hit == 1);
  CHECK(target.sensor == 0);
  CHECK(target.anchor == 0);
  pointer.modifiers = 0;
  REQUIRE(x3d_session_set_pointer(session, &pointer) == X3D_OK);
  REQUIRE(x3d_session_pointer_target(session, &target) == X3D_OK);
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
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);

  // Without interactive input the interaction calls are unsupported.
  x3d_doc *plainDoc = nullptr;
  x3d_session *plain = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &plainDoc) == X3D_OK);
  REQUIRE(x3d_session_create(&plainDoc, &plain) == X3D_OK);
  const x3d_pointer idle = pointerAt(0.5f, 0.5f, 0, 0, 10, false);
  CHECK(x3d_session_set_pointer(plain, &idle) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_nav_zoom(plain, 1) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_destroy(plain) == X3D_OK);

  AnchorLog log;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interactive = 1;
  options.anchor_user = &log;
  options.anchor_handler = [](void *user, const x3d_anchor_activation *a) {
    auto &l = *static_cast<AnchorLog *>(user);
    ++l.calls;
    REQUIRE(a->url_count == 1);
    l.url.assign(a->urls[0].data, a->urls[0].size);
    l.description = a->description;
  };
  x3d_session_options tooSmall = options;
  tooSmall.struct_size = 4;
  x3d_doc *spare = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &spare) == X3D_OK);
  CHECK(x3d_session_create_with_options(&spare, &tooSmall, &session) == X3D_ERR_ARGUMENT);
  x3d_doc_free(spare);
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  // Viewpoint list in document order, with handles for DEF and anonymous nodes.
  size_t count = 0;
  REQUIRE(x3d_session_viewpoint_count(session, &count) == X3D_OK);
  REQUIRE(count == 2);
  x3d_viewpoint_data vp{};
  REQUIRE(x3d_session_viewpoint(session, 0, &vp) == X3D_OK);
  CHECK(std::string(vp.description) == "Front");
  CHECK(std::string(vp.type.data, vp.type.size) == "Viewpoint");
  CHECK(vp.bound == 1);
  REQUIRE(x3d_session_viewpoint(session, 1, &vp) == X3D_OK);
  CHECK(std::string(vp.description) == "Side");
  CHECK(vp.bound == 0);
  const x3d_node *side = vp.node;
  CHECK(x3d_session_viewpoint(session, 2, &vp) == X3D_ERR_NOT_FOUND);

  x3d_navigation_data nav{};
  REQUIRE(x3d_session_navigation(session, &nav) == X3D_OK);
  CHECK(nav.mode == X3D_NAV_EXAMINE);
  CHECK(nav.offered_modes == ((1u << X3D_NAV_EXAMINE) | (1u << X3D_NAV_FLY)));
  CHECK(nav.speed == doctest::Approx(2));
  CHECK(nav.avatar_size[1] == doctest::Approx(1.6));
  CHECK(nav.near_distance == doctest::Approx(0.5));
  CHECK(nav.far_distance == doctest::Approx(-1));
  CHECK(nav.bound_viewpoint == 0);

  // Zoom halves the distance to the default centre of rotation.
  REQUIRE(x3d_session_nav_zoom(session, 0.69314718f) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  x3d_camera_data camera{};
  REQUIRE(x3d_session_camera(session, &camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-5).epsilon(1e-3));
  // The view offset reads back and restores the zoomed view after a reset.
  float offset[16]{};
  REQUIRE(x3d_session_view_offset(session, offset) == X3D_OK);
  CHECK(offset[14] == doctest::Approx(-5).epsilon(1e-3));
  REQUIRE(x3d_session_nav_reset(session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.15) == X3D_OK);
  REQUIRE(x3d_session_camera(session, &camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-10).epsilon(1e-3));
  REQUIRE(x3d_session_set_view_offset(session, offset) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.18) == X3D_OK);
  REQUIRE(x3d_session_camera(session, &camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-5).epsilon(1e-3));
  float bad[16]{};
  bad[3] = std::numeric_limits<float>::quiet_NaN();
  CHECK(x3d_session_set_view_offset(session, bad) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_view_offset(session, nullptr) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_nav_reset(session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK);
  REQUIRE(x3d_session_camera(session, &camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-10).epsilon(1e-3));

  // A forced FLY mode with an analog move travels at speed.
  REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_FLY) == X3D_OK);
  REQUIRE(x3d_session_nav_move(session, 1, 0, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.3) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.8) == X3D_OK);
  REQUIRE(x3d_session_nav_move(session, 0, 0, 0) == X3D_OK);
  REQUIRE(x3d_session_navigation(session, &nav) == X3D_OK);
  CHECK(nav.mode == X3D_NAV_FLY);
  REQUIRE(x3d_session_camera(session, &camera) == X3D_OK);
  CHECK(camera.view[14] == doctest::Approx(-8.8).epsilon(1e-3)); // 0.6 s at speed 2
  CHECK(x3d_session_set_nav_mode(session, 99) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_SCENE) == X3D_OK);
  REQUIRE(x3d_session_nav_reset(session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.9) == X3D_OK);

  // Pointer target: the TouchSensor box, then the Anchor box.
  x3d_pointer p = pointerAt(0.5f, 0.5f, 0, 0, 10, false);
  REQUIRE(x3d_session_set_pointer(session, &p) == X3D_OK);
  x3d_pointer_target target{};
  REQUIRE(x3d_session_pointer_target(session, &target) == X3D_OK);
  CHECK(target.hit == 1);
  CHECK(target.point[2] == doctest::Approx(1));
  CHECK(target.sensor == 1);
  CHECK(target.anchor == 0);
  p = pointerAt(0.5f, 0.7f, 0, 5, 10, false);
  REQUIRE(x3d_session_set_pointer(session, &p) == X3D_OK);
  REQUIRE(x3d_session_pointer_target(session, &target) == X3D_OK);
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
  REQUIRE(x3d_session_navigation(session, &nav) == X3D_OK);
  CHECK(nav.bound_viewpoint == 1);
  x3d_field_value *bound = nullptr;
  REQUIRE(x3d_session_get_field(session, side, "isBound", &bound) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(bound, &view) == X3D_OK);
  CHECK(*static_cast<const uint8_t *>(view.data) == 1);
  x3d_field_value_free(bound);

  // Navigation keys and key-sensor input validate their arguments.
  CHECK(x3d_session_set_nav_key(session, X3D_NAV_KEY_FORWARD, 1) == X3D_OK);
  CHECK(x3d_session_set_nav_key(session, 9, 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_key_character(session, "a", 1) == X3D_OK);
  CHECK(x3d_session_key_character(session, "", 1) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_action_key(session, 13, 1) == X3D_OK);
  CHECK(x3d_session_modifier_key(session, 4, 1) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_nav_view_all(session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1.4) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API describes node types and fields") {
  const char xml[] =
      "<X3D><Scene><Transform DEF='T'/><Viewpoint DEF='V'/>"
      "<Script DEF='S'><field name='level' type='SFInt32' accessType='inputOutput' value='3'/>"
      "</Script></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *t = nullptr, *v = nullptr, *script = nullptr;
  REQUIRE(x3d_session_find_def(session, "T", &t) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "V", &v) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "S", &script) == X3D_OK);
  x3d_string type{};
  REQUIRE(x3d_session_node_type(session, t, &type) == X3D_OK);
  CHECK(std::string(type.data, type.size) == "Transform");
  x3d_field_desc desc{};
  REQUIRE(x3d_session_find_field(session, t, "translation", &desc) == X3D_OK);
  CHECK(std::string(desc.name) == "translation");
  CHECK(desc.type == X3D_SFVEC3F);
  CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
  REQUIRE(x3d_session_find_field(session, t, "children", &desc) == X3D_OK);
  CHECK(desc.type == X3D_MFNODE);
  REQUIRE(x3d_session_find_field(session, v, "set_bind", &desc) == X3D_OK);
  CHECK(desc.type == X3D_SFBOOL);
  CHECK(desc.access == X3D_ACCESS_INPUT_ONLY);
  CHECK(x3d_session_find_field(session, t, "nope", &desc) == X3D_ERR_NOT_FOUND);
  size_t count = 0;
  REQUIRE(x3d_session_field_count(session, script, &count) == X3D_OK);
  REQUIRE(x3d_session_field_desc(session, script, count - 1, &desc) == X3D_OK);
  CHECK(std::string(desc.name) == "level");
  CHECK(desc.type == X3D_SFINT32);
  CHECK(x3d_session_field_desc(session, script, count, &desc) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API mesh keys are shared by USE placements") {
  const char xml[] =
      "<X3D><Scene><Transform><Shape DEF='S'><Box/></Shape></Transform>"
      "<Transform translation='3 0 0'><Shape USE='S'/></Transform>"
      "<Transform translation='6 0 0'><Shape><Sphere/></Shape></Transform></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes) == X3D_OK);
  REQUIRE(changes.added.count == 3);
  uint64_t source[3]{};
  uint32_t version[3]{};
  for (size_t i = 0; i < 3; ++i)
    REQUIRE(x3d_session_item_mesh_key(session, changes.added.data[i], &source[i], &version[i]) ==
            X3D_OK);
  int shared = 0;
  for (size_t i = 0; i < 3; ++i)
    for (size_t j = i + 1; j < 3; ++j)
      if (source[i] == source[j] && version[i] == version[j]) ++shared;
  CHECK(shared == 1);
  CHECK(x3d_session_item_mesh_key(session, 9999, &source[0], &version[0]) == X3D_ERR_NOT_FOUND);
  x3d_delta_free(delta);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API validation reports the document checks and profile exceedance") {
  const char xml[] =
      "<X3D version='4.0' profile='Interchange'><head>"
      "<meta name='a' content='b'/><meta name='a' content='b'/></head><Scene>"
      "<ProtoDeclare name='Unused'><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
      "<TouchSensor DEF='1bad'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
  x3d_diagnostics *diagnostics = nullptr;
  REQUIRE(x3d_doc_validate(doc, &diagnostics) == X3D_OK);
  x3d_doc_free(doc);
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(diagnostics, &count) == X3D_OK);
  unsigned seen = 0;
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic entry{};
    REQUIRE(x3d_diagnostics_get(diagnostics, i, &entry) == X3D_OK);
    seen |= 1u << entry.category;
    if (entry.category == X3D_DIAGNOSTIC_PROFILE) {
      CHECK(entry.severity == X3D_DIAGNOSTIC_ERROR);
      CHECK(std::strstr(entry.message, "TouchSensor") != nullptr);
    }
  }
  x3d_diagnostics_free(diagnostics);
  CHECK((seen & (1u << X3D_DIAGNOSTIC_PROFILE)) != 0);
  CHECK((seen & (1u << X3D_DIAGNOSTIC_DUPLICATE_META)) != 0);
  CHECK((seen & (1u << X3D_DIAGNOSTIC_UNUSED_PROTO)) != 0);
  CHECK((seen & (1u << X3D_DIAGNOSTIC_DEF_NAME)) != 0);
}

TEST_CASE("C API keeps valid font extents when queued inputs are outside their ranges") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Text DEF='Label' maxExtent='3'><FontStyle DEF='Font' size='2'/></Text></Shape>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *font = nullptr, *label = nullptr;
  REQUIRE(x3d_session_find_def(session, "Font", &font) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Label", &label) == X3D_OK);
  const float negative = -1, zero = 0;
  const x3d_value invalid = {X3D_SFFLOAT, 1, &negative};
  const x3d_value valid = {X3D_SFFLOAT, 1, &zero};
  REQUIRE(x3d_session_set_field(session, font, "size", &invalid) == X3D_OK);
  REQUIRE(x3d_session_post_event(session, label, "maxExtent", &invalid) == X3D_OK);
  REQUIRE(x3d_session_set_field(session, font, "spacing", &valid) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  const auto checkField = [&](const x3d_node *node, const char *name, float expected) {
    x3d_field_value *stored = nullptr;
    REQUIRE(x3d_session_get_field(session, node, name, &stored) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(stored, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFFLOAT);
    REQUIRE(view.count == 1);
    CHECK(*static_cast<const float *>(view.data) == expected);
    x3d_field_value_free(stored);
  };
  checkField(font, "size", 2);
  checkField(font, "spacing", 0);
  checkField(label, "maxExtent", 3);
  REQUIRE(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API writes enum tokens, indexes the bound viewpoint and keeps cube-map faces") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint description='A'/>
    <Viewpoint DEF='B' description='B' position='0 0 5'/>
    <TextureBackground>
      <ComposedCubeMapTexture containerField='frontTexture'>
        <ImageTexture containerField='frontTexture' url='"f.png"'/>
        <ImageTexture containerField='backTexture' url='"b.png"'/>
      </ComposedCubeMapTexture>
    </TextureBackground>
    <Shape><Appearance DEF='App'/><Text DEF='Text'><FontStyle DEF='Font'/></Text></Shape>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interactive = 1;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  // The bound viewpoint's index needs no earlier viewpoint enumeration.
  x3d_navigation_data nav{};
  REQUIRE(x3d_session_navigation(session, &nav) == X3D_OK);
  CHECK(nav.bound_viewpoint == 0);
  REQUIRE(x3d_session_bind_viewpoint(session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  REQUIRE(x3d_session_navigation(session, &nav) == X3D_OK);
  CHECK(nav.bound_viewpoint == 1);

  // SFEnum and MFEnum writes; unknown tokens and type mismatches are rejected.
  const x3d_node *app = nullptr, *font = nullptr;
  REQUIRE(x3d_session_find_def(session, "App", &app) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Font", &font) == X3D_OK);
  const x3d_string blend = {"BLEND", 5}, bogus = {"BOGUS", 5};
  const x3d_string justify[] = {{"MIDDLE", 6}, {"BEGIN", 5}};
  const x3d_value sfEnum = {X3D_SFENUM, 1, &blend};
  const x3d_value unknown = {X3D_SFENUM, 1, &bogus};
  const x3d_value asString = {X3D_SFSTRING, 1, &blend};
  const x3d_value twoTokens = {X3D_SFENUM, 2, justify};
  const x3d_value mfEnum = {X3D_MFENUM, 2, justify};
  CHECK(x3d_session_set_field(session, app, "alphaMode", &unknown) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_field(session, app, "alphaMode", &asString) == X3D_ERR_TYPE);
  CHECK(x3d_session_set_field(session, app, "alphaMode", &twoTokens) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_set_field(session, app, "alphaMode", &sfEnum) == X3D_OK);
  REQUIRE(x3d_session_post_event(session, font, "justify", &mfEnum) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  x3d_field_value *stored = nullptr;
  x3d_value view{};
  REQUIRE(x3d_session_get_field(session, app, "alphaMode", &stored) == X3D_OK);
  REQUIRE(x3d_field_value_view(stored, &view) == X3D_OK);
  REQUIRE(view.count == 1);
  const auto *token = static_cast<const x3d_string *>(view.data);
  CHECK(std::string(token->data, token->size) == "BLEND");
  x3d_field_value_free(stored);
  REQUIRE(x3d_session_get_field(session, font, "justify", &stored) == X3D_OK);
  REQUIRE(x3d_field_value_view(stored, &view) == X3D_OK);
  REQUIRE(view.count == 2);
  token = static_cast<const x3d_string *>(view.data);
  CHECK(std::string(token[0].data, token[0].size) == "MIDDLE");
  CHECK(std::string(token[1].data, token[1].size) == "BEGIN");
  x3d_field_value_free(stored);

  // A TextureBackground face authored as a ComposedCubeMapTexture.
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
  x3d_delta_free(delta);
  x3d_environment *env = nullptr;
  REQUIRE(x3d_session_environment(session, &env) == X3D_OK);
  x3d_texture_data face{};
  REQUIRE(x3d_environment_face(env, 0, &face) == X3D_OK);
  CHECK(face.source == X3D_TEXTURE_CUBE);
  CHECK(face.stage_count == 6);
  CHECK(x3d_environment_face(env, 1, &face) == X3D_ERR_NOT_FOUND);
  x3d_environment_free(env);
  REQUIRE(x3d_session_destroy(session) == X3D_OK);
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
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  size_t depth = 9;
  REQUIRE(x3d_session_viewpoint_group_count(session, 0, &depth) == X3D_OK);
  CHECK(depth == 0);
  REQUIRE(x3d_session_viewpoint_group_count(session, 1, &depth) == X3D_OK);
  REQUIRE(depth == 2);
  x3d_viewpoint_group_data group{};
  REQUIRE(x3d_session_viewpoint_group(session, 1, 0, &group) == X3D_OK);
  CHECK(std::string(group.description) == "Tour");
  CHECK(group.displayed == 1);
  CHECK(group.in_range == 1);
  CHECK(group.retain_user_offsets == 1);
  const x3d_node *tour = nullptr;
  REQUIRE(x3d_session_find_def(session, "Tour", &tour) == X3D_OK);
  CHECK(group.node == tour);
  REQUIRE(x3d_session_viewpoint_group(session, 1, 1, &group) == X3D_OK);
  CHECK(std::string(group.description) == "Hidden");
  CHECK(group.displayed == 0);
  CHECK(x3d_session_viewpoint_group(session, 1, 2, &group) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_viewpoint_group_count(session, 3, &depth) == X3D_ERR_NOT_FOUND);

  // The viewer at 0 0 10 is outside the room's box: its viewpoint is not usable.
  REQUIRE(x3d_session_viewpoint_group(session, 2, 0, &group) == X3D_OK);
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
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_session_viewpoint_count(session, &count) == X3D_OK);
  CHECK(count == 2);
  x3d_viewpoint_group_data group{};
  REQUIRE(x3d_session_viewpoint_group(session, 1, 0, &group) == X3D_OK);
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
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interactive = 1;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  const x3d_node *a = nullptr, *b = nullptr;
  REQUIRE(x3d_session_find_def(session, "A", &a) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "B", &b) == X3D_OK);
  auto checkEye = [&](float z) {
    x3d_camera_data camera{};
    REQUIRE(x3d_session_camera(session, &camera) == X3D_OK);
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
  REQUIRE(x3d_session_navigation(session, &state) == X3D_OK);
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
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_session_viewpoint_count(session, &count) == X3D_OK);
  REQUIRE(count == 4);
  size_t index = 0;
  for (const char *expected : {"start", "primary", "peer", "end"}) {
    x3d_viewpoint_data view{};
    REQUIRE(x3d_session_viewpoint(session, index++, &view) == X3D_OK);
    CHECK(std::string(view.description) == expected);
  }
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API reaches an IS-connected PROTO interface field") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Ball'><ProtoInterface>
    <field accessType='inputOutput' type='SFColor' name='col' value='1 0 0'/>
    <field accessType='inputOutput' type='SFFloat' name='extra' value='5'/></ProtoInterface>
    <ProtoBody><Transform><Shape><Appearance><Material DEF='M'><IS><connect nodeField='diffuseColor' protoField='col'/></IS></Material></Appearance><Sphere/></Shape></Transform></ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='P' name='Ball'><fieldValue name='col' value='0 1 0'/></ProtoInstance></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *p = nullptr;
  REQUIRE(x3d_session_find_def(session, "P", &p) == X3D_OK);
  x3d_field_desc desc{};
  REQUIRE(x3d_session_find_field(session, p, "col", &desc) == X3D_OK);
  CHECK(std::string(desc.name) == "col");
  CHECK(desc.type == X3D_SFCOLOR);
  CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
  REQUIRE(x3d_session_find_field(session, p, "extra", &desc) == X3D_OK);
  CHECK(desc.type == X3D_SFFLOAT);

  struct Heard { int calls = 0; std::string field; float green = -1; } heard;
  x3d_listener_id id = 0;
  REQUIRE(x3d_session_add_field_listener(
              session, p, "col",
              [](void *user, const x3d_node *, const char *field, const x3d_value *value) {
                auto &h = *static_cast<Heard *>(user);
                ++h.calls;
                h.field = field;
                h.green = static_cast<const float *>(value->data)[1];
              },
              &heard, &id) == X3D_OK);

  x3d_field_value *read = nullptr;
  REQUIRE(x3d_session_get_field(session, p, "col", &read) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(read, &view) == X3D_OK);
  CHECK(static_cast<const float *>(view.data)[1] == 1.0f);
  x3d_field_value_free(read);

  float blue[3] = {0, 0.5f, 1};
  const x3d_value value{X3D_SFCOLOR, 1, blue};
  CHECK(x3d_session_set_field(session, p, "col", &value) == X3D_OK);
  CHECK(x3d_session_post_event(session, p, "set_col", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.0) == X3D_OK);
  CHECK(heard.calls >= 1);
  CHECK(heard.field == "col");
  CHECK(heard.green == 0.5f);
  REQUIRE(x3d_session_get_field(session, p, "col", &read) == X3D_OK);
  REQUIRE(x3d_field_value_view(read, &view) == X3D_OK);
  CHECK(static_cast<const float *>(view.data)[2] == 1.0f);
  x3d_field_value_free(read);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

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
  const auto bomb = protoBomb();
  x3d_doc *doc = nullptr;
  x3d_load_options options{};
  options.struct_size = sizeof options;

  SUBCASE("a requested cancel stops the load") {
    x3d_cancel *cancel = nullptr;
    REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
    x3d_cancel_request(cancel);
    options.cancel = cancel;
    CHECK(x3d_doc_load_memory_with_options(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_CANCELLED);
    CHECK(doc == nullptr);
    x3d_cancel_reset(cancel);
    const char small[] = "<X3D><Scene><Group/></Scene></X3D>";
    CHECK(x3d_doc_load_memory_with_options(small, sizeof small - 1, &options, &doc) == X3D_OK);
    x3d_doc_free(doc);
    x3d_cancel_free(cancel);
  }
  SUBCASE("a cancel requested from another thread stops a running load") {
    x3d_cancel *cancel = nullptr;
    REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
    options.cancel = cancel;
    std::thread watchdog([cancel] {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      x3d_cancel_request(cancel);
    });
    const auto start = std::chrono::steady_clock::now();
    CHECK(x3d_doc_load_memory_with_options(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_CANCELLED);
    watchdog.join();
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
    x3d_cancel_free(cancel);
  }
  SUBCASE("a timeout stops the load") {
    options.timeout_seconds = 0.05;
    const auto start = std::chrono::steady_clock::now();
    CHECK(x3d_doc_load_memory_with_options(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_CANCELLED);
    CHECK(std::chrono::steady_clock::now() - start < std::chrono::seconds(5));
    CHECK(std::string(x3d_last_error()).find("deadline") != std::string::npos);
  }
  SUBCASE("a work limit stops the load") {
    options.max_proto_instances = 1000;
    CHECK(x3d_doc_load_memory_with_options(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_LIMIT);
    CHECK(std::string(x3d_last_error()).find("maxProtoInstances") != std::string::npos);
  }
  SUBCASE("file loads take the same options") {
    const auto path = std::filesystem::temp_directory_path() / "x3d_c_load_options.x3d";
    { std::FILE *f = std::fopen(path.string().c_str(), "wb"); REQUIRE(f);
      std::fwrite(bomb.data(), 1, bomb.size(), f); std::fclose(f); }
    options.max_nodes = 500;
    CHECK(x3d_doc_load_file_with_options(path.string().c_str(), &options, &doc) == X3D_ERR_LIMIT);
    CHECK(std::string(x3d_last_error()).find("maxNodes") != std::string::npos);
    std::filesystem::remove(path);
  }
  SUBCASE("a struct_size short of encoding is rejected; a short one keeps defaults") {
    options.struct_size = 2;
    CHECK(x3d_doc_load_memory_with_options(bomb.data(), bomb.size(), &options, &doc) ==
          X3D_ERR_ARGUMENT);
    options.struct_size = offsetof(x3d_load_options, max_proto_instances);
    options.max_proto_instances = 1; // past struct_size: not read
    const char small[] = "<X3D><Scene><ProtoDeclare name='Q'><ProtoBody><Group/></ProtoBody>"
                         "</ProtoDeclare><ProtoInstance name='Q'/><ProtoInstance name='Q'/></Scene></X3D>";
    CHECK(x3d_doc_load_memory_with_options(small, sizeof small - 1, &options, &doc) == X3D_OK);
    x3d_doc_free(doc);
  }
}

TEST_CASE("C API session cancel stops ticks and extraction without retiring the session") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'><Shape><Box/></Shape></Transform></Scene></X3D>";
  x3d_cancel *cancel = nullptr;
  REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.cancel = cancel;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes) == X3D_OK);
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
  CHECK(x3d_session_snapshot(session, &delta) == X3D_ERR_CANCELLED);
  CHECK(x3d_session_delta(session, &delta) == X3D_ERR_CANCELLED);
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
  CHECK(x3d_session_delta(session, &delta) == X3D_ERR_CANCELLED); // still needs a snapshot
  REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
  x3d_delta_free(delta);
  REQUIRE(x3d_session_delta(session, &delta) == X3D_OK);
  x3d_delta_free(delta);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  x3d_cancel_free(cancel);
}

TEST_CASE("C API session cancel from another thread never retires the session") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_cancel *cancel = nullptr;
  REQUIRE(x3d_cancel_create(&cancel) == X3D_OK);
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.cancel = cancel;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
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
  if (!x3d_script_engine()) return;
  // A Script nests 12000 Groups; the walk stops at the nesting limit.
  const char text[] =
      "#X3D V4.0 utf8\nPROFILE Immersive\nViewpoint {}\nDEF Root Group {}\n"
      "Script { directOutput TRUE inputOutput SFNode root USE Root url \"ecmascript:"
      " function initialize() { var top = Browser.currentScene.createNode('Group'), p = top;"
      " for (var i = 0; i < 12000; ++i) { var g = Browser.currentScene.createNode('Group');"
      " p.children = new MFNode(g); p = g; } root.children = new MFNode(top); }\" }\n";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(text, sizeof text - 1, X3D_ENCODING_CLASSIC, nullptr, &doc) ==
          X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = 1;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  size_t count = 0;
  CHECK(x3d_session_viewpoint_count(session, &count) == X3D_OK);
  CHECK(count == 1);
  x3d_navigation_data nav{};
  CHECK(x3d_session_navigation(session, &nav) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API key and pointer input rejects malformed values and ends StringSensor text") {
  const char xml[] = "<X3D profile='Immersive' version='4.0'><Scene>"
                     "<StringSensor DEF='S' deletionAllowed='true'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interactive = 1;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);

  x3d_pointer pointer{};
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
  CHECK(x3d_session_string_key(session, 3) == X3D_ERR_ARGUMENT);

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

  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  CHECK(x3d_session_string_key(session, X3D_STRING_KEY_TERMINATE) == X3D_ERR_UNSUPPORTED);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API exposes inherited keyboard fields and delivers input to one owner") {
  const char xml[] = "<X3D profile='Immersive' version='4.0'><Scene>"
                     "<StringSensor DEF='S'/><KeySensor DEF='K'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interactive = 1;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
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
    REQUIRE(x3d_session_find_field(session, node, "description", &desc) == X3D_OK);
    CHECK(desc.type == X3D_SFSTRING);
    CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
    REQUIRE(x3d_session_find_field(session, node, "metadata", &desc) == X3D_OK);
    CHECK(desc.type == X3D_SFNODE);
    CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
    REQUIRE(x3d_session_find_field(session, node, "enabled", &desc) == X3D_OK);
    CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
    REQUIRE(x3d_session_find_field(session, node, "isActive", &desc) == X3D_OK);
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

namespace {

std::string writeXml(const x3d_doc *doc) {
  x3d_buffer out{};
  REQUIRE(x3d_doc_write(doc, X3D_ENCODING_XML, &out) == X3D_OK);
  std::string text(out.data, out.size);
  x3d_buffer_free(&out);
  return text;
}

std::string fieldText(x3d_doc *doc, const x3d_doc_node *node, const char *field) {
  x3d_buffer out{};
  REQUIRE(x3d_doc_get_field_text(doc, node, field, &out) == X3D_OK);
  std::string text(out.data, out.size);
  x3d_buffer_free(&out);
  return text;
}

std::string str(x3d_string s) { return {s.data, s.size}; }

} // namespace

TEST_CASE("C API edits a document: nodes, fields, DEF names and ROUTEs") {
  const char xml[] = R"(<X3D version='4.0' profile='Immersive'><Scene>
    <Transform DEF='Spin'><Shape><Box/></Shape></Transform>
    <TimeSensor DEF='Clock' loop='true'/>
    <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Spin' toField='set_scale'/>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);

  // walk: roots, then a node field
  size_t count = 0;
  REQUIRE(x3d_doc_child_count(doc, nullptr, nullptr, &count) == X3D_OK);
  CHECK(count == 2);
  x3d_doc_node *spin = nullptr, *again = nullptr, *shape = nullptr;
  REQUIRE(x3d_doc_child(doc, nullptr, nullptr, 0, &spin) == X3D_OK);
  REQUIRE(x3d_doc_find_def(doc, "Spin", &again) == X3D_OK);
  CHECK(spin == again);
  REQUIRE(x3d_doc_child(doc, spin, "children", 0, &shape) == X3D_OK);
  x3d_doc_node_info info{};
  REQUIRE(x3d_doc_node_describe(doc, shape, &info) == X3D_OK);
  CHECK(str(info.type) == "Shape");
  CHECK(info.def.size == 0);
  CHECK(info.in_scene == 1);
  CHECK(x3d_doc_child(doc, spin, "children", 1, &again) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_doc_child_count(doc, spin, "translation", &count) == X3D_ERR_TYPE);
  CHECK(x3d_doc_find_def(doc, "Nope", &again) == X3D_ERR_NOT_FOUND);

  // fields as text
  REQUIRE(x3d_doc_field_count(doc, spin, &count) == X3D_OK);
  CHECK(count > 5);
  x3d_field_desc desc{};
  bool sawTranslation = false;
  for (size_t i = 0; i < count; ++i) {
    REQUIRE(x3d_doc_field_desc(doc, spin, i, &desc) == X3D_OK);
    if (std::string(desc.name) == "translation") sawTranslation = desc.type == X3D_SFVEC3F;
  }
  CHECK(sawTranslation);
  REQUIRE(x3d_doc_set_field_text(doc, spin, "translation", "1 2 3") == X3D_OK);
  CHECK(fieldText(doc, spin, "translation") == "1 2 3");
  CHECK(x3d_doc_set_field_text(doc, spin, "translation", "1 2") == X3D_ERR_PARSE);
  CHECK(fieldText(doc, spin, "translation") == "1 2 3");
  CHECK(x3d_doc_set_field_text(doc, spin, "children", "") == X3D_ERR_TYPE);
  CHECK(x3d_doc_set_field_text(doc, spin, "addChildren", "") == X3D_ERR_TYPE);
  CHECK(x3d_doc_set_field_text(doc, spin, "bogus", "1") == X3D_ERR_NOT_FOUND);
  x3d_doc_node *clock = nullptr;
  REQUIRE(x3d_doc_find_def(doc, "Clock", &clock) == X3D_OK);
  CHECK(x3d_doc_set_field_text(doc, clock, "fraction_changed", "0.5") == X3D_ERR_NOT_WRITABLE);
  CHECK(x3d_doc_get_field_text(doc, clock, "fraction_changed", nullptr) == X3D_ERR_ARGUMENT);

  // create and insert, then remove
  x3d_doc_node *sphere = nullptr, *shape2 = nullptr;
  REQUIRE(x3d_doc_create_node(doc, "Shape", &shape2) == X3D_OK);
  REQUIRE(x3d_doc_create_node(doc, "Sphere", &sphere) == X3D_OK);
  CHECK(x3d_doc_create_node(doc, "NoSuchNode", &again) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_doc_insert(doc, shape2, nullptr, SIZE_MAX, sphere) == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, spin, "children", 0, shape2) == X3D_OK);
  CHECK(x3d_doc_insert(doc, shape2, "geometry", 0, sphere) == X3D_ERR_ARGUMENT);
  CHECK(x3d_doc_insert(doc, sphere, nullptr, 0, spin) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_doc_set_field_text(doc, sphere, "radius", "2") == X3D_OK);
  std::string out = writeXml(doc);
  CHECK(out.find("<Sphere radius=\"2\" containerField=\"geometry\"/>") != std::string::npos);
  CHECK(out.find("translation=\"1 2 3\"") != std::string::npos);
  REQUIRE(x3d_doc_child_count(doc, spin, "children", &count) == X3D_OK);
  CHECK(count == 2);
  REQUIRE(x3d_doc_remove(doc, spin, "children", 1) == X3D_OK);
  REQUIRE(x3d_doc_node_describe(doc, shape, &info) == X3D_OK);
  CHECK(info.in_scene == 0);
  CHECK(x3d_doc_remove(doc, spin, "children", 7) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_doc_insert(doc, nullptr, nullptr, SIZE_MAX, shape) == X3D_OK);
  REQUIRE(x3d_doc_child_count(doc, nullptr, nullptr, &count) == X3D_OK);
  CHECK(count == 3);

  // DEF names and ROUTEs
  REQUIRE(x3d_doc_route_count(doc, &count) == X3D_OK);
  CHECK(count == 1);
  CHECK(x3d_doc_set_def(doc, clock, "") == X3D_ERR_ARGUMENT); // a ROUTE names it
  CHECK(x3d_doc_set_def(doc, clock, "Spin") == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_doc_set_def(doc, clock, "Timer") == X3D_OK);
  x3d_route_info route{};
  REQUIRE(x3d_doc_route(doc, 0, &route) == X3D_OK);
  CHECK(str(route.from_node) == "Timer");
  CHECK(str(route.to_field) == "set_scale");
  CHECK(x3d_doc_add_route(doc, clock, "isActive", spin, "translation") == X3D_ERR_TYPE);
  CHECK(x3d_doc_add_route(doc, sphere, "radius", spin, "set_scale") == X3D_ERR_ARGUMENT);
  CHECK(x3d_doc_add_route(doc, clock, "cycleTime", sphere, "radius") == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_doc_add_route(doc, clock, "fraction_changed", shape, "bboxSize") == X3D_ERR_ARGUMENT);
  x3d_doc_node *interp = nullptr;
  REQUIRE(x3d_doc_create_node(doc, "PositionInterpolator", &interp) == X3D_OK);
  CHECK(x3d_doc_add_route(doc, clock, "fraction_changed", interp, "set_fraction") == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_doc_insert(doc, nullptr, nullptr, SIZE_MAX, interp) == X3D_OK);
  REQUIRE(x3d_doc_add_route(doc, clock, "fraction_changed", interp, "set_fraction") == X3D_OK);
  REQUIRE(x3d_doc_route_count(doc, &count) == X3D_OK);
  CHECK(count == 2);
  REQUIRE(x3d_doc_route(doc, 1, &route) == X3D_OK);
  CHECK(str(route.to_node).rfind("_PositionInterpolator", 0) == 0);
  REQUIRE(x3d_doc_remove_route(doc, 0) == X3D_OK);
  CHECK(x3d_doc_remove_route(doc, 5) == X3D_ERR_NOT_FOUND);
  // removing a routed node deletes its ROUTE
  REQUIRE(x3d_doc_child_count(doc, nullptr, nullptr, &count) == X3D_OK);
  REQUIRE(x3d_doc_remove(doc, nullptr, nullptr, count - 1) == X3D_OK);
  REQUIRE(x3d_doc_route_count(doc, &count) == X3D_OK);
  CHECK(count == 0);

  // the edited document validates, writes and runs
  out = writeXml(doc);
  CHECK(out.find("DEF=\"Timer\"") != std::string::npos);
  CHECK(out.find("ROUTE") == std::string::npos);
  x3d_diagnostics *diagnostics = nullptr;
  REQUIRE(x3d_doc_validate(doc, &diagnostics) == X3D_OK);
  x3d_diagnostics_free(diagnostics);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  const x3d_node *live = nullptr;
  REQUIRE(x3d_session_find_def(session, "Spin", &live) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, live, "translation", &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  CHECK(static_cast<const float *>(view.data)[2] == 3.0f);
  x3d_field_value_free(value);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API edits PROTO instances and Script fields in a document") {
  const char xml[] = R"(<X3D version='4.0' profile='Immersive'><Scene>
    <ProtoDeclare name='Ball'><ProtoInterface>
      <field name='color' type='SFColor' accessType='inputOutput' value='1 0 0'/>
      <field name='size' type='SFFloat' accessType='initializeOnly' value='1'/>
    </ProtoInterface><ProtoBody>
      <Shape><Appearance><Material><IS><connect nodeField='diffuseColor' protoField='color'/></IS></Material></Appearance>
        <Sphere><IS><connect nodeField='radius' protoField='size'/></IS></Sphere></Shape>
    </ProtoBody></ProtoDeclare>
    <Transform DEF='Holder'><ProtoInstance name='Ball' DEF='B'/></Transform>
    <Script DEF='S'><field name='gain' type='SFFloat' accessType='initializeOnly' value='0.5'/></Script>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_doc_node *ball = nullptr, *holder = nullptr, *again = nullptr;
  REQUIRE(x3d_doc_find_def(doc, "B", &ball) == X3D_OK);
  x3d_doc_node_info info{};
  REQUIRE(x3d_doc_node_describe(doc, ball, &info) == X3D_OK);
  CHECK(str(info.type) == "Ball");
  CHECK(info.proto_instance == 1);
  size_t count = 0;
  REQUIRE(x3d_doc_field_count(doc, ball, &count) == X3D_OK);
  CHECK(count == 2);
  CHECK(fieldText(doc, ball, "color") == "1 0 0");
  REQUIRE(x3d_doc_set_field_text(doc, ball, "color", "0 1 0") == X3D_OK);
  REQUIRE(x3d_doc_set_field_text(doc, ball, "size", "2") == X3D_OK);
  CHECK(fieldText(doc, ball, "color") == "0 1 0");
  CHECK(x3d_doc_set_field_text(doc, ball, "color", "green") == X3D_ERR_PARSE);
  REQUIRE(x3d_doc_find_def(doc, "B", &again) == X3D_OK);
  CHECK(again == ball); // the handle follows the rebuilt body
  REQUIRE(x3d_doc_find_def(doc, "Holder", &holder) == X3D_OK);
  REQUIRE(x3d_doc_child(doc, holder, "children", 0, &again) == X3D_OK);
  CHECK(again == ball);
  CHECK(x3d_doc_child_count(doc, ball, "children", &count) == X3D_ERR_UNSUPPORTED);

  // a new instance by PROTO name
  x3d_doc_node *ball2 = nullptr;
  REQUIRE(x3d_doc_create_node(doc, "Ball", &ball2) == X3D_OK);
  REQUIRE(x3d_doc_set_field_text(doc, ball2, "size", "3") == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, holder, nullptr, SIZE_MAX, ball2) == X3D_OK);
  // out and back in: the instance gets a fresh body and keeps its handle
  REQUIRE(x3d_doc_remove(doc, holder, "children", 1) == X3D_OK);
  REQUIRE(x3d_doc_node_describe(doc, ball2, &info) == X3D_OK);
  CHECK(info.in_scene == 0);
  REQUIRE(x3d_doc_set_field_text(doc, ball2, "size", "3") == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, holder, "children", SIZE_MAX, ball2) == X3D_OK);
  REQUIRE(x3d_doc_child(doc, holder, "children", 1, &again) == X3D_OK);
  CHECK(again == ball2);

  // Script author fields
  x3d_doc_node *script = nullptr;
  REQUIRE(x3d_doc_find_def(doc, "S", &script) == X3D_OK);
  CHECK(fieldText(doc, script, "gain") == "0.5");
  REQUIRE(x3d_doc_set_field_text(doc, script, "gain", "0.25") == X3D_OK);

  const std::string out = writeXml(doc);
  CHECK(out.find("<fieldValue name=\"color\" value=\"0 1 0\"/>") != std::string::npos);
  CHECK(out.find("<fieldValue name=\"size\" value=\"3\"/>") != std::string::npos);
  CHECK(out.find("value=\"0.25\"") != std::string::npos);

  // the session runs the rebuilt bodies
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
  x3d_delta_free(delta);
  size_t items = 0;
  REQUIRE(x3d_session_item_count(session, &items) == X3D_OK);
  CHECK(items == 2);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API retires and rebuilds PROTO bodies with peers and internal ROUTEs") {
  const char xml[] = R"(<X3D version='4.0' profile='Immersive'><Scene>
    <ProtoDeclare name='Spinner'><ProtoInterface>
      <field name='period' type='SFTime' accessType='inputOutput' value='2'/>
    </ProtoInterface><ProtoBody>
      <Transform DEF='Turn'><Shape><Box/></Shape></Transform>
      <TimeSensor DEF='Clock' loop='true'><IS><connect nodeField='cycleInterval' protoField='period'/></IS></TimeSensor>
      <OrientationInterpolator DEF='Rot' key='0 1' keyValue='0 1 0 0 0 1 0 3'/>
      <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Rot' toField='set_fraction'/>
      <ROUTE fromNode='Rot' fromField='value_changed' toNode='Turn' toField='rotation'/>
    </ProtoBody></ProtoDeclare>
    <ProtoInstance name='Spinner' DEF='S1'/>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, &doc) == X3D_OK);
  x3d_doc_node *s1 = nullptr, *s2 = nullptr;
  REQUIRE(x3d_doc_find_def(doc, "S1", &s1) == X3D_OK);
  REQUIRE(x3d_doc_set_field_text(doc, s1, "period", "4") == X3D_OK);
  REQUIRE(x3d_doc_remove(doc, nullptr, nullptr, 0) == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, nullptr, nullptr, SIZE_MAX, s1) == X3D_OK);
  REQUIRE(x3d_doc_create_node(doc, "Spinner", &s2) == X3D_OK);
  REQUIRE(x3d_doc_set_def(doc, s2, "S2") == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, nullptr, nullptr, SIZE_MAX, s2) == X3D_OK);

  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  // Each instance turns its own Transform: one body per instance, each driven.
  for (const char *name : {"S1", "S2"}) {
    const x3d_node *node = nullptr;
    REQUIRE(x3d_session_find_def(session, name, &node) == X3D_OK);
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, node, "rotation", &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    const float angle = static_cast<const float *>(view.data)[3];
    CHECK(std::fabs(angle - (std::string(name) == "S1" ? 0.75f : 1.5f)) < 1e-3f);
    x3d_field_value_free(value);
  }
  CHECK(x3d_session_destroy(session) == X3D_OK);
}
