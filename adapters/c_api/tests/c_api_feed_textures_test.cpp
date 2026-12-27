#include "c_api_feed_test_detail.hpp"

#include <cmath>
#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <memory>
#include <utility>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_textures");

TEST_CASE("C feed: cyclic corner order preserves a nearly cancelled transformed V row") {
  for (const auto *transform : {
           "<TextureTransformMatrix3D matrix='1 1 0 0  0 1 0 0  0 0 1 0  0 0 0 1'/>",
           "<TextureTransform rotation='0.7853981633974483' scale='1 3'/>"}) {
    for (const auto *uv : {"-1 1 0 1e-18 2e-18 0", "-1e20 1e20 0 1 2 0",
                           "-1e-12 1e-12 0 1e-32 2e-32 0"}) {
      CAPTURE(std::string(transform));
      CAPTURE(std::string(uv));
      Session s(std::string(R"(<X3D profile='Full' version='4.0'><Scene>
        <Shape><Appearance>
          <Material><PixelTexture containerField='normalTexture' image='1 1 3 0xDA80DA'/></Material>)") +
                transform + R"(</Appearance>
        <IndexedTriangleSet index='0 1 2 1 2 0 2 0 1'>
          <Coordinate point='0 0 0 1 0 0 0 1 0'/>
          <TextureCoordinate point=')" + uv + "'/></IndexedTriangleSet></Shape></Scene></X3D>");
      REQUIRE(s.items.size() == 1);
      size_t count = 0;
      const float *frames = nullptr;
      REQUIRE(x3d_session_item_normal_frames(s.session, s.items[0], &frames, &count) == X3D_OK);
      REQUIRE(count == 3);
      REQUIRE(frames != nullptr);
      // V values proportional to 0,1,2. Each cyclic pair describes the
      // same tangent (1,-1/2) in a different two-edge basis.
      const float expected[] = {1, -.5f, 1, 0, -1, -1, 1, 0, -.5f, 1, 1, 0};
      for (int i = 0; i < 12; ++i) {
        CAPTURE(i);
        CHECK(frames[i] == expected[i]);
      }
    }
  }
}

TEST_CASE("C feed: normal frames are optional, shared and follow original triangle order") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape DEF='Mapped'><Appearance>
      <Material DEF='Paint'><PixelTexture containerField='normalTexture' image='1 1 3 0xDA80DA'/></Material>
      <TextureTransform translation='16777216 16777216'/>
    </Appearance>
    <IndexedTriangleSet index='0 1 2 0 2 3'>
      <Coordinate point='0 0 0  1 0 0  1 1 0  0 1 0'/>
      <TextureCoordinate point='0 0  1 0  1 1  .5 .5'/>
    </IndexedTriangleSet></Shape>
    <Transform translation='2 0 0'><Shape USE='Mapped'/></Transform>
    <Shape><Appearance><Material USE='Paint'/></Appearance>
      <IndexedFaceSet coordIndex='0 1 2 -1'>
        <Coordinate point='0 0 0  1 0 0  0 1 0'/>
        <TextureCoordinate4D point='0 0 0 1  2 0 0 2  0 1 0 1'/>
      </IndexedFaceSet></Shape>
    <Shape><Box/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 4);
  size_t count = 0;
  const float *first = nullptr;
  REQUIRE(x3d_session_item_normal_frames(s.session, s.items[0], &first, &count) == X3D_OK);
  REQUIRE(count == 2);
  REQUIRE(first != nullptr);
  CHECK(first[2] == 1);
  CHECK(first[6] == 0);
  float range[8]{};
  const auto id = s.items[0];
  CHECK(x3d_session_item_normal_frame_range(s.session, id, 1, 1, range + 4) == X3D_OK);
  CHECK(x3d_session_item_normal_frame_range(s.session, id, 0, 1, range) == X3D_OK);
  for (int i = 0; i < 8; ++i) CHECK(range[i] == first[i]);
  CHECK(x3d_session_item_normal_frame_range(s.session, id, 2, 0, nullptr) == X3D_OK);
  CHECK(x3d_session_item_normal_frame_range(s.session, id, 2, 1, range) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_item_normal_frame_range(s.session, id, 0, 1, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_item_normal_frame_range(s.session, id, 1, SIZE_MAX, range) == X3D_ERR_ARGUMENT);
  const float *next = nullptr;
  REQUIRE(x3d_session_item_normal_frames(s.session, s.items[1], &next, &count) == X3D_OK);
  CHECK(next == first);
  uint64_t key = 0, shared = 0;
  REQUIRE(x3d_session_item_normal_frame_key(s.session, id, &key) == X3D_OK);
  REQUIRE(key != 0);
  REQUIRE(x3d_session_item_normal_frame_key(s.session, s.items[1], &shared) == X3D_OK);
  CHECK(shared == key);
  CHECK(x3d_session_item_normal_frame_key(s.session, id, nullptr) == X3D_ERR_ARGUMENT);
  for (auto i : {2, 3}) {
    REQUIRE(x3d_session_item_normal_frames(s.session, s.items[i], &next, &count) == X3D_OK);
    CHECK(next == nullptr);
    REQUIRE(x3d_session_item_normal_frame_key(s.session, s.items[i], &shared) == X3D_OK);
    CHECK(shared == 0);
    CHECK(count == 0);
  }
  CHECK(x3d_session_item_normal_frames(s.session, UINT32_MAX, &next, &count) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_item_normal_frames(s.session, s.items[0], nullptr, &count) == X3D_ERR_ARGUMENT);
}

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
  const uint32_t id = s.first(X3D_ITEM_KIND_VOLUME);
  REQUIRE(id != Session::kNone);
  x3d_volume *volume = nullptr;
  REQUIRE(x3d_session_item_volume(s.session, id, &volume) == X3D_OK);
  x3d_volume_data v{};
  REQUIRE(x3d_volume_view(volume, &v, sizeof v) == X3D_OK);
  x3d_volume_style_data style{};
  REQUIRE(x3d_volume_style_at(volume, 0, &style, sizeof style) == X3D_OK);
  REQUIRE(style.surface_normals >= 0);
  x3d_texture_data voxels{}, normals{};
  REQUIRE(x3d_volume_texture_at(volume, static_cast<size_t>(v.voxels), &voxels, sizeof voxels) == X3D_OK);
  REQUIRE(x3d_volume_texture_at(volume, static_cast<size_t>(style.surface_normals), &normals, sizeof normals) == X3D_OK);
  CHECK(voxels.components == 1);
  CHECK(normals.components == 4);
  x3d_volume_free(volume);

  // A ComposedTexture3D voxel texture arrives composed: the first slice's size,
  // later slices sampled to it, the largest component count.
  uint32_t composedId = Session::kNone;
  for (uint32_t item : s.items)
    if (item != id && s.info(item).kind == X3D_ITEM_KIND_VOLUME) composedId = item;
  REQUIRE(composedId != Session::kNone);
  REQUIRE(x3d_session_item_volume(s.session, composedId, &volume) == X3D_OK);
  REQUIRE(x3d_volume_view(volume, &v, sizeof v) == X3D_OK);
  REQUIRE(x3d_volume_texture_at(volume, static_cast<size_t>(v.voxels), &voxels, sizeof voxels) == X3D_OK);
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

  const uint32_t shape = s.first(X3D_ITEM_KIND_MESH);
  REQUIRE(shape != Session::kNone);
  x3d_material *material = nullptr;
  REQUIRE(x3d_session_item_material(s.session, shape, &material) == X3D_OK);
  x3d_texture_data image{};
  REQUIRE(x3d_material_texture_at(material, 0, &image, sizeof image) == X3D_OK);
  CHECK(image.source == X3D_TEXTURE_SOURCE_PIXELS);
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
    REQUIRE(x3d_material_texture_at(material, 0, &t, sizeof t) == X3D_OK);
    if (t.source == X3D_TEXTURE_SOURCE_PIXELS) {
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
      CHECK(t.texture3d_matrix[12] == 0);
      ++checked;
    } else if (t.source == X3D_TEXTURE_SOURCE_3D) {
      CHECK(t.has_tex_coord_gen == 0);
      // PixelTexture3D repeatS/T/R default FALSE (§33.4.3).
      CHECK(t.boundary_mode[0] == X3D_BOUNDARY_CLAMP_TO_EDGE);
      CHECK(t.mag_filter == X3D_MAG_DEFAULT);
      CHECK(t.repeat_r == 0);
      // Translation, then rotation, then non-uniform scale. The columns map
      // (1, 4, 2, 1) to (6, -13, 2.5, 1).
      constexpr std::array<float, 16> matrix{
          2, 0, 0, 0,  0, 0, 0.5f, 0,  0, -3, 0, 0,  4, -7, 0.5f, 1};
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
    REQUIRE(x3d_material_view(material.get(), &m, sizeof m) == X3D_OK);
    CHECK((m.point_sprite != 0) == sprite);

    x3d_texture_data t{};
    REQUIRE(x3d_material_texture_at(material.get(), 0, &t, sizeof t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_SOURCE_PIXELS);
    CHECK(t.has_tex_coord_gen == 0);
    constexpr std::array<float, 9> transform{2, 0, 0, 0, 3, 0, 0.5f, -1.5f, 1};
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
    REQUIRE(x3d_material_texture_at(material.get(), 0, &t, sizeof t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_SOURCE_3D);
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
  REQUIRE(x3d_generated_cube_maps_at(maps, 0, &cube, sizeof cube) == X3D_OK);
  CHECK(cube.size == 16);
  CHECK(cube.render == 1);
  CHECK(cube.update == X3D_CUBE_MAP_ALWAYS);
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
  CHECK(x3d_generated_cube_maps_at(maps, 1, &past, sizeof past) == X3D_ERR_NOT_FOUND);
  x3d_generated_cube_maps_free(maps);

  int checked = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture_at(material, 0, &t, sizeof t) == X3D_OK);
    CHECK(t.source == X3D_TEXTURE_SOURCE_GENERATED_CUBE);
    CHECK(t.target == cube.target);
    x3d_material_free(material);
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    const float *coords = nullptr;
    if (x3d_session_item_transform(s.session, id, world) == X3D_OK && world[12] > 0) {
      // The cube's TextureTransform3D reaches texture3d_matrix: +Z -> +X.
      CHECK(t.texture3d_matrix[8] == doctest::Approx(1).epsilon(1e-4));
      REQUIRE(x3d_mesh_texcoord_set3_at(mesh, 0, &coords) == X3D_OK);
      CHECK(coords[1] == 1);
      ++checked;
    } else {
      CHECK(x3d_mesh_texcoord_set3_at(mesh, 0, &coords) == X3D_ERR_NOT_FOUND);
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
  REQUIRE(x3d_material_texture_at(material, 0, &t, sizeof t) == X3D_OK);
  CHECK(t.source == X3D_TEXTURE_SOURCE_3D);
  CHECK(t.texcoord_set == 1);
  x3d_material_free(material);

  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_mesh(s.session, s.items.front(), &mesh) == X3D_OK);
  const float *coords = nullptr;
  CHECK(x3d_mesh_texcoord_set3_at(mesh, 0, &coords) == X3D_ERR_NOT_FOUND);
  REQUIRE(x3d_mesh_texcoord_set3_at(mesh, t.texcoord_set, &coords) == X3D_OK);
  CHECK(coords[2] == 1.0f);
  CHECK(coords[5] == 0.0f);
  CHECK(coords[8] == 0.5f);
  REQUIRE(x3d_mesh_texcoord_set3_at(mesh, 2, &coords) == X3D_OK);
  CHECK(coords[2] == 0.25f);
  CHECK(x3d_mesh_texcoord_set3_at(mesh, 3, &coords) == X3D_ERR_NOT_FOUND);
  // One fourth component in the face weighs nothing.
  CHECK(x3d_mesh_texcoord_weights_at(mesh, 1, &coords) == X3D_ERR_NOT_FOUND);
  x3d_mesh_free(mesh);
}

TEST_CASE("C feed: a fourth texture coordinate component that varies over a face") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <TextureCoordinate4D point='0 0 0 1  2 0 4 2  0 1 1 0'/>
    </IndexedFaceSet></Shape>
    <Shape><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate point='0 0  1 0  0 1'/>
        <TextureCoordinate4D point='0 0 0 1  2 0 4 2  0 1 1 0'/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  for (size_t item = 0; item < 2; ++item) {
    CAPTURE(item);
    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, s.items[item], &mesh) == X3D_OK);
    const size_t set = item; // the 4D coordinates are the first set, then the second
    const float *q = nullptr, *uv = nullptr, *str = nullptr;
    REQUIRE(x3d_mesh_texcoord_weights_at(mesh, set, &q) == X3D_OK);
    REQUIRE(x3d_mesh_texcoord_set_at(mesh, set, &uv) == X3D_OK);
    REQUIRE(x3d_mesh_texcoord_set3_at(mesh, set, &str) == X3D_OK);
    // The coordinates are divided already. A component of 0 names no point and is read as 1.
    CHECK(std::vector<float>(q, q + 3) == std::vector<float>{1, 2, 1});
    CHECK(uv[2] == 1.0f);
    CHECK(str[5] == 2.0f);
    CHECK(str[7] == 1.0f);
    if (item) CHECK(x3d_mesh_texcoord_weights_at(mesh, 0, &q) == X3D_ERR_NOT_FOUND);
    CHECK(x3d_mesh_texcoord_weights_at(mesh, set + 1, &q) == X3D_ERR_NOT_FOUND);
    CHECK(x3d_mesh_texcoord_weights_at(nullptr, set, &q) == X3D_ERR_ARGUMENT);
    x3d_mesh_free(mesh);
  }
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
    REQUIRE(x3d_mesh_view(mesh, &md, sizeof md) == X3D_OK);
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material, &m, sizeof m) == X3D_OK);
    for (size_t k = 0; k < m.texture_count; ++k) {
      x3d_texture_data t{};
      REQUIRE(x3d_material_texture_at(material, k, &t, sizeof t) == X3D_OK);
      CHECK(t.source != X3D_TEXTURE_SOURCE_MULTI); // a material's MultiTexture arrives as its stages
      REQUIRE(t.url_count == 1);
      // Every texture names a set the mesh has.
      const float *set = nullptr;
      CHECK(x3d_mesh_texcoord_set_at(mesh, t.texcoord_set, &set) == X3D_OK);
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
  const auto texture = [&] {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items[0], &material) == X3D_OK);
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture_at(material, 0, &t, sizeof t) == X3D_OK);
    const std::pair out{t.refresh_generation, t.refresh};
    x3d_material_free(material);
    return out;
  };
  CHECK(texture() == std::pair<uint64_t, uint64_t>{0, 0});
  REQUIRE(x3d_session_tick(s.session, 1.0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_delta(s.session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);
  CHECK(texture().first == 1);
  CHECK(texture().second > 0);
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
    REQUIRE(x3d_material_view(material, &m, sizeof m) == X3D_OK);
    for (size_t k = 0; k < m.texture_count; ++k) {
      x3d_texture_data t{};
      REQUIRE(x3d_material_texture_at(material, k, &t, sizeof t) == X3D_OK);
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

TEST_CASE("C feed: a generated cube map reports each update mode") {
  struct Mode {
    const char *text;
    x3d_cube_map_update value;
  };
  for (const Mode mode : {Mode{"NONE", X3D_CUBE_MAP_NONE}, Mode{"NEXT_FRAME_ONLY", X3D_CUBE_MAP_NEXT_FRAME_ONLY},
                          Mode{"ALWAYS", X3D_CUBE_MAP_ALWAYS}}) {
    CAPTURE(mode.text);
    Session s(std::string("<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>"
                          "<GeneratedCubeMapTexture size='8' update='") +
              mode.text + "'/></Appearance><Box/></Shape></Scene></X3D>");
    x3d_generated_cube_maps *maps = nullptr;
    REQUIRE(x3d_session_generated_cube_maps(s.session, &maps) == X3D_OK);
    x3d_generated_cube_map_data cube{};
    REQUIRE(x3d_generated_cube_maps_at(maps, 0, &cube, sizeof cube) == X3D_OK);
    CHECK(cube.update == mode.value);
    CHECK(cube.render == (mode.value != X3D_CUBE_MAP_NONE));
    x3d_generated_cube_maps_free(maps);
  }
}

TEST_CASE("C feed: a movie report refuses values no movie has") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>
    <MovieTexture DEF='Movie' url='"clip.mpg"'/></Appearance><Box/></Shape></Scene></X3D>)");
  const x3d_node *movie = nullptr;
  REQUIRE(x3d_session_find_def(s.session, "Movie", &movie) == X3D_OK);
  x3d_movie_report good{};
  good.struct_size = sizeof good;
  good.width = 4;
  good.height = 2;
  for (const double bad : {std::nan(""), HUGE_VAL, -HUGE_VAL, -2.0, -0.5}) {
    CAPTURE(bad);
    x3d_movie_report report = good;
    report.duration = bad;
    CHECK(x3d_session_report_movie(s.session, movie, &report) == X3D_ERR_ARGUMENT);
  }
  for (uint32_t x3d_movie_report::*member : {&x3d_movie_report::width, &x3d_movie_report::height}) {
    x3d_movie_report report = good;
    report.*member = 0x80000000u;
    CHECK(x3d_session_report_movie(s.session, movie, &report) == X3D_ERR_ARGUMENT);
  }
  for (const double duration : {-1.0, 0.0, 2.5}) {
    x3d_movie_report report = good;
    report.duration = duration;
    CHECK(x3d_session_report_movie(s.session, movie, &report) == X3D_OK);
  }
  CHECK(x3d_session_tick(s.session, 1) == X3D_OK);
}

// Run with --no-skip --test-case="C feed: frame identities*" to exercise
// the actual 64 MiB boundary. The baked meshes alone need hundreds of MiB.
TEST_CASE("C feed: frame identities survive pressure and distinguish changes" * doctest::skip()) {
  std::string xml = "<X3D profile='Full' version='4.0'><Scene>";
  std::string faces;
  for (int i = 0; i < 65536; ++i) faces += "0 1 2 ";
  for (int i = 0; i < 65; ++i) {
    xml += i == 64 ? "<Shape DEF='Overflow'>" : "<Shape>";
    xml += "<Appearance><Material><PixelTexture containerField='normalTexture' image='1 1 3 0xDA80DA'/>"
           "</Material><TextureTransform rotation='" + std::to_string(i * .01) + "'/></Appearance>";
    xml += i == 0 ? "<IndexedTriangleSet DEF='G' index='" + faces +
                       "'><Coordinate point='0 0 0 1 0 0 0 1 0'/><Normal vector='0 0 1 0 0 1 0 0 1'/>"
                       "<TextureCoordinate point='0 0 1 0 0 1'/></IndexedTriangleSet>"
                  : "<IndexedTriangleSet USE='G'/>";
    xml += "</Shape>";
  }
  for (int i = 1; i < 32; ++i)
    xml += "<Transform translation='" + std::to_string(i) + " 0 0'><Shape USE='Overflow'/></Transform>";
  Session s(xml + "</Scene></X3D>");
  REQUIRE(s.items.size() == 96);
  uint64_t key = 0;
  for (size_t i = 0; i < s.items.size(); ++i) {
    const float *data = nullptr;
    size_t count = 0;
    REQUIRE(x3d_session_item_normal_frames(s.session, s.items[i], &data, &count) == X3D_OK);
    REQUIRE(count == 65536);
    REQUIRE((data == nullptr) == (i >= 64));
    uint64_t next = 0;
    REQUIRE(x3d_session_item_normal_frame_key(s.session, s.items[i], &next) == X3D_OK);
    REQUIRE(next != 0);
    CHECK((next == key) == (i > 64));
    key = next;
  }
}

TEST_SUITE_END();

namespace {

// Bytes for every texture url; only "good.png" decodes, "slow.png" decodes
// on the third ask, and everything else is junk.
struct DecodeHost {
  std::map<std::string, int> asked;
  std::array<uint8_t, 4 * 2 * 3> pixels{};
};

x3d_resource_status anyBytes(void *, const char *, x3d_resource_kind, x3d_resource_reply *reply) {
  static const char junk[] = "this is not a png";
  return x3d_test_reply(reply, junk, sizeof junk - 1);
}

x3d_resource_status decodeOnlyGood(void *user, const char *url, const char *,
                                   x3d_texture_pixels *out) {
  auto &host = *static_cast<DecodeHost *>(user);
  const int asked = ++host.asked[url];
  const std::string name(url);
  if (name == "slow.png" && asked < 3) return X3D_RESOURCE_STATUS_PENDING;
  if (name != "good.png" && name != "slow.png") return X3D_RESOURCE_STATUS_FAILED;
  host.pixels.fill(0xFF);
  out->rgba = host.pixels.data();
  out->width = 2;
  out->height = 3;
  out->components = 3;
  return X3D_RESOURCE_STATUS_READY;
}

bool boolField(x3d_session *session, const char *def, const char *field) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, node, field, &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  const bool result = *static_cast<const uint8_t *>(view.data) != 0;
  x3d_field_value_free(value);
  return result;
}

int32_t intField(x3d_session *session, const char *def, const char *field) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, node, field, &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  const int32_t result = *static_cast<const int32_t *>(view.data);
  x3d_field_value_free(value);
  return result;
}

} // namespace

TEST_CASE("C feed: a host texture decoder decides LoadSensor.isLoaded and the 4.1 outputs") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><ImageTexture DEF='Good' url='"good.png"'/></Appearance><Box/></Shape>
    <LoadSensor DEF='WatchGood'><ImageTexture USE='Good' containerField='children'/></LoadSensor>
    <LoadSensor DEF='WatchJunk'><ImageTexture DEF='Junk' url='"a.png"' containerField='children'/></LoadSensor>
    <LoadSensor DEF='WatchSlow'><ImageTexture DEF='Slow' url='"slow.png"' containerField='children'/></LoadSensor>
    <LoadSensor DEF='WatchFallback'>
      <ImageTexture DEF='Fallback' url='"a.png" "good.png"' containerField='children'/>
    </LoadSensor>
  </Scene></X3D>)";
  for (const bool withDecoder : {false, true}) {
    CAPTURE(withDecoder);
    DecodeHost host;
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.resource_handler = anyBytes;
    if (withDecoder) {
      options.texture_decoder = decodeOnlyGood;
      options.texture_decoder_user = &host;
    }
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    for (int i = 0; i < 5; ++i) {
      REQUIRE(x3d_session_tick(session, i * 0.1) == X3D_OK);
      x3d_delta *delta = nullptr;
      REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
      x3d_delta_free(delta);
    }
    CHECK(boolField(session, "WatchGood", "isLoaded"));
    CHECK(boolField(session, "WatchFallback", "isLoaded"));
    if (withDecoder) {
      // Bytes that do not decode are not a loaded texture (§9.4.3).
      CHECK_FALSE(boolField(session, "WatchJunk", "isLoaded"));
      CHECK(boolField(session, "WatchSlow", "isLoaded"));
      CHECK(host.asked["slow.png"] == 3);
      // LoadSensor and extraction share one memo: later ticks and deltas
      // decode nothing again.
      const int decodes = host.asked["good.png"];
      CHECK(decodes >= 1);
      for (int i = 5; i < 8; ++i) {
        REQUIRE(x3d_session_tick(session, i * 0.1) == X3D_OK);
        x3d_delta *later = nullptr;
        REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &later) == X3D_OK);
        x3d_delta_free(later);
      }
      CHECK(host.asked["good.png"] == decodes);
      CHECK(intField(session, "Good", "width") == 2);
      CHECK(intField(session, "Good", "height") == 3);
      CHECK(intField(session, "Good", "colorDepth") == 3);
      // The draw carries the decoded pixels.
      x3d_delta *delta = nullptr;
      REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
      x3d_render_changes changes{};
      REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
      REQUIRE(changes.added.count == 1);
      const uint32_t id = changes.added.data[0];
      x3d_delta_free(delta);
      x3d_material *material = nullptr;
      REQUIRE(x3d_session_item_material(session, id, &material) == X3D_OK);
      x3d_texture_data texture{};
      REQUIRE(x3d_material_texture_at(material, 0, &texture, sizeof texture) == X3D_OK);
      CHECK(texture.width == 2);
      CHECK(texture.height == 3);
      CHECK(texture.components == 3);
      REQUIRE(texture.rgba != nullptr);
      CHECK(texture.rgba[0] == 0xFF);
      x3d_material_free(material);
    } else {
      // Without a decoder the SDK only knows that bytes arrived.
      CHECK(boolField(session, "WatchJunk", "isLoaded"));
    }
    CHECK(x3d_session_destroy(session) == X3D_OK);
  }
}

TEST_CASE("C feed: malformed decoder answers count as failed decodes") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <LoadSensor DEF='Watch'><ImageTexture url='"bad.png"' containerField='children'/></LoadSensor>
  </Scene></X3D>)";
  const auto noPixels = [](void *, const char *, const char *, x3d_texture_pixels *out) {
    out->width = 4;
    out->height = 4;
    return static_cast<x3d_resource_status>(X3D_RESOURCE_STATUS_READY);
  };
  const auto badLayers = [](void *, const char *, const char *, x3d_texture_pixels *out) {
    static const uint8_t pixel[4]{};
    out->rgba = pixel;
    out->width = out->height = 1;
    out->layers = 3;
    return static_cast<x3d_resource_status>(X3D_RESOURCE_STATUS_READY);
  };
  const auto huge = [](void *, const char *, const char *, x3d_texture_pixels *out) {
    static const uint8_t pixel[4]{};
    out->rgba = pixel;
    out->width = out->height = out->depth = UINT32_MAX;
    return static_cast<x3d_resource_status>(X3D_RESOURCE_STATUS_READY);
  };
  for (const x3d_texture_decoder decoder :
       {static_cast<x3d_texture_decoder>(noPixels), static_cast<x3d_texture_decoder>(badLayers),
        static_cast<x3d_texture_decoder>(huge)}) {
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.resource_handler = anyBytes;
    options.texture_decoder = decoder;
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    for (int i = 0; i < 3; ++i) REQUIRE(x3d_session_tick(session, i * 0.1) == X3D_OK);
    CHECK_FALSE(boolField(session, "Watch", "isLoaded"));
    CHECK(x3d_session_destroy(session) == X3D_OK);
  }
}

TEST_CASE("C feed: a host reports what it decoded from a MovieTexture") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><MovieTexture DEF='Movie' url='"clip.mpg"'/></Appearance><Box/></Shape>
    <Transform DEF='Other'/>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  REQUIRE(changes.added.count == 1);
  const uint32_t id = changes.added.data[0];
  x3d_delta_free(delta);
  x3d_material *material = nullptr;
  REQUIRE(x3d_session_item_material(session, id, &material) == X3D_OK);
  const x3d_node *movie = nullptr;
  CHECK(x3d_material_texture_node(material, session, 0, 0, &movie) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_material_texture_node(material, session, 1, SIZE_MAX, &movie) == X3D_ERR_NOT_FOUND);
  REQUIRE(x3d_material_texture_node(material, session, 0, SIZE_MAX, &movie) == X3D_OK);
  const x3d_node *byDef = nullptr;
  REQUIRE(x3d_session_find_def(session, "Movie", &byDef) == X3D_OK);
  CHECK(movie == byDef);
  x3d_material_free(material);

  x3d_movie_report report{};
  report.struct_size = sizeof report;
  report.width = 320;
  report.height = 240;
  report.duration = 12.5;
  report.has_sound = 1;
  const x3d_node *other = nullptr;
  REQUIRE(x3d_session_find_def(session, "Other", &other) == X3D_OK);
  CHECK(x3d_session_report_movie(session, other, &report) == X3D_ERR_TYPE);
  report.duration = -2;
  CHECK(x3d_session_report_movie(session, movie, &report) == X3D_ERR_ARGUMENT);
  report.duration = 12.5;
  REQUIRE(x3d_session_report_movie(session, movie, &report) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  CHECK(intField(session, "Movie", "width") == 320);
  CHECK(intField(session, "Movie", "height") == 240);
  CHECK(intField(session, "Movie", "colorDepth") == 3);
  CHECK(boolField(session, "Movie", "hasSound"));
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, movie, "duration_changed", &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  CHECK(*static_cast<const double *>(view.data) == doctest::Approx(12.5));
  x3d_field_value_free(value);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}
