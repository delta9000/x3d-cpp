#include "MaterialSystem.hpp"
#include "RuntimeSession.hpp"
#include "X3DParse.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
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
            matrix='1 0 0 0.5  0 1 0 0  0 0 1 0  0 0 0 1'/>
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
