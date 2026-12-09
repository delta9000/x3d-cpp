#include "SceneExtractor.hpp"

#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/GeoLOD.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::setF;
using x3d::test::addChild;
using x3d::test::feq;

// A geometry-bearing Shape over a one-triangle TriangleSet.
static std::shared_ptr<X3DNode> makeTriShape() {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point",
       std::any(std::vector<SFVec3f>{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
  auto tri = createX3DNode("TriangleSet");
  setF(tri, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(tri)));
  return shape;
}

TEST_CASE("GeoMetadata data references do not create render items") {
  auto metadata = createX3DNode("GeoMetadata");
  setF(metadata, "data", std::any(MFNode{makeTriShape()}));
  Scene scene; scene.addRootNode(metadata);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  CHECK(ex.fullSnapshot().added.empty());
}

TEST_CASE("scene extractor: Appearance transforms preserve glyph atlas coordinates") {
  auto text = createX3DNode("Text");
  setF(text, "string", std::any(MFString{"A"}));
  auto textureTransform = createX3DNode("TextureTransform");
  setF(textureTransform, "translation", std::any(SFVec2f{0.5f, 0.25f}));
  auto appearance = createX3DNode("Appearance");
  setF(appearance, "textureTransform", std::any(SFNode{textureTransform}));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(SFNode{text}));
  setF(shape, "appearance", std::any(SFNode{appearance}));

  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::MeshBuildOptions options;
  options.fontMetrics = [](const extract::FontKey &) {
    extract::GlyphMetrics metrics;
    metrics.advanceEm = 0.5f;
    metrics.hasAtlasUv = true;
    metrics.u0 = 0.125f;
    metrics.v0 = 0.25f;
    metrics.u1 = 0.375f;
    metrics.v1 = 0.75f;
    return extract::GlyphResult::makeReady(metrics);
  };
  extract::SceneExtractor ex(ctx, scene, options);
  const auto snapshot = ex.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto id = snapshot.added.front();
  const auto mesh = ex.item(id).mesh;
  REQUIRE(mesh->isGlyphMesh);
  REQUIRE(mesh->texcoords.size() == 4);
  CHECK(mesh->texcoords[0].x == 0.125f);
  CHECK(mesh->texcoords[0].y == 0.25f);
  CHECK(mesh->texcoords[2].x == 0.375f);
  CHECK(mesh->texcoords[2].y == 0.75f);
  REQUIRE(mesh->texcoordSets.size() == 1);
  REQUIRE(mesh->texcoordSets[0].size() == 4);
  CHECK(mesh->texcoordSets[0][0].x == doctest::Approx(0.5f));
  CHECK(mesh->texcoordSets[0][0].y == doctest::Approx(0.05f));

  REQUIRE(ctx.writeField(textureTransform.get(), "translation",
                         std::any(SFVec2f{0.75f, 0.125f})) ==
          FieldWriteResult::Ok);
  ctx.tick(1.0);
  CHECK(ex.delta().updatedGeometry == std::vector<extract::RenderItemId>{id});
  const auto updated = ex.item(id).mesh;
  CHECK(updated->texcoords == mesh->texcoords);
  REQUIRE(updated->texcoordSets.size() == 1);
  REQUIRE(updated->texcoordSets[0].size() == 4);
  CHECK(updated->texcoordSets[0][0].x == doctest::Approx(0.75f));
  CHECK(updated->texcoordSets[0][0].y == doctest::Approx(-0.075f));
}

TEST_CASE("FillProperties field edits and replacement update render material") {
  auto shape = makeTriShape();
  auto app = createX3DNode("Appearance");
  auto first = createX3DNode("FillProperties");
  setF(app, "fillProperties", std::any(std::shared_ptr<X3DNode>(first)));
  setF(shape, "appearance", std::any(std::shared_ptr<X3DNode>(app)));
  Scene scene; scene.addRootNode(shape);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  const auto id = snap.added[0];
  CHECK(ex.item(id).material.fill.hatched);
  REQUIRE(ctx.writeField(first.get(), "hatchStyle", std::any(SFInt32{5})) ==
          FieldWriteResult::Ok);
  ctx.tick(1.0);
  auto delta = ex.delta();
  CHECK(delta.updatedMaterial == std::vector<extract::RenderItemId>{id});
  CHECK(ex.item(id).material.fill.hatchStyle == 5);

  auto second = createX3DNode("FillProperties");
  REQUIRE(ctx.writeField(app.get(), "fillProperties",
                         std::any(std::shared_ptr<X3DNode>(second))) ==
          FieldWriteResult::Ok);
  ctx.tick(2.0);
  delta = ex.delta();
  CHECK(delta.removed == std::vector<extract::RenderItemId>{id});
  REQUIRE(delta.added.size() == 1);
  CHECK(ex.item(delta.added[0]).path.back() == shape.get());
  CHECK(ex.item(delta.added[0]).material.fill.hatchStyle == 1);
  REQUIRE(ctx.writeField(second.get(), "hatched", std::any(SFBool{false})) ==
          FieldWriteResult::Ok);
  ctx.tick(3.0);
  delta = ex.delta();
  CHECK(delta.updatedMaterial == std::vector<extract::RenderItemId>{id});
  CHECK_FALSE(ex.item(id).material.fill.hatched);
  REQUIRE(ctx.writeField(second.get(), "filled", std::any(SFBool{false})) ==
          FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(second.get(), "hatchColor",
                         std::any(SFColor{0.1f, 0.3f, 0.7f})) ==
          FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(second.get(), "hatchStyle", std::any(SFInt32{6})) ==
          FieldWriteResult::Ok);
  ctx.tick(4.0);
  delta = ex.delta();
  CHECK(delta.updatedMaterial == std::vector<extract::RenderItemId>{id});
  CHECK_FALSE(ex.item(id).material.fill.filled);
  CHECK(ex.item(id).material.fill.hatchColor.b == doctest::Approx(0.7f));
  CHECK(ex.item(id).material.fill.hatchStyle == 6);
}

TEST_CASE("LineProperties publishes applied state, raw styles and width edits") {
  auto shape = makeTriShape();
  auto appearance = createX3DNode("Appearance");
  auto line = createX3DNode("LineProperties");
  setF(shape, "appearance", std::any(SFNode{appearance}));
  setF(appearance, "lineProperties", std::any(SFNode{line}));
  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  const auto snapshot = ex.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  const auto id = snapshot.added[0];
  CHECK(ex.item(id).material.line == extract::LinePropertiesDesc{true, 1, 0.0f});

  CHECK(ctx.writeField(line.get(), "linetype", SFInt32{0}) == FieldWriteResult::Filtered);
  CHECK(ctx.postEvent(line.get(), "set_linetype", SFInt32{-5}) == FieldWriteResult::Filtered);
  REQUIRE(ctx.writeField(line.get(), "linetype", SFInt32{23}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(line.get(), "linewidthScaleFactor", SFFloat{-2}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(line.get(), "applied", SFBool{false}) == FieldWriteResult::Ok);
  ctx.tick(1.0);
  CHECK(ex.delta().updatedMaterial == std::vector<extract::RenderItemId>{id});
  CHECK(ex.item(id).material.line == extract::LinePropertiesDesc{false, 23, -2.0f});

  REQUIRE(ctx.postEvent(line.get(), "set_linetype", SFInt32{5}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(line.get(), "linewidthScaleFactor", SFFloat{2.5f}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(line.get(), "applied", SFBool{true}) == FieldWriteResult::Ok);
  ctx.tick(2.0);
  CHECK(ex.delta().updatedMaterial == std::vector<extract::RenderItemId>{id});
  CHECK(ex.item(id).material.line == extract::LinePropertiesDesc{true, 5, 2.5f});
}

TEST_CASE("AcousticProperties reach the render material and follow field edits") {
  auto shape = makeTriShape();
  auto app = createX3DNode("Appearance");
  setF(shape, "appearance", std::any(std::shared_ptr<X3DNode>(app)));
  Scene scene; scene.addRootNode(shape);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  const auto id = snap.added[0];
  CHECK_FALSE(ex.item(id).material.acoustic.has_value());

  auto acoustic = createX3DNode("AcousticProperties");
  setF(acoustic, "absorption", std::any(SFFloat{0.4f}));
  setF(acoustic, "description", std::any(SFString{"carpet"}));
  REQUIRE(ctx.writeField(app.get(), "acousticProperties",
                         std::any(std::shared_ptr<X3DNode>(acoustic))) == FieldWriteResult::Ok);
  ctx.tick(1.0);
  auto delta = ex.delta();
  REQUIRE(delta.added.size() == 1);
  const auto again = delta.added[0];
  REQUIRE(ex.item(again).material.acoustic.has_value());
  CHECK(ex.item(again).material.acoustic->absorption == doctest::Approx(0.4f));
  CHECK(ex.item(again).material.acoustic->description == "carpet");
  CHECK(ex.item(again).material.acoustic->enabled);
  CHECK(ex.item(again).material.acoustic->diffuse == 0.0f);
  CHECK(ex.item(again).material.acoustic->refraction == 0.0f);
  CHECK(ex.item(again).material.acoustic->specular == 0.0f);

  REQUIRE(ctx.writeField(acoustic.get(), "specular", std::any(SFFloat{0.9f})) ==
          FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(acoustic.get(), "enabled", std::any(SFBool{false})) ==
          FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(acoustic.get(), "diffuse", SFFloat{0.5f}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(acoustic.get(), "refraction", SFFloat{0.125f}) == FieldWriteResult::Ok);
  REQUIRE(ctx.writeField(acoustic.get(), "absorption", SFFloat{1.25f}) == FieldWriteResult::Filtered);
  ctx.tick(2.0);
  delta = ex.delta();
  CHECK(delta.updatedMaterial == std::vector<extract::RenderItemId>{again});
  CHECK(ex.item(again).material.acoustic->specular == doctest::Approx(0.9f));
  CHECK_FALSE(ex.item(again).material.acoustic->enabled);
  CHECK(ex.item(again).material.acoustic->diffuse == 0.5f);
  CHECK(ex.item(again).material.acoustic->refraction == 0.125f);
  CHECK(ex.item(again).material.acoustic->absorption == 0.4f);

  REQUIRE(ctx.writeField(app.get(), "acousticProperties", SFNode{}) == FieldWriteResult::Ok);
  ctx.tick(3.0);
  delta = ex.delta();
  REQUIRE(delta.added.size() == 1);
  CHECK_FALSE(ex.item(delta.added.front()).material.acoustic.has_value());
}

TEST_CASE("scene extractor snapshot: Switch whichChoice -1 draws nothing") {
  auto sw = createX3DNode("Switch");
  addChild(sw, makeTriShape());
  addChild(sw, makeTriShape());
  // whichChoice defaults to -1 — leave unset.
  Scene scene;
  scene.addRootNode(sw);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.empty())); // -1 => nothing (NOT the blind first child).
}

TEST_CASE("scene extractor snapshot: Switch whichChoice 1 draws only that child") {
  auto sw = createX3DNode("Switch");
  auto child0 = makeTriShape();
  auto child1 = makeTriShape();
  addChild(sw, child0);
  addChild(sw, child1);
  setF(sw, "whichChoice", std::any(static_cast<std::int32_t>(1)));
  Scene scene;
  scene.addRootNode(sw);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.size() == 1)); // exactly one drawn child.
  // The drawn item's path passes through child1, not child0.
  const extract::RenderItem &it = ex.item(snap.added[0]);
  bool throughChild1 = false, throughChild0 = false;
  for (const X3DNode *n : it.path) {
    if (n == child1.get()) throughChild1 = true;
    if (n == child0.get()) throughChild0 = true;
  }
  CHECK((throughChild1 && !throughChild0));
}

TEST_CASE("scene extractor snapshot: GeoLOD draws its root tile once, not again via its children output") {
  auto lod = std::make_shared<x3d::nodes::GeoLOD>();
  auto tile = makeTriShape();
  lod->setRootNodeUnchecked(MFNode{tile});
  lod->emitChildren(MFNode{tile});  // what ViewDependentSystem reports
  Scene scene;
  scene.addRootNode(lod);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.size() == 1));
}

TEST_CASE("scene extractor snapshot: LOD draws exactly one child") {
  auto lod = createX3DNode("LOD");
  addChild(lod, makeTriShape()); // level 0 (highest detail)
  addChild(lod, makeTriShape()); // level 1
  addChild(lod, makeTriShape()); // level 2
  Scene scene;
  scene.addRootNode(lod);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.size() == 1)); // exactly one level drawn (not all three).
}

TEST_CASE("scene extractor snapshot: a Box emits a tessellated item") {
  auto box = createX3DNode("Box");
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(box)));
  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.size() == 1));
  const extract::RenderItem &it = ex.item(snap.added[0]);
  CHECK((it.mesh->indices.size() == 36)); // 6 faces * 2 tris * 3 corners.
}

TEST_CASE("scene extractor snapshot: a Material reaches the MaterialDesc") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point",
       std::any(std::vector<SFVec3f>{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}}));
  auto tri = createX3DNode("TriangleSet");
  setF(tri, "coord", std::any(std::shared_ptr<X3DNode>(coord)));

  auto material = createX3DNode("Material");
  setF(material, "diffuseColor", std::any(SFColor{0.1f, 0.2f, 0.3f}));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(material)));

  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(tri)));
  setF(shape, "appearance", std::any(std::shared_ptr<X3DNode>(app)));

  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.size() == 1));
  const extract::RenderItem &it = ex.item(snap.added[0]);
  // Real material: Phong, not the Unlit-white stub. (Material.diffuseColor
  // maps to phong.diffuse in the discriminated-union MaterialDesc.)
  CHECK((it.material.model == extract::MaterialModel::Phong));
  CHECK((feq(it.material.phong.diffuse.r, 0.1f)));
  CHECK((feq(it.material.phong.diffuse.g, 0.2f)));
  CHECK((feq(it.material.phong.diffuse.b, 0.3f)));

  // reverse indices: the material node resolves to this RenderItem
  const auto &mids = ex.materialDepsOf(material.get());
  CHECK((mids.size() == 1 && mids[0] == snap.added[0]));
  const auto &gids = ex.geomDepsOf(tri.get());
  CHECK((gids.size() == 1 && gids[0] == snap.added[0]));
}

TEST_CASE("scene extractor snapshot: lights() and background() read-outs") {
  auto dl = createX3DNode("DirectionalLight");
  auto bg = createX3DNode("Background");
  setF(bg, "skyColor", std::any(std::vector<SFColor>{{0.2f, 0.3f, 0.4f}}));
  auto group = createX3DNode("Group");
  addChild(group, dl);
  addChild(group, bg);
  Scene scene;
  scene.addRootNode(group);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  // Bind the Background so boundBackground() resolves it.
  ctx.tick(0.0);
  extract::SceneExtractor ex(ctx, scene);
  auto lights = ex.lights();
  CHECK((lights.size() == 1));
  CHECK((lights[0].type == extract::LightDesc::Type::Directional));
  // Background read-out is present (skyColor surfaced when bound).
  auto bgDesc = ex.background();
  CHECK((bgDesc.backgroundChanged));
}

TEST_CASE("scene extractor snapshot: camera() reports an OrthoViewpoint as ortho") {
  auto ovp = createX3DNode("OrthoViewpoint");
  Scene scene;
  scene.addRootNode(ovp);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0); // bind the viewpoint.
  extract::SceneExtractor ex(ctx, scene);
  auto cam = ex.camera();
  CHECK((cam.ortho == true)); // OrthoViewpoint surfaced ortho.
}

TEST_CASE("unlit_line_set_material_uses_emissive_color") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{0,0,0}, {1,0,0}}));
  auto lines = createX3DNode("LineSet");
  setF(lines, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(lines, "vertexCount", std::any(std::vector<int>{2}));
  auto mat = createX3DNode("Material");
  setF(mat, "diffuseColor", std::any(SFColor{1,0,0}));
  setF(mat, "emissiveColor", std::any(SFColor{0,1,0}));
  auto app = createX3DNode("Appearance");
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(mat)));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(lines)));
  setF(shape, "appearance", std::any(std::shared_ptr<X3DNode>(app)));
  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  const auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 1);
  const auto color = ex.item(snap.added[0]).material.unlitGeometryRGBA();
  CHECK(color.g == doctest::Approx(1.0f));
  CHECK(color.r == doctest::Approx(0.0f));
}
