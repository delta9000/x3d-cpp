#include "RenderItem.hpp"
#include "TextureResolver.hpp"

#include "doctest/doctest.h"
#include <cmath>
#include <type_traits>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;

static bool feq(float a, float b) { return std::fabs(a - b) < 1e-6f; }

TEST_CASE("render item: POD contracts") {
  // Two distinct fake node identities (never dereferenced — pointer identity
  // only). reinterpret_cast of integer literals keeps this a pure compile/POD
  // test with no dependency on the generated node graph.
  const X3DNode *nA = reinterpret_cast<const X3DNode *>(0x1000);
  const X3DNode *nB = reinterpret_cast<const X3DNode *>(0x2000);

  SUBCASE("PathKey equality and hash") {
    // PathKey: full-vector equality, bucket-only hash
    PathKey p1{nA, nB};
    PathKey p2{nA, nB};
    PathKey p3{nB, nA}; // different order => different placement.
    PathKeyEqual eq;
    PathKeyHash hash;
    CHECK((eq(p1, p2)));     // same chain => equal identity.
    CHECK((!eq(p1, p3)));    // reordered chain => distinct identity.
    (void)hash(p1);         // hash is a usable bucket key.
    CHECK((hash(p1) == hash(p2))); // equal keys must share a bucket.
  }
  SUBCASE("RenderItemId is a 32-bit handle") {
    // RenderItemId handle
    static_assert(std::is_same_v<RenderItemId, std::uint32_t>);
  }
  SUBCASE("GeomId content identity") {
    // GeomId: content identity
    GeomId g1{nA, 0};
    GeomId g2{nA, 0};
    GeomId g3{nA, 1}; // bumped contentVersion => different content.
    CHECK((g1 == g2));
    CHECK((g1 != g3));
    GeomIdHash gh;
    CHECK((gh(g1) == gh(g2)));
  }
  SUBCASE("MeshData and TextureRef pixel states") {
    // MeshData
    MeshData mesh;
    // isGlyphMesh defaults false for all non-text geometry.
    CHECK((mesh.isGlyphMesh == false));

    TextureRef tex;

    // resolvedPixels defaults to Failed (= PoC white-fallback contract).
    CHECK((tex.resolvedPixels.failed()));
    CHECK((!tex.resolvedPixels.ready()));
    CHECK((!tex.resolvedPixels.pending()));

    // extractor threads a Ready result onto the field after resolver call.
    TexturePixels px;
    px.width  = 2;
    px.height = 2;
    px.rgba.assign(2 * 2 * 4, 0xFF); // solid white RGBA8
    tex.resolvedPixels = TexturePixelResult::makeReady(px);
    CHECK((tex.resolvedPixels.ready()));
    CHECK((tex.resolvedPixels.pixels->width  == 2));
    CHECK((tex.resolvedPixels.pixels->height == 2));
    CHECK((tex.resolvedPixels.pixels->rgba.size() == 16));

    // Pending state is valid (atlas not yet uploaded; retry next frame).
    TextureRef pendingTex;
    pendingTex.resolvedPixels = TexturePixelResult::makePending();
    CHECK((pendingTex.resolvedPixels.pending()));
  }
  SUBCASE("MaterialDesc alpha is 1 - transparency") {
    // MaterialDesc + toRGBA documented alpha = 1 - transparency
    MaterialDesc mat;
    CHECK((mat.model == MaterialModel::Phong));
    CHECK((feq(mat.toRGBA().a, 1.0f))); // default transparency=0 => alpha=1.
    mat.transparency = 0.25f;
    CHECK((feq(mat.toRGBA().a, 0.75f)));
  }
  SUBCASE("CameraDesc default field of view") {
    // CameraDesc: default min-dimension field of view
    CameraDesc cam;
    CHECK((feq(cam.fieldOfView, 0.7854f))); // X3D default min-dimension FOV.
  }
}

TEST_CASE("render item: texture channels clamp to the mesh's coordinate sets (§18.4.3)") {
  MeshData mesh;
  mesh.positions.resize(3);
  CHECK(texcoordSetCount(mesh) == 0);
  mesh.texcoords.resize(3);
  CHECK(texcoordSetCount(mesh) == 1);
  mesh.isGlyphMesh = true; // atlas coordinates are not a set
  CHECK(texcoordSetCount(mesh) == 0);
  mesh.isGlyphMesh = false;
  mesh.texcoordSets.assign(3, std::vector<SFVec2f>(3));
  mesh.texcoordSets[2].resize(1); // not one coordinate per position
  CHECK(texcoordSetCount(mesh) == 2);

  MaterialDesc material;
  TextureRef multi;
  multi.source = TextureRef::Source::Multi;
  multi.multiStages.resize(3);
  for (int i = 0; i < 3; ++i) multi.multiStages[i].channel = i;
  material.textures.push_back(multi);
  material.backMaterial = std::make_unique<MaterialDesc>();
  material.backMaterial->textures.emplace_back().channel = 5;

  clampTextureChannels(material, texcoordSetCount(mesh));
  CHECK(material.textures[0].multiStages[0].channel == 0);
  CHECK(material.textures[0].multiStages[1].channel == 1);
  CHECK(material.textures[0].multiStages[2].channel == 1);
  CHECK(material.backMaterial->textures[0].channel == 1);

  clampTextureChannels(material, 0); // no sets: every texture names set 0
  CHECK(material.textures[0].multiStages[1].channel == 0);
}

TEST_CASE("render item: GLSL uniform form of a shader field type (Annex I Table I.3)") {
  using T = X3DFieldType;
  CHECK(uniformFieldType(T::SFFloat) == T::SFFloat);
  CHECK(uniformFieldType(T::SFTime) == T::SFFloat);
  CHECK(uniformFieldType(T::MFDouble) == T::MFFloat);
  CHECK(uniformFieldType(T::SFVec3d) == T::SFVec3f);
  CHECK(uniformFieldType(T::SFRotation) == T::SFVec4f);
  CHECK(uniformFieldType(T::MFRotation) == T::MFVec4f);
  CHECK(uniformFieldType(T::SFMatrix4d) == T::SFMatrix4f);
  CHECK(uniformFieldType(T::SFImage) == T::MFInt32);
  CHECK(uniformFieldType(T::MFImage) == T::MFInt32);
  CHECK(uniformFieldType(T::SFColorRGBA) == T::SFColorRGBA);
  CHECK(uniformFieldType(T::SFString) == T::SFString);
  CHECK_FALSE(uniformFieldType(T::MFString));
  CHECK_FALSE(uniformFieldType(T::SFNode));
  CHECK_FALSE(uniformFieldType(T::MFNode));
}
