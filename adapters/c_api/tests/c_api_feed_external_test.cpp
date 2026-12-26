// External geometry through the C ABI: host-decoded packed layouts, the
// built-in STL reader, nested Inline base URLs and pending reads.
#include "doctest/doctest.h"
#include "c_api_test.h"

#if defined(X3D_HAVE_EXT)
#include "XmlLite.hpp" // stands in for the host's XML parser, outside the C adapter
#endif

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("c_api_feed_external");

namespace c_api_feed_external {

const char *const kDeclaration = R"(
  <ExternProtoDeclare name='ExternalGeometry' url='"urn:x3d-cpp-gen:ext:ExternalGeometry"'>
    <field name='url' type='MFString' accessType='initializeOnly'/>
    <field name='bboxCenter' type='SFVec3f' accessType='initializeOnly'/>
    <field name='bboxSize' type='SFVec3f' accessType='initializeOnly'/>
    <field name='contentType' type='SFString' accessType='initializeOnly'/>
  </ExternProtoDeclare>)";

std::string shape(const std::string &url, const std::string &contentType = "") {
  std::string out = "<Shape><Appearance><Material/></Appearance>"
                    "<ProtoInstance name='ExternalGeometry' containerField='geometry'>"
                    "<fieldValue name='url' value='\"" + url + "\"'/>";
  if (!contentType.empty())
    out += "<fieldValue name='contentType' value='" + contentType + "'/>";
  return out + "</ProtoInstance></Shape>";
}

std::string world(const std::string &body) {
  return std::string("<X3D profile='Full' version='4.0'><Scene>") + kDeclaration + body +
         "</Scene></X3D>";
}

// Documents and buffers the resource handler serves, keyed by resolved URL.
struct Files {
  std::map<std::string, std::vector<uint8_t>> bytes;
  std::map<std::string, int> pendingAnswers; // PENDING this many times first
  std::vector<std::string> asked;

  void put(const std::string &url, const std::string &text) {
    bytes[url] = std::vector<uint8_t>(text.begin(), text.end());
  }
  // Logs the request. True while it still answers PENDING.
  bool take(const std::string &url) {
    asked.push_back(url);
    const auto pending = pendingAnswers.find(url);
    if (pending == pendingAnswers.end() || pending->second <= 0) return false;
    --pending->second;
    return true;
  }
  static x3d_resource_status serve(void *user, const char *url, x3d_resource_kind,
                                   x3d_resource_reply *reply) {
    auto &files = *static_cast<Files *>(user);
    if (files.take(url)) return X3D_RESOURCE_STATUS_PENDING;
    const auto found = files.bytes.find(url);
    if (found == files.bytes.end()) return X3D_RESOURCE_STATUS_FAILED;
    return x3d_test_reply(reply, found->second.data(), found->second.size());
  }
};

x3d_doc *load(const std::string &xml, Files *files, x3d_status expect = X3D_OK) {
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.encoding = X3D_ENCODING_XML;
  options.base_dir = "https://example.test/world";
  options.resource_handler = files ? Files::serve : nullptr;
  options.resource_user = files;
  options.extensions = 1;
  x3d_doc *doc = nullptr;
  CHECK(x3d_test_load_with(xml.data(), xml.size(), &options, &doc) == expect);
  return doc;
}

std::vector<uint32_t> added(x3d_session *session, bool snapshot = false) {
  x3d_delta *delta = nullptr;
  REQUIRE((snapshot ? x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) : x3d_session_delta(session, X3D_VIEW_NONE, &delta)) ==
          X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  std::vector<uint32_t> ids(changes.added.data, changes.added.data + changes.added.count);
  x3d_delta_free(delta);
  return ids;
}

template <class T> void append(std::vector<uint8_t> &out, T value) {
  uint8_t bytes[sizeof value];
  std::memcpy(bytes, &value, sizeof value);
  out.insert(out.end(), bytes, bytes + sizeof value);
}

// One interleaved triangle: float position, normalized short normal (padded
// to four shorts) and normalized ushort texcoord 0 in a 24-byte stride; float texcoord 1 and
// normalized ubyte RGBA (or RGB) colour in their own slabs; ushort indices.
struct Triangle {
  std::vector<uint8_t> vertices, uv1, colors, indices;
  uint8_t colorComponents = 4;

  explicit Triangle(uint8_t components) : colorComponents(components) {
    const float p[3][3] = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
    for (int v = 0; v < 3; ++v) {
      for (float c : p[v]) append(vertices, c);
      append<int16_t>(vertices, 0);
      append<int16_t>(vertices, 0);
      append<int16_t>(vertices, 32767);
      append<int16_t>(vertices, 0);
      append<uint16_t>(vertices, static_cast<uint16_t>(v == 1 ? 65535 : 0));
      append<uint16_t>(vertices, static_cast<uint16_t>(v == 2 ? 65535 : 0));
      append(uv1, 0.25f * static_cast<float>(v));
      append(uv1, 0.5f);
      for (uint8_t c = 0; c < components; ++c) colors.push_back(c == 3 ? 51 : 255);
    }
    for (uint16_t i : {0, 1, 2}) append(indices, i);
  }

  x3d_packed_mesh mesh() const {
    x3d_packed_mesh m{};
    auto &position = m.attributes[X3D_PACKED_POSITION];
    position = {vertices.data(), vertices.size(), 0, 24, X3D_COMPONENT_FLOAT, 3, 0};
    m.attributes[X3D_PACKED_NORMAL] = {vertices.data(), vertices.size(), 12, 24,
                                       X3D_COMPONENT_SHORT, 3, 1};
    m.attributes[X3D_PACKED_TEXCOORD0] = {vertices.data(), vertices.size(), 20, 24,
                                          X3D_COMPONENT_USHORT, 2, 1};
    m.attributes[X3D_PACKED_TEXCOORD1] = {uv1.data(), uv1.size(), 0, 0, X3D_COMPONENT_FLOAT, 2, 0};
    m.attributes[X3D_PACKED_COLOR] = {colors.data(), colors.size(), 0, 0, X3D_COMPONENT_UBYTE,
                                      colorComponents, 1};
    m.indices = indices.data();
    m.index_size = indices.size();
    m.index_type = X3D_COMPONENT_USHORT;
    m.vertex_count = 3;
    m.index_count = 3;
    m.topology = X3D_TOPOLOGY_TRIANGLES;
    m.ccw = 1;
    m.solid = 1;
    return m;
  }
};

struct Host {
  Triangle triangle{4};
  int pending = 0;               // answer PENDING this many times first
  bool corruptIndex = false;
  std::vector<std::string> bases, urls, types, names;
  std::vector<x3d_status> busy;  // a session call made from the callback
  x3d_session *session = nullptr;

  static x3d_resource_status decode(void *user, const x3d_external_geometry_request *request,
                                    x3d_packed_mesh *out) {
    auto &host = *static_cast<Host *>(user);
    host.bases.emplace_back(request->base_url);
    host.types.emplace_back(request->content_type);
    host.names.emplace_back(request->type_name);
    for (size_t i = 0; i < request->url_count; ++i) host.urls.emplace_back(request->urls[i]);
    if (host.session) {
      size_t count = 0;
      host.busy.push_back(x3d_session_item_count(host.session, &count));
    }
    if (host.pending > 0) {
      --host.pending;
      return X3D_RESOURCE_STATUS_PENDING;
    }
    *out = host.triangle.mesh();
    if (host.corruptIndex) host.triangle.indices[4] = 7; // index 2 becomes 7: past vertex_count
    return X3D_RESOURCE_STATUS_READY;
  }

  x3d_session *open(x3d_doc *doc, Files *files = nullptr) {
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.resource_handler = files ? Files::serve : nullptr;
    options.resource_user = files;
    options.external_geometry = decode;
    options.external_geometry_user = this;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    return session;
  }
};

struct Mesh {
  x3d_mesh *mesh = nullptr;
  x3d_mesh_data data{};
  Mesh(x3d_session *session, uint32_t id) {
    REQUIRE(x3d_session_item_mesh(session, id, &mesh) == X3D_OK);
    REQUIRE(x3d_mesh_view(mesh, &data, sizeof data) == X3D_OK);
  }
  ~Mesh() { x3d_mesh_free(mesh); }
};


#if defined(X3D_HAVE_EXT)

// A C host's document and mesh callbacks share a descriptor table. The
// fixture handles plain XML and one Float32 triangle per descriptor.
struct BinaryHost {
  Files files;
  std::map<std::string, std::string> documents;
  std::map<std::string, std::string> adapted;
  using Attributes = std::map<std::string, std::string>;
  std::map<std::string, Attributes> descriptors;

  void write(const x3d::xml::Element &element, std::string &out) {
    if (element.name == "BinaryGeometry") {
      out += "<ProtoInstance name='ExternalGeometry' containerField='geometry'";
      if (const auto *use = element.attr("USE")) {
        out += " USE='" + x3d::xml::escape(*use) + "'/>";
        return;
      }
      if (const auto *def = element.attr("DEF")) out += " DEF='" + x3d::xml::escape(*def) + "'";
      const auto key = "urn:example:mesh:" + std::to_string(descriptors.size());
      descriptors.try_emplace(key, element.attributes.begin(), element.attributes.end());
      out += "><fieldValue name='url' value='\"" + key + "\"'/>"
             "<fieldValue name='contentType' value='model/x-binary-geometry'/>"
             "</ProtoInstance>";
      return;
    }
    out += "<" + element.name;
    for (const auto &[name, value] : element.attributes)
      out += " " + name + "='" + x3d::xml::escape(value) + "'";
    out += ">" + x3d::xml::escape(element.text);
    if (element.name == "Scene") out += kDeclaration;
    for (const auto &child : element.children) write(*child, out);
    out += "</" + element.name + ">";
  }

  std::string adapt(const std::string &xml) {
    if (xml.find("BinaryGeometry") == std::string::npos) return xml;
    std::string result;
    write(*x3d::xml::parse(xml), result);
    return result;
  }

  static x3d_resource_status fetch(void *user, const char *url, x3d_resource_kind kind,
                                  x3d_resource_reply *reply) {
    auto &host = *static_cast<BinaryHost *>(user);
    if (kind != X3D_RESOURCE_KIND_INLINE && kind != X3D_RESOURCE_KIND_EXTERNPROTO)
      return Files::serve(&host.files, url, kind, reply);
    const auto source = host.documents.find(url);
    if (source == host.documents.end()) return X3D_RESOURCE_STATUS_FAILED;
    if (host.files.pendingAnswers[url] > 0) {
      --host.files.pendingAnswers[url];
      return X3D_RESOURCE_STATUS_PENDING;
    }
    auto [entry, added] = host.adapted.try_emplace(url);
    if (added) entry->second = host.adapt(source->second);
    return x3d_test_reply(reply, entry->second.data(), entry->second.size());
  }

  static x3d_resource_status decode(void *user, const x3d_external_geometry_request *request,
                                   x3d_packed_mesh *mesh) {
    auto &host = *static_cast<BinaryHost *>(user);
    if (std::strcmp(request->type_name, "ExternalGeometry") || request->url_count != 1 ||
        std::strcmp(request->content_type, "model/x-binary-geometry"))
      return X3D_RESOURCE_STATUS_FAILED;
    const auto found = host.descriptors.find(request->urls[0]);
    if (found == host.descriptors.end()) return X3D_RESOURCE_STATUS_FAILED;
    const auto &desc = found->second;
    if (!desc.contains("coord") || !desc.contains("coordType") || desc.at("coordType") != "Float32" ||
        !desc.contains("vertexCount") || desc.at("vertexCount") != "3")
      return X3D_RESOURCE_STATUS_FAILED;
    const auto path = std::string(request->base_url) + "/" + desc.at("coord");
    if (path.find('\0') != std::string::npos) return X3D_RESOURCE_STATUS_FAILED;
    if (host.files.take(path)) return X3D_RESOURCE_STATUS_PENDING;
    const auto positions = host.files.bytes.find(path);
    if (positions == host.files.bytes.end() || positions->second.size() != 9 * sizeof(float))
      return X3D_RESOURCE_STATUS_FAILED;
    mesh->attributes[X3D_PACKED_POSITION] = {positions->second.data(), positions->second.size(), 0, 0, X3D_COMPONENT_FLOAT, 3, 0};
    mesh->vertex_count = 3;
    mesh->topology = X3D_TOPOLOGY_TRIANGLES;
    mesh->ccw = 1;
    mesh->solid = !desc.contains("solid") || desc.at("solid") == "true";
    return X3D_RESOURCE_STATUS_READY;
  }
};

TEST_CASE("C external geometry: host adapts BinaryGeometry in main, EXTERNPROTO and late Inline") {
  BinaryHost host;
  const std::string base = "https://example.test/world";
  const std::string shapeXml = R"(<Shape><BinaryGeometry DEF='Tri' coord='tri.bin' coordType='Float32'
                                                        vertexCount='3' solid='false'/></Shape>)";
  auto document = [](const std::string &body) {
    return "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
  };
  host.documents[base + "/lib/item.x3d"] = document(
      "<ProtoDeclare name='Item'><ProtoBody>" + shapeXml + "</ProtoBody></ProtoDeclare>");
  host.documents[base + "/sub/child.x3d"] = document(shapeXml);
  host.files.pendingAnswers[base + "/sub/child.x3d"] = 1;
  host.files.pendingAnswers[base + "/sub/tri.bin"] = 1;
  for (const std::string dir : {"", "/lib", "/sub"})
    for (float v : {0.f, 0.f, 0.f, dir == "/sub" ? 2.f : 1.f, 0.f, 0.f, 0.f, 1.f, 0.f})
      append(host.files.bytes[base + dir + "/tri.bin"], v);

  const auto xml = host.adapt(document(
      R"(<ExternProtoDeclare name='External' url='"lib/item.x3d#Item"'/>)" + shapeXml +
      R"(<Shape><BinaryGeometry USE='Tri'/></Shape>)"
      R"(<ProtoInstance name='External'/><Inline url='"sub/child.x3d"'/>)"));
  x3d_load_options loadOptions{};
  loadOptions.struct_size = sizeof loadOptions;
  loadOptions.extensions = 1;
  loadOptions.base_dir = base.c_str();
  loadOptions.resource_handler = BinaryHost::fetch;
  loadOptions.resource_user = &host;
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &loadOptions, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = BinaryHost::fetch;
  options.external_geometry = BinaryHost::decode;
  options.resource_user = options.external_geometry_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  CHECK(added(session, true).size() == 3);
  CHECK(host.descriptors.size() == 2);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  (void)added(session); // loading the Inline can republish the existing placements
  size_t count = 0;
  REQUIRE(x3d_session_item_count(session, &count) == X3D_OK);
  CHECK(count == 3); // the Inline's buffer is still pending
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  const auto ids = added(session);
  CHECK(ids.size() == 1);
  if (!ids.empty()) {
    const Mesh m(session, ids.front());
    REQUIRE(m.data.vertex_count == 3);
    CHECK(m.data.positions[3] == 2);
    CHECK(m.data.solid == 0);
  }
  CHECK(host.descriptors.size() == 3);
  CHECK(std::count(host.files.asked.begin(), host.files.asked.end(), base + "/tri.bin") > 0);
  CHECK(std::count(host.files.asked.begin(), host.files.asked.end(), base + "/lib/tri.bin") > 0);
  CHECK(std::count(host.files.asked.begin(), host.files.asked.end(), base + "/sub/tri.bin") == 2);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C external geometry: a host-decoded packed layout reads as a mesh") {
  for (uint8_t components : {uint8_t{4}, uint8_t{3}}) {
    CAPTURE(components);
    Host host;
    host.triangle = Triangle(components);
    x3d_session *session = host.open(load(world(shape("tri.bin", "model/x-binary")), nullptr));
    const auto ids = added(session, true);
    REQUIRE(ids.size() == 1);
    CHECK(host.bases.at(0) == "https://example.test/world");
    CHECK(host.urls.at(0) == "tri.bin");
    CHECK(host.types.at(0) == "model/x-binary");
    CHECK(host.names.at(0) == "ExternalGeometry");

    const Mesh m(session, ids[0]);
    REQUIRE(m.data.vertex_count == 3);
    REQUIRE(m.data.index_count == 3);
    CHECK(m.data.topology == X3D_TOPOLOGY_TRIANGLES);
    CHECK(m.data.ccw == 1);
    CHECK(m.data.solid == 1);
    CHECK(m.data.positions[3] == doctest::Approx(1));
    REQUIRE(m.data.normals != nullptr);
    CHECK(m.data.normals[2] == doctest::Approx(1));
    // Both UV sets come from the packed layout: normalized ushort set 0.
    REQUIRE(m.data.texcoord_set_count == 2);
    REQUIRE(m.data.texcoords != nullptr);
    CHECK(m.data.texcoords[2] == doctest::Approx(1)); // vertex 1 s
    CHECK(m.data.texcoords[5] == doctest::Approx(1)); // vertex 2 t
    const float *set1 = nullptr;
    REQUIRE(x3d_mesh_texcoord_set_at(m.mesh, 1, &set1) == X3D_OK);
    CHECK(set1[2] == doctest::Approx(0.25));
    CHECK(set1[3] == doctest::Approx(0.5));
    // Vertex alpha only when the colour view has four components.
    REQUIRE(m.data.colors != nullptr);
    CHECK(m.data.colors[0] == doctest::Approx(1));
    CHECK(m.data.color_alpha == (components == 4 ? 1 : 0));
    CHECK(m.data.colors[3] == doctest::Approx(components == 4 ? 0.2 : 1));
    CHECK(m.data.indices[2] == 2);

    x3d_mesh *deformed = nullptr;
    REQUIRE(x3d_session_item_deformed_mesh(session, ids[0], &deformed) == X3D_OK);
    x3d_mesh_data d{};
    REQUIRE(x3d_mesh_view(deformed, &d, sizeof d) == X3D_OK);
    CHECK(d.vertex_count == 3);
    x3d_mesh_free(deformed);
    x3d_session_destroy(session);
  }
}

TEST_CASE("C external geometry: session calls from the handler are refused") {
  Host host;
  x3d_session *session = host.open(load(world(shape("tri.bin")), nullptr));
  host.pending = 1;
  CHECK(added(session, true).empty());
  host.session = session;
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  CHECK(added(session).size() == 1);
  REQUIRE_FALSE(host.busy.empty());
  CHECK(host.busy.back() == X3D_ERR_BUSY);
  x3d_session_destroy(session);
}

TEST_CASE("C external geometry: a layout the SDK cannot read draws nothing") {
  Host host;
  host.corruptIndex = true;
  x3d_session *session = host.open(load(world(shape("tri.bin")), nullptr));
  CHECK(added(session, true).empty());
  x3d_session_destroy(session);
}

TEST_CASE("C external geometry: a pending answer is asked again until ready") {
  Host host;
  host.pending = 2;
  x3d_session *session = host.open(load(world(shape("tri.bin")), nullptr));
  CHECK(added(session, true).empty());
  CHECK(added(session).empty()); // no tick: nothing asks again
  CHECK(host.bases.size() == 1);
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  CHECK(added(session).empty());
  REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK);
  const auto ids = added(session);
  REQUIRE(ids.size() == 1);
  CHECK(host.bases.size() == 3);
  CHECK(Mesh(session, ids[0]).data.vertex_count == 3);
  REQUIRE(x3d_session_tick(session, 0.3) == X3D_OK);
  CHECK(added(session).empty());
  CHECK(host.bases.size() == 3); // a ready mesh is not asked again
  x3d_session_destroy(session);
}

TEST_CASE("C external geometry: Inline content resolves against its own document") {
  Files files;
  files.put("https://example.test/world/sub/inner.x3d", world(shape("tri.bin")));
  Host host;
  host.pending = 1;
  x3d_session *session =
      host.open(load(world("<Inline url='\"sub/inner.x3d\"'/>"), &files), &files);
  CHECK(added(session, true).empty());
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  const auto ids = added(session);
  REQUIRE(ids.size() == 1);
  REQUIRE(host.bases.size() == 2);
  for (const auto &base : host.bases) CHECK(base == "https://example.test/world/sub");
  x3d_session_destroy(session);
}

// Binary STL: an 80-byte header, a triangle count and 50-byte records.
std::string stl() {
  std::vector<uint8_t> bytes(84, 0);
  bytes[80] = 1;
  for (float v : {0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f, 0.f, 0.f, 1.f, 0.f}) append(bytes, v);
  append<uint16_t>(bytes, 0);
  return std::string(bytes.begin(), bytes.end());
}

TEST_CASE("C external geometry: the built-in STL reader fetches through the handler") {
  Files files;
  files.put("https://example.test/world/sub/inner.x3d", world(shape("tri.stl")));
  files.put("https://example.test/world/sub/tri.stl", stl());
  files.pendingAnswers["https://example.test/world/sub/tri.stl"] = 1;
  x3d_doc *doc = load(world("<Inline url='\"sub/inner.x3d\"'/>"), &files);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = Files::serve;
  options.resource_user = &files;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  CHECK(added(session, true).empty());
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  const auto ids = added(session);
  REQUIRE(ids.size() == 1);
  CHECK(files.asked.back() == "https://example.test/world/sub/tri.stl");
  const Mesh m(session, ids[0]);
  CHECK(m.data.vertex_count == 3);
  CHECK(m.data.texcoord_set_count == 0);
  CHECK(m.data.colors == nullptr);
  REQUIRE(m.data.normals != nullptr);
  CHECK(m.data.normals[2] == doctest::Approx(1));
  x3d_session_destroy(session);
}

TEST_CASE("C external geometry: local files load STL beside each document") {
  namespace fs = std::filesystem;
  const fs::path root = fs::temp_directory_path() / "x3d_c_external_geometry";
  fs::remove_all(root);
  fs::create_directories(root / "sub");
  const auto write = [](const fs::path &path, const std::string &text) {
    std::ofstream(path, std::ios::binary) << text;
  };
  write(root / "world.x3d", world("<Inline url='\"sub/inner.x3d\"'/>"));
  write(root / "sub" / "inner.x3d", world(shape("tri.stl")));
  write(root / "sub" / "tri.stl", stl());
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.extensions = 1;
  x3d_doc *doc = nullptr;
  const x3d_status loaded =
      x3d_doc_load_file((root / "world.x3d").string().c_str(), &options, &doc);
  INFO(std::string(x3d_last_error()));
  REQUIRE(loaded == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const auto ids = added(session, true);
  REQUIRE(ids.size() == 1);
  CHECK(Mesh(session, ids[0]).data.vertex_count == 3);
  x3d_session_destroy(session);
  fs::remove_all(root);
}

#else

TEST_CASE("C external geometry: extensions need the ext layer") {
  load(world(""), nullptr, X3D_ERR_UNSUPPORTED);
}

#endif

TEST_CASE("C external geometry: an unresolved EXTERNPROTO instance reaches the handler") {
  const std::string xml = world(shape("tri.bin", "model/x-binary"));
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  Host host;
  x3d_session *session = host.open(doc);
  CHECK(added(session, true).size() == 1);
  REQUIRE(host.names.size() == 1);
  CHECK(host.names[0] == "ExternalGeometry");
  CHECK(host.urls == std::vector<std::string>{"tri.bin"});
  CHECK(host.types[0] == "model/x-binary");
  x3d_session_destroy(session);
}

#if defined(X3D_HAVE_EXT)
TEST_CASE("C external geometry: topology, limits and a failed answer") {
  struct Points {
    x3d_topology topology{};
    uint32_t vertexCount = 2, indexCount = 0;
    x3d_resource_status answer = X3D_RESOURCE_STATUS_READY;
    int asked = 0;
    const float positions[6] = {0, 0, 0, 1, 2, 3};
  };
  const x3d_external_geometry_handler handler = [](void *user, const x3d_external_geometry_request *,
                                                   x3d_packed_mesh *out) -> x3d_resource_status {
    auto &points = *static_cast<Points *>(user);
    ++points.asked;
    out->attributes[X3D_PACKED_POSITION] = {reinterpret_cast<const uint8_t *>(points.positions),
                                            sizeof points.positions, 0, 0, X3D_COMPONENT_FLOAT, 3, 0};
    out->vertex_count = points.vertexCount;
    out->index_count = points.indexCount;
    out->topology = points.topology;
    return points.answer;
  };
  const auto draw = [&](Points &points) {
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.external_geometry = handler;
    options.external_geometry_user = &points;
    options.max_mesh_vertices = 1000;
    x3d_doc *doc = load(world(shape("p.bin")), nullptr);
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    const auto ids = added(session, true);
    x3d_topology drawn{};
    if (!ids.empty()) {
      const Mesh m(session, ids[0]);
      CHECK(m.data.vertex_count == 2);
      CHECK(m.data.positions[5] == 3);
      drawn = m.data.topology;
    } else { // a refused answer is not asked for again by a tick
      REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
      CHECK(added(session).empty());
      CHECK(points.asked == 1);
    }
    x3d_session_destroy(session);
    return drawn;
  };
  Points lines, dots, unnamed, many, indexed, failed;
  lines.topology = X3D_TOPOLOGY_LINES;
  CHECK(draw(lines) == X3D_TOPOLOGY_LINES);
  dots.topology = X3D_TOPOLOGY_POINTS;
  CHECK(draw(dots) == X3D_TOPOLOGY_POINTS);
  unnamed.topology = x3d_topology(X3D_TOPOLOGY_POINTS + 1);
  CHECK(draw(unnamed) == 0);
  many.vertexCount = 1001;
  CHECK(draw(many) == 0);
  indexed.indexCount = UINT32_MAX;
  CHECK(draw(indexed) == 0);
  failed.answer = X3D_RESOURCE_STATUS_FAILED;
  CHECK(draw(failed) == 0);
}
#endif

} // namespace c_api_feed_external

TEST_SUITE_END();
