// Apply deltas as a retaining host would. A second session takes a fresh
// snapshot at every tick, so it shares neither the baseline nor the IDs.
#include "doctest/doctest.h"
#include "c_api_test.h"

#include <array>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace inline_batch {

const std::string box = "<Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance><Box/></Shape>";

std::string world(const std::string &body) {
  return "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
}

x3d_resource_status load(void *, const char *url, x3d_resource_kind, x3d_resource_reply *reply) {
  static const std::map<std::string, std::string> files{
      {"one.x3d", world(box)},
      {"two.x3d", world(box + "<Transform translation='0 2 0'><Shape><Appearance>"
                             "<Material diffuseColor='0 1 0'/></Appearance>"
                             "<Box size='1 0.5 1'/></Shape></Transform>")},
      {"lamp.x3d", world("<PointLight/>" + box)},
      {"hidden.x3d", world(box + "<Group visible='false'><LOD range='4'>" + box +
                           "<Group/></LOD></Group>")}};
  for (const auto &[name, file] : files) {
    if (!std::string_view(url).ends_with(name)) continue;
    return x3d_test_reply(reply, file.data(), file.size());
  }
  return X3D_RESOURCE_STATUS_FAILED;
}

struct Item {
  std::array<float, 16> transform;
  std::vector<uint32_t> lights;
  std::vector<float> positions;
  std::vector<uint32_t> indices;
  std::array<float, 3> diffuse;
  auto operator<=>(const Item &) const = default;
};

struct Light {
  x3d_light_type type;
  float intensity, ambient;
  bool operator==(const Light &) const = default;
};

struct Counts {
  size_t added, removed, moved;
  bool lights;
};

struct Session {
  x3d_session *session = nullptr;
  int tick = 0;
  std::map<uint32_t, Item> retained;
  std::vector<Light> illumination;

  Session() {
    std::string body = "<Viewpoint position='0 1 6'/><DirectionalLight DEF='Sun' "
                       "ambientIntensity='0.2'/><Group>" + box;
    for (int i = 0; i < 5; ++i) {
      const auto n = std::to_string(i);
      body += "<Transform DEF='Part" + n + "'><Transform DEF='Origin" + n +
              "'><Inline DEF='Model" + n + "' load='false'/></Transform></Transform>";
    }
    // The last site has two placements and always needs a replacement.
    const auto xml = world(body + "<Transform translation='15 0 0'><Inline USE='Model4'/>"
                                  "</Transform></Group>");
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                                               ".", load, nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.interaction = X3D_INTERACTION_ALL;
    options.resource_handler = load;
    options.world_url = "world.x3d";
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    REQUIRE(x3d_session_set_surface(session, 640, 400, 1) == X3D_OK);
    REQUIRE(x3d_session_set_nav_mode(session, X3D_NAV_MODE_NONE) == X3D_OK);
  }
  ~Session() { x3d_session_destroy(session); }

  void set(const std::string &def, const char *field, x3d_value value) {
    const x3d_node *node = nullptr;
    REQUIRE(x3d_session_find_def(session, def.c_str(), &node) == X3D_OK);
    REQUIRE(x3d_session_set_field(session, node, field, &value) == X3D_OK);
  }

  void move(int i, float x) {
    float xyz[3]{x, 0, 0};
    set("Part" + std::to_string(i), "translation", {X3D_SFVEC3F, 1, xyz});
  }

  void ambient(float value) {
    set("Sun", "ambientIntensity", {X3D_SFFLOAT, 1, &value});
  }

  void mount(int i, const char *url = nullptr) {
    const auto n = std::to_string(i);
    uint8_t active = url != nullptr;
    if (active) {
      move(i, float(i + 1));
      float pivot[3]{0, -0.25f, 0};
      set("Origin" + n, "translation", {X3D_SFVEC3F, 1, pivot});
    }
    x3d_string text{url, active ? std::strlen(url) : 0};
    set("Model" + n, "url", {X3D_MFSTRING, active, active ? &text : nullptr});
    set("Model" + n, "load", {X3D_SFBOOL, 1, &active});
  }

  Item read(uint32_t id) const {
    Item item;
    REQUIRE(x3d_session_item_transform(session, id, item.transform.data()) == X3D_OK);
    uint32_t ids[2]{};
    size_t count = 0;
    REQUIRE(x3d_session_item_lights(session, id, ids, 2, &count) == X3D_OK);
    REQUIRE(count <= 2);
    item.lights.assign(ids, ids + count);

    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(session, id, &mesh) == X3D_OK);
    x3d_mesh_data m{};
    REQUIRE(x3d_mesh_view(mesh, &m, sizeof m) == X3D_OK);
    item.positions.assign(m.positions, m.positions + 3 * m.vertex_count);
    item.indices.assign(m.indices, m.indices + m.index_count);
    x3d_mesh_free(mesh);

    x3d_material *mat = nullptr;
    REQUIRE(x3d_session_item_material(session, id, &mat) == X3D_OK);
    x3d_material_data material{};
    REQUIRE(x3d_material_view(mat, &material, sizeof material) == X3D_OK);
    item.diffuse = std::to_array(material.diffuse);
    x3d_material_free(mat);
    return item;
  }

  std::multiset<Item> values() const {
    std::multiset<Item> result;
    for (const auto &[id, item] : retained) result.insert(item);
    return result;
  }

  Counts advance(bool fresh) {
    REQUIRE(x3d_session_tick(session, tick++ / 60.) == X3D_OK);
    x3d_delta *delta = nullptr;
    if (fresh || tick == 1) {
      REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
      retained.clear();
    } else {
      REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
    }
    std::unique_ptr<x3d_delta, decltype(&x3d_delta_free)> owner(delta, x3d_delta_free);
    x3d_render_changes d{};
    REQUIRE(x3d_delta_view(delta, &d, sizeof d) == X3D_OK);
    REQUIRE_FALSE(d.truncated);

    // An unload can release an ID for an addition in this very delta.
    for (size_t i = 0; i < d.removed.count; ++i)
      REQUIRE(retained.erase(d.removed.data[i]) == 1);
    for (size_t i = 0; i < d.added.count; ++i) {
      const auto id = d.added.data[i];
      REQUIRE_FALSE(retained.contains(id));
      retained.emplace(id, read(id));
    }
    for (auto ids : {d.updated_transform, d.updated_material, d.updated_geometry, d.updated_skin_pose})
      for (size_t i = 0; i < ids.count; ++i) {
        const auto id = ids.data[i];
        REQUIRE(retained.contains(id));
        retained.at(id) = read(id);
      }
    if (fresh || tick == 1 || d.lights_changed) {
      x3d_lights *lights = nullptr;
      REQUIRE(x3d_session_lights(session, &lights) == X3D_OK);
      size_t count = 0;
      REQUIRE(x3d_lights_count(lights, &count) == X3D_OK);
      illumination.clear();
      for (size_t i = 0; i < count; ++i) {
        x3d_light_data light{};
        REQUIRE(x3d_lights_at(lights, i, &light, sizeof light) == X3D_OK);
        illumination.push_back({light.type, light.intensity, light.ambient_intensity});
      }
      x3d_lights_free(lights);
      for (auto &[id, item] : retained) item = read(id);
    }
    return {d.added.count, d.removed.count, d.updated_transform.count, d.lights_changed != 0};
  }
};

} // namespace inline_batch
} // namespace

TEST_SUITE_BEGIN("c_api_inline_batch");

TEST_CASE("C feed: scoped Inline batches match fresh snapshots") {
  using inline_batch::Session;
  Session retained, oracle;
  auto run = [&](const std::string &label, auto op, size_t added, size_t removed, size_t moved = 0,
                 bool lights = false) {
    CAPTURE(label);
    CAPTURE(retained.tick);
    op(retained);
    op(oracle);
    const auto delta = retained.advance(false);
    oracle.advance(true);
    REQUIRE(retained.values() == oracle.values());
    REQUIRE(retained.illumination == oracle.illumination);
    REQUIRE(delta.lights == lights);
    CHECK(delta.added == added);
    CHECK(delta.removed == removed);
    REQUIRE(delta.moved == moved);
  };
  const auto fill = [](Session &s) { s.mount(0, "one.x3d"); s.mount(1, "two.x3d"); };
  const auto undo = [](Session &s) { s.mount(0); s.mount(1); };
  const auto idle = [](Session &) {};
  run("initial", idle, 1, 0, 0, true);
  for (int cycle = 0; cycle < 8; ++cycle) {
    run("fill two", fill, 3, 0);
    run("move one", [](Session &s) { s.move(1, 8); }, 0, 0, 2);
    run("undo two", undo, 0, 3);
    run("reuse IDs", [](Session &s) { s.mount(2, "two.x3d"); s.mount(3, "one.x3d"); }, 3, 0);
    run("move retired parents", [](Session &s) { s.move(0, 11); s.move(1, 12); }, 0, 0);
    run("move reused IDs", [](Session &s) { s.move(3, 15); }, 0, 0, 1);
    run("undo reused", [](Session &s) { s.mount(2); s.mount(3); }, 0, 3);
  }
  run("ambient and mount", [&](Session &s) { s.ambient(0.55f); fill(s); }, 3, 0, 0, true);
  run("ambient and undo", [&](Session &s) { s.ambient(0.2f); undo(s); }, 0, 3, 0, true);
  run("fill after ambient", fill, 3, 0);
  run("replace one", [](Session &s) { s.mount(0, "two.x3d"); }, 2, 1);
  run("mixed edits", [](Session &s) { s.mount(1); s.mount(2, "one.x3d"); }, 4, 5);
  run("undo mixed", [](Session &s) { s.mount(0); s.mount(2); }, 0, 3);
  run("arriving light", [](Session &s) { s.mount(0, "lamp.x3d"); s.mount(1, "one.x3d"); }, 2, 0, 0, true);
  run("retire light", undo, 0, 2, 0, true);
  run("shared site", [](Session &s) { s.mount(0, "one.x3d"); s.mount(4, "one.x3d"); }, 4, 1);
  run("retire shared", [](Session &s) { s.mount(0); s.mount(4); }, 1, 4);
  run("hidden LOD", [](Session &s) { s.mount(0, "hidden.x3d"); s.mount(1, "one.x3d"); }, 2, 0);
  run("retire hidden LOD", undo, 0, 2);
  run("idle", idle, 0, 0);
  CHECK(retained.tick == 70);
}

// Fonts for one Text of the scene, and how often the library asks for its glyphs.
x3d_glyph_status count_glyphs(void *user, const x3d_glyph_request *, x3d_glyph_metrics *out) {
  ++*static_cast<int *>(user);
  out->advance_em = out->size_x = 0.5f;
  return X3D_GLYPH_READY;
}

TEST_CASE("Inline swaps and inserts beside Text and a FontLibrary list only what changed") {
  using namespace inline_batch;
  const auto xml = "<X3D profile='Full' version='4.1'><Scene><FontLibrary family='Own' url='\"own.ttf\"'/>"
                   "<Shape><Text string='\"plaque\"'><FontStyle family='\"Own\"'/></Text></Shape>"
                   "<Group DEF='Room'>" + box + "</Group><Inline DEF='Model' url='\"one.x3d\"'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, ".", load, nullptr, &doc) == X3D_OK);
  int asked = 0;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = load;
  options.world_url = "world.x3d";
  options.glyph_handler = count_glyphs;
  options.glyph_user = &asked;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  std::unique_ptr<x3d_session, decltype(&x3d_session_destroy)> owner(session, x3d_session_destroy);
  int tick = 0;
  const auto advance = [&](size_t added, size_t removed) {
    asked = 0;
    REQUIRE(x3d_session_tick(session, tick++) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
    std::unique_ptr<x3d_delta, decltype(&x3d_delta_free)> held(delta, x3d_delta_free);
    x3d_render_changes d{};
    REQUIRE(x3d_delta_view(delta, &d, sizeof d) == X3D_OK);
    CHECK(d.replacement == X3D_REPLACEMENT_NONE);
    CHECK(d.added.count == added);
    CHECK(d.removed.count == removed);
    CHECK(d.updated_geometry.count == 0);
    return d.lights_changed != 0;
  };
  advance(3, 0); // the first delta is the whole scene
  CHECK(asked > 0);
  advance(0, 0);

  const x3d_node *model = nullptr, *room = nullptr, *lamp = nullptr;
  REQUIRE(x3d_session_find_def(session, "Model", &model) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Room", &room) == X3D_OK);
  const x3d_string url{"two.x3d", 7};
  const x3d_value value{X3D_MFSTRING, 1, &url};
  REQUIRE(x3d_session_set_field(session, model, "url", &value) == X3D_OK);
  CHECK_FALSE(advance(2, 1));
  CHECK(asked == 0);

  size_t count = 0;
  REQUIRE(x3d_session_create_nodes(session, "<PointLight/>", &lamp, 1, &count) == X3D_OK);
  REQUIRE(x3d_session_insert(session, room, nullptr, SIZE_MAX, lamp) == X3D_OK);
  CHECK(advance(0, 0));
  CHECK(asked == 0);
}

TEST_SUITE_END();

namespace {
namespace inline_cycle {

// a.x3d and b.x3d load each other; gone.x3d cannot be loaded.
x3d_resource_status serve(void *user, const char *url, x3d_resource_kind, x3d_resource_reply *reply) {
  ++*static_cast<int *>(user);
  const std::string_view name(url);
  const char *other = name.ends_with("a.x3d") ? "b.x3d" : name.ends_with("b.x3d") ? "a.x3d" : nullptr;
  if (!other) return X3D_RESOURCE_STATUS_FAILED;
  const std::string file = inline_batch::world(
      "<Inline url='\"" + std::string(other) + "\"'/>" + inline_batch::box);
  return x3d_test_reply(reply, file.data(), file.size());
}

std::vector<x3d_resource_reason> reasons(const x3d_session *session) {
  size_t cursor = 0, count = 0;
  x3d_resource_diagnostics *list = nullptr;
  REQUIRE(x3d_session_inline_diagnostics(session, &cursor, &list) == X3D_OK);
  REQUIRE(x3d_resource_diagnostics_count(list, &count) == X3D_OK);
  std::vector<x3d_resource_reason> out(count);
  for (size_t i = 0; i < count; ++i) {
    x3d_resource_diagnostic data{};
    REQUIRE(x3d_resource_diagnostics_at(list, i, &data, sizeof data) == X3D_OK);
    out[i] = data.reason;
  }
  x3d_resource_diagnostics_free(list);
  return out;
}

size_t shapes(x3d_session *session) {
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  const size_t count = changes.added.count;
  x3d_delta_free(delta);
  return count;
}

} // namespace inline_cycle
} // namespace

TEST_CASE("c api: files that load each other are loaded once, not once more per tick") {
  using namespace inline_cycle;
  for (const bool later : {false, true}) {
    CAPTURE(later);
    int asked = 0;
    const std::string text = inline_batch::world(
        std::string("<Inline DEF='A' load='") + (later ? "false" : "true") + "' url='\"a.x3d\"'/>");
    x3d_load_options load{};
    load.struct_size = sizeof load;
    load.base_dir = "http://host/w";
    load.resource_handler = serve;
    load.resource_user = &asked;
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(text.data()), text.size(), &load,
                                &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.resource_handler = serve;
    options.resource_user = &asked;
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    if (later) {
      const x3d_node *node = nullptr;
      REQUIRE(x3d_session_find_def(session, "A", &node) == X3D_OK);
      const uint8_t on = 1;
      const x3d_value value{X3D_SFBOOL, 1, &on};
      REQUIRE(x3d_session_set_field(session, node, "load", &value) == X3D_OK);
    }
    for (int tick = 0; tick < 6; ++tick) REQUIRE(x3d_session_tick(session, tick) == X3D_OK);
    CHECK(asked == 2);
    CHECK(shapes(session) == 2);
    CHECK(reasons(session) == std::vector<x3d_resource_reason>{X3D_RESOURCE_REASON_CYCLE});
    CHECK(x3d_session_destroy(session) == X3D_OK);
  }
}

TEST_CASE("c api: local files that load each other settle") {
  using namespace inline_cycle;
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / "x3d_c_api_inline_cycle";
  fs::create_directories(dir);
  for (const auto &[name, other] : {std::pair{"a.x3d", "b.x3d"}, std::pair{"b.x3d", "a.x3d"}})
    std::ofstream(dir / name) << inline_batch::world("<Inline url='\"" + std::string(other) + "\"'/>" +
                                                     inline_batch::box);
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_file((dir / "a.x3d").string().c_str(), nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  const size_t first = shapes(session);
  for (int tick = 1; tick < 6; ++tick) REQUIRE(x3d_session_tick(session, tick) == X3D_OK);
  CHECK(shapes(session) == first);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  fs::remove_all(dir);
}

TEST_CASE("c api: an Inline that fails at the load and again at the first tick is reported once") {
  using namespace inline_cycle;
  int asked = 0;
  const std::string text = inline_batch::world("<Inline url='\"gone.x3d\"'/>");
  x3d_load_options load{};
  load.struct_size = sizeof load;
  load.base_dir = "http://host/w";
  load.resource_handler = serve;
  load.resource_user = &asked;
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory(reinterpret_cast<const uint8_t *>(text.data()), text.size(), &load, &doc) ==
          X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = serve;
  options.resource_user = &asked;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  for (int tick = 0; tick < 3; ++tick) REQUIRE(x3d_session_tick(session, tick) == X3D_OK);
  CHECK(asked == 2);
  CHECK(reasons(session) == std::vector<x3d_resource_reason>{X3D_RESOURCE_REASON_UNRESOLVED});
  CHECK(x3d_session_destroy(session) == X3D_OK);
}
