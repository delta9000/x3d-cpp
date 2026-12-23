#include "c_api_feed_test_detail.hpp"

#include <cmath>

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
