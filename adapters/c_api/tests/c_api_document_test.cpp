#include "c_api_test_calls.hpp"

#include "doctest/doctest.h"

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

using namespace c_api_test;

TEST_SUITE_BEGIN("c_api_document");

TEST_CASE("C API loads, validates and converts documents") {
  CHECK(x3d_c_test_document() == 0);
}
TEST_CASE("C API selects explicit and implicit 3D Tiles and reads picked feature properties") {
  CHECK(x3d_c_test_tiles() == 0);
}

TEST_CASE("C API file paths are UTF-8 on every platform") {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / u8"x3d_c_mod\u00e8le_\u65e5\u672c";
  fs::remove_all(dir);
  fs::create_directories(dir / "out");
  std::ofstream(dir / u8"\u00e9t\u00e9.x3d") << "<X3D><Scene><Inline url='\"\xe6\xa3\xae.x3d\"'/></Scene></X3D>";
  std::ofstream(dir / u8"\u68ee.x3d") << "<X3D><Scene><Shape><Box/></Shape></Scene></X3D>";
  // One triangle whose buffer and texture are files beside it.
  std::ofstream(dir / u8"\u68ee.gltf")
      << R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],)"
         R"("buffers":[{"uri":"donn%C3%A9es.bin","byteLength":36}],"bufferViews":[{"buffer":0,"byteLength":36}],)"
         R"("accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]}],)"
         "\"images\":[{\"uri\":\"\xe6\xa3\xae.png\"}],"
         R"("textures":[{"source":0}],"materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}],)"
         R"("meshes":[{"primitives":[{"material":0,"attributes":{"POSITION":0}}]}]})";
  const float points[9] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
  std::ofstream(dir / u8"donn\u00e9es.bin", std::ios::binary).write(reinterpret_cast<const char *>(points), sizeof points);
  std::ofstream(dir / u8"\u68ee.png", std::ios::binary) << "\x89PNG\r\n\x1a\n";
  const auto utf8 = [&](const char8_t *name) {
    const std::u8string text = (dir / name).u8string();
    return std::string(text.begin(), text.end());
  };

  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_file(utf8(u8"\u00e9t\u00e9.x3d").c_str(), nullptr, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes frame{};
  REQUIRE(x3d_delta_view(delta, &frame, sizeof frame) == X3D_OK);
  CHECK(frame.added.count == 1);
  x3d_delta_free(delta);
  CHECK(x3d_session_destroy(session) == X3D_OK);

  const std::string output = utf8(u8"out/\u68ee.x3d");
  x3d_import_options options{};
  options.struct_size = sizeof options;
  options.output_path = output.c_str();
  x3d_diagnostics *warnings = nullptr;
  REQUIRE(x3d_doc_import_file(utf8(u8"\u68ee.gltf").c_str(), &options, &doc, &warnings) == X3D_OK);
  size_t count = 1;
  CHECK(x3d_diagnostics_count(warnings, &count) == X3D_OK);
  CHECK(count == 0);
  x3d_diagnostics_free(warnings);
  x3d_doc_free(doc);
  CHECK(fs::is_directory(dir / "out" / "assets"));
  CHECK_FALSE(fs::is_empty(dir / "out" / "assets"));
  fs::remove_all(dir);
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
    REQUIRE(x3d_doc_load_file("fixtures/parent.x3d", nullptr, &doc) == X3D_OK);
  }
  SUBCASE("relative base for memory and a sibling of a nested document") {
    const char xml[] = R"(<X3D><Scene><Inline DEF="I" url='"sub/deferred.x3d"'/>
      <IMPORT inlineDEF="I" importedDEF="Control" AS="In"/></Scene></X3D>)";
    REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, "fixtures", nullptr, nullptr, &doc) == X3D_OK);
  }
  fs::current_path(restore.original);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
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
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes frame{};
  REQUIRE(x3d_delta_view(delta, &frame, sizeof frame) == X3D_OK);
  CHECK(frame.added.count == 1);
  x3d_delta_free(delta);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("The C file loader detects gzipped ClassicVRML") {
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_file(X3D_C_TEST_GZIP, nullptr, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  CHECK(x3d_session_find_def(session, "ViewUpClose", &node) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API validation reports the document checks and profile exceedance") {
  const char xml[] =
      "<X3D version='4.0' profile='Interchange'><head>"
      "<meta name='a' content='b'/><meta name='a' content='b'/></head><Scene>"
      "<ProtoDeclare name='Unused'><ProtoBody><Group/></ProtoBody></ProtoDeclare>"
      "<TouchSensor DEF='1bad'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_diagnostics *diagnostics = nullptr;
  REQUIRE(x3d_doc_validate(doc, &diagnostics) == X3D_OK);
  x3d_doc_free(doc);
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(diagnostics, &count) == X3D_OK);
  unsigned seen = 0;
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic entry{};
    REQUIRE(x3d_diagnostics_at(diagnostics, i, &entry, sizeof entry) == X3D_OK);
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

TEST_CASE("C API fits a profile and version to a document and lists shortfalls") {
  const char xml[] = "<X3D version='4.1' profile='Interchange'><Scene>"
                     "<TouchSensor/><Shape><Box/></Shape></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  const char *profile = nullptr;
  REQUIRE(x3d_doc_fitting_profile(doc, &profile) == X3D_OK);
  CHECK(std::string(profile) == "Interactive");
  uint32_t major = 0, minor = 0;
  REQUIRE(x3d_doc_required_version(doc, &major, &minor) == X3D_OK);
  CHECK(major == 3);
  CHECK(minor == 0);

  x3d_shortfalls *list = nullptr;
  REQUIRE(x3d_doc_profile_shortfalls(doc, nullptr, &list) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_shortfalls_count(list, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_component_shortfall s{};
  REQUIRE(x3d_shortfalls_at(list, 0, &s, sizeof s) == X3D_OK);
  CHECK(std::string(s.component) == "PointingDeviceSensor");
  CHECK(s.level == 1);
  CHECK(std::string(s.node_types) == "TouchSensor");
  CHECK(x3d_shortfalls_at(list, 1, &s, sizeof s) == X3D_ERR_NOT_FOUND);
  x3d_shortfalls_free(list);
  REQUIRE(x3d_doc_profile_shortfalls(doc, "Interactive", &list) == X3D_OK);
  REQUIRE(x3d_shortfalls_count(list, &count) == X3D_OK);
  CHECK(count == 0);
  x3d_shortfalls_free(list);
  CHECK(x3d_doc_profile_shortfalls(doc, "Everything", &list) == X3D_ERR_ARGUMENT);
  CHECK(list == nullptr);
  x3d_doc_free(doc);

  // Newer content raises the required version.
  const char newer[] = "<X3D version='4.1' profile='Full'><Scene>"
                       "<Shape><PhysicalMaterial containerField='material'/></Shape></Scene></X3D>";
  REQUIRE(x3d_test_load(newer, sizeof newer - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_doc_required_version(doc, &major, &minor) == X3D_OK);
  CHECK(major == 4);
  x3d_doc_free(doc);
}

TEST_CASE("C API imports glTF and BVH models as documents") {
  const auto countNodes = [](x3d_doc *doc, const char *type) {
    x3d_buffer out{};
    REQUIRE(x3d_doc_write(doc, X3D_ENCODING_XML, &out) == X3D_OK);
    const std::string xml = textOf(out);
    x3d_buffer_free(&out);
    size_t n = 0;
    for (auto at = xml.find(std::string("<") + type); at != std::string::npos;
         at = xml.find(std::string("<") + type, at + 1))
      ++n;
    return n;
  };
  x3d_import_options options{};
  options.struct_size = sizeof options;
  options.no_textures = 1;
  x3d_doc *doc = nullptr;
  x3d_diagnostics *warnings = nullptr;
  REQUIRE(x3d_doc_import_file(X3D_C_TEST_GLB, &options, &doc, &warnings) == X3D_OK);
  REQUIRE(warnings != nullptr);
  x3d_diagnostics_free(warnings);
  CHECK(countNodes(doc, "Shape") == 2);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);

  // BVH by extension, with no warnings list.
  REQUIRE(x3d_doc_import_file(X3D_C_TEST_BVH, nullptr, &doc, nullptr) == X3D_OK);
  CHECK(countNodes(doc, "HAnimJoint") > 0);
  x3d_doc_free(doc);

  // The same glTF bytes a host fetched, in place.
  std::ifstream file(X3D_C_TEST_GLB, std::ios::binary);
  const std::vector<uint8_t> bytes((std::istreambuf_iterator<char>(file)), {});
  REQUIRE(x3d_doc_import_gltf(bytes.data(), bytes.size(), "twobox.glb", "https://example.test/m",
                              nullptr, nullptr, nullptr, &doc, nullptr) == X3D_OK);
  CHECK(countNodes(doc, "Shape") == 2);
  x3d_doc_free(doc);

  // A splat capture, by file and as bytes.
  REQUIRE(x3d_doc_import_file(X3D_C_TEST_SPZ, nullptr, &doc, nullptr) == X3D_OK);
  CHECK(countNodes(doc, "GaussianSplats") == 1);
  x3d_doc_free(doc);
  std::ifstream capture(X3D_C_TEST_SPZ, std::ios::binary);
  const std::vector<uint8_t> spz((std::istreambuf_iterator<char>(capture)), {});
  REQUIRE(x3d_doc_import_splats(spz.data(), spz.size(), "a.spz", &doc, &warnings) == X3D_OK);
  CHECK(countNodes(doc, "GaussianSplats") == 1);
  size_t warned = 0;
  REQUIRE(x3d_diagnostics_count(warnings, &warned) == X3D_OK);
  CHECK(warned == 1); // degree 4 coefficients
  x3d_diagnostics_free(warnings);
  x3d_doc_free(doc);
  CHECK(x3d_doc_import_splats(spz.data(), 40, nullptr, &doc, nullptr) == X3D_ERR_PARSE);
  CHECK(x3d_doc_import_splats(nullptr, 1, nullptr, &doc, nullptr) == X3D_ERR_ARGUMENT);

  // Failures.
  CHECK(x3d_doc_import_file("/nonexistent/model.glb", nullptr, &doc, nullptr) == X3D_ERR_IO);
  CHECK(doc == nullptr);
  options.backend = "nosuch";
  CHECK(x3d_doc_import_file(X3D_C_TEST_GLB, &options, &doc, nullptr) == X3D_ERR_PARSE);
  options.backend = nullptr;
  options.autoplay = 7;
  CHECK(x3d_doc_import_file(X3D_C_TEST_GLB, &options, &doc, nullptr) == X3D_ERR_ARGUMENT);
  const uint8_t junk[] = {1, 2, 3, 4};
  CHECK(x3d_doc_import_gltf(junk, sizeof junk, nullptr, nullptr, nullptr, nullptr, nullptr, &doc,
                            nullptr) == X3D_ERR_PARSE);
}

namespace {

std::string writeXml(const x3d_doc *doc) {
  x3d_buffer out{};
  REQUIRE(x3d_doc_write(doc, X3D_ENCODING_XML, &out) == X3D_OK);
  std::string text = textOf(out);
  x3d_buffer_free(&out);
  return text;
}

std::string fieldText(x3d_doc *doc, const x3d_doc_node *node, const char *field) {
  x3d_buffer out{};
  REQUIRE(x3d_doc_get_field_text(doc, node, field, &out) == X3D_OK);
  std::string text = textOf(out);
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
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);

  // walk: roots, then a node field
  size_t count = 0;
  REQUIRE(x3d_doc_child_count(doc, nullptr, nullptr, &count) == X3D_OK);
  CHECK(count == 2);
  x3d_doc_node *spin = nullptr, *again = nullptr, *shape = nullptr;
  REQUIRE(x3d_doc_child_at(doc, nullptr, nullptr, 0, &spin) == X3D_OK);
  REQUIRE(x3d_doc_find_def(doc, "Spin", &again) == X3D_OK);
  CHECK(spin == again);
  REQUIRE(x3d_doc_child_at(doc, spin, "children", 0, &shape) == X3D_OK);
  x3d_doc_node_info info{};
  REQUIRE(x3d_doc_node_describe(doc, shape, &info, sizeof info) == X3D_OK);
  CHECK(str(info.type) == "Shape");
  CHECK(info.def.size == 0);
  CHECK(info.in_scene == 1);
  CHECK(x3d_doc_child_at(doc, spin, "children", 1, &again) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_doc_child_count(doc, spin, "translation", &count) == X3D_ERR_TYPE);
  CHECK(x3d_doc_find_def(doc, "Nope", &again) == X3D_ERR_NOT_FOUND);

  // fields as text
  REQUIRE(x3d_doc_field_count(doc, spin, &count) == X3D_OK);
  CHECK(count > 5);
  x3d_field_desc desc{};
  bool sawTranslation = false;
  for (size_t i = 0; i < count; ++i) {
    REQUIRE(x3d_doc_field_at(doc, spin, i, &desc, sizeof desc) == X3D_OK);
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
  REQUIRE(x3d_doc_node_describe(doc, shape, &info, sizeof info) == X3D_OK);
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
  REQUIRE(x3d_doc_route_at(doc, 0, &route, sizeof route) == X3D_OK);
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
  REQUIRE(x3d_doc_route_at(doc, 1, &route, sizeof route) == X3D_OK);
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
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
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
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_doc_node *ball = nullptr, *holder = nullptr, *again = nullptr;
  REQUIRE(x3d_doc_find_def(doc, "B", &ball) == X3D_OK);
  x3d_doc_node_info info{};
  REQUIRE(x3d_doc_node_describe(doc, ball, &info, sizeof info) == X3D_OK);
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
  REQUIRE(x3d_doc_child_at(doc, holder, "children", 0, &again) == X3D_OK);
  CHECK(again == ball);
  CHECK(x3d_doc_child_count(doc, ball, "children", &count) == X3D_ERR_UNSUPPORTED);

  // a new instance by PROTO name
  x3d_doc_node *ball2 = nullptr;
  REQUIRE(x3d_doc_create_node(doc, "Ball", &ball2) == X3D_OK);
  REQUIRE(x3d_doc_set_field_text(doc, ball2, "size", "3") == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, holder, nullptr, SIZE_MAX, ball2) == X3D_OK);
  // out and back in: the instance gets a fresh body and keeps its handle
  REQUIRE(x3d_doc_remove(doc, holder, "children", 1) == X3D_OK);
  REQUIRE(x3d_doc_node_describe(doc, ball2, &info, sizeof info) == X3D_OK);
  CHECK(info.in_scene == 0);
  REQUIRE(x3d_doc_set_field_text(doc, ball2, "size", "3") == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, holder, "children", SIZE_MAX, ball2) == X3D_OK);
  REQUIRE(x3d_doc_child_at(doc, holder, "children", 1, &again) == X3D_OK);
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
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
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
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_doc_node *s1 = nullptr, *s2 = nullptr;
  REQUIRE(x3d_doc_find_def(doc, "S1", &s1) == X3D_OK);
  REQUIRE(x3d_doc_set_field_text(doc, s1, "period", "4") == X3D_OK);
  REQUIRE(x3d_doc_remove(doc, nullptr, nullptr, 0) == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, nullptr, nullptr, SIZE_MAX, s1) == X3D_OK);
  REQUIRE(x3d_doc_create_node(doc, "Spinner", &s2) == X3D_OK);
  REQUIRE(x3d_doc_set_def(doc, s2, "S2") == X3D_OK);
  REQUIRE(x3d_doc_insert(doc, nullptr, nullptr, SIZE_MAX, s2) == X3D_OK);

  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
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

TEST_SUITE_END();
