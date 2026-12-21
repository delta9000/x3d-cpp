// material_system_test.cpp —   acceptance: extract/MaterialSystem.hpp.
//
// Builds real generated Appearance/Material nodes and asserts materialOf()
// resolves them to the right MaterialDesc for the spec cases:
//   * Material diffuse + transparency (default toRGBA().a == 1.0).
//   * PhysicalMaterial baseColor / metallic / roughness.
//   * null material under a present Appearance => Phong 0.8 grey.
//   * null Appearance entirely => Unlit white.
// Plus texturesOf: Appearance.texture against the material's own slots (12.2.5),
// PixelTexture->Inline, MultiTexture channel expansion.
#include "MaterialSystem.hpp"
#include "TextureExtract.hpp"

#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::nodes;
using x3d::test::setF;

static bool feq(float a, float b) { return std::fabs(a - b) < 1e-5f; }

TEST_CASE("FillProperties descriptor defaults, authored fields, and copies") {
  auto app = createX3DNode("Appearance");
  MaterialDesc absent = materialOf(app.get());
  CHECK(absent.fill.filled);
  CHECK_FALSE(absent.fill.hatched);
  auto fp = createX3DNode("FillProperties");
  setF(app, "fillProperties", std::any(std::shared_ptr<X3DNode>(fp)));
  MaterialDesc present = materialOf(app.get());
  CHECK(present.fill.filled);
  CHECK(present.fill.hatched);
  CHECK(present.fill.hatchStyle == 1);
  setF(fp, "filled", std::any(SFBool{false}));
  setF(fp, "hatched", std::any(SFBool{false}));
  setF(fp, "hatchColor", std::any(SFColor{0.2f, 0.4f, 0.6f}));
  setF(fp, "hatchStyle", std::any(SFInt32{6}));
  MaterialDesc authored = materialOf(app.get());
  CHECK_FALSE(authored.fill.filled);
  CHECK_FALSE(authored.fill.hatched);
  CHECK(authored.fill.hatchColor.g == doctest::Approx(0.4f));
  CHECK(authored.fill.hatchStyle == 6);
  MaterialDesc copied(authored);
  MaterialDesc assigned;
  assigned = authored;
  CHECK_FALSE(copied.fill.filled);
  CHECK(copied.fill.hatchStyle == 6);
  CHECK_FALSE(assigned.fill.hatched);
  CHECK(assigned.fill.hatchColor.b == doctest::Approx(0.6f));
}

TEST_CASE("ImageTexture load FALSE suppresses URL fetch") {
  auto image = createX3DNode("ImageTexture");
  setF(image, "url", std::any(MFString{"deferred.png"}));
  setF(image, "load", std::any(SFBool{false}));
  auto ref = matsys::refOf(image, TextureRef::Slot::BaseColor);
  int requests = 0;
  std::vector<TextureRef> refs{ref};
  resolveTextureRefs(refs, [&](const std::string &) {
    ++requests;
    return TexturePixelResult::makeFailed();
  });
  CHECK(requests == 0);
}

TEST_CASE("MultiTexture stages preserve blend controls") {
  auto multi = createX3DNode("MultiTexture");
  std::vector<std::shared_ptr<X3DNode>> images;
  for (int i = 0; i < 3; ++i) {
    auto image = createX3DNode("ImageTexture");
    setF(image, "url", std::any(MFString{"stage" + std::to_string(i) + ".png"}));
    images.push_back(image);
  }
  setF(multi, "texture", std::any(images));
  setF(multi, "mode", std::any(MFString{"ADD", "REPLACE"}));
  setF(multi, "source", std::any(MFString{"DIFFUSE", "FACTOR"}));
  setF(multi, "function", std::any(MFString{"COMPLEMENT"}));
  setF(multi, "color", std::any(SFColor{0.2f, 0.4f, 0.6f}));
  setF(multi, "alpha", std::any(0.25f));
  const TextureRef ref = matsys::refOf(multi, TextureRef::Slot::BaseColor);
  REQUIRE(ref.source == TextureRef::Source::Multi);
  REQUIRE(ref.multiStages.size() == 3);
  CHECK(ref.multiStages[0].multiMode == "ADD");
  CHECK(ref.multiStages[1].multiMode == "REPLACE");
  CHECK(ref.multiStages[2].multiMode == "MODULATE");
  CHECK(ref.multiStages[0].multiSource == "DIFFUSE");
  CHECK(ref.multiStages[1].multiSource == "FACTOR");
  CHECK(ref.multiStages[2].multiSource.empty());
  CHECK(ref.multiStages[0].multiFunction == "COMPLEMENT");
  CHECK(ref.multiStages[1].multiFunction.empty());
  CHECK(ref.multiStages[0].multiColor.r == doctest::Approx(0.2f));
  CHECK(ref.multiStages[0].multiAlpha == doctest::Approx(0.25f));
  std::vector<TextureRef> stages{ref};
  int calls = 0;
  resolveTextureRefs(stages, [&](const std::string &) {
    ++calls;
    return TexturePixelResult::makeFailed();
  });
  CHECK(calls == 3);
}

TEST_CASE("material system: no Appearance is unlit white") {
  MaterialDesc m = materialOf(nullptr);
  CHECK((m.model == MaterialModel::Unlit));
  CHECK((feq(m.toRGBA().r, 1.0f) && feq(m.toRGBA().g, 1.0f) &&
         feq(m.toRGBA().b, 1.0f)));
  CHECK((feq(m.emissive.r, 1.0f)));
  CHECK((feq(m.toRGBA().a, 1.0f)));
}

// present Appearance, null material => Unlit white (§12.4.2,
// §12.2.5 rule 4: equivalent to a default UnlitMaterial, lighting off)
TEST_CASE("material system: an Appearance with no material is unlit white") {
  auto app = createX3DNode("Appearance");
  MaterialDesc m = materialOf(app.get());
  CHECK((m.model == MaterialModel::Unlit));
  CHECK((feq(m.toRGBA().r, 1.0f) && feq(m.toRGBA().g, 1.0f) &&
         feq(m.toRGBA().b, 1.0f)));
  CHECK((feq(m.emissive.r, 1.0f) && feq(m.emissive.g, 1.0f) &&
         feq(m.emissive.b, 1.0f)));
}

TEST_CASE("material system: with no material, Appearance.texture is the emissive texture") {
  auto tex = createX3DNode("ImageTexture");
  setF(tex, "url", std::any(MFString{"u.png"}));
  auto app = createX3DNode("Appearance");
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));
  MaterialDesc m = materialOf(app.get());
  CHECK((m.model == MaterialModel::Unlit));
  CHECK((m.textures.size() == 1 &&
         m.textures[0].slot == TextureRef::Slot::Emissive));
}

TEST_CASE("material system: Material diffuse and transparency") {
  auto mat = createX3DNode("Material");
  setF(mat, "diffuseColor", std::any(SFColor{0.2f, 0.4f, 0.6f}));
  setF(mat, "transparency", std::any(0.25f));
  setF(mat, "emissiveColor", std::any(SFColor{0.1f, 0.0f, 0.0f}));
  setF(mat, "specularColor", std::any(SFColor{0.5f, 0.5f, 0.5f}));
  setF(mat, "shininess", std::any(0.6f));
  setF(mat, "ambientIntensity", std::any(0.3f));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((m.model == MaterialModel::Phong));
  CHECK((feq(m.phong.diffuse.r, 0.2f) && feq(m.phong.diffuse.g, 0.4f) &&
         feq(m.phong.diffuse.b, 0.6f)));
  CHECK((feq(m.transparency, 0.25f)));
  CHECK((feq(m.toRGBA().a, 0.75f))); // alpha = 1 - transparency.
  CHECK((feq(m.emissive.r, 0.1f)));
  CHECK((feq(m.phong.specular.r, 0.5f)));
  CHECK((feq(m.phong.shininess, 0.6f)));
  CHECK((feq(m.phong.ambientIntensity, 0.3f)));
}

TEST_CASE("material system: a default Material is opaque") {
  auto mat = createX3DNode("Material");
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
  MaterialDesc m = materialOf(app.get());
  CHECK((feq(m.toRGBA().a, 1.0f)));
}

TEST_CASE("material system: PhysicalMaterial baseColor / metallic / roughness") {
  auto mat = createX3DNode("PhysicalMaterial");
  setF(mat, "baseColor", std::any(SFColor{0.1f, 0.2f, 0.3f}));
  setF(mat, "metallic", std::any(0.0f));
  setF(mat, "roughness", std::any(0.5f));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((m.model == MaterialModel::Physical));
  CHECK((feq(m.physical.baseColor.r, 0.1f) && feq(m.physical.baseColor.g, 0.2f) &&
         feq(m.physical.baseColor.b, 0.3f)));
  CHECK((feq(m.physical.metallic, 0.0f)));
  CHECK((feq(m.physical.roughness, 0.5f)));
  CHECK((feq(m.toRGBA().a, 1.0f))); // default transparency 0.
}

TEST_CASE("material system: UnlitMaterial: emissive is the surface color") {
  auto mat = createX3DNode("UnlitMaterial");
  setF(mat, "emissiveColor", std::any(SFColor{0.9f, 0.1f, 0.2f}));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
  MaterialDesc m = materialOf(app.get());
  CHECK((m.model == MaterialModel::Unlit));
  CHECK((feq(m.toRGBA().r, 0.9f) && feq(m.toRGBA().g, 0.1f) &&
         feq(m.toRGBA().b, 0.2f)));
  CHECK((feq(m.emissive.r, 0.9f)));
}

TEST_CASE("material system: texturesOf: material-slot precedence over legacy Appearance.texture") {
  // A Material with a diffuseTexture and a legacy Appearance.texture: the
  // material slot must win (D6) and the legacy texture must be ignored.
  auto diffuseTex = createX3DNode("ImageTexture");
  setF(diffuseTex, "url", std::any(MFString{"diffuse.png"}));
  auto legacyTex = createX3DNode("ImageTexture");
  setF(legacyTex, "url", std::any(MFString{"legacy.png"}));

  auto mat = createX3DNode("Material");
  setF(mat, "diffuseTexture", std::any(std::shared_ptr<X3DNode>(diffuseTex)));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(legacyTex)));

  auto texs = texturesOf(app.get());
  CHECK((texs.size() == 1));
  CHECK((texs[0].slot == TextureRef::Slot::Diffuse));
  CHECK((texs[0].source == TextureRef::Source::Url));
  CHECK((texs[0].url.size() == 1 && texs[0].url[0] == "diffuse.png"));
}

TEST_CASE("material system: texturesOf: legacy Appearance.texture used when no material slot") {
  auto legacyTex = createX3DNode("ImageTexture");
  setF(legacyTex, "url", std::any(MFString{"legacy.png"}));
  auto mat = createX3DNode("Material"); // no texture slots set.
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(legacyTex)));

  auto texs = texturesOf(app.get());
  CHECK((texs.size() == 1));
  CHECK((texs[0].slot == TextureRef::Slot::BaseColor));
  CHECK((texs[0].url.size() == 1 && texs[0].url[0] == "legacy.png"));
}

TEST_CASE("material system: texturesOf: Appearance.texture stands in for a NULL mixed texture") {
  // 12.2.5: Appearance.texture is used whenever the texture the lighting
  // equations mix into the colour is NULL: Material.diffuseTexture,
  // PhysicalMaterial.baseTexture, UnlitMaterial.emissiveTexture. Other slots
  // of the material do not displace it.
  struct Case {
    const char *material;
    const char *otherField;
    TextureRef::Slot otherSlot;
    const char *mixedField;
    TextureRef::Slot mixedSlot;
  };
  const Case cases[] = {
      {"Material", "emissiveTexture", TextureRef::Slot::Emissive, "diffuseTexture",
       TextureRef::Slot::Diffuse},
      {"PhysicalMaterial", "emissiveTexture", TextureRef::Slot::Emissive, "baseTexture",
       TextureRef::Slot::BaseColor},
      {"UnlitMaterial", "normalTexture", TextureRef::Slot::Normal, "emissiveTexture",
       TextureRef::Slot::Emissive},
  };
  for (const Case &c : cases) {
    CAPTURE(c.material);
    auto other = createX3DNode("ImageTexture");
    setF(other, "url", std::any(MFString{"other.png"}));
    auto shared = createX3DNode("ImageTexture");
    setF(shared, "url", std::any(MFString{"shared.png"}));
    auto mat = createX3DNode(c.material);
    setF(mat, c.otherField, std::any(std::shared_ptr<X3DNode>(other)));
    const std::string mapping = std::string(c.mixedField) + "Mapping";
    setF(mat, mapping.c_str(), std::any(SFString{"detail"}));
    auto app = createX3DNode("Appearance");
    setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
    setF(app, "texture", std::any(std::shared_ptr<X3DNode>(shared)));

    auto texs = texturesOf(app.get());
    REQUIRE(texs.size() == 2);
    CHECK((texs[0].slot == c.otherSlot));
    CHECK((texs[0].url[0] == "other.png"));
    CHECK((texs[1].slot == TextureRef::Slot::BaseColor));
    CHECK((texs[1].url[0] == "shared.png"));
    CHECK(texs[1].appearanceTexture);
    CHECK(texs[1].texCoordMapping.empty());

    // The material's own mixed texture displaces it.
    auto own = createX3DNode("ImageTexture");
    setF(own, "url", std::any(MFString{"own.png"}));
    setF(mat, c.mixedField, std::any(std::shared_ptr<X3DNode>(own)));
    texs = texturesOf(app.get());
    REQUIRE(texs.size() == 2);
    for (const TextureRef &r : texs)
      CHECK((r.url[0] != "shared.png"));
    bool hasMixed = false;
    for (const TextureRef &r : texs)
      hasMixed = hasMixed || (r.slot == c.mixedSlot && r.url[0] == "own.png" &&
                             !r.appearanceTexture && r.texCoordMapping == "detail");
    CHECK(hasMixed);

    // Empty URL disables the authored volume without exposing the fallback.
    auto disabled = createX3DNode("ImageTexture3D");
    setF(mat, c.mixedField, std::any(SFNode{disabled}));
    texs = texturesOf(app.get());
    REQUIRE(texs.size() == 1);
    CHECK(texs[0].slot == c.otherSlot);
    CHECK_FALSE(texs[0].appearanceTexture);
  }
}

TEST_CASE("material system: texturesOf: PixelTexture -> Inline (pixels verbatim)") {
  auto px = createX3DNode("PixelTexture");
  setF(px, "image",
       std::any(SFImage{2, 2, 3, std::vector<unsigned char>(12, 0xAB)}));
  auto app = createX3DNode("Appearance");
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(px)));

  auto texs = texturesOf(app.get());
  CHECK((texs.size() == 1));
  CHECK((texs[0].source == TextureRef::Source::Inline));
  CHECK((texs[0].inlinePixels.width == 2 && texs[0].inlinePixels.height == 2));
}

TEST_CASE("material system: texturesOf: MovieTexture -> Movie") {
  auto mv = createX3DNode("MovieTexture");
  setF(mv, "url", std::any(MFString{"clip.mp4"}));
  auto app = createX3DNode("Appearance");
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(mv)));
  auto texs = texturesOf(app.get());
  CHECK((texs.size() == 1));
  CHECK((texs[0].source == TextureRef::Source::Movie));
  CHECK((texs[0].url.size() == 1 && texs[0].url[0] == "clip.mp4"));
}

TEST_CASE("material system: texturesOf: MultiTexture -> one ref per channel") {
  auto t0 = createX3DNode("ImageTexture");
  setF(t0, "url", std::any(MFString{"layer0.png"}));
  auto t1 = createX3DNode("ImageTexture");
  setF(t1, "url", std::any(MFString{"layer1.png"}));
  auto multi = createX3DNode("MultiTexture");
  setF(multi, "texture",
       std::any(std::vector<std::shared_ptr<X3DNode>>{t0, t1}));
  auto app = createX3DNode("Appearance");
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(multi)));

  auto texs = texturesOf(app.get());
  CHECK((texs.size() == 2));
  CHECK((texs[0].channel == 0 && texs[1].channel == 1));
  CHECK((texs[0].url[0] == "layer0.png" && texs[1].url[0] == "layer1.png"));
}

TEST_CASE("material system: Phong Material extra texture slots and parameters") {
  auto sh = createX3DNode("ImageTexture"); setF(sh, "url", std::any(MFString{"shin.png"}));
  auto am = createX3DNode("ImageTexture"); setF(am, "url", std::any(MFString{"amb.png"}));
  auto mat = createX3DNode("Material");
  setF(mat, "shininessTexture", std::any(std::shared_ptr<X3DNode>(sh)));
  setF(mat, "ambientTexture", std::any(std::shared_ptr<X3DNode>(am)));
  setF(mat, "occlusionStrength", std::any(0.5f));
  setF(mat, "normalScale", std::any(2.0f));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
  MaterialDesc m = materialOf(app.get());
  CHECK((feq(m.phong.occlusionStrength, 0.5f)));
  CHECK((feq(m.normalScale, 2.0f)));
  bool hasShin = false, hasAmb = false;
  for (auto &t : m.textures) {
    if (t.slot == TextureRef::Slot::Shininess) hasShin = true;
    if (t.slot == TextureRef::Slot::Ambient) hasAmb = true;
  }
  CHECK((hasShin));
  CHECK((hasAmb));
}

TEST_CASE("material system: alphaMode / alphaCutoff read off the Appearance") {
  auto app = createX3DNode("Appearance");
  setF(app, "alphaCutoff", std::any(0.3f));
  // alphaMode is an SFEnum; set via its enum token through reflection.
  for (auto &f : app->fields())
    if (f.x3dName == "alphaMode" && f.setEnumString)
      f.setEnumString(*app, "BLEND");
  MaterialDesc m = materialOf(app.get());
  CHECK((m.alphaMode == AlphaMode::Blend));
  CHECK((feq(m.alphaCutoff, 0.3f)));
}

TEST_CASE("material system: alphaMode tokens, and which modes blend") {
  // 12.4.2: OPAQUE ignores alpha, MASK cuts out, BLEND mixes; AUTO (the
  // default) leaves the choice to the host, which blends a surface that
  // carries transparency.
  auto mat = createX3DNode("Material");
  setF(mat, "transparency", std::any(0.4f));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
  auto mode = [&](const char *token) {
    if (token)
      for (auto &f : app->fields())
        if (f.x3dName == "alphaMode" && f.setEnumString)
          f.setEnumString(*app, token);
    return materialOf(app.get());
  };
  MaterialDesc unset = mode(nullptr);
  CHECK((unset.alphaMode == AlphaMode::Auto));
  CHECK(unset.blended());
  MaterialDesc automatic = mode("AUTO");
  CHECK((automatic.alphaMode == AlphaMode::Auto));
  CHECK(automatic.blended());
  MaterialDesc opaque = mode("OPAQUE");
  CHECK((opaque.alphaMode == AlphaMode::Opaque));
  CHECK(!opaque.blended());
  MaterialDesc mask = mode("MASK");
  CHECK((mask.alphaMode == AlphaMode::Mask));
  CHECK(!mask.blended());
  MaterialDesc blend = mode("BLEND");
  CHECK((blend.alphaMode == AlphaMode::Blend));
  CHECK(blend.blended());

  // BLEND blends an opaque material too (its textures may carry alpha); AUTO
  // without transparency does not.
  setF(mat, "transparency", std::any(0.0f));
  CHECK(mode("BLEND").blended());
  CHECK(!mode("AUTO").blended());
  // AUTO blends when the final alpha can be below 1 (17.2.2): RGBA vertex
  // colours, or a colour texture whose alpha does (18.2.2).
  CHECK(mode("AUTO").blended(/*vertexAlpha=*/true));
  CHECK(!mode("OPAQUE").blended(/*vertexAlpha=*/true));
  auto pixels = [&](int components) {
    auto tex = createX3DNode("PixelTexture");
    SFImage image{1, 1, components, std::vector<unsigned char>(components, 128)};
    setF(tex, "image", std::any(image));
    setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));
    return mode("AUTO");
  };
  CHECK(!pixels(1).blended());
  CHECK(pixels(2).blended());
  CHECK(!pixels(3).blended());
  CHECK(pixels(4).blended());
  CHECK(pixels(4).alphaTexture());
  auto opaqueRgba = createX3DNode("PixelTexture");
  setF(opaqueRgba, "image", std::any(SFImage{1, 1, 4, {128, 128, 128, 255}}));
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(opaqueRgba)));
  CHECK(!mode("AUTO").blended());
  // A decoded URL image with an alpha channel, or of unstated components: any
  // pixel alpha below 255. A texture not yet decoded carries none.
  TextureRef url;
  url.source = TextureRef::Source::Url;
  CHECK(!MaterialDesc::carriesAlpha(url));
  TexturePixels decoded;
  decoded.width = decoded.height = 1;
  decoded.rgba = {255, 255, 255, 255};
  decoded.components = 2;
  url.resolvedPixels = TexturePixelResult::makeReady(TexturePixels(decoded));
  CHECK(!MaterialDesc::carriesAlpha(url));
  // A MultiTexture mode or a translucent border can still lower the alpha of
  // an opaque image with an alpha channel.
  TextureRef stage = url;
  stage.multiStage = true;
  CHECK(MaterialDesc::carriesAlpha(stage));
  TextureRef bordered = url;
  bordered.extSampler.boundaryModeS = BoundaryMode::ClampToBoundary;
  CHECK(MaterialDesc::carriesAlpha(bordered));
  bordered.extSampler.borderColor.a = 1.0f;
  CHECK(!MaterialDesc::carriesAlpha(bordered));
  decoded.components = 0;
  url.resolvedPixels = TexturePixelResult::makeReady(TexturePixels(decoded));
  CHECK(!MaterialDesc::carriesAlpha(url));
  decoded.rgba[3] = 10;
  url.resolvedPixels = TexturePixelResult::makeReady(TexturePixels(decoded));
  CHECK(MaterialDesc::carriesAlpha(url));
  decoded.components = 4;
  url.resolvedPixels = TexturePixelResult::makeReady(std::make_shared<const TexturePixels>(decoded));
  CHECK(MaterialDesc::carriesAlpha(url));
  decoded.components = 3;
  url.resolvedPixels = TexturePixelResult::makeReady(TexturePixels(decoded));
  CHECK(!MaterialDesc::carriesAlpha(url));
  // A normal map's alpha does not reach the final alpha.
  MaterialDesc normalOnly;
  TextureRef normal = url;
  normal.slot = TextureRef::Slot::Normal;
  normalOnly.textures.push_back(normal);
  CHECK(!normalOnly.blended());
}

TEST_CASE("material system: a backMaterial shares the Appearance's alpha fields") {
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(createX3DNode("Material"))));
  setF(app, "backMaterial", std::any(std::shared_ptr<X3DNode>(createX3DNode("Material"))));
  setF(app, "alphaCutoff", std::any(0.3f));
  for (auto &f : app->fields())
    if (f.x3dName == "alphaMode" && f.setEnumString)
      f.setEnumString(*app, "MASK");
  MaterialDesc m = materialOf(app.get());
  REQUIRE(m.backMaterial != nullptr);
  CHECK((m.backMaterial->alphaMode == AlphaMode::Mask));
  CHECK((feq(m.backMaterial->alphaCutoff, 0.3f)));
}

TEST_CASE("material system: discriminated-union invariant: Phong model ignores physical block") {
  auto mat = createX3DNode("Material");
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
  MaterialDesc m = materialOf(app.get());
  CHECK((m.model == MaterialModel::Phong));
  CHECK((feq(m.physical.metallic, 1.0f)));  // default, but meaningless for Phong
  CHECK((feq(m.phong.shininess, 0.2f)));    // the field that actually matters
}

TEST_CASE("material system: Appearance.backMaterial") {
  auto frontMat = createX3DNode("Material");
  setF(frontMat, "diffuseColor", std::any(SFColor{0.2f, 0.4f, 0.6f}));
  auto backMat = createX3DNode("Material");
  setF(backMat, "diffuseColor", std::any(SFColor{0.6f, 0.4f, 0.2f}));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(frontMat)));
  setF(app, "backMaterial", std::any(std::shared_ptr<X3DNode>(backMat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((m.backMaterial != nullptr));
  CHECK((m.doubleSided == true));
  // 12.2.3: each side keeps its own numeric values.
  CHECK((m.model == MaterialModel::Phong));
  CHECK((feq(m.phong.diffuse.r, 0.2f)));
  CHECK((feq(m.phong.diffuse.b, 0.6f)));
  CHECK((m.backMaterial->model == MaterialModel::Phong));
  CHECK((feq(m.backMaterial->phong.diffuse.r, 0.6f)));
  CHECK((feq(m.backMaterial->phong.diffuse.b, 0.2f)));
}

TEST_CASE("material system: TwoSidedMaterial back-face fields (12.4.7)") {
  auto tsm = createX3DNode("TwoSidedMaterial");
  setF(tsm, "diffuseColor", std::any(SFColor{0.1f, 0.2f, 0.3f}));
  setF(tsm, "backAmbientIntensity", std::any(SFFloat{0.7f}));
  setF(tsm, "backDiffuseColor", std::any(SFColor{0.9f, 0.1f, 0.2f}));
  setF(tsm, "backEmissiveColor", std::any(SFColor{0.3f, 0.0f, 0.0f}));
  setF(tsm, "backShininess", std::any(SFFloat{0.6f}));
  setF(tsm, "backSpecularColor", std::any(SFColor{0.4f, 0.5f, 0.6f}));
  setF(tsm, "backTransparency", std::any(SFFloat{0.25f}));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(tsm)));

  // separateBackColor FALSE (default): both sides lit, front colours both.
  MaterialDesc same = materialOf(app.get());
  CHECK(same.doubleSided);
  CHECK(same.backMaterial == nullptr);
  CHECK(feq(same.phong.diffuse.b, 0.3f));

  setF(tsm, "separateBackColor", std::any(SFBool{true}));
  MaterialDesc m = materialOf(app.get());
  CHECK(m.doubleSided);
  REQUIRE(m.backMaterial != nullptr);
  CHECK(m.backMaterialConstraintMet);
  const MaterialDesc &b = *m.backMaterial;
  CHECK(b.model == MaterialModel::Phong);
  CHECK(feq(b.phong.ambientIntensity, 0.7f));
  CHECK(feq(b.phong.diffuse.r, 0.9f));
  CHECK(feq(b.emissive.r, 0.3f));
  CHECK(feq(b.phong.shininess, 0.6f));
  CHECK(feq(b.phong.specular.g, 0.5f));
  CHECK(feq(b.transparency, 0.25f));
  CHECK(feq(m.phong.diffuse.r, 0.1f)); // the front keeps the front fields
}

TEST_CASE("material system: matching front and back materials meet the constraint") {
  auto frontMat = createX3DNode("Material");
  setF(frontMat, "diffuseColor", std::any(SFColor{0.3f, 0.3f, 0.3f}));
  auto backMat = createX3DNode("Material");
  setF(backMat, "diffuseColor", std::any(SFColor{0.5f, 0.5f, 0.5f}));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(frontMat)));
  setF(app, "backMaterial", std::any(std::shared_ptr<X3DNode>(backMat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((m.backMaterial != nullptr));
  CHECK((m.backMaterialConstraintMet == true));
}

// backMaterialConstraintMet: mismatched model (front=Phong,
// back=PhysicalMaterial) => constraint not met (false)
TEST_CASE("material system: mismatched front and back models fail the constraint") {
  auto frontMat = createX3DNode("Material");
  setF(frontMat, "diffuseColor", std::any(SFColor{0.3f, 0.3f, 0.3f}));
  auto backMat = createX3DNode("PhysicalMaterial");
  setF(backMat, "baseColor", std::any(SFColor{0.5f, 0.5f, 0.5f}));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(frontMat)));
  setF(app, "backMaterial", std::any(std::shared_ptr<X3DNode>(backMat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((m.backMaterial != nullptr));
  CHECK((m.backMaterialConstraintMet == false));
}

TEST_CASE("material system: back materials require identical texture references and mappings") {
  auto frontTex = createX3DNode("ImageTexture");
  auto backTex = createX3DNode("ImageTexture");
  auto frontMat = createX3DNode("Material");
  setF(frontMat, "diffuseTexture", std::any(std::shared_ptr<X3DNode>(frontTex)));
  auto backMat = createX3DNode("Material");
  setF(backMat, "diffuseTexture", std::any(std::shared_ptr<X3DNode>(backTex)));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(frontMat)));
  setF(app, "backMaterial", std::any(std::shared_ptr<X3DNode>(backMat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((m.backMaterial != nullptr));
  CHECK((m.backMaterial->textures.size() == 1));
  CHECK((m.backMaterial->textures[0].slot == TextureRef::Slot::Diffuse));
  CHECK_FALSE(m.backMaterialConstraintMet);

  // Sharing the actual texture node is equivalent to DEF/USE.
  setF(backMat, "diffuseTexture", std::any(std::shared_ptr<X3DNode>(frontTex)));
  CHECK(materialOf(app.get()).backMaterialConstraintMet);
  setF(backMat, "diffuseTextureMapping", std::any(SFString{"other"}));
  CHECK_FALSE(materialOf(app.get()).backMaterialConstraintMet);
}

// front has a texture, back has none => slot set differs => not
// met even though the model type matches.
TEST_CASE("material system: differing texture slots fail the constraint") {
  auto frontTex = createX3DNode("ImageTexture");
  auto frontMat = createX3DNode("Material");
  setF(frontMat, "diffuseTexture", std::any(std::shared_ptr<X3DNode>(frontTex)));
  auto backMat = createX3DNode("Material"); // no texture.
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(frontMat)));
  setF(app, "backMaterial", std::any(std::shared_ptr<X3DNode>(backMat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((m.backMaterial != nullptr));
  CHECK((m.backMaterial->textures.empty()));
  CHECK((m.backMaterialConstraintMet == false));
}

TEST_CASE("material system: a valid back material shares the Appearance texture fallback") {
  auto front = createX3DNode("PhysicalMaterial");
  auto back = createX3DNode("PhysicalMaterial");
  auto texture = createX3DNode("PixelTexture");
  auto appearance = createX3DNode("Appearance");
  setF(appearance, "material", std::any(SFNode{front}));
  setF(appearance, "backMaterial", std::any(SFNode{back}));
  setF(appearance, "texture", std::any(SFNode{texture}));
  const auto m = materialOf(appearance.get());
  CHECK(m.backMaterialConstraintMet);
  REQUIRE(m.backMaterial);
  REQUIRE(m.textures.size() == 1);
  REQUIRE(m.backMaterial->textures.size() == 1);
  CHECK(m.backMaterial->textures.front().sourceNode.lock() == texture);
  CHECK(m.backMaterial->textures.front().appearanceTexture);
}

TEST_CASE("material system: no backMaterial meets the constraint") {
  auto frontMat = createX3DNode("Material");
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(frontMat)));

  MaterialDesc m = materialOf(app.get());
  CHECK((m.backMaterial == nullptr));
  CHECK((m.backMaterialConstraintMet == true));
}
