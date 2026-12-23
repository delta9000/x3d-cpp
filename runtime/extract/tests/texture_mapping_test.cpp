#include "MaterialSystem.hpp"
#include "RuntimeSession.hpp"
#include "Texture3D.hpp"
#include "TextureExtract.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <algorithm>
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <memory>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;

TEST_CASE("texture mapping: PhysicalMaterial baseTextureMapping selects a named UV set") {
  auto tex = createX3DNode("ImageTexture");
  setF(tex, "url", std::any(MFString{"u.png"}));
  auto mat = createX3DNode("PhysicalMaterial");
  setF(mat, "baseTexture", std::any(std::shared_ptr<X3DNode>(tex)));
  setF(mat, "baseTextureMapping", std::any(SFString{"uv1"}));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((!m.textures.empty()));
  CHECK((m.textures[0].slot == TextureRef::Slot::BaseColor));
  CHECK((m.textures[0].texCoordMapping == "uv1"));
}

TEST_CASE("texture mapping: empty texCoordMapping uses UV set 0") {
  auto tex = createX3DNode("ImageTexture");
  setF(tex, "url", std::any(MFString{"u.png"}));
  auto mat = createX3DNode("PhysicalMaterial");
  setF(mat, "baseTexture", std::any(std::shared_ptr<X3DNode>(tex)));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((!m.textures.empty()));
  CHECK((m.textures[0].texCoordMapping.empty()));
}

TEST_CASE("texture mapping: the SDK selects named, fallback and standalone UV sets") {
  const auto selected = [](std::string_view mapping, std::string_view coordinates) {
    const std::string scene =
        "<X3D version='4.0' profile='Full'><Scene><Shape><Appearance>"
        "<UnlitMaterial emissiveTextureMapping='" + std::string(mapping) +
        "'><PixelTexture image='1 1 3 0xff0000'/></UnlitMaterial></Appearance>"
        "<IndexedFaceSet coordIndex='0 1 2 -1'>"
        "<Coordinate point='0 0 0 1 0 0 0 1 0'/>" + std::string(coordinates) +
        "</IndexedFaceSet></Shape></Scene></X3D>";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(scene));
    const auto snapshot = session->fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    const auto &item = session->extractor().item(snapshot.added.front());
    REQUIRE(item.mesh);
    REQUIRE(item.material.textures.size() == 1);
    const auto channel = static_cast<std::size_t>(item.material.textures.front().channel);
    return item.mesh->texcoordSets.at(channel);
  };

  const std::string first = "<TextureCoordinate mapping='first' point='0 0 0 0 0 0'/>";
  const std::string second = "<TextureCoordinate mapping='second' point='1 1 1 1 1 1'/>";
  const std::string duplicate = "<TextureCoordinate mapping='first' point='1 1 1 1 1 1'/>";
  const std::string multi = "<MultiTextureCoordinate>" + first + second + duplicate +
                            "</MultiTextureCoordinate>";
  CHECK(selected("second", multi) == std::vector<SFVec2f>(3, {1, 1}));
  for (const auto *name : {"first", "unmatched", ""}) {
    CAPTURE(name);
    CHECK(selected(name, multi) == std::vector<SFVec2f>(3, {0, 0}));
  }
  CHECK(selected("second", "<MultiTextureCoordinate>" + second + "</MultiTextureCoordinate>") ==
        selected("second", second));
  CHECK(selected("unmatched", "<MultiTextureCoordinate/>") ==
        selected("", ""));
  CHECK(selected("", "") == std::vector<SFVec2f>{{0, 0}, {1, 0}, {0, 1}});
}

TEST_CASE("Volume materials select transforms independently from their coordinate channels") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D version='4.0' profile='Full'><Scene>
      <Shape><Appearance>
        <UnlitMaterial DEF='Ink' emissiveTextureMapping='volume'>
          <PixelTexture3D containerField='emissiveTexture' image='1 1 1 1 255'/>
        </UnlitMaterial>
        <UnlitMaterial containerField='backMaterial' emissiveTextureMapping='other'>
          <PixelTexture3D containerField='emissiveTexture' image='1 1 1 1 255'/>
        </UnlitMaterial>
        <MultiTextureTransform>
          <TextureTransform3D mapping='other' translation='0 0 0.25'/>
          <TextureTransformMatrix3D mapping='volume'
            matrix='1 0 0 0  0 1 0 0  0 0 1 0  0.5 0 0 1'/>
        </MultiTextureTransform>
      </Appearance>
        <IndexedFaceSet coordIndex='0 1 2 -1'>
          <Coordinate point='0 0 0  1 0 0  0 1 0'/>
          <MultiTextureCoordinate>
            <TextureCoordinate3D mapping='volume' point='0 0 0  1 0 0  0 1 0'/>
            <TextureCoordinate3D mapping='other' point='0 0 1  1 0 1  0 1 1'/>
          </MultiTextureCoordinate>
        </IndexedFaceSet>
      </Shape>
    </Scene></X3D>)"));
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto id = snapshot.added.front();
  const auto &refs = session->extractor().item(id).material.textures;
  REQUIRE(refs.size() == 1);
  CHECK(refs[0].channel == 0);
  CHECK(applyTexture3DMatrix(refs[0], {0, 0, 0}) == SFVec3f{0.5f, 0, 0});
  const auto &back = session->extractor().item(id).material.backMaterial;
  REQUIRE(back);
  REQUIRE(back->textures.size() == 1);
  CHECK(back->textures[0].channel == 1);
  CHECK(applyTexture3DMatrix(back->textures[0], {0, 0, 0}) == SFVec3f{0, 0, 0.25f});

  const auto material = session->scene().resolve("Ink");
  REQUIRE(material);
  for (const char *label : {"unmatched", ""}) {
    CAPTURE(label);
    REQUIRE(session->context().writeField(material.get(), "emissiveTextureMapping",
                                          SFString{label}) == FieldWriteResult::Ok);
    session->tick(session->context().now() + 1.0);
    const auto delta = session->delta();
    CHECK(delta.updatedMaterial == std::vector<RenderItemId>{id});
    const auto &fallback = session->extractor().item(id).material.textures.at(0);
    CHECK(fallback.channel == 0);
    CHECK(applyTexture3DMatrix(fallback, {0, 0, 0}) == SFVec3f{0, 0, 0.25f});
  }
}

TEST_CASE("Appearance volume stages use identity for empty or missing transform positions") {
  auto app = createX3DNode("Appearance");
  auto multi = createX3DNode("MultiTexture");
  const auto volume = createX3DNode("PixelTexture3D");
  setF(volume, "image", std::any(MFInt32{1, 1, 1, 1, 255}));
  setF(multi, "texture", std::any(MFNode{volume, volume, volume}));
  setF(app, "texture", std::any(SFNode{multi}));
  auto transforms = createX3DNode("MultiTextureTransform");
  auto second = createX3DNode("TextureTransform3D");
  setF(second, "translation", std::any(SFVec3f{0, 0, 0.5f}));
  setF(transforms, "textureTransform", std::any(MFNode{nullptr, second}));
  setF(app, "textureTransform", std::any(SFNode{transforms}));

  auto textures = texturesOf(app.get());
  REQUIRE(textures.size() == 3);
  enrichTextureRefs(textures, nullptr, app.get());
  CHECK(applyTexture3DMatrix(textures[0], {}) == SFVec3f{});
  CHECK(applyTexture3DMatrix(textures[1], {}) == SFVec3f{0, 0, 0.5f});
  CHECK(applyTexture3DMatrix(textures[2], {}) == SFVec3f{});

  setF(transforms, "textureTransform", std::any(MFNode{second}));
  enrichTextureRefs(textures, nullptr, app.get());
  for (const auto &texture : textures)
    CHECK(applyTexture3DMatrix(texture, {}) == SFVec3f{0, 0, 0.5f});
}

TEST_CASE("2D material textures independently select a coordinate set and a transform") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D version='4.0' profile='Full'><Scene>
      <Shape><Appearance>
        <PhysicalMaterial DEF='Ink' baseTextureMapping='ink' emissiveTextureMapping='light'>
          <PixelTexture containerField='baseTexture' image='1 1 1 0x48'/>
          <PixelTexture containerField='emissiveTexture' image='1 1 2 0x489c'/>
        </PhysicalMaterial>
        <MultiTextureTransform>
          <TextureTransform DEF='First' mapping='ink' translation='0.25 0'/>
          <TextureTransform DEF='Light' mapping='light' translation='0.5 0'/>
        </MultiTextureTransform>
      </Appearance><IndexedFaceSet coordIndex='0 1 2 -1'>
        <Coordinate point='0 0 0  1 0 0  0 1 0'/>
        <MultiTextureCoordinate>
          <TextureCoordinate mapping='ink' point='0.125 0  0.125 0  0.125 0'/>
          <TextureCoordinate mapping='other' point='0 0  0 0  0 0'/>
        </MultiTextureCoordinate>
      </IndexedFaceSet></Shape>
    </Scene></X3D>)"));
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto id = snapshot.added.front();
  const auto mappedS = [&](TextureRef::Slot slot) {
    const auto &item = session->extractor().item(id);
    for (const auto &ref : item.material.textures)
      if (ref.slot == slot) {
        CHECK(ref.source == TextureRef::Source::Inline);
        if (slot == TextureRef::Slot::BaseColor)
          CHECK(ref.inlinePixels == SFImage{1, 1, 1, {0x48}});
        else
          CHECK(ref.inlinePixels == SFImage{1, 1, 2, {0x48, 0x9c}});
        return item.mesh->texcoordSets.at(static_cast<std::size_t>(ref.channel)).front().x;
      }
    FAIL("texture slot is missing");
    return 0.0f;
  };
  CHECK(mappedS(TextureRef::Slot::BaseColor) == 0.375f);
  CHECK(mappedS(TextureRef::Slot::Emissive) == 0.625f);

  const auto material = session->scene().resolve("Ink");
  REQUIRE(material);
  REQUIRE(session->context().writeField(material.get(), "emissiveTextureMapping",
                                        SFString{"other"}) == FieldWriteResult::Ok);
  session->tick(1.0);
  const auto changed = session->delta();
  CHECK(changed.updatedMaterial == std::vector<RenderItemId>{id});
  CHECK(changed.updatedGeometry == std::vector<RenderItemId>{id});
  CHECK(mappedS(TextureRef::Slot::BaseColor) == 0.375f);
  CHECK(mappedS(TextureRef::Slot::Emissive) == 0.25f);
}

TEST_CASE("2D Appearance stages preserve positional transforms and identity for gaps") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(#X3D V4.0 utf8
    PROFILE Full
    Shape {
      appearance Appearance {
        texture MultiTexture {
          texture [
            DEF Pixel PixelTexture { image 1 1 3 0xffffff }
            USE Pixel USE Pixel USE Pixel
          ]
        }
        textureTransform DEF Transforms MultiTextureTransform {
          textureTransform [
            TextureTransform {}
            DEF Shift TextureTransform { mapping "unrelated" translation 0.5 0 }
          ]
        }
      }
      geometry IndexedFaceSet {
        coordIndex [ 0 1 2 -1 ]
        coord Coordinate { point [ 0 0 0, 1 0 0, 0 1 0 ] }
        texCoord MultiTextureCoordinate {
          texCoord [
            TextureCoordinate { mapping "unrelated" point [ 0.125 0, 0.125 0, 0.125 0 ] }
            TextureCoordinate { point [ 0.25 0, 0.25 0, 0.25 0 ] }
          ]
        }
      }
    }
  )"));
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto id = snapshot.added.front();
  const auto stages = [&] {
    const auto &item = session->extractor().item(id);
    REQUIRE(item.material.textures.size() == 4);
    std::vector<float> s;
    s.reserve(item.material.textures.size());
    for (const auto &texture : item.material.textures)
      s.push_back(item.mesh->texcoordSets.at(static_cast<std::size_t>(texture.channel)).front().x);
    return s;
  };
  CHECK(stages() == std::vector<float>{0.125f, 0.75f, 0.25f, 0.25f});

  const auto transforms = session->scene().resolve("Transforms");
  const auto shift = session->scene().resolve("Shift");
  REQUIRE(transforms);
  REQUIRE(shift);
  REQUIRE(session->context().writeField(transforms.get(), "textureTransform",
                                        MFNode{nullptr, shift}) == FieldWriteResult::Ok);
  session->tick(1.0);
  session->delta();
  CHECK(stages() == std::vector<float>{0.125f, 0.75f, 0.25f, 0.25f});

  REQUIRE(session->context().writeField(transforms.get(), "textureTransform",
                                        MFNode{shift}) == FieldWriteResult::Ok);
  session->tick(2.0);
  session->delta();
  CHECK(stages() == std::vector<float>{0.625f, 0.75f, 0.75f, 0.75f});
}

TEST_CASE("2D material generators use the transform selected by material mapping") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D version='4.0' profile='Full'><Scene>
      <Shape><Appearance>
        <UnlitMaterial emissiveTextureMapping='light'>
          <PixelTexture image='1 1 3 0xffffff'/>
        </UnlitMaterial>
        <MultiTextureTransform>
          <TextureTransform mapping='other' translation='0.25 0'/>
          <TextureTransform mapping='light' translation='0.5 0'/>
        </MultiTextureTransform>
      </Appearance><IndexedFaceSet coordIndex='0 1 2 -1'>
        <Coordinate point='0 0 0  1 0 0  0 1 0'/>
        <TextureCoordinateGenerator mapping='first' mode='SPHERE'/>
      </IndexedFaceSet></Shape>
    </Scene></X3D>)"));
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto &refs = session->extractor().item(snapshot.added.front()).material.textures;
  REQUIRE(refs.size() == 1);
  CHECK(refs[0].hasTexCoordGen);
  CHECK(refs[0].generatedTransform.translationS == 0.5f);
}

TEST_CASE("X3D 4.0 material textures keep independent roles and the primary Appearance fallback") {
  using Slot = TextureRef::Slot;
  using Role = std::pair<const char *, Slot>;
  const std::vector<std::pair<const char *, std::vector<Role>>> models{
      {"Material", {{"diffuseTexture", Slot::Diffuse}, {"emissiveTexture", Slot::Emissive},
                    {"normalTexture", Slot::Normal}, {"specularTexture", Slot::Specular},
                    {"occlusionTexture", Slot::Occlusion}, {"shininessTexture", Slot::Shininess},
                    {"ambientTexture", Slot::Ambient}}},
      {"PhysicalMaterial", {{"baseTexture", Slot::BaseColor}, {"normalTexture", Slot::Normal},
                            {"metallicRoughnessTexture", Slot::MetallicRoughness},
                            {"emissiveTexture", Slot::Emissive}, {"occlusionTexture", Slot::Occlusion}}},
      {"UnlitMaterial", {{"emissiveTexture", Slot::Emissive}}},
  };
  for (const auto &unboundPair : models) {
    // Not a structured binding: CAPTURE and lambdas capture these (clang 14).
    const auto &kind = std::get<0>(unboundPair);
    const auto &roles = std::get<1>(unboundPair);
    CAPTURE(kind);
    std::string body = "<" + std::string(kind) + " DEF='Material' transparency='0.375'";
    if (kind == std::string_view("Material"))
      body += " diffuseColor='0.125 0.25 0.5' specularColor='0.5 0.25 0.125'"
              " emissiveColor='0.25 0.5 0.125' ambientIntensity='0.25' shininess='0.75'";
    else if (kind == std::string_view("PhysicalMaterial"))
      body += " metallic='0.25' roughness='0.75'";
    else
      body += " emissiveColor='0.25 0.5 0.125'";
    body += ">";
    for (std::size_t i = 0; i < roles.size(); ++i)
      body += "<PixelTexture DEF='Texture" + std::to_string(i) + "' containerField='" +
              roles[i].first + "' image='1 1 1 " + std::to_string(i + 1) + "'/>";
    body += "</" + std::string(kind) + ">";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(
        "<X3D version='4.0' profile='Full'><Scene><Shape><Appearance>" + body +
        "<PixelTexture DEF='Fallback' image='1 1 1 255'/></Appearance>"
        "<IndexedFaceSet coordIndex='0 1 2 -1'>"
        "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
        "<ColorRGBA color='0 1 0 0.25  1 0 0 0.5  0 0 1 0.75'/>"
        "</IndexedFaceSet></Shape></Scene></X3D>"));
    const auto initial = session->fullSnapshot();
    REQUIRE(initial.added.size() == 1);
    auto id = initial.added.front();
    const auto material = session->scene().resolve("Material");
    REQUIRE(material);
    const auto &item = session->extractor().item(id);
    CHECK(item.mesh->colorsHaveAlpha);
    REQUIRE(item.mesh->colors.size() == 3);
    CHECK(item.mesh->colors.front() == SFColorRGBA{0, 1, 0, 0.25f});
    CHECK(item.material.transparency == 0.375f);
    REQUIRE(item.material.textures.size() == roles.size());
    if (kind == std::string_view("Material")) {
      CHECK(item.material.model == MaterialModel::Phong);
      CHECK(item.material.phong.diffuse == SFColor{0.125f, 0.25f, 0.5f});
      CHECK(item.material.phong.specular == SFColor{0.5f, 0.25f, 0.125f});
      CHECK(item.material.emissive == SFColor{0.25f, 0.5f, 0.125f});
      CHECK(item.material.phong.ambientIntensity == 0.25f);
      CHECK(item.material.phong.shininess == 0.75f);
    } else if (kind == std::string_view("PhysicalMaterial")) {
      CHECK(item.material.model == MaterialModel::Physical);
      CHECK(item.material.physical.metallic == 0.25f);
      CHECK(item.material.physical.roughness == 0.75f);
    } else {
      CHECK(item.material.model == MaterialModel::Unlit);
      CHECK(item.material.emissive == SFColor{0.25f, 0.5f, 0.125f});
    }
    for (std::size_t i = 0; i < roles.size(); ++i) {
      // Not a structured binding: lambdas below capture these (clang 14).
      const auto &field = roles[i].first;
      const auto &slot = roles[i].second;
      const auto &refs = session->extractor().item(id).material.textures;
      const auto bySlot = [slot](const TextureRef &ref) { return ref.slot == slot; };
      const auto original = std::ranges::find_if(refs, bySlot);
      REQUIRE(original != refs.end());
      CHECK(original->inlinePixels.data == std::vector<unsigned char>{static_cast<unsigned char>(i + 1)});

      const auto replacement = session->scene().resolve("Fallback");
      REQUIRE(session->context().writeField(material.get(), field, SFNode{replacement}) == FieldWriteResult::Ok);
      session->tick(static_cast<double>(i + 1));
      const auto delta = session->delta();
      if (!delta.added.empty()) {
        CHECK(delta.removed == std::vector<RenderItemId>{id});
        REQUIRE(delta.added.size() == 1);
        id = delta.added.front();
      } else {
        CHECK(delta.updatedMaterial == std::vector<RenderItemId>{id});
      }
      const auto &edited = session->extractor().item(id).material;
      const auto current = std::ranges::find_if(edited.textures, bySlot);
      REQUIRE(current != edited.textures.end());
      CHECK(current->sourceNode.lock() == replacement);
      if (edited.model == MaterialModel::Physical) {
        CHECK(edited.physical.metallic == 0.25f);
        CHECK(edited.physical.roughness == 0.75f);
      }
    }
    REQUIRE(session->context().writeField(material.get(), roles.front().first, SFNode{}) == FieldWriteResult::Ok);
    session->tick(static_cast<double>(roles.size() + 1));
    const auto changed = session->delta();
    if (!changed.added.empty()) {
      REQUIRE(changed.added.size() == 1);
      id = changed.added.front();
    }
    const auto &fallback = session->extractor().item(id).material.textures;
    CHECK(std::ranges::any_of(fallback, [&](const TextureRef &ref) {
      return ref.appearanceTexture && ref.sourceNode.lock() == session->scene().resolve("Fallback");
    }));
  }
}

TEST_CASE("Normal-map inputs preserve mirrored UVs and follow shape, light and view edits") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile="Full" version="4.0"><Scene>
      <Viewpoint DEF="View" position="2 3 7"/>
      <Transform DEF="Placement" translation="1 2 3" scale="2 3 1"
                 rotation="0 0 1 1.57079632679">
        <DirectionalLight direction="1 0 0"/>
        <Shape><Appearance>
          <PhysicalMaterial normalTextureMapping="normal">
            <PixelTexture containerField="normalTexture" image="1 1 3 0x80ffa0"/>
          </PhysicalMaterial>
          <TextureTransform DEF="Mirror" mapping="normal" scale="1 -1"/>
        </Appearance><IndexedFaceSet coordIndex="0 1 2 -1">
          <Coordinate point="0 0 0 1 0 0 0 1 0"/>
          <Normal vector="0 0 1 0 0 1 0 0 1"/>
          <TextureCoordinate mapping="normal" point="0 0 1 0 0 1"/>
        </IndexedFaceSet></Shape>
      </Transform>
    </Scene></X3D>
  )"));
  const auto initial = session->fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  auto &ex = session->extractor();
  const auto check = [&](RenderItemId id, bool mirrored, SFVec3f eye, SFVec3f direction) {
    const auto &item = ex.item(id);
    REQUIRE(item.mesh->positions.size() == 3);
    REQUIRE(item.mesh->normals.size() == 3);
    REQUIRE(item.material.textures.size() == 1);
    const auto &ref = item.material.textures.front();
    CHECK(ref.slot == TextureRef::Slot::Normal);
    const auto &uv = item.mesh->texcoordSets.at(ref.channel);
    REQUIRE(uv.size() == 3);
    CHECK(uv == std::vector<SFVec2f>{{0, 0}, {1, 0}, {0, mirrored ? -1.0f : 1.0f}});
    const auto light = ex.lightFrame();
    REQUIRE(light->lightsOf(id).size() == 1);
    const auto actual = light->lights[light->lightsOf(id).front()].worldDirection;
    CHECK(vec3::length(vec3::sub(actual, direction)) == doctest::Approx(0).epsilon(1e-6));
    CHECK(vec3::length(ex.camera().viewMatrix.transformPoint(eye)) == doctest::Approx(0).epsilon(1e-6));
    const auto tangent = item.worldTransform.transformDirection({1, 0, 0});
    CHECK(vec3::length(vec3::sub(tangent, vec3::scale(direction, 2))) ==
          doctest::Approx(0).epsilon(1e-6));
    CHECK(item.mesh->normals.front() == SFVec3f{0, 0, 1});
  };
  const auto id = initial.added.front();
  check(id, true, {2, 3, 7}, {0, 1, 0});
  auto &ctx = session->context();
  ctx.postEvent(session->scene().resolve("Mirror").get(), "scale", SFVec2f{1, 1});
  ctx.postEvent(session->scene().resolve("View").get(), "position", SFVec3f{4, 3, 7});
  ctx.postEvent(session->scene().resolve("Placement").get(), "rotation", SFRotation{0, 0, 1, 0});
  session->tick(1);
  const auto changed = session->delta();
  CHECK(changed.cameraChanged);
  CHECK(changed.lightsChanged);
  CHECK(changed.updatedGeometry == std::vector<RenderItemId>{id});
  check(id, false, {4, 3, 7}, {1, 0, 0});
}

TEST_CASE("Normal-map texture data reaches the render feed as the PixelTexture RGB bytes verbatim") {
  // §12.3.4/prose/6-8: the normal direction is computed from the texture's RGB
  // sample, so the render feed must carry the PixelTexture's linear RGB bytes
  // unchanged (§5.3.6/prose/2-3: three-component pixels are red, green, blue).
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile="Full" version="4.0"><Scene>
      <Shape><Appearance>
        <PhysicalMaterial normalScale="2">
          <PixelTexture containerField="normalTexture" image="2 1 3 0x80ffa0 0x40"/>
        </PhysicalMaterial>
      </Appearance><IndexedFaceSet coordIndex="0 1 2 -1">
        <Coordinate point="0 0 0 1 0 0 0 1 0"/>
        <TextureCoordinate point="0 0 1 0 0 1"/>
      </IndexedFaceSet></Shape>
    </Scene></X3D>
  )"));
  const auto initial = session->fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  const auto &item = session->extractor().item(initial.added.front());
  REQUIRE(item.material.textures.size() == 1);
  const auto &ref = item.material.textures.front();
  CHECK(ref.slot == TextureRef::Slot::Normal);
  CHECK(ref.source == TextureRef::Source::Inline);
  // The RGB payload is verbatim: width, height, component count and bytes.
  CHECK(ref.inlinePixels.width == 2);
  CHECK(ref.inlinePixels.height == 1);
  CHECK(ref.inlinePixels.numComponents == 3);
  CHECK(ref.inlinePixels.data == std::vector<unsigned char>{0x80, 0xff, 0xa0, 0x00, 0x00, 0x40});
  // normalScale is a separate scalar and does not alter the texture data.
  CHECK(item.material.normalScale == doctest::Approx(2.0f));
}
