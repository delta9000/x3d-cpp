// End-to-end texture extraction.
//
// Covers the new TextureExtract.hpp seam that closes textures end-to-end:
//   1. authored TextureCoordinate is extracted onto MeshData.texcoords
//      (texCoordIndex / coordIndex fallback per §13.3.6) — confirmed via the
//      existing MeshBuilder path (authored coords WIN over default §13 coords).
//      MultiTextureCoordinate and TextureCoordinate3D/4D are normalized onto the
//      current MeshData.texcoords (s,t) seam by taking the first usable channel
//      and first two coordinates.
//   2. TextureTransform (center/rotation/scale/translation, §18.4.10) is baked
//      into the mesh texcoords by bakeTextureCoordinates().
//   3. planTextureCoordinateBake() reads the authored TextureTransform node
//      from Appearance.textureTransform.
//   4. ExtendedSampler / TextureProperties boundary+filter modes are surfaced on
//      TextureRef::extSampler (§18.4.9), and repeatS/T derive a BoundaryMode when
//      no TextureProperties is present (§18.2.3).
//   5. TextureCoordinateGenerator on a geometry's texCoord slot surfaces a
//      TexCoordGenDesc descriptor (mode + parameter, §18.4.8).
//   6. resolveTextureRefs() threads a consumer TextureResolver onto each
//      TextureRef::resolvedPixels (Url goes through the resolver; Inline does not).
#include "GeoFrame.hpp"
#include "MaterialSystem.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "TextureExtract.hpp"
#include "Texture3D.hpp"

#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/X3DSingleTextureNode.hpp"
#include "x3d/nodes/X3DTexture3DNode.hpp"

#include <any>
#include <array>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;

static constexpr float EPS = 1e-4f;
static bool feq(float a, float b) { return std::fabs(a - b) < EPS; }

// Set an SFEnum field by its X3D token string (via the reflection setEnumString).
static void setEnum(const std::shared_ptr<X3DNode> &n, const char *nm,
                    const std::string &token) {
  for (auto &f : n->fields())
    if (f.x3dName == nm && f.setEnumString) { f.setEnumString(*n, token); return; }
}

// 1. authored TextureCoordinate wins over default §13 coords
TEST_CASE("texture extract: authored tex coord") {
  // A single triangle TriangleSet with an authored TextureCoordinate. The
  // authored point[] must surface verbatim (positional order for non-indexed).
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{
                           {0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
  auto tc = createX3DNode("TextureCoordinate");
  setF(tc, "point", std::any(std::vector<SFVec2f>{
                        {0.1f, 0.2f}, {0.7f, 0.3f}, {0.4f, 0.9f}}));
  auto g = createX3DNode("TriangleSet");
  setF(g, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(g, "texCoord", std::any(std::shared_ptr<X3DNode>(tc)));

  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  CHECK((m.positions.size() == 3));
  CHECK((m.texcoords.size() == 3));
  CHECK((feq(m.texcoords[0].x, 0.1f) && feq(m.texcoords[0].y, 0.2f)));
  CHECK((feq(m.texcoords[1].x, 0.7f) && feq(m.texcoords[1].y, 0.3f)));
  CHECK((feq(m.texcoords[2].x, 0.4f) && feq(m.texcoords[2].y, 0.9f)));
}

TEST_CASE("texture extract: multi texture coordinate first usable channel") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{
                           {0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
  auto empty = createX3DNode("TextureCoordinate");
  auto tc = createX3DNode("TextureCoordinate");
  setF(tc, "point", std::any(std::vector<SFVec2f>{
                        {0.2f, 0.1f}, {0.8f, 0.1f}, {0.3f, 0.7f}}));
  auto mtc = createX3DNode("MultiTextureCoordinate");
  setF(mtc, "texCoord", std::any(MFNode{empty, tc}));
  auto g = createX3DNode("TriangleSet");
  setF(g, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(g, "texCoord", std::any(std::shared_ptr<X3DNode>(mtc)));

  MeshData m = buildLocalMesh(g.get(), geo::builtinProjection());
  CHECK((m.texcoords.size() == 3));
  CHECK((m.texcoordSets.size() == 2));
  CHECK((feq(m.texcoords[0].x, 0.2f) && feq(m.texcoords[0].y, 0.1f)));
  CHECK((feq(m.texcoords[1].x, 0.8f) && feq(m.texcoords[1].y, 0.1f)));
  CHECK((feq(m.texcoords[2].x, 0.3f) && feq(m.texcoords[2].y, 0.7f)));
  CHECK((m.texcoordSets[0].size() == 3));
  CHECK((feq(m.texcoordSets[0][0].x, 0.0f) &&
         feq(m.texcoordSets[0][0].y, 0.0f)));
  CHECK((m.texcoordSets[1].size() == 3));
  CHECK((feq(m.texcoordSets[1][2].x, 0.3f) &&
         feq(m.texcoordSets[1][2].y, 0.7f)));
}

TEST_CASE("texture extract: texture coordinate 3D and 4D project to ST") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{
                           {0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
  auto tc3 = createX3DNode("TextureCoordinate3D");
  setF(tc3, "point", std::any(std::vector<SFVec3f>{
                         {0.1f, 0.2f, 0.3f},
                         {0.4f, 0.5f, 0.6f},
                         {0.7f, 0.8f, 0.9f}}));
  auto g3 = createX3DNode("TriangleSet");
  setF(g3, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(g3, "texCoord", std::any(std::shared_ptr<X3DNode>(tc3)));

  MeshData m3 = buildLocalMesh(g3.get(), geo::builtinProjection());
  CHECK((m3.texcoords.size() == 3));
  CHECK((feq(m3.texcoords[0].x, 0.1f) && feq(m3.texcoords[0].y, 0.2f)));
  CHECK((feq(m3.texcoords[1].x, 0.4f) && feq(m3.texcoords[1].y, 0.5f)));
  CHECK((feq(m3.texcoords[2].x, 0.7f) && feq(m3.texcoords[2].y, 0.8f)));

  auto tc4 = createX3DNode("TextureCoordinate4D");
  setF(tc4, "point", std::any(std::vector<SFVec4f>{
                         {0.15f, 0.25f, 0.35f, 1.0f},
                         {0.45f, 0.55f, 0.65f, 1.0f},
                         {0.75f, 0.85f, 0.95f, 1.0f}}));
  auto g4 = createX3DNode("TriangleSet");
  setF(g4, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(g4, "texCoord", std::any(std::shared_ptr<X3DNode>(tc4)));

  MeshData m4 = buildLocalMesh(g4.get(), geo::builtinProjection());
  CHECK((m4.texcoords.size() == 3));
  CHECK((feq(m4.texcoords[0].x, 0.15f) && feq(m4.texcoords[0].y, 0.25f)));
  CHECK((feq(m4.texcoords[1].x, 0.45f) && feq(m4.texcoords[1].y, 0.55f)));
  CHECK((feq(m4.texcoords[2].x, 0.75f) && feq(m4.texcoords[2].y, 0.85f)));
}

namespace {

// The transform plan the extractor builds for `appearance`, with no material refs.
std::vector<TextureCoordinateBake> planFor(const MeshData &mesh, const X3DNode *appearance) {
  MaterialDesc material;
  return planTextureCoordinateBake(mesh, material, appearance);
}

std::shared_ptr<X3DNode> appearanceWith(const std::shared_ptr<X3DNode> &transform) {
  auto appearance = createX3DNode("Appearance");
  setF(appearance, "textureTransform", std::any(transform));
  return appearance;
}

} // namespace

// 2. bakeTextureCoordinates bakes the planned transform into texcoords
TEST_CASE("texture extract: apply transform to mesh") {
  MeshData m;
  m.texcoords = {{0.0f, 0.0f}, {1.0f, 0.0f}, {0.0f, 1.0f}};

  // Pure translation (0.5, 0.25): each (s,t) shifts by (+0.5,+0.25).
  auto translate = createX3DNode("TextureTransform");
  setF(translate, "translation", std::any(SFVec2f{0.5f, 0.25f}));
  const auto translated = appearanceWith(translate);
  bakeTextureCoordinates(m, planFor(m, translated.get()));
  CHECK((feq(m.texcoords[0].x, 0.5f) && feq(m.texcoords[0].y, 0.25f)));
  CHECK((feq(m.texcoords[1].x, 1.5f) && feq(m.texcoords[1].y, 0.25f)));
  CHECK((feq(m.texcoords[2].x, 0.5f) && feq(m.texcoords[2].y, 1.25f)));

  // The same authored transform leaves glyph-atlas UVs in atlas space.
  MeshData glyph;
  glyph.isGlyphMesh = true;
  glyph.texcoords = {{0.25f, 0.5f}};
  bakeTextureCoordinates(glyph, planFor(glyph, translated.get()));
  CHECK(glyph.texcoords[0].x == 0.25f);
  CHECK(glyph.texcoords[0].y == 0.5f);
  CHECK(glyph.texcoordSets.empty());

  // Identity transforms preserve UV values.
  MeshData m2;
  m2.texcoords = {{0.3f, 0.7f}};
  const auto identity = appearanceWith(createX3DNode("TextureTransform"));
  bakeTextureCoordinates(m2, planFor(m2, identity.get()));
  CHECK((feq(m2.texcoords[0].x, 0.3f) && feq(m2.texcoords[0].y, 0.7f)));

  // Scale (2,2) about default center 0: doubles each coordinate.
  MeshData m3;
  m3.texcoords = {{0.25f, 0.5f}};
  auto scale = createX3DNode("TextureTransform");
  setF(scale, "scale", std::any(SFVec2f{2.0f, 2.0f}));
  const auto scaled = appearanceWith(scale);
  bakeTextureCoordinates(m3, planFor(m3, scaled.get()));
  CHECK((feq(m3.texcoords[0].x, 0.5f) && feq(m3.texcoords[0].y, 1.0f)));
}

// 2b. §18.4.10 application order on a non-trivial transform
// The matrix Tc' = −C · S · R · C · T · Tc applies, right to left: translate,
// add center, rotate, scale, subtract center. A rotation with a non-zero center
// plus a non-uniform scale makes rotate-then-scale and scale-then-rotate
// disagree: the expected values are the hand-expanded matrix result,
// (0.25, 0.5) → T (0.35, 0.7) → C (0.85, 1.2) → R (−1.2, 0.85) → S (−2.4, 2.55)
// → −C (−2.9, 2.05); scale-then-rotate gives (−4.1, 1.2).
TEST_CASE("texture extract: texture transform order") {
  TextureTransform2DParams p;
  p.centerS = 0.5f;
  p.centerT = 0.5f;
  p.rotation = 3.14159265358979323846f * 0.5f; // π/2.
  p.scaleS = 2.0f;
  p.scaleT = 3.0f;
  p.translationS = 0.1f;
  p.translationT = 0.2f;

  const std::array<float, 2> r = applyTextureTransform(0.25f, 0.5f, p);
  CHECK((feq(r[0], -2.9f)));
  CHECK((feq(r[1], 2.05f)));

  // The matrix leaves the point −center in place, and turns every other point
  // about it: with center (0.5, 0.5) a quarter turn keeps (−0.5, −0.5) and
  // takes (1.0, 0.5), which is (1.5, 1.0) from that point, to (−1.5, 1.0).
  {
    TextureTransform2DParams rp;
    rp.centerS = 0.5f;
    rp.centerT = 0.5f;
    rp.rotation = 3.14159265358979323846f * 0.5f;
    rp.scaleS = 4.0f;
    rp.scaleT = 0.25f;
    const std::array<float, 2> fixed = applyTextureTransform(-0.5f, -0.5f, rp);
    CHECK((feq(fixed[0], -0.5f)));
    CHECK((feq(fixed[1], -0.5f)));
    rp.scaleS = 1.0f;
    rp.scaleT = 1.0f;
    const std::array<float, 2> q = applyTextureTransform(1.0f, 0.5f, rp);
    CHECK((feq(q[0], -1.5f)));
    CHECK((feq(q[1], 1.0f)));
  }

  // makeTextureTransform3x3 must agree with applyTextureTransform exactly.
  {
    const std::array<float, 9> m = makeTextureTransform3x3(p);
    const float s = 0.25f, t = 0.5f;
    const float ms = m[0] * s + m[1] * t + m[2];
    const float mt = m[3] * s + m[4] * t + m[5];
    CHECK((feq(ms, r[0])));
    CHECK((feq(mt, r[1])));
  }
}

// 3. planTextureCoordinateBake reads Appearance.textureTransform
TEST_CASE("texture extract: authored texture transforms") {
  // No appearance / no textureTransform => no authored transforms.
  MeshData one;
  one.texcoords = {{0.0f, 0.0f}};
  CHECK((planFor(one, nullptr).empty()));
  {
    auto app = createX3DNode("Appearance");
    CHECK((planFor(one, app.get()).empty()));
  }
  // Authored TextureTransform => fields surfaced.
  {
    auto tt = createX3DNode("TextureTransform");
    setF(tt, "center", std::any(SFVec2f{0.5f, 0.5f}));
    setF(tt, "rotation", std::any(1.0f));
    setF(tt, "scale", std::any(SFVec2f{2.0f, 3.0f}));
    setF(tt, "translation", std::any(SFVec2f{0.1f, 0.2f}));
    const auto app = appearanceWith(tt);

    const auto plan = planFor(one, app.get());
    REQUIRE(plan.size() == 1);
    const auto &p = plan.front().transform;
    CHECK((!isIdentityTextureTransform(p)));
    CHECK((feq(p.centerS, 0.5f) && feq(p.centerT, 0.5f)));
    CHECK((feq(p.rotation, 1.0f)));
    CHECK((feq(p.scaleS, 2.0f) && feq(p.scaleT, 3.0f)));
    CHECK((feq(p.translationS, 0.1f) && feq(p.translationT, 0.2f)));
  }
  // MultiTextureTransform preserves each channel's transform.
  {
    auto tt = createX3DNode("TextureTransform");
    setF(tt, "translation", std::any(SFVec2f{0.25f, 0.5f}));
    auto tt2 = createX3DNode("TextureTransform");
    setF(tt2, "scale", std::any(SFVec2f{2.0f, 4.0f}));
    auto mtt = createX3DNode("MultiTextureTransform");
    setF(mtt, "textureTransform", std::any(MFNode{tt, tt2}));
    const auto app = appearanceWith(mtt);

    MeshData mesh;
    mesh.texcoordSets = {{{0.0f, 0.0f}}, {{0.5f, 0.25f}}};
    mesh.texcoords = mesh.texcoordSets[0];
    const auto plan = planFor(mesh, app.get());
    REQUIRE(plan.size() == 2);
    CHECK((feq(plan[0].transform.translationS, 0.25f) &&
           feq(plan[0].transform.translationT, 0.5f)));
    CHECK((feq(plan[1].transform.scaleS, 2.0f) && feq(plan[1].transform.scaleT, 4.0f)));
    bakeTextureCoordinates(mesh, plan);
    CHECK((feq(mesh.texcoordSets[0][0].x, 0.25f) &&
           feq(mesh.texcoordSets[0][0].y, 0.5f)));
    CHECK((feq(mesh.texcoordSets[1][0].x, 1.0f) &&
           feq(mesh.texcoordSets[1][0].y, 1.0f)));
    CHECK((feq(mesh.texcoords[0].x, 0.25f) &&
           feq(mesh.texcoords[0].y, 0.5f)));
  }
  // §18.4.5: stages sharing the last authored UV set still bake separately.
  {
    auto first = createX3DNode("TextureTransform");
    setF(first, "translation", std::any(SFVec2f{0.5f, 0.0f}));
    auto second = createX3DNode("TextureTransform");
    setF(second, "translation", std::any(SFVec2f{0.0f, 0.25f}));
    auto third = createX3DNode("TextureTransform");
    setF(third, "scale", std::any(SFVec2f{2.0f, 1.0f}));
    auto mtt = createX3DNode("MultiTextureTransform");
    setF(mtt, "textureTransform", std::any(MFNode{first, second, third}));
    const auto app = appearanceWith(mtt);

    MeshData mesh;
    mesh.texcoords = {{0.25f, 0.5f}};
    bakeTextureCoordinates(mesh, planFor(mesh, app.get()));
    REQUIRE(mesh.texcoordSets.size() == 3);
    CHECK((feq(mesh.texcoordSets[0][0].x, 0.75f) &&
           feq(mesh.texcoordSets[0][0].y, 0.5f)));
    CHECK((feq(mesh.texcoordSets[1][0].x, 0.25f) &&
           feq(mesh.texcoordSets[1][0].y, 0.75f)));
    CHECK((feq(mesh.texcoordSets[2][0].x, 0.5f) &&
           feq(mesh.texcoordSets[2][0].y, 0.5f)));
  }
  // TextureTransformMatrix3D => 4x4 matrix projects the transformed homogeneous
  // (s,t,0,1) coordinate back to the current 2D mesh texcoord seam.
  {
    SFMatrix4f matrix{};
    for (int i = 0; i < 4; ++i) matrix.matrix[i][i] = 1.0f;
    matrix.matrix[0][0] = 2.0f;
    matrix.matrix[1][1] = 3.0f;
    matrix.matrix[3][0] = 0.25f; // the fourth row holds the translation
    matrix.matrix[3][1] = 0.5f;
    auto tm = createX3DNode("TextureTransformMatrix3D");
    setF(tm, "matrix", std::any(matrix));
    const auto app = appearanceWith(tm);

    MeshData mesh;
    mesh.texcoords = {{0.5f, 0.25f}};
    const auto plan = planFor(mesh, app.get());
    REQUIRE(plan.size() == 1);
    bakeTextureCoordinates(mesh, plan);
    CHECK((feq(mesh.texcoords[0].x, 1.25f)));
    CHECK((feq(mesh.texcoords[0].y, 1.25f)));
  }
}

// 4. ExtendedSampler / TextureProperties boundary+filter modes
TEST_CASE("texture extract: extended sampler") {
  // No TextureProperties: repeatS/T derive BoundaryMode (Repeat / ClampToEdge).
  {
    auto tex = createX3DNode("ImageTexture");
    setF(tex, "repeatS", std::any(true));
    setF(tex, "repeatT", std::any(false));
    ExtendedSamplerParams s = extendedSamplerOf(tex);
    CHECK((s.repeatS == true && s.repeatT == false));
    CHECK((s.boundaryModeS == BoundaryMode::Repeat));
    CHECK((s.boundaryModeT == BoundaryMode::ClampToEdge));
  }
  // With TextureProperties: boundary/filter modes govern (override repeat bools).
  {
    auto tp = createX3DNode("TextureProperties");
    setEnum(tp, "boundaryModeS", "CLAMP_TO_EDGE");
    setEnum(tp, "boundaryModeT", "MIRRORED_REPEAT");
    setEnum(tp, "magnificationFilter", "NEAREST_PIXEL");
    setEnum(tp, "minificationFilter", "AVG_PIXEL_AVG_MIPMAP");
    setF(tp, "generateMipMaps", std::any(true));
    setF(tp, "anisotropicDegree", std::any(4.0f));
    setF(tp, "borderColor", std::any(SFColorRGBA{0.2f, 0.3f, 0.4f, 0.5f}));
    auto tex = createX3DNode("ImageTexture");
    setF(tex, "textureProperties", std::any(std::shared_ptr<X3DNode>(tp)));

    ExtendedSamplerParams s = extendedSamplerOf(tex);
    CHECK((s.boundaryModeS == BoundaryMode::ClampToEdge));
    CHECK((s.boundaryModeT == BoundaryMode::MirroredRepeat));
    CHECK((s.magnificationFilter == MagFilter::NearestPixel));
    CHECK((s.minificationFilter == MinFilter::AvgPixelAvgMipmap));
    CHECK((s.generateMipmaps == true));
    CHECK((feq(s.anisotropicDegree, 4.0f)));
    CHECK((feq(s.borderColor.r, 0.2f) && feq(s.borderColor.a, 0.5f)));
  }
  // 3D textures carry repeatR; without TextureProperties it derives boundaryModeR.
  {
    auto tex = createX3DNode("ComposedTexture3D");
    setF(tex, "repeatS", std::any(true));
    setF(tex, "repeatR", std::any(false));
    ExtendedSamplerParams s = extendedSamplerOf(tex);
    CHECK((s.repeatR == false));
    CHECK((s.boundaryModeR == BoundaryMode::ClampToEdge));
  }
  // With TextureProperties, boundaryModeR governs the R axis.
  {
    auto tp = createX3DNode("TextureProperties");
    setEnum(tp, "boundaryModeR", "MIRRORED_REPEAT");
    auto tex = createX3DNode("ImageTexture3D");
    setF(tex, "url", std::any(MFString{"voxels.nrrd"}));
    setF(tex, "textureProperties", std::any(std::shared_ptr<X3DNode>(tp)));
    ExtendedSamplerParams s = extendedSamplerOf(tex);
    CHECK((s.boundaryModeR == BoundaryMode::MirroredRepeat));
    CHECK(s.repeatR);
    auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(SFNode{tex}));
    const auto refs = texturesOf(app.get());
    REQUIRE(refs.size() == 1);
    CHECK(refs.front().repeatR);
  }
}

// 5. TextureCoordinateGenerator surfaces a TexCoordGenDesc
TEST_CASE("texture extract: tex coord gen") {
  // Geometry whose texCoord is a TextureCoordinateGenerator (no point array).
  auto gen = createX3DNode("TextureCoordinateGenerator");
  setEnum(gen, "mode", "CAMERASPACEREFLECTIONVECTOR");
  setF(gen, "parameter", std::any(std::vector<float>{1.5f}));
  auto g = createX3DNode("IndexedFaceSet");
  setF(g, "texCoord", std::any(std::shared_ptr<X3DNode>(gen)));

  bool has = false;
  TexCoordGenDesc d = texCoordGenOf(g.get(), &has);
  CHECK((has));
  CHECK((d.mode == TexCoordGenMode::CameraSpaceReflectionVector));
  CHECK((d.parameter.size() == 1 && feq(d.parameter[0], 1.5f)));

  // A plain TextureCoordinate (or none) => no generator.
  auto g2 = createX3DNode("IndexedFaceSet");
  bool has2 = true;
  texCoordGenOf(g2.get(), &has2);
  CHECK((!has2));
}

// 6. resolveTextureRefs threads a resolver onto resolvedPixels
TEST_CASE("texture extract: resolver round trip") {
  // A stub resolver that returns a 1x1 magenta pixel for any URL.
  TextureResolver resolver = [](const std::string &url) -> TexturePixelResult {
    if (url.empty()) return TexturePixelResult::makeFailed();
    TexturePixels px;
    px.width = 1;
    px.height = 1;
    px.rgba = {255, 0, 255, 255};
    return TexturePixelResult::makeReady(std::move(px));
  };

  std::vector<TextureRef> refs;
  {
    TextureRef url;
    url.source = TextureRef::Source::Url;
    url.url = {"tex.png"};
    refs.push_back(url);
  }
  {
    TextureRef inl;
    inl.source = TextureRef::Source::Inline; // must NOT go through the resolver.
    refs.push_back(inl);
  }
  {
    TextureRef empty;
    empty.source = TextureRef::Source::Url; // empty url list => Failed.
    refs.push_back(empty);
  }

  resolveTextureRefs(refs, resolver);

  // Url with a real URL => Ready with the magenta pixel.
  CHECK((refs[0].resolvedPixels.ready()));
  CHECK((refs[0].resolvedPixels.pixels->width == 1));
  CHECK((refs[0].resolvedPixels.pixels->rgba.size() == 4));
  CHECK((refs[0].resolvedPixels.pixels->rgba[0] == 255 &&
         refs[0].resolvedPixels.pixels->rgba[1] == 0));

  // Inline => resolver never called; stays Failed (consumer reads inlinePixels).
  CHECK((refs[1].resolvedPixels.failed()));

  // Url with empty url list => Failed.
  CHECK((refs[2].resolvedPixels.failed()));

  // The null stub resolver fails everything (default white-fallback PoC path).
  std::vector<TextureRef> refs2 = {refs[0]};
  refs2[0].resolvedPixels = TexturePixelResult::makeFailed();
  resolveTextureRefs(refs2, makeNullTextureResolver());
  CHECK((refs2[0].resolvedPixels.failed()));
}

// 3D textures: PixelTexture3D inline voxels; ComposedTexture3D stack
TEST_CASE("texture extract: 3D textures") {
  // PixelTexture3D.image MFInt32: [numComponents, width, height, depth, packed
  // pixels]. 3 comps, 2x1x2 = 4 pixels.
  {
    auto tex = createX3DNode("PixelTexture3D");
    setF(tex, "image", std::any(std::vector<int>{
                            3, 2, 1, 2, 0xFF0000, 0x00FF00, 0x0000FF, 0xFFFFFF}));
    setF(tex, "repeatR", std::any(true));
    auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));

    auto texs = texturesOf(app.get());
    REQUIRE(texs.size() == 1);
    CHECK((texs[0].source == TextureRef::Source::Tex3D));
    CHECK((texs[0].tex3d.width == 2));
    CHECK((texs[0].tex3d.height == 1));
    CHECK((texs[0].tex3d.depth == 2));
    CHECK((texs[0].tex3d.numComponents == 3));
    CHECK((texs[0].tex3d.texels.size() == 12)); // 4 pixels * 3 comps.
    CHECK((texs[0].tex3d.texels[0] == 0xFF && texs[0].tex3d.texels[1] == 0x00 &&
           texs[0].tex3d.texels[2] == 0x00));            // pixel 0 red.
    CHECK((texs[0].tex3d.texels[3] == 0x00 && texs[0].tex3d.texels[4] == 0xFF &&
           texs[0].tex3d.texels[5] == 0x00));            // pixel 1 green.
    CHECK((texs[0].repeatR == true));                    // repeatR surfaced.
    CHECK((texs[0].extSampler.repeatR == true));         // and on the sampler.
  }

  // Default PixelTexture3D.image = {0,0,0,0}: zero-size descriptor, no bytes.
  {
    auto tex = createX3DNode("PixelTexture3D");
    auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));
    auto texs = texturesOf(app.get());
    REQUIRE(texs.size() == 1);
    CHECK((texs[0].source == TextureRef::Source::Tex3D));
    CHECK((texs[0].tex3d.width == 0 && texs[0].tex3d.texels.empty()));
  }

  // A header claiming 10^15 voxels with no voxel data allocates nothing: the
  // decode is bounded by the tokens actually present, not the claimed size.
  {
    const auto d = pixelTexture3DDesc(std::vector<int>{1, 100000, 100000, 100000});
    CHECK((d.width == 100000 && d.texels.empty()));
    const auto e = pixelTexture3DDesc(std::vector<int>{1, 2147483647, 2147483647, 2147483647, 7});
    CHECK((e.texels.size() == 1 && e.texels[0] == 7));
    // 2^21 cubed RGBA voxels: n * 4 wrapped size_t to 0, so the old size check
    // passed and the expand loop wrote through an empty buffer. Now no volume.
    TextureRef wrap;
    wrap.source = TextureRef::Source::Tex3D;
    wrap.tex3d = pixelTexture3DDesc(std::vector<int>{4, 1 << 21, 1 << 21, 1 << 21, 7});
    CHECK_FALSE(volumeOf(wrap));
  }

  // ComposedTexture3D: depth = number of 2D slice nodes; reuses the 2D path.
  {
    auto px = createX3DNode("PixelTexture");
    setF(px, "image", std::any(SFImage{1, 1, 3, {10, 20, 30}}));
    auto img = createX3DNode("ImageTexture");
    setF(img, "url", std::any(MFString{"slice1.png"}));
    auto composed = createX3DNode("ComposedTexture3D");
    setF(composed, "texture", std::any(MFNode{
                              std::shared_ptr<X3DNode>(px),
                              std::shared_ptr<X3DNode>(img)}));
    auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(std::shared_ptr<X3DNode>(composed)));

    auto texs = texturesOf(app.get());
    REQUIRE(texs.size() == 1);
    CHECK((texs[0].source == TextureRef::Source::Tex3D));
    CHECK((texs[0].tex3d.depth == 2));
    REQUIRE(texs[0].tex3dSlices.size() == 2);
    CHECK((texs[0].tex3dSlices[0].source == TextureRef::Source::Inline));
    CHECK((texs[0].tex3dSlices[1].source == TextureRef::Source::Url));
    CHECK((texs[0].tex3dSlices[1].url.size() == 1 &&
           texs[0].tex3dSlices[1].url[0] == "slice1.png"));
  }
}


// §33.4.2 ImageTexture3D: a Tex3D ref whose url the TextureResolver decodes
// into a volume (TexturePixels::depth slices).
TEST_CASE("texture extract: ImageTexture3D resolves a volume") {
  auto tex = createX3DNode("ImageTexture3D");
  setF(tex, "url", std::any(MFString{"v.nrrd"}));
  setF(tex, "repeatR", std::any(true));
  auto app = createX3DNode("Appearance");
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));
  auto refs = texturesOf(app.get());
  REQUIRE(refs.size() == 1);
  CHECK((refs[0].source == TextureRef::Source::Tex3D));
  CHECK((refs[0].url == MFString{"v.nrrd"}));
  CHECK(refs[0].repeatR);

  TextureResolver resolver = [](const std::string &url) {
    if (url != "v.nrrd") return TexturePixelResult::makeFailed();
    TexturePixels p;
    p.width = 2;
    p.height = 1;
    p.depth = 2;
    p.components = 1;
    p.rgba = {0, 0, 0, 255, 100, 100, 100, 255, 200, 200, 200, 255, 50, 50, 50, 255};
    return TexturePixelResult::makeReady(std::move(p));
  };
  resolveTextureRefs(refs, resolver);
  REQUIRE(refs[0].resolvedPixels.ready());
  auto v = volumeOf(refs[0]);
  REQUIRE(v);
  CHECK((v->width == 2 && v->height == 1 && v->depth == 2 && v->components == 1));
  CHECK(v->rgba[3 * 4] == 50); // texel (1, 0, 1)

  // load FALSE: nothing to resolve, no volume.
  setF(tex, "load", std::any(false));
  auto deferred = texturesOf(app.get());
  CHECK(deferred[0].url.empty());
  resolveTextureRefs(deferred, resolver);
  CHECK_FALSE(volumeOf(deferred[0]));
}

TEST_CASE("Empty ImageTexture3D stages preserve the remaining MultiTexture channels") {
  auto disabled = createX3DNode("ImageTexture3D");
  auto volume = createX3DNode("PixelTexture3D");
  auto multi = createX3DNode("MultiTexture");
  setF(multi, "texture", std::any(MFNode{disabled, volume}));
  setF(multi, "mode", std::any(MFString{"ADD", "REPLACE"}));
  auto app = createX3DNode("Appearance");
  setF(app, "texture", std::any(SFNode{multi}));

  const auto textures = texturesOf(app.get());
  REQUIRE(textures.size() == 1);
  CHECK(textures.front().source == TextureRef::Source::Tex3D);
  CHECK(textures.front().channel == 1);
  CHECK(textures.front().multiMode == "REPLACE");
  CHECK_FALSE(texture3DBoxDefault(textures));
}

TEST_CASE("3D textures expose the single-texture interface and independent repeat defaults") {
  constexpr std::array axes{"repeatS", "repeatT", "repeatR"};
  for (const char *type : {"PixelTexture3D", "ComposedTexture3D", "ImageTexture3D"}) {
    INFO(type);
    auto node = createX3DNode(type);
    auto texture = std::dynamic_pointer_cast<X3DTexture3DNode>(node);
    REQUIRE(texture);
    CHECK(std::dynamic_pointer_cast<X3DSingleTextureNode>(node) != nullptr);
    CHECK(X3DInterfaceRegistry::nodeImplements(node.get(), InterfaceId::X3DSingleTextureNode));
    CHECK(texture->getDescription().empty());
    CHECK(texture->getMetadata() == nullptr);
    CHECK(texture->getTextureProperties() == nullptr);
    CHECK_FALSE(texture->getRepeatS());
    CHECK_FALSE(texture->getRepeatT());
    CHECK_FALSE(texture->getRepeatR());

    for (const auto *field : {"description", "metadata", "textureProperties",
                              "repeatS", "repeatT", "repeatR"}) {
      CAPTURE(field);
      const auto found = std::ranges::find(texture->fields(), field, &FieldInfo::x3dName);
      REQUIRE(found != texture->fields().end());
      using enum AccessType;
      const std::string_view name{field};
      CHECK(found->access == ((name == "description" || name == "metadata")
                                  ? InputOutput : InitializeOnly));
    }
    const auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(SFNode{node}));
    if (std::string_view{type} == "ImageTexture3D")
      setF(node, "url", std::any(MFString{"voxels.nrrd"}));
    for (const char *axis : axes) {
      CAPTURE(axis);
      setF(node, axis, std::any(true));
      const auto refs = texturesOf(app.get());
      REQUIRE(refs.size() == 1);
      REQUIRE(refs.front().source == TextureRef::Source::Tex3D);
      const auto &sampler = refs.front().extSampler;
      CHECK(sampler.repeatS == (axis == axes[0]));
      CHECK(sampler.repeatT == (axis == axes[1]));
      CHECK(sampler.repeatR == (axis == axes[2]));
      setF(node, axis, std::any(false));
    }
  }
}

TEST_CASE("texture extract: volumeOf PixelTexture3D and ComposedTexture3D") {
  {
    auto tex = createX3DNode("PixelTexture3D");
    // 2 components (intensity + alpha), 1x1x2.
    setF(tex, "image", std::any(std::vector<int>{2, 1, 1, 2, 0x10FF, 0x2080}));
    auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));
    auto v = volumeOf(texturesOf(app.get())[0]);
    REQUIRE(v);
    CHECK((v->width == 1 && v->height == 1 && v->depth == 2 && v->components == 2));
    CHECK((v->rgba[0] == 0x10 && v->rgba[1] == 0x10 && v->rgba[3] == 0xFF));
    CHECK((v->rgba[4] == 0x20 && v->rgba[7] == 0x80));
  }
  {
    // Slice 0 inline 2x1; slice 1 a url decoded at 1x1, sampled up to 2x1.
    auto px = createX3DNode("PixelTexture");
    setF(px, "image", std::any(SFImage{2, 1, 3, {10, 20, 30, 40, 50, 60}}));
    auto img = createX3DNode("ImageTexture");
    setF(img, "url", std::any(MFString{"s1.png"}));
    auto composed = createX3DNode("ComposedTexture3D");
    setF(composed, "texture",
         std::any(MFNode{std::shared_ptr<X3DNode>(px), std::shared_ptr<X3DNode>(img)}));
    auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(std::shared_ptr<X3DNode>(composed)));
    auto refs = texturesOf(app.get());
    CHECK_FALSE(volumeOf(refs[0])); // slice 1 not decoded yet
    resolveTextureRefs(refs, [](const std::string &url) {
      if (url != "s1.png") return TexturePixelResult::makeFailed();
      TexturePixels p;
      p.width = p.height = 1;
      p.rgba = {7, 8, 9, 255};
      return TexturePixelResult::makeReady(std::move(p));
    });
    REQUIRE(refs[0].tex3dSlices[1].resolvedPixels.ready());
    auto v = volumeOf(refs[0]);
    REQUIRE(v);
    CHECK((v->width == 2 && v->height == 1 && v->depth == 2));
    CHECK((v->rgba[4] == 40 && v->rgba[5] == 50 && v->rgba[6] == 60)); // (1, 0, 0)
    CHECK((v->rgba[8] == 7 && v->rgba[12] == 7));                       // slice 1
  }
}

TEST_CASE("texture extract: sampleVolume trilinear, nearest, repeat and clamp") {
  Volume3D v;
  v.width = 2;
  v.height = 1;
  v.depth = 2;
  // x fastest: (0,0,0)=0 (1,0,0)=255 (0,0,1)=0 (1,0,1)=255 in red.
  v.rgba = {0, 0, 0, 255, 255, 0, 0, 255, 0, 0, 0, 255, 255, 0, 0, 255};
  // Texel centres sit at s = 0.25 and 0.75; halfway between is 0.5 red.
  CHECK(feq(sampleVolume(v, 0.25f, 0.5f, 0.5f, false, false, false)[0], 0.0f));
  CHECK(feq(sampleVolume(v, 0.75f, 0.5f, 0.5f, false, false, false)[0], 1.0f));
  CHECK(feq(sampleVolume(v, 0.5f, 0.5f, 0.5f, false, false, false)[0], 0.5f));
  // Clamped, s = 0 is the first texel; repeated, it blends the last one in.
  CHECK(feq(sampleVolume(v, 0.0f, 0.5f, 0.5f, false, false, false)[0], 0.0f));
  CHECK(feq(sampleVolume(v, 0.0f, 0.5f, 0.5f, true, false, false)[0], 0.5f));
  // Nearest picks the texel containing s.
  CHECK(feq(sampleVolume(v, 0.6f, 0.5f, 0.1f, false, false, false, false)[0], 1.0f));
  CHECK(feq(sampleVolume(v, 1.4f, 0.5f, 0.1f, true, false, false, false)[0], 0.0f));
  CHECK(feq(sampleVolume(Volume3D{}, 0, 0, 0, true, true, true)[3], 1.0f));
}

TEST_CASE("texture extract: volumeLookup applies the boundary modes") {
  Volume3D v;
  v.width = 4;
  v.height = 1;
  v.depth = 2;
  ExtendedSamplerParams sampler;
  const auto along = [&](BoundaryMode mode, float s, bool linear) {
    sampler.boundaryModeS = mode;
    return volumeLookup(v, {s, 0.5f, 0.5f}, sampler, linear);
  };
  const auto same = [](float a, float b) { return std::fabs(a - b) < 1e-5f; };
  for (const bool linear : {false, true}) {
    CHECK(along(BoundaryMode::Repeat, 1.25f, linear).repeat[0]);
    const auto odd = along(BoundaryMode::MirroredRepeat, 1.25f, linear);
    CHECK(same(odd.coordinate[0], 0.75f));
    CHECK_FALSE(odd.repeat[0]);
    CHECK(same(along(BoundaryMode::MirroredRepeat, 2.25f, linear).coordinate[0], 0.25f));
    CHECK(same(along(BoundaryMode::MirroredRepeat, -0.25f, linear).coordinate[0], 0.25f));
    CHECK(along(BoundaryMode::ClampToEdge, 7.0f, linear).border == 0.0f);
    CHECK(along(BoundaryMode::ClampToBoundary, 0.5f, linear).border == 0.0f);
    CHECK(along(BoundaryMode::ClampToBoundary, 7.0f, linear).border == 1.0f);
    CHECK(along(BoundaryMode::ClampToBoundary, -7.0f, linear).border == 1.0f);
  }
  // Averaging at the image's edge gives the border half the weight.
  CHECK(same(along(BoundaryMode::Clamp, 1.0f, true).border, 0.5f));
  CHECK(same(along(BoundaryMode::Clamp, -3.0f, true).border, 0.5f));
  CHECK(same(along(BoundaryMode::ClampToBoundary, 1.0f, true).border, 0.5f));
  CHECK(along(BoundaryMode::Clamp, 3.0f, false).border == 0.0f);
  // Two axes past their edges leave a quarter inside.
  sampler.boundaryModeS = sampler.boundaryModeR = BoundaryMode::Clamp;
  CHECK(same(volumeLookup(v, {0, 0.5f, 1}, sampler, true).border, 0.75f));
}

TEST_CASE("texture extract: 3D texture coordinates, authored and default") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{0, 0, 0}, {2, 0, 0}, {2, 1, 0}, {0, 1, -4}}));
  {
    // IndexedFaceSet + TextureCoordinate3D through texCoordIndex.
    auto tc = createX3DNode("TextureCoordinate3D");
    setF(tc, "point", std::any(std::vector<SFVec3f>{{0.1f, 0.2f, 0.3f}, {0.9f, 0.8f, 0.7f}}));
    auto ifs = createX3DNode("IndexedFaceSet");
    setF(ifs, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
    setF(ifs, "texCoord", std::any(std::shared_ptr<X3DNode>(tc)));
    setF(ifs, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1}));
    setF(ifs, "texCoordIndex", std::any(std::vector<int>{1, 0, 1, -1}));
    MeshData m = buildLocalMesh(ifs.get(), geo::builtinProjection());
    REQUIRE(m.texcoords3.size() == m.positions.size());
    REQUIRE(m.positions.size() == 3);
    // texCoordIndex 1 0 1: coordinate 1 (2, 0, 0) takes point 0, the others point 1.
    for (std::size_t i = 0; i < 3; ++i) {
      const bool second = feq(m.positions[i].x, 2.0f) && feq(m.positions[i].y, 0.0f);
      CHECK(feq(m.texcoords3[i].x, second ? 0.1f : 0.9f));
      CHECK(feq(m.texcoords3[i].z, second ? 0.3f : 0.7f));
    }
    CHECK(texCoords3Of(m).size() == 3);
    CHECK(feq(texCoords3Of(m)[0].x, m.texcoords3[0].x));
  }
  {
    // TextureCoordinate4D is divided by w.
    auto tc = createX3DNode("TextureCoordinate4D");
    setF(tc, "point", std::any(std::vector<SFVec4f>{
                          {1, 2, 3, 2}, {1, 1, 1, 1}, {0, 0, 0, 1}, {0, 0, 0, 1}}));
    auto ts = createX3DNode("TriangleSet");
    setF(ts, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
    setF(ts, "texCoord", std::any(std::shared_ptr<X3DNode>(tc)));
    MeshData m = buildLocalMesh(ts.get(), geo::builtinProjection());
    REQUIRE(m.texcoords3.size() == 3);
    CHECK((feq(m.texcoords3[0].x, 0.5f) && feq(m.texcoords3[0].y, 1.0f) &&
           feq(m.texcoords3[0].z, 1.5f)));
    // The first triangle's fourth component varies, so its weights are kept.
    CHECK(m.texcoordWeights == std::vector<float>{2, 1, 1});
  }
  {
    // A grid whose fourth component varies along one side, and a transform baked over it.
    auto tc = createX3DNode("TextureCoordinate4D");
    auto grid = createX3DNode("ElevationGrid");
    setF(grid, "xDimension", std::any(2));
    setF(grid, "zDimension", std::any(2));
    setF(grid, "height", std::any(std::vector<float>{0, 0, 0, 0}));
    setF(grid, "texCoord", std::any(std::shared_ptr<X3DNode>(tc)));
    const auto build = [&](float q) {
      setF(tc, "point", std::any(std::vector<SFVec4f>{
                            {0, 0, 0, 2}, {2, 0, 0, 2}, {0, q, 0, q}, {q, q, 0, q}}));
      return buildLocalMesh(grid.get(), geo::builtinProjection());
    };
    CHECK(build(2).texcoordWeights.empty()); // the same everywhere
    MeshData m = build(4);
    REQUIRE(m.texcoordWeights.size() == m.positions.size());
    for (std::size_t i = 0; i < m.positions.size(); ++i)
      CHECK(m.texcoordWeights[i] == (m.positions[i].z > 0 ? 4.0f : 2.0f));
    auto shift = createX3DNode("TextureTransform");
    setF(shift, "translation", std::any(SFVec2f{0.5f, 0.0f}));
    const auto before = m.texcoordWeights;
    const auto shifted = appearanceWith(shift);
    bakeTextureCoordinates(m, planFor(m, shifted.get()));
    CHECK(m.texcoordWeights == before);
    CHECK(m.texcoordSetWeights == std::vector<std::vector<float>>{before});
  }
  {
    // No authored 3D coordinates: the §33.2.4 bounding-box default.
    auto ifs = createX3DNode("IndexedFaceSet");
    setF(ifs, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
    setF(ifs, "coordIndex", std::any(std::vector<int>{0, 1, 2, 3, -1}));
    MeshData m = buildLocalMesh(ifs.get(), geo::builtinProjection());
    CHECK(m.texcoords3.empty());
    const auto t3 = texCoords3Of(m);
    REQUIRE(t3.size() == m.positions.size());
    for (std::size_t i = 0; i < t3.size(); ++i) {
      const SFVec3f &p = m.positions[i];
      CHECK(feq(t3[i].x, p.x / 2.0f));
      CHECK(feq(t3[i].y, p.y));
      CHECK(feq(t3[i].z, -p.z / 4.0f)); // R runs front (+z) to back (-z)
    }
  }
  {
    // ElevationGrid with a TextureCoordinate3D per grid point.
    auto tc = createX3DNode("TextureCoordinate3D");
    setF(tc, "point", std::any(std::vector<SFVec3f>{
                          {0, 0, 0.1f}, {1, 0, 0.2f}, {0, 1, 0.3f}, {1, 1, 0.4f}}));
    auto eg = createX3DNode("ElevationGrid");
    setF(eg, "xDimension", std::any(2));
    setF(eg, "zDimension", std::any(2));
    setF(eg, "height", std::any(std::vector<float>{0, 0, 0, 0}));
    setF(eg, "texCoord", std::any(std::shared_ptr<X3DNode>(tc)));
    MeshData m = buildLocalMesh(eg.get(), geo::builtinProjection());
    REQUIRE(m.texcoords3.size() == m.positions.size());
    for (std::size_t i = 0; i < m.positions.size(); ++i) {
      const int gx = feq(m.positions[i].x, 0.0f) ? 0 : 1;
      const int gz = feq(m.positions[i].z, 0.0f) ? 0 : 1;
      CHECK(feq(m.texcoords3[i].z, 0.1f + 0.1f * static_cast<float>(gz * 2 + gx)));
    }
  }
}

TEST_CASE("texture extract: TextureTransform3D and TextureTransformMatrix3D") {
  auto apply = [](const SFMatrix4f &m, SFVec3f c) {
    TextureRef r;
    r.texture3DMatrix = m;
    return applyTexture3DMatrix(r, c);
  };
  {
    auto tt = createX3DNode("TextureTransform3D");
    setF(tt, "translation", std::any(SFVec3f{0.5f, 0, 0}));
    setF(tt, "scale", std::any(SFVec3f{2, 2, 2}));
    setF(tt, "center", std::any(SFVec3f{0.5f, 0.5f, 0.5f}));
    // Tc' = -C S R C T Tc: (0,0,0) -> T (0.5,0,0) -> +C (1,0.5,0.5) -> S (2,1,1) -> -C (1.5,0.5,0.5)
    const SFVec3f out = apply(texture3DMatrixOf(*tt), {0, 0, 0});
    CHECK((feq(out.x, 1.5f) && feq(out.y, 0.5f) && feq(out.z, 0.5f)));
  }
  {
    auto tt = createX3DNode("TextureTransform3D");
    setF(tt, "rotation", std::any(SFRotation{0, 0, 1, 1.5707963f}));
    const SFVec3f out = apply(texture3DMatrixOf(*tt), {1, 0, 0});
    CHECK((feq(out.x, 0.0f) && feq(out.y, 1.0f)));
  }
  {
    auto tm = createX3DNode("TextureTransformMatrix3D");
    SFMatrix4f m{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0.25f, 0, 0, 2}}};
    setF(tm, "matrix", std::any(m));
    const SFVec3f out = apply(texture3DMatrixOf(*tm), {1, 1, 1});
    CHECK((feq(out.x, 0.625f) && feq(out.y, 0.5f) && feq(out.z, 0.5f))); // w = 2 divides
    // The first row is where the S axis goes (§5.3.11).
    m = {{{0, 1, 0, 0}, {0, 0, 1, 0}, {1, 0, 0, 0}, {0, 0, 0, 1}}};
    setF(tm, "matrix", std::any(m));
    CHECK(apply(texture3DMatrixOf(*tm), {1, 0, 0}) == SFVec3f{0, 1, 0});
  }
  {
    // enrichTextureRefs puts the appearance's 3D transform on the Tex3D ref,
    // through MultiTextureTransform by channel.
    auto tex = createX3DNode("PixelTexture3D");
    setF(tex, "image", std::any(std::vector<int>{1, 1, 1, 1, 255}));
    auto t2 = createX3DNode("TextureTransform");
    auto t3 = createX3DNode("TextureTransform3D");
    setF(t3, "translation", std::any(SFVec3f{0, 0, 0.25f}));
    auto multi = createX3DNode("MultiTextureTransform");
    setF(multi, "textureTransform",
         std::any(MFNode{std::shared_ptr<X3DNode>(t2), std::shared_ptr<X3DNode>(t3)}));
    auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));
    setF(app, "textureTransform", std::any(std::shared_ptr<X3DNode>(multi)));
    auto refs = texturesOf(app.get());
    enrichTextureRefs(refs, nullptr, app.get());
    // Channel 0 holds a 2D transform. It supplies no 3D matrix.
    CHECK(feq(applyTexture3DMatrix(refs[0], {0, 0, 0}).z, 0.0f));
    CHECK(feq(texture3DMatrixForAppearance(app.get(), 1).matrix[2][3], 0.25f));
    CHECK(feq(texture3DMatrixForAppearance(nullptr, 0).matrix[2][3], 0.0f));
  }
}

// §33.2.4: the bounding-box 3D default applies only to an Appearance.texture
// 3D texture or the first stage of a MultiTexture there.
TEST_CASE("texture extract: texture3DBoxDefault and the 2D fallback") {
  auto px3 = [] {
    auto t = createX3DNode("PixelTexture3D");
    setF(t, "image", std::any(std::vector<int>{1, 1, 1, 1, 255}));
    return t;
  };
  auto appearanceWith = [](std::shared_ptr<X3DNode> tex) {
    auto app = createX3DNode("Appearance");
    setF(app, "texture", std::any(std::move(tex)));
    return app;
  };
  CHECK(texture3DBoxDefault(texturesOf(appearanceWith(px3()).get())));
  {
    auto multi = createX3DNode("MultiTexture");
    setF(multi, "texture", std::any(MFNode{px3(), createX3DNode("PixelTexture")}));
    CHECK(texture3DBoxDefault(texturesOf(appearanceWith(multi).get())));
    auto later = createX3DNode("MultiTexture");
    setF(later, "texture", std::any(MFNode{createX3DNode("PixelTexture"), px3()}));
    CHECK_FALSE(texture3DBoxDefault(texturesOf(appearanceWith(later).get())));
  }
  {
    auto mat = createX3DNode("Material");
    setF(mat, "diffuseTexture", std::any(std::shared_ptr<X3DNode>(px3())));
    auto app = createX3DNode("Appearance");
    setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
    CHECK_FALSE(texture3DBoxDefault(texturesOf(app.get())));
  }
  CHECK_FALSE(texture3DBoxDefault(texturesOf(appearanceWith(createX3DNode("PixelTexture")).get())));

  MeshData m;
  m.positions = {{0, 0, 1}, {1, 0, 0}, {0, 1, -1}};
  m.texcoords = {{0.1f, 0.2f}, {0.3f, 0.4f}, {0.5f, 0.6f}};
  const auto st0 = texCoords3Of(m, false);
  REQUIRE(st0.size() == 3);
  CHECK((feq(st0[1].x, 0.3f) && feq(st0[1].y, 0.4f) && feq(st0[1].z, 0.0f)));
  CHECK(feq(texCoords3Of(m, true)[0].z, 0.0f)); // front (+z) is R = 0
  CHECK(feq(texCoords3Of(m, true)[2].z, 1.0f));
}

TEST_CASE("texture extract: empty texCoordIndex falls back to coordIndex") {
  // §13.3.6/prose/20: with texCoordIndex empty, the coordIndex array chooses the
  // texture coordinates. The face below reorders the vertices (2 0 1), so the
  // fallback must follow coordIndex, not the positional order of the corners.
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{0, 0, 0}, {2, 0, 0}, {2, 1, 0}}));
  auto tc = createX3DNode("TextureCoordinate");
  setF(tc, "point", std::any(std::vector<SFVec2f>{{0.1f, 0.2f}, {0.9f, 0.8f}, {0.3f, 0.4f}}));
  auto ifs = createX3DNode("IndexedFaceSet");
  setF(ifs, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(ifs, "texCoord", std::any(std::shared_ptr<X3DNode>(tc)));
  setF(ifs, "coordIndex", std::any(std::vector<int>{2, 0, 1, -1}));
  MeshData m = buildLocalMesh(ifs.get(), geo::builtinProjection());
  REQUIRE(m.texcoords.size() == m.positions.size());
  REQUIRE(m.positions.size() == 3);
  // coordIndex 2 0 1: corner 0 is coordinate 2 -> point 2, corner 1 is
  // coordinate 0 -> point 0, corner 2 is coordinate 1 -> point 1. Positional
  // order would instead give points 0, 1, 2, so these values discriminate.
  CHECK((feq(m.texcoords[0].x, 0.3f) && feq(m.texcoords[0].y, 0.4f)));
  CHECK((feq(m.texcoords[1].x, 0.1f) && feq(m.texcoords[1].y, 0.2f)));
  CHECK((feq(m.texcoords[2].x, 0.9f) && feq(m.texcoords[2].y, 0.8f)));

  // Boundary of the fallback: an explicit texCoordIndex overrides coordIndex
  // (§13.3.6/prose/19), so the same document with texCoordIndex='0 1 2 -1'
  // selects the coordinates in positional order instead.
  setF(ifs, "texCoordIndex", std::any(std::vector<int>{0, 1, 2, -1}));
  MeshData m2 = buildLocalMesh(ifs.get(), geo::builtinProjection());
  REQUIRE(m2.texcoords.size() == m2.positions.size());
  CHECK((feq(m2.texcoords[0].x, 0.1f) && feq(m2.texcoords[0].y, 0.2f)));
  CHECK((feq(m2.texcoords[1].x, 0.9f) && feq(m2.texcoords[1].y, 0.8f)));
  CHECK((feq(m2.texcoords[2].x, 0.3f) && feq(m2.texcoords[2].y, 0.4f)));
}
