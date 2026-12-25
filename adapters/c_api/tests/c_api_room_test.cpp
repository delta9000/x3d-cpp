// Host facts a room installation needs through the C ABI: head metadata,
// ROUTE binding, visible bounds, the tracked viewer pose, and room and
// device input for the extension sensors.
#include "doctest/doctest.h"
#include "c_api_test_calls.hpp"

#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("c_api_room");

namespace c_api_room {

x3d_doc *load(const std::string &xml, bool extensions = false) {
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.encoding = X3D_ENCODING_XML;
  options.extensions = extensions;
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &options, &doc) == X3D_OK);
  return doc;
}

x3d_session *start(const std::string &xml, bool extensions = false) {
  x3d_doc *doc = load(xml, extensions);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  return session;
}

std::string text(x3d_string s) { return {s.data, s.size}; }

// Read and free a report.
std::vector<x3d_diagnostic_category> categories(x3d_diagnostics *list, std::string *joined = nullptr) {
  std::vector<x3d_diagnostic_category> out;
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(list, &count) == X3D_OK);
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic d{};
    REQUIRE(x3d_diagnostics_at(list, i, &d, sizeof d) == X3D_OK);
    out.push_back(d.category);
    if (joined) *joined += std::string(d.message) + "\n";
  }
  x3d_diagnostics_free(list);
  return out;
}

} // namespace c_api_room

TEST_CASE("C API reads the head's meta statements") {
  using namespace c_api_room;
  x3d_doc *doc = load("<X3D profile='Core' version='4.0'><head>"
                      "<meta name='title' content='First &amp; last'/>"
                      "<meta name='room:scale' content='0.5' scheme='metres' lang='en' dir='ltr'"
                      " http-equiv='x-scale'/>"
                      "<meta name='title' content='Again'/></head><Scene/></X3D>");
  size_t count = 0;
  REQUIRE(x3d_doc_meta_count(doc, &count) == X3D_OK);
  REQUIRE(count == 3);
  x3d_meta_data meta{};
  REQUIRE(x3d_doc_meta_at(doc, 0, &meta, sizeof meta) == X3D_OK);
  CHECK(text(meta.name) == "title");
  CHECK(text(meta.content) == "First & last");
  CHECK(meta.scheme.size == 0);
  REQUIRE(x3d_doc_meta_at(doc, 1, &meta, sizeof meta) == X3D_OK);
  CHECK(text(meta.name) == "room:scale");
  CHECK(text(meta.content) == "0.5");
  CHECK(text(meta.scheme) == "metres");
  CHECK(text(meta.lang) == "en");
  CHECK(text(meta.dir) == "ltr");
  CHECK(text(meta.http_equiv) == "x-scale");
  REQUIRE(x3d_doc_meta_at(doc, 2, &meta, sizeof meta) == X3D_OK);
  CHECK(text(meta.content) == "Again");
  CHECK(x3d_doc_meta_at(doc, 3, &meta, sizeof meta) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_doc_meta_at(doc, 0, nullptr, sizeof(x3d_meta_data)) == X3D_ERR_ARGUMENT);
  CHECK(x3d_doc_meta_count(nullptr, &count) == X3D_ERR_ARGUMENT);
  x3d_doc_free(doc);
}

TEST_CASE("C API reports bound and rejected ROUTEs") {
  using namespace c_api_room;
  x3d_session *session = start(
      "<X3D profile='Full' version='4.0'><Scene><TimeSensor DEF='Clock'/>"
      "<PositionInterpolator DEF='Path' key='0 1' keyValue='0 0 0 1 0 0'/><Transform DEF='T'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Path' toField='set_fraction'/>"
      "<ROUTE fromNode='Path' fromField='value_changed' toNode='T' toField='translation'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='T' toField='translation'/>"
      "</Scene></X3D>");
  size_t bound = 0;
  x3d_diagnostics *rejected = nullptr;
  REQUIRE(x3d_session_route_report(session, &bound, &rejected) == X3D_OK);
  CHECK(bound == 2);
  std::string message;
  CHECK(categories(rejected, &message) == std::vector<x3d_diagnostic_category>{X3D_DIAGNOSTIC_CATEGORY_ROUTE});
  CHECK(message.find("ROUTE Clock.fraction_changed TO T.translation: ") == 0);
  CHECK(x3d_session_route_report(session, &bound, nullptr) == X3D_OK);
  CHECK(x3d_session_route_report(session, nullptr, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API visible bounds follow the scene's choices without an extraction") {
  using namespace c_api_room;
  x3d_session *session = start(
      "<X3D profile='Full' version='4.0'><Scene><Switch DEF='Choice' whichChoice='0'>"
      "<Transform translation='100 0 0'><Shape><Box size='2 4 6'/></Shape></Transform>"
      "</Switch></Scene></X3D>");
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_bounds box{};
  REQUIRE(x3d_session_visible_bounds(session, &box) == X3D_OK);
  REQUIRE(box.empty == 0);
  CHECK(box.min[0] == 99);
  CHECK(box.max[0] == 101);
  CHECK(box.max[1] == 2);
  CHECK(box.max[2] == 3);
  const x3d_node *choice = nullptr;
  REQUIRE(x3d_session_find_def(session, "Choice", &choice) == X3D_OK);
  const int32_t none = -1;
  const x3d_value value{X3D_SFINT32, 1, &none};
  REQUIRE(x3d_session_set_field(session, choice, "whichChoice", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  REQUIRE(x3d_session_visible_bounds(session, &box) == X3D_OK);
  CHECK(box.empty == 1);
  CHECK(x3d_session_visible_bounds(session, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API viewer pose replaces the bound viewpoint until cleared") {
  using namespace c_api_room;
  x3d_session *session = start("<X3D profile='Full' version='4.0'><Scene>"
                               "<Viewpoint position='0 0 10'/><Shape><Box/></Shape></Scene></X3D>");
  const auto cameraX = [&](double time) {
    REQUIRE(x3d_session_tick(session, time) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
    x3d_delta_free(delta);
    x3d_camera_data camera{};
    REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
    return -camera.view[12];
  };
  CHECK(cameraX(0) == doctest::Approx(0));
  float pose[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 3, 1.7f, 2, 1};
  REQUIRE(x3d_session_set_viewer_pose(session, pose) == X3D_OK);
  CHECK(cameraX(1) == doctest::Approx(3));
  pose[0] = 2; // not rigid: the last pose stays
  CHECK(x3d_session_set_viewer_pose(session, pose) == X3D_ERR_ARGUMENT);
  pose[0] = std::numeric_limits<float>::quiet_NaN();
  CHECK(x3d_session_set_viewer_pose(session, pose) == X3D_ERR_ARGUMENT);
  CHECK(cameraX(2) == doctest::Approx(3));
  REQUIRE(x3d_session_set_viewer_pose(session, nullptr) == X3D_OK);
  CHECK(cameraX(3) == doctest::Approx(0));
  CHECK(x3d_session_set_viewer_pose(nullptr, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API room input needs a document loaded with extensions") {
  using namespace c_api_room;
  x3d_session *session = start("<X3D profile='Full' version='4.0'><Scene/></X3D>");
  x3d_room_frame frame{};
  frame.struct_size = sizeof frame;
  CHECK(x3d_session_submit_room_frame(session, &frame) == X3D_ERR_UNSUPPORTED);
  x3d_diagnostics *list = nullptr;
  CHECK(x3d_session_room_diagnostics(session, &list) == X3D_ERR_UNSUPPORTED);
  CHECK(list == nullptr);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

#if defined(X3D_HAVE_EXT)

namespace c_api_room {

const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

const char *const kDeclarations = R"(
<ExternProtoDeclare name='Tracked' url='"urn:x3d-cpp-gen:ext:TrackedDeviceSensor:1"'>
  <field name='device' type='SFString' accessType='initializeOnly'/>
  <field name='isActive' type='SFBool' accessType='outputOnly'/>
  <field name='position_changed' type='SFVec3f' accessType='outputOnly'/>
  <field name='roomPosition_changed' type='SFVec3f' accessType='outputOnly'/>
  <field name='roomOrientation_changed' type='SFRotation' accessType='outputOnly'/>
  <field name='buttons_changed' type='MFBool' accessType='outputOnly'/>
  <field name='joystick_changed' type='SFVec2f' accessType='outputOnly'/>
</ExternProtoDeclare>
<ExternProtoDeclare name='RoomGroup' url='"urn:x3d-cpp-gen:ext:RoomGroup:1"'>
  <field name='children' type='MFNode' accessType='inputOutput'/>
</ExternProtoDeclare>)";

// A wand model anchored in the room, one tracked in the world, and a RoomGroup
// that a Transform misplaces.
std::string room(const std::string &extra = "") {
  return std::string("<X3D profile='Full' version='4.0'><Scene>") + kDeclarations + R"(
    <ProtoInstance name='Tracked' DEF='Wand'><fieldValue name='device' value='WAND'/></ProtoInstance>
    <ProtoInstance name='RoomGroup' DEF='Room'><fieldValue name='children'>
      <Transform DEF='Held'><Shape><Box size='1 1 1'/></Shape></Transform>
    </fieldValue></ProtoInstance>
    <Transform DEF='Marker'/>
    <ROUTE fromNode='Wand' fromField='roomPosition_changed' toNode='Held' toField='translation'/>
    <ROUTE fromNode='Wand' fromField='position_changed' toNode='Marker' toField='translation'/>)" +
         extra + "</Scene></X3D>";
}

struct Input {
  uint8_t buttons[2] = {1, 0};
  x3d_room_device devices[2]{};
  x3d_room_frame frame{};

  // The world is the room moved 10 along x; the wand is at 1 2 -1.
  Input() {
    for (auto &device : devices) {
      device.struct_size = sizeof device;
      device.valid = 1;
      device.orientation[1] = 1;
    }
    devices[0].name = "HEAD";
    devices[0].position[1] = 1.7f;
    auto &wand = devices[1];
    wand.name = "WAND";
    wand.position[0] = 1;
    wand.position[1] = 2;
    wand.position[2] = -1;
    wand.orientation[3] = 0.5f;
    wand.buttons = buttons;
    wand.button_count = 2;
    wand.joystick[0] = 0.25f;
    wand.joystick[1] = -3; // clamped
    frame.struct_size = sizeof frame;
    frame.valid = 1;
    for (int i = 0; i < 16; i += 5) frame.room_from_world[i] = 1;
    frame.room_from_world[12] = -10;
    frame.devices = devices;
    frame.device_count = 2;
  }
};

template <class T>
std::vector<T> field(x3d_session *session, const char *def, const char *name, size_t width) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, node, name, &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  const auto *data = static_cast<const T *>(view.data);
  std::vector<T> out(data, data + view.count * width);
  x3d_field_value_free(value);
  return out;
}

std::string roomWarnings(x3d_session *session) {
  x3d_diagnostics *list = nullptr;
  REQUIRE(x3d_session_room_diagnostics(session, &list) == X3D_OK);
  std::string out;
  for (const auto category : categories(list, &out)) CHECK(category == X3D_DIAGNOSTIC_CATEGORY_ROOM);
  return out;
}

} // namespace c_api_room

TEST_CASE("C API room frames drive a RoomGroup and a tracked wand in the same tick") {
  using namespace c_api_room;
  x3d_session *session = start(room(), true);
  {
    Input input; // copied: nothing outlives this block
    std::string name = "WAND";
    input.devices[1].name = name.c_str();
    REQUIRE(x3d_session_submit_room_frame(session, &input.frame) == X3D_OK);
  }
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(field<uint8_t>(session, "Wand", "isActive", 1) == std::vector<uint8_t>{1});
  CHECK(field<float>(session, "Wand", "roomPosition_changed", 3) == std::vector<float>{1, 2, -1});
  CHECK(field<float>(session, "Marker", "translation", 3) == std::vector<float>{11, 2, -1});
  CHECK(field<float>(session, "Wand", "roomOrientation_changed", 4) == std::vector<float>{0, 1, 0, 0.5f});
  CHECK(field<uint8_t>(session, "Wand", "buttons_changed", 1) == std::vector<uint8_t>{1, 0});
  CHECK(field<float>(session, "Wand", "joystick_changed", 2) == std::vector<float>{0.25f, -1});
  CHECK(roomWarnings(session).empty());

  // The held box is at the wand, in the world.
  x3d_bounds box{};
  REQUIRE(x3d_session_visible_bounds(session, &box) == X3D_OK);
  CHECK((box.min[0] + box.max[0]) / 2 == doctest::Approx(11));
  CHECK((box.min[1] + box.max[1]) / 2 == doctest::Approx(2));

  // Navigation moves the room; the wand rests in it.
  Input moved;
  moved.frame.room_from_world[12] = -20;
  REQUIRE(x3d_session_submit_room_frame(session, &moved.frame) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  REQUIRE(x3d_session_visible_bounds(session, &box) == X3D_OK);
  CHECK((box.min[0] + box.max[0]) / 2 == doctest::Approx(21));

  // Tracking loss releases the controls and is reported.
  moved.devices[1].valid = 0;
  REQUIRE(x3d_session_submit_room_frame(session, &moved.frame) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 3) == X3D_OK);
  CHECK(field<uint8_t>(session, "Wand", "isActive", 1) == std::vector<uint8_t>{0});
  CHECK(field<uint8_t>(session, "Wand", "buttons_changed", 1) == std::vector<uint8_t>{0, 0});
  CHECK(roomWarnings(session).find("device 'WAND' rejected: host marked sample invalid") !=
        std::string::npos);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API room diagnostics name rejected frames and misplaced RoomGroups") {
  using namespace c_api_room;
  x3d_session *session = start(room("<Transform><ProtoInstance name='RoomGroup' DEF='Tilted'/></Transform>"), true);
  Input input;
  input.frame.room_from_world[0] = 2; // non-uniform
  REQUIRE(x3d_session_submit_room_frame(session, &input.frame) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  const auto warnings = roomWarnings(session);
  CHECK(warnings.find("room frame rejected: non-uniform scale") != std::string::npos);
  CHECK(warnings.find("RoomGroup 'Tilted'") != std::string::npos);
  CHECK(warnings.find("RoomGroup 'Room'") == std::string::npos);
  CHECK(x3d_session_destroy(session) == X3D_OK);

  // Extensions without CAVE sensors: input is accepted and nothing is reported.
  session = start("<X3D profile='Full' version='4.0'><Scene/></X3D>", true);
  REQUIRE(x3d_session_submit_room_frame(session, &input.frame) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(roomWarnings(session).empty());
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API room frames check their structs and keep the last good one") {
  using namespace c_api_room;
  x3d_session *session = start(room(), true);
  const Input good;
  REQUIRE(x3d_session_submit_room_frame(session, &good.frame) == X3D_OK);
  const auto refused = [&](auto &&change) {
    Input input;
    change(input);
    CHECK(x3d_session_submit_room_frame(session, &input.frame) == X3D_ERR_ARGUMENT);
  };
  refused([](Input &in) { in.frame.struct_size = 0; });
  refused([](Input &in) { in.frame.devices = nullptr; });
  refused([](Input &in) { in.devices[0].struct_size = 0; });
  refused([](Input &in) { in.devices[1].struct_size += 8; });
  refused([](Input &in) { in.devices[1].name = nullptr; });
  refused([](Input &in) { in.devices[1].name = ""; });
  refused([](Input &in) { in.devices[1].buttons = nullptr; });
  CHECK(x3d_session_submit_room_frame(session, nullptr) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(field<uint8_t>(session, "Wand", "isActive", 1) == std::vector<uint8_t>{1});

  // Devices from a newer header are longer.
  struct Longer {
    x3d_room_device device;
    double added;
  } longer[2]{};
  Input input;
  for (int i = 0; i < 2; ++i) {
    longer[i].device = input.devices[i];
    longer[i].device.struct_size = sizeof longer[i];
  }
  longer[1].device.position[0] = 4;
  input.frame.devices = &longer[0].device;
  REQUIRE(x3d_session_submit_room_frame(session, &input.frame) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  CHECK(field<float>(session, "Wand", "roomPosition_changed", 3) == std::vector<float>{4, 2, -1});
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

#endif // X3D_HAVE_EXT

TEST_SUITE_END();
