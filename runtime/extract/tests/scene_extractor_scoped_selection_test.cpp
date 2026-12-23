// Differential test for the scoped selection refresh (ADR-0069): random
// viewer walks across nested LODs and Switches, mixed with transform,
// shared-material and shared-coordinate edits, must publish exactly the state
// a fresh full snapshot sees, with the scoped walk and with the full re-walk.
#include "SceneExtractor.hpp"
#include "RuntimeSession.hpp"
#include "ViewDependentSystem.hpp"
#include "X3DParse.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <cstring>
#include <map>
#include <random>
#include <unordered_set>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {
using Node = std::shared_ptr<X3DNode>;

void set(const Node &node, const char *name, const std::any &value) {
  for (const auto &field : node->fields())
    if (field.x3dName == name) { field.set(*node, value); return; }
  FAIL("fixture field missing");
}

Node group(const char *type, MFNode children) {
  auto node = createX3DNode(type);
  set(node, "children", std::move(children));
  return node;
}

struct Fixture {
  Scene scene;
  std::vector<Node> lods, switches, transforms;
  Node material, coord;
  Node sharedBox;
  Node appearance;

  Node shape(const Node &geometry) {
    auto node = createX3DNode("Shape");
    set(node, "geometry", geometry);
    set(node, "appearance", appearance);
    return node;
  }
  Node faceSet() {
    auto ifs = createX3DNode("IndexedFaceSet");
    set(ifs, "coord", coord);
    set(ifs, "coordIndex", MFInt32{0, 1, 2, -1});
    return ifs;
  }
  Node lod(float near, float far, MFNode levels) {
    auto node = group("LOD", std::move(levels));
    set(node, "range", MFFloat{near, far});
    lods.push_back(node);
    return node;
  }
  Node switchOf(MFNode choices) {
    auto node = group("Switch", std::move(choices));
    set(node, "whichChoice", SFInt32{0});
    switches.push_back(node);
    return node;
  }
  Node transform(SFVec3f at, MFNode children) {
    auto node = group("Transform", std::move(children));
    set(node, "translation", at);
    transforms.push_back(node);
    return node;
  }

  Fixture() {
    material = createX3DNode("Material");
    appearance = createX3DNode("Appearance");
    set(appearance, "material", material);
    coord = createX3DNode("Coordinate");
    set(coord, "point", MFVec3f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}});
    sharedBox = createX3DNode("Box");
    for (int i = 0; i < 6; ++i) {
      const float x = float(i % 3) * 8.0f - 8.0f, z = float(i / 3) * 8.0f - 4.0f;
      auto nested = lod(2, 4, MFNode{transform({0, 1, 0}, MFNode{shape(createX3DNode("Sphere"))}),
                                     shape(sharedBox), group("Group", {})});
      auto near = group("Group", MFNode{
          shape(faceSet()),
          switchOf(MFNode{shape(createX3DNode("Cone")), transform({1, 0, 0}, MFNode{shape(sharedBox)})}),
          nested,
          group("Billboard", MFNode{shape(createX3DNode("Cylinder"))})});
      auto mid = transform({0, 0, 1}, MFNode{shape(sharedBox), shape(faceSet())});
      auto top = lod(3, 7, MFNode{near, mid, group("Group", {})});
      // The same LOD reached on two paths (DEF/USE).
      scene.rootNodes.push_back(transform({x, 0, z}, MFNode{top}));
      if (i == 0) scene.rootNodes.push_back(transform({x, 0, z + 20}, MFNode{top}));
    }
    scene.rootNodes.push_back(shape(sharedBox));
    auto viewpoint = createX3DNode("Viewpoint");
    set(viewpoint, "position", SFVec3f{0, 0, 0});
    scene.rootNodes.push_back(viewpoint);
  }
};

void apply(std::map<RenderItemId, RenderItem> &live, const RenderDelta &delta,
           const SceneExtractor &ex) {
  const std::unordered_set<RenderItemId> removed(delta.removed.begin(), delta.removed.end());
  const std::unordered_set<RenderItemId> added(delta.added.begin(), delta.added.end());
  REQUIRE(removed.size() == delta.removed.size());
  REQUIRE(added.size() == delta.added.size());
  for (auto id : delta.removed) {
    REQUIRE(live.count(id) == 1);
    live.erase(id);
  }
  for (auto id : delta.added) {
    REQUIRE(live.count(id) == 0);
    live.emplace(id, ex.item(id));
  }
  for (auto id : delta.updatedTransform) {
    REQUIRE(live.count(id) == 1);
    live.at(id).worldTransform = ex.item(id).worldTransform;
  }
  for (auto id : delta.updatedGeometry) {
    REQUIRE(live.count(id) == 1);
    live.at(id).geometry = ex.item(id).geometry;
    live.at(id).mesh = ex.item(id).mesh;
  }
  for (auto id : delta.updatedMaterial) {
    REQUIRE(live.count(id) == 1);
    live.at(id).material = ex.item(id).material;
    live.at(id).shaderProgram = ex.item(id).shaderProgram;
  }
}

// The fixtures use fixed-function Shapes with no glyph, splat or custom streams.
bool sameMesh(const MeshData &a, const MeshData &b) {
  const auto bytes = [](const auto &x, const auto &y) {
    return x.size() == y.size() &&
        (x.empty() || std::memcmp(x.data(), y.data(), x.size() * sizeof(x.front())) == 0);
  };
  const auto sets = [&](const auto &x, const auto &y) {
    return std::equal(x.begin(), x.end(), y.begin(), y.end(), bytes);
  };
  return bytes(a.positions, b.positions) && bytes(a.indices, b.indices) &&
      bytes(a.normals, b.normals) && bytes(a.tangents, b.tangents) &&
      bytes(a.texcoords, b.texcoords) && sets(a.texcoordSets, b.texcoordSets) &&
      bytes(a.texcoords3, b.texcoords3) && sets(a.texcoordSets3, b.texcoordSets3) &&
      bytes(a.colors, b.colors) && bytes(a.fogDepths, b.fogDepths) &&
      bytes(a.latticeIndex, b.latticeIndex) && bytes(a.sourceCoordIndex, b.sourceCoordIndex) &&
      bytes(a.sourceNormalIndex, b.sourceNormalIndex) &&
      a.vertexAttributes.empty() && b.vertexAttributes.empty() &&
      a.topology == b.topology && a.ccw == b.ccw && a.solid == b.solid &&
      a.hasNormals == b.hasNormals && a.hasTangents == b.hasTangents &&
      a.hasColors == b.hasColors && a.colorsHaveAlpha == b.colorsHaveAlpha &&
      !a.isGlyphMesh && !b.isGlyphMesh && !a.atlas && !b.atlas && !a.splats && !b.splats &&
      a.atlasRevision == b.atlasRevision && a.droppedForSize == b.droppedForSize;
}

void compare(const std::map<RenderItemId, RenderItem> &live, const SceneExtractor &ex,
             const X3DExecutionContext &ctx, const Scene &scene, const MeshBuildOptions &options) {
  SceneExtractor oracle(ctx, scene, options);
  const auto snap = oracle.fullSnapshot();
  // The placement order is the one a fresh walk emits.
  REQUIRE(ex.placementOrder().size() == snap.added.size());
  CHECK(oracle.placementOrder() == snap.added);
  CHECK(std::equal(snap.added.begin(), snap.added.end(), ex.placementOrder().begin(),
                   [&](auto a, auto b) { return oracle.item(a).path == ex.item(b).path; }));
  REQUIRE(live.size() == snap.added.size());
  std::map<PathKey, const RenderItem *> byPath;
  for (const auto &[id, item] : live) byPath.emplace(item.path, &item);
  REQUIRE(byPath.size() == live.size());
  for (auto id : snap.added) {
    const auto &expected = oracle.item(id);
    auto actual = byPath.find(expected.path);
    REQUIRE(actual != byPath.end());
    CHECK(actual->second->worldTransform.m == expected.worldTransform.m);
    CHECK(actual->second->geometry.node == expected.geometry.node);
    CHECK(actual->second->mesh->positions == expected.mesh->positions);
    CHECK(actual->second->material == expected.material);
    const auto &item = *actual->second;
    CHECK(sameMesh(*item.mesh, *expected.mesh));
    CHECK(item.shaderProgram == expected.shaderProgram);
    CHECK(item.skin == expected.skin);
    CHECK(item.volume == expected.volume);
    CHECK_FALSE(item.particles);
    CHECK_FALSE(expected.particles);
    CHECK(item.geometry_ext.kind == expected.geometry_ext.kind);
    CHECK(item.geometry_ext.packed == expected.geometry_ext.packed);
    CHECK(item.lights == expected.lights);
    CHECK(item.localFog == expected.localFog);
    CHECK(item.clipPlanes.empty());
    CHECK(expected.clipPlanes.empty());
    CHECK(item.beyondVisibilityLimit == expected.beyondVisibilityLimit);
    CHECK(item.layer == expected.layer);
    CHECK(item.viewport == expected.viewport);
    CHECK(item.clip == expected.clip);
    CHECK(item.castShadow == expected.castShadow);
    CHECK(item.renderedTexture == expected.renderedTexture);
    CHECK(item.role == expected.role);
  }
}

void run(bool scoped, unsigned seed) {
  Fixture f;
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(f.scene);
  auto view = std::make_shared<ViewDependentSystem>();
  for (const auto &lod : f.lods) view->attach(lod.get(), ctx);
  ctx.addSystem(view);
  MeshBuildOptions options;
  // Each tick builds a fresh snapshot for comparison. Coarse meshes still
  // exercise the same selection paths and geometry updates.
  options.sphereRings = 4;
  options.sphereSegments = 8;
  options.radialSlices = 8;
  options.scopedSelectionRefresh = scoped;
  SceneExtractor ex(ctx, f.scene, options);
  std::map<RenderItemId, RenderItem> live;
  apply(live, ex.fullSnapshot(), ex);
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> pos(-14.0f, 14.0f);
  std::uniform_int_distribution<int> pick(0, 99);
  double now = 0;
  std::size_t selectionTicks = 0;
  for (int step = 0; step < 120; ++step) {
    ctx.setHeadPose({pos(rng), 0, pos(rng) * 0.6f}, {0, 1, 0, pos(rng) * 0.2f});
    if (pick(rng) < 30) {
      const auto &sw = f.switches[std::size_t(pick(rng)) % f.switches.size()];
      ctx.postEvent(sw.get(), "whichChoice", SFInt32{pick(rng) % 3 - 1});
    }
    if (pick(rng) < 30) {
      const auto &t = f.transforms[std::size_t(pick(rng)) % f.transforms.size()];
      ctx.postEvent(t.get(), "translation", SFVec3f{pos(rng) * 0.1f, 1, pos(rng) * 0.1f});
    }
    if (pick(rng) < 20)
      ctx.postEvent(f.material.get(), "diffuseColor", SFColor{pick(rng) / 100.0f, 0.5f, 0.2f});
    if (pick(rng) < 20)
      ctx.postEvent(f.coord.get(), "point",
                    MFVec3f{{0, 0, 0}, {1, pos(rng) * 0.1f, 0}, {0, 1, 0}});
    if (pick(rng) < 10)
      ctx.postEvent(f.sharedBox.get(), "size", SFVec3f{1, pick(rng) / 50.0f + 0.5f, 1});
    ctx.tick(now += 0.02);
    const auto delta = ex.delta();
    if (!delta.added.empty() || !delta.removed.empty()) ++selectionTicks;
    apply(live, delta, ex);
    compare(live, ex, ctx, f.scene, options);
  }
  CHECK(selectionTicks > 20); // the walk crossed many LOD ranges
}
} // namespace

TEST_CASE("scoped selection refresh matches a full snapshot on random walks and edits") {
  for (unsigned seed : {1u, 7u, 42u}) {
    CAPTURE(seed);
    run(true, seed);
  }
}

TEST_CASE("full selection refresh matches a full snapshot on the same walks") {
  for (unsigned seed : {1u, 7u, 42u}) {
    CAPTURE(seed);
    run(false, seed);
  }
}

TEST_CASE("Scoped Inline and child edits interleave with selection and animation for 300 ticks") {
  bool ready = false;
  SessionOptions options;
  options.inlineResolver = [&](const auto &urls, const auto &) {
    if (!ready) throw InlinePendingError(urls.front());
    const std::string geometry = urls.front() == "a" ? "<Box/>" : "<Cone/>";
    auto child = x3d::codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><Transform translation='3 0 0'>"
        "<Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance>" + geometry +
        "</Shape></Transform><Shape castShadow='false'><Box/></Shape></Scene></X3D>");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile="Full" version="4.0"><Scene>
      <Transform DEF="Moving"><Shape><Box/></Shape></Transform>
      <Transform translation="10 0 0"><Group><Inline DEF="Site" url='"a"'/></Group></Transform>
      <LOD range="5"><Shape><Box/></Shape><Shape><Cylinder/></Shape></LOD>
      <Switch DEF="Choice" whichChoice="0"><Shape><Box/></Shape><Shape><Cone/></Shape></Switch>
      <Transform DEF="Host" translation="2 0 0"><Shape><Box/></Shape></Transform>
    </Scene></X3D>)"), options);
  auto &ctx = session->context();
  auto &ex = session->extractor();
  const auto &scene = session->scene();
  auto site = scene.resolve("Site"), host = scene.resolve("Host");
  ctx.setViewerWorldPose(Mat4::identity());
  session->tick(0);
  REQUIRE(scene.pendingInlines.contains(site.get()));
  std::map<RenderItemId, RenderItem> live;
  const auto baseline = session->fullSnapshot();
  apply(live, baseline, ex);
  REQUIRE(live.size() == 4);
  const auto moving = baseline.added.front();
  const auto mesh = ex.item(moving).mesh;
  const auto geometry = ex.item(moving).geometry;
  std::unordered_set<GeomId, GeomIdHash> mounted;
  for (int tick = 0; tick < 300; ++tick) {
    CAPTURE(tick);
    const bool odd = (tick / 6) % 2;
    const auto step = tick % 6;
    ctx.postEvent(scene.resolve("Moving").get(), "translation", SFVec3f{float(tick + 1), 0, 0});
    switch (step) {
    case 0:
      ready = true;
      if (tick) {
        ctx.postEvent(site.get(), "url", MFString{"a"});
        ctx.postEvent(site.get(), "load", SFBool(true));
      }
      break;
    case 1: ctx.setViewerWorldPose(Mat4::translation({0, 0, odd ? 0.f : 10.f})); break;
    case 2: ctx.postEvent(site.get(), "url", MFString{"b"}); break;
    case 3: ctx.postEvent(scene.resolve("Choice").get(), "whichChoice", SFInt32(odd ? 0 : 1)); break;
    case 4: ctx.postEvent(site.get(), "load", SFBool(false)); break;
    case 5: {
      auto shape = createX3DNode("Shape");
      set(shape, "geometry", createX3DNode("Box"));
      if (odd)
        REQUIRE(ctx.writeField(host.get(), "addChildren", MFNode{shape}) == FieldWriteResult::Ok);
      else
        ctx.postEvent(host.get(), "addChildren", MFNode{shape, shape});
      break;
    }
    }
    session->tick(tick + 1);
    const auto delta = session->delta();
    const std::size_t adds[] = {2, 1, 2, 1, 0, 1};
    const std::size_t removes[] = {0, 1, 2, 1, 2, 0};
    REQUIRE(delta.added.size() == adds[step]);
    REQUIRE(delta.removed.size() == removes[step]);
    CHECK(delta.updatedTransform == std::vector<RenderItemId>{moving});
    CHECK(delta.updatedMaterial.empty());
    CHECK(delta.updatedGeometry.empty());
    CHECK(delta.updatedSkinPose.empty());
    CHECK_FALSE(delta.truncated);
    CHECK(ex.item(moving).mesh == mesh);
    CHECK(ex.item(moving).geometry == geometry);
    if (step == 0 || step == 2)
      for (auto id : delta.added) CHECK(mounted.insert(ex.item(id).geometry).second);
    apply(live, delta, ex);
    compare(live, ex, ctx, scene, options.meshOptions);
    CHECK(ex.itemCount() <= live.size() + 4); // two dormant choices and two unloaded Shapes
  }
}

TEST_CASE("Inline batches keep the sibling mesh through 128 sites and replace it above the limit") {
  for (std::size_t count : {128u, 129u}) {
    CAPTURE(count);
    SessionOptions options;
    options.inlineResolver = [](const auto &, const auto &) {
      auto child = x3d::codec::parseDocument(
          "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>");
      return std::make_shared<Scene>(std::move(child.scene));
    };
    std::string xml = "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape>";
    for (std::size_t i = 0; i < count; ++i)
      xml += R"(<Inline load="false" url='"child"'/>)";
    auto session = RuntimeSession::create(x3d::codec::parseDocument(xml + "</Scene></X3D>"), options);
    auto initial = session->fullSnapshot();
    REQUIRE(initial.added.size() == 1);
    const auto sibling = initial.added.front();
    const auto &roots = session->scene().rootNodes;
    REQUIRE(roots.size() == count + 1);
    for (bool load : {true, false}) {
      CAPTURE(load);
      const auto geometry = session->extractor().item(sibling).geometry;
      for (std::size_t i = 1; i < roots.size(); ++i)
        session->context().postEvent(roots[i].get(), "load", SFBool(load));
      session->tick(load ? 1 : 2);
      const auto delta = session->delta();
      const bool replace = count > 128;
      CHECK(delta.added.size() == (load ? count : 0) + replace);
      CHECK(delta.removed.size() == (load ? 0 : count) + replace);
      CHECK((session->extractor().item(sibling).geometry != geometry) == replace);
    }
  }
}

TEST_CASE("Inline scope changes and ambiguous edits replace the baseline") {
  for (const std::string extra : {"<LocalFog/>", "<ClipPlane/>",
                                  "<LayerSet/>", "<LayoutGroup/>", ""}) {
    CAPTURE(extra);
    SessionOptions options;
    options.inlineResolver = [&](const auto &, const auto &) {
      auto child = x3d::codec::parseDocument(
          "<X3D profile='Full' version='4.0'><Scene>" + extra +
          "<Shape><Box/></Shape></Scene></X3D>");
      return std::make_shared<Scene>(std::move(child.scene));
    };
    auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
      <X3D profile="Full" version="4.0"><Scene>
        <Shape><Box/></Shape><Inline DEF="Site" load="false" url='"child"'/><Group DEF="Other"/>
      </Scene></X3D>)"), options);
    REQUIRE(session->fullSnapshot().added.size() == 1);
    auto &ctx = session->context();
    ctx.postEvent(session->scene().resolve("Site").get(), "load", SFBool(true));
    if (extra.empty())
      ctx.postEvent(session->scene().resolve("Other").get(), "children", MFNode{});
    session->tick(1);
    const auto d = session->delta();
    CHECK(d.removed.size() == 1);
    CHECK(d.added.size() == 2);
  }
}

TEST_CASE("Unloading an Inline retires dormant paths and keeps sibling dependencies") {
  SessionOptions options;
  options.inlineResolver = [](const auto &, const auto &) {
    auto child = x3d::codec::parseDocument(R"(
      <X3D profile="Full" version="4.0"><Scene>
        <Switch DEF="S" whichChoice="0">
          <Shape><Box DEF="Box"/></Shape><Shape><Sphere/></Shape>
        </Switch>
      </Scene></X3D>)");
    return std::make_shared<Scene>(std::move(child.scene));
  };
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile="Full" version="4.0"><Scene>
      <Transform DEF="T"><Inline DEF="I" url='"child"'/><Shape><Box/></Shape></Transform>
    </Scene></X3D>)"), options);
  const auto &scene = session->scene();
  auto &ctx = session->context();
  auto &ex = session->extractor();
  auto site = scene.resolve("I"), host = scene.resolve("T");
  auto initial = session->fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  session->tick(0);
  REQUIRE(session->delta().added.size() == 1);
  std::weak_ptr<X3DNode> old;
  {
    const auto &child = scene.expandedInlineScenes.at(site);
    old = child->resolve("Box");
    ctx.postEvent(child->resolve("S").get(), "whichChoice", SFInt32(1));
  }
  session->tick(1);
  REQUIRE(session->delta().removed.size() == 1);
  ctx.postEvent(site.get(), "load", SFBool(false));
  ctx.postEvent(host.get(), "translation", SFVec3f{3, 0, 0});
  session->tick(2);
  CHECK(old.expired());
  auto delta = session->delta();
  CHECK(delta.added.empty());
  CHECK(delta.removed.size() == 1);
  CHECK(delta.updatedTransform == initial.added);
  CHECK(ex.transformDepsOf(host.get()) == initial.added);
  ctx.postEvent(site.get(), "load", SFBool(true));
  session->tick(3);
  delta = session->delta();
  REQUIRE(delta.added.size() == 1);
  CHECK(delta.removed.empty());
  CHECK(ex.item(delta.added.front()).worldTransform.m[12] == 3);
}
