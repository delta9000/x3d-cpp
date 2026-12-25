#include "c_api_feed_test_detail.hpp"

#include <cmath>
#include <map>
#include <string>

using c_api_feed_test_detail::Session;

TEST_SUITE_BEGIN("c_api_feed_materials");

TEST_CASE("C feed: alpha mode and the alpha of per-vertex colours") {
  // One triangle per x position, so each item is told apart by its transform.
  auto shape = [](int x, const char *appearance, const char *color) {
    return "<Transform translation='" + std::to_string(x) + " 0 0'><Shape><Appearance " +
           appearance + "><Material transparency='0.5'/></Appearance>"
           "<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>" +
           color + "</IndexedFaceSet></Shape></Transform>";
  };
  Session s("<X3D profile='Full' version='4.0'><Scene>" + shape(0, "", "") +
            shape(10, "alphaMode='AUTO'", "<Color color='1 0 0 0 1 0 0 0 1'/>") +
            shape(20, "alphaMode='OPAQUE'",
                  "<ColorRGBA color='1 0 0 0.25 0 1 0 0.25 0 0 1 0.25'/>") +
            shape(30, "alphaMode='MASK' alphaCutoff='0.25'", "") +
            shape(40, "alphaMode='BLEND'", "") + "</Scene></X3D>");
  const x3d_alpha_mode modes[] = {X3D_ALPHA_AUTO, X3D_ALPHA_AUTO, X3D_ALPHA_OPAQUE,
                                  X3D_ALPHA_MASK, X3D_ALPHA_BLEND};
  int seen = 0;
  for (uint32_t id : s.items) {
    float world[16];
    REQUIRE(x3d_session_item_transform(s.session, id, world) == X3D_OK);
    const float index = std::round(world[12] / 10.0f);
    REQUIRE((index >= 0 && index < 5));
    const int which = static_cast<int>(index);
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_material_data d{};
    REQUIRE(x3d_material_view(material, &d, sizeof d) == X3D_OK);
    CHECK(d.alpha_mode == modes[which]);
    CHECK(d.transparency == doctest::Approx(0.5));
    if (which == 3) CHECK(d.alpha_cutoff == doctest::Approx(0.25));
    x3d_material_free(material);

    x3d_mesh *mesh = nullptr;
    REQUIRE(x3d_session_item_mesh(s.session, id, &mesh) == X3D_OK);
    x3d_mesh_data m{};
    REQUIRE(x3d_mesh_view(mesh, &m, sizeof m) == X3D_OK);
    // A Color node's fourth float is a filler; a ColorRGBA node's is the alpha.
    CHECK((m.colors != nullptr) == (which == 1 || which == 2));
    CHECK(m.color_alpha == (which == 2 ? 1 : 0));
    if (which == 1) CHECK(m.colors[3] == 1);
    if (which == 2) CHECK(m.colors[3] == doctest::Approx(0.25));
    x3d_mesh_free(mesh);
    ++seen;
  }
  CHECK(seen == 5);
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
  REQUIRE(x3d_material_view(material, &m, sizeof m) == X3D_OK);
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
    const x3d_status status = x3d_material_acoustic(material, &a, sizeof a);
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
  CHECK(x3d_material_acoustic(nullptr, &a, sizeof a) == X3D_ERR_ARGUMENT);
}

TEST_CASE("C feed: back_material_constraint_met compares the back material's model") {
  Session s(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><Material/><PhysicalMaterial containerField='backMaterial'/>
      </Appearance><Box/></Shape>
    <Shape><Appearance><Material/></Appearance><Sphere/></Shape>
  </Scene></X3D>)");
  REQUIRE(s.items.size() == 2);
  int met = 0, unmet = 0;
  for (uint32_t id : s.items) {
    x3d_material *material = nullptr;
    REQUIRE(x3d_session_item_material(s.session, id, &material) == X3D_OK);
    x3d_material_data m{};
    REQUIRE(x3d_material_view(material, &m, sizeof m) == X3D_OK);
    (m.back_material_constraint_met ? met : unmet) += 1;
    CHECK(m.back_material_constraint_met == (m.has_back_material ? 0 : 1));
    x3d_material_free(material);
  }
  CHECK(met == 1);
  CHECK(unmet == 1);
}

TEST_CASE("C feed: every material texture lands in its own slot") {
  const auto slots = [](const std::string &material) {
    Session s("<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>" + material +
              "</Appearance><Box/></Shape></Scene></X3D>");
    REQUIRE(s.items.size() == 1);
    x3d_material *m = nullptr;
    REQUIRE(x3d_session_item_material(s.session, s.items[0], &m) == X3D_OK);
    x3d_material_data d{};
    REQUIRE(x3d_material_view(m, &d, sizeof d) == X3D_OK);
    std::map<std::string, x3d_texture_slot> out;
    for (size_t i = 0; i < d.texture_count; ++i) {
      x3d_texture_data t{};
      REQUIRE(x3d_material_texture_at(m, i, &t, sizeof t) == X3D_OK);
      REQUIRE(t.url_count == 1);
      out[std::string(t.urls[0].data, t.urls[0].size)] = t.slot;
    }
    x3d_material_free(m);
    return out;
  };
  const auto texture = [](const std::string &name) {
    return "<ImageTexture containerField='" + name + "Texture' url='\"" + name + "\"'/>";
  };
  using Slots = std::map<std::string, x3d_texture_slot>;
  CHECK(slots("<Material>" + texture("ambient") + texture("diffuse") + texture("emissive") + texture("normal") +
              texture("occlusion") + texture("shininess") + texture("specular") + "</Material>") ==
        Slots{{"ambient", X3D_TEXTURE_SLOT_AMBIENT},     {"diffuse", X3D_TEXTURE_SLOT_DIFFUSE},
              {"emissive", X3D_TEXTURE_SLOT_EMISSIVE},   {"normal", X3D_TEXTURE_SLOT_NORMAL},
              {"occlusion", X3D_TEXTURE_SLOT_OCCLUSION}, {"shininess", X3D_TEXTURE_SLOT_SHININESS},
              {"specular", X3D_TEXTURE_SLOT_SPECULAR}});
  CHECK(slots("<PhysicalMaterial>" + texture("base") + texture("metallicRoughness") + "</PhysicalMaterial>") ==
        Slots{{"base", X3D_TEXTURE_SLOT_BASE_COLOR}, {"metallicRoughness", X3D_TEXTURE_SLOT_METALLIC_ROUGHNESS}});
}

TEST_SUITE_END();
