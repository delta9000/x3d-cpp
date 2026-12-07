// The C render feed beyond meshes: placement state, layers, LocalFog,
// projectors, EnvironmentLights, RenderedTextures, particles, volumes,
// splats and collision proxies.
#include "doctest/doctest.h"
#include "x3d/x3d_c.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace {

struct Session {
  x3d_session *session = nullptr;
  std::vector<uint32_t> items;

  explicit Session(const std::string &xml, const x3d_session_options *options = nullptr) {
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_doc_load_memory(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, &doc) ==
            X3D_OK);
    REQUIRE(x3d_session_create_with_options(&doc, options, &session) == X3D_OK);
    REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
    snapshot();
  }
  ~Session() { x3d_session_destroy(session); }

  void snapshot() {
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
    x3d_render_changes changes{};
    REQUIRE(x3d_delta_view(delta, &changes) == X3D_OK);
    items.assign(changes.added.data, changes.added.data + changes.added.count);
    x3d_delta_free(delta);
  }

  x3d_item_info info(uint32_t id) const {
    x3d_item_info out{};
    REQUIRE(x3d_session_item_info(session, id, &out) == X3D_OK);
    return out;
  }

  static constexpr uint32_t kNone = UINT32_MAX;
  // The first item of `kind`, or kNone.
  uint32_t first(x3d_item_kind kind) const {
    for (uint32_t id : items)
      if (info(id).kind == kind) return id;
    return kNone;
  }
};

} // namespace

TEST_CASE("C feed: layers, viewports, LocalFog, clip planes and castShadow") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <LayerSet order='0 1 2' activeLayer='2'>
      <Layer>
        <Group>
          <LocalFog color='1 0 0' visibilityRange='5' fogType='EXPONENTIAL'/>
          <ClipPlane plane='0 1 0 -0.5'/>
          <Shape castShadow='false'><Box/></Shape>
        </Group>
      </Layer>
      <Layer pickable='false'>
        <Viewport containerField='viewport' clipBoundary='0.5 1 0 1'/>
        <Background skyColor='0 0 1'/>
        <NavigationInfo headlight='false'/>
        <Viewpoint position='0 0 20'/>
        <Shape><Sphere/></Shape>
      </Layer>
    </LayerSet>
    <Shape><Cone/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 3);
  std::map<int, x3d_item_info> byLayer;
  for (uint32_t id : s.items) byLayer[s.info(id).layer] = s.info(id);
  REQUIRE(byLayer.size() == 3);

  const auto &fogged = byLayer[1];
  CHECK(fogged.kind == X3D_ITEM_MESH);
  CHECK(fogged.role == X3D_ITEM_VISUAL);
  CHECK(fogged.cast_shadow == 0);
  CHECK(fogged.local_fog == 0);
  REQUIRE(fogged.clip_plane_count == 1);
  CHECK(fogged.clip_planes[1] == doctest::Approx(1));
  CHECK(fogged.clip_planes[3] == doctest::Approx(-0.5));
  CHECK(byLayer[0].local_fog == -1);
  CHECK(byLayer[0].clip_plane_count == 0);
  CHECK(byLayer[0].cast_shadow == 1);
  CHECK(byLayer[2].viewport[0] == doctest::Approx(0.5));
  CHECK(byLayer[2].viewport[1] == doctest::Approx(1));

  size_t fogs = 0;
  REQUIRE(x3d_session_local_fog_count(s.session, &fogs) == X3D_OK);
  REQUIRE(fogs == 1);
  x3d_local_fog_data fog{};
  REQUIRE(x3d_session_local_fog(s.session, 0, &fog) == X3D_OK);
  CHECK(fog.color[0] == 1);
  CHECK(fog.fog_type == X3D_FOG_EXPONENTIAL);
  CHECK(fog.visibility_range == doctest::Approx(5));
  CHECK(x3d_session_local_fog(s.session, 1, &fog) == X3D_ERR_NOT_FOUND);

  size_t layers = 0;
  REQUIRE(x3d_session_layer_count(s.session, &layers) == X3D_OK);
  REQUIRE(layers == 3);
  x3d_layer_data top{};
  REQUIRE(x3d_session_layer(s.session, 2, &top) == X3D_OK);
  CHECK(top.ordinal == 2);
  CHECK(top.active == 1);
  CHECK(top.pickable == 0);
  CHECK(top.headlight == 0);
  CHECK(top.viewport[0] == doctest::Approx(0.5));
  CHECK(top.camera.view[14] == doctest::Approx(-20));
  x3d_layer_data base{};
  REQUIRE(x3d_session_layer(s.session, 0, &base) == X3D_OK);
  CHECK(base.ordinal == 0);
  CHECK(base.active == 0);
  CHECK(base.headlight == 1);
  CHECK(x3d_session_layer(s.session, 3, &base) == X3D_ERR_NOT_FOUND);

  x3d_environment *env = nullptr;
  REQUIRE(x3d_session_layer_environment(s.session, 2, &env) == X3D_OK);
  x3d_environment_data envData{};
  REQUIRE(x3d_environment_view(env, &envData) == X3D_OK);
  CHECK(envData.has_background == 1);
  REQUIRE(envData.sky_color_count == 1);
  CHECK(envData.sky_color[2] == 1);
  CHECK(envData.headlight == 0);
  x3d_environment_free(env);
  REQUIRE(x3d_session_layer_environment(s.session, 1, &env) == X3D_OK);
  REQUIRE(x3d_environment_view(env, &envData) == X3D_OK);
  CHECK(envData.has_background == 0);
  x3d_environment_free(env);
}

TEST_CASE("C feed: scoped texture projectors and EnvironmentLights") {
  std::string coefficients;
  for (int i = 0; i < 27; ++i) coefficients += std::to_string(i) + " ";
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Group>
      <TextureProjector global='false' location='0 0 5' direction='0 0 -1' fieldOfView='0.5'
                        intensity='0.75'>
        <PixelTexture containerField='texture' image='2 1 3 0xFF0000 0x00FF00'/>
      </TextureProjector>
      <Shape><Box/></Shape>
    </Group>
    <Transform translation='10 0 0'><Shape><Sphere/></Shape></Transform>
    <EnvironmentLight intensity='0.5' diffuseCoefficients=')" + coefficients + R"('/>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);

  x3d_projectors *projectors = nullptr;
  REQUIRE(x3d_session_projectors(s.session, &projectors) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_projectors_count(projectors, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_projector_data p{};
  REQUIRE(x3d_projectors_get(projectors, 0, &p) == X3D_OK);
  CHECK(p.type == X3D_PROJECTOR_PERSPECTIVE);
  CHECK(p.intensity == doctest::Approx(0.75));
  CHECK(p.global == 0);
  CHECK(p.location[2] == doctest::Approx(5));
  CHECK(p.direction[2] == doctest::Approx(-1));
  CHECK(p.field_of_view == doctest::Approx(0.5));
  CHECK(p.aspect_ratio == doctest::Approx(2)); // the 2 x 1 image
  CHECK(p.view[14] == doctest::Approx(-5));
  x3d_texture_data texture{};
  REQUIRE(x3d_projectors_texture(projectors, 0, &texture) == X3D_OK);
  CHECK(texture.source == X3D_TEXTURE_PIXELS);
  CHECK(texture.width == 2);
  // Only the Box in the projector's Group is lit.
  int lit = 0;
  for (uint32_t id : s.items) {
    uint32_t index = 99;
    size_t n = 0;
    REQUIRE(x3d_projectors_for_item(projectors, s.session, id, &index, 1, &n) == X3D_OK);
    if (n == 1) {
      CHECK(index == 0);
      ++lit;
    }
  }
  CHECK(lit == 1);
  x3d_projectors_free(projectors);

  x3d_environment_lights *lights = nullptr;
  REQUIRE(x3d_session_environment_lights(s.session, &lights) == X3D_OK);
  REQUIRE(x3d_environment_lights_count(lights, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_environment_light_data e{};
  REQUIRE(x3d_environment_lights_get(lights, 0, &e) == X3D_OK);
  CHECK(e.intensity == doctest::Approx(0.5));
  CHECK(e.global == 1);
  REQUIRE(e.diffuse_coefficients != nullptr);
  CHECK(e.diffuse_coefficients[26] == 26);
  CHECK(e.has_diffuse_texture == 0);
  CHECK(e.has_specular_texture == 0);
  CHECK(e.environment_to_world[0] == doctest::Approx(1));
  CHECK(x3d_environment_lights_texture(lights, 0, 0, &texture) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_environment_lights_texture(lights, 0, 2, &texture) == X3D_ERR_ARGUMENT);
  for (uint32_t id : s.items) {
    size_t n = 0;
    REQUIRE(x3d_environment_lights_for_item(lights, s.session, id, nullptr, 0, &n) == X3D_OK);
    CHECK(n == 1);
  }

  // A list answers only for the session that made it.
  Session other("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>");
  size_t n = 0;
  CHECK(x3d_environment_lights_for_item(lights, other.session, other.items[0], nullptr, 0, &n) ==
        X3D_ERR_ARGUMENT);
  x3d_environment_lights_free(lights);
}

TEST_CASE("C feed: RenderedTexture targets, cameras and environments") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><Material>
      <RenderedTexture DEF='Capture' containerField='emissiveTexture' width='64' height='32'
                       colorDepth='3' url='"capture.png"'>
        <Viewpoint position='0 0 7'/>
        <Background skyColor='0 1 0'/>
        <Shape><Box/></Shape>
      </RenderedTexture>
    </Material></Appearance><Box/></Shape>
  </Scene></X3D>)");
  size_t count = 0;
  REQUIRE(x3d_session_rendered_texture_count(s.session, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_rendered_texture_data t{};
  REQUIRE(x3d_session_rendered_texture(s.session, 0, &t) == X3D_OK);
  CHECK(t.width == 64);
  CHECK(t.height == 32);
  CHECK(t.color_depth == 3);
  CHECK(t.depth_map == 0);
  CHECK(t.render == 1);
  CHECK(t.camera.view[14] == doctest::Approx(-7));
  REQUIRE(t.url_count == 1);
  CHECK(std::string(t.urls[0].data, t.urls[0].size) == "capture.png");
  CHECK(t.target != 0);

  // The texture's scene items name it as their render target, and the
  // sampling material texture names the same target.
  int inScene = 0;
  for (uint32_t id : s.items) {
    uint64_t target = 0;
    REQUIRE(x3d_session_item_render_target(s.session, id, &target) == X3D_OK);
    if (target == t.target) ++inScene;
  }
  CHECK(inScene == 1);

  x3d_environment *env = nullptr;
  REQUIRE(x3d_session_rendered_texture_environment(s.session, 0, &env) == X3D_OK);
  x3d_environment_data data{};
  REQUIRE(x3d_environment_view(env, &data) == X3D_OK);
  CHECK(data.has_background == 1);
  REQUIRE(data.sky_color_count == 1);
  CHECK(data.sky_color[1] == 1);
  x3d_environment_free(env);
  CHECK(x3d_session_rendered_texture(s.session, 1, &t) == X3D_ERR_NOT_FOUND);
}

TEST_CASE("C feed: live particles and their mesh") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <ParticleSystem geometryType='QUAD' maxParticles='4' particleLifetime='10'
                    lifetimeVariation='0' particleSize='0.5 0.25' colorKey='0 10'>
      <PointEmitter containerField='emitter' speed='1' direction='0 1 0' mass='1'/>
      <Color containerField='color' color='1 0 0  0 0 1'/>
    </ParticleSystem>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_PARTICLES);
  REQUIRE(id != Session::kNone);
  for (int i = 1; i <= 30; ++i) REQUIRE(x3d_session_tick(s.session, i * 0.1) == X3D_OK);

  x3d_particles *particles = nullptr;
  REQUIRE(x3d_session_item_particles(s.session, id, &particles) == X3D_OK);
  x3d_particle_data p{};
  REQUIRE(x3d_particles_view(particles, &p) == X3D_OK);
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
  REQUIRE(x3d_mesh_view(mesh, &m) == X3D_OK);
  CHECK(m.topology == X3D_TRIANGLES);
  CHECK(m.vertex_count == count * 6);
  x3d_mesh_free(mesh);

  // Not a particle item.
  Session plain("<X3D><Scene><Shape><Box/></Shape></Scene></X3D>");
  CHECK(x3d_session_item_particles(plain.session, plain.items[0], &particles) ==
        X3D_ERR_ARGUMENT);
  CHECK(plain.info(plain.items[0]).kind == X3D_ITEM_MESH);
}

TEST_CASE("C feed: volume data, nested styles and textures") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <SegmentedVolumeData dimensions='2 3 4' segmentEnabled='true false'>
      <PixelTexture3D containerField='voxels' image='1 2 2 2 0 255 0 255 0 255 0 255'/>
      <ComposedVolumeStyle containerField='renderStyle'>
        <BoundaryEnhancementVolumeStyle containerField='renderStyle' opacityFactor='3'/>
        <EdgeEnhancementVolumeStyle containerField='renderStyle' edgeColor='1 0 0 1'/>
      </ComposedVolumeStyle>
      <ShadedVolumeStyle containerField='renderStyle' lighting='true'>
        <Material diffuseColor='0 1 0'/>
      </ShadedVolumeStyle>
    </SegmentedVolumeData>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_VOLUME);
  REQUIRE(id != Session::kNone);
  x3d_volume *volume = nullptr;
  REQUIRE(x3d_session_item_volume(s.session, id, &volume) == X3D_OK);
  x3d_volume_data v{};
  REQUIRE(x3d_volume_view(volume, &v) == X3D_OK);
  CHECK(v.kind == X3D_VOLUME_SEGMENTED);
  CHECK(v.dimensions[1] == doctest::Approx(3));
  REQUIRE(v.voxels >= 0);
  CHECK(v.segment_identifiers == -1);
  REQUIRE(v.segment_enabled_count == 2);
  CHECK(v.segment_enabled[0] == 1);
  CHECK(v.segment_enabled[1] == 0);
  REQUIRE(v.style_count == 2);
  REQUIRE(v.total_style_count == 4);

  x3d_texture_data voxels{};
  REQUIRE(x3d_volume_texture(volume, static_cast<size_t>(v.voxels), &voxels) == X3D_OK);
  CHECK(voxels.source == X3D_TEXTURE_3D);
  CHECK(voxels.depth == 2);

  x3d_volume_style_data composed{}, shaded{}, child{};
  REQUIRE(x3d_volume_style(volume, 0, &composed) == X3D_OK);
  CHECK(composed.kind == X3D_VOLUME_STYLE_COMPOSED);
  REQUIRE(composed.child_count == 2);
  REQUIRE(x3d_volume_style(volume, composed.first_child, &child) == X3D_OK);
  CHECK(child.kind == X3D_VOLUME_STYLE_BOUNDARY_ENHANCEMENT);
  CHECK(child.opacity_factor == doctest::Approx(3));
  REQUIRE(x3d_volume_style(volume, composed.first_child + 1, &child) == X3D_OK);
  CHECK(child.kind == X3D_VOLUME_STYLE_EDGE_ENHANCEMENT);
  CHECK(child.edge_color[0] == 1);
  REQUIRE(x3d_volume_style(volume, 1, &shaded) == X3D_OK);
  CHECK(shaded.kind == X3D_VOLUME_STYLE_SHADED);
  CHECK(shaded.lighting == 1);
  CHECK(shaded.has_material == 1);
  CHECK(shaded.diffuse[1] == 1);
  CHECK(shaded.child_count == 0);
  CHECK(x3d_volume_style(volume, 4, &child) == X3D_ERR_NOT_FOUND);
  x3d_volume_free(volume);
}

TEST_CASE("C feed: Gaussian splat attributes") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <GaussianSplats positions='1 2 0  0 0 0' orientations='0 0 0 1  0 0 0 1'
                    scales='1 2 3  1 1 1' opacities='0.5 1'
                    sphericalHarmonicsDegree0Coef0='0.25 0.5 0.75  1 1 1'/>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_SPLATS);
  REQUIRE(id != Session::kNone);
  x3d_splats *splats = nullptr;
  REQUIRE(x3d_session_item_splats(s.session, id, &splats) == X3D_OK);
  x3d_splat_data d{};
  REQUIRE(x3d_splats_view(splats, &d) == X3D_OK);
  REQUIRE(d.count == 2);
  CHECK(d.sh_degree == 0);
  CHECK(d.opacities[0] == doctest::Approx(0.5));
  CHECK(d.scales[2] == doctest::Approx(3));
  CHECK(d.rotations[3] == doctest::Approx(1));
  CHECK(d.sh[1] == doctest::Approx(0.5));
  CHECK(d.linear_color == 0);
  x3d_splats_free(splats);

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
  x3d_mesh_data m{};
  REQUIRE(x3d_mesh_view(mesh, &m) == X3D_OK);
  CHECK(m.vertex_count == 2); // the centres
  x3d_mesh_free(mesh);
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
  CHECK(plain.info(plain.items[0]).role == X3D_ITEM_VISUAL);

  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.emit_collision_proxies = 1;
  Session proxies(xml, &options);
  REQUIRE(proxies.items.size() == 2);
  int proxyCount = 0;
  for (uint32_t id : proxies.items)
    if (proxies.info(id).role == X3D_ITEM_COLLISION_PROXY) ++proxyCount;
  CHECK(proxyCount == 1);

  // A caller built before emit_collision_proxies existed passes a shorter struct.
  x3d_session_options older{};
  older.struct_size = static_cast<uint32_t>(offsetof(x3d_session_options, emit_collision_proxies));
  older.emit_collision_proxies = 1; // past struct_size: ignored
  Session legacy(xml, &older);
  CHECK(legacy.items.size() == 1);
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
  REQUIRE(x3d_session_bbox_display(s.session, 0, &box) == X3D_OK);
  CHECK(box.node == t);
  CHECK(box.world[12] == doctest::Approx(5));
  CHECK(box.size[2] == doctest::Approx(6));
  CHECK(box.authored == 0);
  CHECK(box.target == 0);
  CHECK(x3d_session_bbox_display(s.session, 1, &box) == X3D_ERR_NOT_FOUND);

  size_t pdus = 0;
  REQUIRE(x3d_session_pdu_visual_count(s.session, &pdus) == X3D_OK);
  REQUIRE(pdus == 1); // whichGeometry -1 is not listed
  x3d_pdu_visual_data pdu{};
  REQUIRE(x3d_session_pdu_visual(s.session, 0, &pdu) == X3D_OK);
  CHECK(pdu.node == r);
  CHECK(pdu.which_geometry == 0);
  CHECK(pdu.world[12] == doctest::Approx(5));
  CHECK(pdu.bbox_size[0] == doctest::Approx(1));
}

TEST_CASE("C feed: texture sampling, generated coordinates and 3D texture transforms") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <Material/>
      <PixelTexture image='1 1 3 0xFFFFFF'>
        <TextureProperties containerField='textureProperties' boundaryModeS='MIRRORED_REPEAT'
                           boundaryModeT='CLAMP_TO_BOUNDARY' borderColor='1 0 0 1'
                           magnificationFilter='NEAREST_PIXEL'
                           minificationFilter='AVG_PIXEL_AVG_MIPMAP' generateMipMaps='true'
                           anisotropicDegree='4' borderWidth='1' texturePriority='0.5'
                           textureCompression='NICEST'/>
      </PixelTexture>
      <TextureTransform scale='2 2'/>
    </Appearance>
    <IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <TextureCoordinateGenerator containerField='texCoord' mode='COORD_EYE'/>
    </IndexedFaceSet></Shape>
    <Transform translation='3 0 0'><Shape><Appearance>
      <PixelTexture3D image='1 1 1 1 255'/>
      <TextureTransform3D translation='0.5 0 0'/>
    </Appearance><Box/></Shape></Transform>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  int checked = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material, 0, &t) == X3D_OK);
    if (t.source == X3D_TEXTURE_PIXELS) {
      CHECK(t.boundary_mode[0] == X3D_BOUNDARY_MIRRORED_REPEAT);
      CHECK(t.boundary_mode[1] == X3D_BOUNDARY_CLAMP_TO_BOUNDARY);
      CHECK(t.border_color[0] == 1);
      CHECK(t.mag_filter == X3D_MAG_NEAREST_PIXEL);
      CHECK(t.min_filter == X3D_MIN_AVG_PIXEL_AVG_MIPMAP);
      CHECK(t.generate_mipmaps == 1);
      CHECK(t.anisotropic_degree == doctest::Approx(4));
      CHECK(t.border_width == 1);
      CHECK(t.texture_priority == doctest::Approx(0.5));
      CHECK(t.texture_compression == X3D_TEXTURE_COMPRESSION_NICEST);
      CHECK(t.has_tex_coord_gen == 1);
      CHECK(t.tex_coord_gen_mode == X3D_TEXGEN_COORD_EYE);
      CHECK(t.generated_transform[0] == doctest::Approx(2));
      CHECK(t.texture3d_matrix[3] == 0);
      ++checked;
    } else if (t.source == X3D_TEXTURE_3D) {
      CHECK(t.has_tex_coord_gen == 0);
      // PixelTexture3D repeatS/T/R default FALSE (§33.4.3).
      CHECK(t.boundary_mode[0] == X3D_BOUNDARY_CLAMP_TO_EDGE);
      CHECK(t.mag_filter == X3D_MAG_DEFAULT);
      CHECK(t.repeat_r == 0);
      CHECK(t.texture3d_matrix[3] == doctest::Approx(0.5)); // row 0, column 3
      CHECK(t.texture3d_matrix[15] == 1);
      ++checked;
    }
    x3d_material_free(material);
  }
  CHECK(checked == 2);
}

TEST_CASE("C feed: generated cube maps, cube texture transforms and 3D coordinates") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform translation='2 0 0'><Shape><Appearance>
      <GeneratedCubeMapTexture DEF='G' size='16' update='ALWAYS'/>
      <TextureTransform3D rotation='0 1 0 1.5707963'/>
    </Appearance><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <TextureCoordinate3D point='0 1 0  0 1 0  0 1 0'/>
    </IndexedFaceSet></Shape></Transform>
    <Transform translation='-2 0 0'><Shape><Appearance>
      <GeneratedCubeMapTexture USE='G'/>
    </Appearance><Box/></Shape></Transform>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  x3d_generated_cube_maps *maps = nullptr;
  REQUIRE(x3d_session_generated_cube_maps(s.session, &maps) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_generated_cube_maps_count(maps, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_generated_cube_map_data cube{};
  REQUIRE(x3d_generated_cube_maps_get(maps, 0, &cube) == X3D_OK);
  CHECK(cube.size == 16);
  CHECK(cube.render == 1);
  CHECK(std::string(cube.update) == "ALWAYS");
  CHECK(cube.user_count == 2);
  uint32_t users[2] = {};
  size_t userCount = 0;
  REQUIRE(x3d_generated_cube_maps_users(maps, 0, users, 2, &userCount) == X3D_OK);
  REQUIRE(userCount == 2);
  CHECK(users[0] < users[1]);
  // Drawn from the first user's local origin.
  float world[16] = {};
  REQUIRE(x3d_session_item_transform(s.session, users[0], world) == X3D_OK);
  CHECK(cube.origin[0] == doctest::Approx(world[12]));
  x3d_generated_cube_map_data past{};
  CHECK(x3d_generated_cube_maps_get(maps, 1, &past) == X3D_ERR_NOT_FOUND);
  x3d_generated_cube_maps_free(maps);

  int checked = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material, 0, &t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_GENERATED_CUBE);
    CHECK(t.target == cube.target);
    x3d_material_free(material);
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    const float *coords = nullptr;
    if (x3d_session_item_transform(s.session, id, world) == X3D_OK && world[12] > 0) {
      // The cube's TextureTransform3D reaches texture3d_matrix: +Z -> +X.
      CHECK(t.texture3d_matrix[2] == doctest::Approx(1).epsilon(1e-4));
      REQUIRE(x3d_mesh_texcoords3(mesh, &coords) == X3D_OK);
      CHECK(coords[1] == 1);
      ++checked;
    } else {
      CHECK(x3d_mesh_texcoords3(mesh, &coords) == X3D_ERR_NOT_FOUND);
      ++checked;
    }
    x3d_mesh_free(mesh);
  }
  CHECK(checked == 2);
}

TEST_CASE("C feed: MultiTexture stages in a material, multi_mode and texcoord_set") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <MultiTexture mode='"MODULATE" "ADD"'>
        <ImageTexture url='"a.png"'/><ImageTexture url='"b.png"'/>
      </MultiTexture></Appearance>
      <IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>
        <TextureCoordinate point='0 0 1 0 0 1'/></IndexedFaceSet></Shape>
    <Shape><Appearance><ImageTexture url='"plain.png"'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  std::map<std::string, std::pair<std::string, uint32_t>> seen; // url -> (multi_mode, texcoord_set)
  for (uint32_t id : s.items) {
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    x3d_mesh_data md{};
    REQUIRE(x3d_mesh_view(mesh, &md) == X3D_OK);
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material, &m) == X3D_OK);
    for (size_t k = 0; k < m.texture_count; ++k) {
      x3d_texture_data t{};
      REQUIRE(x3d_material_texture(material, k, &t) == X3D_OK);
      CHECK(t.source != X3D_TEXTURE_MULTI); // a material's MultiTexture arrives as its stages
      REQUIRE(t.url_count == 1);
      // Every texture names a set the mesh has.
      const float *set = nullptr;
      CHECK(x3d_mesh_texcoord_set(mesh, t.texcoord_set, &set) == X3D_OK);
      seen[std::string(t.urls[0].data, t.urls[0].size)] = {t.multi_mode, t.texcoord_set};
    }
    x3d_material_free(material);
    x3d_mesh_free(mesh);
  }
  REQUIRE(seen.size() == 3);
  CHECK(seen["a.png"] == std::pair<std::string, uint32_t>{"MODULATE", 0});
  // The second stage has no second coordinate set, so it samples the last one.
  CHECK(seen["b.png"] == std::pair<std::string, uint32_t>{"ADD", 0});
  CHECK(seen["plain.png"] == std::pair<std::string, uint32_t>{"", 0});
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
    REQUIRE(x3d_doc_load_memory(scene->data(), scene->size(), X3D_ENCODING_XML, nullptr, &doc) == X3D_OK);
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
    x3d_delta *delta = nullptr;
    REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK); // a partial view is still X3D_OK
    uint8_t truncated = 7;
    REQUIRE(x3d_delta_truncated(delta, &truncated) == X3D_OK);
    CHECK(truncated == (scene == &xml ? 1 : 0));
    x3d_delta_free(delta);
    x3d_session_destroy(session);
  }
  uint8_t out = 0;
  CHECK(x3d_delta_truncated(nullptr, &out) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C feed: LineProperties, PointProperties and FillProperties") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <LineProperties linetype='2' linewidthScaleFactor='3'/>
      <PointProperties pointSizeScaleFactor='4' pointSizeMinValue='2' pointSizeMaxValue='8'
                       attenuation='1 0.5 0'/>
      <FillProperties filled='false' hatched='true' hatchColor='0 1 0' hatchStyle='3'/>
    </Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  x3d_material *material = nullptr;
  REQUIRE(x3d_session_item_material(s.session, s.items[0], &material) == X3D_OK);
  x3d_material_data m{};
  REQUIRE(x3d_material_view(material, &m) == X3D_OK);
  CHECK(m.line_applied == 1);
  CHECK(m.line_type == 2);
  CHECK(m.linewidth_scale == doctest::Approx(3));
  CHECK(m.point_size_scale == doctest::Approx(4));
  CHECK(m.point_size_min == doctest::Approx(2));
  CHECK(m.point_size_max == doctest::Approx(8));
  CHECK(m.point_attenuation[1] == doctest::Approx(0.5));
  CHECK(m.filled == 0);
  CHECK(m.hatched == 1);
  CHECK(m.hatch_color[1] == 1);
  CHECK(m.hatch_style == 3);
  x3d_material_free(material);
}

TEST_CASE("C feed: AcousticProperties on the material") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <AcousticProperties absorption='0.25' diffuse='0.5' refraction='0.125' specular='0.75'
                          description='brick'/>
    </Appearance><Box/></Shape>
    <Shape><Appearance><Material/></Appearance><Sphere/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  int found = 0, absent = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_acoustic_data a{};
    const x3d_status status = x3d_material_acoustic(material, &a);
    if (status == X3D_OK) {
      ++found;
      CHECK(a.enabled == 1);
      CHECK(a.absorption == doctest::Approx(0.25));
      CHECK(a.diffuse == doctest::Approx(0.5));
      CHECK(a.refraction == doctest::Approx(0.125));
      CHECK(a.specular == doctest::Approx(0.75));
      CHECK(std::string(a.description) == "brick");
    } else {
      ++absent;
      CHECK(status == X3D_ERR_NOT_FOUND);
    }
    x3d_material_free(material);
  }
  CHECK(found == 1);
  CHECK(absent == 1);
  x3d_acoustic_data a{};
  CHECK(x3d_material_acoustic(nullptr, &a) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C feed: a MovieTexture autoRefresh changes refresh_generation") {
  Session s(R"(<X3D profile='Full' version='4.1'><Scene>
    <Shape><Appearance><MovieTexture url='"clip.mp4"' autoRefresh='1'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  const auto generation = [&] {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items[0], &material) == X3D_OK);
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material, 0, &t) == X3D_OK);
    const uint64_t out = t.refresh_generation;
    x3d_material_free(material);
    return out;
  };
  CHECK(generation() == 0);
  REQUIRE(x3d_session_tick(s.session, 1.0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, &delta) == X3D_OK);
  x3d_delta_free(delta);
  CHECK(generation() == 1);
}
