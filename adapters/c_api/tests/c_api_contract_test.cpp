// The rules every call shares: struct strides, the resource reply, how long
// returned text lives and which calls each interaction bit enables.
#include "doctest/doctest.h"
#include "c_api_feed_test_detail.hpp"

#include <cstddef>
#include <cstring>
#include <functional>
#include <map>
#include <limits>
#include <string>
#include <vector>

using namespace c_api_test;
using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_contract");

namespace {

// Answers each url with a function that fills the reply.
struct ReplyHost {
  std::map<std::string, std::function<x3d_resource_status(x3d_resource_reply *)>> answers;
  std::vector<std::string> asked;

  static x3d_resource_status serve(void *user, const char *url, x3d_resource_kind,
                                   x3d_resource_reply *reply) {
    auto &host = *static_cast<ReplyHost *>(user);
    host.asked.emplace_back(url);
    const auto answer = host.answers.find(url);
    if (answer == host.answers.end()) return X3D_RESOURCE_STATUS_FAILED;
    return answer->second(reply);
  }

  x3d_status load(const std::string &xml, x3d_doc **doc, uint64_t maxInputBytes = 0) {
    x3d_load_options options{};
    options.struct_size = sizeof options;
    options.base_dir = "https://host/worlds";
    options.resource_handler = serve;
    options.resource_user = this;
    options.max_input_bytes = maxInputBytes;
    return x3d_test_load_with(xml.data(), xml.size(), &options, doc);
  }
};

const std::string kInlineWorld =
    "<X3D version='4.0' profile='Full'><Scene><Inline url='\"child.x3d\"'/></Scene></X3D>";
const std::string kBoxChild =
    "<X3D version='4.0' profile='Full'><Scene><Shape DEF='S'><Box/></Shape></Scene></X3D>";

std::string written(const x3d_doc *doc) {
  x3d_buffer out{};
  REQUIRE(x3d_doc_write(doc, X3D_ENCODING_XML, &out) == X3D_OK);
  std::string text = textOf(out);
  x3d_buffer_free(&out);
  return text;
}

// Two boxes, 5 and 10 in front of the viewer.
constexpr const char *kTwoBoxes = R"(<X3D profile='Full' version='4.0'><Scene>
  <Viewpoint position='0 0 10'/>
  <Transform translation='0 0 5'><Shape><Box size='1 2 4'/></Shape></Transform>
  <Shape><Box size='1 2 4'/></Shape>
</Scene></X3D>)";

} // namespace

TEST_CASE("C API resource reply: bytes are copied and the last answer counts") {
  ReplyHost host;
  host.answers["https://host/worlds/child.x3d"] = [](x3d_resource_reply *reply) {
    const std::string junk = "not a scene";
    CHECK(x3d_test_reply(reply, junk.data(), junk.size()) == X3D_RESOURCE_STATUS_READY);
    std::string transientBytes = kBoxChild;
    const auto status = x3d_test_reply(reply, transientBytes.data(), transientBytes.size());
    transientBytes.assign(transientBytes.size(), 'x');
    CHECK(x3d_resource_reply_data(reply, nullptr, 1) == X3D_ERR_ARGUMENT);
    CHECK(x3d_resource_reply_url(reply, "") == X3D_ERR_ARGUMENT);
    CHECK(x3d_resource_reply_url(reply, nullptr) == X3D_ERR_ARGUMENT);
    return status;
  };
  x3d_doc *doc = nullptr;
  REQUIRE(host.load(kInlineWorld, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_bounds bounds{};
  REQUIRE(x3d_session_visible_bounds(session, &bounds) == X3D_OK);
  CHECK(bounds.empty == 0);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  CHECK(x3d_resource_reply_data(nullptr, nullptr, 0) == X3D_ERR_ARGUMENT);
  CHECK(x3d_resource_reply_url(nullptr, "https://host/") == X3D_ERR_ARGUMENT);
}

TEST_CASE("C API resource reply: a final URL is the base of the document's own urls") {
  ReplyHost host;
  host.answers["https://host/worlds/child.x3d"] = [](x3d_resource_reply *reply) {
    CHECK(x3d_resource_reply_url(reply, "https://cdn/v2/child.x3d") == X3D_OK);
    const std::string child = "<X3D version='4.0' profile='Full'><Scene>"
                              "<Inline url='\"part.x3d\"'/></Scene></X3D>";
    return x3d_test_reply(reply, child.data(), child.size());
  };
  host.answers["https://cdn/v2/part.x3d"] = [](x3d_resource_reply *reply) {
    return x3d_test_reply(reply, kBoxChild.data(), kBoxChild.size());
  };
  x3d_doc *doc = nullptr;
  REQUIRE(host.load(kInlineWorld, &doc) == X3D_OK);
  x3d_doc_free(doc);
  CHECK(host.asked == std::vector<std::string>{"https://host/worlds/child.x3d",
                                               "https://cdn/v2/part.x3d"});
}

TEST_CASE("C API resource reply: bytes past the limit fail whatever the handler returns") {
  for (const x3d_resource_status returned : {X3D_RESOURCE_STATUS_READY, X3D_RESOURCE_STATUS_FAILED}) {
    CAPTURE(returned);
    ReplyHost host;
    host.answers["https://host/worlds/child.x3d"] = [&](x3d_resource_reply *reply) {
      const std::string big(4096, ' ');
      CHECK(x3d_resource_reply_data(reply, reinterpret_cast<const uint8_t *>(big.data()),
                                    big.size()) == X3D_ERR_LIMIT);
      return returned;
    };
    x3d_doc *doc = nullptr;
    CHECK(host.load(kInlineWorld, &doc, 1024) == X3D_ERR_LIMIT);
    CHECK(doc == nullptr);
  }
}

TEST_CASE("C API views: the array's own struct_size is the stride") {
  Session s(kTwoBoxes);
  float viewProjection[16] = {0.1f, 0, 0, 0, 0, 0.1f, 0, 0, 0, 0, -0.01f, 0, 0, 0, 0, 1};
  const x3d_view_eye eye{{0, 0, 10}, {0, 1, 0}};
  // A host built against a later, longer x3d_view.
  struct LaterView {
    x3d_view known;
    uint64_t added;
  };
  std::vector<LaterView> views(2);
  for (auto &view : views) {
    view.known = viewsOf(viewProjection, 1, X3D_CLIP_GL, &eye, 640, 480)[0];
    view.known.struct_size = sizeof view;
    view.added = ~uint64_t{0};
  }
  views[1].known.world_to_clip[12] = -5; // boxes left of the frustum
  REQUIRE(x3d_session_set_views(s.session, &views[0].known, 2) == X3D_OK);
  uint16_t masks[2] = {};
  size_t count = 0;
  REQUIRE(x3d_session_visible_items(s.session, &views[0].known, 2, masks, 2, &count) == X3D_OK);
  REQUIRE(count == 2);
  CHECK(masks[0] == 1);
  CHECK(masks[1] == 1);

  x3d_pick_hit hit{};
  REQUIRE(pickPixel(s.session, 0, 320, 240, &hit, 1, &count) == X3D_OK);
  CHECK(count == 2);
  CHECK(hit.point[2] == doctest::Approx(7));
}

TEST_CASE("C API picks: hit_size is the stride of the hit array") {
  Session s(kTwoBoxes);
  const x3d_ray ray{{0, 0, 10}, {0, 0, -1}};
  x3d_pick_query query{};
  query.struct_size = sizeof query;
  query.source = X3D_PICK_RAY;
  query.ray = ray;
  size_t count = 0;

  struct {
    x3d_pick_hit known;
    uint64_t added;
  } later[2]{};
  later[0].added = later[1].added = 1;
  REQUIRE(x3d_session_pick(s.session, X3D_VIEW_NONE, &query, &later[0].known, sizeof later[0], 2,
                           &count) == X3D_OK);
  REQUIRE(count == 2);
  CHECK(later[0].known.distance == doctest::Approx(3));
  CHECK(later[1].known.distance == doctest::Approx(8));
  CHECK(later[0].added == 0);
  CHECK(later[1].added == 0);

  // A host built when the hit ended at `point`: the second hit starts there.
  constexpr size_t early = offsetof(x3d_pick_hit, point);
  std::vector<x3d_pick_hit> hits(2);
  REQUIRE(x3d_session_pick(s.session, X3D_VIEW_NONE, &query, hits.data(), early, 2, &count) == X3D_OK);
  float distance = 0;
  std::memcpy(&distance,
              reinterpret_cast<const char *>(hits.data()) + early + offsetof(x3d_pick_hit, distance),
              sizeof distance);
  CHECK(distance == doctest::Approx(8));
  CHECK(x3d_session_pick(s.session, X3D_VIEW_NONE, &query, hits.data(), 0, 2, &count) ==
        X3D_ERR_ARGUMENT);
}

TEST_CASE("C API item info carries the shared mesh's local box") {
  Session s(kTwoBoxes);
  REQUIRE(s.items.size() == 2);
  for (const uint32_t id : s.items) {
    const x3d_item_info info = s.info(id);
    CHECK(info.bounds.empty == 0);
    CHECK(info.bounds.min[0] == doctest::Approx(-0.5));
    CHECK(info.bounds.max[1] == doctest::Approx(1));
    CHECK(info.bounds.max[2] == doctest::Approx(2));
  }
}

TEST_CASE("C API text: names outlive later calls, descriptions last until the next tick") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint description='Front'/><Viewpoint description='Back'/>
    <Shape DEF='S'><Box DEF='B'/></Shape>
  </Scene></X3D>)");
  const x3d_node *shape = nullptr, *box = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "S", &shape) == X3D_OK);
  REQUIRE(x3d_session_find_def(s.session, "B", &box) == X3D_OK);
  x3d_string shapeType{}, boxType{};
  REQUIRE(x3d_session_node_type(s.session, shape, &shapeType) == X3D_OK);
  x3d_field_desc field{};
  REQUIRE(x3d_session_field_at(s.session, shape, 0, &field, sizeof field) == X3D_OK);
  const std::string fieldName = field.name;
  REQUIRE(x3d_session_node_type(s.session, box, &boxType) == X3D_OK);
  x3d_field_desc other{};
  REQUIRE(x3d_session_field_at(s.session, box, 1, &other, sizeof other) == X3D_OK);

  x3d_viewpoint_data front{}, back{};
  REQUIRE(x3d_session_viewpoint_at(s.session, 0, &front, sizeof front) == X3D_OK);
  REQUIRE(x3d_session_viewpoint_at(s.session, 1, &back, sizeof back) == X3D_OK);
  CHECK(std::string(front.description) == "Front");
  CHECK(std::string(back.description) == "Back");

  for (int i = 1; i < 4; ++i) REQUIRE(x3d_session_tick(s.session, i) == X3D_OK);
  CHECK(std::string(shapeType.data, shapeType.size) == "Shape");
  CHECK(std::string(boxType.data, boxType.size) == "Box");
  CHECK(std::string(field.name) == fieldName);
}

TEST_CASE("C API text: document strings outlive later queries") {
  x3d_doc *doc = nullptr;
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <TimeSensor DEF='T'/><ScalarInterpolator DEF='I'/><ScalarInterpolator DEF='J'/>
    <ROUTE fromNode='T' fromField='fraction_changed' toNode='I' toField='set_fraction'/>
    <ROUTE fromNode='T' fromField='fraction_changed' toNode='J' toField='set_fraction'/>
  </Scene></X3D>)";
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) ==
          X3D_OK);
  x3d_route_info first{}, second{};
  REQUIRE(x3d_doc_route_at(doc, 0, &first, sizeof first) == X3D_OK);
  REQUIRE(x3d_doc_route_at(doc, 1, &second, sizeof second) == X3D_OK);
  CHECK(written(doc).find("ROUTE") != std::string::npos);
  CHECK(std::string(first.to_node.data, first.to_node.size) == "I");
  CHECK(std::string(second.to_node.data, second.to_node.size) == "J");
  CHECK(std::string(first.from_field.data, first.from_field.size) == "fraction_changed");
  x3d_doc_free(doc);
}

TEST_CASE("C API interaction: each bit enables its own input calls") {
  const auto expect = [](x3d_interaction bits, x3d_status pointer, x3d_status keys,
                         x3d_status navigation) {
    CAPTURE(bits);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.interaction = bits;
    Session s(kTwoBoxes, &options);
    x3d_pointer at{};
    at.struct_size = sizeof at;
    at.present = 1;
    at.ray_origin[2] = 10;
    at.ray_direction[2] = -1;
    CHECK(x3d_session_set_pointer(s.session, &at) == pointer);
    x3d_window_pointer window{};
    window.struct_size = sizeof window;
    window.x = 400;
    window.y = 300;
    window.present = 1;
    CHECK(x3d_session_set_window_pointer(s.session, &window) == pointer);
    CHECK(x3d_session_key_character(s.session, "a", 1) == keys);
    CHECK(x3d_session_nav_zoom(s.session, 1) == navigation);
    CHECK(x3d_session_set_nav_mode(s.session, X3D_NAV_MODE_FLY) == navigation);
    x3d_navigation_data nav{};
    CHECK(x3d_session_navigation(s.session, &nav, sizeof nav) == X3D_OK);
    if (navigation != X3D_OK) CHECK(nav.mode == X3D_NAV_MODE_NONE);
    x3d_pointer_target target{};
    CHECK(x3d_session_pointer_target(s.session, &target, sizeof target) == X3D_OK);
    CHECK(x3d_session_tick(s.session, 1) == X3D_OK);
  };
  const auto no = X3D_ERR_UNSUPPORTED;
  expect(0, no, no, no);
  expect(X3D_INTERACTION_SENSORS, X3D_OK, X3D_OK, no);
  expect(X3D_INTERACTION_ANCHORS, X3D_OK, no, no);
  expect(X3D_INTERACTION_NAVIGATION, X3D_OK, no, X3D_OK);
  expect(X3D_INTERACTION_ALL, X3D_OK, X3D_OK, X3D_OK);

  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(kTwoBoxes, std::strlen(kTwoBoxes), X3D_ENCODING_XML, nullptr, nullptr,
                        nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL + 1;
  x3d_session *session = nullptr;
  CHECK(x3d_session_create(&doc, &options, &session) == X3D_ERR_ARGUMENT);
  CHECK(doc != nullptr);
  x3d_doc_free(doc);
}

TEST_CASE("C API tileset: each hierarchy limit refuses a tileset past it") {
  const std::string json = R"({"asset": {"version": "1.1"}, "geometricError": 100, "root": {
    "boundingVolume": {"sphere": [0, 0, 0, 2]}, "geometricError": 4, "refine": "REPLACE", "children": [
      {"boundingVolume": {"sphere": [0, 0, 0, 2]}, "geometricError": 0, "content": {"uri": "a"}},
      {"boundingVolume": {"sphere": [0, 0, 0, 2]}, "geometricError": 0, "content": {"uri": "b"}}]}})";
  x3d_tileset_options options{};
  options.struct_size = sizeof options;
  options.asset_handler = [](void *, const char *, x3d_resource_kind, x3d_resource_reply *) {
    return x3d_resource_status{X3D_RESOURCE_STATUS_PENDING};
  };
  const auto create = [&](const x3d_tileset_options &with) {
    x3d_tileset *set = nullptr;
    const x3d_status status = x3d_tileset_create(reinterpret_cast<const uint8_t *>(json.data()), json.size(),
                                                 "set/root.json", &with, &set);
    CHECK((set != nullptr) == (status == X3D_OK));
    CHECK(x3d_tileset_destroy(set) == X3D_OK);
    return status;
  };
  struct Limit {
    size_t x3d_tileset_options::*member;
    size_t enough;
  };
  for (const Limit limit : {Limit{&x3d_tileset_options::tiles, 3}, Limit{&x3d_tileset_options::depth, 2},
                            Limit{&x3d_tileset_options::children, 2},
                            Limit{&x3d_tileset_options::json_bytes, json.size()}}) {
    CAPTURE(limit.enough);
    x3d_tileset_options with = options;
    with.*limit.member = limit.enough;
    CHECK(create(with) == X3D_OK);
    with.*limit.member = limit.enough - 1;
    CHECK(create(with) != X3D_OK);
  }
  x3d_tileset_options loose = options;
  loose.content_bytes = loose.resident_bytes = 1u << 20;
  loose.instances = loose.points = loose.metadata_values = loose.subtree_bits = 1000;
  loose.requests_per_tick = loose.in_flight_requests = 4;
  CHECK(create(loose) == X3D_OK);
  for (int axis = 0; axis < 3; ++axis) {
    x3d_tileset_options bad = options;
    bad.origin[axis] = std::numeric_limits<double>::quiet_NaN();
    CHECK(create(bad) == X3D_ERR_ARGUMENT);
  }
}

TEST_SUITE_END();
