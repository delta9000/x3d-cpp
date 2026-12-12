#include "c_api_feed_test_detail.hpp"

#include <array>
#include <map>
#include <memory>
#include <utility>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_textures");

TEST_CASE("C feed: texture views carry the source channel count (41.2.2.2.2)") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <VolumeData dimensions='1 1 1'>
      <PixelTexture3D containerField='voxels' image='1 1 1 1 255'/>
      <ToneMappedVolumeStyle containerField='renderStyle'>
        <PixelTexture3D containerField='surfaceNormals' image='4 1 1 1 0x80FF80FF'/>
      </ToneMappedVolumeStyle>
    </VolumeData>
    <VolumeData dimensions='1 1 1'>
      <ComposedTexture3D containerField='voxels'>
        <PixelTexture image='1 1 1 0x40'/><PixelTexture image='2 2 3 0xFF0000 0xFF0000 0xFF0000 0xFF0000'/>
      </ComposedTexture3D>
    </VolumeData>
    <Shape><Appearance><PixelTexture image='1 1 2 0x80FF'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_VOLUME);
  REQUIRE(id != Session::kNone);
  x3d_volume *volume = nullptr;
  REQUIRE(x3d_session_item_volume(s.session, id, &volume) == X3D_OK);
  x3d_volume_data v{};
  REQUIRE(x3d_volume_view(volume, &v) == X3D_OK);
  x3d_volume_style_data style{};
  REQUIRE(x3d_volume_style(volume, 0, &style) == X3D_OK);
  REQUIRE(style.surface_normals >= 0);
  x3d_texture_data voxels{}, normals{};
  REQUIRE(x3d_volume_texture(volume, static_cast<size_t>(v.voxels), &voxels) == X3D_OK);
  REQUIRE(x3d_volume_texture(volume, static_cast<size_t>(style.surface_normals), &normals) == X3D_OK);
  CHECK(voxels.components == 1);
  CHECK(normals.components == 4);
  x3d_volume_free(volume);

  // A ComposedTexture3D voxel texture arrives composed: the first slice's size,
  // later slices sampled to it, the largest component count.
  uint32_t composedId = Session::kNone;
  for (uint32_t item : s.items)
    if (item != id && s.info(item).kind == X3D_ITEM_VOLUME) composedId = item;
  REQUIRE(composedId != Session::kNone);
  REQUIRE(x3d_session_item_volume(s.session, composedId, &volume) == X3D_OK);
  REQUIRE(x3d_volume_view(volume, &v) == X3D_OK);
  REQUIRE(x3d_volume_texture(volume, static_cast<size_t>(v.voxels), &voxels) == X3D_OK);
  CHECK(voxels.stage_count == 2);
  REQUIRE(voxels.rgba != nullptr);
  CHECK(voxels.width == 1);
  CHECK(voxels.height == 1);
  CHECK(voxels.depth == 2);
  CHECK(voxels.components == 3);
  CHECK(voxels.rgba[0] == 0x40);
  CHECK(voxels.rgba[4] == 0xFF);
  CHECK(voxels.rgba[5] == 0);
  x3d_volume_free(volume);

  const uint32_t shape = s.first(X3D_ITEM_MESH);
  REQUIRE(shape != Session::kNone);
  x3d_material *material = nullptr;
  REQUIRE(x3d_session_item_material(s.session, shape, &material) == X3D_OK);
  x3d_texture_data image{};
  REQUIRE(x3d_material_texture(material, 0, &image) == X3D_OK);
  CHECK(image.source == X3D_TEXTURE_PIXELS);
  CHECK(image.components == 2);
  x3d_material_free(material);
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
      <TextureTransform3D translation='1 -2 3' center='2 1 -1'
                          rotation='1 0 0 1.57079632679' scale='2 3 0.5'/>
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
      // Translation, then rotation, then non-uniform scale. These rows map
      // (1, 4, 2, 1) to (6, -13, 2.5, 1).
      constexpr std::array<float, 16> matrix{
          2, 0, 0, 4,  0, 0, -3, -7,  0, 0.5f, 0, 0.5f,  0, 0, 0, 1};
      for (std::size_t i = 0; i < matrix.size(); ++i)
        CHECK(t.texture3d_matrix[i] == doctest::Approx(matrix[i]));
      ++checked;
    }
    x3d_material_free(material);
  }
  CHECK(checked == 2);
}

TEST_CASE("C feed: PointSet sprite flag and texture transform") {
  for (bool sprite : {false, true}) {
    CAPTURE(sprite);
    const char *properties = sprite ? "<PointProperties/>" : "";
    Session s(std::string{R"(<X3D profile='Full' version='4.0'><Scene>
      <Shape><Appearance>)"} + properties + R"(
        <PixelTexture image='1 1 3 0xFFFFFF'/>
        <TextureTransform translation='0.25 -0.5' scale='2 3'/>
      </Appearance><PointSet><Coordinate point='0 0 0'/></PointSet></Shape>
    </Scene></X3D>)");
    REQUIRE(s.items.size() == 1);
    x3d_material *raw = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items.front(), &raw) == X3D_OK);
    const std::unique_ptr<x3d_material, decltype(&x3d_material_free)>
        material{raw, x3d_material_free};
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material.get(), &m) == X3D_OK);
    CHECK(m.point_sprite == sprite);

    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material.get(), 0, &t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_PIXELS);
    CHECK(t.has_tex_coord_gen == 0);
    constexpr std::array<float, 9> transform{2, 0, 0.5f, 0, 3, -1.5f, 0, 0, 1};
    constexpr std::array<float, 9> identity{1, 0, 0, 0, 1, 0, 0, 0, 1};
    const auto &expected = sprite ? transform : identity;
    CHECK(std::equal(expected.begin(), expected.end(), t.generated_transform));
  }
}

TEST_CASE("C feed: 3D textures expose every texel format and the resolved sampler axes") {
  struct TexelCase {
    const char *image;
    std::array<uint8_t, 8> rgba;
  };
  const TexelCase cases[] = {
      {"1 1 1 2 0x20 0x70", {0x20, 0x20, 0x20, 0xff, 0x70, 0x70, 0x70, 0xff}},
      {"2 1 1 2 0x2040 0x7090", {0x20, 0x20, 0x20, 0x40, 0x70, 0x70, 0x70, 0x90}},
      {"3 1 1 2 0x102030 0x405060", {0x10, 0x20, 0x30, 0xff, 0x40, 0x50, 0x60, 0xff}},
      {"4 1 1 2 0x10203040 0xff000080", {0x10, 0x20, 0x30, 0x40, 0xff, 0x00, 0x00, 0x80}},
  };
  for (const auto &test : cases) {
    CAPTURE(test.image);
    Session s(std::string{R"(<X3D profile='Full' version='4.0'><Scene>
      <Shape><Appearance><PixelTexture3D repeatS='true' image=')"} + test.image + R"('>
        <TextureProperties boundaryModeS='CLAMP_TO_EDGE' boundaryModeT='CLAMP_TO_EDGE'
          boundaryModeR='MIRRORED_REPEAT'/>
      </PixelTexture3D></Appearance><Box/></Shape>
      </Scene></X3D>)");
    REQUIRE(s.items.size() == 1);
    x3d_material *raw = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items.front(), &raw) == X3D_OK);
    const std::unique_ptr<x3d_material, decltype(&x3d_material_free)>
        material{raw, x3d_material_free};
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture(material.get(), 0, &t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_3D);
    REQUIRE(t.width == 1);
    REQUIRE(t.height == 1);
    REQUIRE(t.depth == 2);
    REQUIRE(t.rgba != nullptr);
    CHECK(std::equal(test.rgba.begin(), test.rgba.end(), t.rgba));
    CHECK(t.boundary_mode[0] == X3D_BOUNDARY_CLAMP_TO_EDGE);
    CHECK(t.boundary_mode[1] == X3D_BOUNDARY_CLAMP_TO_EDGE);
    CHECK(t.boundary_mode[2] == X3D_BOUNDARY_MIRRORED_REPEAT);
    CHECK(t.repeat_r == 1);
  }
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

TEST_CASE("C feed: material mapping selects indexed 3D texture coordinates") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><UnlitMaterial emissiveTextureMapping='volume'>
      <PixelTexture3D image='3 1 1 2 0xff0000 0x00ff00'/>
    </UnlitMaterial></Appearance>
    <IndexedFaceSet coordIndex='0 1 2 -1' texCoordIndex='2 0 1 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate mapping='surface' point='0 0  1 0  0 1'/>
        <TextureCoordinate4D mapping='volume' point='0 0 0 2  2 0 1 2  0 2 2 2'/>
        <TextureCoordinate3D mapping='other' point='0 0 0.25  1 0 0.25  0 1 0.25'/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  x3d_material *material = nullptr;
  REQUIRE(x3d_session_item_material(s.session, s.items.front(), &material) == X3D_OK);
  x3d_texture_data t{};
  REQUIRE(x3d_material_texture(material, 0, &t) == X3D_OK);
  CHECK(t.source == X3D_TEXTURE_3D);
  CHECK(t.texcoord_set == 1);
  x3d_material_free(material);

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, s.items.front(), &mesh) == X3D_OK);
  const float *coords = nullptr;
  CHECK(x3d_mesh_texcoords3(mesh, &coords) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_mesh_texcoord_set3(mesh, 0, &coords) == X3D_ERR_NOT_FOUND);
  REQUIRE(x3d_mesh_texcoord_set3(mesh, t.texcoord_set, &coords) == X3D_OK);
  CHECK(coords[2] == 1.0f);
  CHECK(coords[5] == 0.0f);
  CHECK(coords[8] == 0.5f);
  REQUIRE(x3d_mesh_texcoord_set3(mesh, 2, &coords) == X3D_OK);
  CHECK(coords[2] == 0.25f);
  CHECK(x3d_mesh_texcoord_set3(mesh, 3, &coords) == X3D_ERR_NOT_FOUND);
  x3d_mesh_free(mesh);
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

TEST_CASE("C feed: MultiTexture source, function, color and alpha per stage") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <MultiTexture mode='"MODULATE" "BLENDFACTORALPHA"' source='"" "FACTOR"'
                    function='"COMPLEMENT" ""' color='0.5 0.25 1' alpha='0.75'>
        <ImageTexture url='"a.png"'/><ImageTexture url='"b.png"'/>
      </MultiTexture></Appearance><Box/></Shape>
    <Shape><Appearance><ImageTexture url='"plain.png"'/></Appearance><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  std::map<std::string, x3d_texture_data> seen;
  std::vector<x3d_material *> keep;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    keep.push_back(material);
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material, &m) == X3D_OK);
    for (size_t k = 0; k < m.texture_count; ++k) {
      x3d_texture_data t{};
      REQUIRE(x3d_material_texture(material, k, &t) == X3D_OK);
      seen[std::string(t.urls[0].data, t.urls[0].size)] = t;
    }
  }
  REQUIRE(seen.size() == 3);
  CHECK(std::string(seen["a.png"].multi_function) == "COMPLEMENT");
  CHECK(std::string(seen["a.png"].multi_source).empty());
  CHECK(std::string(seen["b.png"].multi_source) == "FACTOR");
  CHECK(std::string(seen["b.png"].multi_mode) == "BLENDFACTORALPHA");
  CHECK(seen["b.png"].multi_color[1] == doctest::Approx(0.25));
  CHECK(seen["b.png"].multi_alpha == doctest::Approx(0.75));
  CHECK(std::string(seen["plain.png"].multi_source).empty());
  CHECK(std::string(seen["plain.png"].multi_function).empty());
  CHECK(seen["plain.png"].multi_color[0] == 1.0f);
  CHECK(seen["plain.png"].multi_alpha == 1.0f);
  for (auto *material : keep) x3d_material_free(material);
}

TEST_SUITE_END();
