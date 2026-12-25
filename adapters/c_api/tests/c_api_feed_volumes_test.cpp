#include "c_api_feed_test_detail.hpp"

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_volumes");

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
  const uint32_t id = s.first(X3D_ITEM_KIND_VOLUME);
  REQUIRE(id != Session::kNone);
  x3d_volume *volume = nullptr;
  REQUIRE(x3d_session_item_volume(s.session, id, &volume) == X3D_OK);
  x3d_volume_data v{};
  REQUIRE(x3d_volume_view(volume, &v, sizeof v) == X3D_OK);
  CHECK(v.kind == X3D_VOLUME_KIND_SEGMENTED);
  CHECK(v.dimensions[1] == doctest::Approx(3));
  REQUIRE(v.voxels >= 0);
  CHECK(v.segment_identifiers == -1);
  REQUIRE(v.segment_enabled_count == 2);
  CHECK(v.segment_enabled[0] == 1);
  CHECK(v.segment_enabled[1] == 0);
  REQUIRE(v.style_count == 2);
  REQUIRE(v.total_style_count == 4);

  x3d_texture_data voxels{};
  REQUIRE(x3d_volume_texture_at(volume, static_cast<size_t>(v.voxels), &voxels, sizeof voxels) == X3D_OK);
  CHECK(voxels.source == X3D_TEXTURE_SOURCE_3D);
  CHECK(voxels.depth == 2);

  x3d_volume_style_data composed{}, shaded{}, child{};
  REQUIRE(x3d_volume_style_at(volume, 0, &composed, sizeof composed) == X3D_OK);
  CHECK(composed.kind == X3D_VOLUME_STYLE_COMPOSED);
  REQUIRE(composed.child_count == 2);
  REQUIRE(x3d_volume_style_at(volume, composed.first_child, &child, sizeof child) == X3D_OK);
  CHECK(child.kind == X3D_VOLUME_STYLE_BOUNDARY_ENHANCEMENT);
  CHECK(child.opacity_factor == doctest::Approx(3));
  REQUIRE(x3d_volume_style_at(volume, composed.first_child + 1, &child, sizeof child) == X3D_OK);
  CHECK(child.kind == X3D_VOLUME_STYLE_EDGE_ENHANCEMENT);
  CHECK(child.edge_color[0] == 1);
  REQUIRE(x3d_volume_style_at(volume, 1, &shaded, sizeof shaded) == X3D_OK);
  CHECK(shaded.kind == X3D_VOLUME_STYLE_SHADED);
  CHECK(shaded.lighting == 1);
  CHECK(shaded.has_material == 1);
  CHECK(shaded.diffuse[1] == 1);
  CHECK(shaded.child_count == 0);
  CHECK(x3d_volume_style_at(volume, 4, &child, sizeof child) == X3D_ERR_NOT_FOUND);
  x3d_volume_free(volume);
}

TEST_CASE("C feed: volume defaults and selected 2D fallback coordinates") {
  const std::string pixel = "<PixelTexture image='1 1 3 0xffffff'/>";
  const std::string volume = "<PixelTexture3D image='3 1 1 2 0xff0000 0x00ff00'/>";
  const auto boxDefault = [](const std::string &appearance) {
    Session s(("<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>" +
        appearance + "</Appearance><Box/></Shape></Scene></X3D>").c_str());
    REQUIRE(s.items.size() == 1);
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items.front(), &material) == X3D_OK);
    x3d_material_data data{};
    REQUIRE(x3d_material_view(material, &data, sizeof data) == X3D_OK);
    x3d_material_free(material);
    return data.volume_box_default;
  };
  CHECK(boxDefault(volume) == 1);
  CHECK(boxDefault("<MultiTexture>" + volume + pixel + "</MultiTexture>") == 1);
  CHECK(boxDefault("<MultiTexture>" + pixel + volume + "</MultiTexture>") == 0);
  CHECK(boxDefault("<UnlitMaterial>" + volume + "</UnlitMaterial>") == 0);

  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance>
      <PhysicalMaterial baseTextureMapping='later' emissiveTextureMapping='later'>
        <PixelTexture containerField='baseTexture' image='1 1 3 0xffffff'/>
        <PixelTexture3D containerField='emissiveTexture' image='3 1 1 2 0xff0000 0x00ff00'/>
      </PhysicalMaterial>
      <TextureTransform translation='0.5 0'/>
    </Appearance><IndexedFaceSet coordIndex='0 1 2 -1'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <MultiTextureCoordinate>
        <TextureCoordinate mapping='first' point='0.25 0  0.25 0  0.25 0'/>
        <TextureCoordinate mapping='later' point='0.75 0  0.75 0  0.75 0'/>
      </MultiTextureCoordinate>
    </IndexedFaceSet></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 1);
  x3d_material *material = nullptr;
  x3d_mesh *mesh = nullptr;
  REQUIRE(x3d_session_item_material(s.session, s.items.front(), &material) == X3D_OK);
  REQUIRE(x3d_session_item_mesh(s.session, s.items.front(), &mesh) == X3D_OK);
  x3d_material_data m{};
  REQUIRE(x3d_material_view(material, &m, sizeof m) == X3D_OK);
  REQUIRE(m.texture_count == 2);
  for (size_t i = 0; i < m.texture_count; ++i) {
    x3d_texture_data t{};
    REQUIRE(x3d_material_texture_at(material, i, &t, sizeof t) == X3D_OK);
    const float *coords = nullptr;
    CHECK(x3d_mesh_texcoord_set3_at(mesh, t.texcoord_set, &coords) == X3D_ERR_NOT_FOUND);
    REQUIRE(x3d_mesh_texcoord_set_at(mesh, t.texcoord_set, &coords) == X3D_OK);
    CAPTURE(t.source);
    CHECK(coords[0] == (t.source == X3D_TEXTURE_SOURCE_3D ? 0.75f : 1.25f));
  }
  x3d_mesh_free(mesh);
  x3d_material_free(material);
}

TEST_CASE("C feed: every volume style kind, projection type and blend weight") {
  const auto styles = [](const std::string &xml) {
    Session s("<X3D profile='Full' version='4.0'><Scene><VolumeData>"
              "<PixelTexture3D containerField='voxels' image='1 1 1 2 0 255'/>" + xml +
              "</VolumeData></Scene></X3D>");
    const uint32_t id = s.first(X3D_ITEM_KIND_VOLUME);
    REQUIRE(id != Session::kNone);
    x3d_volume *volume = nullptr;
    REQUIRE(x3d_session_item_volume(s.session, id, &volume) == X3D_OK);
    x3d_volume_data v{};
    REQUIRE(x3d_volume_view(volume, &v, sizeof v) == X3D_OK);
    CHECK(v.kind == X3D_VOLUME_KIND_DATA);
    std::vector<x3d_volume_style_data> out(v.total_style_count);
    for (size_t i = 0; i < out.size(); ++i)
      REQUIRE(x3d_volume_style_at(volume, i, &out[i], sizeof out[i]) == X3D_OK);
    x3d_volume_free(volume);
    return out;
  };
  const std::pair<const char *, x3d_volume_style_kind> kinds[] = {
      {"OpacityMap", X3D_VOLUME_STYLE_OPACITY_MAP},
      {"BoundaryEnhancement", X3D_VOLUME_STYLE_BOUNDARY_ENHANCEMENT},
      {"Cartoon", X3D_VOLUME_STYLE_CARTOON},
      {"Composed", X3D_VOLUME_STYLE_COMPOSED},
      {"EdgeEnhancement", X3D_VOLUME_STYLE_EDGE_ENHANCEMENT},
      {"Projection", X3D_VOLUME_STYLE_PROJECTION},
      {"SilhouetteEnhancement", X3D_VOLUME_STYLE_SILHOUETTE_ENHANCEMENT},
      {"Shaded", X3D_VOLUME_STYLE_SHADED},
      {"ToneMapped", X3D_VOLUME_STYLE_TONE_MAPPED},
      {"Blended", X3D_VOLUME_STYLE_BLENDED}};
  for (const auto &entry : kinds) {
    const auto name = entry.first;
    const auto kind = entry.second;
    CAPTURE(name);
    const auto got = styles(std::string("<") + name + "VolumeStyle containerField='renderStyle'/>");
    REQUIRE(got.size() == 1);
    CHECK(got[0].kind == kind);
    CHECK(got[0].enabled == 1);
  }
  const std::pair<const char *, uint32_t> projections[] = {
      {"MIN", X3D_PROJECTION_MIN}, {"MAX", X3D_PROJECTION_MAX}, {"AVERAGE", X3D_PROJECTION_AVERAGE}};
  for (const auto &entry : projections) {
    const auto type = entry.first;
    const auto value = entry.second;
    CAPTURE(type);
    const auto got = styles(std::string("<ProjectionVolumeStyle containerField='renderStyle' type='") + type + "'/>");
    REQUIRE(got.size() == 1);
    CHECK(got[0].projection_type == value);
  }
  const std::pair<const char *, x3d_volume_weight> weights[] = {
      {"CONSTANT", X3D_WEIGHT_CONSTANT}, {"ALPHA1", X3D_WEIGHT_ALPHA1}, {"ALPHA2", X3D_WEIGHT_ALPHA2},
      {"ONE_MINUS_ALPHA1", X3D_WEIGHT_ONE_MINUS_ALPHA1}, {"ONE_MINUS_ALPHA2", X3D_WEIGHT_ONE_MINUS_ALPHA2},
      {"TABLE", X3D_WEIGHT_TABLE}};
  for (const auto &entry : weights) {
    const auto name = entry.first;
    const auto value = entry.second;
    CAPTURE(name);
    const auto got = styles(std::string("<BlendedVolumeStyle containerField='renderStyle' weightConstant1='0.25' "
                                        "weightFunction1='") + name + "' weightFunction2='" + name + "'/>");
    REQUIRE(got.size() == 1);
    CHECK(got[0].weight_function1 == value);
    CHECK(got[0].weight_function2 == value);
    CHECK(got[0].weight_constant1 == 0.25f);
  }
}

TEST_CASE("C feed: an iso-surface volume carries its surface values and gradients") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <IsoSurfaceVolumeData surfaceValues='0.25 0.5' contourStepSize='0.1' surfaceTolerance='0.2'>
      <PixelTexture3D containerField='voxels' image='1 1 1 2 0 255'/>
      <PixelTexture3D containerField='gradients' image='3 1 1 2 0xff0000 0x00ff00'/>
    </IsoSurfaceVolumeData></Scene></X3D>)");
  const uint32_t id = s.first(X3D_ITEM_KIND_VOLUME);
  REQUIRE(id != Session::kNone);
  x3d_volume *volume = nullptr;
  REQUIRE(x3d_session_item_volume(s.session, id, &volume) == X3D_OK);
  x3d_volume_data v{};
  REQUIRE(x3d_volume_view(volume, &v, sizeof v) == X3D_OK);
  CHECK(v.kind == X3D_VOLUME_KIND_ISO_SURFACE);
  REQUIRE(v.surface_value_count == 2);
  CHECK(v.surface_values[1] == 0.5f);
  CHECK(v.contour_step_size == 0.1f);
  CHECK(v.surface_tolerance == 0.2f);
  CHECK(v.segment_enabled == nullptr);
  REQUIRE(v.gradients >= 0);
  CHECK(v.gradients != v.voxels);
  x3d_texture_data t{};
  REQUIRE(x3d_volume_texture_at(volume, static_cast<size_t>(v.gradients), &t, sizeof t) == X3D_OK);
  CHECK(t.components == 3);
  CHECK(x3d_volume_texture_at(volume, v.texture_count, &t, sizeof t) == X3D_ERR_NOT_FOUND);
  x3d_volume_free(volume);
}

TEST_CASE("C feed: the voxels of a volume file") {
  const std::string file = std::string("NRRD0004\ntype: uint8\ndimension: 3\nsizes: 2 1 3\n"
                                       "encoding: raw\n\n") + "\x01\x02\x03\x04\x05\x06";
  const auto *bytes = reinterpret_cast<const uint8_t *>(file.data());
  x3d_voxels *voxels = nullptr;
  REQUIRE(x3d_voxels_decode(bytes, file.size(), &voxels) == X3D_OK);
  x3d_voxel_data v{};
  REQUIRE(x3d_voxels_view(voxels, &v, sizeof v) == X3D_OK);
  CHECK(v.width == 2);
  CHECK(v.height == 1);
  CHECK(v.depth == 3);
  CHECK(v.components == 1);
  for (int i = 0; i < 6; ++i) {
    CHECK(v.rgba[4 * i] == i + 1);
    CHECK(v.rgba[4 * i + 3] == 255);
  }
  x3d_voxels_free(voxels);

  // Cut short, no volume file at all, and nothing.
  CHECK(x3d_voxels_decode(bytes, file.size() - 1, &voxels) == X3D_ERR_PARSE);
  CHECK(voxels == nullptr);
  CHECK(x3d_voxels_decode(bytes, 5, &voxels) == X3D_ERR_PARSE);
  CHECK(x3d_voxels_decode(nullptr, 0, &voxels) == X3D_ERR_PARSE);
  CHECK(x3d_voxels_decode(nullptr, 1, &voxels) == X3D_ERR_ARGUMENT);
}

TEST_SUITE_END();
