#include "c_api_feed_test_detail.hpp"

#include <cmath>
#include <map>
#include <set>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_text");

namespace {
struct GlyphHost {
  uint32_t metricsSize = 0;
  int calls = 0;
  bool pending = false;
  std::string family, style, language;
  const x3d_session *session = nullptr; // probed for re-entry once set
  x3d_status reentry = X3D_OK;
};

x3d_glyph_status hostGlyph(void *user, const x3d_glyph_request *request, x3d_glyph_metrics *out) {
  auto &host = *static_cast<GlyphHost *>(user);
  ++host.calls;
  host.family = request->family;
  host.style = request->style;
  host.language = request->language;
  if (host.session) {
    size_t count = 0;
    host.reentry = x3d_session_item_count(host.session, &count);
  }
  if (host.pending) return X3D_GLYPH_PENDING;
  // Glyph cell n of a 16-wide atlas row.
  const float n = static_cast<float>(request->codepoint % 16);
  host.metricsSize = out->struct_size;
  out->advance_em = 0.5f;
  out->has_atlas_uv = 1;
  out->u0 = n / 16;
  out->u1 = (n + 1) / 16;
  out->v0 = 0;
  out->v1 = 1;
  out->atlas = 7;
  return X3D_GLYPH_READY;
}
} // namespace

TEST_CASE("C feed: a host glyph handler gives Text metrics and atlas texcoords") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/></Appearance>
      <Text string='"AB"'><FontStyle family='"SANS"' style='BOLD' language='en'/></Text></Shape>
  </Scene></X3D>)";
  GlyphHost host;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.glyph_handler = hostGlyph;
  options.glyph_user = &host;
  Session s(xml, &options);
  REQUIRE(s.items.size() == 1);
  CHECK(host.calls > 0);
  CHECK(host.metricsSize == sizeof(x3d_glyph_metrics));
  CHECK(host.family == "SANS");
  CHECK(host.style == "BOLD");
  CHECK(host.language == "en");

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, s.items[0], &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m, sizeof m) == X3D_OK);
  CHECK(m.glyph_mesh == 1);
  REQUIRE(m.vertex_count == 8); // two quads
  REQUIRE(m.texcoords != nullptr);
  float maxX = 0, maxU = 0;
  for (size_t i = 0; i < m.vertex_count; ++i) {
    maxX = std::max(maxX, m.positions[3 * i]);
    maxU = std::max(maxU, m.texcoords[2 * i]);
  }
  CHECK(maxX == doctest::Approx(1.0f)); // two 0.5 em advances at size 1
  CHECK(maxU == doctest::Approx(3.0f / 16)); // 'B' is U+0042, cell 2
  REQUIRE(m.texcoord_set_count == 1);
  const float *appearance = nullptr;
  REQUIRE(x3d_mesh_texcoord_set_at(mesh, 0, &appearance) == X3D_OK);
  REQUIRE(appearance != nullptr);
  for (size_t i = 0; i < m.vertex_count; ++i) {
    CHECK(appearance[2 * i] == doctest::Approx(m.positions[3 * i]));
    CHECK(appearance[2 * i + 1] == doctest::Approx(m.positions[3 * i + 1]));
  }
  CHECK(m.has_glyph_atlas == 1);
  CHECK(m.glyph_atlas == 7);
  CHECK(m.glyph_atlas_revision == 0);
  x3d_mesh_free(mesh);

  // New glyph data in atlas 7 refreshes the Text without a tick.
  REQUIRE(x3d_session_invalidate_glyphs(s.session, 7) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  REQUIRE(changes.updated_geometry.count == 1);
  CHECK(changes.updated_geometry.data[0] == s.items[0]);
  x3d_delta_free(delta);
  REQUIRE(x3d_session_item_mesh(s.session, s.items[0], &mesh) == X3D_OK);
  REQUIRE(x3d_mesh_view(mesh, &m, sizeof m) == X3D_OK);
  CHECK(m.glyph_atlas_revision == 1);
  x3d_mesh_free(mesh);

  // Session calls from the handler are refused.
  host.session = s.session;
  REQUIRE(x3d_session_invalidate_glyphs(s.session, 7) == X3D_OK);
  REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);
  CHECK(host.reentry == X3D_ERR_BUSY);
  host.session = nullptr;
}

TEST_CASE("C feed: pending glyphs have no quads, and no handler keeps the monospace stub") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Text string='"AB"'/></Shape></Scene></X3D>)";
  GlyphHost host;
  host.pending = true;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.glyph_handler = hostGlyph;
  options.glyph_user = &host;
  {
    Session s(xml, &options);
    CHECK(host.calls > 0);
    CHECK(s.items.empty());
  }
  Session plain(xml);
  REQUIRE(plain.items.size() == 1);
  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(plain.session, plain.items[0], &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m, sizeof m) == X3D_OK);
  CHECK(m.glyph_mesh == 1);
  CHECK(m.has_glyph_atlas == 0);
  x3d_mesh_free(mesh);
}

TEST_CASE("C feed: a host text handler shapes a line, or leaves it to the glyph handler") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Text string='"fi" "AB"'><FontStyle family='"SANS"' size='2' language='ar' leftToRight='false'/></Text></Shape>
  </Scene></X3D>)";
  struct Host {
    GlyphHost glyphs;
    std::string text, family, language;
    bool horizontal = false, leftToRight = true, pending = false;
    float advance = 0.75f;
  } host;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.glyph_handler = hostGlyph;
  options.glyph_user = &host.glyphs;
  options.text_user = &host;
  options.text_handler = [](void *user, const x3d_text_request *request, x3d_text_line *out) -> uint8_t {
    auto &h = *static_cast<Host *>(user);
    const std::string text(request->text.data, request->text.size);
    if (text != "fi") return 0;
    h.text = text;
    h.family = request->family;
    h.language = request->language;
    h.horizontal = request->horizontal != 0;
    h.leftToRight = request->left_to_right != 0;
    // One glyph for both letters.
    static const x3d_text_quad quad{-0.7f, 0.5f, 0.6f, 0.7f, 0.25f, 0.f, 0.5f, 1.f};
    out->advance_em = h.advance;
    out->quads = &quad;
    out->quad_count = 1;
    out->atlas = 7;
    out->pending = h.pending;
    return 1;
  };
  const auto quads = [&](Session &s, x3d_mesh **mesh) {
    x3d_mesh_data m{};
    REQUIRE(s.items.size() == 1);
    REQUIRE(x3d_session_item_mesh(s.session, s.items[0], mesh) == X3D_OK);
    REQUIRE(x3d_mesh_view(*mesh, &m, sizeof m) == X3D_OK);
    return m;
  };
  Session s(xml, &options);
  CHECK(host.text == "fi");
  CHECK(host.family == "SANS");
  CHECK(host.language == "ar");
  CHECK(host.horizontal);
  CHECK_FALSE(host.leftToRight);
  x3d_mesh *mesh = nullptr;
  x3d_mesh_data m = quads(s, &mesh);
  REQUIRE(m.vertex_count == 12); // the shaped quad, then A and B
  CHECK(m.glyph_atlas == 7);
  // Size 2, from the line's start at the right.
  CHECK(m.positions[0] == doctest::Approx(-1.4f));
  CHECK(m.positions[3] == doctest::Approx(-0.2f));
  CHECK(m.positions[7] - m.positions[1] == doctest::Approx(1.4f));
  CHECK(m.texcoords[0] == doctest::Approx(0.25f));
  CHECK(m.texcoords[2] == doctest::Approx(0.5f));
  x3d_mesh_free(mesh);

  // A line that is no length falls back too.
  host.advance = -1;
  Session bad(xml, &options);
  m = quads(bad, &mesh);
  CHECK(m.vertex_count == 16);
  x3d_mesh_free(mesh);
}

TEST_CASE("C feed: the fonts a scene brings along") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <FontLibrary DEF='Own' family='Mine' url='"a.woff2" "https://x.test/a.ttf"'/>
    <FontLibrary DEF='Off' load='false' url='"b.ttf"'/>
    <Group><FontLibrary DEF='Bare'/></Group>
  </Scene></X3D>)");
  const auto text = [](x3d_string t) { return std::string(t.data, t.size); };
  size_t count = 0;
  REQUIRE(x3d_session_font_library_count(s.session, &count) == X3D_OK);
  REQUIRE(count == 2);
  x3d_font_library_data font{};
  REQUIRE(x3d_session_font_library_at(s.session, 0, &font, sizeof font) == X3D_OK);
  CHECK(font.node != nullptr);
  CHECK(text(font.family) == "Mine");
  REQUIRE(font.url_count == 2);
  CHECK(text(font.urls[0]) == "a.woff2");
  CHECK(text(font.urls[1]) == "https://x.test/a.ttf");
  CHECK(font.refresh_generation == 0);
  REQUIRE(x3d_session_font_library_at(s.session, 1, &font, sizeof font) == X3D_OK);
  CHECK(font.family.size == 0);
  CHECK(font.urls == nullptr);
  CHECK(font.url_count == 0);
  CHECK(x3d_session_font_library_at(s.session, 2, &font, sizeof font) == X3D_ERR_NOT_FOUND);
  // A tick ends the list.
  REQUIRE(x3d_session_tick(s.session, 1.0) == X3D_OK);
  CHECK(x3d_session_font_library_at(s.session, 0, &font, sizeof font) == X3D_ERR_NOT_FOUND);
}

TEST_CASE("C feed: glyph and line requests name the file whose fonts they may use") {
  std::map<std::string, uint64_t> asked;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = [](void *, const char *, x3d_resource_kind,
                                x3d_resource_reply *reply) -> x3d_resource_status {
    static const std::string child = R"(<X3D profile='Full' version='4.1'><Scene>
      <FontLibrary family='Inner' url='"b.ttf"'/>
      <Shape><Text string='"I"'><FontStyle family='"Mine"'/></Text></Shape></Scene></X3D>)";
    x3d_resource_reply_data(reply, reinterpret_cast<const uint8_t *>(child.data()), child.size());
    return X3D_RESOURCE_STATUS_READY;
  };
  options.glyph_user = &asked;
  options.glyph_handler = [](void *user, const x3d_glyph_request *request, x3d_glyph_metrics *out) -> x3d_glyph_status {
    (*static_cast<std::map<std::string, uint64_t> *>(user))[std::string("glyph ") +
                                                            static_cast<char>(request->codepoint)] = request->scope;
    out->advance_em = 0.5f;
    return X3D_GLYPH_READY;
  };
  options.text_user = &asked;
  options.text_handler = [](void *user, const x3d_text_request *request, x3d_text_line *) -> uint8_t {
    (*static_cast<std::map<std::string, uint64_t> *>(user))["line " + std::string(request->text.data, request->text.size)] =
        request->scope;
    return 0;
  };
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <FontLibrary family='Mine' url='"a.ttf"'/>
    <Shape><Text string='"P"'><FontStyle family='"Mine"'/></Text></Shape>
    <Inline url='"child.x3d"'/></Scene></X3D>)",
            &options);
  REQUIRE(asked.count("glyph P") == 1);
  REQUIRE(asked.count("glyph I") == 1);
  const uint64_t parent = asked["glyph P"], child = asked["glyph I"];
  CHECK(parent != child);
  CHECK(asked["line P"] == parent);
  CHECK(asked["line I"] == child);

  size_t count = 0;
  REQUIRE(x3d_session_font_library_count(s.session, &count) == X3D_OK);
  REQUIRE(count == 2);
  std::map<std::string, std::set<uint64_t>> scopes;
  for (size_t i = 0; i < count; ++i) {
    x3d_font_library_data font{};
    REQUIRE(x3d_session_font_library_at(s.session, i, &font, sizeof font) == X3D_OK);
    scopes[std::string(font.family.data, font.family.size)] = {font.scopes, font.scopes + font.scope_count};
  }
  // The scene's own font is for its own Text; the Inline's is for both.
  CHECK(scopes["Mine"] == std::set<uint64_t>{parent});
  CHECK(scopes["Inner"] == std::set<uint64_t>{parent, child});
}

TEST_CASE("C feed: glyph metrics that are not finite or have the wrong sign draw nothing") {
  float x3d_glyph_metrics::*const members[] = {
      &x3d_glyph_metrics::advance_em, &x3d_glyph_metrics::bearing_x, &x3d_glyph_metrics::size_x,
      &x3d_glyph_metrics::size_y,     &x3d_glyph_metrics::top,       &x3d_glyph_metrics::ascent,
      &x3d_glyph_metrics::descent,    &x3d_glyph_metrics::u0,        &x3d_glyph_metrics::v0,
      &x3d_glyph_metrics::u1,         &x3d_glyph_metrics::v1};
  struct Answer {
    float x3d_glyph_metrics::*member;
    float value;
  };
  const auto items = [](Answer answer) {
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.glyph_user = &answer;
    options.glyph_handler = [](void *user, const x3d_glyph_request *, x3d_glyph_metrics *m) -> x3d_glyph_status {
      const auto &a = *static_cast<const Answer *>(user);
      m->advance_em = 0.5f;
      if (a.member) m->*a.member = a.value;
      return X3D_GLYPH_READY;
    };
    const Session s("<X3D profile='Full' version='4.0'><Scene><Shape><Text string='\"A\"'/></Shape></Scene></X3D>",
                    &options);
    return s.items.size();
  };
  CHECK(items({nullptr, 0}) == 1);
  for (const auto member : members) CHECK(items({member, NAN}) == 0);
  CHECK(items({&x3d_glyph_metrics::size_x, -1}) == 0);
  CHECK(items({&x3d_glyph_metrics::size_y, -1}) == 0);
  CHECK(items({&x3d_glyph_metrics::ascent, -1}) == 0);
  CHECK(items({&x3d_glyph_metrics::descent, 1}) == 0);
}

TEST_SUITE_END();
