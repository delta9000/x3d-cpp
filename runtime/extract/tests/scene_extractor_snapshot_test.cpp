#include "AssetDocumentResolvers.hpp"
#include "JsonWriter.hpp"
#include "MaterialSystem.hpp"
#include "VrmlWriter.hpp"
#include "SceneExtractor.hpp"

#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/GeoLOD.hpp"
#include "x3d/nodes/GeoMetadata.hpp"

#include <algorithm>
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

TEST_CASE("Equal primitives publish frozen bytes once per geometry across USE and edits") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Immersive"><Scene>
    <Shape><Box DEF="Source"/></Shape>
    <Shape DEF="Copy"><Box DEF="Other"/></Shape>
    <Transform translation="1 0 0"><Shape USE="Copy"/></Transform>
    </Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  extract::SceneExtractor ex(ctx, doc.scene);
  const auto snapshot = ex.fullSnapshot();
  REQUIRE(snapshot.added.size() == 3);
  const auto other = doc.scene.resolve("Other");
  REQUIRE(ctx.writeField(other.get(), "size", SFVec3f{6, 6, 6}) == FieldWriteResult::Ok);
  // Read the last USE first, between the field write and its delivery to extraction.
  const auto original = ex.item(2).mesh;
  const auto version = ex.item(2).geometry;
  CHECK(original == ex.item(1).mesh);
  CHECK(original != ex.item(0).mesh);
  CHECK(original->positions == ex.item(0).mesh->positions);
  CHECK(ex.item(1).geometry == version);
  ctx.tick(0);
  const auto delta = ex.delta();
  REQUIRE(delta.updatedGeometry.size() == 2);
  CHECK(ex.item(1).geometry != version);
  CHECK(ex.item(1).mesh == ex.item(2).mesh);
  CHECK(ex.item(2).mesh->positions != original->positions);
  CHECK(original->positions == ex.item(0).mesh->positions);
}

TEST_CASE("Primitive surface visits retain the entry frames, budget and material fields") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Immersive"><Scene>
    <Transform translation="3 0 0"><Shape>
      <Appearance DEF="A" alphaMode="MASK" alphaCutoff="0.3">
        <Material DEF="M" diffuseColor="0.4 0.5 0.6" specularColor="0.3 0.1 0.4"
          emissiveColor="0.1 0.2 0.3" shininess="0.8" ambientIntensity="0.6"
          normalScale="0.7" occlusionStrength="0.4" transparency="0.25"/>
      </Appearance><Sphere DEF="S"/>
    </Shape></Transform>
    </Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  const auto app = doc.scene.resolve("A"), mat = doc.scene.resolve("M"), geom = doc.scene.resolve("S");
  for (std::size_t visits = 2; visits <= 5; ++visits) {
    extract::MeshBuildOptions options;
    options.maxWalkVisits = visits;
    extract::SceneExtractor ex(ctx, doc.scene, options);
    const auto snapshot = ex.fullSnapshot();
    REQUIRE(snapshot.added.size() == 1);
    CHECK(snapshot.truncated == (visits < 5));
    CHECK(ex.item(0).material == extract::materialOf(app.get(), geom.get()));
    CHECK(ex.entryMatrixOf(app.get()).m[12] == (visits >= 3 ? 3 : 0));
    CHECK(ex.entryMatrixOf(mat.get()).m[12] == (visits >= 4 ? 3 : 0));
    CHECK(ex.entryMatrixOf(geom.get()).m[12] == (visits >= 5 ? 3 : 0));
  }
}

TEST_CASE("Snapshot keeps interleaved primitive placements and edits independent") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Immersive"><Scene>
    <Transform DEF="First" translation="1 0 0">
      <Shape DEF="Shared">
        <Appearance><Material DEF="Paint"/></Appearance>
        <Box DEF="Edited"/>
      </Shape>
    </Transform>
    <Transform translation="2 0 0"><Shape><Box size="6 2 2"/></Shape></Transform>
    <Transform translation="3 0 0"><Shape><Box DEF="Equal"/></Shape></Transform>
    <Transform DEF="Last" translation="4 0 0"><Shape USE="Shared"/></Transform>
    </Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  extract::SceneExtractor extractor(ctx, doc.scene);
  const auto builds = extract::buildLocalMeshCallCount();
  const auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 4);
  CHECK(extract::buildLocalMeshCallCount() - builds == 2);
  const auto &ids = snapshot.added;
  for (std::size_t i = 0; i < ids.size(); ++i)
    CHECK(extractor.item(ids[i]).worldTransform.m[12] == static_cast<float>(i + 1));
  const auto &first = extractor.item(ids[0]);
  const auto &equal = extractor.item(ids[2]);
  const auto &last = extractor.item(ids[3]);
  CHECK(first.path.front() == doc.scene.resolve("First").get());
  CHECK(last.path.front() == doc.scene.resolve("Last").get());
  CHECK(first.path.back() == last.path.back());
  CHECK(first.geometry == last.geometry);
  CHECK(first.geometry.node == doc.scene.resolve("Edited").get());
  CHECK(equal.geometry.node == doc.scene.resolve("Equal").get());
  CHECK(first.mesh != equal.mesh);
  CHECK(first.mesh->positions == equal.mesh->positions);

  REQUIRE(ctx.writeField(doc.scene.resolve("Edited").get(), "size",
                         std::any(SFVec3f{4, 2, 2})) == FieldWriteResult::Ok);
  const SFColor paint{0.2f, 0.4f, 0.8f};
  REQUIRE(ctx.writeField(doc.scene.resolve("Paint").get(), "diffuseColor",
                         std::any(paint)) == FieldWriteResult::Ok);
  ctx.tick(0.0);
  auto delta = extractor.delta();
  for (auto *updates : {&delta.updatedGeometry, &delta.updatedMaterial}) {
    std::sort(updates->begin(), updates->end());
    CHECK(*updates == std::vector<extract::RenderItemId>{ids[0], ids[3]});
  }
  CHECK(extractor.item(ids[0]).material.phong.diffuse == paint);
  CHECK(extractor.item(ids[3]).material.phong.diffuse == paint);

  const auto maxX = [&](extract::RenderItemId id) {
    const auto &points = extractor.item(id).mesh->positions;
    return std::max_element(points.begin(), points.end(),
                            [](auto a, auto b) { return a.x < b.x; })->x;
  };
  CHECK(maxX(ids[0]) == 2);
  CHECK(maxX(ids[1]) == 3);
  CHECK(maxX(ids[2]) == 1);
  CHECK(maxX(ids[3]) == 2);
}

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

TEST_CASE("GeoMetadata conveys summary pairs, equivalent MetadataSet values and scope") {
  auto doc = x3d::codec::parseDocument(R"(<X3D version="4.0" profile="Full"><Scene>
    <Shape DEF="Terrain"><Box/></Shape>
    <GeoMetadata DEF="ForTerrain" summary='"title" "Estuary" "description" "Historical survey"
      "coordinateSystem" "GD" "horizontalDatum" "W84" "verticalDatum" "WGS84"
      "ellipsoid" "WE" "extent" "180 -90 -180 90" "resolution" "30"
      "originator" "Survey office" "copyright" "Public domain"
      "date" "-44 01 01 - 99 12 31 23:59" "metadataFormat" "OGC"
      "dataUrl" "first.dem" "dataUrl" "second.dem" "dataFormat" "DEM"
      "unknown" "kept for round-trip"'>
      <Shape USE="Terrain" containerField="data"/>
    </GeoMetadata>
    <GeoMetadata DEF="ForScene">
      <MetadataSet name="summary">
        <MetadataString name="title" value='"Estuary"'/>
        <MetadataString name="description" value='"Historical survey"'/>
        <MetadataString name="coordinateSystem" value='"GD"'/>
        <MetadataString name="horizontalDatum" value='"W84"'/>
        <MetadataString name="verticalDatum" value='"WGS84"'/>
        <MetadataString name="ellipsoid" value='"WE"'/>
        <MetadataDouble name="extent" value="180 -90 -180 90"/>
        <MetadataInteger name="resolution" value="30"/>
        <MetadataString name="originator" value='"Survey office"'/>
        <MetadataString name="copyright" value='"Public domain"'/>
        <MetadataString name="date" value='"-44 01 01 - 99 12 31 23:59"'/>
        <MetadataString name="metadataFormat" value='"OGC"'/>
        <MetadataString name="dataUrl" value='"first.dem" "second.dem"'/>
        <MetadataString name="dataFormat" value='"DEM"'/>
        <MetadataString name="unknown" value='"also kept"'/>
      </MetadataSet>
    </GeoMetadata>
    </Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  extract::SceneExtractor extractor(ctx, doc.scene);
  CHECK(extractor.fullSnapshot().added.size() == 1);
  const auto metadata = extractor.geoMetadata();
  REQUIRE(metadata.size() == 2);
  CHECK(metadata[0].node->getDEF() == "ForTerrain");
  CHECK(metadata[0].data == std::vector<const X3DNode *>{doc.scene.resolve("Terrain").get()});
  CHECK_FALSE(metadata[0].appliesToScene());
  CHECK(metadata[1].node->getDEF() == "ForScene");
  CHECK(metadata[1].appliesToScene());
  CHECK(metadata[0].summary == metadata[1].summary);
  REQUIRE(metadata[0].summary.size() == 15);
  // 25.3.5: an unknown keyword and its value are ignored. The node field
  // still carries the pair so writers can round-trip it.
  for (const auto &geo : metadata)
    CHECK(std::none_of(geo.summary.begin(), geo.summary.end(),
                       [](const auto &pair) { return pair.first == "unknown"; }));
  CHECK(metadata[0].summary[6] == std::pair<std::string, std::string>{"extent", "180 -90 -180 90"});
  CHECK(metadata[0].summary[10] == std::pair<std::string, std::string>{"date", "-44 01 01 - 99 12 31 23:59"});
  CHECK(metadata[0].summary[12] == std::pair<std::string, std::string>{"dataUrl", "first.dem"});
  CHECK(metadata[0].summary[13] == std::pair<std::string, std::string>{"dataUrl", "second.dem"});
  CHECK(metadata[0].node->getSummary().back() == "kept for round-trip");

  namespace codec = x3d::codec;
  for (const auto &encoded : {codec::JsonWriter().writeDocument(doc),
                              codec::VrmlWriter().writeDocument(doc)}) {
    auto roundTrip = codec::parseDocument(encoded);
    X3DExecutionContext roundTripContext;
    roundTripContext.buildSceneGraph(roundTrip.scene);
    extract::SceneExtractor view(roundTripContext, roundTrip.scene);
    const auto restored = view.geoMetadata();
    REQUIRE(restored.size() == 2);
    CHECK(restored[0].summary == metadata[0].summary);
    CHECK(restored[1].summary == metadata[1].summary);
    CHECK(restored[0].node->getSummary() == metadata[0].node->getSummary());
    CHECK(restored[0].data == std::vector<const X3DNode *>{roundTrip.scene.resolve("Terrain").get()});
  }
}

TEST_CASE("GeoMetadata resolves the tenth alternate link from its Inline document base") {
  namespace codec = x3d::codec;
  using extract::AssetKind;
  using extract::AssetResult;
  std::vector<std::string> urls;
  std::string authored;
  for (int i = 1; i <= 10; ++i) {
    urls.push_back("metadata-" + std::to_string(i) + ".xml");
    authored += " &quot;" + urls.back() + "&quot;";
  }
  const std::string root = "memory://terrain";
  const auto loaders = codec::assetResolversFrom([&](const std::string &url, AssetKind kind) {
    CHECK(kind == AssetKind::Inline);
    CHECK(url == root + "/survey/world.x3d");
    const auto child = "<X3D version='4.0' profile='Full'><Scene>"
        "<GeoMetadata DEF='Survey' load='false' url='" + authored +
        "' summary='&quot;metadataFormat&quot; &quot;OGC&quot;'/></Scene></X3D>";
    return AssetResult::makeReady({child.begin(), child.end()});
  });
  auto doc = codec::parseDocument(
      R"(<X3D version="4.0" profile="Full"><Scene><Inline url='"survey/world.x3d"'/></Scene></X3D>)",
      codec::Encoding::XML, root, loaders.proto, loaders.inlineScene);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  std::vector<std::string> queried;
  bool pending = true;
  extract::SceneExtractor extractor(ctx, doc.scene, {}, {}, {}, root,
      [&](const extract::ResourceRequest &request) {
        CHECK(request.kind == AssetKind::Metadata);
        CHECK(request.baseUrl == root + "/survey");
        REQUIRE(request.source);
        CHECK(request.source->getDEF() == "Survey");
        CHECK(request.field == "url");
        CHECK(request.candidates == urls.size());
        CHECK(request.candidate == queried.size());
        queried.push_back(request.url);
        if (pending && request.candidate == 8) return AssetResult::makePending();
        if (request.candidate == 9) return AssetResult::makeReady({'x', 'm', 'l'});
        return AssetResult::makeFailed();
      });
  const auto entries = extractor.geoMetadata();
  REQUIRE(entries.size() == 1);
  CHECK(entries.front().baseUrl == root + "/survey");
  CHECK(entries.front().urls == urls);
  CHECK(entries.front().summary ==
        std::vector<std::pair<std::string, std::string>>{{"metadataFormat", "OGC"}});
  CHECK(queried.empty()); // Discovery creates no request.
  REQUIRE(entries.front().node);
  auto &metadata = *entries.front().node;
  std::size_t chosen = 0;
  CHECK(extractor.resolveGeoMetadata(metadata, &chosen).pending());
  CHECK(chosen == urls.size());
  CHECK(queried.empty());

  REQUIRE(doc.scene.expandedInlineScenes.size() == 1);
  auto source = doc.scene.expandedInlineScenes.begin()->second->resolve("Survey");
  REQUIRE(ctx.writeField(source.get(), "load", SFBool{true}) == FieldWriteResult::Ok);
  CHECK(extractor.resolveGeoMetadata(metadata, &chosen).pending());
  CHECK(chosen == 8);
  CHECK(queried == std::vector<std::string>(urls.begin(), urls.end() - 1));
  pending = false;
  queried.clear();
  const auto ready = extractor.resolveGeoMetadata(metadata, &chosen);
  REQUIRE(ready.ready());
  CHECK(ready.bytes == std::vector<std::uint8_t>{'x', 'm', 'l'});
  CHECK(chosen == 9);
  CHECK(queried == urls);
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
