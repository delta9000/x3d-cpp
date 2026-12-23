// scene_extractor_instancing_test.cpp —  regression.
//
// RenderItem.hpp documents the instancing contract: "positions/normals are
// local-frame — never world-baked ... so one mesh is uploaded once and instanced
// across placements." GeomId is the content-identity key that makes that true
// for the consumer (the PoC keys its GpuMesh cache on it).
//
// The SDK side did not honour its own key. buildLocalMesh ran inside walk(), so
// N USEs of one DEF'd geometry tessellated the same node N times and retained N
// full MeshData copies in host RAM. Measured before this test existed: 200 USEs
// of one 19,602-triangle IndexedFaceSet cost 493 MiB of mesh bytes and ~1.08 s
// of redundant tessellation, against ~2.5 MiB / ~5.6 ms of distinct content.
//
// These cases pin both halves of the fix so it cannot regress:
//   * build-once — buildLocalMeshCallCount() is O(distinct geometry), not
//     O(placements).
//   * share-once — every placement of one GeomId hands the consumer the same
//     MeshData allocation, so host RAM is O(distinct content).
//
// The negative control (distinct geometry nodes must not share) stops the cache
// from being "fixed" into a global one-mesh-for-everything bug.
#include "SceneExtractor.hpp"

#include "GeometryFields.hpp"
#include "MeshBuilder.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::addChild;

namespace {
// A Shape whose IndexedFaceSet carries authored normals, so the builder keeps it
// indexed (no flat-normal expansion) and the byte counts stay predictable.
std::shared_ptr<X3DNode> makeQuadShape() {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point",
       std::any(std::vector<SFVec3f>{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0}}));
  auto normal = createX3DNode("Normal");
  setF(normal, "vector",
       std::any(std::vector<SFVec3f>{{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}}));
  auto ifs = createX3DNode("IndexedFaceSet");
  setF(ifs, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(ifs, "normal", std::any(std::shared_ptr<X3DNode>(normal)));
  setF(ifs, "coordIndex", std::any(std::vector<std::int32_t>{0, 1, 2, 3, -1}));
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(ifs)));
  return shape;
}

// N Transforms, each USE-ing the same Shape node (the DEF/USE instancing shape).
Scene makeInstancedScene(const std::shared_ptr<X3DNode> &shape, int n) {
  Scene scene;
  for (int i = 0; i < n; ++i) {
    auto t = createX3DNode("Transform");
    setF(t, "translation", std::any(SFVec3f{static_cast<float>(i), 0, 0}));
    addChild(t, shape);
    scene.rootNodes.push_back(t);
  }
  return scene;
}

const FieldInfo &field(const std::shared_ptr<X3DNode> &node, const std::string &name) {
  for (const auto &f : node->fields())
    if (f.x3dName == name) return f;
  throw std::logic_error("no field " + name);
}

} // namespace

TEST_CASE("instancing: N USEs of one DEF'd geometry tessellate ONCE") {
  const int kInstances = 64;
  auto shape = makeQuadShape();
  Scene scene = makeInstancedScene(shape, kInstances);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);

  const std::uint64_t before = buildLocalMeshCallCount();
  RenderDelta f0 = ex.fullSnapshot();
  const std::uint64_t built = buildLocalMeshCallCount() - before;

  REQUIRE(ex.itemCount() == static_cast<std::size_t>(kInstances));
  // The whole point: one distinct geometry node => exactly one tessellation,
  // however many placements reference it.
  CHECK(built == 1);
}

TEST_CASE("instancing: every placement shares ONE MeshData allocation") {
  const int kInstances = 64;
  auto shape = makeQuadShape();
  Scene scene = makeInstancedScene(shape, kInstances);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();

  REQUIRE(ex.itemCount() == static_cast<std::size_t>(kInstances));

  const MeshData *first = ex.item(0).mesh.get();
  REQUIRE((first != nullptr));
  REQUIRE_FALSE(first->positions.empty());

  std::set<const MeshData *> distinctAllocations;
  std::set<const X3DNode *> distinctGeomNodes;
  for (RenderItemId i = 0; i < ex.itemCount(); ++i) {
    distinctAllocations.insert(ex.item(i).mesh.get());
    distinctGeomNodes.insert(ex.item(i).geometry.node);
  }
  // Identity key and storage must agree: one GeomId <=> one allocation.
  CHECK(distinctGeomNodes.size() == 1);
  CHECK(distinctAllocations.size() == 1);

  // Per-placement world transforms stay distinct — sharing the mesh must not
  // collapse the placements themselves (the first-path hazard).
  CHECK(ex.item(0).worldTransform.m[12] != ex.item(1).worldTransform.m[12]);
}

TEST_CASE("instancing: geometry nodes share a mesh only when their content is equal") {
  auto build = [](SFVec3f corner, bool solid) {
    auto a = makeQuadShape();
    auto b = makeQuadShape();
    auto ifs = std::any_cast<std::shared_ptr<X3DNode>>(field(b, "geometry").get(*b));
    auto coord = std::any_cast<std::shared_ptr<X3DNode>>(field(ifs, "coord").get(*ifs));
    setF(coord, "point",
         std::any(std::vector<SFVec3f>{{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, corner}));
    setF(ifs, "solid", std::any(solid));
    Scene scene;
    scene.rootNodes = {a, b};
    X3DExecutionContext ctx;
    ctx.buildSceneGraph(scene);
    SceneExtractor ex(ctx, scene);
    const std::uint64_t before = buildLocalMeshCallCount();
    ex.fullSnapshot();
    REQUIRE(ex.itemCount() == 2);
    // Each node keeps its own identity whether or not the mesh is shared.
    CHECK(ex.item(0).geometry.node != ex.item(1).geometry.node);
    return std::pair{buildLocalMeshCallCount() - before,
                     ex.item(0).mesh.get() == ex.item(1).mesh.get()};
  };
  CHECK(build({0, 1, 0}, true) == std::pair{std::uint64_t{1}, true});
  // One coordinate, a signed zero, or one scalar field apart: no sharing.
  CHECK(build({0, 2, 0}, true) == std::pair{std::uint64_t{2}, false});
  CHECK(build({-0.0f, 1, 0}, true) == std::pair{std::uint64_t{2}, false});
  CHECK(build({0, 1, 0}, false) == std::pair{std::uint64_t{2}, false});
}

TEST_CASE("instancing: a write through one copy of equal geometry leaves the others") {
  auto a = makeQuadShape();
  auto b = makeQuadShape();
  auto ifs = std::any_cast<std::shared_ptr<X3DNode>>(field(b, "geometry").get(*b));
  auto coord = std::any_cast<std::shared_ptr<X3DNode>>(field(ifs, "coord").get(*ifs));
  Scene scene;
  scene.rootNodes = {a, b};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();
  const auto shared = ex.item(1).mesh;
  REQUIRE(ex.item(0).mesh == shared);

  REQUIRE(ctx.writeField(coord.get(), "point",
                         std::any(std::vector<SFVec3f>{
                             {0, 0, 0}, {3, 0, 0}, {3, 3, 0}, {0, 3, 0}})) ==
          FieldWriteResult::Ok);
  ctx.tick(1.0);
  const RenderDelta delta = ex.delta();
  CHECK(delta.updatedGeometry.size() == 1);
  CHECK(ex.item(0).mesh == shared);
  CHECK(ex.item(1).mesh != shared);
  CHECK(shared->positions[1].x == 1);
  // A later full walk reads current content again.
  ex.fullSnapshot();
  REQUIRE(ex.itemCount() == 2);
  CHECK(ex.item(0).mesh != ex.item(1).mesh);
}

TEST_CASE("instancing: one texture URL decodes ONCE across N placements") {
  // Decoded RGBA is the biggest payload the feed carries. The resolver was
  // invoked per placement, so 200 USEs of one textured Shape meant 200 embedder
  // decode calls and 200 retained surfaces of the same image.
  const int kInstances = 32;
  auto shape = makeQuadShape();
  auto tex = createX3DNode("ImageTexture");
  setF(tex, "url", std::any(std::vector<std::string>{"shared.png"}));
  auto app = createX3DNode("Appearance");
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(createX3DNode("Material"))));
  setF(shape, "appearance", std::any(std::shared_ptr<X3DNode>(app)));

  Scene scene = makeInstancedScene(shape, kInstances);

  int resolverCalls = 0;
  TextureResolver counting = [&resolverCalls](const std::string &) {
    ++resolverCalls;
    TexturePixels p;
    p.width = 4;
    p.height = 4;
    p.rgba.assign(4 * 4 * 4, 200);
    return TexturePixelResult::makeReady(std::move(p));
  };

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene, MeshBuildOptions{}, counting);
  ex.fullSnapshot();

  REQUIRE(ex.itemCount() == static_cast<std::size_t>(kInstances));
  // One distinct URL => exactly one embedder decode, however many placements.
  CHECK(resolverCalls == 1);

  std::set<const TexturePixels *> surfaces;
  for (RenderItemId i = 0; i < ex.itemCount(); ++i) {
    const auto &textures = ex.item(i).material.textures;
    REQUIRE_FALSE(textures.empty());
    REQUIRE(textures[0].resolvedPixels.ready());
    surfaces.insert(textures[0].resolvedPixels.pixels.get());
  }
  // ...and every placement shares that one decoded surface.
  CHECK(surfaces.size() == 1);
}

TEST_CASE("instancing: Pending texture resolves are NOT memoized (retry survives)") {
  // A Pending result means "not decoded yet, try again next frame". Memoizing it
  // would freeze the retry and the texture would never appear.
  auto shape = makeQuadShape();
  auto tex = createX3DNode("ImageTexture");
  setF(tex, "url", std::any(std::vector<std::string>{"slow.png"}));
  auto app = createX3DNode("Appearance");
  setF(app, "texture", std::any(std::shared_ptr<X3DNode>(tex)));
  setF(app, "material", std::any(std::shared_ptr<X3DNode>(createX3DNode("Material"))));
  setF(shape, "appearance", std::any(std::shared_ptr<X3DNode>(app)));
  Scene scene = makeInstancedScene(shape, 8);

  int calls = 0;
  TextureResolver pending = [&calls](const std::string &) {
    ++calls;
    return TexturePixelResult::makePending();
  };

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene, MeshBuildOptions{}, pending);
  ex.fullSnapshot();

  // Every placement re-offered the URL, because nothing was cached.
  CHECK(calls == 8);
  CHECK(ex.item(0).material.textures[0].resolvedPixels.pending());
  // Pending carries no payload but is still safe to dereference (never null).
  CHECK(ex.item(0).material.textures[0].resolvedPixels.pixels->rgba.empty());
}

TEST_CASE("instancing: geometry content change rebuilds once and RE-shares") {
  // The delta() re-extract path had the same defect in copy form: it built the
  // mesh once then assigned a full COPY into every dependent record.
  const int kInstances = 16;
  auto shape = makeQuadShape();
  Scene scene = makeInstancedScene(shape, kInstances);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  ex.fullSnapshot();

  const MeshData *before = ex.item(0).mesh.get();

  // Mutate the shared Coordinate => DirtyField on the geometry's content child.
  std::shared_ptr<X3DNode> ifs, coord;
  for (auto &f : shape->fields())
    if (f.x3dName == "geometry")
      ifs = std::any_cast<std::shared_ptr<X3DNode>>(f.get(*shape));
  REQUIRE((ifs != nullptr));
  for (auto &f : ifs->fields())
    if (f.x3dName == "coord")
      coord = std::any_cast<std::shared_ptr<X3DNode>>(f.get(*ifs));
  REQUIRE((coord != nullptr));

  REQUIRE(ctx.writeField(coord.get(), "point",
                         std::any(std::vector<SFVec3f>{
                             {0, 0, 0}, {2, 0, 0}, {2, 2, 0}, {0, 2, 0}})) ==
          FieldWriteResult::Ok);
  ctx.tick(1.0);

  const std::uint64_t beforeCalls = buildLocalMeshCallCount();
  RenderDelta d = ex.delta();
  const std::uint64_t rebuilt = buildLocalMeshCallCount() - beforeCalls;

  CHECK(rebuilt == 1);
  CHECK(d.updatedGeometry.size() == static_cast<std::size_t>(kInstances));

  std::set<const MeshData *> after;
  for (RenderItemId i = 0; i < ex.itemCount(); ++i)
    after.insert(ex.item(i).mesh.get());
  // Still exactly one allocation across all placements...
  CHECK(after.size() == 1);
  // ...and it is a NEW one, so a consumer holding the old pointer is not
  // mutated underneath it (contentVersion bumped => orphan the old GPU buffer).
  CHECK(*after.begin() != before);
  CHECK(ex.item(0).geometry.contentVersion == 1);
}

TEST_CASE("instancing: GeomId cache distinguishes baked variants and revised content") {
  auto first = makeQuadShape();
  auto geom = geombounds::getNode(*first, "geometry");
  auto second = createX3DNode("Shape"), third = createX3DNode("Shape");
  setF(second, "geometry", geom); setF(third, "geometry", geom);
  auto plain = createX3DNode("Appearance"), shifted = createX3DNode("Appearance");
  auto plainTransform = createX3DNode("TextureTransform");
  auto shiftedTransform = createX3DNode("TextureTransform");
  setF(shiftedTransform, "translation", SFVec2f{0.5f, 0.25f});
  setF(plain, "textureTransform", plainTransform);
  setF(shifted, "textureTransform", shiftedTransform);
  setF(first, "appearance", plain); setF(second, "appearance", shifted);
  setF(third, "appearance", plain);
  Scene scene; scene.rootNodes = {first, second, third};
  X3DExecutionContext context; context.buildSceneGraph(scene);
  SceneExtractor extractor(context, scene);
  const auto initial = extractor.fullSnapshot();
  REQUIRE(initial.added.size() == 3);

  std::unordered_map<GeomId, MeshRef, GeomIdHash> uploads;
  auto upload = [&](const std::vector<RenderItemId> &ids) {
    for (auto id : ids) {
      const auto &item = extractor.item(id);
      const auto &cached = uploads.emplace(item.geometry, item.mesh).first->second;
      CHECK(cached->positions == item.mesh->positions);
      CHECK(cached->texcoords == item.mesh->texcoords);
    }
  };
  upload(initial.added);
  CHECK(uploads.size() == 2);
  CHECK(extractor.item(0).geometry != extractor.item(1).geometry);
  CHECK(extractor.item(0).geometry == extractor.item(2).geometry);
  CHECK(extractor.item(0).mesh == extractor.item(2).mesh);
  CHECK(extractor.item(0).mesh->texcoords != extractor.item(1).mesh->texcoords);
  const auto originalPlain = extractor.item(0).geometry;
  const auto originalShifted = extractor.item(1).geometry;
  const auto retained = extractor.item(0).mesh;

  auto coord = geombounds::getNode(*geom, "coord");
  context.postEvent(coord.get(), "point", MFVec3f{{0,0,0},{2,0,0},{2,1,0},{0,1,0}});
  context.tick(1);
  auto delta = extractor.delta();
  REQUIRE(delta.updatedGeometry.size() == 3);
  CHECK(extractor.item(0).geometry != originalPlain);
  CHECK(extractor.item(1).geometry != originalShifted);
  CHECK(extractor.item(0).geometry != extractor.item(1).geometry);
  CHECK(extractor.item(0).geometry == extractor.item(2).geometry);
  CHECK(extractor.item(0).mesh == extractor.item(2).mesh);
  CHECK(extractor.item(0).mesh->positions != retained->positions);
  upload(delta.updatedGeometry);
  CHECK(uploads.size() == 4); // old resources retained here to detect key reuse
}

TEST_CASE("equal geometry under equal TextureTransforms shares one baked mesh") {
  const auto texturedShape = [](float shift) {
    auto shape = makeQuadShape();
    auto appearance = createX3DNode("Appearance"), texture = createX3DNode("ImageTexture"),
         transform = createX3DNode("TextureTransform");
    setF(texture, "url", MFString{"a.png"});
    setF(transform, "translation", SFVec2f{shift, 0});
    setF(appearance, "texture", texture);
    setF(appearance, "textureTransform", transform);
    setF(shape, "appearance", appearance);
    return shape;
  };
  auto first = texturedShape(0.25f), second = texturedShape(0.25f), other = texturedShape(0.5f);
  Scene scene;
  scene.rootNodes = {first, second, other};
  X3DExecutionContext context;
  context.buildSceneGraph(scene);
  SceneExtractor extractor(context, scene);
  REQUIRE(extractor.fullSnapshot().added.size() == 3);
  CHECK(extractor.item(0).mesh == extractor.item(1).mesh);
  CHECK(extractor.item(0).geometry != extractor.item(1).geometry);
  CHECK(extractor.item(0).mesh != extractor.item(2).mesh);
  CHECK(extractor.item(0).mesh->texcoords != extractor.item(2).mesh->texcoords);

  // A write to one instance leaves the other on the mesh they shared.
  const auto shared = extractor.item(0).mesh;
  auto appearance = geombounds::getNode(*second, "appearance");
  auto transform = geombounds::getNode(*appearance, "textureTransform");
  context.postEvent(transform.get(), "translation", SFVec2f{0.5f, 0});
  context.tick(1);
  CHECK(extractor.delta().updatedGeometry == std::vector<RenderItemId>{1});
  CHECK(extractor.item(0).mesh == shared);
  CHECK(extractor.item(1).mesh->texcoords == extractor.item(2).mesh->texcoords);
}
TEST_CASE("delta oracle: pending texture completion reaches delta without a field edit") {
  auto shape = makeQuadShape(), texture = createX3DNode("ImageTexture");
  auto appearance = createX3DNode("Appearance");
  setF(texture, "url", MFString{"slow.png"}); setF(appearance, "texture", texture);
  SUBCASE("single texture") {}
  SUBCASE("multi texture stage") {
    auto multi = createX3DNode("MultiTexture");
    setF(multi, "texture", MFNode{texture});
    setF(appearance, "texture", multi);
  }
  SUBCASE("cube face") {
    auto cube = createX3DNode("ComposedCubeMapTexture");
    setF(cube, "frontTexture", texture);
    setF(appearance, "texture", cube);
  }
  setF(shape, "appearance", appearance);
  Scene scene = makeInstancedScene(shape, 1);
  bool ready = false;
  int calls = 0;
  TextureResolver resolver = [&](const std::string &) {
    ++calls;
    if (!ready) return TexturePixelResult::makePending();
    TexturePixels p; p.width = 1; p.height = 1; p.rgba.assign(4,255);
    return TexturePixelResult::makeReady(std::move(p));
  };
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene, MeshBuildOptions{}, resolver);
  REQUIRE(ex.fullSnapshot().added.size() == 1);
  auto pixels = [&](const SceneExtractor &source) -> const TexturePixelResult & {
    const auto &ref = source.item(0).material.textures.at(0);
    if (ref.source == TextureRef::Source::Multi) return ref.multiStages.at(0).resolvedPixels;
    if (!ref.cubeFaces.empty()) return ref.cubeFaces.at(0).resolvedPixels;
    return ref.resolvedPixels;
  };
  CHECK(pixels(ex).pending());
  auto mirror = pixels(ex);
  ready = true; ctx.tick(1); auto d = ex.delta();
  CHECK(d.updatedMaterial == std::vector<RenderItemId>{0});
  if (!d.updatedMaterial.empty()) mirror = pixels(ex);
  CHECK(pixels(ex).ready());
  CHECK(calls == 2);
  ctx.tick(2);
  CHECK(ex.delta().updatedMaterial.empty());
  CHECK(calls == 2);
  SceneExtractor oracle(ctx, scene, MeshBuildOptions{}, resolver);
  REQUIRE(oracle.fullSnapshot().added.size() == 1);
  CHECK(mirror.status == pixels(oracle).status);
  CHECK(mirror.pixels->rgba == pixels(oracle).pixels->rgba);
}
