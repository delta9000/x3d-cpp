#include "c_api_feed_test_detail.hpp"

#include <algorithm>
#include <array>
#include <cmath>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_geometry");

TEST_CASE("C feed: live particles and their mesh") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <ParticleSystem geometryType='QUAD' maxParticles='4' particleLifetime='10'
                    lifetimeVariation='0' particleSize='0.5 0.25' colorKey='0 10'>
      <PointEmitter containerField='emitter' speed='1' direction='0 1 0' mass='1'/>
      <Color containerField='color' color='1 0 0  0 0 1'/>
    </ParticleSystem>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_KIND_PARTICLES);
  REQUIRE(id != Session::kNone);
  for (int i = 1; i <= 30; ++i) REQUIRE(x3d_session_tick(s.session, i * 0.1) == X3D_OK);

  x3d_particles *particles = nullptr;
  REQUIRE(x3d_session_item_particles(s.session, id, &particles) == X3D_OK);
  x3d_particle_data p{};
  REQUIRE(x3d_particles_view(particles, &p, sizeof p) == X3D_OK);
  CHECK(p.type == X3D_PARTICLE_QUAD);
  REQUIRE(p.count > 0);
  CHECK(p.count <= 4);
  REQUIRE(p.positions != nullptr);
  REQUIRE(p.velocities != nullptr);
  CHECK(p.sizes[0] == doctest::Approx(0.5));
  CHECK(p.sizes[1] == doctest::Approx(0.25));
  CHECK(p.ages[0] > 0);
  CHECK(p.lifetimes[0] == doctest::Approx(10));
  CHECK(p.colors != nullptr);
  CHECK(p.texcoords == nullptr);
  const size_t count = p.count;
  x3d_particles_free(particles);

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_particle_mesh(s.session, id, nullptr, nullptr, &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m, sizeof m) == X3D_OK);
  CHECK(m.topology == X3D_TOPOLOGY_TRIANGLES);
  CHECK(m.vertex_count == count * 6);
  x3d_mesh_free(mesh);

  // Not a particle item.
  Session plain("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>");
  CHECK(x3d_session_item_particles(plain.session, plain.items[0], &particles) ==
        X3D_ERR_ARGUMENT);
  CHECK(plain.info(plain.items[0]).kind == X3D_ITEM_KIND_MESH);
}

TEST_CASE("C feed: Gaussian splat attributes") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <GaussianSplats positions='1 2 0  0 0 0' orientations='0 0 0 1  0 0 0 1'
                    scales='1 2 3  1 1 1' opacities='0.5 1'
                    sphericalHarmonicsDegree0Coef0='0.25 0.5 0.75  1 1 1'/>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_KIND_SPLATS);
  REQUIRE(id != Session::kNone);
  x3d_splats *splats = nullptr;
  REQUIRE(x3d_session_item_splats(s.session, id, &splats) == X3D_OK);
  x3d_splat_data d{};
  REQUIRE(x3d_splats_view(splats, &d, sizeof d) == X3D_OK);
  REQUIRE(d.count == 2);
  CHECK(d.sh_degree == 0);
  CHECK(d.opacities[0] == doctest::Approx(0.5));
  CHECK(d.scales[2] == doctest::Approx(3));
  CHECK(d.rotations[3] == doctest::Approx(1));
  CHECK(d.sh[1] == doctest::Approx(0.5));
  CHECK(d.linear_color == 0);
  CHECK(d.positions[1] == 2);
  x3d_splats_free(splats);

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m, sizeof m) == X3D_OK);
  CHECK(m.vertex_count == 2); // the centres
  x3d_mesh_free(mesh);
}

TEST_CASE("C feed: a splat level of detail merges placements within a budget") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <GaussianSplats DEF='S' positions='-1 0 -10  1 0 -10' orientations='0 0 0 1  0 0 0 1'
                    scales='1 1 1  1 1 1' opacities='0.25 0.75'
                    sphericalHarmonicsDegree0Coef0='1 0 0  0 1 0'/>
    <Transform translation='0 0 -50'><GaussianSplats USE='S'/></Transform>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  x3d_splats *splats[2] = {}, *cut[2] = {};
  float worlds[32];
  for (int i = 0; i < 2; ++i) {
    REQUIRE(x3d_session_item_splats(s.session, s.items[i], &splats[i]) == X3D_OK);
    REQUIRE(x3d_session_item_transform(s.session, s.items[i], worlds + 16 * i) == X3D_OK);
  }
  x3d_splat_lod lod{};
  lod.struct_size = sizeof lod;
  lod.budget = 3;
  lod.pixels = 1;
  lod.width = lod.height = 128;
  for (int k : {0, 5, 10, 15}) lod.view[k] = 1;
  lod.projection[0] = lod.projection[5] = 1;
  lod.projection[11] = -1;
  lod.projection[14] = 0.1f;
  const auto counts = [&] {
    std::array<size_t, 2> n{};
    for (int i = 0; i < 2; ++i) {
      x3d_splat_data d{};
      REQUIRE(x3d_splats_view(cut[i], &d, sizeof d) == X3D_OK);
      n[i] = d.count;
      if (d.count == 1) { // the parent of both splats
        CHECK(d.positions[0] == 0.5f);
        CHECK(d.sh[1] == 0.75f);
        CHECK(d.opacities[0] == 0.8f);
      }
      x3d_splats_free(cut[i]);
    }
    return n;
  };
  // The nearer placement is the larger one, so it takes the last of the budget.
  REQUIRE(x3d_splats_cut(splats, worlds, 2, &lod, cut) == X3D_OK);
  CHECK(counts() == std::array<size_t, 2>{2, 1});
  lod.budget = 1;
  REQUIRE(x3d_splats_cut(splats, worlds, 2, &lod, cut) == X3D_OK);
  CHECK(counts() == std::array<size_t, 2>{1, 0});
  lod.budget = 100;
  lod.pixels = 10;
  REQUIRE(x3d_splats_cut(splats, worlds, 2, &lod, cut) == X3D_OK);
  CHECK(counts() == std::array<size_t, 2>{2, 1});

  CHECK(x3d_splats_cut(nullptr, nullptr, 0, &lod, nullptr) == X3D_OK);
  CHECK(x3d_splats_cut(splats, worlds, 2, nullptr, cut) == X3D_ERR_ARGUMENT);
  for (double pixels : {0.0, -1.0, HUGE_VAL}) {
    lod.pixels = pixels;
    cut[0] = splats[0];
    CHECK(x3d_splats_cut(splats, worlds, 2, &lod, cut) == X3D_ERR_ARGUMENT);
    CHECK(cut[0] == nullptr);
  }
  lod.pixels = 1;
  x3d_splats *missing[2] = {splats[0], nullptr};
  CHECK(x3d_splats_cut(missing, worlds, 2, &lod, cut) == X3D_ERR_ARGUMENT);

  // The hierarchy, for a host that takes the cut itself.
  x3d_splats *parents = nullptr;
  REQUIRE(x3d_splats_parents(splats[0], &parents) == X3D_OK);
  x3d_splat_data d{};
  REQUIRE(x3d_splats_view(splats[0], &d, sizeof d) == X3D_OK);
  CHECK((!d.extents && !d.reaches && !d.leaves));
  REQUIRE(x3d_splats_view(parents, &d, sizeof d) == X3D_OK);
  REQUIRE(d.count == 2);
  CHECK(d.positions[3] == 0.5f);
  CHECK(d.sh[3 + 1] == 0.75f);
  CHECK(d.opacities[1] == 0.8f);
  const float extent = d.extents[1];
  CHECK(extent == doctest::Approx(std::sqrt((1.75 + 1 + 1) / 3)));
  CHECK(d.reaches[1] >= 1.5f + 3); // the farther splat and its three deviations
  CHECK((d.leaves[0] == 0 && d.leaves[1] == 1));
  x3d_splats *none = parents;
  CHECK(x3d_splats_parents(parents, &none) == X3D_ERR_ARGUMENT);
  CHECK(none == nullptr);
  CHECK(x3d_splats_cut(&parents, nullptr, 1, &lod, &none) == X3D_ERR_ARGUMENT);
  x3d_splats_free(parents);
  float rows[24];
  REQUIRE(x3d_splats_lod_rows(&lod, worlds, rows) == X3D_OK);
  CHECK(extent / (rows[2] * -10 + rows[3]) == doctest::Approx(128 * std::sqrt(1.25) / 10));
  CHECK(x3d_splats_lod_rows(nullptr, worlds, rows) == X3D_ERR_ARGUMENT);
  CHECK(x3d_splats_lod_rows(&lod, worlds, nullptr) == X3D_ERR_ARGUMENT);

  // Handles outlive the session, and each frees on its own.
  x3d_session_destroy(s.session);
  s.session = nullptr;
  x3d_splats_free(splats[0]);
  REQUIRE(x3d_splats_cut(splats + 1, nullptr, 1, &lod, cut) == X3D_OK);
  x3d_splats_free(cut[0]);
  x3d_splats_free(splats[1]);
}

TEST_CASE("C feed: collision proxies are opt-in") {
  const char *xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <RigidBodyCollection>
      <RigidBody containerField='bodies'>
        <CollidableShape containerField='geometry'><Shape containerField='shape'><Box/></Shape>
        </CollidableShape>
      </RigidBody>
    </RigidBodyCollection>
    <Shape><Sphere/></Shape>
  </Scene></X3D>)";
  Session plain(xml);
  REQUIRE(plain.items.size() == 1);
  CHECK(plain.info(plain.items[0]).role == X3D_ITEM_ROLE_VISUAL);

  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.emit_collision_proxies = 1;
  Session proxies(xml, &options);
  REQUIRE(proxies.items.size() == 2);
  int proxyCount = 0;
  for (uint32_t id : proxies.items)
    if (proxies.info(id).role == X3D_ITEM_ROLE_COLLISION_PROXY) ++proxyCount;
  CHECK(proxyCount == 1);

  // A caller built before emit_collision_proxies existed passes a shorter struct.
  x3d_session_options older{};
  older.struct_size = static_cast<uint32_t>(offsetof(x3d_session_options, emit_collision_proxies));
  older.emit_collision_proxies = 1; // past struct_size: ignored
  Session before(xml, &older);
  CHECK(before.items.size() == 1);
}

TEST_CASE("C feed: bboxDisplay includes hidden boxes in the selected layer") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <LayerSet order='2'>
      <Layer><Shape bboxDisplay='true'><Box/></Shape></Layer>
      <Layer>
        <Transform DEF='Bounded' visible='false' bboxDisplay='true'
                   translation='5 0 0' rotation='0 0 1 1.57079632679'>
          <Shape><Box size='2 4 6'/></Shape>
        </Transform>
        <Group visible='false' bboxDisplay='true' bboxSize='8 10 12' bboxCenter='1 2 3'/>
      </Layer>
    </LayerSet>
    <Shape bboxDisplay='true'><Box/></Shape>
  </Scene></X3D>)");
  CHECK(s.items.empty());
  const x3d_node *bounded = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "Bounded", &bounded) == X3D_OK);
  size_t boxes = 0;
  REQUIRE(x3d_session_bbox_display_count(s.session, &boxes) == X3D_OK);
  REQUIRE(boxes == 2);

  x3d_bbox_display_data box{};
  REQUIRE(x3d_session_bbox_display_at(s.session, 0, &box, sizeof box) == X3D_OK);
  CHECK(box.node == bounded);
  CHECK(box.layer == 2);
  CHECK(box.authored == 0);
  CHECK(box.world[1] == doctest::Approx(1));
  CHECK(box.world[12] == doctest::Approx(5));
  CHECK(box.size[0] == doctest::Approx(2));
  CHECK(box.size[1] == doctest::Approx(4));

  REQUIRE(x3d_session_bbox_display_at(s.session, 1, &box, sizeof box) == X3D_OK);
  CHECK(box.layer == 2);
  CHECK(box.authored == 1);
  CHECK(box.center[1] == doctest::Approx(2));
  CHECK(box.size[2] == doctest::Approx(12));
}

TEST_CASE("C feed: bboxDisplay boxes and radio PDU visuals") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Transform DEF='T' translation='5 0 0' bboxDisplay='true'>
      <Shape><Box size='2 4 6'/></Shape>
      <ReceiverPdu DEF='R' whichGeometry='0' bboxSize='1 1 1'/>
      <SignalPdu whichGeometry='-1'/>
    </Transform>
    <Group><Shape><Sphere/></Shape></Group>
  </Scene></X3D>)");
  const x3d_node *t = nullptr, *r = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "T", &t) == X3D_OK);
  REQUIRE(x3d_session_find_def(s.session, "R", &r) == X3D_OK);

  size_t boxes = 0;
  REQUIRE(x3d_session_bbox_display_count(s.session, &boxes) == X3D_OK);
  REQUIRE(boxes == 1);
  x3d_bbox_display_data box{};
  REQUIRE(x3d_session_bbox_display_at(s.session, 0, &box, sizeof box) == X3D_OK);
  CHECK(box.node == t);
  CHECK(box.world[12] == doctest::Approx(5));
  CHECK(box.size[2] == doctest::Approx(6));
  CHECK(box.authored == 0);
  CHECK(box.target == 0);
  CHECK(x3d_session_bbox_display_at(s.session, 1, &box, sizeof box) == X3D_ERR_NOT_FOUND);

  size_t pdus = 0;
  REQUIRE(x3d_session_pdu_visual_count(s.session, &pdus) == X3D_OK);
  REQUIRE(pdus == 1); // whichGeometry -1 is not listed
  x3d_pdu_visual_data pdu{};
  REQUIRE(x3d_session_pdu_visual_at(s.session, 0, &pdu, sizeof pdu) == X3D_OK);
  CHECK(pdu.node == r);
  CHECK(pdu.which_geometry == 0);
  CHECK(pdu.world[12] == doctest::Approx(5));
  CHECK(pdu.bbox_size[0] == doctest::Approx(1));
}

TEST_CASE("C feed: a delta cut short by the walk budget says so") {
  // 10^7 distinct paths to an empty Group (each USE sits in its own wrapper, so
  // no two siblings repeat): the walk stops at its visit budget.
  std::string xml = "<X3D version='4.0'><Scene><Shape><Box/></Shape><Group DEF='G0'/>";
  for (int k = 1; k <= 7; ++k) {
    xml += "<Group DEF='G" + std::to_string(k) + "'>";
    for (int j = 0; j < 10; ++j) xml += "<Group><Group USE='G" + std::to_string(k - 1) + "'/></Group>";
    xml += "</Group>";
  }
  xml += "</Scene></X3D>";
  const std::string small = "<X3D version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  for (const std::string *scene : {static_cast<const std::string *>(&xml), &small}) {
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(scene->data(), scene->size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK); // a partial view is still X3D_OK
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
    CHECK(changes.truncated == (scene == &xml ? 1 : 0));
    x3d_delta_free(delta);
    x3d_session_destroy(session);
  }
}

TEST_CASE("C feed: vertex attributes and FogCoordinate depths on the mesh") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/></Appearance>
      <TriangleSet>
        <Coordinate point='0 0 0 1 0 0 0 1 0'/>
        <FloatVertexAttribute name='aWeight' numComponents='2' value='1 2 3 4 5 6'/>
        <Matrix3VertexAttribute name='aFrame'
          value='1 0 0 0 1 0 0 0 1  2 0 0 0 2 0 0 0 2  3 0 0 0 3 0 0 0 3'/>
        <FogCoordinate depth='0 0.5 1'/>
      </TriangleSet></Shape>
    <Shape><Appearance><Material/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  int attributed = 0;
  for (uint32_t id : s.items) {
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    x3d_mesh_data md{};
    REQUIRE(x3d_mesh_view(mesh, &md, sizeof md) == X3D_OK);
    x3d_vertex_attribute_data a{};
    if (md.vertex_attribute_count == 0) {
      CHECK(md.fog_depths == nullptr);
      CHECK(x3d_mesh_vertex_attribute_at(mesh, 0, &a, sizeof a) == X3D_ERR_NOT_FOUND);
      x3d_mesh_free(mesh);
      continue;
    }
    ++attributed;
    REQUIRE(md.vertex_count == 3);
    REQUIRE(md.vertex_attribute_count == 2);
    REQUIRE(x3d_mesh_vertex_attribute_at(mesh, 0, &a, sizeof a) == X3D_OK);
    CHECK(std::string(a.name) == "aWeight");
    REQUIRE(a.components == 2);
    CHECK(std::vector<float>(a.values, a.values + 6) == std::vector<float>{1, 2, 3, 4, 5, 6});
    REQUIRE(x3d_mesh_vertex_attribute_at(mesh, 1, &a, sizeof a) == X3D_OK);
    CHECK(std::string(a.name) == "aFrame");
    REQUIRE(a.components == 9);
    CHECK(a.values[9] == 2.0f);
    CHECK(a.values[26] == 3.0f);
    REQUIRE(md.fog_depths != nullptr);
    CHECK(md.fog_depths[0] == 0.0f);
    CHECK(md.fog_depths[1] == doctest::Approx(0.5));
    CHECK(md.fog_depths[2] == 1.0f);
    x3d_mesh_free(mesh);
  }
  CHECK(attributed == 1);
}

TEST_CASE("C feed: every particle geometry type and its mesh") {
  const struct { const char *name; x3d_particle_type type; x3d_topology topology; size_t corners; } cases[] = {
      {"LINE", X3D_PARTICLE_LINE, X3D_TOPOLOGY_LINES, 2},        {"POINT", X3D_PARTICLE_POINT, X3D_TOPOLOGY_POINTS, 1},
      {"QUAD", X3D_PARTICLE_QUAD, X3D_TOPOLOGY_TRIANGLES, 6},    {"SPRITE", X3D_PARTICLE_SPRITE, X3D_TOPOLOGY_TRIANGLES, 6},
      {"TRIANGLE", X3D_PARTICLE_TRIANGLE, X3D_TOPOLOGY_TRIANGLES, 6}, {"GEOMETRY", X3D_PARTICLE_GEOMETRY, X3D_TOPOLOGY_TRIANGLES, 36}};
  for (const auto &c : cases) {
    CAPTURE(c.name);
    Session s(std::string("<X3D profile='Full' version='4.0'><Scene><ParticleSystem maxParticles='4' "
                          "particleLifetime='10' lifetimeVariation='0' particleSize='2 1' geometryType='") +
              c.name + "'><PointEmitter containerField='emitter' speed='1' direction='0 1 0' mass='1'/>"
                       "<Box containerField='geometry'/></ParticleSystem></Scene></X3D>");
    const uint32_t id = s.first(X3D_ITEM_KIND_PARTICLES);
    REQUIRE(id != Session::kNone);
    for (int i = 1; i <= 30; ++i) REQUIRE(x3d_session_tick(s.session, i * 0.1) == X3D_OK);
    x3d_particles *particles = nullptr;
    REQUIRE(x3d_session_item_particles(s.session, id, &particles) == X3D_OK);
    x3d_particle_data p{};
    REQUIRE(x3d_particles_view(particles, &p, sizeof p) == X3D_OK);
    CHECK(p.type == c.type);
    CHECK(p.colors == nullptr);
    const size_t count = p.count;
    x3d_particles_free(particles);
    REQUIRE(count > 0);

    // World axes of a camera that looks down +X: right is -Z, up is +Y.
    const float right[] = {0, 0, -1}, up[] = {0, 1, 0};
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_particle_mesh(s.session, id, right, up, &mesh) == X3D_OK);
    x3d_mesh_data m{};
    REQUIRE(x3d_mesh_view(mesh, &m, sizeof m) == X3D_OK);
    CHECK(m.topology == c.topology);
    CHECK((m.index_count ? m.index_count : m.vertex_count) == count * c.corners);
    if (c.type == X3D_PARTICLE_SPRITE) {
      float width = 0, depth = 0;
      for (size_t v = 0; v < 6; ++v) {
        width = std::max(width, std::fabs(m.positions[3 * v] - m.positions[0]));
        depth = std::max(depth, std::fabs(m.positions[3 * v + 2] - m.positions[2]));
      }
      CHECK(width == doctest::Approx(0));
      CHECK(depth == doctest::Approx(2)); // particleSize.x along the camera's right
    }
    x3d_mesh_free(mesh);
  }
  Session plain("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>");
  x3d_mesh *mesh = nullptr;
  CHECK(x3d_session_item_particle_mesh(plain.session, plain.items[0], nullptr, nullptr, &mesh) == X3D_ERR_ARGUMENT);
}

TEST_SUITE_END();
